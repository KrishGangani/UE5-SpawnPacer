// SpawnPacerCore - the Phase 7 edge cases of 03: an empty batch and a single request, a tiny budget, only cold classes, an
// exhausted pool, and a world ending with parked and half-spawned actors. Large waves, long runs and wave-size scaling
// are measured in the packaged build instead (Tools\run_bench.py, 09 "Mega-polish finish").

#include "EngineUtils.h"
#include "Tests/SpawnPacerTestWorld.h"
#include "UObject/UObjectGlobals.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SpawnPacerSubsystemTests;

// A batch with no requests completes at the next SpawnPacer frame; a batch of one completes in the frame it spawns.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerEmptyAndSingleBatchTest, "SpawnPacer.EdgeCases.EmptyBatchAndSingleRequest", SpawnPacerTests::Flags)
bool FSpawnPacerEmptyAndSingleBatchTest::RunTest(const FString& Parameters)
{
	FBatchLog Log;
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	Log.Listen(*Test.Pacer);
	const int32 Empty = Test.Pacer->CreateBatch();
	Test.Tick();
	TestEqual(TEXT("empty batch: complete after one frame"), Log.Count(Empty), 1);

	int32 Spawned = 0;
	const int32 Single = Test.Pacer->CreateBatch();
	FSpawnPacerSpawnParams Params = FTestPacerWorld::Request(Single);
	Params.OnSpawned = [&Spawned](AActor&) { ++Spawned; };
	Test.Pacer->RequestSpawn(MoveTemp(Params));
	Test.Tick();
	TestEqual(TEXT("single request: spawned in the first frame"), Spawned, 1);
	TestEqual(TEXT("and its batch complete in that frame"), Log.Count(Single), 1);
	Test.Tick(3);
	TestEqual(TEXT("each batch completes once"), Log.Count(Empty) + Log.Count(Single), 2);
	return true;
}

// A budget far below any job (0.1 ms against split spawns) still makes progress: every frame runs its first job (forced
// when predicted above the budget), and everything spawns.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerTinyBudgetTest, "SpawnPacer.EdgeCases.TinyBudgetStillProgresses", SpawnPacerTests::Flags)
bool FSpawnPacerTinyBudgetTest::RunTest(const FString& Parameters)
{
	int32 Spawned = 0;
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	Test.Pacer->SetBudgetMs(0.1);
	Test.Pacer->SetClassRule(ASpawnPacerTestPartsActor::StaticClass(), ESpawnPacerSplitMode::PerComponent);
	constexpr int32 Count = 30;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FSpawnPacerSpawnParams Params = FTestPacerWorld::Request(INDEX_NONE, FVector(100.0 * Index, 0.0, 0.0), ASpawnPacerTestPartsActor::StaticClass());
		Params.OnSpawned = [&Spawned](AActor&) { ++Spawned; };
		Test.Pacer->RequestSpawn(MoveTemp(Params));
	}
	int32 Frames = 0;
	int32 FramesWithoutJob = 0;
	int32 Forced = 0;
	while (Test.Pacer->GetNumPending() > 0 && Frames < MaxFrames)
	{
		Test.Tick();
		++Frames;
		FramesWithoutJob += Test.Pacer->GetLastFrameStats().Jobs == 0 ? 1 : 0;
		Forced += Test.Pacer->GetLastFrameStats().ForcedJobs;
	}
	AddInfo(FString::Printf(TEXT("%d frames, %d forced jobs"), Frames, Forced));
	TestEqual(TEXT("all spawned"), Spawned, Count);
	TestEqual(TEXT("no frame without a job"), FramesWithoutJob, 0);
	TestTrue(TEXT("over-budget first jobs are counted as forced"), Forced > 0);
	return true;
}

// Only cold classes: a cold job runs only as a frame's first, so the first frames run one job each; once measured, the
// same classes share frames. Nothing stalls.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerAllColdTest, "SpawnPacer.EdgeCases.AllColdClasses", SpawnPacerTests::Flags)
bool FSpawnPacerAllColdTest::RunTest(const FString& Parameters)
{
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	Test.Pacer->SetBudgetMs(100.0); // large: only coldness limits the frame
	const TArray<UClass*> Classes = { ASpawnPacerTestActor::StaticClass(), ASpawnPacerTestPartsActor::StaticClass(), ASpawnPacerTestPoolActor::StaticClass() };
	for (UClass* Class : Classes)
	{
		Test.Pacer->RequestSpawn(FTestPacerWorld::Request(INDEX_NONE, FVector::ZeroVector, Class));
	}
	for (int32 Frame = 0; Frame < Classes.Num(); ++Frame)
	{
		Test.Tick();
		TestEqual(TEXT("cold: one job per frame"), Test.Pacer->GetLastFrameStats().Jobs, 1);
		TestEqual(TEXT("and it is cold"), Test.Pacer->GetLastFrameStats().ColdJobs, 1);
	}
	TestEqual(TEXT("all three spawned"), Test.Pacer->GetNumPending(), 0);

	for (UClass* Class : Classes)
	{
		Test.Pacer->RequestSpawn(FTestPacerWorld::Request(INDEX_NONE, FVector::ZeroVector, Class));
	}
	Test.Tick();
	TestEqual(TEXT("warm: all three in one frame"), Test.Pacer->GetLastFrameStats().Jobs, 3);
	return true;
}

// An exhausted pool falls back to spawning: cap 2, pre-warmed, then 5 requests: 2 reused, 3 new.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerPoolExhaustedTest, "SpawnPacer.EdgeCases.ExhaustedPoolFallsBackToSpawning", SpawnPacerTests::Flags)
bool FSpawnPacerPoolExhaustedTest::RunTest(const FString& Parameters)
{
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	UClass* Class = ASpawnPacerTestPoolActor::StaticClass();
	Test.Pacer->SetClassPoolCap(Class, 2);
	Test.Pacer->Prewarm(Class, 2);
	Test.TickUntilIdle();
	const TArray<TWeakObjectPtr<ASpawnPacerTestPoolActor>> Served = SpawnPooled(Test, 5);
	int32 Reused = 0;
	int32 New = 0;
	for (const TWeakObjectPtr<ASpawnPacerTestPoolActor>& Actor : Served)
	{
		if (TestTrue(TEXT("alive"), Actor.IsValid()))
		{
			Reused += Actor->Acquired == 1 ? 1 : 0;
			New += Actor->Acquired == 0 && Actor->Released == 0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("all served"), Served.Num(), 5);
	TestEqual(TEXT("reused from the pool"), Reused, 2);
	TestEqual(TEXT("spawned new"), New, 3);
	TestEqual(TEXT("pool empty"), Test.Pacer->GetNumParked(Class), 0);
	return true;
}

// A world ending with parked actors and a half-spawned per-component actor leaves nothing behind: after garbage
// collection, no actor of that world is still in memory.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerTeardownTest, "SpawnPacer.EdgeCases.WorldEndsWithParkedAndHalfSpawned", SpawnPacerTests::Flags)
bool FSpawnPacerTeardownTest::RunTest(const FString& Parameters)
{
	TArray<TWeakObjectPtr<AActor>> Actors;
	{
		FTestPacerWorld Test;
		if (!Test.IsReady(*this))
		{
			return false;
		}
		Test.Pacer->SetClassPoolCap(ASpawnPacerTestPoolActor::StaticClass(), 4);
		const TArray<TWeakObjectPtr<ASpawnPacerTestPoolActor>> Pooled = SpawnPooled(Test, 4);
		ReleaseAll(Test, Pooled);
		TestEqual(TEXT("parked"), Test.Pacer->GetNumParked(ASpawnPacerTestPoolActor::StaticClass()), 4);
		Actors.Append(Pooled);

		Test.Pacer->SetBudgetMs(0.0); // one job per frame: the parts actor is left half-spawned
		Test.Pacer->SetClassRule(ASpawnPacerTestPartsActor::StaticClass(), ESpawnPacerSplitMode::PerComponent);
		Test.Pacer->RequestSpawn(FTestPacerWorld::Request(INDEX_NONE, FVector::ZeroVector, ASpawnPacerTestPartsActor::StaticClass()));
		Test.Tick(2);
		TestEqual(TEXT("still pending when the world ends"), Test.Pacer->GetNumPending(), 1);
		for (TActorIterator<ASpawnPacerTestPartsActor> It(Test.World); It; ++It)
		{
			Actors.Add(*It);
		}
		TestEqual(TEXT("the half-spawned actor exists"), Actors.Num(), 5);
	}
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	int32 InMemory = 0;
	for (const TWeakObjectPtr<AActor>& Actor : Actors)
	{
		InMemory += Actor.Get(/*bEvenIfGarbage*/ true) != nullptr ? 1 : 0;
	}
	TestEqual(TEXT("no actor of the ended world is left in memory"), InMemory, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
