// P02 SpawnPacer (showcase) - brings waves of dressed benchmark actors into the Showcase map. Media only: no benchmark uses it.

#pragma once

#include "GameFramework/Actor.h"
#include "SPShowcaseDirector.generated.h"

class ASPWaveActor;
class UMaterialInterface;
class UStaticMesh;
class USpawnPacerSubsystem;

/** How a showcase wave enters and leaves. Every mode goes through USpawnPacerSubsystem; only its switches differ. */
UENUM(BlueprintType)
enum class ESPShowcaseMode : uint8
{
	Burst,   // sp.Enabled 0: pass-through, every job runs in the frame it is requested (the "before")
	Paced,   // sp.Enabled 1, nothing pooled: the spawn path under the frame budget
	Pooled   // sp.Enabled 1, every class pooled: waves are acquired from parked actors and parked again
};

/** One mesh component of a dressed wave actor: which prop it shows and where it sits. */
USTRUCT(BlueprintType)
struct FSPShowcasePart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Showcase")
	TObjectPtr<UStaticMesh> Mesh;

	/** Relative to the actor. Ignored for the first part: that one dresses the root, which sits at the spawn point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Showcase")
	FTransform Transform;

	/** Optional material per mesh slot; an empty entry keeps the mesh's own material. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Showcase")
	TArray<TObjectPtr<UMaterialInterface>> Materials;
};

/** One way to dress one benchmark class: a prop for its root and for each of its child meshes, in name order. */
USTRUCT(BlueprintType)
struct FSPShowcaseLook
{
	GENERATED_BODY()

	/** The benchmark class that is spawned (ASPCrate: 3 meshes, ASPGrunt: 6, ASPBoss: 24). Its code is unchanged. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Showcase")
	TSubclassOf<ASPWaveActor> ActorClass;

	/** Parts[0] dresses the root. A class with more meshes than parts keeps the extra ones empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Showcase")
	TArray<FSPShowcasePart> Parts;

	/** Ground radius the dressed actor needs, in cm. Two actors are placed at least the sum of their radii apart. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Showcase", meta = (ClampMin = "1"))
	float Radius = 80.f;

	/** How often this look is chosen, relative to the other looks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Showcase", meta = (ClampMin = "0"))
	float Weight = 1.f;
};

/**
 * Runs waves of content through SpawnPacer in the hand-dressed Showcase map. The actors are the benchmark's own classes
 * (ASPWaveActor subclasses, with their brain, timers and BeginPlay work); this director only gives their mesh components
 * props to show (FSpawnPacerSpawnParams::Initialize) and decides where they stand. It measures nothing that is reported.
 *
 * A placed actor rather than a subsystem: the area, the props and the timing belong to this one map and are saved with
 * it (the scene-build script sets them). The benchmark world has no authored map, so nothing places this actor there.
 *
 * Layout: dart throwing fills a rectangle in this actor's local XY plane (so a tilted director puts the wave on a
 * slope), each point with its look's radius, none inside a keep-out circle. The points are then ordered by distance
 * from LandingPoint and the nearest WaveSize are kept: a fan round that point. Requests keep their order in SpawnPacer,
 * so a paced wave visibly spreads out from the landing point.
 *
 * Timeline (world time): cycle c starts at FirstWaveSeconds + c x CycleSeconds with one batch of spawn requests; after
 * LifeSeconds one batch of releases; when that batch completes, one forced garbage collection (as the benchmark does).
 * The first WarmupWaves cycles and the next WavesPerMode run as Burst, the following WavesPerMode as Paced, the rest as
 * Pooled; WavesPerMode 0 keeps StartMode for ever. Every step is logged with its time (the capture script reads the log).
 *
 * Command line (optional, for the render and capture scripts):
 *   -SPShowcaseMode=Burst|Paced|Pooled   StartMode
 *   -SPShowcaseWavesPerMode=N            WavesPerMode
 *   -SPShowcaseWarmupWaves=N             WarmupWaves
 *   -SPShowcaseCount=N                   WaveSize
 *   -SPShowcaseFirstWave=SEC             FirstWaveSeconds
 *   -SPShowcaseCycle=SEC  -SPShowcaseLife=SEC
 *   -SPShowcaseHold                      one wave that never leaves (stills and single camera moves)
 */
UCLASS()
class ASPShowcaseDirector : public AActor
{
	GENERATED_BODY()

public:
	ASPShowcaseDirector();

	//~ Begin AActor
	virtual void Tick(float DeltaSeconds) override;
	//~ End AActor

protected:
	//~ Begin AActor
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~ End AActor

private:
	/** One place of the layout: where, and dressed as which look. */
	struct FSpot
	{
		FTransform Transform;
		int32 Look = INDEX_NONE;
	};

	/** Fills Spots: the WaveSize places nearest LandingPoint, nearest first. */
	void BuildLayout();

	/** The mode cycle Cycle runs in. */
	ESPShowcaseMode ModeOfCycle(int32 Cycle) const;

	/** Sets sp.Enabled for the mode and, for Pooled, gives every class a pool that holds its share of the wave. */
	void ApplyMode(ESPShowcaseMode Mode);

	void RequestWave();
	void RequestRelease();
	void HandleBatchComplete(int32 BatchId);

	/** Gives the actor's mesh components the look's props. Runs as the request's Initialize: before BeginPlay on a
	 *  fresh spawn, after OnPoolAcquired on a reuse. */
	void Dress(AActor& Actor, const FSPShowcaseLook& Look) const;

	/** The on-screen line (with sp.Debug on): mode, wave and the last wave's entry time. Illustrative numbers. */
	void ShowStatusLine() const;

	// --- The wave -----------------------------------------------------------------------------------------------------------

	/** Ways to dress the benchmark classes; each place of the layout gets one, chosen by Weight. */
	UPROPERTY(EditAnywhere, Category = "Showcase")
	TArray<FSPShowcaseLook> Looks;

	/** Actors per wave. The area may hold fewer: the log then says how many fitted. */
	UPROPERTY(EditAnywhere, Category = "Showcase", meta = (ClampMin = "0"))
	int32 WaveSize = 400;

	/** Half the size of the rectangle the wave may use, in this actor's local X and Y, in cm. */
	UPROPERTY(EditAnywhere, Category = "Showcase")
	FVector2D AreaHalfSize = FVector2D(1500.0, 3000.0);

	/** Circles no actor is placed in (local X, local Y, radius in cm): the hand-placed props of the map. */
	UPROPERTY(EditAnywhere, Category = "Showcase")
	TArray<FVector> KeepOuts;

	/** Local point the wave spreads out from. */
	UPROPERTY(EditAnywhere, Category = "Showcase")
	FVector2D LandingPoint = FVector2D::ZeroVector;

	/** Layout seed: the same seed gives the same places, looks and rotations. */
	UPROPERTY(EditAnywhere, Category = "Showcase")
	int32 Seed = 1;

	// --- The timeline -------------------------------------------------------------------------------------------------------

	UPROPERTY(EditAnywhere, Category = "Showcase")
	ESPShowcaseMode StartMode = ESPShowcaseMode::Paced;

	/** Waves per mode before the next one (Burst, Paced, Pooled); 0 = StartMode for ever. */
	UPROPERTY(EditAnywhere, Category = "Showcase", meta = (ClampMin = "0"))
	int32 WavesPerMode = 0;

	/** Extra Burst waves first (only with WavesPerMode): shaders, shadows and the cost model see every prop once. */
	UPROPERTY(EditAnywhere, Category = "Showcase", meta = (ClampMin = "0"))
	int32 WarmupWaves = 0;

	UPROPERTY(EditAnywhere, Category = "Showcase", meta = (ClampMin = "0"))
	float FirstWaveSeconds = 2.f;

	UPROPERTY(EditAnywhere, Category = "Showcase", meta = (ClampMin = "1"))
	float CycleSeconds = 10.f;

	/** Seconds from a wave's request to its release. */
	UPROPERTY(EditAnywhere, Category = "Showcase", meta = (ClampMin = "0"))
	float LifeSeconds = 6.f;

	/** One wave that never leaves. */
	UPROPERTY(EditAnywhere, Category = "Showcase")
	bool bHold = false;

	/** Seconds a new actor takes to grow to its full size (0 = it appears at full size). Presentation only. */
	UPROPERTY(EditAnywhere, Category = "Showcase", meta = (ClampMin = "0"))
	float PopSeconds = 0.3f;

	// --- Run state ----------------------------------------------------------------------------------------------------------

	TArray<FSpot> Spots;

	UPROPERTY(Transient)
	TObjectPtr<USpawnPacerSubsystem> Pacer;

	/** The current wave's actors, in the order they arrived. */
	TArray<TWeakObjectPtr<AActor>> Live;

	/** Actors still growing to full size, with the world time they arrived. */
	TArray<TPair<TWeakObjectPtr<AActor>, double>> Growing;

	ESPShowcaseMode Mode = ESPShowcaseMode::Paced;
	int32 Cycle = 0;
	bool bWaveRequested = false;
	bool bReleaseRequested = false;
	bool bPoolsSetUp = false;
	int32 WaveBatch = INDEX_NONE;
	int32 ReleaseBatch = INDEX_NONE;

	/** sp.Enabled as it was before this actor changed it (INDEX_NONE: never changed). EndPlay restores it. */
	int32 EnabledAtStart = INDEX_NONE;

	/** Frame-delta numbers (real time in a real-time run) of the wave that is entering (or the last one that did): for the log and the on-screen line. */
	double EntryStartSeconds = 0.0;
	double EntryMs = 0.0;
	double EntryWorstFrameMs = 0.0;
	int32 EntryFrames = 0;
	bool bEntering = false;
	bool bEntryTail = false;   // the wave completed last frame; its last frame's length arrives with this Tick

	FDelegateHandle BatchCompleteHandle;
};
