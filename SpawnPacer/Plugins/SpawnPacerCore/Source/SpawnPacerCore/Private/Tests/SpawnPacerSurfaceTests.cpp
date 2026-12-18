// SpawnPacerCore - the S9 surface: project settings (USpawnPacerSettings), the sp.* console variables, and the Blueprint
// API (UFUNCTIONs and BlueprintAssignable events), each checked for the behaviour it promises.

#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "SpawnPacerSettings.h"
#include "Tests/SpawnPacerTestWorld.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/StructOnScope.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace SpawnPacerSubsystemTests;

namespace SpawnPacerSurfaceTests
{
	/** Sets a console variable for the length of a test and puts its old value back (SetByCode, like gameplay code). */
	struct FScopedCVar
	{
		IConsoleVariable* Variable = nullptr;
		FString Old;

		FScopedCVar(const TCHAR* Name, const TCHAR* Value)
			: Variable(IConsoleManager::Get().FindConsoleVariable(Name))
		{
			if (Variable)
			{
				Old = Variable->GetString();
				Variable->Set(Value, ECVF_SetByCode);
			}
		}
		void Set(const TCHAR* Value) const { Variable->Set(Value, ECVF_SetByCode); }
		~FScopedCVar()
		{
			if (Variable)
			{
				Variable->Set(*Old, ECVF_SetByCode);
			}
		}
	};

	/** A parameter of a UFunction call frame, by name, as the native type it was declared with. */
	template <typename T>
	T& Param(FStructOnScope& Frame, const TCHAR* Name)
	{
		const FProperty* Property = CastChecked<UFunction>(Frame.GetStruct())->FindPropertyByName(Name);
		check(Property && Property->GetElementSize() == sizeof(T));
		return *Property->ContainerPtrToValuePtr<T>(Frame.GetStructMemory());
	}
}

using namespace SpawnPacerSurfaceTests;

// The settings survive a save and a load through an ini file: every config property, including a class rule (soft class
// path, enum, cap, name list). Written to a scratch file under Saved, never to Config/DefaultGame.ini.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerSettingsRoundTripTest, "SpawnPacer.Settings.RoundTripThroughIni", SpawnPacerTests::Flags)
bool FSpawnPacerSettingsRoundTripTest::RunTest(const FString& Parameters)
{
	const FString Ini = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SpawnPacerTests") / TEXT("SettingsRoundTrip.ini"));
	IFileManager::Get().Delete(*Ini);
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*Ini); };

	USpawnPacerSettings* Saved = NewObject<USpawnPacerSettings>(GetTransientPackage());
	Saved->BudgetMs = 3.5f;
	Saved->DeviationMultiplier = 3.f;
	Saved->bVerifyReset = true;
	FSpawnPacerClassRule& Rule = Saved->ClassRules.AddDefaulted_GetRef();
	Rule.Class = ASpawnPacerTestPartsActor::StaticClass();
	Rule.SplitMode = ESpawnPacerSplitMode::PerComponent;
	Rule.PoolCap = 7;
	Rule.VerifierIgnore = { TEXT("Uses") };
	// Not copied to the class default object: this test must not change the settings other tests and worlds read.
	Saved->SaveConfig(CPF_Config, *Ini, GConfig, /*bAllowCopyToDefaultObject*/ false);

	FString Text;
	if (!TestTrue(TEXT("the ini file was written"), FFileHelper::LoadFileToString(Text, *Ini)))
	{
		return false;
	}
	AddInfo(Text);
	TestTrue(TEXT("under the class's section"), Text.Contains(TEXT("[/Script/SpawnPacerCore.SpawnPacerSettings]")));

	USpawnPacerSettings* Loaded = NewObject<USpawnPacerSettings>(GetTransientPackage());
	Loaded->LoadConfig(nullptr, *Ini);
	TestEqual(TEXT("BudgetMs"), Loaded->BudgetMs, 3.5f);
	TestEqual(TEXT("DeviationMultiplier"), Loaded->DeviationMultiplier, 3.f);
	TestTrue(TEXT("bVerifyReset"), Loaded->bVerifyReset);
	if (TestEqual(TEXT("one class rule"), Loaded->ClassRules.Num(), 1))
	{
		const FSpawnPacerClassRule& Back = Loaded->ClassRules[0];
		TestTrue(TEXT("class"), Back.Class.Get() == ASpawnPacerTestPartsActor::StaticClass());
		TestTrue(TEXT("split mode"), Back.SplitMode == ESpawnPacerSplitMode::PerComponent);
		TestEqual(TEXT("pool cap"), Back.PoolCap, 7);
		TestTrue(TEXT("verifier names"), Back.VerifierIgnore.Num() == 1 && Back.VerifierIgnore[0] == TEXT("Uses"));
	}
	return true;
}

// A world's subsystem reads the settings when it starts: budget, K, verifier switch, and each class rule (split mode and
// pool cap, checked by behaviour). A rule whose class can't be found is skipped with a warning, not a failure.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerSettingsReachSubsystemTest, "SpawnPacer.Settings.ReachTheSubsystem", SpawnPacerTests::Flags)
bool FSpawnPacerSettingsReachSubsystemTest::RunTest(const FString& Parameters)
{
	USpawnPacerSettings* Settings = GetMutableDefault<USpawnPacerSettings>();
	const float OldBudget = Settings->BudgetMs;
	const float OldK = Settings->DeviationMultiplier;
	const bool bOldVerify = Settings->bVerifyReset;
	const TArray<FSpawnPacerClassRule> OldRules = Settings->ClassRules;
	ON_SCOPE_EXIT
	{
		Settings->BudgetMs = OldBudget;
		Settings->DeviationMultiplier = OldK;
		Settings->bVerifyReset = bOldVerify;
		Settings->ClassRules = OldRules;
	};
	Settings->BudgetMs = 4.f;
	Settings->DeviationMultiplier = 3.f;
	Settings->bVerifyReset = true;
	Settings->ClassRules.Reset();
	FSpawnPacerClassRule& Parts = Settings->ClassRules.AddDefaulted_GetRef();
	Parts.Class = ASpawnPacerTestPartsActor::StaticClass();
	Parts.SplitMode = ESpawnPacerSplitMode::PerComponent;
	FSpawnPacerClassRule& Pooled = Settings->ClassRules.AddDefaulted_GetRef();
	Pooled.Class = ASpawnPacerTestPoolActor::StaticClass();
	Pooled.PoolCap = 3;
	FSpawnPacerClassRule& Missing = Settings->ClassRules.AddDefaulted_GetRef();
	Missing.Class = TSoftClassPtr<AActor>(FSoftObjectPath(TEXT("/Script/SpawnPacerCore.NoSuchClass")));
	AddExpectedMessagePlain(TEXT("Failed to find object"), ELogVerbosity::Warning); // the engine's, from LoadSynchronous
	AddExpectedMessagePlain(TEXT("can't be found"), ELogVerbosity::Warning);        // ours

	FScopedCVar Budget(TEXT("sp.BudgetMs"), TEXT("-1"));
	FScopedCVar Verify(TEXT("sp.Pool.VerifyReset"), TEXT("-1"));
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	TestEqual(TEXT("budget from the settings"), Test.Pacer->GetBudgetMs(), 4.0);
	TestEqual(TEXT("K from the settings"), Test.Pacer->GetCostModel().GetDeviationMultiplier(), 3.0);
	TestTrue(TEXT("verifier switch from the settings"), Test.Pacer->IsVerifyingReset());
	TestEqual(TEXT("pool cap from the settings (Prewarm clamps to the room)"), Test.Pacer->Prewarm(ASpawnPacerTestPoolActor::StaticClass(), 10), 3);
	Test.TickUntilIdle();

	// PerComponent from the settings: at budget 0 only the frame's first job runs, and a split spawn needs several.
	Test.Pacer->SetBudgetMs(0.0);
	int32 Spawned = 0;
	FSpawnPacerSpawnParams Params = FTestPacerWorld::Request(INDEX_NONE, FVector::ZeroVector, ASpawnPacerTestPartsActor::StaticClass());
	Params.OnSpawned = [&Spawned](AActor&) { ++Spawned; };
	Test.Pacer->RequestSpawn(MoveTemp(Params));
	Test.Tick();
	TestEqual(TEXT("split: not finished after one job"), Spawned, 0);
	TestTrue(TEXT("and finished later"), Test.TickUntilIdle() && Spawned == 1);
	return true;
}

// The console variables change behaviour while the game runs: sp.BudgetMs overrides the budget, sp.Enabled 0 lets every
// job through in one frame, sp.Pool.VerifyReset overrides the verifier switch both ways, sp.Debug draws its line.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerConsoleVariablesTest, "SpawnPacer.Settings.ConsoleVariablesWorkLive", SpawnPacerTests::Flags)
bool FSpawnPacerConsoleVariablesTest::RunTest(const FString& Parameters)
{
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	FScopedCVar Budget(TEXT("sp.BudgetMs"), TEXT("-1"));
	FScopedCVar Enabled(TEXT("sp.Enabled"), TEXT("1"));
	FScopedCVar Verify(TEXT("sp.Pool.VerifyReset"), TEXT("-1"));
	FScopedCVar Debug(TEXT("sp.Debug"), TEXT("0"));
	if (!TestTrue(TEXT("all four exist"), Budget.Variable && Enabled.Variable && Verify.Variable && Debug.Variable))
	{
		return false;
	}

	Test.Pacer->SetBudgetMs(2.0);
	Budget.Set(TEXT("7"));
	TestEqual(TEXT("sp.BudgetMs overrides"), Test.Pacer->GetBudgetMs(), 7.0);
	Budget.Set(TEXT("-1"));
	TestEqual(TEXT("sp.BudgetMs -1 gives the subsystem's own back"), Test.Pacer->GetBudgetMs(), 2.0);

	// Warm the class, then 20 requests at budget 0: paced, one job per frame; pass-through, all in one frame.
	Test.Pacer->RequestSpawn(FTestPacerWorld::Request());
	Test.TickUntilIdle();
	Test.Pacer->SetBudgetMs(0.0);
	for (int32 Index = 0; Index < 20; ++Index)
	{
		Test.Pacer->RequestSpawn(FTestPacerWorld::Request());
	}
	Test.Tick();
	TestEqual(TEXT("paced: one job in the frame"), Test.Pacer->GetLastFrameStats().Jobs, 1);
	Enabled.Set(TEXT("0"));
	TestFalse(TEXT("pacing off"), USpawnPacerSubsystem::IsPacingEnabled());
	Test.Tick();
	TestEqual(TEXT("pass-through: every waiting job in one frame"), Test.Pacer->GetLastFrameStats().Jobs, 19);
	TestEqual(TEXT("nothing left"), Test.Pacer->GetNumPending(), 0);
	Enabled.Set(TEXT("1"));

	Test.Pacer->SetVerifyReset(false);
	Verify.Set(TEXT("1"));
	TestTrue(TEXT("sp.Pool.VerifyReset 1 turns it on"), Test.Pacer->IsVerifyingReset());
	Test.Pacer->SetVerifyReset(true);
	Verify.Set(TEXT("0"));
	TestFalse(TEXT("sp.Pool.VerifyReset 0 turns it off"), Test.Pacer->IsVerifyingReset());
	Verify.Set(TEXT("-1"));
	TestTrue(TEXT("sp.Pool.VerifyReset -1 gives the subsystem's switch back"), Test.Pacer->IsVerifyingReset());

	Debug.Set(TEXT("1"));
	Test.Pacer->RequestSpawn(FTestPacerWorld::Request());
	TestTrue(TEXT("sp.Debug 1: frames still run"), Test.TickUntilIdle());
	return true;
}

// The Blueprint API, called the way the Blueprint VM calls it: UFunctions found by name and run through ProcessEvent with
// a parameter frame; the events bound by function name (a Blueprint "Bind Event"). Run in a game world, not in PIE.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPacerBlueprintApiTest, "SpawnPacer.Blueprint.ApiWorksThroughReflection", SpawnPacerTests::Flags)
bool FSpawnPacerBlueprintApiTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<USpawnPacerTestListener> Listener(NewObject<USpawnPacerTestListener>()); // outlives the world
	FTestPacerWorld Test;
	if (!Test.IsReady(*this))
	{
		return false;
	}
	USpawnPacerSubsystem* Pacer = Test.Pacer;
	FScriptDelegate OnCompleted;
	OnCompleted.BindUFunction(Listener.Get(), GET_FUNCTION_NAME_CHECKED(USpawnPacerTestListener, HandleBatchCompleted));
	Pacer->OnBatchCompleted.Add(OnCompleted);
	FScriptDelegate OnSpawned;
	OnSpawned.BindUFunction(Listener.Get(), GET_FUNCTION_NAME_CHECKED(USpawnPacerTestListener, HandleActorSpawned));
	Pacer->OnActorSpawned.Add(OnSpawned);

	UFunction* CreateBatch = Pacer->FindFunction(GET_FUNCTION_NAME_CHECKED(USpawnPacerSubsystem, CreateBatch));
	UFunction* RequestSpawn = Pacer->FindFunction(GET_FUNCTION_NAME_CHECKED(USpawnPacerSubsystem, RequestSpawnFromBlueprint));
	UFunction* GetNumPending = Pacer->FindFunction(GET_FUNCTION_NAME_CHECKED(USpawnPacerSubsystem, GetNumPending));
	if (!TestTrue(TEXT("the functions are reflected"), CreateBatch && RequestSpawn && GetNumPending))
	{
		return false;
	}
	TestTrue(TEXT("CreateBatch is BlueprintCallable"), CreateBatch->HasAnyFunctionFlags(FUNC_BlueprintCallable));
	TestTrue(TEXT("GetNumPending is BlueprintPure"), GetNumPending->HasAnyFunctionFlags(FUNC_BlueprintPure));

	FStructOnScope BatchFrame(CreateBatch);
	Pacer->ProcessEvent(CreateBatch, BatchFrame.GetStructMemory());
	const int32 Batch = Param<int32>(BatchFrame, TEXT("ReturnValue"));

	constexpr int32 Count = 3;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FStructOnScope Frame(RequestSpawn);
		Param<TSubclassOf<AActor>>(Frame, TEXT("Class")) = ASpawnPacerTestActor::StaticClass();
		Param<FTransform>(Frame, TEXT("Transform")) = FTransform(FVector(100.0 * Index, 0.0, 0.0));
		Param<ESpawnPacerPriority>(Frame, TEXT("Priority")) = ESpawnPacerPriority::Normal;
		Param<int32>(Frame, TEXT("BatchId")) = Batch;
		Pacer->ProcessEvent(RequestSpawn, Frame.GetStructMemory());
		TestTrue(TEXT("accepted"), Param<bool>(Frame, TEXT("ReturnValue")));
	}
	FStructOnScope PendingFrame(GetNumPending);
	Pacer->ProcessEvent(GetNumPending, PendingFrame.GetStructMemory());
	TestEqual(TEXT("pending, read through reflection"), Param<int32>(PendingFrame, TEXT("ReturnValue")), Count);

	TestTrue(TEXT("drained"), Test.TickUntilIdle());
	TestEqual(TEXT("OnActorSpawned once per request"), Listener->Spawned.Num(), Count);
	for (int32 Index = 0; Index < Listener->Spawned.Num(); ++Index)
	{
		TestTrue(TEXT("a live test actor"), Listener->Spawned[Index].IsValid() && Listener->Spawned[Index]->IsA<ASpawnPacerTestActor>());
		TestEqual(TEXT("with its batch id"), Listener->SpawnedBatchIds[Index], Batch);
	}
	TestTrue(TEXT("OnBatchCompleted once, for that batch"), Listener->CompletedBatches.Num() == 1 && Listener->CompletedBatches[0] == Batch);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
