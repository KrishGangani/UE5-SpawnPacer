// P02 SpawnPacer (showcase) - ASPShowcaseDirector.

#include "SPShowcaseDirector.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "SPWaveActor.h"
#include "SpawnPacerSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SPShowcaseDirector)

DEFINE_LOG_CATEGORY_STATIC(LogSPShowcase, Log, All);

namespace SPShowcase
{
	/** Random candidates tried per requested actor before the layout gives up (dart throwing; 30 is the usual choice). */
	constexpr int32 AttemptsPerActor = 30;

	/** A new actor starts at this share of its size and grows to 1 (PopSeconds). */
	constexpr double PopStartScale = 0.35;

	const TCHAR* ModeName(ESPShowcaseMode Mode)
	{
		switch (Mode)
		{
		case ESPShowcaseMode::Burst:  return TEXT("Burst");
		case ESPShowcaseMode::Paced:  return TEXT("Paced");
		default:                      return TEXT("Pooled");
		}
	}
}

ASPShowcaseDirector::ASPShowcaseDirector()
{
	// Ticks for the timeline and the short grow-in of new actors; both are a few comparisons per frame.
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ASPShowcaseDirector::BeginPlay()
{
	Super::BeginPlay();

	const TCHAR* CommandLine = FCommandLine::Get();
	FString ModeText;
	if (FParse::Value(CommandLine, TEXT("SPShowcaseMode="), ModeText))
	{
		StartMode = ModeText == TEXT("Burst") ? ESPShowcaseMode::Burst : ModeText == TEXT("Pooled") ? ESPShowcaseMode::Pooled : ESPShowcaseMode::Paced;
	}
	FParse::Value(CommandLine, TEXT("SPShowcaseWavesPerMode="), WavesPerMode);
	FParse::Value(CommandLine, TEXT("SPShowcaseWarmupWaves="), WarmupWaves);
	FParse::Value(CommandLine, TEXT("SPShowcaseCount="), WaveSize);
	FParse::Value(CommandLine, TEXT("SPShowcaseFirstWave="), FirstWaveSeconds);
	FParse::Value(CommandLine, TEXT("SPShowcaseCycle="), CycleSeconds);
	FParse::Value(CommandLine, TEXT("SPShowcaseLife="), LifeSeconds);
	bHold = bHold || FParse::Param(CommandLine, TEXT("SPShowcaseHold"));

	Pacer = GetWorld()->GetSubsystem<USpawnPacerSubsystem>();
	if (!Pacer)
	{
		SetActorTickEnabled(false);
		return; // not a game world: nothing to run
	}
	BuildLayout();
	UE_LOG(LogSPShowcase, Display, TEXT("Showcase: %d of %d places (seed %d), start mode %s, %d waves per mode after %d warm-up waves."),
		Spots.Num(), WaveSize, Seed, SPShowcase::ModeName(StartMode), WavesPerMode, WarmupWaves);
	if (Spots.IsEmpty())
	{
		SetActorTickEnabled(false);
		return; // nothing to bring in: no tick, and sp.Enabled is left alone
	}

	// The benchmark's own split rules (SPBenchmarkSubsystem.cpp, SPS): a grunt's BeginPlay work may land in a later frame
	// than its registration; a boss's 23 parts register one per job.
	Pacer->SetClassRule(ASPGrunt::StaticClass(), ESpawnPacerSplitMode::Deferred);
	Pacer->SetClassRule(ASPBoss::StaticClass(), ESpawnPacerSplitMode::PerComponent);
	BatchCompleteHandle = Pacer->OnBatchComplete.AddUObject(this, &ASPShowcaseDirector::HandleBatchComplete);
	if (const IConsoleVariable* Enabled = IConsoleManager::Get().FindConsoleVariable(TEXT("sp.Enabled")))
	{
		EnabledAtStart = Enabled->GetInt(); // ApplyMode changes it for the whole process; EndPlay puts it back
	}
	ApplyMode(ModeOfCycle(0));
}

void ASPShowcaseDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Pacer)
	{
		Pacer->OnBatchComplete.Remove(BatchCompleteHandle);
		Pacer->CancelBatch(WaveBatch); // a wave still arriving would arrive undressed, with nobody left to release it
	}
	if (EnabledAtStart != INDEX_NONE)
	{
		if (IConsoleVariable* Enabled = IConsoleManager::Get().FindConsoleVariable(TEXT("sp.Enabled")))
		{
			Enabled->Set(EnabledAtStart, ECVF_SetByCode); // the cvar outlives this world (an editor session after PIE)
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ASPShowcaseDirector::BuildLayout()
{
	Spots.Reset();
	double TotalWeight = 0.0;
	for (const FSPShowcaseLook& Look : Looks)
	{
		TotalWeight += (Look.ActorClass && !Look.Parts.IsEmpty()) ? Look.Weight : 0.0;
	}
	if (WaveSize <= 0 || TotalWeight <= 0.0 || AreaHalfSize.X <= 0.0 || AreaHalfSize.Y <= 0.0)
	{
		return;
	}

	struct FPoint
	{
		FVector2D Position;
		double Radius;
		int32 Look;
	};
	TArray<FPoint> Points;
	Points.Reserve(WaveSize);
	FRandomStream Random(Seed);
	// Every attempt is used, even after WaveSize points: the area fills up, and the WaveSize points nearest the landing
	// point are kept below, so the wave is a fan round that point and not a filled rectangle.
	const int32 MaxAttempts = WaveSize * SPShowcase::AttemptsPerActor;
	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		// The look first (its radius decides what "too close" means), then a place for it.
		double Pick = Random.FRand() * TotalWeight;
		int32 LookIndex = INDEX_NONE;
		for (int32 Index = 0; Index < Looks.Num(); ++Index)
		{
			const FSPShowcaseLook& Look = Looks[Index];
			if (Look.ActorClass && !Look.Parts.IsEmpty() && Look.Weight > 0.f)
			{
				LookIndex = Index;
				Pick -= Look.Weight;
				if (Pick <= 0.0)
				{
					break;
				}
			}
		}
		const FPoint Candidate{ FVector2D(Random.FRandRange(-AreaHalfSize.X, AreaHalfSize.X), Random.FRandRange(-AreaHalfSize.Y, AreaHalfSize.Y)),
			Looks[LookIndex].Radius, LookIndex };

		bool bFree = true;
		for (const FVector& KeepOut : KeepOuts)
		{
			if (FVector2D::DistSquared(FVector2D(KeepOut.X, KeepOut.Y), Candidate.Position) < FMath::Square(KeepOut.Z + Candidate.Radius))
			{
				bFree = false;
				break;
			}
		}
		// A few hundred points, once per run: a plain loop over the points so far is enough (no grid).
		for (int32 Index = 0; bFree && Index < Points.Num(); ++Index)
		{
			bFree = FVector2D::DistSquared(Points[Index].Position, Candidate.Position) >= FMath::Square(Points[Index].Radius + Candidate.Radius);
		}
		if (bFree)
		{
			Points.Add(Candidate);
		}
	}

	// Request order = arrival order: nearest to the landing point first.
	Points.Sort([this](const FPoint& A, const FPoint& B)
	{
		return FVector2D::DistSquared(A.Position, LandingPoint) < FVector2D::DistSquared(B.Position, LandingPoint);
	});
	Points.SetNum(FMath::Min(Points.Num(), WaveSize));

	const FTransform Area(GetActorRotation(), GetActorLocation());
	Spots.Reserve(Points.Num());
	for (const FPoint& Point : Points)
	{
		// A spawn multiplies the request's scale with the class's own root scale (Actor.cpp:4312-4321; the pool places a
		// reused actor the same way). The props are modelled at full size, so the request asks for the inverse.
		const USceneComponent* ClassRoot = Looks[Point.Look].ActorClass.GetDefaultObject()->GetRootComponent();
		const FVector ClassScale = ClassRoot ? ClassRoot->GetRelativeScale3D() : FVector::OneVector;
		const FTransform Local(FRotator(0.0, Random.FRandRange(0.0, 360.0), 0.0), FVector(Point.Position, 0.0), FVector::OneVector / ClassScale);
		Spots.Add(FSpot{ Local * Area, Point.Look });
	}
}

ESPShowcaseMode ASPShowcaseDirector::ModeOfCycle(int32 InCycle) const
{
	if (WavesPerMode <= 0)
	{
		return StartMode;
	}
	const int32 Step = FMath::Max(0, InCycle - WarmupWaves) / WavesPerMode;
	return Step == 0 ? ESPShowcaseMode::Burst : Step == 1 ? ESPShowcaseMode::Paced : ESPShowcaseMode::Pooled;
}

void ASPShowcaseDirector::ApplyMode(ESPShowcaseMode NewMode)
{
	Mode = NewMode;
	if (IConsoleVariable* Enabled = IConsoleManager::Get().FindConsoleVariable(TEXT("sp.Enabled")))
	{
		// Set by code: it outranks an -ini value the run started with.
		Enabled->Set(Mode == ESPShowcaseMode::Burst ? 0 : 1, ECVF_SetByCode);
	}
	if (Mode == ESPShowcaseMode::Pooled && !bPoolsSetUp)
	{
		// Room for each class's share of the wave. From now on releases are parked, and spawns are served from the pool.
		TMap<UClass*, int32> PerClass;
		for (const FSpot& Spot : Spots)
		{
			++PerClass.FindOrAdd(Looks[Spot.Look].ActorClass.Get());
		}
		for (const TPair<UClass*, int32>& Class : PerClass)
		{
			Pacer->SetClassPoolCap(Class.Key, Class.Value);
			if (Live.IsEmpty())
			{
				Pacer->Prewarm(Class.Key, Class.Value); // nothing to park yet: fill the pool in the background
			}
		}
		bPoolsSetUp = true;
	}
	UE_LOG(LogSPShowcase, Display, TEXT("Showcase: mode -> %s at %.2f s"), SPShowcase::ModeName(Mode), GetWorld()->GetTimeSeconds());
}

void ASPShowcaseDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Pacer || Spots.IsEmpty())
	{
		return;
	}

	// The application's frame delta, not the world's (which is clamped and scaled): in a real-time run it is the real
	// length of a frame, and a hitch is a long real frame. With a fixed time step (Movie Render Queue, -benchmark) it is
	// the fixed step, so the number means something only in a real-time run. This frame's delta is the length of the
	// frame before it, so the frame a wave completed in is seen one tick later (the tail frame).
	if (bEntering || bEntryTail)
	{
		EntryWorstFrameMs = FMath::Max(EntryWorstFrameMs, FApp::GetDeltaTime() * 1000.0);
		if (bEntering)
		{
			++EntryFrames;
		}
		else
		{
			bEntryTail = false;
			UE_LOG(LogSPShowcase, Display, TEXT("Showcase: wave %d entered (%s): %d actors in %d frames, %.0f ms, worst frame %.1f ms"),
				Cycle, SPShowcase::ModeName(Mode), Live.Num(), EntryFrames, EntryMs, EntryWorstFrameMs);
		}
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const double InCycle = Now - (FirstWaveSeconds + static_cast<double>(Cycle) * CycleSeconds);
	if (!bWaveRequested && InCycle >= 0.0)
	{
		RequestWave();
	}
	else if (bWaveRequested && !bReleaseRequested && !bHold && InCycle >= LifeSeconds)
	{
		RequestRelease();
	}
	else if (bReleaseRequested && ReleaseBatch == INDEX_NONE && InCycle >= CycleSeconds)
	{
		++Cycle;
		bWaveRequested = bReleaseRequested = false;
	}

	// New actors grow to full size. Presentation only; a few actors per frame.
	for (int32 Index = Growing.Num() - 1; Index >= 0; --Index)
	{
		AActor* Actor = Growing[Index].Key.Get();
		const double Alpha = PopSeconds > 0.f ? (Now - Growing[Index].Value) / PopSeconds : 1.0;
		if (Actor)
		{
			Actor->SetActorScale3D(FVector(FMath::InterpEaseOut(SPShowcase::PopStartScale, 1.0, FMath::Clamp(Alpha, 0.0, 1.0), 2.0)));
		}
		if (!Actor || Alpha >= 1.0)
		{
			Growing.RemoveAtSwap(Index);
		}
	}

	ShowStatusLine();
}

void ASPShowcaseDirector::RequestWave()
{
	if (ModeOfCycle(Cycle) != Mode)
	{
		ApplyMode(ModeOfCycle(Cycle));
	}
	bWaveRequested = true;
	bEntering = true;
	EntryStartSeconds = FPlatformTime::Seconds();
	EntryMs = EntryWorstFrameMs = 0.0;
	EntryFrames = 1; // the request's own frame; Tick counts the ones after it
	Live.Reset(Spots.Num());
	WaveBatch = Pacer->CreateBatch();

	const TWeakObjectPtr<ASPShowcaseDirector> WeakThis(this);
	for (const FSpot& Spot : Spots)
	{
		FSpawnPacerSpawnParams Params;
		Params.Class = Looks[Spot.Look].ActorClass;
		Params.Transform = Spot.Transform;
		Params.BatchId = WaveBatch;
		Params.CollisionHandling = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; // as the benchmark
		const int32 LookIndex = Spot.Look;
		Params.Initialize = [WeakThis, LookIndex](AActor& Actor)
		{
			if (const ASPShowcaseDirector* Self = WeakThis.Get())
			{
				Self->Dress(Actor, Self->Looks[LookIndex]);
			}
		};
		Params.OnSpawned = [WeakThis](AActor& Actor)
		{
			if (ASPShowcaseDirector* Self = WeakThis.Get())
			{
				Self->Live.Add(&Actor);
				if (Self->PopSeconds > 0.f)
				{
					Actor.SetActorScale3D(FVector(SPShowcase::PopStartScale));
					Self->Growing.Emplace(&Actor, Self->GetWorld()->GetTimeSeconds());
				}
			}
		};
		Pacer->RequestSpawn(MoveTemp(Params));
	}
	UE_LOG(LogSPShowcase, Display, TEXT("Showcase: wave %d requested (%s, %d actors) at %.2f s"),
		Cycle, SPShowcase::ModeName(Mode), Spots.Num(), GetWorld()->GetTimeSeconds());
}

void ASPShowcaseDirector::RequestRelease()
{
	// The next wave's mode decides what a release does: before the first Pooled wave, this wave is parked, not destroyed.
	if (ModeOfCycle(Cycle + 1) == ESPShowcaseMode::Pooled && Mode != ESPShowcaseMode::Burst)
	{
		ApplyMode(ESPShowcaseMode::Pooled);
	}
	bReleaseRequested = true;
	Growing.Reset();
	Pacer->CancelBatch(WaveBatch); // what hasn't arrived yet never will
	ReleaseBatch = Pacer->CreateBatch();
	for (const TWeakObjectPtr<AActor>& Actor : Live)
	{
		Pacer->RequestRelease(Actor.Get(), ESpawnPacerPriority::Normal, ReleaseBatch); // refuses one already gone
	}
	Live.Reset();
	UE_LOG(LogSPShowcase, Display, TEXT("Showcase: wave %d release requested (%s) at %.2f s"),
		Cycle, SPShowcase::ModeName(Mode), GetWorld()->GetTimeSeconds());
}

void ASPShowcaseDirector::HandleBatchComplete(int32 BatchId)
{
	if (BatchId == WaveBatch && bEntering)
	{
		bEntering = false;
		bEntryTail = true; // the next Tick sees how long this frame took, then logs the wave
		EntryMs = (FPlatformTime::Seconds() - EntryStartSeconds) * 1000.0;
	}
	else if (BatchId == ReleaseBatch)
	{
		ReleaseBatch = INDEX_NONE;
		// One full collection once the wave has left, as the benchmark forces one per cycle: the destroyed actors are
		// freed now, not whenever the engine's own timer next fires.
		GEngine->ForceGarbageCollection(true);
		UE_LOG(LogSPShowcase, Display, TEXT("Showcase: wave %d left at %.2f s"), Cycle, GetWorld()->GetTimeSeconds());
	}
}

void ASPShowcaseDirector::Dress(AActor& Actor, const FSPShowcaseLook& Look) const
{
	// The class's mesh components: the root first, then its children by name (Part00, Part01, ...), which is the order
	// they were created in (ASPWaveActor::BuildBody).
	TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);
	Meshes.Sort([&Actor](const UStaticMeshComponent& A, const UStaticMeshComponent& B)
	{
		const bool bRootA = &A == Actor.GetRootComponent();
		const bool bRootB = &B == Actor.GetRootComponent();
		return bRootA != bRootB ? bRootA : A.GetFName().LexicalLess(B.GetFName());
	});
	for (int32 Index = 0; Index < Meshes.Num(); ++Index)
	{
		UStaticMeshComponent* Mesh = Meshes[Index];
		if (!Look.Parts.IsValidIndex(Index))
		{
			Mesh->SetStaticMesh(nullptr); // more components than props: this one shows nothing
			continue;
		}
		const FSPShowcasePart& Part = Look.Parts[Index];
		Mesh->SetStaticMesh(Part.Mesh);
		Mesh->EmptyOverrideMaterials(); // a reused actor may have worn another look
		for (int32 Slot = 0; Slot < Part.Materials.Num(); ++Slot)
		{
			if (Part.Materials[Slot])
			{
				Mesh->SetMaterial(Slot, Part.Materials[Slot]);
			}
		}
		Mesh->SetCastShadow(true); // the benchmark's cubes cast none
		if (Index > 0)
		{
			Mesh->SetRelativeTransform(Part.Transform);
		}
	}
}

void ASPShowcaseDirector::ShowStatusLine() const
{
	static const IConsoleVariable* Debug = IConsoleManager::Get().FindConsoleVariable(TEXT("sp.Debug"));
	if (!GEngine || !Debug || Debug->GetInt() == 0)
	{
		return;
	}
	FString Line = FString::Printf(TEXT("Showcase wave %d, %s: %d actors"), Cycle, SPShowcase::ModeName(Mode), Spots.Num());
	if (bEntering)
	{
		Line += FString::Printf(TEXT(", entering (%d here)"), Live.Num());
	}
	else if (!bEntryTail && EntryFrames > 0)
	{
		Line += FString::Printf(TEXT(", entered in %d frames, worst frame %.1f ms"), EntryFrames, EntryWorstFrameMs);
	}
	// Keyed by this actor: one line, replaced every frame, next to SpawnPacer's own sp.Debug line.
	GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.f, FColor::White, Line);
}
