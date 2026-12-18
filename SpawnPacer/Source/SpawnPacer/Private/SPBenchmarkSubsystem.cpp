// P02 SpawnPacer (demo) - USPBenchmarkSubsystem.

#include "SPBenchmarkSubsystem.h"

#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "SPLeakyGrunt.h"
#include "SPWaveActor.h"
#include "SPWaveBrainComponent.h"
#include "SpawnPacerSubsystem.h"
#include "Stats/Stats.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SPBenchmarkSubsystem)

DEFINE_LOG_CATEGORY_STATIC(LogSPBench, Log, All);

// CSV category for the script's events: BenchStart, WaveRequested, WaveComplete, DespawnRequested, DespawnComplete,
// GCForced, BenchEnd. The analysis windows of 01 6.3 are cut at these events.
CSV_DEFINE_CATEGORY(SPBench, true);

namespace SPBench
{
	/** Share of each class in a wave (01 6.1): 30% crates, 19% grunts, 1% bosses (at least one), drones the rest
	 *  (250 / 150 / 95 / 5 in 500). Rounding goes to the cheapest class, so the heavy classes are never over-weighted. */
	constexpr int32 CratePercent = 30;
	constexpr int32 GruntPercent = 19;
	constexpr int32 BossPercent = 1;

	/** Upper bound on -SPWaveSize: far above the benchmark's 500, low enough to catch a typo. */
	constexpr int32 MaxWaveSize = 20000;

	/** Exit code of a run that can't start (invalid settings), so the batch script sees the failure at once. */
	constexpr uint8 InvalidRunExitCode = 2;

	/** The wave stands on a square grid in front of the camera: 2 m cells with up to 0.5 m jitter, 1 m above the floor. */
	constexpr double GridSpacing = 200.0;
	constexpr double GridJitter = 50.0;
	constexpr double WaveHeight = 100.0;
	const FVector WaveCenter(3000.0, 0.0, 0.0);

	/** A fixed camera 15 m behind the grid's centre and 25 m up, looking down at it. */
	const FVector CameraLocation(-1500.0, 0.0, 2500.0);
	const FRotator CameraRotation(-30.0, 0.0, 0.0);

	/** Frames to wait after BenchEnd before quitting, so the CSV profiler finishes writing its file. */
	constexpr int32 ExitDelayFrames = 3;

	/** SPP: how long the warm-up may be stretched for an unfinished pre-warm before the run fails. */
	constexpr double MaxPrewarmWaitSeconds = 10.0;

	/** S8 soak: pooled actors per class; the budget (correctness, not pacing: every step in one frame once the keys are
	 *  warm); how many leak details go into the log (the report counts all of them). */
	constexpr int32 SoakPerClass = 10;
	constexpr double SoakBudgetMs = 1000.0;
	constexpr int32 SoakLeaksLogged = 20;
}

/** Maps -SPBossSplit to a split mode by the enum's reflected names (Whole, Deferred, PerComponent; case-insensitive);
 *  unset for anything else, including the generated _MAX entry (S6 code review). */
static TOptional<ESpawnPacerSplitMode> ParseSplitMode(const FString& Name)
{
	const int64 Value = StaticEnum<ESpawnPacerSplitMode>()->GetValueByNameString(Name);
	if (Value < 0 || Value > static_cast<int64>(ESpawnPacerSplitMode::PerComponent))
	{
		return {};
	}
	return static_cast<ESpawnPacerSplitMode>(Value);
}

bool USPBenchmarkSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

USPBenchmarkSubsystem::FRunSettings USPBenchmarkSubsystem::ReadRunSettings()
{
	const TCHAR* CommandLine = FCommandLine::Get();
	FRunSettings Read;
	FParse::Value(CommandLine, TEXT("SPConfig="), Read.Config);
	FParse::Value(CommandLine, TEXT("SPCountCap="), Read.CountCap);
	FParse::Value(CommandLine, TEXT("SPBudgetMs="), Read.BudgetMs);
	FParse::Value(CommandLine, TEXT("SPBossSplit="), Read.BossSplit);
	FParse::Value(CommandLine, TEXT("SPWaveSize="), Read.WaveSize);
	FParse::Value(CommandLine, TEXT("SPWaves="), Read.Waves);
	FParse::Value(CommandLine, TEXT("SPSeed="), Read.Seed);
	FParse::Value(CommandLine, TEXT("SPWork="), Read.Work);
	FParse::Value(CommandLine, TEXT("SPWarmup="), Read.WarmupSeconds);
	FParse::Value(CommandLine, TEXT("SPCycle="), Read.CycleSeconds);
	FParse::Value(CommandLine, TEXT("SPLife="), Read.LifeSeconds);
	FParse::Value(CommandLine, TEXT("SPGCAfter="), Read.GCAfterSeconds);
	FParse::Value(CommandLine, TEXT("SPRunTag="), Read.RunTag);
	Read.bExitWhenDone = FParse::Param(CommandLine, TEXT("SPExit"));
	Read.bSpawnTimer = FParse::Param(CommandLine, TEXT("SPSpawnTimer"));
	FParse::Value(CommandLine, TEXT("SPDeviationK="), Read.DeviationK);
	FParse::Value(CommandLine, TEXT("SPSoak="), Read.SoakAcquires);
	FParse::Value(CommandLine, TEXT("SPSeedLeak="), Read.SeedLeak);
	// The tag names a file: keep it a plain file name, whatever the command line held.
	Read.RunTag = FPaths::MakeValidFileName(Read.RunTag, TEXT('_'));
	return Read;
}

TOptional<ESPBaseline> USPBenchmarkSubsystem::ParseBaseline(const FString& Config)
{
	if (Config == TEXT("B0")) { return ESPBaseline::B0; }
	if (Config == TEXT("B1")) { return ESPBaseline::B1; }
	if (Config == TEXT("B2")) { return ESPBaseline::B2; }
	if (Config == TEXT("B3")) { return ESPBaseline::B3; }
	return {};
}

bool USPBenchmarkSubsystem::IsPacerConfig(const FString& Config)
{
	return Config == TEXT("SPS") || Config == TEXT("SPP");
}

bool USPBenchmarkSubsystem::ValidateRunSettings() const
{
	bool bValid = true;
	if (!ParseBaseline(Settings.Config).IsSet() && !IsPacerConfig(Settings.Config))
	{
		UE_LOG(LogSPBench, Error, TEXT("-SPConfig=%s is not a known configuration (B0, B1, B2, B3, SPS, SPP)."), *Settings.Config);
		bValid = false;
	}
	if (!ParseSplitMode(Settings.BossSplit).IsSet())
	{
		UE_LOG(LogSPBench, Error, TEXT("-SPBossSplit=%s is not a split mode (Whole, Deferred, PerComponent)."), *Settings.BossSplit);
		bValid = false;
	}
	if (Settings.CountCap < 1 || Settings.BudgetMs <= 0.0)
	{
		UE_LOG(LogSPBench, Error, TEXT("Invalid limits: count cap %d (>= 1), budget %.3f ms (> 0)."), Settings.CountCap, Settings.BudgetMs);
		bValid = false;
	}
	if (Settings.WaveSize > SPBench::MaxWaveSize || Settings.Waves < 1 || Settings.WarmupSeconds < 0.0)
	{
		UE_LOG(LogSPBench, Error, TEXT("Invalid run: wave size %d (max %d), %d waves, warm-up %.3f s."),
			Settings.WaveSize, SPBench::MaxWaveSize, Settings.Waves, Settings.WarmupSeconds);
		bValid = false;
	}
	// Each step must come after the previous one, and the despawn and the GC must fall inside their own cycle, or the
	// windows of 01 6.3 would overlap.
	if (!(Settings.LifeSeconds > 0.0 && Settings.GCAfterSeconds >= 0.0 && Settings.LifeSeconds + Settings.GCAfterSeconds < Settings.CycleSeconds))
	{
		UE_LOG(LogSPBench, Error, TEXT("Invalid cycle: life %.3f s + GC after %.3f s must be inside the %.3f s cycle."),
			Settings.LifeSeconds, Settings.GCAfterSeconds, Settings.CycleSeconds);
		bValid = false;
	}
	return bValid;
}

void USPBenchmarkSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	Settings = ReadRunSettings();
	if (Settings.SoakAcquires > 0)
	{
		StartSoak(InWorld); // S8: no wave script, no capture
		return;
	}
	if (Settings.WaveSize <= 0)
	{
		return; // No workload requested: the world behaves like a normal empty map.
	}
	if (!ValidateRunSettings())
	{
		QuitRun(SPBench::InvalidRunExitCode); // a batch must not wait for a timeout to find out
		return;
	}

	// The enemies' set-up work is a console variable, so one value applies to every brain, whoever spawns it.
	IConsoleVariable* WorkVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("sp.Demo.BeginPlayWork"));
	if (WorkVariable && Settings.Work >= 0)
	{
		WorkVariable->Set(Settings.Work, ECVF_SetByCommandline);
	}
	const int32 EffectiveWork = WorkVariable ? WorkVariable->GetInt() : -1;

	WaveHash = BuildWave();
	if (const TOptional<ESPBaseline> Mode = ParseBaseline(Settings.Config))
	{
		Baseline = NewObject<USPBaselineSpawner>(this);
		Baseline->Configure(*Mode, Settings.CountCap, Settings.BudgetMs);
		bPoolToFill = (*Mode == ESPBaseline::B3);
	}
	else
	{
		// SPS. The demo's split modes (02 section 7): grunts Deferred, so their BeginPlay work can land in a later frame
		// than their registration; bosses PerComponent (S6; -SPBossSplit for the ablation), so their 23 parts register
		// one per job; drones and crates Whole. Until the settings of S9 exist, the director sets the rules itself.
		Pacer = InWorld.GetSubsystem<USpawnPacerSubsystem>();
		check(Pacer); // the plugin is a hard dependency of this module, and this is a Game or PIE world
		Pacer->SetBudgetMs(Settings.BudgetMs);
		if (Settings.DeviationK >= 0.0)
		{
			Pacer->GetCostModel().SetDeviationMultiplier(Settings.DeviationK); // the K sweep (Phase 8)
		}
		Pacer->SetClassRule(ASPGrunt::StaticClass(), ESpawnPacerSplitMode::Deferred);
		Pacer->SetClassRule(ASPBoss::StaticClass(), ParseSplitMode(Settings.BossSplit).GetValue()); // validated above
		Pacer->OnBatchComplete.AddUObject(this, &USPBenchmarkSubsystem::HandleBatchComplete);
		if (Settings.Config == TEXT("SPP"))
		{
			// The pool path: every class pooled with room for its share of the wave, pre-warmed now at Background
			// priority, so the warm-up (not the capture) pays for the spawns. Checked at BenchStart.
			TMap<UClass*, int32> PerClass;
			for (const FSPWaveEntry& Entry : Wave)
			{
				++PerClass.FindOrAdd(Entry.Class.Get());
			}
			for (const TPair<UClass*, int32>& Class : PerClass)
			{
				Pacer->SetClassPoolCap(Class.Key, Class.Value);
				Pacer->Prewarm(Class.Key, Class.Value);
			}
		}
	}
	Camera = InWorld.SpawnActor<ACameraActor>(SPBench::CameraLocation, SPBench::CameraRotation);
	BeginPlayTime = InWorld.GetTimeSeconds();
	Phase = ERunPhase::WarmUp;

	UE_LOG(LogSPBench, Display, TEXT("Config %s: %d waves of %d actors (seed %d, work %d), wave hash 0x%08X"),
		*Settings.Config, Settings.Waves, Wave.Num(), Settings.Seed, EffectiveWork, WaveHash);

	// The run's description goes into the CSV itself, so every capture is self-describing.
	CSV_METADATA(TEXT("SPRunTag"), *Settings.RunTag);
	CSV_METADATA(TEXT("SPConfig"), *Settings.Config);
	CSV_METADATA(TEXT("SPCountCap"), *FString::FromInt(Settings.CountCap));
	CSV_METADATA(TEXT("SPBudgetMs"), *FString::SanitizeFloat(Settings.BudgetMs));
	CSV_METADATA(TEXT("SPBossSplit"), Pacer ? *Settings.BossSplit : TEXT("n/a")); // only SpawnPacer uses it
	CSV_METADATA(TEXT("SPDeviationK"), Pacer ? *FString::SanitizeFloat(Pacer->GetCostModel().GetDeviationMultiplier()) : TEXT("n/a"));
	// sp.Enabled 0 (pass-through) is set from the command line (-ini:Engine:[ConsoleVariables]:sp.Enabled=0); recorded
	// here so a capture shows which mode it measured.
	CSV_METADATA(TEXT("SPPacing"), Pacer ? (USpawnPacerSubsystem::IsPacingEnabled() ? TEXT("on") : TEXT("pass-through")) : TEXT("n/a"));
	CSV_METADATA(TEXT("SPWaveSize"), *FString::FromInt(Wave.Num()));
	CSV_METADATA(TEXT("SPWaves"), *FString::FromInt(Settings.Waves));
	CSV_METADATA(TEXT("SPSeed"), *FString::FromInt(Settings.Seed));
	CSV_METADATA(TEXT("SPWork"), *FString::FromInt(EffectiveWork));
	CSV_METADATA(TEXT("SPWaveHash"), *FString::Printf(TEXT("0x%08X"), WaveHash));
	CSV_METADATA(TEXT("SPCycle"), *FString::SanitizeFloat(Settings.CycleSeconds));
	CSV_METADATA(TEXT("SPLife"), *FString::SanitizeFloat(Settings.LifeSeconds));
	CSV_METADATA(TEXT("SPGCAfter"), *FString::SanitizeFloat(Settings.GCAfterSeconds));
}

uint32 USPBenchmarkSubsystem::BuildWave()
{
	const int32 Count = Settings.WaveSize;
	const int32 Crates = Count * SPBench::CratePercent / 100;
	const int32 Grunts = Count * SPBench::GruntPercent / 100;
	const int32 Bosses = FMath::Min(Count - Crates - Grunts, FMath::Max(1, Count * SPBench::BossPercent / 100));
	const int32 Drones = Count - Crates - Grunts - Bosses;

	Wave.Reset(Count);
	auto AddEntries = [this](TSubclassOf<ASPWaveActor> Class, int32 Number)
	{
		for (int32 Index = 0; Index < Number; ++Index)
		{
			Wave.AddDefaulted_GetRef().Class = Class; // the transform is set below, after the shuffle
		}
	};
	AddEntries(ASPDrone::StaticClass(), Drones);
	AddEntries(ASPCrate::StaticClass(), Crates);
	AddEntries(ASPGrunt::StaticClass(), Grunts);
	AddEntries(ASPBoss::StaticClass(), Bosses);

	// Fisher-Yates shuffle with the seeded stream: the same seed always gives the same class order.
	FRandomStream Random(Settings.Seed);
	for (int32 Index = Wave.Num() - 1; Index > 0; --Index)
	{
		Wave.Swap(Index, Random.RandRange(0, Index));
	}

	// Columns along Y, rows along X; the last row may be partly filled, so rows and columns are centred separately.
	const int32 Columns = FMath::CeilToInt32(FMath::Sqrt(static_cast<double>(Count)));
	const int32 Rows = (Count + Columns - 1) / Columns;
	const double HalfX = 0.5 * SPBench::GridSpacing * (Rows - 1);
	const double HalfY = 0.5 * SPBench::GridSpacing * (Columns - 1);
	uint32 Hash = 0;
	for (int32 Index = 0; Index < Wave.Num(); ++Index)
	{
		const FVector Location(
			SPBench::WaveCenter.X + (Index / Columns) * SPBench::GridSpacing - HalfX + Random.FRandRange(-SPBench::GridJitter, SPBench::GridJitter),
			SPBench::WaveCenter.Y + (Index % Columns) * SPBench::GridSpacing - HalfY + Random.FRandRange(-SPBench::GridJitter, SPBench::GridJitter),
			SPBench::WaveHeight);
		const FRotator Rotation(0.0, Random.FRandRange(0.0, 360.0), 0.0);
		Wave[Index].Transform = FTransform(Rotation, Location);

		// Running CRC over class and placement: chaining equals one CRC over the whole list, without a buffer.
		Hash = FCrc::StrCrc32(*Wave[Index].Class->GetName(), Hash);
		Hash = FCrc::TypeCrc32(FVector3f(Location), Hash);
		Hash = FCrc::TypeCrc32(static_cast<float>(Rotation.Yaw), Hash);
	}
	return Hash;
}

void USPBenchmarkSubsystem::UpdateCamera()
{
	// Re-applied every frame: a pawn possessed later would otherwise take the view back.
	APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	if (Camera && PlayerController && PlayerController->GetViewTarget() != Camera)
	{
		PlayerController->SetViewTarget(Camera);
	}
}

void USPBenchmarkSubsystem::StepScript(double SecondsInCapture)
{
	const double InCycle = SecondsInCapture - CurrentCycle * Settings.CycleSeconds;
	const uint64 Frame = GFrameCounter;
	const double Now = GetWorld()->GetTimeSeconds();

	switch (NextStep)
	{
	case ECycleStep::RequestWave:
		if (InCycle >= 0.0)
		{
			FWaveRecord& Record = WaveRecords.AddDefaulted_GetRef();
			Record.RequestFrame = Frame;
			Record.RequestTime = Now;
			ReadyThisWave = 0;
			TimedRequest([this, &Record]()
			{
				if (Baseline)
				{
					Baseline->RequestWave(Wave);
				}
				else
				{
					RequestPacedWave(Record);
				}
			});
			CSV_EVENT(SPBench, TEXT("WaveRequested"));
			NextStep = ECycleStep::Despawn;
		}
		break;

	case ECycleStep::Despawn:
		if (InCycle >= Settings.LifeSeconds)
		{
			WaveRecords.Last().DespawnRequestFrame = Frame;
			TimedRequest([this]()
			{
				if (Baseline)
				{
					Baseline->RequestDespawn();
				}
				else
				{
					RequestPacedDespawn(WaveRecords.Last());
				}
			});
			CSV_EVENT(SPBench, TEXT("DespawnRequested"));
			NextStep = ECycleStep::ForceGC;
		}
		break;

	case ECycleStep::ForceGC:
		if (InCycle >= Settings.LifeSeconds + Settings.GCAfterSeconds)
		{
			// Arms a full purge; the engine runs it at its next garbage-collection check (end of this world tick).
			WaveRecords.Last().GCFrame = Frame;
			GEngine->ForceGarbageCollection(true);
			CSV_EVENT(SPBench, TEXT("GCForced"));
			NextStep = ECycleStep::CycleDone;
		}
		break;

	case ECycleStep::CycleDone:
		if (InCycle >= Settings.CycleSeconds)
		{
			++CurrentCycle;
			NextStep = ECycleStep::RequestWave;
		}
		break;
	}
}

void USPBenchmarkSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (Phase == ERunPhase::Idle)
	{
		return;
	}

	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	UpdateCamera();

	switch (Phase)
	{
	case ERunPhase::Soak:
		TickSoak();
		return;

	case ERunPhase::WarmUp:
		if (bPoolToFill)
		{
			// B3's pool is filled on the first warm-up frame, when the world has begun play: each actor's BeginPlay runs
			// inside its SpawnActor, so parking really comes after it (filled earlier, in OnWorldBeginPlay, BeginPlay would
			// run later and restart the parked enemies' think timers). The capture can start on the next frame at the
			// earliest, so the fill's hitch never lands in it, whatever the warm-up length.
			bPoolToFill = false;
			Baseline->FillPool(*World, Wave);
			break;
		}
		if (Now - BeginPlayTime >= Settings.WarmupSeconds)
		{
			if (Pacer && Pacer->GetNumPending() > 0)
			{
				// SPP: the pre-warm must be finished before the capture, or the first wave pays for it and pre-warmed
				// actors' BeginPlay would count as wave actors becoming ready (S7 code review). So the warm-up waits for
				// it; a pre-warm that doesn't finish in time fails the run.
				if (Now - BeginPlayTime < Settings.WarmupSeconds + SPBench::MaxPrewarmWaitSeconds)
				{
					break;
				}
				UE_LOG(LogSPBench, Error, TEXT("Pre-warm not finished %.1f s after the warm-up: %d SpawnPacer requests pending"),
					SPBench::MaxPrewarmWaitSeconds, Pacer->GetNumPending());
				Phase = ERunPhase::Done;
				QuitRun(SPBench::InvalidRunExitCode);
				break;
			}
			BenchStartTime = Now;
			Phase = ERunPhase::Capture;
			CSV_EVENT(SPBench, TEXT("BenchStart"));
			if (Settings.bSpawnTimer)
			{
				// The engine's own per-class spawn timer (non-Shipping, 01b 4): a cross-check of our per-class costs.
				GEngine->Exec(World, TEXT("spawnactortimer start"));
			}
			UE_LOG(LogSPBench, Display, TEXT("BenchStart at %.3f s"), Now);
		}
		break;

	case ERunPhase::Capture:
		if (CurrentCycle >= Settings.Waves)
		{
			// The stop request is processed at the end of this frame; the report is written next frame, outside the capture.
			CSV_EVENT(SPBench, TEXT("BenchEnd"));
			if (Settings.bSpawnTimer)
			{
				GEngine->Exec(World, TEXT("spawnactortimer stop")); // logs "<class>,<average s>,<total s>,<count>" lines
			}
			Phase = ERunPhase::Done;
			FramesSinceEnd = 0;
			UE_LOG(LogSPBench, Display, TEXT("BenchEnd after %d waves"), Settings.Waves);
			if (Pacer)
			{
				const FSpawnPacerTotals& Totals = Pacer->GetTotals();
				UE_LOG(LogSPBench, Display, TEXT("SpawnPacer totals: %d completed, %d dropped, %d cancelled"),
					Totals.Completed, Totals.Dropped, Totals.Cancelled);
			}
			break;
		}
		StepScript(Now - BenchStartTime);
		break;

	case ERunPhase::Done:
		++FramesSinceEnd;
		if (FramesSinceEnd == 1 && Settings.SoakAcquires == 0) // a soak writes its own report (WriteSoakReport)
		{
			WriteRunReport();
		}
		if (FramesSinceEnd == SPBench::ExitDelayFrames)
		{
			QuitRun(0);
		}
		break;

	default:
		break;
	}

	if (!Baseline)
	{
		return; // SPS: SpawnPacer works later in this frame (after every tick); completion comes from its callbacks
	}

	// The spawner works in the same frame as the request that triggered it (SPBaselineSpawner.h).
	Baseline->RunFrame(*World);

	// Checked after the spawner ran, so a despawn finished this frame is reported this frame.
	if (!WaveRecords.IsEmpty())
	{
		FWaveRecord& Record = WaveRecords.Last();
		if (Record.DespawnRequestFrame != 0 && Record.DespawnCompleteFrame == 0 && Baseline->IsIdle() && Baseline->GetNumLive() == 0)
		{
			Record.DespawnCompleteFrame = GFrameCounter;
			CSV_EVENT(SPBench, TEXT("DespawnComplete"));
		}
	}
}

void USPBenchmarkSubsystem::NotifyActorReady()
{
	++ReadyThisWave;
	if (WaveRecords.IsEmpty())
	{
		return; // B3's pool fill during the warm-up
	}
	FWaveRecord& Record = WaveRecords.Last();
	Record.Ready = ReadyThisWave; // kept current, so an incomplete wave still reports how many actors became ready
	if (Record.CompleteTime < 0.0 && ReadyThisWave >= Wave.Num())
	{
		Record.CompleteFrame = GFrameCounter;
		Record.CompleteTime = GetWorld()->GetTimeSeconds();
		CSV_EVENT(SPBench, TEXT("WaveComplete"));
	}
}

void USPBenchmarkSubsystem::RequestPacedWave(FWaveRecord& Record)
{
	PacedLive.Reset(Wave.Num());
	Record.PacerWaveBatch = Pacer->CreateBatch();
	const TWeakObjectPtr<USPBenchmarkSubsystem> WeakThis(this);
	for (const FSPWaveEntry& Entry : Wave)
	{
		FSpawnPacerSpawnParams Params;
		Params.Class = Entry.Class;
		Params.Transform = Entry.Transform;
		Params.BatchId = Record.PacerWaveBatch;
		Params.CollisionHandling = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; // as every baseline (05 D1)
		Params.OnSpawned = [WeakThis](AActor& Actor)
		{
			if (USPBenchmarkSubsystem* Self = WeakThis.Get())
			{
				Self->PacedLive.Add(CastChecked<ASPWaveActor>(&Actor));
			}
		};
		Pacer->RequestSpawn(MoveTemp(Params));
	}
}

void USPBenchmarkSubsystem::RequestPacedDespawn(FWaveRecord& Record)
{
	// What the wave batch hasn't spawned yet is cancelled (a half-spawned actor is destroyed by its own job), as the
	// capped baselines drop what they haven't brought in (02 section 9). Nothing to cancel once the batch is complete.
	Pacer->CancelBatch(Record.PacerWaveBatch);
	Record.PacerDespawnBatch = Pacer->CreateBatch();
	for (const TWeakObjectPtr<ASPWaveActor>& Actor : PacedLive)
	{
		Pacer->RequestRelease(Actor.Get(), ESpawnPacerPriority::Normal, Record.PacerDespawnBatch); // refuses one already gone
	}
	PacedLive.Reset();
}

void USPBenchmarkSubsystem::HandleBatchComplete(int32 BatchId)
{
	// The record that owns the batch, not simply the last one: a slow despawn may complete after the next wave began.
	for (FWaveRecord& Record : WaveRecords)
	{
		if (Record.PacerWaveBatch == BatchId)
		{
			Record.PacerWaveBatch = INDEX_NONE;
		}
		else if (Record.PacerDespawnBatch == BatchId)
		{
			Record.PacerDespawnBatch = INDEX_NONE;
		}
		else
		{
			continue;
		}
		// No actor of the wave is left once nothing of either batch is outstanding.
		if (Record.DespawnRequestFrame != 0 && Record.DespawnCompleteFrame == 0
			&& Record.PacerWaveBatch == INDEX_NONE && Record.PacerDespawnBatch == INDEX_NONE)
		{
			Record.DespawnCompleteFrame = GFrameCounter;
			CSV_EVENT(SPBench, TEXT("DespawnComplete"));
		}
		return;
	}
}

void USPBenchmarkSubsystem::TimedRequest(TFunctionRef<void()> Request)
{
	const uint64 Start = FPlatformTime::Cycles64();
	Request();
	CSV_CUSTOM_STAT(SPBench, RequestMs, FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start), ECsvCustomStatOp::Set);
}

void USPBenchmarkSubsystem::StartSoak(UWorld& InWorld)
{
	const int64 Leak = StaticEnum<ESPSeedLeak>()->GetValueByNameString(Settings.SeedLeak);
	if (Leak < 0 || Leak > static_cast<int64>(ESPSeedLeak::Tick))
	{
		UE_LOG(LogSPBench, Error, TEXT("-SPSeedLeak=%s is not a seeded defect (None, ActorProperty, ComponentProperty, ComponentSet, Attachment, Delegate, Tick)."), *Settings.SeedLeak);
		QuitRun(SPBench::InvalidRunExitCode);
		return;
	}
	ASPLeakyGrunt::SeededLeak = static_cast<ESPSeedLeak>(Leak);
	Settings.SeedLeak = StaticEnum<ESPSeedLeak>()->GetNameStringByValue(Leak); // its exact name, for the report

	Pacer = InWorld.GetSubsystem<USpawnPacerSubsystem>();
	check(Pacer);
	Pacer->SetBudgetMs(SPBench::SoakBudgetMs);
	Pacer->SetVerifyReset(true);
	Pacer->OnResetVerified.AddUObject(this, &USPBenchmarkSubsystem::HandleResetVerified);
	for (UClass* Class : { ASPDrone::StaticClass(), ASPCrate::StaticClass(), ASPGrunt::StaticClass(), ASPBoss::StaticClass(), ASPLeakyGrunt::StaticClass() })
	{
		Pacer->SetClassPoolCap(Class, SPBench::SoakPerClass);
		Pacer->Prewarm(Class, SPBench::SoakPerClass); // the fresh snapshots are taken here, before any use
	}
	Phase = ERunPhase::Soak;
	SoakStep = ESoakStep::Prewarm;
	UE_LOG(LogSPBench, Display, TEXT("Soak: %d verified acquires, %d actors per class, seeded defect %s"),
		Settings.SoakAcquires, SPBench::SoakPerClass, *Settings.SeedLeak);
}

void USPBenchmarkSubsystem::RequestSoakLives()
{
	// Every pooled actor, acquired at a grid position in front of the camera (the transform is a per-spawn parameter).
	SoakLive.Reset();
	const TWeakObjectPtr<USPBenchmarkSubsystem> WeakThis(this);
	int32 Index = 0;
	for (UClass* Class : { ASPDrone::StaticClass(), ASPCrate::StaticClass(), ASPGrunt::StaticClass(), ASPBoss::StaticClass(), ASPLeakyGrunt::StaticClass() })
	{
		for (int32 Copy = 0; Copy < SPBench::SoakPerClass; ++Copy, ++Index)
		{
			FSpawnPacerSpawnParams Params;
			Params.Class = Class;
			Params.Transform = FTransform(SPBench::WaveCenter + FVector(SPBench::GridSpacing * (Index / 10), SPBench::GridSpacing * (Index % 10), SPBench::WaveHeight));
			Params.CollisionHandling = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.OnSpawned = [WeakThis](AActor& Actor)
			{
				if (USPBenchmarkSubsystem* Self = WeakThis.Get())
				{
					Self->SoakLive.Add(CastChecked<ASPWaveActor>(&Actor));
					++Self->SoakAcquired;
				}
			};
			Pacer->RequestSpawn(MoveTemp(Params));
		}
	}
}

void USPBenchmarkSubsystem::TickSoak()
{
	if (Pacer->GetNumPending() > 0)
	{
		return; // SpawnPacer works later in this frame: act once everything asked for has happened
	}
	switch (SoakStep)
	{
	case ESoakStep::Prewarm:
	case ESoakStep::Acquire:
		if (SoakAcquired >= Settings.SoakAcquires)
		{
			WriteSoakReport();
			Phase = ERunPhase::Done; // quits a few frames later, as a wave run does
			FramesSinceEnd = 0;
			break;
		}
		RequestSoakLives();
		SoakStep = ESoakStep::Use;
		break;

	case ESoakStep::Use:
		// One life's simulated use, then release: the leaky grunts touch all six things SC5 seeds; the measured classes
		// take damage, spend ammo, change state and arm a use timer, which their correct reset must undo or clear.
		for (const TWeakObjectPtr<ASPWaveActor>& Live : SoakLive)
		{
			ASPWaveActor* Actor = Live.Get();
			if (!Actor)
			{
				continue;
			}
			if (ASPLeakyGrunt* Leaky = Cast<ASPLeakyGrunt>(Actor))
			{
				Leaky->SimulateUse();
			}
			else
			{
				Actor->GetBrain()->SimulateUse();
			}
			SoakUsed.Add(Actor);
			Pacer->RequestRelease(Actor);
		}
		SoakLive.Reset();
		SoakStep = ESoakStep::Acquire;
		break;
	}
}

void USPBenchmarkSubsystem::HandleResetVerified(AActor& Actor, const TArray<FSpawnPacerLeak>& Leaks)
{
	++SoakVerified;
	const FString Class = Actor.GetClass()->GetName();
	const bool bInjected = ASPLeakyGrunt::SeededLeak != ESPSeedLeak::None && Actor.IsA<ASPLeakyGrunt>() && SoakUsed.Contains(&Actor);
	bool bDetected = false;
	for (const FSpawnPacerLeak& Leak : Leaks)
	{
		const FString Kind = FSpawnPacerResetVerifier::KindName(Leak.Kind);
		++SoakLeaks.FindOrAdd(Class + TEXT(",") + Kind);
		bDetected |= Kind == Settings.SeedLeak;
		if (SoakLeakLogs < SPBench::SoakLeaksLogged)
		{
			++SoakLeakLogs; // Display, not Warning: a seeded run is meant to find leaks; the report is the verdict
			UE_LOG(LogSPBench, Display, TEXT("Leak %s on %s: %s fresh=[%s] now=[%s]"), *Kind, *Actor.GetName(), *Leak.Where, *Leak.Fresh, *Leak.Now);
		}
	}
	SoakInjected += bInjected ? 1 : 0;
	SoakDetected += (bInjected && bDetected) ? 1 : 0;
}

void USPBenchmarkSubsystem::WriteSoakReport() const
{
	// The functional check of SC5: a use timer armed during a life must never fire (the pool clears timers on release).
	int32 UseTimerFires = 0;
	int32 Actors = 0;
	for (const ASPWaveActor* Actor : TActorRange<ASPWaveActor>(GetWorld()))
	{
		UseTimerFires += Actor->GetBrain()->GetUseTimerFires();
		++Actors;
	}
	FString Report = FString::Printf(TEXT("# soak run=%s seedleak=%s target=%d perclass=%d\n"),
		*Settings.RunTag, *Settings.SeedLeak, Settings.SoakAcquires, SPBench::SoakPerClass);
	Report += TEXT("acquired,verified,injected,detected,actors,use_timer_fires\n");
	Report += FString::Printf(TEXT("%d,%d,%d,%d,%d,%d\n"), SoakAcquired, SoakVerified, SoakInjected, SoakDetected, Actors, UseTimerFires);
	Report += TEXT("class,kind,leaks\n");
	for (const TPair<FString, int32>& Leak : SoakLeaks)
	{
		Report += FString::Printf(TEXT("%s,%d\n"), *Leak.Key, Leak.Value);
	}
	const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SPRuns"), Settings.RunTag + TEXT("_soak.csv"));
	if (!FFileHelper::SaveStringToFile(Report, *Path))
	{
		UE_LOG(LogSPBench, Error, TEXT("Could not write the soak report to %s"), *Path);
		return;
	}
	UE_LOG(LogSPBench, Display, TEXT("Soak done: %d acquired, %d verified, seeded %s detected in %d of %d, %d use-timer firings over %d actors; report %s"),
		SoakAcquired, SoakVerified, *Settings.SeedLeak, SoakDetected, SoakInjected, UseTimerFires, Actors, *FPaths::ConvertRelativePathToFull(Path));
}

void USPBenchmarkSubsystem::WriteRunReport() const
{
	FString Report = FString::Printf(TEXT("# run=%s config=%s wavesize=%d waves=%d seed=%d wavehash=0x%08X cycle=%.3f life=%.3f gcafter=%.3f\n"),
		*Settings.RunTag, *Settings.Config, Wave.Num(), Settings.Waves, Settings.Seed, WaveHash,
		Settings.CycleSeconds, Settings.LifeSeconds, Settings.GCAfterSeconds);
	Report += TEXT("wave,request_frame,complete_frame,latency_frames,latency_ms,ready,despawn_request_frame,despawn_complete_frame,gc_frame\n");

	for (int32 Index = 0; Index < WaveRecords.Num(); ++Index)
	{
		const FWaveRecord& Record = WaveRecords[Index];
		const bool bComplete = Record.CompleteTime >= 0.0;
		Report += FString::Printf(TEXT("%d,%llu,%llu,%lld,%.3f,%d,%llu,%llu,%llu\n"), Index,
			Record.RequestFrame, Record.CompleteFrame,
			bComplete ? static_cast<int64>(Record.CompleteFrame - Record.RequestFrame) : -1LL,
			bComplete ? (Record.CompleteTime - Record.RequestTime) * 1000.0 : -1.0,
			Record.Ready, Record.DespawnRequestFrame, Record.DespawnCompleteFrame, Record.GCFrame);
	}

	const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SPRuns"), Settings.RunTag + TEXT(".csv"));
	if (FFileHelper::SaveStringToFile(Report, *Path))
	{
		UE_LOG(LogSPBench, Display, TEXT("Run report written: %s"), *FPaths::ConvertRelativePathToFull(Path));
	}
	else
	{
		UE_LOG(LogSPBench, Error, TEXT("Could not write the run report to %s"), *Path);
	}
}

void USPBenchmarkSubsystem::QuitRun(uint8 ExitCode)
{
	if (Settings.bExitWhenDone && GetWorld()->WorldType == EWorldType::Game)
	{
		Settings.bExitWhenDone = false; // request once
		// A clean exit (Force = false) only posts a quit message on Windows, and the process then returns the engine's
		// own error level, so a failure code would be lost (09 S1). A failure therefore forces the exit: the engine
		// flushes the log first and terminates with ExitCode. A finished run exits cleanly with 0.
		const bool bForce = ExitCode != 0;
		FPlatformMisc::RequestExitWithStatus(bForce, ExitCode, TEXT("USPBenchmarkSubsystem"));
	}
}

TStatId USPBenchmarkSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USPBenchmarkSubsystem, STATGROUP_Tickables);
}
