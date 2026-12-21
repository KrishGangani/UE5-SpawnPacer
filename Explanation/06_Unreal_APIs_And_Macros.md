# 06 · Unreal APIs And Macros: SpawnPacer

**Rule:**
- Only APIs this project **actually uses** appear here, each in the same step it enters the code.
- Each entry follows the 8-point format: what it is · why it exists · how it works · when to use it · when not to · common mistakes · a small example · how we use it.
- Verified against UE **5.8.4** source; file references are relative to `Engine/Source/` unless stated.

| # | API | First used in |
|---|---|---|
| 1 | `IMPLEMENT_PRIMARY_GAME_MODULE` / `IMPLEMENT_MODULE`, `FDefaultGameModuleImpl` / `FDefaultModuleImpl` | Phase 4 |
| 2 | `ModuleRules`: dependency lists and `PCHUsage` | Phase 4 |
| 3 | `TargetRules`: `Type`, `DefaultBuildSettings`, `IncludeOrderVersion` | Phase 4 |
| 4 | Descriptor `LoadingPhase` and plugin flags (`.uproject` / `.uplugin`) | Phase 4 |
| 5 | `BuildCookRun` (RunUAT) and the packaged layout | Phase 4 |

The spawn, registration, pool and profiling APIs that the design relies on (`SpawnActor` with `FActorSpawnParameters`, `FinishSpawning`, `bAutoRegister`, `RegisterComponent`, `UTickableWorldSubsystem`, `UINTERFACE`, `FProperty`, timers, latent actions, CSV profiler) are verified in [01b](01b_Research_Findings.md) and get their full 8-point entries here in the step where they enter the code (S1–S9).

---

## 1. `IMPLEMENT_PRIMARY_GAME_MODULE` / `IMPLEMENT_MODULE`

1. **What it is.** Macros that generate a module's entry point (`Runtime/Core/Public/Modules/ModuleManager.h:943–971` for `IMPLEMENT_MODULE`, `1097–1136` for the primary game module).
2. **Why it exists.** Unreal loads code as **modules**: DLLs in editor builds, parts of one executable in packaged builds (04 §3). The module manager needs one standard way to find and start each one, and to call its `StartupModule()` / `ShutdownModule()`.
3. **How it works.**
   - In a modular build it exports an `InitializeModule` function that the module manager calls after loading the DLL; it returns a new instance of the class you name.
   - In a monolithic build it registers a static initializer instead.
   - The *primary* variant also defines project-wide globals for packaged builds: `GInternalProjectName` (from `UE_PROJECT_NAME`, 1102) and `GIsGameAgnosticExe = false` (1104).
4. **When to use it.** Exactly one per module. At least one primary game module per project.
5. **When not to.** Not twice in one module (duplicate-symbol link errors). Not the primary variant in a plugin.
6. **Common mistakes.**
   - The module-name argument doesn't match `Build.cs` and the `.uproject`: "module not found" at startup.
   - Writing an empty custom `IModuleInterface` class when `FDefaultModuleImpl` would do.
   - Thinking the third argument still sets the game name. In 5.8 it is named `DEPRECATED_GameName` and ignored (1096–1100).
7. **Example.**
   ```cpp
   #include "Modules/ModuleManager.h"
   IMPLEMENT_MODULE(FDefaultModuleImpl, MyPluginModule);
   ```
8. **In this project.** `SpawnPacerModule.cpp` uses the primary variant with `FDefaultGameModuleImpl`; `SpawnPacerCoreModule.cpp` uses `IMPLEMENT_MODULE(FDefaultModuleImpl, SpawnPacerCore)`. Neither module needs startup logic: the plugin's classes register themselves through reflection.

## 2. `ModuleRules`: dependencies and `PCHUsage`

1. **What it is.** The C# class in `<Module>.Build.cs` that tells UnrealBuildTool how to compile one module (`Programs/UnrealBuildTool/Configuration/Rules/ModuleRules.cs`).
2. **Why it exists.** Unreal is hundreds of modules. Each one declares what it depends on, so UBT can work out include paths, link order and what to rebuild.
3. **How it works.**
   - `PublicDependencyModuleNames`: their include paths go to us *and* to every module that depends on us.
   - `PrivateDependencyModuleNames`: only to us.
   - Both link the dependency.
   - `PCHUsage = UseExplicitOrSharedPCHs`: "Shared PCHs may be used if an explicit private PCH is not set through PrivatePCHHeaderFile" (`ModuleRules.cs:217–220`).
4. **When to use which.** Public **only** if one of *your public headers* includes that module's headers. Everything else private.
5. **When not to.** Don't add modules "just in case"; each one costs build time and couples modules.
6. **Common mistakes.**
   - Making everything public: wider include paths, wider rebuilds.
   - A missing dependency: `cannot open include file` or `unresolved external symbol`.
   - A private dependency where a public header needs it: works until another module includes that header.
   - A circular dependency between two modules (UBT reports it).
7. **Example.**
   ```csharp
   PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
   PrivateDependencyModuleNames.Add("SpawnPacerCore");
   ```
8. **In this project.** The game module depends privately on `SpawnPacerCore` (only `.cpp` files will use it until S5). The plugin depends publicly on `Core`, `CoreUObject` and `Engine`, because its public headers will expose engine types. `DeveloperSettings` is added in S9.

## 3. `TargetRules`: `Type`, `DefaultBuildSettings`, `IncludeOrderVersion`

1. **What it is.** The C# class in `<Name>.Target.cs` that describes one executable: game, editor, client, server or program (`Configuration/Rules/TargetRules.cs`).
2. **Why it exists.** The same modules build into different executables with different settings and module sets.
3. **How it works.** UBT finds the class `<Name>Target` and builds its `ExtraModuleNames` plus the engine and enabled plugins. `DefaultBuildSettings` selects a versioned set of default options (`V7` = `Latest` in 5.8.4, `TargetRules.cs:170, 177`). `IncludeOrderVersion` selects which engine version's header include order applies (`Unreal5_8` = `Latest`, 235, 242).
4. **When to use it.** One file per executable type. Here: `SpawnPacer` (game) and `SpawnPacerEditor` (editor).
5. **When not to.** No `Client` or `Server` targets: this project isn't networked.
6. **Common mistakes.**
   - The class name doesn't follow `<Name>Target`.
   - Leaving an old `IncludeOrderVersion` after an engine upgrade, which hides missing-include bugs until later.
   - Expecting `Test` to build on a launcher engine: "Targets cannot be built in the Test configuration with this engine distribution" (found by UE5-UpdateBudget in its Phase 4).
7. **Example.** `Source\SpawnPacer.Target.cs` (05 A2).
8. **In this project.** `V7` and `Unreal5_8`, the values Epic's 5.8 `TP_Blank` template uses. Headline builds are packaged **Development**.

## 4. Descriptor `LoadingPhase` and plugin flags

1. **What it is.** Fields in the `.uproject` and `.uplugin` JSON that tell the engine when to load each module and how to treat each plugin.
2. **Why it exists.** Some modules must load before the engine finishes starting (rendering plugins); most can load later. Plugins need on/off and maturity flags for the editor's Plugins window.
3. **How it works.** `LoadingPhase` names a point in startup. `Default` is "Loaded at the default loading point during startup (during engine init, after game modules are loaded.)" (`Runtime/Projects/Public/ModuleDescriptor.h:46–47`); earlier phases such as `PostConfigInit` exist for low-level hooks (31–32). `EnabledByDefault` decides whether a plugin loads without being listed in the project; `IsBetaVersion` / `IsExperimentalVersion` drive the badge in the Plugins window ([research/03](Research/03_existing_solutions_gap_analysis.md) Appendix A lists these flags for the engine plugins this portfolio touches).
4. **When to use it.** `Default` unless a module must exist earlier (e.g. it provides a renderer or a config class read at startup).
5. **When not to.** Don't pick an earlier phase "to be safe": earlier modules can't rely on engine systems that aren't up yet.
6. **Common mistakes.** Loading a module later than the code that needs its classes (for example `PostEngineInit` for classes the startup map references) **[inferred, not tested]**; changing `LoadingPhase` to fix an unrelated startup error; marking a plugin Experimental, or not, without a reason.
7. **Example.** `"Modules": [ { "Name": "SpawnPacerCore", "Type": "Runtime", "LoadingPhase": "Default" } ]`.
8. **In this project.** Both modules use `Default`; the plugin is `EnabledByDefault: true`, not Beta, not Experimental (05 A5). Its world subsystems (from S5) are registered before the map loads, which is all they need.

## 5. `BuildCookRun` (RunUAT) and the packaged layout

1. **What it is.** The AutomationTool command that turns a project into a standalone game: build the game target, cook content for a platform, stage files, pack them into `.pak`/IoStore containers, and archive the result.
2. **Why it exists.** A packaged game doesn't read editor assets: content must be **cooked** (converted to platform format, editor-only data stripped).
3. **How it works.** `Engine\Build\BatchFiles\RunUAT.bat BuildCookRun …` runs UBT for the target, then `UnrealEditor-Cmd -run=Cook`, then UnrealPak, then copies the staged build to `-archivedirectory`. Flags are parsed in `Programs/AutomationTool/AutomationUtils/ProjectParams.cs` (`archivedirectory` 940, `unattended` 1053/1482, `clientconfig` 1140).
4. **When to use it.** Every headline benchmark build (never PIE or the editor).
5. **When not to.** For quick code checks: `build.bat` is enough and much faster.
6. **Common mistakes.**
   - Running the bootstrap `Build\Windows\<Name>.exe` from a script that needs the game's exit code: the real executable is `Build\Windows\<Name>\Binaries\Win64\<Name>.exe`.
   - Assets referenced only from C++ aren't cooked unless listed (`DirectoriesToAlwaysCook`).
   - Packaging a configuration the engine distribution can't build (Test on a launcher engine).
7. **Example.** `Tools\package.bat` (05 A8).
8. **In this project.** Phase 4: 516 packages cooked with 0 errors and 0 warnings; the archive is `Build\Windows\` (09 F-3).

---

## APIs added in step S1 (workload and baseline B0)

| # | API | First used in |
|---|---|---|
| 6 | `UCLASS` / `USTRUCT` / `UENUM` / `UPROPERTY` / `GENERATED_BODY` | S1 |
| 7 | `CreateDefaultSubobject`, `SetupAttachment`, `ConstructorHelpers::FObjectFinder` | S1 |
| 8 | `UWorld::SpawnActor` (plain), `FActorSpawnParameters`, collision profiles, `AActor::Destroy` | S1 |
| 9 | `FTimerManager::SetTimer` / `ClearTimer` | S1 |
| 10 | CSV profiler: `CSV_DEFINE_CATEGORY`, `CSV_CUSTOM_STAT`, `CSV_EVENT`, `CSV_METADATA` | S1 |
| 11 | `TObjectPtr`, `TSubclassOf`, `TArray`, `TConstArrayView` | S1 |
| 12 | `FPlatformTime::Cycles64` / `ToMilliseconds64` | S1 |
| 13 | `FParse`, `TAutoConsoleVariable` / `IConsoleManager`, `FRandomStream`, `FCrc` | S1 |
| 14 | `UTickableWorldSubsystem`, `ACameraActor` + `SetViewTarget`, `GFrameCounter`, `ForceGarbageCollection`, `RequestExit` | S1 |

## 6. `UCLASS` / `USTRUCT` / `UENUM` / `UPROPERTY` / `GENERATED_BODY`

1. **What it is.** Markers that Unreal Header Tool (UHT) reads before the C++ compiler runs; UHT writes the `.generated.h` code that registers the type with the reflection system.
2. **Why it exists.** C++ has no run-time type information rich enough for Unreal's needs: garbage collection (which pointers does an object hold?), the editor's details panel, Blueprint, saving, networking.
3. **How it works.** `UCLASS()` before a `UObject` subclass, `USTRUCT()` before a struct, `UENUM()` before an enum; `GENERATED_BODY()` inside pastes the generated members. `UPROPERTY(...)` marks a member reflected; specifiers decide who may see or edit it (`VisibleAnywhere`, `EditDefaultsOnly`, `VisibleInstanceOnly`, `Transient`).
4. **When to use it.** Any `UObject` pointer member (so GC sees it), anything the editor, Blueprint or the reset verifier (S8) must see.
5. **When not to.** Plain bookkeeping no other system needs (our `FRunSettings`, `WorkSink`, the drone's `Origin`): reflection costs memory and compile time.
6. **Common mistakes.** The `.generated.h` include not last; a raw `UObject*` member without `UPROPERTY` (GC can't see it and may free the object); `EditAnywhere` on default-subobject pointers (lets a designer break the actor).
7. **Example.** `UPROPERTY(VisibleInstanceOnly, Category = "SpawnPacer Demo") float Health = 100.0f;`
8. **In this project.** `ASPWaveActor` is `UCLASS(Abstract)`; the brain's gameplay state is `UPROPERTY` on purpose (the S8 verifier compares reflected state); `FSPWaveEntry` is a `USTRUCT` so the wave list can be a `UPROPERTY` array.

## 7. `CreateDefaultSubobject`, `SetupAttachment`, `ConstructorHelpers::FObjectFinder`

1. **What it is.** Constructor-time helpers: create a component as part of the class default object; record its attachment parent; find an asset.
2. **Why it exists.** An actor's components are defined once, on the class default object (CDO), and copied into each spawned instance by `NewObject` (01b §2.1).
3. **How it works.** `CreateDefaultSubobject<T>(Name)` creates a subobject with a fixed name (unique per owner). `SetupAttachment(Parent)` stores the parent; the real attachment is made at registration. `ConstructorHelpers::FObjectFinder<T>` loads an asset by path, and is only allowed inside a constructor.
4. **When to use it.** Components every instance of a class has. Assets referenced from C++ defaults.
5. **When not to.** Components added at run time (`NewObject` + `RegisterComponent`); `AttachToComponent` belongs to run time, not constructors.
6. **Common mistakes.** Two subobjects with the same name; a **non-static** `FObjectFinder` (an asset lookup in every instance's constructor); one static finder in a helper shared by several classes (the first class's asset wins); forgetting to cook assets referenced only from C++.
7. **Example.** `static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube")); Mesh->SetStaticMesh(Cube.Object);`
8. **In this project.** Each wave class keeps its own static finders and passes the meshes to `BuildBody` (05 B1); parts are named `Part00`, `Part01`, ….

## 8. `UWorld::SpawnActor` (plain), `FActorSpawnParameters`, collision profiles, `AActor::Destroy`

1. **What it is.** The engine's one way to create an actor in a world (`Private/LevelActor.cpp:456`), its options struct (`Classes/Engine/World.h:420–519`), named collision presets (`Classes/Engine/CollisionProfile.h:189–196`), and the actor-side destroy call.
2. **Why it exists.** An actor must be constructed, added to a level, registered, constructed by its scripts and begun play in a fixed order (01b §2).
3. **How it works.** A plain `SpawnActor` does all of that before it returns (01b #1–2). `SpawnCollisionHandlingOverride = AlwaysSpawn` skips the encroachment test. `Destroy()` calls `UWorld::DestroyActor`: EndPlay, unregister every component, mark as garbage (`LevelActor.cpp:839–1060`); memory is freed by a later GC.
4. **When to use it.** A few actors per frame, or when the whole cost must land now.
5. **When not to.** Hundreds in one frame: that is the hitch this project measures (B0).
6. **Common mistakes.** Ignoring a null return; using a collision method that silently moves or rejects actors in a benchmark; treating `Destroy()` as freeing memory.
7. **Example.** `World.SpawnActor<ASPWaveActor>(Entry.Class, Entry.Transform, Parameters);`
8. **In this project.** Baseline B0 in `USPBaselineSpawner` (05 B3); the drone uses `DefaultProjectile`, the crate `BlockAllDynamic`, enemies `Pawn`.

## 9. `FTimerManager::SetTimer` / `ClearTimer`

1. **What it is.** The world's timer service (`Public/TimerManager.h`).
2. **Why it exists.** Gameplay often needs "do this every N seconds" without a per-frame tick.
3. **How it works.** `SetTimer(Handle, Object, &Class::Function, Rate, bLoop)` stores a delegate bound to the object; the manager ticks once per frame and fires due timers. `ClearTimer(Handle)` removes one; `ClearAllTimersForObject(Object)` removes all of an object's (291).
4. **When to use it.** Low-frequency, time-based work.
5. **When not to.** Per-frame work (use a tick), or work that must happen at an exact frame.
6. **Common mistakes.** Assuming EndPlay or destroy clears timers: the engine doesn't (01b #11). A pooled actor's timer keeps firing in its next life.
7. **Example.** `World->GetTimerManager().SetTimer(ThinkTimer, this, &USPWaveBrainComponent::Think, 0.5f, true);`
8. **In this project.** The enemies' 0.5 s think timer, cleared by the brain in its own `EndPlay` (05 B2); the pool will clear all timers unconditionally (S7).

## 10. CSV profiler: `CSV_DEFINE_CATEGORY`, `CSV_CUSTOM_STAT`, `CSV_EVENT`, `CSV_METADATA`

1. **What it is.** Macros that write one row per frame to a CSV capture (`Core/Public/ProfilingDebugging/CsvProfiler.h:50, 56, 85, 155`).
2. **Why it exists.** Frame-by-frame numbers for whole runs, cheap enough for packaged Development builds, readable by scripts.
3. **How it works.** `CSV_DEFINE_CATEGORY(Name, bOnByDefault)` once per `.cpp`; `CSV_CUSTOM_STAT(Category, Stat, Value, ECsvCustomStatOp::Set)` sets this frame's value of a column `Category/Stat`; `CSV_EVENT(Category, Text)` adds `Category/Text` to the frame's `EVENTS` column; `CSV_METADATA(Key, Value)` adds a key to the file's last row. The capture starts and stops on events (`-csvStartOnEvent=`, `-csvStopOnEvent=`, 01b §3).
4. **When to use it.** Per-frame totals and run markers.
5. **When not to.** Per item inside a hot loop (about 50 ns per call, UE5-UpdateBudget's measurement); fine-grained timing (use Insights).
6. **Common mistakes.** Publishing per actor; reading the first header row instead of the end header (columns first written mid-capture exist only there, 01b B-2).
7. **Example.** `CSV_CUSTOM_STAT(SPBaseline, WorkMs, WorkMs, ECsvCustomStatOp::Set);`
8. **In this project.** `SPBaseline/*` per frame, `SPBench/*` events cut the analysis windows (01 §6.3), metadata makes every capture self-describing.

## 11. `TObjectPtr`, `TSubclassOf`, `TArray`, `TConstArrayView`

1. **What it is.** Engine containers and pointer types.
2. **Why it exists.** `TObjectPtr<T>` is UE5's pointer type for `UPROPERTY` object members (access tracking in editor builds, a plain pointer in packaged builds); `TSubclassOf<T>` is a `UClass*` restricted to subclasses of `T`; `TArray` is the dynamic array; `TConstArrayView` is a read-only pointer-plus-count view.
3. **How it works.** `TSubclassOf` checks the class on assignment; `TConstArrayView` converts implicitly from a `TArray`; `TArray::Reserve` allocates once; `Reset` empties but keeps the allocation; `AddDefaulted_GetRef` appends and returns a reference.
4. **When to use it.** `TObjectPtr` for every reflected object member; views for passing arrays without copying.
5. **When not to.** A view must not outlive the array it points into.
6. **Common mistakes.** Storing a `TConstArrayView` as a member; keeping references into a `TArray` while adding to it (it may reallocate).
7. **Example.** `void RequestWave(TConstArrayView<FSPWaveEntry> Entries) { Pending.Append(Entries.GetData(), Entries.Num()); }`
8. **In this project.** `Live`, `Brain`, `Camera`, `Baseline` are `TObjectPtr`; `FSPWaveEntry::Class` is a `TSubclassOf<ASPWaveActor>`.

## 12. `FPlatformTime::Cycles64` / `ToMilliseconds64`

1. **What it is.** The CPU's high-resolution counter and its conversion (`Core/Public/GenericPlatform/GenericPlatformTime.h:202`).
2. **Why it exists.** Timing short pieces of work with sub-microsecond resolution.
3. **How it works.** Two reads of a monotonic counter; the difference times the counter period.
4. **When to use it.** Timing a section of game-thread work by our own code.
5. **When not to.** Simulated time (use world time); overlapping threads (each thread's time is separate).
6. **Common mistakes.** Mixing it with `FPlatformTime::Seconds()` differences in one statistic; converting through `float` and losing precision.
7. **Example.** `const uint64 Start = FPlatformTime::Cycles64(); … ToMilliseconds64(FPlatformTime::Cycles64() - Start);`
8. **In this project.** Every spawner (baselines now, SpawnPacer from S5) times its own work with it, so the measurement cost is equal (02 §9).

## 13. `FParse`, `TAutoConsoleVariable` / `IConsoleManager`, `FRandomStream`, `FCrc`

1. **What it is.** Command-line parsing, console variables, a seeded random stream, CRC checksums.
2. **Why it exists.** Repeatable, scriptable runs: settings from the command line, one tunable value for all brains, the same random wave for the same seed, a hash to prove it.
3. **How it works.** `FParse::Value(CommandLine, TEXT("Key="), Out)` reads `-Key=value`; `FParse::Param` a bare flag. `TAutoConsoleVariable<int32>` registers a cvar at start-up; `IConsoleManager::Get().FindConsoleVariable(Name)->Set(Value, ECVF_SetByCommandline)` sets it from code. `FRandomStream(Seed)` produces the same sequence for the same seed, independent of `FMath::Rand`. `FCrc::StrCrc32` / `TypeCrc32(Value, Crc)` chain a checksum.
4. **When to use it.** Anything a benchmark must vary or reproduce.
5. **When not to.** `ECVF_Cheat` for benchmark switches (can't be set from config or `-dpcvars`, UE5-UpdateBudget 01b #11).
6. **Common mistakes.** `FMath::Rand` in a benchmark (global, shared state); a hash over values that differ by floating-point noise.
7. **Example.** `FRandomStream Random(Settings.Seed); Wave.Swap(Index, Random.RandRange(0, Index));`
8. **In this project.** `-SP…=` settings, `sp.Demo.BeginPlayWork`, the seeded wave and its hash (05 B4).

## 14. `UTickableWorldSubsystem`, `ACameraActor` + `SetViewTarget`, `GFrameCounter`, `ForceGarbageCollection`, `RequestExit`

1. **What it is.** A world subsystem that also ticks (`Engine/Public/Subsystems/WorldSubsystem.h:80`); a camera actor and the player controller's view target; the global frame counter; the GC trigger (`Classes/Engine/Engine.h:2828`); the exit request (`Core/Public/GenericPlatform/GenericPlatformMisc.h:1086`).
2. **Why it exists.** A per-world service with per-frame work; a fixed viewpoint; frame numbering for the report; a scripted GC; leaving when a run is done.
3. **How it works.** World subsystems are created with the world; `DoesSupportWorldType` filters world types (default Game, Editor and PIE, `Private/Subsystems/WorldSubsystem.cpp:29–32`); `OnWorldBeginPlay` runs before actors begin play (`Private/World.cpp:6167, 6174`); `Tick` runs once per frame after `TG_PostPhysics` (`Private/LevelTick.cpp:1778–1821`) and needs `GetStatId`. `ForceGarbageCollection(true)` only arms a full purge (`Private/UnrealEngine.cpp:2136–2140`). `RequestExit(false, CallSite)` asks the engine to quit at the end of the frame.
4. **When to use it.** Per-world managers with no map placement.
5. **When not to.** Two tickable subsystems that must run in a fixed order: there is no guaranteed order (new tickables wait in a `TMap`, `Public/Tickable.h:62`) — drive one from the other.
6. **Common mistakes.** Forgetting `DoesSupportWorldType` (the subsystem also runs in editor worlds); expecting `ForceGarbageCollection` to collect immediately.
7. **Example.** `RETURN_QUICK_DECLARE_CYCLE_STAT(USPBenchmarkSubsystem, STATGROUP_Tickables);`
8. **In this project.** The director (05 B4).

---

## APIs added in step S3 (baselines B1–B3)

| # | API | First used in |
|---|---|---|
| 15 | `SpawnActorDeferred` (`bDeferConstruction`) + `AActor::FinishSpawning` | S3 (B1) |
| 16 | `SetActorHiddenInGame`, `SetActorEnableCollision`, `SetActorTickEnabled`, `SetActorTransform` + `ETeleportType` | S3 (B3) |
| 17 | `TOptional` | S3 |
| 18 | A `UPROPERTY` `TMap` with a struct value | S3 (B3) |

## 15. `SpawnActorDeferred` (`bDeferConstruction`) + `AActor::FinishSpawning`

1. **What it is.** A spawn that stops before the construction script (`Classes/Engine/World.h:3851–3871`, `bDeferConstruction` at 476), finished later by `FinishSpawning` (`Private/Actor.cpp:4374`).
2. **Why it exists.** So the caller can set properties after construction and before the construction script and BeginPlay see them.
3. **How it works.** `SpawnActor` with `bDeferConstruction = true` still does construction **and native component registration** (`Actor.cpp:4333–4337`); it skips only `FinishSpawning`. `FinishSpawning` then runs the construction script, initialisation and BeginPlay in one call (`Actor.cpp:4415–4529`). It may be called on a later frame; it must be called exactly once (`ensure(!bHasFinishedSpawning)`, 4381).
4. **When to use it.** Setting spawn parameters before BeginPlay; splitting a spawn at the engine's deferred seam (01b §0).
5. **When not to.** Believing it defers the expensive part: registration has already happened (01b #1).
6. **Common mistakes.** Never calling `FinishSpawning` (the actor never begins play); calling it twice; a different transform at `FinishSpawning` without knowing the engine reconciles it with the spawn transform (`Actor.cpp:4386–4409`).
7. **Example.** `Parameters.bDeferConstruction = true; AActor* A = World.SpawnActor<AActor>(Class, T, Parameters); /* set things */ A->FinishSpawning(T);`
8. **In this project.** B1 (05 D1), timed as two halves (`ConstructMs`, `FinishMs`); SpawnPacer's staged spawn from S5.

## 16. `SetActorHiddenInGame`, `SetActorEnableCollision`, `SetActorTickEnabled`, `SetActorTransform` + `ETeleportType`

1. **What it is.** The actor-level switches a pool uses (`Classes/GameFramework/Actor.h:1922, 1926, 2898, 1800`).
2. **Why it exists.** Turning an actor's visibility, collision and tick on and off without destroying it.
3. **How it works.** Hidden and collision apply to the actor's components; `SetActorTickEnabled` touches **only** the actor's own tick (`Private/Actor.cpp:1754–1760`); `SetActorTransform(T, bSweep, OutHit, ETeleportType::ResetPhysics)` moves the actor and resets any physics velocity instead of sweeping.
4. **When to use it.** Parking and reusing pooled actors.
5. **When not to.** Expecting them to stop everything: component ticks, timers and gameplay state keep going (01b #11–12).
6. **Common mistakes.** Forgetting component ticks; teleporting without `ResetPhysics`; reusing an actor whose code captured its old position at BeginPlay (the drone, 05 D2).
7. **Example.** `Actor->SetActorHiddenInGame(true); Actor->SetActorEnableCollision(false); Actor->SetActorTickEnabled(false);`
8. **In this project.** B3's `Park` and reuse (05 D1); SpawnPacer's pool adds component ticks, timers, latent actions and verification (02 §11).

## 17. `TOptional`

1. **What it is.** A value that may be absent (`Core/Public/Misc/Optional.h`).
2. **Why it exists.** "No value" without a magic number or a separate flag.
3. **How it works.** `IsSet()`, `GetValue()` (asserts if empty), `*Opt`, and `if (const TOptional<T> X = F())` tests and binds in one line; `return {};` returns an empty one.
4. **When to use it.** Parsing that can fail; optional results.
5. **When not to.** Where an empty value is a programming error that should assert at once.
6. **Common mistakes.** `GetValue()` on an empty optional (an assertion).
7. **Example.** `if (const TOptional<ESPBaseline> Mode = ParseBaseline(Config)) { Configure(*Mode, ...); }`
8. **In this project.** `ParseBaseline` (05 D3); the scheduler's `while (const TOptional<FSpawnCostKey> Head = PeekHead())` (05 E2).

## 18. A `UPROPERTY` `TMap` with a struct value

1. **What it is.** A reflected map, here `TMap<TObjectPtr<UClass>, FSPPooledActors>`.
2. **Why it exists.** GC must see the actors in the map; only reflected containers are visible to it.
3. **How it works.** Keys and values must be reflectable types; a value can't be a `TArray` directly, so the array is wrapped in a `USTRUCT` with a `UPROPERTY` array. `FindOrAdd(Key)` returns a reference to a new or existing value; `Find(Key)` returns a pointer or null.
4. **When to use it.** Per-key collections of objects that must stay alive.
5. **When not to.** Hot per-frame lookups over many keys (a `TMap` lookup hashes the key).
6. **Common mistakes.** A raw, non-`UPROPERTY` map of object pointers (GC can't see them); `TArray` as the value type (UHT refuses it).
7. **Example.** `Pool.FindOrAdd(Class).Actors.Add(Actor);`
8. **In this project.** B3's pool (05 D1); SpawnPacer's per-class pools from S7.

## APIs added in step S4 (pure policy + unit tests)

| # | API | First used in |
|---|---|---|
| 19 | Automation tests: `IMPLEMENT_SIMPLE_AUTOMATION_TEST`, `EAutomationTestFlags`, `WITH_DEV_AUTOMATION_TESTS`, `Automation RunTests` | S4 |
| 20 | `TObjectKey` / `FObjectKey` | S4 |
| 21 | `TFunctionRef` | S4 |

## 19. Automation tests: `IMPLEMENT_SIMPLE_AUTOMATION_TEST`, `EAutomationTestFlags`, `WITH_DEV_AUTOMATION_TESTS`, `Automation RunTests`

1. **What it is.** The engine's unit-test framework (`Core/Public/Misc/AutomationTest.h`). `IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClass, "Path.Of.Test", Flags)` (4297) declares a test class and registers it; you write `bool FClass::RunTest(const FString& Parameters)`.
2. **Why it exists.** Tests that run inside the engine, in the editor or a game, from the Session Frontend or the command line.
3. **How it works.** Registration happens through a static object, so a test exists as soon as its module is loaded. `TestEqual(What, Actual, Expected, Tolerance)` (1989 for `double`), `TestTrue`, `TestNotNull` (2449) record an error and return false on failure; the test fails if any error was recorded. The flags need at least one context (`EditorContext`, `ClientContext`, …, `AutomationTest.h:88–95`) and **exactly one** filter (`ProductFilter`, `EngineFilter`, …, 131–133), checked by `static_assert` (4127–4133). `WITH_DEV_AUTOMATION_TESTS` is set by UBT per configuration (`UEBuildTarget.cs:6331`): on in Development, off in Shipping. From the command line, `-ExecCmds="Automation RunTests <prefix>;Quit"` runs every test whose path starts with the prefix; `Quit` waits for them, then exits with −1 if any report had errors, else 0 (`Developer/AutomationController/Private/AutomationCommandline.cpp:493–504`). Each result is logged as `Test Completed. Result={…} Name={…} Path={…}` (`AutomationControllerManager.cpp:43, 57`).
4. **When to use it.** Pure logic (this step) and, with a world, functional checks (S5 onwards).
5. **When not to.** Timing claims: a test proves behaviour, a benchmark proves cost.
6. **Common mistakes.** Two filters in the flags (a compile error); test code outside `#if WITH_DEV_AUTOMATION_TESTS`; trusting exit code 0 without checking which tests ran; dereferencing a pointer the test should have checked with `TestNotNull` (a crash ends the whole run).
7. **Example.** `IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMyTest, "SpawnPacer.Policy.Example", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter) bool FMyTest::RunTest(const FString&) { TestEqual(TEXT("sum"), 1 + 1, 2); return true; }`
8. **In this project.** `SpawnPacerPolicyTests.cpp` (05 E3), run by `Tools\run_tests.py` (05 E4).

## 20. `TObjectKey` / `FObjectKey`

1. **What it is.** A key that identifies a `UObject` by its slot in the global object array and that slot's serial number (`CoreUObject/Public/UObject/ObjectKey.h:18, 221`), not by its address.
2. **Why it exists.** A raw pointer can't tell an object from a new one that later got the same address; a `TObjectKey` can, because a reused slot gets a new serial number.
3. **How it works.** Built implicitly from a pointer (it goes through `FWeakObjectPtr`); `==` and `GetTypeHash` compare index and serial; `ResolveObjectPtr()` returns the object or null if it is gone. It doesn't keep the object alive and is invisible to GC.
4. **When to use it.** Map keys about objects you don't own: caches, statistics per class or per actor.
5. **When not to.** When you need to keep the object alive (use a `UPROPERTY` `TObjectPtr`) or access it often (resolving costs a lookup).
6. **Common mistakes.** Using a raw `UObject*` or `UClass*` as a long-lived map key: after the object is destroyed, a new one at the same address is taken for it.
7. **Example.** `TMap<TObjectKey<UClass>, double> CostByClass; CostByClass.Add(Actor->GetClass(), 0.4);`
8. **In this project.** `FSpawnCostKey::Class` (05 E1): a Blueprint class recompiled between PIE sessions mustn't inherit the old one's cost.

## 21. `TFunctionRef`

1. **What it is.** A non-owning reference to any callable with a given signature (`Core/Public/Templates/Function.h:556`), like C++26 `std::function_ref`.
2. **Why it exists.** To accept "a function" without making the callee a template and without the allocation an owning `TFunction` may need.
3. **How it works.** It stores a pointer to the callable and a pointer to a small function that calls it. It is valid only as long as the callable it was made from.
4. **When to use it.** A parameter that is called during the call and not kept.
5. **When not to.** Anything stored for later: delegates, members, async work (use `TFunction` or a delegate).
6. **Common mistakes.** Storing it in a member or a container; making one from a temporary lambda and using it after the statement ends.
7. **Example.** `static FSpawnPacerFrameStats RunFrame(double BudgetMs, FSpawnCostModel& Model, TFunctionRef<TOptional<FSpawnCostKey>()> PeekHead, TFunctionRef<double()> RunHead);`
8. **In this project.** `FSpawnPacerScheduler::RunFrame` (05 E2): the policy calls the mechanism through two borrowed functions, so the tests can pass fake jobs.

## APIs added in step S5 (subsystem + staged spawn)

| # | API | First used in |
|---|---|---|
| 22 | `FWorldDelegates::OnWorldPostActorTick` | S5 |
| 23 | `UWorldSubsystem` `Initialize` / `Deinitialize`, delegate handles (`AddUObject`, `Remove`) | S5 |
| 24 | `DECLARE_MULTICAST_DELEGATE_OneParam` | S5 |
| 25 | `TWeakObjectPtr` | S5 |
| 26 | `FTestWorldWrapper` | S5 (tests) |

## 22. `FWorldDelegates::OnWorldPostActorTick`

1. **What it is.** A global multicast delegate, `FOnWorldPostActorTick(UWorld*, ELevelTick, float)` (`Classes/Engine/World.h:4526–4527`), broadcast by `UWorld::Tick`.
2. **Why it exists.** To run code once per world tick after all actor ticking is done.
3. **How it works.** Inside `UWorld::Tick` (`Private/LevelTick.cpp`): the tick groups up to `TG_PostPhysics` (1750–1778), then every tickable object (`FTickableGameObject::TickObjects`, 1821), then `TG_PostUpdateWork` and `TG_LastDemotable` (1877, 1883), then **this broadcast** (1906), then the frame's garbage-collection check (1970). Only when actors tick: not paused, not a time-only tick (`bDoingActorTicks`, 1650–1656). Every world's tick broadcasts it, so a handler checks the world.
4. **When to use it.** Work that must come after everything else in a frame has had its chance to make requests, in a fixed place.
5. **When not to.** Work that must happen before or between particular tick groups (use a tick function); work while paused.
6. **Common mistakes.** Not checking the world (every PIE client and editor world calls you); not removing the handler (a dangling handle after the subsystem is gone).
7. **Example.** `Handle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UMySubsystem::OnPostActorTick);` … `void UMySubsystem::OnPostActorTick(UWorld* World, ELevelTick, float) { if (World == GetWorld()) { … } }`
8. **In this project.** `USpawnPacerSubsystem` does its frame's work there (05 F2): a request made by any tickable or actor is served in the same frame, whatever order tickables run in (02 §4.1, §15).

## 23. `UWorldSubsystem` `Initialize` / `Deinitialize`, delegate handles

1. **What it is.** The subsystem's start and end (`USubsystem::Initialize(FSubsystemCollectionBase&)`, `Deinitialize()`), and `FDelegateHandle`, the receipt `Add…` returns.
2. **Why it exists.** A subsystem lives exactly as long as its world; what it registers globally it must unregister itself.
3. **How it works.** `Initialize` runs when the world creates its subsystems, before `OnWorldBeginPlay`; `Deinitialize` when the world is cleaned up. `AddUObject(this, &Fn)` binds a member function and returns a handle; `Remove(Handle)` unbinds exactly that binding.
4. **When to use it.** Setting up containers and global handlers; tearing them down.
5. **When not to.** Spawning actors in `Initialize` (the world hasn't begun play: use `OnWorldBeginPlay`).
6. **Common mistakes.** Forgetting `Super::`; removing by object (`RemoveAll`) when other bindings of the same object must stay; using the world in `Deinitialize` as if it were still playing.
7. **Example.** `void UMy::Deinitialize() { FWorldDelegates::OnWorldPostActorTick.Remove(Handle); Super::Deinitialize(); }`
8. **In this project.** `USpawnPacerSubsystem` (05 F2).

## 24. `DECLARE_MULTICAST_DELEGATE_OneParam`

1. **What it is.** A macro that declares a native multicast delegate type: `DECLARE_MULTICAST_DELEGATE_OneParam(FSpawnPacerBatchCompleteDelegate, int32)`.
2. **Why it exists.** To let any number of listeners react to an event without the sender knowing them.
3. **How it works.** `AddUObject`, `AddLambda`, `AddRaw` bind; `Broadcast(Args)` calls every binding; a UObject binding is skipped once its object is gone. Not visible to Blueprint (that needs a `DYNAMIC` delegate, S9).
4. **When to use it.** Native events with zero or more listeners.
5. **When not to.** Blueprint-facing events; a single required callback (a `TFunction` is simpler).
6. **Common mistakes.** Changing the container a broadcast came from inside a handler; a lambda capturing a reference that dies before the delegate.
7. **Example.** `Pacer->OnBatchComplete.AddUObject(this, &USPBenchmarkSubsystem::HandleBatchComplete);`
8. **In this project.** `USpawnPacerSubsystem::OnBatchComplete` (05 F1), listened to by the director (05 F3) and the tests (05 F4). The subsystem collects completed batches first and broadcasts afterwards, so a handler may create batches.

## 25. `TWeakObjectPtr`

1. **What it is.** A pointer to a `UObject` that doesn't keep it alive and knows when it is gone (`Core/Public/UObject/WeakObjectPtrTemplates.h`).
2. **Why it exists.** To refer to an object someone else owns, safely.
3. **How it works.** It stores the object's index and serial number (like `TObjectKey`, 06 §20). `Get()` returns the object or null; `IsValid()` is false once the object is destroyed (marked as garbage) or collected.
4. **When to use it.** References across frames to actors you don't own: a request's half-spawned actor, the director's list of live actors.
5. **When not to.** When you must keep the object alive (a `UPROPERTY` `TObjectPtr`); in tight loops (each `Get()` is a lookup).
6. **Common mistakes.** Calling `Get()` once and keeping the raw pointer across frames; assuming "valid" means "has begun play".
7. **Example.** `if (AActor* Actor = Request.Actor.Get(); IsValid(Actor)) { Actor->FinishSpawning(T); }`
8. **In this project.** `FSpawnPacerRequest::Actor`, `USPBenchmarkSubsystem::PacedLive` and the director's weak self-capture in `OnSpawned` (05 F1, F3).

## 26. `FTestWorldWrapper`

1. **What it is.** The engine's helper for a temporary world in a test (`Engine/Public/Tests/AutomationCommon.h:30–72`).
2. **Why it exists.** Tests that need actors to really spawn and begin play.
3. **How it works.** `CreateTestWorld(EWorldType::Game)`, `BeginPlayInTestWorld()`, `TickTestWorld(DeltaTime)` (which calls `UWorld::Tick(LEVELTICK_All, …)` and advances `GFrameCounter`, `Private/Tests/AutomationCommon.cpp:220–236`); the destructor destroys the world.
4. **When to use it.** Functional tests of world subsystems and actors, from a simple automation test.
5. **When not to.** Rendering or input; anything needing a map.
6. **Common mistakes.** Callbacks that write to locals declared **after** the wrapper (the world, and its callbacks, outlive them); keeping raw pointers to actors across ticks (a tick may run garbage collection).
7. **Example.** `FTestWorldWrapper W; if (W.CreateTestWorld(EWorldType::Game) && W.BeginPlayInTestWorld()) { W.TickTestWorld(1.f / 60.f); }`
8. **In this project.** `FTestPacerWorld` in `SpawnPacerSubsystemTests.cpp` (05 F4), the pattern UE5-UpdateBudget's lifetime tests use.

## APIs added in step S6 (per-component split)

| # | API | First used in |
|---|---|---|
| 27 | `FActorSpawnParameters::CustomPreSpawnInitialization` | S6 |
| 28 | `UActorComponent::bAutoRegister`, `RegisterComponent`, `CreationMethod`; `TInlineComponentArray` | S6 |
| 29 | `UEnum` by name: `StaticEnum`, `GetValueByNameString`, `GetNameStringByValue` | S6 |

## 27. `FActorSpawnParameters::CustomPreSpawnInitialization`

1. **What it is.** A `TFunction<void(AActor*)>` in the spawn parameters (`Classes/Engine/World.h:518`).
2. **Why it exists.** To touch a new actor after it is constructed and before "other systems see this actor spawn".
3. **How it works.** `SpawnActor` calls it right after `NewObject` (the constructor and default subobjects exist) and before `PostSpawnInitialize`, so before any component is registered (`Private/LevelActor.cpp:729–733`, 01b #3).
4. **When to use it.** Changing what registration will do: here, clearing `bAutoRegister` on parts to register later.
5. **When not to.** Gameplay set-up that needs registered components or a transform (use a deferred spawn and set it before `FinishSpawning`).
6. **Common mistakes.** Capturing something that dies before the call (it runs inside `SpawnActor`, so a reference to a living request is fine); expecting the root to be placed already.
7. **Example.** `Parameters.CustomPreSpawnInitialization = [&Request](AActor* Actor) { SpawnPacer::HoldBackComponents(*Actor, Request.HeldBack); };`
8. **In this project.** `USpawnPacerSubsystem::Spawn` for `PerComponent` requests (05 G2).

## 28. `UActorComponent::bAutoRegister`, `RegisterComponent`, `CreationMethod`; `TInlineComponentArray`

1. **What it is.** `bAutoRegister` (public, `Classes/Components/ActorComponent.h:286`): whether the owner's registration pass registers this component. `RegisterComponent()` (`Private/Components/ActorComponent.cpp:2079`): registers one component with its owner's world. `CreationMethod` (431): `Native` for constructor-made components, others for construction-script and instance components. `TInlineComponentArray<T>(Actor)`: an actor's components of type `T`, in an array with inline storage.
2. **Why it exists.** Components that should exist but not be registered yet, or ever, and a way to register them later.
3. **How it works.** `IncrementalRegisterComponents` skips components whose flag is false (`Actor.cpp:6235`) and registers an unregistered parent first only if the parent's flag is set (`GetUnregisteredParent`, 6014–6034). `RegisterComponent` runs `OnRegister`, creates render and physics state (`ActorComponent.cpp:2510–2531`): indivisible.
4. **When to use it.** Holding back parts so their registration can be spread over frames.
5. **When not to.** After `FinishSpawning`: a component registered after BeginPlay gets its own BeginPlay at registration (01b #4), so the actor's BeginPlay would have missed it.
6. **Common mistakes.** Holding back a parent but not its child; forgetting to set the flag back (a later re-registration would skip the part); holding back construction-script components (they don't exist yet, 01b #5).
7. **Example.** `Part->bAutoRegister = false;` … later `Part->bAutoRegister = true; Part->RegisterComponent();`
8. **In this project.** `HoldBackComponents` and the `Register` job (05 G2); the test actor's `Dormant` part (05 G3).

## 29. `UEnum` by name: `StaticEnum`, `GetValueByNameString`, `GetNameStringByValue`

1. **What it is.** The reflection object of a `UENUM` (`StaticEnum<E>()`), and its name lookups (`CoreUObject/Private/UObject/Enum.cpp:951–1067`).
2. **Why it exists.** Converting between enum values and their authored names without a hand-written table.
3. **How it works.** `GetValueByNameString("Whole")` adds the enum's prefix when the name has no `::` (`Enum.cpp:959–964`) and compares case-insensitively by default; it returns `INDEX_NONE` when nothing matches. The generated `E…_MAX` entry is a name too, so a parser must bound the value. `GetNameStringByValue` returns the short name.
4. **When to use it.** Command-line and config parsing; readable test messages.
5. **When not to.** Hot paths (string work).
6. **Common mistakes.** Accepting the `_MAX` entry; assuming case-sensitive matching.
7. **Example.** `const int64 Value = StaticEnum<ESpawnPacerSplitMode>()->GetValueByNameString(Name);`
8. **In this project.** The director's `ParseSplitMode` and the tests' `ModeName` (05 G3, G4).

## APIs added in step S7 (pool + reset contract)

| # | API | First used in |
|---|---|---|
| 30 | `UINTERFACE`, `BlueprintNativeEvent`, `Implements<>`, `Execute_…` | S7 |
| 31 | `FTimerManager::ClearAllTimersForObject`, `FLatentActionManager::RemoveActionsForObject` / `GetNumActionsForObject`, `FPendingLatentAction` | S7 |
| 32 | `SetComponentTickEnabled` / `IsComponentTickEnabled`, `GetActorEnableCollision`, `IsHidden` | S7 |

## 30. `UINTERFACE`, `BlueprintNativeEvent`, `Implements<>`, `Execute_…`

1. **What it is.** A reflected interface: a `UINTERFACE` class (`USpawnPacerPoolable : UInterface`) for reflection and an `I` class (`ISpawnPacerPoolable`) with the functions.
2. **Why it exists.** Unrelated classes (an enemy, a projectile, a Blueprint actor) can share one contract.
3. **How it works.** A `BlueprintNativeEvent` is implemented in C++ as `Name_Implementation` and can be overridden in Blueprint. A caller asks `Object->Implements<USpawnPacerPoolable>()` and calls `ISpawnPacerPoolable::Execute_OnPoolReleased(Object)`, which reaches the C++ or the Blueprint implementation. Calling the `I` function directly would miss a Blueprint implementation.
4. **When to use it.** A contract a plugin defines and game classes fulfil.
5. **When not to.** One concrete base class would do.
6. **Common mistakes.** `Cast<ISpawnPacerPoolable>` on a Blueprint-only implementer (it is null); forgetting `_Implementation`; not exporting the `I` class when another module's classes inherit it.
7. **Example.** `if (Actor.Implements<USpawnPacerPoolable>()) { ISpawnPacerPoolable::Execute_OnPoolReleased(&Actor); }`
8. **In this project.** `Park` / `Unpark` (05 H2), `ASPWaveActor` (05 H3), the pool test actor (05 H4).

## 31. `ClearAllTimersForObject`, `RemoveActionsForObject` / `GetNumActionsForObject`, `FPendingLatentAction`

1. **What it is.** `FTimerManager::ClearAllTimersForObject(const void*)` (`Engine/Public/TimerManager.h:291`) clears every timer whose delegate is bound to that object. `FLatentActionManager::RemoveActionsForObject` (`Classes/Engine/LatentActionManager.h:138`) removes an object's latent actions (Delay, MoveTo…); `GetNumActionsForObject` (149) counts them; `FPendingLatentAction` is the base of a latent action.
2. **Why it exists.** Stopping deferred work that belongs to an object.
3. **How it works.** Timers are cleared at once. Latent removal is **queued** and applied at the next latent update (`Private/LatentActionManager.cpp:52–74`), so a count read straight after it still includes them.
4. **When to use it.** Parking a pooled actor: its last life's timers and latent actions must not fire in the next.
5. **When not to.** Expecting the engine to do it on destroy or EndPlay (it doesn't, 01b #11).
6. **Common mistakes.** Clearing only the actor, not its components (a component's timer is bound to the component); checking the latent count in the same frame.
7. **Example.** `Timers.ClearAllTimersForObject(Component); Latent.RemoveActionsForObject(Component);`
8. **In this project.** `Park` (05 H2); the test `TimerFromUseNeverFiresAfterReuse` (05 H4).

## 32. `SetComponentTickEnabled` / `IsComponentTickEnabled`, `GetActorEnableCollision`, `IsHidden`

1. **What it is.** A component's tick switch (`Classes/Components/ActorComponent.h:1002, 1014`); the actor's collision and visibility state.
2. **Why it exists.** Reading the state before switching it off, so it can be restored exactly.
3. **How it works.** `SetActorTickEnabled` touches only the actor's own tick (06 §16), so a pool switches every ticking component off itself and remembers which.
4. **When to use it.** Parking and unparking.
5. **When not to.** Switching a component on that was off before parking (it may be off on purpose).
6. **Common mistakes.** Turning every component's tick on at unpark.
7. **Example.** `if (Component->IsComponentTickEnabled()) { Parked.TickingComponents.Add(Component); Component->SetComponentTickEnabled(false); }`
8. **In this project.** `Park` / `Unpark` (05 H2).

## API added in step S8 (verifier)

## 33. `TFieldIterator<FProperty>` and `FProperty::ExportTextItem_InContainer`

1. **What it is.** Reflection: iterate a class's properties (`TFieldIterator`) and print one property's value as text (`CoreUObject/Public/UObject/UnrealType.h:592`).
2. **Why it exists.** The engine's own copy, paste, config and diff tools need every reflected value in a generic form.
3. **How it works.** `ExportTextItem_InContainer(Out, Object, nullptr, nullptr, PPF_None)` writes the value; object references are written as paths, and a dynamic multicast delegate is written as its invocation list (`FMulticastDelegateProperty`), so a binding left behind shows up.
4. **When to use it.** Comparing an object with an earlier state of itself, field by field, without per-class code.
5. **When not to.** Every frame in a shipped game (string work for every property); plain C++ members (invisible).
6. **Common mistakes.** Comparing transforms that legitimately change; expecting non-`UPROPERTY` state to show.
7. **Example.** `for (TFieldIterator<FProperty> It(Obj.GetClass()); It; ++It) { FString T; It->ExportTextItem_InContainer(T, &Obj, nullptr, nullptr, PPF_None); }`
8. **In this project.** `FSpawnPacerResetVerifier::Capture` (05 I1).

## APIs added in Stage A (S8's rest, S9, Phase 7 tests and Phase 8 tools)

| # | API | First used in |
|---|---|---|
| 34 | `UDeveloperSettings`, `UCLASS(config = Game, defaultconfig)`, `UPROPERTY(config)`, `GetDefault` / `GetMutableDefault` | S9 |
| 35 | `TSoftClassPtr<T>` and `LoadSynchronous` | S9 |
| 36 | `TAutoConsoleVariable`, `IConsoleManager::FindConsoleVariable`, `IConsoleVariable::Set`, `[ConsoleVariables]` and the `-ini:` override | S9, Phase 8 |
| 37 | `DECLARE_DYNAMIC_MULTICAST_DELEGATE_*`, `UPROPERTY(BlueprintAssignable)`, `FScriptDelegate::BindUFunction`, `AddUniqueDynamic` | S8, S9 |
| 38 | `UFUNCTION(BlueprintCallable / BlueprintPure)`; calling one through reflection: `FindFunction`, `ProcessEvent`, `FStructOnScope` | S9 |
| 39 | `UEngine::AddOnScreenDebugMessage` | S9 |
| 40 | `UObject::SaveConfig` / `LoadConfig` with a file name | S9 test |
| 41 | `TActorRange` / `TActorIterator` | S8, Phase 7 |
| 42 | Run-time components and attachment: `NewObject` + `RegisterComponent` + `AddInstanceComponent`, `AttachToActor` | S8 |
| 43 | Memory in captures: `-LLM` and the CSV profiler's memory stats | Phase 8 (SC6) |
| 44 | Test helpers: `AddExpectedMessagePlain`, `CollectGarbage` | Phase 7 |

## 34. `UDeveloperSettings`, `config = Game, defaultconfig`, `UPROPERTY(config)`

1. **What it is.** A base class for project settings (`DeveloperSettings/Public/Engine/DeveloperSettings.h:22`, `UCLASS(Abstract, MinimalAPI)`). A subclass appears under **Project Settings** by itself; `config = Game` says its values live in the Game ini, `defaultconfig` that the editor saves them to `Config/DefaultGame.ini` (the project's file, under source control) instead of the per-user `Saved` copy. Only `UPROPERTY(config, …)` members are saved and loaded.
2. **Why it exists.** One place for a system's designer-facing values, with no code to read or write files.
3. **How it works.** The class default object (CDO) is filled from the ini hierarchy when the class is loaded; `GetDefault<USpawnPacerSettings>()` returns that CDO (`CoreUObject/Public/UObject/UObjectGlobals.h:2195`). The section name is the class path, `[/Script/SpawnPacerCore.SpawnPacerSettings]`.
4. **When to use it.** Values a designer sets per project: our budget, K, verifier switch and class rules.
5. **When not to.** Values that change per level or per actor (a Data Asset or a property on the actor), or per player (`config = GameUserSettings`).
6. **Common mistakes.** Forgetting `config` on the `UPROPERTY` (shown, never saved); forgetting the `DeveloperSettings` module dependency (link error); reading the settings every frame instead of once; writing to `GetMutableDefault` at run time and expecting it to be saved.
7. **Example.** `UCLASS(config = Game, defaultconfig) class UMySettings : public UDeveloperSettings { GENERATED_BODY() public: UPROPERTY(config, EditAnywhere) float BudgetMs = 2.f; };`
8. **In this project.** `USpawnPacerSettings` (05 K1), read once per world in `USpawnPacerSubsystem::ApplySettings` (05 K2). `DeveloperSettings` is a **public** dependency of SpawnPacerCore because a public header derives from it.

## 35. `TSoftClassPtr<T>` and `LoadSynchronous`

1. **What it is.** A reference to a class by path (`/Script/Module.Class` or `/Game/…/BP.BP_C`) that does not load it (`CoreUObject/Public/UObject/SoftObjectPtr.h`). `LoadSynchronous()` (line 1008) returns the `UClass*`, loading it if needed.
2. **Why it exists.** Settings that list Blueprint classes would otherwise load all of them when the settings load (at engine start).
3. **How it works.** It stores an `FSoftObjectPath`; `Get()` finds the object only if already in memory; `LoadSynchronous()` finds or loads it, and returns null (with the engine's "Failed to find object" warning) if the path names nothing.
4. **When to use it.** A class chosen in settings or data, resolved at a known safe moment.
5. **When not to.** During gameplay frames (a synchronous load is a hitch), or when the class must always be loaded anyway (use `TSubclassOf`).
6. **Common mistakes.** Calling `Get()` and assuming null means "no such class" (it may only be unloaded); resolving it every frame.
7. **Example.** `if (UClass* Class = Rule.Class.LoadSynchronous()) { SetClassRule(Class, Rule.SplitMode); }`
8. **In this project.** `FSpawnPacerClassRule::Class`, resolved once in `ApplySettings` at world start; an unresolved rule is skipped with a warning (test `SpawnPacer.Settings.ReachTheSubsystem`).

## 36. `TAutoConsoleVariable`, `FindConsoleVariable`, `Set`, `[ConsoleVariables]`, `-ini:`

1. **What it is.** A console variable registered at static-initialisation time (`Core/Public/HAL/IConsoleManager.h:1969`), read with `GetValueOnGameThread()`. `IConsoleManager::Get().FindConsoleVariable(Name)` (line 1213) finds any variable by name; `IConsoleVariable::Set(Value, ECVF_SetByCode)` sets it with a priority.
2. **Why it exists.** Live tuning and switches without a rebuild: typed in the console, set in `[ConsoleVariables]` of `Engine.ini`, or on the command line.
3. **How it works.** Every set carries a priority ("set by" constructor, ini, command line, code, console…); a lower-priority set cannot overwrite a higher one. At start the engine applies `Engine.ini [ConsoleVariables]` (`Core/Private/Misc/ConfigCacheIni.cpp:6971`); a value for a variable that a plugin registers later is kept and handed over when it registers (`ECVF_CreatedFromIni`, `Core/Private/HAL/ConsoleManager.cpp:3328`). In non-shipping builds `-ini:Engine:[ConsoleVariables]:sp.Enabled=0` overrides an ini key from the command line (`ConfigCacheIni.cpp:1716`, `ALLOW_INI_OVERRIDE_FROM_COMMANDLINE`, `ConfigCacheIni.h:57`).
4. **When to use it.** A debug overlay, a kill switch, an override of a setting for one session or one benchmark run.
5. **When not to.** As the main configuration (settings are discoverable and saved; cvars are not), or read in a tight loop through `FindConsoleVariable` (cache the pointer).
6. **Common mistakes.** Marking a variable `ECVF_Cheat` (it can't then be set from ini or the command line, UE5-UpdateBudget 06); setting at a lower priority than the last set and wondering why nothing changes; a test that changes a cvar and doesn't put it back.
7. **Example.** `static TAutoConsoleVariable<float> CVarBudget(TEXT("sp.BudgetMs"), -1.f, TEXT("…"), ECVF_Default); const float Override = CVarBudget.GetValueOnGameThread();`
8. **In this project.** `sp.Enabled`, `sp.BudgetMs`, `sp.Pool.VerifyReset`, `sp.Debug` (05 K2); `FScopedCVar` in the tests (05 L2); the pass-through benchmark configuration `SPSOff` sets `sp.Enabled 0` with the `-ini:` override and the capture records `SPPacing` (05 L4).

## 37. Dynamic multicast delegates, `BlueprintAssignable`, `BindUFunction`, `AddUniqueDynamic`

1. **What it is.** `DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FName, Type, ParamName)` (`Core/Public/Delegates/DelegateCombinations.h:53`) declares a delegate type that reflection can see and serialise; a `UPROPERTY(BlueprintAssignable)` of that type is an event Blueprint graphs can bind to.
2. **Why it exists.** Native multicast delegates (06 §24) take lambdas and raw pointers that Blueprint can't use; a dynamic delegate stores (object, function name) pairs.
3. **How it works.** Binding needs a `UFUNCTION` on a `UObject`: `AddDynamic(Obj, &UMyClass::Fn)` (or `AddUniqueDynamic`, which skips a duplicate) from C++, `FScriptDelegate::BindUFunction(Obj, Name)` (`Core/Public/UObject/ScriptDelegates.h:583`) + `Add` by name, or a Blueprint "Bind Event" node. `Broadcast` calls each bound function through `ProcessEvent`, so it is slower than a native delegate. A bound object that dies is skipped (weak).
4. **When to use it.** An event Blueprint must handle: our batch-complete and actor-spawned events.
5. **When not to.** Hot paths in C++ only (use the native delegate; we keep `OnBatchComplete` for C++).
6. **Common mistakes.** Binding a function that is not a `UFUNCTION` (fails at run time with an ensure); parameter names that differ from the declaration; forgetting to clear a binding on a pooled actor (the verifier's `Delegate` kind exists for this).
7. **Example.** `Pacer->OnBatchCompleted.AddDynamic(this, &UMyWidget::HandleBatch);`
8. **In this project.** `OnBatchCompleted`, `OnActorSpawned` on the subsystem (05 K2); `ASPLeakyGrunt::OnUsed` (05 J1); the test actor's `OnUsed` and `USpawnPacerTestListener` (05 L1). Their exported text is the invocation list, which is how the verifier sees a binding left behind (06 §33).

## 38. `BlueprintCallable` / `BlueprintPure`; calling a UFunction through reflection

1. **What it is.** `UFUNCTION(BlueprintCallable)` makes a node with execution pins; `BlueprintPure` a node without (a getter). Reflection can call any `UFUNCTION`: `UObject::FindFunction(Name)` (`CoreUObject/Public/UObject/Object.h:1258`), a parameter frame laid out like the function's parameters (`FStructOnScope(Function)`, `CoreUObject/Public/UObject/StructOnScope.h`), and `UObject::ProcessEvent(Function, Frame)` (line 1490), which is how the Blueprint VM calls native code.
2. **Why it exists.** Designers can drive a C++ system from Blueprint; tools can call functions they only know by name.
3. **How it works.** UHT writes a thunk per `UFUNCTION` that reads the parameters out of the frame and calls the C++ function; default argument values are the node's defaults (the frame itself starts zeroed).
4. **When to use it.** A small, stable API: create a batch, request a spawn or a release, cancel, set a rule, read a count.
5. **When not to.** Functions that take C++-only types (`TFunction`, rvalue references): `RequestSpawn(FSpawnPacerSpawnParams&&)` stays C++; Blueprint gets `RequestSpawnFromBlueprint` with plain parameters and an event instead of a callback.
6. **Common mistakes.** `BlueprintPure` on a function with side effects (it runs once per connected pin); exposing everything; in reflection calls, forgetting a parameter (it stays zero, not the C++ default).
7. **Example.** `FStructOnScope Frame(Fn); Obj->ProcessEvent(Fn, Frame.GetStructMemory());`
8. **In this project.** The subsystem's Blueprint API (05 K2) and the test `SpawnPacer.Blueprint.ApiWorksThroughReflection` (05 L2), which calls it exactly this way in a game world (not in a Blueprint asset in PIE; see 09).

## 39. `UEngine::AddOnScreenDebugMessage`

1. **What it is.** Text drawn on the game viewport for a time (`Engine/Classes/Engine/Engine.h:2197`).
2. **Why it exists.** Quick, build-independent debugging output (not in Shipping).
3. **How it works.** A message with the same `uint64` key replaces the previous one, so a per-frame line doesn't scroll; a time of 0 shows it for one frame.
4. **When to use it.** A live status line behind a cvar.
5. **When not to.** As a log (it isn't saved); in hot code without a switch (string formatting each frame).
6. **Common mistakes.** Key `-1` (adds a new line every frame); not checking `GEngine`.
7. **Example.** `GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.f, FColor::Green, Line);`
8. **In this project.** `ShowDebugLine` behind `sp.Debug 1` (05 K2): paced or pass-through, spent / budget, predicted, jobs (forced, cold), pending, parked.

## 40. `UObject::SaveConfig` / `LoadConfig` with a file name

1. **What it is.** `SaveConfig(uint64 RequiredPropertyFlags = CPF_Config, const TCHAR* Filename = nullptr, FConfigCacheIni* = GConfig, bool bAllowCopyToDefaultObject = true)` (`CoreUObject/Public/UObject/Object.h:1283`) and `LoadConfig(UClass* = nullptr, const TCHAR* Filename = nullptr, …)` (line 1389).
2. **Why it exists.** Writing and reading an object's `config` properties.
3. **How it works.** With a file name that the config system doesn't know yet, `SaveConfig` adds a temporary branch, writes, flushes it to disk and removes it (`Private/UObject/Obj.cpp:3689–3703`, and the flush at the end); `LoadConfig` then finds the file through `FConfigCacheIni::Find`, which reads it from disk (`Core/Private/Misc/ConfigCacheIni.cpp:4403–4441`). With `bAllowCopyToDefaultObject = true` and `GConfig`, the saved values are also copied to the class default object.
4. **When to use it.** A round-trip test that must not touch the project's real `DefaultGame.ini`.
5. **When not to.** To change project settings at run time (the editor's settings UI does that).
6. **Common mistakes.** Leaving `bAllowCopyToDefaultObject` true in a test (it changes the defaults every later test reads).
7. **Example.** `Saved->SaveConfig(CPF_Config, *Ini, GConfig, false); Loaded->LoadConfig(nullptr, *Ini);`
8. **In this project.** `SpawnPacer.Settings.RoundTripThroughIni` (05 L2). The file it wrote holds, for example, `ClassRules=(Class="/Script/SpawnPacerCore.SpawnPacerTestPartsActor",SplitMode=PerComponent,PoolCap=7,VerifierIgnore=("Uses"))`.

## 41. `TActorRange` / `TActorIterator`

1. **What it is.** Iterators over a world's actors of a class (`Engine/Public/EngineUtils.h:569, 621`).
2. **Why it exists.** Finding actors without keeping a list.
3. **How it works.** Walks the world's actor list filtered by class (all levels).
4. **When to use it.** Once, at the end of a run or in a test.
5. **When not to.** Every frame on a big world (keep your own list).
6. **Common mistakes.** Forgetting `#include "EngineUtils.h"`; expecting it to skip actors pending destruction.
7. **Example.** `for (ASPWaveActor* Actor : TActorRange<ASPWaveActor>(World)) { … }`
8. **In this project.** `WriteSoakReport` sums the use-timer firings of every pooled actor (05 J2); the teardown test finds the half-spawned actor (05 L3).

## 42. Run-time components and attachment

1. **What it is.** `NewObject<USceneComponent>(Actor, Name)` + `RegisterComponent()` + `AActor::AddInstanceComponent` (`Engine/Classes/GameFramework/Actor.h:4348`) adds a component during play; `AttachToActor(Parent, FAttachmentTransformRules::KeepWorldTransform)` (line 2029) attaches an actor.
2. **Why it exists.** Gameplay adds markers, effects and carried items at run time.
3. **How it works.** A component created with the actor as outer joins the actor's owned components; `AddInstanceComponent` lists it as an instance component (so it is saved and shown in details); `DestroyComponent` and `RemoveInstanceComponent` undo it. Attaching an actor adds its root to the parent's root `AttachChildren`.
4. **When to use it.** Here: the seeded defects of SC5.
5. **When not to.** Components every instance has (create them in the constructor).
6. **Common mistakes.** Forgetting `RegisterComponent` (the component does nothing); on a pooled actor, leaving such a component or an attached actor behind (the verifier's `ComponentSet` and `Attachment` kinds).
7. **Example.** `USceneComponent* Marker = NewObject<USceneComponent>(this); Marker->RegisterComponent(); AddInstanceComponent(Marker);`
8. **In this project.** `ASPLeakyGrunt::SimulateUse` and its release (05 J1); the verifier test (05 L2). One change is seen as two kinds: an added component also changes the actor's `InstanceComponents` (`ActorProperty`); an attached actor also changes the root's `AttachChildren` (`ComponentProperty`) (09, Mega-polish finish).

## 43. Memory in captures: `-LLM` and the CSV profiler's memory stats

1. **What it is.** The CSV profiler writes `PhysicalUsedMB`, `VirtualUsedMB`, `MemoryFreeMB` every frame (`Core/Private/ProfilingDebugging/CsvProfiler.cpp:4188–4190`). The Low-Level Memory Tracker (LLM) counts allocations by tag when the game starts with `-LLM` (`Core/Private/HAL/LLM/LLM.cpp:2318`); while a CSV capture runs it adds its tag totals as `LLM/…` columns (categories `LLM`, `LLMPlatform`, line 952; published at 2262–2265). LLM is compiled into Development (`Core/Public/HAL/LowLevelMemTrackerDefines.h:26`).
2. **Why it exists.** Process memory is coarse and moves with the allocator's caching; LLM says what the memory is for.
3. **How it works.** LLM hooks every allocation, so it costs time: `-LLM` runs measure memory, never frame time.
4. **When to use it.** SC6: the cost of 500 parked actors against 500 live ones.
5. **When not to.** In a timing run.
6. **Common mistakes.** Reading memory in a timing run; comparing one frame instead of a window median; forgetting that freed memory isn't returned to the OS at once (PhysicalUsedMB after a despawn stays high).
7. **Example.** `SpawnPacer.exe … -LLM` and read the `LLM/TrackedTotal` column (the "Tracked Total" stat, `LLM.cpp:1190`; one column per tag also appears, e.g. `LLM/UObject`).
8. **In this project.** The memory batch (09, Mega-polish finish) and `sc_report.py` (05 L4).

## 44. Test helpers: `AddExpectedMessagePlain`, `CollectGarbage`

1. **What it is.** `FAutomationTestBase::AddExpectedMessagePlain(Text, Verbosity, …)` (`Core/Public/Misc/AutomationTest.h:1796`) declares a log line the test expects, so it neither fails nor warns the test; `CollectGarbage(KeepFlags)` (`CoreUObject/Public/UObject/UObjectGlobals.h:952`) runs a full garbage collection.
2. **Why it exists.** Tests of failure paths log warnings on purpose; a leak test needs the collector to have run.
3. **How it works.** An expected message is matched (here: contains) and counted; a missing one fails the test. After `CollectGarbage`, an object nothing references is gone, so `TWeakObjectPtr::Get(true)` returns null even for objects that were only marked as garbage.
4. **When to use it.** The unresolvable class rule; the world-teardown test.
5. **When not to.** To hide warnings the test didn't intend to cause.
6. **Common mistakes.** Expecting only your own message (the engine logged its own first, "Failed to find object"); checking `IsValid()` before a GC and calling that "freed".
7. **Example.** `AddExpectedMessagePlain(TEXT("can't be found"), ELogVerbosity::Warning);`
8. **In this project.** `SpawnPacer.Settings.ReachTheSubsystem`, `SpawnPacer.EdgeCases.WorldEndsWithParkedAndHalfSpawned` (05 L2, L3).

## APIs added for the Showcase (Stage B, media only, 2026-12-21)

None of these is used by the plugin, the benchmark or the tests. They exist for the dressed Showcase map, its renders and its captures (05 Part N and Part S).

| # | API | First used in |
|---|---|---|
| 45 | Dressing a mesh component at run time: `SetStaticMesh`, `EmptyOverrideMaterials`, `SetMaterial`, `SetCastShadow`; `FName::LexicalLess`; `FApp::GetDeltaTime` | `ASPShowcaseDirector` |
| 46 | Editor Python, Interchange, Movie Render Queue and auto-playing sequences | `Tools\showcase\ue_*.py`, `run_mrq.py` |
| 47 | Rendering and capture settings the Showcase depends on | scene script, capture script |

## 45. Dressing a mesh component at run time; `FName::LexicalLess`; `FApp::GetDeltaTime`

1. **What it is.**
   - `UStaticMeshComponent::SetStaticMesh(UStaticMesh*)` (`Engine/Classes/Components/StaticMeshComponent.h:450`) changes which mesh a component draws.
   - `UMeshComponent::EmptyOverrideMaterials()` (`MeshComponent.h:101`) removes every per-component material override; `SetMaterial(Slot, Material)` sets one.
   - `UPrimitiveComponent::SetCastShadow(bool)` (`PrimitiveComponent.h:1965`).
   - `FName::LexicalLess(const FName&)` (`Core/Public/UObject/NameTypes.h:826`) compares two names as text.
   - `FApp::GetDeltaTime()` (`Core/Public/Misc/App.h:587`) is the real length of the last frame in seconds.
2. **Why it exists.** One actor class can show different meshes without a subclass per look. The lexical compare exists because `FName`'s default comparison is by table index: fast, but not alphabetical. `FApp`'s delta is the application's time step, before a world clamps or dilates it.
3. **How it works.** `SetStaticMesh` on a registered component marks its render state dirty, so the renderer rebuilds the component's proxy; on a component that is not registered yet (a fresh spawn before `BeginPlay`) it only stores the pointer, and the one registration that follows uses the new mesh. A material override lives on the component and wins over the mesh's own material for that slot.
4. **When to use it.** Variation on one class (props, skins); presentation code that must not change the class.
5. **When not to.** When the looks differ in behaviour or collision: that is a different class. Not per frame: each change rebuilds render state.
6. **Common mistakes.**
   - Reusing a pooled actor without clearing the overrides: the last look's material stays on a slot the new look doesn't set (the director calls `EmptyOverrideMaterials` first).
   - Sorting components by `FName` with `<` and expecting `Part02` before `Part10`.
   - Reading `DeltaSeconds` of `Tick` to find a hitch: the world clamps it and a fixed-step run makes it constant. `FApp::GetDeltaTime` of a real-time run is the real frame; **this** frame's value describes the frame before.
   - Assuming a mesh's own material suits the component: a translucent material on a Nanite mesh logs a warning on every `SetStaticMesh` (the lantern's glass, 07).
7. **Example.**
   ```cpp
   Mesh->SetStaticMesh(Prop);
   Mesh->EmptyOverrideMaterials();
   Mesh->SetMaterial(1, GlowMaterial);
   ```
8. **In this project.** `ASPShowcaseDirector::Dress` puts cargo props on the benchmark actors' mesh components inside the spawn request's `Initialize` callback (before `BeginPlay` on a fresh spawn, after `OnPoolAcquired` on a reuse); `Tick` uses `FApp::GetDeltaTime` for the status line's "worst frame" (05 N1).

## 46. Editor Python, Interchange, Movie Render Queue and auto-playing sequences

1. **What it is.** The `PythonScriptPlugin` runs Python inside the editor with the `unreal` module, which exposes reflected classes and functions (`unreal.EditorAssetLibrary`, `unreal.LevelEditorSubsystem`, `unreal.MaterialEditingLibrary`, `unreal.InterchangeManager`, …). The commandlet `-run=pythonscript -script="file.py"` runs one file without a window (`PythonScriptCommandlet.cpp:15-38` parses `-Script=`). Movie Render Queue renders a Level Sequence from the command line with `-LevelSequence=` and `-MoviePipelineConfig=` (`MovieRenderPipelineCommandLine.cpp:148,153`; usage text at `:203-209`). An `ALevelSequenceActor` plays a sequence in game; its playback settings hold `bAutoPlay` and `LoopCount` (`MovieSceneSequencePlaybackSettings.h:70,74`; `-1` loops forever).
2. **Why it exists.** Repeatable content work: the same script rebuilds the same scene, so the scene is defined by code in git, not by an uncommitted binary map.
3. **How it works.**
   - Python property names are the C++ names in snake case without the `b` prefix (`bRealTimeCapture` → `real_time_capture`). Structs come back as copies, so a changed struct is set back (`get_editor_property` → change → `set_editor_property`).
   - **A `USTRUCT(BlueprintType)` of the game module is a Python class too**: the scene script builds `unreal.SPShowcaseLook()` and `unreal.SPShowcasePart()` and writes them to the director's `Looks` (05 N1).
   - Interchange imports a glTF file through a stack of pipeline assets; a copy of Epic's default pipeline with changed settings is passed with `ImportAssetParameters.override_pipelines`.
   - Movie Render Queue runs the map in `-game` mode with the editor binary and takes control of time: the game's clock moves one temporal sample at a time (1/120 s for 30 fps with 4 samples). For each camera cut it renders warm-up frames, then the samples it accumulates into one output frame.
4. **When to use it.** Building or batch-changing assets and maps; renders that must be reproducible.
5. **When not to.** Runtime code, and anything a C++ class should own. Python is editor-only here, and the four plugins are not in the `.uproject`: each script run turns them on with `-EnablePlugins=` (`PluginManager.cpp:1546`), so neither package contains them.
6. **Common mistakes.**
   - In a commandlet the asset registry is not scanned up front: a path lookup fails until `scan_paths_synchronous` runs.
   - `unreal.log` lines go to the project's log file (`Saved\Logs`), not to the commandlet's console: a job log without them does not mean the script did nothing.
   - A property named like a Python keyword (`Class`) can't be set by keyword; the look's member is `ActorClass`.
   - Previewing a timed shot with fewer temporal samples than the final: the game clock steps per sample, so a wave arrives at a different film frame (`CFG_ShotPreview` keeps the final's 4 samples).
   - A map with an auto-playing sequence rendered by Movie Render Queue (two sequences fight over the camera), which is why the live map is a separate copy.
7. **Example.** `les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem); les.load_level("/Game/Showcase/Maps/Showcase"); …; les.save_current_level()`
8. **In this project.** Import, scene, cameras, sequences, presets and the live map are all built by `Tools\showcase\ue_*.py` (05 Part S). **Limit:** on-screen debug text and `stat` displays are not in Movie Render Queue frames, so the frame-time graph and the `sp.Debug` lines come from a real-time capture of the packaged build (08, "Showcase media").

## 47. Rendering and capture settings the Showcase depends on

| Setting | What and why (UE 5.8.4) | Common mistake |
|---|---|---|
| `UMaterial::bIsSky` (`Material.h:1090`), Python `is_sky` | Marks the sky-dome material as sky: it is what a real-time sky-light capture sees | An ordinary unlit material on a dome: the real-time capture ignores it |
| `USkyLightComponent::bRealTimeCapture` (`SkyLightComponent.h:105-108`) | The sky light captures the sky dome, so ambient light and reflections match the visible sky | A separately rotated cubemap that doesn't match the dome |
| `UExponentialHeightFogComponent::FogCutoffDistance` (`ExponentialHeightFogComponent.h:128`), `InscatteringColorCubemapAngle` (`:66`) | The fog takes its colour from the HDRI (rotated like the dome). The cut-off (30 km) stops the height fog in front of the sky dome, which is 100 km away. **Found by rendering:** without it the dome was fully fogged; the sky was a blurred copy of itself and turning the HDRI barely moved the sun's glow | Tuning the sky's rotation while the fog hides the sky |
| Post-process `DynamicGlobalIlluminationMethod` / `ReflectionMethod` = Lumen | Lumen for this map only, through its unbound post-process volume. The project's defaults stay as the benchmark measured them | Changing the project setting, which would change the benchmark's rendering cost |
| `r.GenerateMeshDistanceFields` (default 0, `DistanceFieldAtlas.cpp:55-56`) | Lumen's software tracing needs mesh distance fields. Switched on per process with `-ini:Engine:[/Script/Engine.RendererSettings]:r.GenerateMeshDistanceFields=True` for the renders and the runtime, and for the Showcase cook only through UAT's `-AdditionalCookerOptions` (`ProjectParams.cs:26,758`) | Turning it on in `DefaultEngine.ini`: every bench cook would build and load distance fields |
| Material usage `MATUSAGE_Nanite` (`MaterialInterface.h:115`) | Imported glTF material instances did not carry it, so `-game` runs would draw the default material on the Nanite meshes; the scene script sets an instance-level usage override, and `M_SC_LanternGlass` sets it on the base material | Fixing it only in the editor viewport, where the flag is added on the fly |
| `UStaticMesh::SetMaterial` (`StaticMesh.h:2367`), Python `set_material` | The lantern mesh itself gets the glowing glass in slot 1, replacing the imported translucent glass a Nanite mesh can't draw | Leaving the translucent material on the mesh and overriding per component: every spawn then logs a warning before the override is set |
| `bUseBorderlessWindow` (`GeneralProjectSettings.h:76`, read at `GameEngine.cpp:553`) with `-WinX=`/`-WinY=` (`GameEngine.cpp:567`) | A borderless 1920×1080 game window at the top-left of the 2560×1600 display: the client area is exactly the capture area | A bordered window at 0,0: its frame pushes the client area off the screen edge |
| `bAllowHighDPIInGameMode` (`UserInterfaceSettings.h:196`, `False` in `BaseEngine.ini:1477`; read by `FSlateApplication::InitHighDPI`, `SlateApplication.cpp:1010-1035`) and `-ForceRes` (`GameEngine.cpp:413-414`) | A packaged game is DPI-unaware by default, so on this 150 % display Windows would bitmap-stretch its window. Set to `True` with `-ini:` for the capture run only, `-ResX/-ResY` are physical pixels. `-ForceRes` keeps the engine from shrinking the window | Trusting the requested size: the capture script checks the real client rectangle from a DPI-aware process and refuses to record otherwise |
| `t.MaxFPS` (`UnrealEngine.cpp:12137`) with `-novsync` (`UnrealEngine.cpp:2559`) | The recording's frame pacing: the engine's own limiter holds 60 frames per second. Set with `-ExecCmds=` for the capture run only | Relying on VSync for 60 fps on a 165 Hz display |
| `stat unitgraph` (`UEngine::ToggleStatUnitGraph`, `UnrealEngine.cpp:19879-19893`) | The engine's frame, game, draw and GPU times as lines and as a graph over time; switching it on also switches on `stat unit`. In the recording it is the "frame-time overlay": a burst wave is a spike, a paced wave is flat | Reading it as a benchmark: Lumen, a dense scene and a screen recorder run beside the game |
| `stat raw` (`UEngine::ToggleStatRaw`, `UnrealEngine.cpp:19925-19941`; used at `UnrealClient.cpp:455-464`) | Makes the unit graph plot each frame's own time instead of the smoothed value (the graph's title changes to "(Raw timings)", `UnrealClient.cpp:1123`); switching it on forces the graph on. With the default smoothing a single 76 ms frame was a small bump; raw, it is one spike with its value printed beside it. The graph's "33.9 ms (budget)" line is the engine's `t.TargetFrameTimeThreshold` (`UnrealClient.cpp:1046-1049`), not SpawnPacer's budget | Showing one long frame with the smoothed graph: the hitch all but disappears (the first take, 08) |
| `-FORCELOGFLUSH` (`OutputDeviceFile.cpp:575`) | Every log line reaches the file at once, so the capture script sees a wave's release when it happens and starts the recording at a known moment | Polling a buffered log: the line can arrive seconds late |
| `-csvCaptureFrames=N` (`CsvProfiler.cpp:5177`) and `-ExitAfterCsvProfiling` (`:4309`) | The probe: a CSV capture from the first frame and a clean exit when it is complete | Leaving the CSV capture on in the final take: the engine draws "CsvProfiler frame: N" on screen (`UnrealEngine.cpp:13785-13796`) |
