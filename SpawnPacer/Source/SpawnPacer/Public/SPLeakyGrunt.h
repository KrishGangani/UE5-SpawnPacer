// P02 SpawnPacer (demo) - ASPLeakyGrunt: the seeded-defect class for SC5 (02 section 11). Used only by the reset soak.

#pragma once

#include "SPWaveActor.h"
#include "SPLeakyGrunt.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FSPLeakyUsedEvent);

/** The defect a soak run seeds: the one reset step the class skips (-SPSeedLeak=<name>; the names are the verifier's
 *  leak kinds, FSpawnPacerResetVerifier::KindName). */
UENUM()
enum class ESPSeedLeak : uint8
{
	None,               // every reset step done: the clean run (SC5's false-positive test)
	ActorProperty,      // Uses not reset
	ComponentProperty,  // the brain's health not reset
	ComponentSet,       // the runtime marker component left on the actor
	Attachment,         // the marker actor left attached
	Delegate,           // OnUsed left bound
	Tick                // the brain's tick left on
};

/**
 * A grunt whose use touches each of the six things SC5 seeds, and whose reset undoes all of them except the seeded one.
 * Only in soak runs: it is never part of a measured wave, so it can't change the benchmark workload.
 */
UCLASS()
class ASPLeakyGrunt : public ASPGrunt
{
	GENERATED_BODY()

public:
	ASPLeakyGrunt();

	/** The defect every leaky grunt in this process seeds. Set once by the director from -SPSeedLeak, before any spawn. */
	static ESPSeedLeak SeededLeak;

	/** One life's use: the brain's simulated use (damage, ammo, state, a use timer), a use count, a bound delegate, the
	 *  brain's tick switched on, a runtime component and an attached marker actor. */
	void SimulateUse();

	//~ Begin ISpawnPacerPoolable
	virtual void OnPoolReleased_Implementation() override;
	//~ End ISpawnPacerPoolable

	/** Fired by nothing: it exists so a binding can be left behind (the Delegate defect). */
	UPROPERTY(BlueprintAssignable, Category = "SpawnPacer Demo")
	FSPLeakyUsedEvent OnUsed;

private:
	UFUNCTION()
	void HandleUsed() {}

	/** Per-life use count: an actor property the reset must clear. */
	UPROPERTY(VisibleInstanceOnly, Category = "SpawnPacer Demo")
	int32 Uses = 0;

	/** Not reflected on purpose: the verifier must find these leaks through the actor's own component list and
	 *  attachments, not through a pointer of ours. The component is kept alive by the actor's component list, the marker
	 *  actor by its level. */
	TWeakObjectPtr<USceneComponent> UseMarker;
	TWeakObjectPtr<AActor> AttachedMarker;
};
