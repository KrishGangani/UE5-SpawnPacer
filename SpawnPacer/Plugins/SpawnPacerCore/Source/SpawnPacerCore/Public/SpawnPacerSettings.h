// SpawnPacerCore - Project Settings: the budget, the cost model's K, the verifier switch and the per-class rules (S9).

#pragma once

#include "Engine/DeveloperSettings.h"
#include "SpawnPacerSettings.generated.h"

class AActor;

/** How a class's spawn is cut into jobs (02 section 2). Set per class in the settings or with SetClassRule; default Whole. */
UENUM(BlueprintType)
enum class ESpawnPacerSplitMode : uint8
{
	Whole,       // one Spawn job: SpawnActor, everything in one go
	Deferred,    // a Construct job (SpawnActor deferred: construction + native registration), then a Finish job
	             // (FinishSpawning: construction script, initialisation, BeginPlay), possibly in a later frame
	PerComponent // like Deferred, but the native non-root scene components are held back from the Construct job and
	             // registered one per Register job (parent first), all before the Finish job (01b #3, #4). Limits:
	             // native components only (a Blueprint's construction-script components are made inside Finish,
	             // 01b #5); and AActor::PostRegisterAllComponents runs in the Construct job, before the held-back
	             // components register, so a class that reads its parts there must stay Whole or Deferred
};

/** One class's rule (02 section 4.1): how its spawns are split, how many of it may be parked, what the verifier ignores. */
USTRUCT(BlueprintType)
struct FSpawnPacerClassRule
{
	GENERATED_BODY()

	/** The exact class the rule applies to (not its subclasses). Soft, so the settings don't load every listed class
	 *  when the engine starts; resolved when a world's SpawnPacer subsystem starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpawnPacer")
	TSoftClassPtr<AActor> Class;

	/** Whole is the safe default. Deferred or PerComponent let one spawn span frames; a Blueprint class's construction-
	 *  script components can't be split, so PerComponent splits only its native components. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpawnPacer")
	ESpawnPacerSplitMode SplitMode = ESpawnPacerSplitMode::Whole;

	/** Parked actors kept for reuse; 0 = not pooled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpawnPacer", meta = (ClampMin = "0"))
	int32 PoolCap = 0;

	/** Property names the reset verifier never compares for this class: its per-spawn parameters (02 section 11). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpawnPacer")
	TArray<FName> VerifierIgnore;
};

/**
 * Project Settings > Game > Spawn Pacer, saved in Config/DefaultGame.ini under [/Script/SpawnPacerCore.SpawnPacerSettings].
 * Read once when a world's SpawnPacer subsystem starts; the sp.* console variables override the budget, the pacing and
 * the verifier at any time (SpawnPacerSubsystem.cpp).
 */
UCLASS(MinimalAPI, config = Game, defaultconfig, meta = (DisplayName = "Spawn Pacer"))
class USpawnPacerSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Game-thread time per frame (ms) for spawn, pool and destroy jobs. A frame's first job always runs, so a job larger
	 *  than the budget can't block its queue; it is counted as forced (02 section 2). */
	UPROPERTY(config, EditAnywhere, Category = "Budget", meta = (ClampMin = "0"))
	float BudgetMs = 2.f;

	/** K in the prediction mean + K x deviation (02 section 7). Larger: fewer overruns, more latency. */
	UPROPERTY(config, EditAnywhere, Category = "Budget", meta = (ClampMin = "0"))
	float DeviationMultiplier = 2.f;

	/** Check every reused actor against its fresh snapshot (02 section 11). Costs a text export of every property per
	 *  acquire: for soak tests, not for timing runs or a shipped game. */
	UPROPERTY(config, EditAnywhere, Category = "Pool")
	bool bVerifyReset = false;

	/** Per-class rules; a class without one is spawned Whole and not pooled. */
	UPROPERTY(config, EditAnywhere, Category = "Classes")
	TArray<FSpawnPacerClassRule> ClassRules;
};
