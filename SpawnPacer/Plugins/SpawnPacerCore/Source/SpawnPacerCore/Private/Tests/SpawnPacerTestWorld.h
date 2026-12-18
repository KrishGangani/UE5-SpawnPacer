// SpawnPacerCore - the test world and helpers shared by the subsystem, pool, verifier, settings and edge-case tests.
//
// The world comes from the engine's FTestWorldWrapper (Engine/Public/Tests/AutomationCommon.h), as UE5-UpdateBudget's
// lifetime tests do: a game world with a game mode, so actors really begin play. TickTestWorld runs UWorld::Tick
// (which broadcasts OnWorldPostActorTick, where SpawnPacer works) and advances GFrameCounter.

#pragma once

#include "LatentActions.h"
#include "SpawnPacerSubsystem.h"
#include "Tests/AutomationCommon.h"
#include "Tests/SpawnPacerTestFlags.h"
#include "Tests/SpawnPacerTestTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SpawnPacerSubsystemTests
{
	constexpr float FrameSeconds = 1.f / 60.f;

	/** Enough frames for any of these tests to drain its queue; reaching it is a failure. */
	constexpr int32 MaxFrames = 1000;

	/**
	 * An engine test world with its SpawnPacer subsystem. Declare whatever its callbacks write to BEFORE it: the world
	 * (and every callback it holds) must be destroyed first.
	 */
	struct FTestPacerWorld
	{
		FTestWorldWrapper Wrapper;
		UWorld* World = nullptr;
		USpawnPacerSubsystem* Pacer = nullptr;

		FTestPacerWorld()
		{
			if (Wrapper.CreateTestWorld(EWorldType::Game) && Wrapper.BeginPlayInTestWorld())
			{
				World = Wrapper.GetTestWorld();
				Pacer = World->GetSubsystem<USpawnPacerSubsystem>();
			}
		}

		bool IsReady(FAutomationTestBase& Test) const
		{
			return Test.TestNotNull(TEXT("test world"), World) && Test.TestNotNull(TEXT("SpawnPacer subsystem"), Pacer);
		}

		void Tick(int32 Frames = 1)
		{
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				Wrapper.TickTestWorld(FrameSeconds);
			}
		}

		/** Ticks until nothing is pending. Returns false if that takes MaxFrames. No extra frame afterwards: a batch
		 *  completes in the same SpawnPacer frame as its last request, and the tests check exactly that. */
		bool TickUntilIdle()
		{
			for (int32 Frame = 0; Frame < MaxFrames && Pacer->GetNumPending() > 0; ++Frame)
			{
				Tick();
			}
			return Pacer->GetNumPending() == 0;
		}

		/** A request for a test actor at Location; AlwaysSpawn, so overlapping test actors are never refused. */
		static FSpawnPacerSpawnParams Request(int32 BatchId = INDEX_NONE, const FVector& Location = FVector::ZeroVector,
			TSubclassOf<ASpawnPacerTestActor> Class = ASpawnPacerTestActor::StaticClass())
		{
			FSpawnPacerSpawnParams Params;
			Params.Class = Class;
			Params.Transform = FTransform(Location);
			Params.BatchId = BatchId;
			Params.CollisionHandling = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return Params;
		}
	};

	/** Counts the batch-complete broadcasts per batch id. */
	struct FBatchLog
	{
		TMap<int32, int32> Completions;

		void Listen(USpawnPacerSubsystem& Pacer)
		{
			Pacer.OnBatchComplete.AddLambda([this](int32 BatchId) { ++Completions.FindOrAdd(BatchId); });
		}

		int32 Count(int32 BatchId) const { return Completions.FindRef(BatchId); }
	};

	/** Spawns Count pool test actors and drains the queue; returns them (empty on failure). */
	inline TArray<TWeakObjectPtr<ASpawnPacerTestPoolActor>> SpawnPooled(FTestPacerWorld& Test, int32 Count, const FVector& Origin = FVector::ZeroVector)
	{
		TArray<TWeakObjectPtr<ASpawnPacerTestPoolActor>> Spawned;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FSpawnPacerSpawnParams Params = FTestPacerWorld::Request(INDEX_NONE, Origin + FVector(100.0 * Index, 0.0, 0.0), ASpawnPacerTestPoolActor::StaticClass());
			Params.OnSpawned = [&Spawned](AActor& Actor) { Spawned.Add(CastChecked<ASpawnPacerTestPoolActor>(&Actor)); };
			Test.Pacer->RequestSpawn(MoveTemp(Params));
		}
		Test.TickUntilIdle();
		return Spawned;
	}

	inline void ReleaseAll(FTestPacerWorld& Test, const TArray<TWeakObjectPtr<ASpawnPacerTestPoolActor>>& Actors)
	{
		for (const TWeakObjectPtr<ASpawnPacerTestPoolActor>& Actor : Actors)
		{
			Test.Pacer->RequestRelease(Actor.Get());
		}
		Test.TickUntilIdle();
	}

	/** A latent action that never finishes and counts its updates. */
	class FCountingLatentAction : public FPendingLatentAction
	{
	public:
		explicit FCountingLatentAction(int32& InUpdates) : Updates(InUpdates) {}
		virtual void UpdateOperation(FLatentResponse& Response) override { ++Updates; }

	private:
		int32& Updates;
	};

	inline FString ModeName(ESpawnPacerSplitMode Mode)
	{
		return StaticEnum<ESpawnPacerSplitMode>()->GetNameStringByValue(static_cast<int64>(Mode));
	}

	/** Components of an actor that are registered now. */
	inline int32 CountRegistered(const AActor& Actor)
	{
		TInlineComponentArray<UActorComponent*> Components(&Actor);
		int32 Registered = 0;
		for (const UActorComponent* Component : Components)
		{
			Registered += Component->IsRegistered() ? 1 : 0;
		}
		return Registered;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
