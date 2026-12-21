// SpawnPacerCore - USpawnPacerSubsystem.

#include "SpawnPacerSubsystem.h"

#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/LatentActionManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "SpawnPacerPoolable.h"
#include "TimerManager.h"
#include "ProfilingDebugging/CsvProfiler.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SpawnPacerSubsystem)

DEFINE_LOG_CATEGORY_STATIC(LogSpawnPacer, Log, All);

// CSV category of the per-frame telemetry (02 section 4.1) and the BatchComplete events.
CSV_DEFINE_CATEGORY(SpawnPacer, true);

// The console variables of 02 section 4.1 (S9). ECVF_Default, not cheat cvars: cheat cvars can't be set from ini files or
// the command line (UE5-UpdateBudget 01b #11), and a benchmark sets them with -ini:Engine:[ConsoleVariables]:name=value.
// Read every frame, so a change applies from the next SpawnPacer frame.
static TAutoConsoleVariable<int32> CVarSpawnPacerEnabled(
	TEXT("sp.Enabled"),
	1,
	TEXT("SpawnPacer pacing. 1: paced (a job starts only if it is predicted to fit the frame's budget). 0: pass-through: every queued job runs in the frame it reaches the head, unbudgeted (for A/B and overhead tests)."),
	ECVF_Default);

static TAutoConsoleVariable<float> CVarSpawnPacerBudgetMs(
	TEXT("sp.BudgetMs"),
	-1.f,
	TEXT("SpawnPacer: game-thread ms per frame for spawn, pool and destroy jobs. Negative: the subsystem's own budget (Project Settings > Spawn Pacer > Budget Ms, or SetBudgetMs)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarSpawnPacerVerifyReset(
	TEXT("sp.Pool.VerifyReset"),
	-1,
	TEXT("SpawnPacer reset verifier. 1: on, 0: off. -1: the subsystem's own switch (Project Settings > Spawn Pacer > Verify Reset, or SetVerifyReset). Snapshots are taken only while it is on."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarSpawnPacerDebug(
	TEXT("sp.Debug"),
	0,
	TEXT("SpawnPacer debug view. 0: off. 1: one on-screen line per world with the last frame's spent and predicted ms, jobs, forced and cold jobs, pending requests and parked actors."),
	ECVF_Default);

namespace SpawnPacer
{
	constexpr int32 NumPriorities = static_cast<int32>(ESpawnPacerPriority::High) + 1;

	/** A queue is compacted when at least this many ended requests sit before its head and they are most of it. */
	constexpr int32 CompactAfter = 64;

	/** Where parked and pre-warming actors wait: 1 km below the origin, out of sight and out of the way. */
	const FVector ParkLocation(0.0, 0.0, -100000.0);

	/**
	 * PerComponent, called from CustomPreSpawnInitialization: after NewObject, before PostSpawnInitialize registers
	 * anything (01b #3). Holds back every native, non-root **scene** component that would register itself, by clearing
	 * its public bAutoRegister (IncrementalRegisterComponents skips those, Actor.cpp:6235).
	 *  - All of them, not a choice: the engine registers an unregistered parent before its child only if that parent's
	 *    own flag is set (GetUnregisteredParent, Actor.cpp:6014-6034), so a held-back parent with an auto-registering
	 *    child would leave the child registering under an unregistered parent.
	 *  - Scene components only: they carry the render and physics state that registration creates (01b #6). A non-scene
	 *    component (the demo's brain) costs almost nothing to register, and as a family's first sample it would make the
	 *    family predict the heavy parts far too low (S6 code review). It registers in the Construct job as usual.
	 * Components that don't register themselves are left alone. Returned parent first (by attachment depth).
	 */
	void HoldBackComponents(AActor& Actor, TArray<TWeakObjectPtr<UActorComponent>>& OutHeldBack)
	{
		const USceneComponent* Root = Actor.GetRootComponent();
		TInlineComponentArray<USceneComponent*> Components(&Actor);
		TArray<TPair<int32, USceneComponent*>, TInlineAllocator<32>> ByDepth;
		for (USceneComponent* Component : Components)
		{
			if (Component != Root && Component->bAutoRegister && Component->CreationMethod == EComponentCreationMethod::Native)
			{
				int32 Depth = 0;
				for (const USceneComponent* Scene = Component; Scene->GetAttachParent(); Scene = Scene->GetAttachParent())
				{
					++Depth;
				}
				Component->bAutoRegister = false;
				ByDepth.Emplace(Depth, Component);
			}
		}
		ByDepth.StableSort([](const TPair<int32, USceneComponent*>& A, const TPair<int32, USceneComponent*>& B) { return A.Key < B.Key; });
		OutHeldBack.Reset(ByDepth.Num());
		for (const TPair<int32, USceneComponent*>& Entry : ByDepth)
		{
			OutHeldBack.Add(Entry.Value);
		}
	}
}

void USpawnPacerSubsystem::SkipToNextHeldBack(FSpawnPacerRequest& Request)
{
	// A held-back component that is gone, or that something else registered, needs no job: skipping it keeps a near-0 ms
	// "job" out of the cost model (S6 code review). Its flag is restored all the same.
	while (Request.NextHeldBack < Request.HeldBack.Num())
	{
		UActorComponent* Next = Request.HeldBack[Request.NextHeldBack].Get();
		if (IsValid(Next) && !Next->IsRegistered())
		{
			return;
		}
		if (Next)
		{
			Next->bAutoRegister = true;
		}
		++Request.NextHeldBack;
	}
	Request.HeldBack.Reset();
	Request.NextStage = ESpawnPacerStage::Finish; // none left: BeginPlay may run (01b #4)
}

bool USpawnPacerSubsystem::IsHalfSpawned(const FSpawnPacerRequest& Request)
{
	return Request.Kind != ESpawnPacerRequestKind::Release
		&& (Request.NextStage == ESpawnPacerStage::Register || Request.NextStage == ESpawnPacerStage::Finish);
}

bool USpawnPacerSubsystem::ResolveCancel(FSpawnPacerRequest& Request)
{
	if (IsHalfSpawned(Request))
	{
		Request.NextStage = ESpawnPacerStage::Destroy; // half-spawned: cleaned up by a budgeted Destroy job
		return false;
	}
	const bool bSpawned = Request.Kind != ESpawnPacerRequestKind::Release;
	if (bSpawned && Request.NextStage == ESpawnPacerStage::Destroy)
	{
		return false; // already cleaning up
	}
	if (Request.Kind == ESpawnPacerRequestKind::Prewarm && Request.NextStage == ESpawnPacerStage::Release)
	{
		return false; // spawned for the pool: parked as planned rather than left live
	}
	End(Request, EOutcome::Cancelled); // not started, or a release: no job, no cost
	return true;
}

void USpawnPacerSubsystem::SweepPool(UClass* Class)
{
	// Anywhere in the pool, not only at its end: a parked actor destroyed behind the pool's back (a level unload,
	// gameplay) must not keep its slot or its ParkedActors key (S7 code review; Mass skips such actors too, 02 section 8).
	if (FSpawnPacerPool* Pool = Pools.Find(Class))
	{
		Pool->Parked.RemoveAll([this](const FSpawnPacerParkedActor& Parked)
		{
			if (IsValid(Parked.Actor))
			{
				return false;
			}
			ParkedActors.Remove(Parked.Key);
			FreshSnapshots.Remove(Parked.Key); // its snapshot goes with it (Phase 9 review)
			return true;
		});
	}
}

int32 USpawnPacerSubsystem::FindAcquirable(UClass* Class)
{
	const FSpawnPacerPool* Pool = Pools.Find(Class);
	for (int32 Index = Pool ? Pool->Parked.Num() - 1 : -1; Index >= 0; --Index)
	{
		const FSpawnPacerParkedActor& Parked = Pool->Parked[Index];
		if (!IsValid(Parked.Actor))
		{
			SweepPool(Class); // rare: one full sweep, then the search again over valid entries only
			return FindAcquirable(Class);
		}
		if (Parked.ParkedFrame != GFrameCounter)
		{
			return Index; // the most recent one not parked this frame: usually the last, an O(1) check
		}
	}
	return INDEX_NONE;
}

bool USpawnPacerSubsystem::PoolHasRoom(UClass* Class)
{
	const int32 Cap = PoolCaps.FindRef(Class);
	const FSpawnPacerPool* Pool = Pools.Find(Class);
	if (Pool && Pool->Parked.Num() >= Cap)
	{
		SweepPool(Class); // only when it looks full: that is when dead entries could be holding the slots
	}
	return (Pool ? Pool->Parked.Num() : 0) < Cap;
}

bool USpawnPacerSubsystem::ResolvePool(FSpawnPacerRequest& Request)
{
	UClass* Class = Request.Class.Get();
	if (Request.Kind == ESpawnPacerRequestKind::Spawn)
	{
		const bool bFresh = Request.NextStage == Request.FirstStage || Request.NextStage == ESpawnPacerStage::Acquire;
		if (bFresh)
		{
			// Decided at the head, just before its job, because the pool changes over time.
			Request.NextStage = FindAcquirable(Class) != INDEX_NONE ? ESpawnPacerStage::Acquire : Request.FirstStage;
		}
		return false;
	}
	if (Request.Kind == ESpawnPacerRequestKind::Release && ParkedActors.Contains(Request.Actor.Get()))
	{
		// Released twice before the first release ran: it is already parked, so this one has nothing left to do
		// (parking it again would hand it out twice; destroying it would destroy a pooled actor) (S7 code review).
		End(Request, EOutcome::Completed);
		return true;
	}
	if (Request.NextStage == ESpawnPacerStage::Release && !PoolHasRoom(Class))
	{
		Request.NextStage = ESpawnPacerStage::Destroy; // a full pool: the rest are destroyed
	}
	return false;
}

bool USpawnPacerSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void USpawnPacerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Queues.SetNum(SpawnPacer::NumPriorities); // never resized again: HeadQueue points into it
	PostActorTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &USpawnPacerSubsystem::HandlePostActorTick);
	ApplySettings();
}

void USpawnPacerSubsystem::ApplySettings()
{
	// Read once per world, so a run can't change halfway; the cvars can still override at any time.
	const USpawnPacerSettings* Settings = GetDefault<USpawnPacerSettings>();
	SetBudgetMs(Settings->BudgetMs);
	CostModel.SetDeviationMultiplier(FMath::Max(0.0, static_cast<double>(Settings->DeviationMultiplier)));
	bVerifyReset = Settings->bVerifyReset;
	int32 Resolved = 0;
	for (const FSpawnPacerClassRule& Rule : Settings->ClassRules)
	{
		// LoadSynchronous finds a native or already loaded class at once, and loads a Blueprint class that isn't loaded
		// yet (a one-off cost at world start, never during play).
		UClass* Class = Rule.Class.LoadSynchronous();
		if (!Class)
		{
			UE_LOG(LogSpawnPacer, Warning, TEXT("Spawn Pacer settings: class rule for '%s' skipped, the class can't be found."), *Rule.Class.ToString());
			continue;
		}
		++Resolved;
		SetClassRule(Class, Rule.SplitMode);
		if (Rule.PoolCap > 0)
		{
			SetClassPoolCap(Class, Rule.PoolCap);
		}
		if (!Rule.VerifierIgnore.IsEmpty())
		{
			SetClassVerifierIgnore(Class, TSet<FName>(Rule.VerifierIgnore));
		}
	}
	UE_LOG(LogSpawnPacer, Log, TEXT("Spawn Pacer settings: budget %.3f ms, K %.2f, verify reset %d, %d of %d class rules applied."),
		BudgetMs, CostModel.GetDeviationMultiplier(), bVerifyReset ? 1 : 0, Resolved, Settings->ClassRules.Num());
}

double USpawnPacerSubsystem::GetBudgetMs() const
{
	const float Override = CVarSpawnPacerBudgetMs.GetValueOnGameThread();
	return Override >= 0.f ? static_cast<double>(Override) : BudgetMs;
}

bool USpawnPacerSubsystem::IsVerifyingReset() const
{
	const int32 Override = CVarSpawnPacerVerifyReset.GetValueOnGameThread();
	return Override >= 0 ? Override != 0 : bVerifyReset;
}

bool USpawnPacerSubsystem::IsPacingEnabled()
{
	return CVarSpawnPacerEnabled.GetValueOnGameThread() != 0;
}

void USpawnPacerSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldPostActorTick.Remove(PostActorTickHandle);
	// Requests still waiting end silently with the world: no callbacks, no batch events. Half-spawned actors are in the
	// level's actor list, so the world destroys them with everything else.
	for (FSpawnPacerQueue& Queue : Queues)
	{
		Queue.Requests.Empty();
		Queue.Head = 0;
	}
	Incoming.Empty();
	OpenBatches.Empty();
	Pools.Empty();
	ParkedActors.Empty();
	FreshSnapshots.Empty();
	OnResetVerified.Clear();
	OnBatchComplete.Clear();
	OnBatchCompleted.Clear();
	OnActorSpawned.Clear();
	HeadQueue = nullptr;
	Super::Deinitialize();
}

int32 USpawnPacerSubsystem::CreateBatch()
{
	bActive = true;
	const int32 BatchId = NextBatchId++;
	OpenBatches.Add(BatchId, 0);
	return BatchId;
}

void USpawnPacerSubsystem::AddToBatch(int32 BatchId)
{
	if (BatchId == INDEX_NONE)
	{
		return;
	}
	if (int32* Outstanding = OpenBatches.Find(BatchId))
	{
		++*Outstanding;
	}
	else
	{
		UE_LOG(LogSpawnPacer, Warning, TEXT("Batch %d is not open (never created, or already complete): the request is not counted in it."), BatchId);
	}
}

bool USpawnPacerSubsystem::RequestSpawn(FSpawnPacerSpawnParams&& Params)
{
	if (!Params.Class)
	{
		return false;
	}
	bActive = true;
	const ESpawnPacerSplitMode* Rule = ClassRules.Find(Params.Class.Get());
	const ESpawnPacerSplitMode Mode = Rule ? *Rule : ESpawnPacerSplitMode::Whole;

	FSpawnPacerRequest& Request = Incoming.AddDefaulted_GetRef();
	Request.Kind = ESpawnPacerRequestKind::Spawn;
	Request.Class = Params.Class;
	Request.Transform = Params.Transform;
	Request.Initialize = MoveTemp(Params.Initialize);
	Request.OnSpawned = MoveTemp(Params.OnSpawned);
	Request.BatchId = Params.BatchId;
	Request.NextStage = Mode == ESpawnPacerSplitMode::Whole ? ESpawnPacerStage::Spawn : ESpawnPacerStage::Construct;
	Request.FirstStage = Request.NextStage;
	Request.bHoldBackComponents = Mode == ESpawnPacerSplitMode::PerComponent;
	Request.Priority = Params.Priority;
	Request.CollisionHandling = Params.CollisionHandling;
	AddToBatch(Params.BatchId);
	return true;
}

bool USpawnPacerSubsystem::RequestSpawnFromBlueprint(TSubclassOf<AActor> Class, const FTransform& Transform, ESpawnPacerPriority Priority, int32 BatchId)
{
	FSpawnPacerSpawnParams Params;
	Params.Class = Class;
	Params.Transform = Transform;
	Params.Priority = Priority;
	Params.BatchId = BatchId;
	// Capturing this is safe: the request lives in this subsystem's own queues, which Deinitialize empties.
	Params.OnSpawned = [this, BatchId](AActor& Actor) { OnActorSpawned.Broadcast(&Actor, BatchId); };
	return RequestSpawn(MoveTemp(Params));
}

bool USpawnPacerSubsystem::RequestRelease(AActor* Actor, ESpawnPacerPriority Priority, int32 BatchId)
{
	if (!IsValid(Actor) || ParkedActors.Contains(Actor))
	{
		return false; // gone, or already parked
	}
	bActive = true;

	// 02 section 8: an actor that hasn't finished spawning is never finished once released; its own request becomes the
	// release. A half-spawned request is always at the head of its queue (it stays there from its Construct job to its
	// Finish job), so only the heads are checked. Not the request whose stage is running right now (a BeginPlay that
	// releases its own actor): that one completes, and the release queued below follows it.
	for (FSpawnPacerQueue& Queue : Queues)
	{
		if (Queue.Num() == 0)
		{
			continue;
		}
		FSpawnPacerRequest& Head = Queue.Requests[Queue.Head];
		if (&Head != Running && IsHalfSpawned(Head) && Head.Actor.Get() == Actor)
		{
			End(Head, EOutcome::Cancelled); // the spawn ends here, and its batch is told
			Head.Kind = ESpawnPacerRequestKind::Release;
			Head.NextStage = ESpawnPacerStage::Destroy;
			Head.BatchId = BatchId;
			Head.bCancelled = false;
			Head.Initialize.Reset();
			Head.OnSpawned.Reset();
			Head.HeldBack.Reset(); // destroyed with the actor
			AddToBatch(BatchId);
			return true;
		}
	}

	FSpawnPacerRequest& Request = Incoming.AddDefaulted_GetRef();
	Request.Kind = ESpawnPacerRequestKind::Release;
	Request.Class = Actor->GetClass();
	Request.Actor = Actor;
	Request.BatchId = BatchId;
	// Parked if its class is pooled (Destroy instead if the pool is full when the job comes up, ResolvePool).
	Request.NextStage = PoolCaps.FindRef(Actor->GetClass()) > 0 ? ESpawnPacerStage::Release : ESpawnPacerStage::Destroy;
	Request.Priority = Priority;
	AddToBatch(BatchId);
	return true;
}

void USpawnPacerSubsystem::SetClassVerifierIgnore(TSubclassOf<AActor> Class, const TSet<FName>& PropertyNames)
{
	if (Class)
	{
		VerifierIgnore.Add(Class.Get(), PropertyNames);
	}
}

void USpawnPacerSubsystem::SetClassPoolCap(TSubclassOf<AActor> Class, int32 Cap)
{
	if (Class)
	{
		PoolCaps.Add(Class.Get(), FMath::Max(Cap, 0));
	}
}

int32 USpawnPacerSubsystem::GetNumParked(TSubclassOf<AActor> Class) const
{
	const FSpawnPacerPool* Pool = Class ? Pools.Find(Class.Get()) : nullptr;
	if (!Pool)
	{
		return 0;
	}
	int32 Valid = 0;
	for (const FSpawnPacerParkedActor& Parked : Pool->Parked)
	{
		Valid += IsValid(Parked.Actor) ? 1 : 0;
	}
	return Valid;
}

int32 USpawnPacerSubsystem::Prewarm(TSubclassOf<AActor> Class, int32 Count, ESpawnPacerPriority Priority, int32 BatchId)
{
	if (!Class)
	{
		return 0;
	}
	// Room after the parked actors and the pre-warms already queued, never negative (S7 code review).
	int32 QueuedPrewarms = 0;
	ForEachOpenRequest([&QueuedPrewarms, &Class](FSpawnPacerRequest& Request)
	{
		QueuedPrewarms += (Request.Kind == ESpawnPacerRequestKind::Prewarm && Request.Class == Class) ? 1 : 0;
	});
	const int32 Room = FMath::Max(0, PoolCaps.FindRef(Class.Get()) - GetNumParked(Class) - QueuedPrewarms);
	const int32 Queued = FMath::Clamp(Count, 0, Room);
	for (int32 Index = 0; Index < Queued; ++Index)
	{
		FSpawnPacerSpawnParams Params;
		Params.Class = Class;
		Params.Transform = FTransform(SpawnPacer::ParkLocation);
		Params.Priority = Priority;
		Params.BatchId = BatchId;
		Params.CollisionHandling = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; // they all wait at one place
		RequestSpawn(MoveTemp(Params));
		Incoming.Last().Kind = ESpawnPacerRequestKind::Prewarm;
	}
	return Queued;
}

void USpawnPacerSubsystem::ForEachOpenRequest(TFunctionRef<void(FSpawnPacerRequest&)> Visitor)
{
	for (FSpawnPacerQueue& Queue : Queues)
	{
		for (int32 Index = Queue.Head; Index < Queue.Requests.Num(); ++Index)
		{
			Visitor(Queue.Requests[Index]);
		}
	}
	for (FSpawnPacerRequest& Request : Incoming)
	{
		Visitor(Request);
	}
}

void USpawnPacerSubsystem::CancelBatch(int32 BatchId)
{
	if (BatchId == INDEX_NONE)
	{
		return;
	}
	// Only a flag changes, never the arrays: safe even from a callback inside a stage. What a cancelled request does is
	// decided when it reaches the head (FindHead), from its state then, so a cancel made at any moment is handled.
	ForEachOpenRequest([BatchId](FSpawnPacerRequest& Request)
	{
		if (Request.BatchId == BatchId)
		{
			Request.bCancelled = true;
		}
	});
}

void USpawnPacerSubsystem::SetClassRule(TSubclassOf<AActor> Class, ESpawnPacerSplitMode Mode)
{
	if (Class)
	{
		ClassRules.Add(Class.Get(), Mode);
	}
}

int32 USpawnPacerSubsystem::GetNumPending() const
{
	int32 Pending = Incoming.Num();
	for (const FSpawnPacerQueue& Queue : Queues)
	{
		Pending += Queue.Num();
	}
	return Pending;
}

void USpawnPacerSubsystem::HandlePostActorTick(UWorld* InWorld, ELevelTick TickType, float DeltaSeconds)
{
	// The delegate is global: every world's tick broadcasts it. Until the first request or batch, nothing runs and
	// nothing is published, so a world that never uses SpawnPacer (a baseline run) pays nothing and has no columns.
	if (bActive && InWorld == GetWorld())
	{
		RunFrame();
	}
}

FSpawnPacerRequest* USpawnPacerSubsystem::FindHead()
{
	for (int32 Level = SpawnPacer::NumPriorities - 1; Level >= 0; --Level)
	{
		FSpawnPacerQueue& Queue = Queues[Level];
		while (Queue.Head < Queue.Requests.Num())
		{
			FSpawnPacerRequest& Request = Queue.Requests[Queue.Head];
			if ((Request.bCancelled && ResolveCancel(Request)) || ResolvePool(Request))
			{
				++Queue.Head; // ended without a job
				continue;
			}
			if (Request.NextStage == ESpawnPacerStage::Register)
			{
				SkipToNextHeldBack(Request); // something may have changed since its last job
			}
			HeadQueue = &Queue;
			return &Request;
		}
	}
	HeadQueue = nullptr;
	return nullptr;
}

AActor* USpawnPacerSubsystem::Spawn(FSpawnPacerRequest& Request, bool bDeferConstruction) const
{
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = Request.CollisionHandling;
	Parameters.bDeferConstruction = bDeferConstruction;
	if (Request.bHoldBackComponents && bDeferConstruction)
	{
		// Runs inside SpawnActor, before registration (LevelActor.cpp:729-733); the request outlives the call.
		Parameters.CustomPreSpawnInitialization = [&Request](AActor* Actor) { SpawnPacer::HoldBackComponents(*Actor, Request.HeldBack); };
	}
	return GetWorld()->SpawnActor(Request.Class, &Request.Transform, Parameters);
}

bool USpawnPacerSubsystem::RunStage(FSpawnPacerRequest& Request)
{
	auto Finished = [this, &Request](AActor* Actor)
	{
		// Valid here = it survived its own BeginPlay; OnSpawned is the caller's first sight of it.
		if (!IsValid(Actor))
		{
			End(Request, EOutcome::Dropped);
			return true;
		}
		if (IsVerifyingReset() && PoolCaps.FindRef(Actor->GetClass()) > 0 && !FreshSnapshots.Contains(Actor))
		{
			// Fresh = right after its first FinishSpawning, before OnSpawned hands it to anyone (02 section 11).
			FreshSnapshots.Add(Actor, FSpawnPacerResetVerifier::Capture(*Actor, VerifierIgnore.FindRef(Actor->GetClass())));
		}
		if (Request.Kind == ESpawnPacerRequestKind::Prewarm)
		{
			Request.Actor = Actor;
			Request.NextStage = ESpawnPacerStage::Release; // parked by its own budgeted job, never handed out
			return false;
		}
		if (Request.OnSpawned)
		{
			Request.OnSpawned(*Actor);
		}
		End(Request, EOutcome::Completed);
		return true;
	};

	switch (Request.NextStage)
	{
	case ESpawnPacerStage::Spawn:
	{
		// Whole. Without an Initialize callback this is exactly a plain SpawnActor. With one, the spawn is deferred and
		// finished in the same job: the same work, because a plain SpawnActor is PostSpawnInitialize + FinishSpawning
		// (Private/Actor.cpp:4357-4360), with the callback in between.
		AActor* Actor = Spawn(Request, static_cast<bool>(Request.Initialize));
		if (Actor && Request.Initialize)
		{
			Request.Initialize(*Actor);
			if (Request.bCancelled && IsValid(Actor))
			{
				Actor->Destroy(); // its batch was cancelled from inside Initialize: never finished
				End(Request, EOutcome::Cancelled);
				return true;
			}
			if (IsValid(Actor))
			{
				Actor->FinishSpawning(Request.Transform);
			}
		}
		return Finished(Actor); // a cancel during BeginPlay comes too late: the actor exists, so it completes
	}

	case ESpawnPacerStage::Construct:
	{
		AActor* Actor = Spawn(Request, true);
		if (!IsValid(Actor))
		{
			End(Request, EOutcome::Dropped);
			return true;
		}
		Request.Actor = Actor;
		if (Request.Initialize)
		{
			Request.Initialize(*Actor);
		}
		Request.NextHeldBack = 0;
		Request.NextStage = ESpawnPacerStage::Register;
		SkipToNextHeldBack(Request); // nothing held back (not PerComponent, or nothing to hold): straight to Finish
		return false; // stays at the head: its next job comes next (or, if cancelled meanwhile, a Destroy job)
	}

	case ESpawnPacerStage::Register:
	{
		// One held-back component, parent first; Finish only once none is left (02 section 8, 01b #4).
		if (!IsValid(Request.Actor.Get()))
		{
			End(Request, EOutcome::Dropped);
			return true;
		}
		// FindHead has skipped entries that are gone or already registered, so this one is valid and unregistered.
		UActorComponent* Component = Request.HeldBack[Request.NextHeldBack].Get();
		Component->bAutoRegister = true; // restored, so a later re-registration (level streaming) includes it
		Component->RegisterComponent();
		++Request.NextHeldBack;
		SkipToNextHeldBack(Request); // the last one sets Finish
		return false;
	}

	case ESpawnPacerStage::Finish:
	{
		AActor* Actor = Request.Actor.Get();
		if (!IsValid(Actor))
		{
			End(Request, EOutcome::Dropped); // destroyed between its stages (02 section 8)
			return true;
		}
		Actor->FinishSpawning(Request.Transform);
		return Finished(Actor);
	}

	case ESpawnPacerStage::Destroy:
	{
		AActor* Actor = Request.Actor.Get();
		const bool bValid = IsValid(Actor);
		if (bValid)
		{
			// The snapshot of a pooled actor destroyed here (its pool was full) would otherwise stay until the world ends
			// (Phase 9 review). One destroyed by gameplay outside SpawnPacer still keeps its snapshot (02 section 13).
			FreshSnapshots.Remove(Actor);
			Actor->Destroy();
		}
		// Cancelled (a half-spawned actor cleaned up); else done, or dropped if its actor was already destroyed behind
		// our back, like any stage that finds its actor gone (02 section 8). A pre-warmed actor with no room in its
		// pool ends here too, as completed.
		End(Request, Request.bCancelled ? EOutcome::Cancelled : (bValid ? EOutcome::Completed : EOutcome::Dropped));
		return true;
	}

	case ESpawnPacerStage::Acquire:
	{
		// ResolvePool found an acquirable actor in this same peek, and nothing ran in between.
		UClass* Class = Request.Class.Get();
		const int32 Index = FindAcquirable(Class);
		check(Index != INDEX_NONE);
		FSpawnPacerPool& Pool = Pools.FindChecked(Class);
		FSpawnPacerParkedActor Parked = Pool.Parked[Index];
		Pool.Parked.RemoveAt(Index, EAllowShrinking::No);
		ParkedActors.Remove(Parked.Key);
		AActor* Actor = Parked.Actor;
		Unpark(Parked, Request.Transform);
		if (IsVerifyingReset() && IsValid(Actor))
		{
			// Step 5 of the contract: verify, then Initialize (02 section 11).
			if (const FSpawnPacerSnapshot* Fresh = FreshSnapshots.Find(Actor))
			{
				TArray<FSpawnPacerLeak> Leaks;
				FSpawnPacerResetVerifier::Compare(*Fresh, FSpawnPacerResetVerifier::Capture(*Actor, VerifierIgnore.FindRef(Class)), Leaks);
				for (const FSpawnPacerLeak& Leak : Leaks)
				{
					++ResetLeaks[static_cast<int32>(Leak.Kind)];
				}
				FrameResetLeaks += Leaks.Num();
				OnResetVerified.Broadcast(*Actor, Leaks);
			}
		}
		if (Request.Initialize && IsValid(Actor))
		{
			Request.Initialize(*Actor); // step 5 of the contract: after OnPoolAcquired (S8 verifies first)
			if (Request.bCancelled && IsValid(Actor))
			{
				Park(*Actor); // its batch was cancelled from inside Initialize: back to the pool, never handed out
				End(Request, EOutcome::Cancelled);
				return true;
			}
		}
		return Finished(Actor);
	}

	case ESpawnPacerStage::Release:
	{
		AActor* Actor = Request.Actor.Get();
		if (!IsValid(Actor))
		{
			End(Request, EOutcome::Dropped);
			return true;
		}
		Park(*Actor);
		End(Request, Request.bCancelled ? EOutcome::Cancelled : EOutcome::Completed);
		return true;
	}

	default:
		checkNoEntry();
		End(Request, EOutcome::Dropped);
		return true;
	}
}

void USpawnPacerSubsystem::Park(AActor& Actor)
{
	// Step 1: the game's half, while the actor can still read its components.
	if (Actor.Implements<USpawnPacerPoolable>())
	{
		ISpawnPacerPoolable::Execute_OnPoolReleased(&Actor);
	}
	FSpawnPacerParkedActor& Parked = Pools.FindOrAdd(Actor.GetClass()).Parked.AddDefaulted_GetRef();
	Parked.Actor = &Actor;
	Parked.Key = &Actor;
	Parked.ParkedFrame = GFrameCounter;
	ParkedActors.Add(&Actor);

	// Steps 2-3: timers and latent actions cleared for the actor and every component, unconditionally (the engine clears
	// none on its own, 01b #11; latent removal takes effect at the next latent update); ticks remembered and switched
	// off, the components' too (SetActorTickEnabled touches only the actor's own tick, 01b #12).
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	FLatentActionManager& Latent = GetWorld()->GetLatentActionManager();
	Timers.ClearAllTimersForObject(&Actor);
	Latent.RemoveActionsForObject(&Actor);
	Parked.bActorTickWasEnabled = Actor.IsActorTickEnabled();
	Actor.SetActorTickEnabled(false);
	TInlineComponentArray<UActorComponent*> Components(&Actor);
	for (UActorComponent* Component : Components)
	{
		Timers.ClearAllTimersForObject(Component);
		Latent.RemoveActionsForObject(Component);
		if (Component->IsComponentTickEnabled())
		{
			Parked.TickingComponents.Add(Component);
			Component->SetComponentTickEnabled(false);
		}
	}

	// Step 4: out of the game.
	Actor.SetActorEnableCollision(false);
	Actor.SetActorHiddenInGame(true);
	Actor.SetActorLocation(SpawnPacer::ParkLocation, false, nullptr, ETeleportType::ResetPhysics);
}

void USpawnPacerSubsystem::Unpark(FSpawnPacerParkedActor& Parked, const FTransform& Transform)
{
	AActor& Actor = *Parked.Actor;
	// Steps 1-3: where it is wanted, without carrying any velocity over; collision and visibility as a fresh actor of
	// its class has them (the class default object), not as they were at release (a dying enemy may have hidden itself
	// first, S7 code review); the ticks that were on, back on.
	const AActor* Fresh = Actor.GetClass()->GetDefaultObject<AActor>();
	// A fresh spawn places the root at the class's root template transform times the request's transform
	// (AActor::PostSpawnInitialize, Actor.cpp:4312-4321, MultiplyWithRoot, the spawn default), so a root scaled in the
	// constructor keeps its scale. A reuse places it the same way (found by the S8 clean-class soak: reused drones came
	// back at scale 1 instead of 0.3). A Blueprint class whose root comes from its construction script has no native
	// root here, and gets the request's transform as it is (02 section 13).
	const USceneComponent* FreshRoot = Fresh->GetRootComponent();
	Actor.SetActorTransform(FreshRoot ? FreshRoot->GetRelativeTransform() * Transform : Transform, false, nullptr, ETeleportType::ResetPhysics);
	Actor.SetActorEnableCollision(Fresh->GetActorEnableCollision());
	Actor.SetActorHiddenInGame(Fresh->IsHidden());
	Actor.SetActorTickEnabled(Parked.bActorTickWasEnabled);
	for (const TWeakObjectPtr<UActorComponent>& Component : Parked.TickingComponents)
	{
		if (UActorComponent* Ticking = Component.Get())
		{
			Ticking->SetComponentTickEnabled(true);
		}
	}
	// Step 4: the game's half.
	if (Actor.Implements<USpawnPacerPoolable>())
	{
		ISpawnPacerPoolable::Execute_OnPoolAcquired(&Actor);
	}
}

void USpawnPacerSubsystem::End(const FSpawnPacerRequest& Request, EOutcome Outcome)
{
	switch (Outcome)
	{
	case EOutcome::Completed: ++Frame.Completed; ++Totals.Completed; break;
	case EOutcome::Dropped:   ++Frame.Dropped;   ++Totals.Dropped;   break;
	case EOutcome::Cancelled: ++Frame.Cancelled; ++Totals.Cancelled; break;
	}
	if (int32* Outstanding = OpenBatches.Find(Request.BatchId))
	{
		--*Outstanding;
	}
}

void USpawnPacerSubsystem::RunFrame()
{
	const uint64 FrameStart = FPlatformTime::Cycles64();

	// 1. Requests made since the last frame join their level, in request order.
	for (FSpawnPacerRequest& Request : Incoming)
	{
		Queues[static_cast<int32>(Request.Priority)].Requests.Add(MoveTemp(Request));
	}
	Incoming.Reset();

	// 2. The policy (S4): run the head job while it is predicted to fit. Each RunHead times exactly one stage.
	auto PeekHead = [this]() -> TOptional<FSpawnCostKey>
	{
		const FSpawnPacerRequest* Head = FindHead();
		if (!Head)
		{
			return {};
		}
		// A Register job is keyed by the component's name (the same in every instance of the class, 02 section 4.1);
		// an unseen name is predicted from its family (S6, SpawnCostModel.h). FindHead guarantees it is valid.
		const FName Component = Head->NextStage == ESpawnPacerStage::Register
			? Head->HeldBack[Head->NextHeldBack]->GetFName() : NAME_None;
		return FSpawnCostKey{ Head->Class.Get(), Head->NextStage, Component };
	};
	auto RunHead = [this]() -> double
	{
		// The head is still the request FindHead returned: nothing between the peek and this call moves the queues.
		FSpawnPacerQueue& Queue = *HeadQueue;
		FSpawnPacerRequest& Request = Queue.Requests[Queue.Head];
		const ESpawnPacerStage Stage = Request.NextStage;
		const uint64 Start = FPlatformTime::Cycles64();
		Running = &Request;
		const bool bEnded = RunStage(Request); // may call user code; new requests go to Incoming, never to a queue
		Running = nullptr;
		const double Ms = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start);
		Frame.StageMs[static_cast<int32>(Stage)] += Ms;
		if (bEnded)
		{
			++Queue.Head;
		}
		return Ms;
	};
	if (IsPacingEnabled())
	{
		LastFrameStats = FSpawnPacerScheduler::RunFrame(GetBudgetMs(), CostModel, PeekHead, RunHead);
	}
	else
	{
		// sp.Enabled 0, pass-through: every job that reaches the head runs now, unbudgeted, in request order. The model
		// still learns, so switching pacing back on doesn't start cold.
		LastFrameStats = FSpawnPacerFrameStats();
		while (const TOptional<FSpawnCostKey> Head = PeekHead())
		{
			const double Measured = RunHead();
			CostModel.Observe(*Head, Measured);
			LastFrameStats.SpentMs += Measured;
			++LastFrameStats.Jobs;
		}
	}

	// 3. Compact: drop ended requests at the front once they are most of a queue (amortised; no per-request shifting).
	for (FSpawnPacerQueue& Queue : Queues)
	{
		if (Queue.Head == Queue.Requests.Num())
		{
			Queue.Requests.Reset();
			Queue.Head = 0;
		}
		else if (Queue.Head >= SpawnPacer::CompactAfter && Queue.Head * 2 >= Queue.Requests.Num())
		{
			Queue.Requests.RemoveAt(0, Queue.Head, EAllowShrinking::No);
			Queue.Head = 0;
		}
	}
	HeadQueue = nullptr;

	// 4. Batches with nothing outstanding are complete. Collected first: a handler may create batches or requests.
	TArray<int32, TInlineAllocator<4>> Completed;
	for (const TPair<int32, int32>& Batch : OpenBatches)
	{
		if (Batch.Value <= 0)
		{
			Completed.Add(Batch.Key);
		}
	}
	for (const int32 BatchId : Completed)
	{
		OpenBatches.Remove(BatchId);
	}
	const double WorkMs = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - FrameStart);

	// 5. Telemetry, once per frame (a CSV stat costs about 50 ns, measured by UE5-UpdateBudget), outside WorkMs.
	CSV_CUSTOM_STAT(SpawnPacer, WorkMs, WorkMs, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, PredictedMs, LastFrameStats.PredictedMs, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, Jobs, LastFrameStats.Jobs, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, ForcedJobs, LastFrameStats.ForcedJobs, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, ColdJobs, LastFrameStats.ColdJobs, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, Pending, GetNumPending(), ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, Completed, Frame.Completed, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, Dropped, Frame.Dropped, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, Cancelled, Frame.Cancelled, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, SpawnMs, Frame.StageMs[static_cast<int32>(ESpawnPacerStage::Spawn)], ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, ConstructMs, Frame.StageMs[static_cast<int32>(ESpawnPacerStage::Construct)], ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, RegisterMs, Frame.StageMs[static_cast<int32>(ESpawnPacerStage::Register)], ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, FinishMs, Frame.StageMs[static_cast<int32>(ESpawnPacerStage::Finish)], ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, DestroyMs, Frame.StageMs[static_cast<int32>(ESpawnPacerStage::Destroy)], ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, AcquireMs, Frame.StageMs[static_cast<int32>(ESpawnPacerStage::Acquire)], ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, ReleaseMs, Frame.StageMs[static_cast<int32>(ESpawnPacerStage::Release)], ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, Parked, ParkedActors.Num(), ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT(SpawnPacer, ResetLeaks, FrameResetLeaks, ECsvCustomStatOp::Set);
	FrameResetLeaks = 0;

	// Reset after publishing, so what ends between two frames (a release taking over a half-spawned request) is counted
	// in the next frame's stats.
	Frame = FFrameCounters();

	if (CVarSpawnPacerDebug.GetValueOnGameThread() > 0)
	{
		ShowDebugLine();
	}

	for (const int32 BatchId : Completed)
	{
		CSV_EVENT(SpawnPacer, TEXT("BatchComplete %d"), BatchId);
		OnBatchComplete.Broadcast(BatchId);
		OnBatchCompleted.Broadcast(BatchId);
	}
}

void USpawnPacerSubsystem::ShowDebugLine() const
{
	if (!GEngine)
	{
		return;
	}
	// One line per world (keyed by this subsystem), replaced every frame; orange when the frame went over its budget.
	const double Budget = GetBudgetMs();
	const bool bOver = IsPacingEnabled() && LastFrameStats.SpentMs > Budget;
	const FString Line = FString::Printf(TEXT("SpawnPacer %s: %.2f / %.2f ms (predicted %.2f), %d jobs (%d forced, %d cold), %d pending, %d parked"),
		IsPacingEnabled() ? TEXT("paced") : TEXT("pass-through"), LastFrameStats.SpentMs, Budget, LastFrameStats.PredictedMs,
		LastFrameStats.Jobs, LastFrameStats.ForcedJobs, LastFrameStats.ColdJobs, GetNumPending(), ParkedActors.Num());
	GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.f, bOver ? FColor::Orange : FColor::Green, Line);
}
