// P02 SpawnPacer (demo) - ASPLeakyGrunt.

#include "SPLeakyGrunt.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "SPWaveBrainComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(SPLeakyGrunt)

ESPSeedLeak ASPLeakyGrunt::SeededLeak = ESPSeedLeak::None;

ASPLeakyGrunt::ASPLeakyGrunt()
{
	// The brain may tick in this class (not in the measured ones), but starts switched off: the Tick defect is a tick
	// switched on during use and left on.
	GetBrain()->PrimaryComponentTick.bCanEverTick = true;
	GetBrain()->PrimaryComponentTick.bStartWithTickEnabled = false;
}

void ASPLeakyGrunt::SimulateUse()
{
	GetBrain()->SimulateUse();
	++Uses;
	OnUsed.AddUniqueDynamic(this, &ASPLeakyGrunt::HandleUsed); // unique: a leaked binding isn't duplicated every life
	GetBrain()->SetComponentTickEnabled(true);

	// A runtime component (a new name each life, so a leaked one stays visible as an extra component).
	USceneComponent* Marker = NewObject<USceneComponent>(this);
	Marker->SetupAttachment(GetRootComponent());
	Marker->RegisterComponent();
	AddInstanceComponent(Marker);
	UseMarker = Marker;

	// An attached actor (a picked-up item, a decal, a status effect in a real game).
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AActor* Attached = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), GetActorTransform(), Parameters))
	{
		USceneComponent* MarkerRoot = NewObject<USceneComponent>(Attached); // a plain AActor has no root to attach by
		Attached->SetRootComponent(MarkerRoot);
		MarkerRoot->RegisterComponent();
		Attached->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		AttachedMarker = Attached;
	}
}

void ASPLeakyGrunt::OnPoolReleased_Implementation()
{
	const float UsedHealth = GetBrain()->GetHealth();
	Super::OnPoolReleased_Implementation(); // the think timer and the brain's gameplay state (ASPWaveActor)
	if (SeededLeak == ESPSeedLeak::ComponentProperty)
	{
		GetBrain()->ApplyDamage(GetBrain()->GetHealth() - UsedHealth); // health back to its used value: as if never reset
	}
	if (SeededLeak != ESPSeedLeak::ActorProperty)
	{
		Uses = 0;
	}
	if (SeededLeak != ESPSeedLeak::Delegate)
	{
		OnUsed.Clear();
	}
	if (SeededLeak != ESPSeedLeak::Tick)
	{
		GetBrain()->SetComponentTickEnabled(false);
	}
	if (USceneComponent* Marker = UseMarker.Get(); Marker && SeededLeak != ESPSeedLeak::ComponentSet)
	{
		RemoveInstanceComponent(Marker);
		Marker->DestroyComponent();
		UseMarker.Reset();
	}
	if (AActor* Attached = AttachedMarker.Get(); Attached && SeededLeak != ESPSeedLeak::Attachment)
	{
		Attached->Destroy();
		AttachedMarker.Reset();
	}
}
