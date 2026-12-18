// SpawnPacerCore - the reset verifier against each leak kind it claims to find (S8, SC5's detection half). The verifier is
// called directly here (Capture, change one thing, Capture, Compare), so each kind is isolated from the pool; the pool
// path is covered by SpawnPacer.Pool.VerifierFindsAPropertyLeftChanged and by the packaged soak (Tools\run_soak.py).

#include "Components/SceneComponent.h"
#include "Engine/LatentActionManager.h"
#include "Engine/World.h"
#include "SpawnPacerResetVerifier.h"
#include "Tests/SpawnPacerTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SpawnPacerSubsystemTests;

namespace SpawnPacerVerifierTests
{
	/** Compares Actor now with Fresh; returns the leaks and lists them in the test's log. */
	TArray<FSpawnPacerLeak> LeaksNow(FAutomationTestBase& Test, const FSpawnPacerSnapshot& Fresh, const AActor& Actor)
	{
		TArray<FSpawnPacerLeak> Leaks;
		FSpawnPacerResetVerifier::Compare(Fresh, FSpawnPacerResetVerifier::Capture(Actor, {}), Leaks);
		for (const FSpawnPacerLeak& Leak : Leaks)
		{
			Test.AddInfo(FString::Printf(TEXT("%s %s: %s -> %s"), FSpawnPacerResetVerifier::KindName(Leak.Kind), *Leak.Where, *Leak.Fresh, *Leak.Now));
		}
		return Leaks;
	}

	bool HasKind(const TArray<FSpawnPacerLeak>& Leaks, ESpawnPacerLeakKind Kind)
	{
		return Leaks.ContainsByPredicate([Kind](const FSpawnPacerLeak& Leak) { return Leak.Kind == Kind; });
	}
}

using namespace SpawnPacerVerifierTests;

// Each kind, one at a time: the change is found as that kind, and undoing it leaves no leak (no false positive). Some
// changes touch a second object too (attaching an actor adds it to our root's AttachChildren): the test requires the
// claimed kind, and lists everything found.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerVerifierKindsTest, "SpawnPacer.Verifier.FindsEveryLeakKind", SpawnPacerTests::Flags)
bool FSpawnPacerVerifierKindsTest::RunTest(const FString& Parameters)
{
	int32 LatentUpdates = 0; // before the world: the latent action keeps a reference to it
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASpawnPacerTestPoolActor* Actor = Test.World->SpawnActor<ASpawnPacerTestPoolActor>(SpawnParams);
	if (!TestNotNull(TEXT("actor"), Actor))
	{
		return false;
	}
	const FSpawnPacerSnapshot Fresh = FSpawnPacerResetVerifier::Capture(*Actor, {});
	TestEqual(TEXT("fresh against itself: no leak"), LeaksNow(*this, Fresh, *Actor).Num(), 0);

	// The transform is a per-spawn parameter, never a leak.
	Actor->SetActorLocation(FVector(500.0, 0.0, 0.0));
	TestEqual(TEXT("moved: no leak"), LeaksNow(*this, Fresh, *Actor).Num(), 0);

	Actor->Uses = 5;
	TestTrue(TEXT("ActorProperty found"), HasKind(LeaksNow(*this, Fresh, *Actor), ESpawnPacerLeakKind::ActorProperty));
	Actor->Uses = 0;

	Actor->Ticker->ComponentTags.Add(TEXT("Used"));
	TestTrue(TEXT("ComponentProperty found"), HasKind(LeaksNow(*this, Fresh, *Actor), ESpawnPacerLeakKind::ComponentProperty));
	Actor->Ticker->ComponentTags.Reset();

	USceneComponent* Added = NewObject<USceneComponent>(Actor, TEXT("AddedDuringUse"));
	Added->RegisterComponent();
	Actor->AddInstanceComponent(Added);
	TestTrue(TEXT("ComponentSet found"), HasKind(LeaksNow(*this, Fresh, *Actor), ESpawnPacerLeakKind::ComponentSet));
	Actor->RemoveInstanceComponent(Added);
	Added->DestroyComponent();

	AActor* Child = Test.World->SpawnActor<ASpawnPacerTestActor>(SpawnParams);
	Child->AttachToActor(Actor, FAttachmentTransformRules::KeepWorldTransform);
	TestTrue(TEXT("Attachment found"), HasKind(LeaksNow(*this, Fresh, *Actor), ESpawnPacerLeakKind::Attachment));
	Child->Destroy();

	Actor->OnUsed.AddUniqueDynamic(Actor, &ASpawnPacerTestPoolActor::HandleUsed);
	TestTrue(TEXT("Delegate found"), HasKind(LeaksNow(*this, Fresh, *Actor), ESpawnPacerLeakKind::Delegate));
	Actor->OnUsed.Clear();

	Actor->Ticker->SetComponentTickEnabled(false);
	TestTrue(TEXT("Tick found"), HasKind(LeaksNow(*this, Fresh, *Actor), ESpawnPacerLeakKind::Tick));
	Actor->Ticker->SetComponentTickEnabled(true);

	TestEqual(TEXT("every change undone: no leak (no false positive)"), LeaksNow(*this, Fresh, *Actor).Num(), 0);

	// Last: a latent action is only removed at the next latent update, so it isn't undone here.
	Test.World->GetLatentActionManager().AddNewAction(Actor, 1, new FCountingLatentAction(LatentUpdates));
	TestTrue(TEXT("LatentAction found"), HasKind(LeaksNow(*this, Fresh, *Actor), ESpawnPacerLeakKind::LatentAction));
	return true;
}

// A class rule's per-spawn names (FSpawnPacerClassRule::VerifierIgnore) are not compared; every other property still is.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerVerifierIgnoreTest, "SpawnPacer.Verifier.IgnoresTheClassRuleNames", SpawnPacerTests::Flags)
bool FSpawnPacerVerifierIgnoreTest::RunTest(const FString& Parameters)
{
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	ASpawnPacerTestPoolActor* Actor = Test.World->SpawnActor<ASpawnPacerTestPoolActor>();
	if (!TestNotNull(TEXT("actor"), Actor))
	{
		return false;
	}
	const TSet<FName> Ignore = { TEXT("Uses") };
	const FSpawnPacerSnapshot Fresh = FSpawnPacerResetVerifier::Capture(*Actor, Ignore);
	Actor->Uses = 5;
	TArray<FSpawnPacerLeak> Leaks;
	FSpawnPacerResetVerifier::Compare(Fresh, FSpawnPacerResetVerifier::Capture(*Actor, Ignore), Leaks);
	TestEqual(TEXT("an ignored name: no leak"), Leaks.Num(), 0);

	Actor->Ticker->ComponentTags.Add(TEXT("Used"));
	FSpawnPacerResetVerifier::Compare(Fresh, FSpawnPacerResetVerifier::Capture(*Actor, Ignore), Leaks);
	TestEqual(TEXT("any other property: found"), Leaks.Num(), 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
