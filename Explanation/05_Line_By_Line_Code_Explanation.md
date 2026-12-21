# 05 · Line By Line Code Explanation: SpawnPacer

**Rule:** every file that exists in `SpawnPacer\` and `Tools\` is explained here, line by line, in the same step it is written. Sections follow the build order in [03_Implementation_Roadmap.md](03_Implementation_Roadmap.md).

| Part | Step | Files |
|---|---|---|
| A | Phase 4, F1–F4 (foundation) | `.uproject`, two `Target.cs`, two `Build.cs`, two module `.cpp`, `.uplugin`, three config `.ini`, `Tools\*.bat`, `Tools\perf_cores.py` |
| B | S1 (workload, B0 only) | `SPWaveActor`, `SPWaveBrainComponent`, `SPBaselineSpawner`, `SPBenchmarkSubsystem`, `DefaultGame.ini` |
| C | S2 (measurement tools) | `Tools\csv_stats.py`, `Tools\run_bench.py` |
| D | S3 (baselines B1–B3) | `SPBaselineSpawner` (rewritten), S3 additions to `SPWaveActor`, `SPWaveBrainComponent`, `SPBenchmarkSubsystem` |
| E | S4 (pure policy + unit tests) | `SpawnCostModel`, `SpawnPacerScheduler`, `Tests\SpawnPacerPolicyTests.cpp`, `Tools\run_tests.py`, `run_and_reap` in `Tools\run_bench.py` |
| F | S5 (subsystem + staged spawn) | `SpawnPacerSubsystem`, `Tests\SpawnPacerTestTypes`, `Tests\SpawnPacerTestFlags.h`, `Tests\SpawnPacerSubsystemTests.cpp`; SPS in `SPBenchmarkSubsystem`; `Tools\csv_stats.py` and `run_bench.py` additions |
| G | S6 (per-component split) | `SpawnCostModel` (families), `SpawnPacerSubsystem` (PerComponent), `Tests\SpawnPacerTestTypes` (parts actor), the S6 tests; `-SPBossSplit` in `SPBenchmarkSubsystem`; the ablation configurations in `Tools\run_bench.py` |
| H | S7 (pool + reset contract) | `SpawnPacerPoolable.h`; the pool in `SpawnPacerSubsystem`; `ASPWaveActor` as a poolable; SPP in `SPBenchmarkSubsystem`; the pool tests |
| I | S8 (reset verifier) | `SpawnPacerResetVerifier.h` / `.cpp`; its hook in `SpawnPacerSubsystem`; the verifier test |
| J | S8, finished in Stage A (soak) | `SPLeakyGrunt.h` / `.cpp`; `SimulateUse` / `ResetGameplayState` in `SPWaveBrainComponent`; `ASPWaveActor::OnPoolReleased`; the soak mode in `SPBenchmarkSubsystem`; `Tools\run_soak.py` |
| K | S9, Stage A (settings, cvars, Blueprint) | `SpawnPacerSettings.h`; `SpawnPacerCore.Build.cs`; settings, cvars, pass-through, Blueprint API and debug line in `SpawnPacerSubsystem` |
| L | Phase 7 and 8 tools, Stage A | `Tests\SpawnPacerTestWorld.h`, `Tests\SpawnPacerVerifierTests.cpp`, `Tests\SpawnPacerSurfaceTests.cpp`, `Tests\SpawnPacerEdgeCaseTests.cpp`, test-type additions; `TimedRequest` and metadata in the director; `Tools\run_bench.py`, `csv_stats.py`, `sc_report.py` additions |
| M | Phase 8–10 tools and the Phase 9 fix, Stage A | `Tools\insights_export.py`, `Tools\make_charts.py`; the snapshot-lifetime fix is in I2 and its test in L2 |
| N | Showcase (Stage B, media only) | `SPShowcaseDirector.h` / `.cpp` |
| S | Showcase media pipeline (Stage B, media only) | `Tools\fetch_assets.py`, `annotate.py`, `fiverr_kit.py`, `Tools\showcase\*`, the `-MapsToCook` line of `Tools\package.bat` |

---

## Part A · Foundation (Phase 4)

**State after Phase 4 (2026-11-21):** the project builds as an editor target and as a packaged game, loads the engine's template map and quits cleanly. There is no system code yet: the module and plugin contain only their entry points. The empty `Public\` folders and `Content\` exist on disk but are not in git (git doesn't store empty folders); they fill in from S1.

### A1. `SpawnPacer.uproject`: the project descriptor

```json
{
	"FileVersion": 3,
	"EngineAssociation": "5.8",
	"Category": "",
	"Description": "P02 SpawnPacer: hitch-free content entry (UE 5.8.4 portfolio project).",
	"Modules": [ { "Name": "SpawnPacer", "Type": "Runtime", "LoadingPhase": "Default" } ],
	"Plugins": [
		{ "Name": "SpawnPacerCore", "Enabled": true },
		{ "Name": "AndroidFileServer", "Enabled": false }
	]
}
```

| Line | What it does, and why |
|---|---|
| `"FileVersion": 3` | The descriptor schema version. 3 is what Epic's 5.8 `TP_Blank` template uses (`Templates/TP_Blank/TP_Blank.uproject`). A wrong value makes the editor refuse or upgrade the file |
| `"EngineAssociation": "5.8"` | Which installed engine opens the project. The descriptor reader stores this string (`Runtime/Projects/Private/ProjectDescriptor.cpp:125`). A launcher engine is identified by its version. The template leaves it empty, which makes the launcher ask on first open |
| `"Category"`, `"Description"` | Shown in the project browser. Cosmetic |
| `"Modules"` | The C++ modules the **project** owns. UBT builds these, plus the modules of enabled plugins |
| `"Name": "SpawnPacer"` | Must match the folder `Source\SpawnPacer\` and the class in `SpawnPacer.Build.cs`. Module names are unique across the engine and project, which is why the plugin is called `SpawnPacerCore` and not `SpawnPacer` |
| `"Type": "Runtime"` | Built into both game and editor targets. *Alternative:* `Editor`, which would leave the code out of the packaged game we benchmark |
| `"LoadingPhase": "Default"` | "Loaded at the default loading point during startup (during engine init, after game modules are loaded.)" (`Runtime/Projects/Public/ModuleDescriptor.h:46–47`). That is before the first map loads, so the module's classes (world subsystems from S1) exist when the world is created |
| `"Plugins"` / `"SpawnPacerCore"` | Enables the project's own plugin explicitly. The plugin is `EnabledByDefault`, so it would load anyway; listing it keeps the dependency visible in one place and safe if that default changes |
| `"AndroidFileServer"`, `"Enabled": false` | Switches off an engine plugin that is on by default (`Engine/Plugins/Runtime/AndroidFileServer/AndroidFileServer.uplugin:15`). Its editor module's settings object, on first load, replaces the placeholder `[AUTO]` with a new random GUID `SecurityToken` and writes it into the project's `DefaultEngine.ini` (`TryUpdateDefaultConfigFile`, `Engine/Plugins/Runtime/AndroidFileServer/Source/AndroidFileServerEditor/Private/AndroidFileServerRuntimeSettings.cpp:27–37`). That happened during the first Phase 4 cook. The token only matters for Epic's Android device file server, which this Windows-only project never uses, but a random credential-like value doesn't belong in a public repository, and a file the engine rewrites by itself would show up as noise in every diff. Disabling the plugin removes the writer, and the block was deleted (A7). The check that the cook no longer writes it is 09 F-5 |
| *Not listed:* `ModelingToolsEditorMode` | The template enables it for editor modelling tools. This project builds everything from code, so the line is left out |

### A2. `Source\SpawnPacer.Target.cs` and `SpawnPacerEditor.Target.cs`: build targets

```csharp
// P02 SpawnPacer - game target (standalone/packaged builds).

using UnrealBuildTool;

public class SpawnPacerTarget : TargetRules
{
	public SpawnPacerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("SpawnPacer");
	}
}
```

| Line | What it does, and why |
|---|---|
| `// P02 SpawnPacer - game target …` | Says which project and executable this file describes |
| `using UnrealBuildTool;` | Target files are **C#**, compiled by UBT itself (04 §5). This brings `TargetRules`, `TargetType` and the version enums into scope |
| `public class SpawnPacerTarget : TargetRules` | UBT finds targets by class name: `<Name>Target` defines the target `<Name>`. So `SpawnPacerTarget` is the target `SpawnPacer`, and `build.bat SpawnPacer` works |
| `(TargetInfo Target) : base(Target)` | UBT passes in the platform, configuration and architecture; the base constructor stores them |
| `Type = TargetType.Game` | A standalone game executable with no editor code, the target that gets packaged and benchmarked. The editor file sets `TargetType.Editor`, which builds DLLs loaded by `UnrealEditor.exe` |
| `DefaultBuildSettings = BuildSettingsVersion.V7` | Opts into this engine's newest default build settings. In 5.8.4, `V7` is also `Latest` (`Programs/UnrealBuildTool/Configuration/Rules/TargetRules.cs:170, 177`), and the `TP_Blank` template uses it. Naming the version, rather than `Latest`, means a future engine upgrade doesn't silently change our build settings |
| `IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8` | Uses 5.8's engine header include order (`TargetRules.cs:235, 242`). Epic trims indirect includes each version; pinning the order means an upgrade can't silently change what our code sees |
| `ExtraModuleNames.Add("SpawnPacer")` | The project modules this target builds. Plugin modules come in through the plugin system |

**Why two target files?** The editor and the packaged game are different executables with different module sets, so UBT needs one rule per executable. The editor file is identical except for the class name (`SpawnPacerEditorTarget`), the comment and `TargetType.Editor`.

### A3. `Source\SpawnPacer\SpawnPacer.Build.cs`: the game module's build rules

```csharp
public class SpawnPacer : ModuleRules
{
	public SpawnPacer(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });

		// SpawnPacerCore is private for now: no public header of this module includes a plugin header yet.
		// It becomes public in the step where a public header first does (rule in 05_Line_By_Line_Code_Explanation.md A3).
		PrivateDependencyModuleNames.AddRange(new string[] { "SpawnPacerCore" });
	}
}
```

| Line | What it does, and why |
|---|---|
| Header comments (two lines) | State the module's job (demo and benchmark only) and the dependency rule (game → plugin, never the reverse, 02 §3) |
| `class SpawnPacer : ModuleRules` | The class name **must equal the module name**; UBT maps each `*.Build.cs` to its module |
| `ReadOnlyTargetRules Target` | A module may read the target's settings but not change them, so module rules can't fight each other |
| `PCHUsage = UseExplicitOrSharedPCHs` | Use a **shared precompiled header** built for a common dependency set, unless the module names its own (`ModuleRules.cs:217–220`). The build log shows `SharedPCH.UnrealEd.Project…` (editor) and `SharedPCH.Engine.Project…` (game). *Rejected:* `NoPCHs` (every file compiles all its headers from scratch) or a private PCH (not worth it for a small module) |
| `PublicDependencyModuleNames …` | Modules whose headers **our public headers** will include, so anyone depending on us gets their include paths too: `Core` (containers, strings, logging), `CoreUObject` (UObject, reflection, GC), `Engine` (actors, components, worlds). From S1 our public headers declare actor and subsystem classes, so these three are public |
| `PrivateDependencyModuleNames … "SpawnPacerCore"` | **The rule: private unless a public header needs it.** Today only `.cpp` files will use the plugin. When S5 adds a public director header that names a plugin type, this line moves to the public list in the same step. Making everything public "just in case" spreads include paths and widens rebuilds |
| *Not included:* `InputCore`, `EnhancedInput` | The template adds them, but this project reads no input in code. An honest dependency list is part of modular architecture |

### A4. `Source\SpawnPacer\Private\SpawnPacerModule.cpp`

```cpp
// P02 SpawnPacer - primary game module registration.

#include "Modules/ModuleManager.h"

// The game module needs no startup logic, so the engine's default implementation is enough.
IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, SpawnPacer, "SpawnPacer");
```

| Line | What it does, and why |
|---|---|
| `#include "Modules/ModuleManager.h"` | Declares `IMPLEMENT_PRIMARY_GAME_MODULE` and `FDefaultGameModuleImpl`. Only this header, nothing larger (04 §1) |
| `IMPLEMENT_PRIMARY_GAME_MODULE(…)` | Generates the module's entry point (04 §2, §3). **In the monolithic packaged build** (`Core/Public/Modules/ModuleManager.h:1097–1126`) it also defines the globals `GInternalProjectName`, set from `UE_PROJECT_NAME` (which UBT passes in from the `.uproject`, 1102), and `GIsGameAgnosticExe = false` (1104). In the modular editor build (1130) it registers the module and the project name comes from the command line. *Primary* means "the project's main game module"; a project needs exactly one. *Without it:* the module never registers, and the packaged game has no project-name global to start from |
| `FDefaultGameModuleImpl` | An engine class with empty startup and shutdown whose `IsGameModule()` returns true (`ModuleManager.h:892–902`). We have no startup logic, so writing our own module class would be a class with no reason |
| `SpawnPacer` | The module name; must match the `.uproject` and `Build.cs` |
| `"SpawnPacer"` | The old "game name" argument. In 5.8 it is ignored: the monolithic definitions name it `DEPRECATED_GameName` (1100, 1114), and Epic's comment says specifying it "is no longer necessary" (1096). The macro still takes three arguments, so we pass the project name, matching the template |

**Why there is no `SpawnPacer.h`:** the template ships an empty module header that nothing includes. An empty file adds nothing, so it is left out (UE5-UpdateBudget made the same choice).

### A5. `Plugins\SpawnPacerCore\SpawnPacerCore.uplugin`: the plugin descriptor

| Field | Value | Why |
|---|---|---|
| `FileVersion`, `Version`, `VersionName` | 3, 1, "1.0" | The same schema as Epic's plugins in 5.8 (e.g. `Plugins/Runtime/SignificanceManager/SignificanceManager.uplugin:2`) |
| `FriendlyName`, `Description`, `Category` | "Spawn Pacer Core", one sentence on predicted-cost pacing and a checked pool, "Performance" | Shown in the editor's Plugins window. The description states the two claims the project makes, not more |
| `CreatedBy` … `SupportURL` | empty | No author or links inside the plugin; the repository README carries those |
| `EnabledByDefault` | `true` | Any project that copies the plugin gets it working without editing its `.uproject` (later projects reuse it this way, 02 §12) |
| `CanContainContent` | `false` | Code only. Saying so avoids an empty content mount point |
| `IsBetaVersion`, `IsExperimentalVersion` | `false`, `false` | No warning badge. That describes the code's stability; it is not a claim of production readiness |
| `Installed` | `false` | Part of the project, not installed into the engine |
| `Modules[0]` | `SpawnPacerCore`, `Runtime`, `Default` | One runtime module, loaded at the default phase. The game module depends on it, so it is loaded first anyway |

### A6. `SpawnPacerCore.Build.cs` and `Private\SpawnPacerCoreModule.cpp`

- **`Build.cs`:** the same pattern as A3, with `Core`, `CoreUObject` and `Engine` as **public** dependencies. The plugin's public headers will expose engine types (`UTickableWorldSubsystem`, `AActor`, `FActorSpawnParameters`), so any module that includes them needs those include paths. `DeveloperSettings` is added in S9, when the settings class exists, not before. Its header comment lists the module's job and the rule that it must never depend on a game module.
- **`IMPLEMENT_MODULE(FDefaultModuleImpl, SpawnPacerCore);`** is the non-primary version of A4: an ordinary module entry point (`ModuleManager.h:943–971`). `FDefaultModuleImpl` is the empty default implementation (884–886). A plugin module must not use the primary-game variant: a project has only one primary module.

The build-log line `[Adaptive Build] Excluded from SpawnPacerCore unity file: SpawnPacerCoreModule.cpp` is normal. UBT compiles files that git reports as changed on their own instead of inside the "unity" batch file, so editing one file doesn't recompile its neighbours.

### A7. `Config\DefaultEngine.ini`, `DefaultGame.ini`, `DefaultInput.ini`

**`DefaultEngine.ini`**

| Section / key | Why |
|---|---|
| `GameMapsSettings: GameDefaultMap / EditorStartupMap = /Engine/Maps/Templates/Template_Default` | A shipped engine map with a floor and lights, so no map has to be authored in the editor and the project stays buildable from text files. The template's `OpenWorld` map was rejected: it is World Partition, and streaming would add exactly the kind of noise this project measures |
| `[/Script/Engine.Engine] bSmoothFrameRate=False, bUseFixedFrameRate=False` | Both are engine defaults. **Restated** so nobody can switch on smoothing or a frame cap later without it showing in a diff. Either one would make a spawn hitch look shorter than it was |
| `[SystemSettings] r.VSync=0` | Also a default, restated: VSync makes Present wait for the monitor, which would quantise frame times |
| `RendererSettings`, `WindowsTargetSettings` | Copied from Epic's 5.8 template: DX12, Shader Model 6, virtual shadow maps, no static lighting. Standard modern defaults, not benchmark choices |
| *Removed:* an engine-written `[/Script/AndroidFileServerEditor.AndroidFileServerRuntimeSettings]` block | The Android File Server editor plugin appended it, with a random `SecurityToken`, the first time the editor ran on this project (the first Phase 4 cook). The plugin is now disabled in the `.uproject` (A1), so nothing writes it again; the block was deleted. The later cooks in 09 F-5 confirm it is not re-written |

**`DefaultGame.ini`:** the project name and description. From S1 it will also list `/Engine/BasicShapes` under `DirectoriesToAlwaysCook`, because the demo meshes are referenced only from C++ and the cooker would otherwise leave them out.

**`DefaultInput.ini`** (added after the first smoke run):

```ini
[/Script/Engine.InputSettings]
DefaultPlayerInputClass=/Script/EnhancedInput.EnhancedPlayerInput
DefaultInputComponentClass=/Script/EnhancedInput.EnhancedInputComponent
```

| Line | Why |
|---|---|
| The section | `UInputSettings`'s config section; `DefaultPlayerInputClass` is its property (`Runtime/Engine/Classes/GameFramework/InputSettings.h:219`) |
| `DefaultPlayerInputClass=…EnhancedPlayerInput` | The first packaged run logged one warning: "UEnhancedInputLocalPlayerSubsystem … does not have a valid PlayerInput object. Failed to load user settings." It comes from `Plugins/EnhancedInput/Source/EnhancedInput/Private/EnhancedInputSubsystems.cpp:115–119`, which needs an Enhanced Input player-input object. The Enhanced Input plugin is enabled by default (`EnhancedInput.uplugin:13`), but without this key the engine creates the classic `UPlayerInput`. The 5.8 template sets exactly these two keys (`Templates/TP_Blank/Config/DefaultInput.ini:79–80`) |
| `DefaultInputComponentClass=…` | The matching input component class, as the template sets it |
| *Not copied:* the rest of the template's file | Axis configs and touch settings for input this project never reads. *Alternative rejected:* disabling the Enhanced Input plugin in the `.uproject`. It is a default engine plugin that other plugins may expect, and the template's two keys are the smaller change |

### A8. `Tools\build.bat`, `package.bat`, `smoke_game.bat`

All three: `@echo off`, a header comment with usage, `setlocal` (variables don't leak into the caller), `%~dp0` (the script's own folder, so they work from any working directory), quoted paths (the folder name contains a space), and `exit /b %ERRORLEVEL%` (the caller, here the machine queue, sees the real exit code). All three are run **only through `tools\ue_queue.py`**, never directly, because one machine serves ten projects (stated in each header). The files are stored with CRLF line endings (`.gitattributes`): `cmd.exe` can fail to find `goto` labels in LF-only batch files.

| Script | Key lines | Why |
|---|---|---|
| `build.bat [Target] [Config]` | `call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" %TARGET% Win64 %CONFIG% -Project="%PROJECT%" -WaitMutex -NoHotReloadFromIDE` | A reproducible command-line build. `-WaitMutex`: "Wait for another instance to finish and then start, rather than aborting immediately" (`Programs/UnrealBuildTool/GlobalOptions.cs:75–76`). `-NoHotReloadFromIDE` turns off IDE hot reload for this build (`Configuration/BuildConfiguration.cs:160`). Defaults: `SpawnPacerEditor`, `Development`. The comment notes Test can't be built by the launcher engine |
| `package.bat [Config]` | `call "…\RunUAT.bat" BuildCookRun -project=… -noP4 -utf8output -unattended -platform=Win64 -clientconfig=%CONFIG% -build -cook -stage -pak -archive -archivedirectory=…` | Build, cook, stage, pak and archive a standalone game into `..\Build\Windows\` (git-ignored). `-unattended` "assumes no operator is present" and `-archivedirectory`/`-clientconfig` are parsed by `Programs/AutomationTool/AutomationUtils/ProjectParams.cs:1482, 940, 1140`. The default is **Development**, because the launcher engine can't build Test and Shipping has no CSV profiler |
| `smoke_game.bat` (uncooked) | `UnrealEditor-Cmd.exe <uproject> -game -nullrhi -nosound -unattended -nosplash -traceautostart=0 -ExecCmds="quit" -log -abslog=…` | The uncooked game with no window or GPU: loads the default map and quits. `-ExecCmds` is parsed at startup (`Runtime/Engine/Private/UnrealEngine.cpp:2552`). `-traceautostart=0` turns off trace auto-start, "whether to start tracing automatically at start or wait to initiate via Console Command" (`Runtime/Core/Private/ProfilingDebugging/TraceAuxiliary.cpp:265–268`, parsed at 2378), so a running Unreal Insights doesn't start recording the run. `%*` passes extra arguments through |
| `smoke_game.bat packaged` | `…\Build\Windows\SpawnPacer\Binaries\Win64\SpawnPacer.exe -windowed -ResX=1280 -ResY=720 -nosound -unattended -traceautostart=0 -ExecCmds="quit" -log -abslog=…` | The packaged game on the **real GPU** at the benchmark resolution. It starts the **real** game executable, not the bootstrap `Build\Windows\SpawnPacer.exe`, so the exit code is the game's own (the benchmark launcher does the same, A9) |
| *Not passed:* `-ExitAfterSeconds=0` | UE5-UpdateBudget's smoke script passes it, but **no `.cpp` or `.h` file under `Engine/Source` parses it** in 5.8.4 (grep, 01b §3), so it does nothing. We don't pass flags we can't find in the source |

### A9. `Tools\perf_cores.py`

The `KERNEL32` setup and the three functions are copied unchanged from UE5-UpdateBudget's `Tools\run_bench.py` (a `diff` of each body is empty), as the portfolio protocol requires: each repository stands alone, so code is copied, never imported across project folders. `run_bench.py` (S2) will import it from the same folder.

| Lines | What they do, and why |
|---|---|
| Module docstring | Why pinning is needed (a hybrid CPU; UE5-UpdateBudget's runs 1.6× apart when the game thread landed on an E-core), and **how** a batch uses it: pin the batch script itself once, record the read-back mask, start each real game exe with `subprocess.Popen`, wait with a timeout, kill in a `finally`. It also records why `cmd /c start /wait /affinity` is not used: it always returns exit code 0, so failed runs would look successful (found by UE5-TestTrust) |
| `from __future__ import annotations` | Lets the annotations `int \| None` work on any Python 3.7+ |
| `KERNEL32 = ctypes.WinDLL("kernel32", use_last_error=True)` and the `restype`/`argtypes` lines | Loads the Windows kernel library once, only on Windows (`None` elsewhere, so the functions report "not Windows" or `None` instead of crashing). Declaring argument and return types stops `ctypes` from truncating 64-bit handles and masks to 32 bits |
| `performance_core_mask()` | Asks Windows for one record per physical core (`GetLogicalProcessorInformationEx` with relationship 0, `RelationProcessorCore`). Each record carries an `EfficiencyClass` (byte 9) and the core's affinity mask (offset 32). The P-cores have the higher class; their masks are ORed together (04 §6). Each efficiency class's core masks are collected in a dictionary; the highest class wins. Returns `None` on a non-hybrid CPU (only one class), where pinning is unnecessary. On this laptop it returns **0xFFFF** (logical CPUs 0–15), checked 2026-11-21 |
| The first call with `None` | The standard Windows two-call pattern: the first call only reports the buffer size needed |
| `pin_self(mask)` | Calls `SetProcessAffinityMask` on **the current process** (the batch script). Windows gives a child process its parent's affinity, so every game the script starts afterwards runs on the P-cores from its first instruction, engine start-up included. *Rejected:* pinning each game after `Popen` returns (a short unpinned window at start-up, and one more handle to open per run). Returns whether Windows accepted the mask |
| `applied_mask()` | Reads the mask back with `GetProcessAffinityMask` and says whether it is all processors or the P-cores only. The environment record stores what Windows *applied*, not what was requested, so a failed pin can't go unnoticed |
| `main()` | Prints the mask, for the environment record and a quick manual check |

**Phase 4 results** are recorded in [09_Testing_And_Benchmarks.md](09_Testing_And_Benchmarks.md) (F-1 to F-4).

---

## Part B · Step S1: the workload, B0 only

**State after S1:** the game module builds a seeded 500-actor wave of four classes, runs the three-cycle wave script, and spawns and removes the wave with the plain-`SpawnActor` baseline B0. There is no SpawnPacer system code yet, on purpose: the baselines are captured first (03).

### B1. `Public\SPWaveActor.h` / `Private\SPWaveActor.cpp`: the wave actors

```cpp
UCLASS(Abstract)
class ASPWaveActor : public AActor
{
	GENERATED_BODY()
public:
	ASPWaveActor();
	virtual void BeginPlay() override final;
	USPWaveBrainComponent* GetBrain() const { return Brain; }
protected:
	virtual void WaveBeginPlay() {}
	void BuildBody(int32 PartCount, UStaticMesh* RootMesh, UStaticMesh* PartMesh, FName RootProfile, bool bPartsCollide);
	UPROPERTY(VisibleAnywhere, Category = "SpawnPacer Demo")
	TObjectPtr<USPWaveBrainComponent> Brain;
};
```

| Line | What it does, and why |
|---|---|
| `#include "GameFramework/Actor.h"` | `AActor` is the base class. A header includes what its declarations need; everything else is forward-declared (`class UStaticMesh;` …) so files that include this header don't pay for those headers (04 §1) |
| `#include "SPWaveActor.generated.h"` | The code Unreal Header Tool (UHT) writes for the `UCLASS`es in this file. It must be the **last** include, or UHT stops with an error |
| `UCLASS(Abstract)` | Registers the class with the reflection system (06 §6). `Abstract`: nobody may spawn the base itself (`SpawnActor` refuses abstract classes, `LevelActor.cpp:486–490`); only the four subclasses are spawned. It still has a class default object, which the engine needs |
| `class ASPWaveActor : public AActor` | `A` prefix: an Actor subclass (UE naming). Public inheritance: a wave actor *is an* actor (04 §7) |
| `GENERATED_BODY()` | Pastes the UHT-generated members (type information, constructors UHT needs) into the class |
| `ASPWaveActor();` | The default constructor. Unreal constructs every object, including the class default object, with it |
| `virtual void BeginPlay() override final;` | Runs the engine's `BeginPlay` (`Super::BeginPlay()`: actor ticks, every component's `BeginPlay`, then Blueprint's `ReceiveBeginPlay`, `Actor.cpp:4808–4845`), then `WaveBeginPlay()`, then reports "ready" to the director. `final`: no subclass can add work *after* the notification. **Changed by the S1 code review:** the notification used to be sent from the brain component's `BeginPlay`, which runs *inside* the actor's `Super::BeginPlay()`, so the drone's own BeginPlay work happened after "ready" |
| `virtual void WaveBeginPlay() {}` | The hook a subclass overrides for its own BeginPlay work. Empty by default |
| `GetBrain() const` | Read-only access for the director and later steps. `const` because it doesn't change the actor |
| `BuildBody(...)` (protected) | Only subclasses call it, from their constructors. **Why the meshes are parameters:** a `static ConstructorHelpers::FObjectFinder` local is initialised once; if one shared helper looked up the path itself, the first class's mesh would be used for every class. Each subclass keeps its own static finder and passes the result in |
| `UPROPERTY(VisibleAnywhere, Category = …)` on `Brain` | `UPROPERTY` makes GC see the pointer and the editor show it (06 §6). `VisibleAnywhere`: shown but not replaceable in the editor (replacing a default subobject pointer would break the actor). `TObjectPtr` is the UE5 form of an object pointer for `UPROPERTY` members (06 §11) |
| Four subclasses, each `UCLASS()` | One class per spawn-cost profile. They have no state of their own except the drone's `Origin` (a plain member: it is set at BeginPlay and nothing needs to reflect it) |
| `ASPDrone::WaveBeginPlay` / `Tick` overrides | `virtual … override` (04 §7): only the drone moves, so only it overrides `Tick` and the hook |

**`SPWaveActor.cpp`:**

| Lines | What they do, and why |
|---|---|
| `namespace SPWave { … }` | Named constants with their reasons next to them (04 §8): mesh paths, part layout, drone circle. No magic numbers in the code |
| Mesh paths `"/Engine/BasicShapes/Sphere.Sphere"` … | Engine content, so nothing has to be authored. Referenced only from C++, so `DefaultGame.ini` lists the folder for cooking (B5) |
| `PrimaryActorTick.bCanEverTick = false;` (base constructor) | Most wave actors never tick. A tick function that exists costs registration and dispatch even when empty (UE5-UpdateBudget measured this), so it is off unless the class needs it |
| `SPWave::MaxParts` and `PartNames()` | The subobject names `Part00` … `Part22`, built **once** on first use (a `static` local initialised by a lambda, 04 §12–13). **Changed by the S1 simplify pass:** the names used to be formatted with `FString::Printf` inside every spawned actor's constructor: 23 strings per boss, a cost a real class (which uses literal names) doesn't have, inside the very thing being measured |
| `ASPWaveActor::BeginPlay()` → `NotifyReady()` → `GetWorld()->GetSubsystem<USPBenchmarkSubsystem>()` → `NotifyActorReady()` | The "ready" call (`NotifyReady()` since S3, so a pool can call it too, 05 D2). `GetSubsystem` returns null in worlds without the director (editor, other maps), so it is guarded. Every configuration completes a wave through this one call (02 §9) |
| `Brain = CreateDefaultSubobject<USPWaveBrainComponent>(TEXT("Brain"));` | Creates the component as a **default subobject**: part of the class default object, and copied into every spawned instance (06 §7). The name must be unique within the actor |
| `CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Root"))` … `SetRootComponent(Root)` | The root mesh: every other part attaches to it, and the engine registers it first (01b §2.2) |
| `SetCollisionProfileName(RootProfile)` | Collision profiles are named presets (06 §8). Drone: `DefaultProjectile`; crate: `BlockAllDynamic`; grunt and boss: `Pawn` (`Classes/Engine/CollisionProfile.h:189–196`). So each class creates a different amount of physics state at registration (H1) |
| `SetCastShadow(false)` | Keeps the GPU cost of 500 actors low, so frames stay game-thread bound and a game-thread change shows in frame time (the calibration checks this, 01 §6.1) |
| `check(NumParts <= SPWave::MaxParts);` then `CreateDefaultSubobject<UStaticMeshComponent>(SPWave::PartNames()[Index])` | One child mesh per part, each with a unique, prebuilt name. The `check` stops a future class with more parts than names at its first construction |
| `Part->SetupAttachment(Root)` | The constructor-time way to attach (06 §7): it records the parent; the actual attachment happens at registration. *Not* `AttachToComponent`, which is for registered components at run time |
| `SetRelativeLocation(...)` ring, three layers | A deterministic shape: same parts in the same places in every run |
| `SetCollisionProfileName(bPartsCollide ? BlockAllDynamic : NoCollision)` | Crate parts collide (more physics state); grunt and boss parts are visual only, like most enemy meshes |
| `ASPDrone::ASPDrone()` | `bCanEverTick = true` (it moves), a 1-part body, scale 0.3 |
| `static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(...)` | Loads the mesh once per class: `static` means initialised on the first construction (the class default object) and reused for every later instance. A non-static finder would load the asset in every spawned actor's constructor and distort the spawn cost being measured |
| `ASPDrone::WaveBeginPlay` → `Origin = GetActorLocation()` | The spawn position becomes the circle's centre |
| `ASPDrone::Tick` | Position from **world time**, not accumulated `DeltaSeconds`: in fixed-step runs every configuration puts every drone at exactly the same place on the same frame |
| `ASPCrate` / `ASPGrunt` / `ASPBoss` constructors | 3 / 6 / 24 parts (01 §6.1). The grunt and boss set `Brain->BeginPlayWorkScale = 1.0f` and `Brain->bThinks = true`: they are the enemies |
| `GetRootComponent()->SetRelativeScale3D(...)` | Size only. Scale on the root scales its children too |

### B2. `Public\SPWaveBrainComponent.h` / `.cpp`: the gameplay stand-in

| Line | What it does, and why |
|---|---|
| `#include "Engine/TimerHandle.h"` | The header declares an `FTimerHandle` **member**, which needs the full type (a forward declaration is enough only for pointers and references). Found while reviewing the code before its first build |
| `UENUM() enum class ESPBrainState : uint8 { Idle, Engaging, Retreating };` | A scoped enum, one byte, reflected so a `UPROPERTY` can hold it (06 §6). It is state the think timer changes, so a pool would have to reset it |
| `UCLASS(ClassGroup = (SpawnPacerDemo))` | `ClassGroup` only files the component under a heading in the editor's "Add Component" menu |
| `PrimaryComponentTick.bCanEverTick = false;` | The brain never works per frame: in BeginPlay and in its timer only |
| `UPROPERTY(EditDefaultsOnly) float BeginPlayWorkScale = 0.0f;` | Editable on class defaults only (per class, not per placed instance). 0 for drones and crates, 1 for enemies (set by their constructors). `float` because it multiplies the iteration count |
| `UPROPERTY(EditDefaultsOnly) bool bThinks = false;` | `b` prefix for booleans (UE naming). Enemies only |
| `UPROPERTY(VisibleInstanceOnly) float Health … int32 Ammo … ESPBrainState State … int32 ThinkCount` | Gameplay state, **private** with `const` getters (no outside code may change it). `UPROPERTY` on purpose: the reset verifier of step S8 compares reflected properties. `VisibleInstanceOnly`: visible on a live instance in the editor's details panel, never editable |
| `float WorkSink` (not a `UPROPERTY`) | The set-up loop's result, stored in a member so the optimiser can't delete the loop (04 §11) |
| `FTimerHandle ThinkTimer` | The handle the timer manager fills in; needed to clear the timer (06 §9) |
| `TAutoConsoleVariable<int32> CVarBeginPlayWork(TEXT("sp.Demo.BeginPlayWork"), 4000, …, ECVF_Default)` | One value for every brain, whoever spawned it. `ECVF_Default` so it can be set from the command line and config (cheat flags can't be, UE5-UpdateBudget 01b #11). The code default 4000 was the starting value; the S2 calibration chose **20000**, which `run_bench.py` passes to every run as `-SPWork=20000` (09 S2-c) |
| `const int32 Iterations = FMath::RoundToInt32(CVar.GetValueOnGameThread() * BeginPlayWorkScale);` | `GetValueOnGameThread()` is the thread-correct read for game-thread code. Rounded, because a fractional scale is allowed |
| `for (...) { Sink = FMath::Sin(Sink + 0.001f * Index); }` | A **dependent chain**: each step needs the previous result, so the CPU can't run iterations in parallel and the compiler can't vectorise it. The cost is therefore proportional to the count, which makes it a calibratable dial |
| `World->GetTimerManager().SetTimer(ThinkTimer, this, &USPWaveBrainComponent::Think, SPBrain::ThinkInterval, true);` | A repeating 0.5 s timer bound to a member function (06 §9). `true` = loop |
| `EndPlay` → `ClearTimer(ThinkTimer)` → `Super::EndPlay` | The engine doesn't clear timers on EndPlay (01b #11). A destroyed brain's timer would just stop firing; a pooled one (S7) would keep firing, so the brain clears its own. `Super` last, so the base class still sees a valid component |
| `Think()` | `++ThinkCount`; `Ammo = FMath::Max(0, Ammo - 1)`; the state cycles through the three values with `static_cast` (04 §9) |

### B3. `Public\SPBaselineSpawner.h` / `.cpp`: baseline B0 (S1 version)

Rewritten in S3 to hold all four baselines; the current file is explained line by line in **D1**.

### B4. `Public\SPBenchmarkSubsystem.h` / `.cpp`: the director

| Line | What it does, and why |
|---|---|
| `UCLASS() class USPBenchmarkSubsystem : public UTickableWorldSubsystem` | A world subsystem has exactly the world's lifetime, and the project has no authored map to place a director in (UE5-UpdateBudget made the same choice). Tickable, because it advances the script every frame (06 §14). **Changed in S1** from the planned plain world subsystem |
| The header comment (timeline, command line) | The run's contract in one place: the events cut the analysis windows of 01 §6.3 |
| `NotifyActorReady() { ++ReadyThisWave; }` | Inline: it is called once per actor per wave |
| `DoesSupportWorldType` → Game or PIE | The default also creates world subsystems in editor worlds (`Private/Subsystems/WorldSubsystem.cpp:29–32`) |
| `struct FRunSettings`, `enum class ERunPhase`, `enum class ECycleStep`, `struct FWaveRecord` | Private, plain types: nothing outside the class needs them, so they aren't reflected (04 §8) |
| `UPROPERTY(Transient) TArray<FSPWaveEntry> Wave;` | The seeded wave, requested unchanged in every cycle |
| `UPROPERTY(Transient) TObjectPtr<USPBaselineSpawner> Baseline;` / `Camera` | Owned objects: `UPROPERTY` keeps them alive and GC-visible |
| `CSV_DEFINE_CATEGORY(SPBench, true);` | The CSV category of the script's events; `true` = enabled by default (06 §10) |
| `ReadRunSettings()` with `FParse::Value(CommandLine, TEXT("SPWaveSize="), Read.WaveSize)` … | Reads `-Name=value` pairs (06 §13). Missing values keep their defaults. `FParse::Param(…, TEXT("SPExit"))` reads a bare flag. `FPaths::MakeValidFileName(Read.RunTag, TEXT('_'))` (`Core/Public/Misc/Paths.h:696`) keeps the tag a plain file name, so it can't write outside `Saved\SPRuns` (code review) |
| `ValidateRunSettings()` | Refuses: a configuration not implemented yet; a wave above `MaxWaveSize` (20,000, a typo guard); no waves; a negative warm-up; and any timing where a step doesn't follow the previous one or the despawn and GC fall outside their own cycle (`Life > 0`, `GCAfter ≥ 0`, `Life + GCAfter < Cycle`; the code review found that a negative `GCAfter` used to pass). A refused run logs an `Error:` |
| `QuitRun(SPBench::InvalidRunExitCode)` on a refused run | With `-SPExit`, a refused run quits at once with **exit code 2** (`FPlatformMisc::RequestExitWithStatus`, `Core/Public/GenericPlatform/GenericPlatformMisc.h:1096`), so a batch doesn't wait for its timeout (code review) |
| `OnWorldBeginPlay` | Runs once the world starts play, before actors begin play (`Private/World.cpp:6167, 6174`). No `-SPWaveSize` means no workload: a normal empty map |
| `FindConsoleVariable(TEXT("sp.Demo.BeginPlayWork"))` → `Set(Settings.Work, ECVF_SetByCommandline)` | Applies `-SPWork=` to the brain's cvar, and reads back the value actually in effect for the metadata (06 §13) |
| `NewObject<USPBaselineSpawner>(this)` | Creates the spawner with the director as its outer |
| `InWorld.SpawnActor<ACameraActor>(Location, Rotation)` | The fixed camera (06 §14) |
| `CSV_METADATA(TEXT("SPConfig"), …)` … | The run's settings and the wave hash go into the CSV file itself, so every capture is self-describing |
| `BuildWave()`: `Crates = Count * 30 / 100`, `Grunts = Count * 19 / 100`, `Bosses = Min(Count − Crates − Grunts, Max(1, Count * 1 / 100))`, `Drones` = the rest | Integer arithmetic: for 500, exactly 250 / 150 / 95 / 5. Rounding goes to the cheapest class (drones), so the heavy classes are never over-weighted, and a small test wave still has one boss (code review: the remainder used to go to bosses, 10% of a 10-actor wave) |
| `Wave.AddDefaulted_GetRef().Class = Class;` | Appends a default entry and sets its class. (A brace initialiser was avoided: whether a `USTRUCT` with `GENERATED_BODY()` is an aggregate isn't something to rely on) |
| `FRandomStream Random(Settings.Seed);` + Fisher–Yates loop with `Random.RandRange(0, Index)` | A seeded, private random stream (06 §13): same seed, same order and positions. Fisher–Yates gives every permutation the same probability |
| Grid: `Columns = CeilToInt32(Sqrt(Count))`, `Rows = (Count + Columns − 1) / Columns`, each centred separately; 2 m cells, ±0.5 m jitter, random yaw | A block centred in front of the camera. Rows are counted separately because the last row may be partly filled (500 actors: 23 columns, 22 rows; the code review found the block used to be off-centre) |
| `Hash = FCrc::StrCrc32(*Class->GetName(), Hash); Hash = FCrc::TypeCrc32(FVector3f(Location), Hash); …` | A running CRC over the class name, position and yaw of every entry: chaining equals one CRC over the whole list, without a buffer. Two runs with the same seed must print the same hash (the S1 check) |
| `UpdateCamera()` → `SetViewTarget(Camera)` every frame | A pawn possessed later would take the view back; re-applying is cheap |
| `StepScript(SecondsInCapture)`: `InCycle = SecondsInCapture - CurrentCycle * CycleSeconds` | Time inside the current 12 s cycle. A small state machine (`NextStep`) fires each step once, when its time has come |
| `RequestWave` step | Opens a `FWaveRecord` (frame from `GFrameCounter`, time), resets the ready count, queues the wave, and fires `CSV_EVENT(SPBench, TEXT("WaveRequested"))` |
| `Despawn` step | At `LifeSeconds`: queues the removal, fires `DespawnRequested` |
| `ForceGC` step | At `LifeSeconds + GCAfterSeconds`: `GEngine->ForceGarbageCollection(true)`. This only arms a full purge, `Private/UnrealEngine.cpp:2136–2140`; the engine runs it at its next garbage-collection check, which is why the GC window spans three frames (01 §6.3) |
| `CycleDone` step | At the end of the cycle: next cycle |
| `Tick`: phases `WarmUp` → `Capture` → `Done` | `BenchStart` after the warm-up; `BenchEnd` after the last cycle; the report one frame later (outside the capture); `QuitRun(0)` three frames later, so the CSV profiler has finished writing (as in UE5-UpdateBudget) |
| `QuitRun(uint8 ExitCode)` | The one place that decides whether to quit: only with `-SPExit`, only once, and only in Game worlds (in PIE it would close the editor; code review). `RequestExitWithStatus(bForce, ExitCode, …)` with `bForce = ExitCode != 0`. **Found by the first S1 run (09 S1-c):** a clean exit on Windows only posts a quit message (`Core/Private/Windows/WindowsPlatformMisc.cpp:1516–1519`) and the process returns the engine's own error level (`Launch/Private/Launch.cpp:146–203`), so code 2 arrived as 0. A forced exit flushes the log and calls `TerminateProcess` with the code (`WindowsPlatformMisc.cpp:1501–1514`). Nothing needs saving in a refused run, so forcing is safe there; a finished run still exits cleanly with 0 |
| `Baseline->RunFrame(*World);` after the script step | The spawner works in the same frame as the request |
| Completion checks after `RunFrame` | `Record.Ready` is copied every frame, so an incomplete wave still reports how many actors became ready (code review). `WaveComplete` fires once, when every actor has reported ready and the record has no completion time yet; `DespawnComplete` once, when nothing is pending or live and the record has no completion frame yet. The record itself is the "already sent" flag (simplify pass: two separate booleans removed). Checked after the spawner ran, so a wave that finished this frame is reported this frame (B0: latency 0) |
| `WriteRunReport()` → `Saved/SPRuns/<RunTag>.csv` | One line per wave: request and completion frames, latency in frames and in simulated ms, despawn frames, GC frame. The batch script moves it next to the capture |
| `GetStatId()` → `RETURN_QUICK_DECLARE_CYCLE_STAT(USPBenchmarkSubsystem, STATGROUP_Tickables)` | Required by `FTickableGameObject`: names the tickable's cost in the stats system |

### B5. `Config\DefaultGame.ini` (S1 addition)

`[/Script/UnrealEd.ProjectPackagingSettings] +DirectoriesToAlwaysCook=(Path="/Engine/BasicShapes")`: the demo meshes are referenced only from C++ (`ConstructorHelpers`). No map references them, so without this line the cooker would leave them out and packaged wave actors would be invisible (UE5-UpdateBudget hit the same).

---

## Part C · Step S2: the measurement tools (`Tools\`)

### C1. `csv_stats.py`

`percentile`, `summarize`, `load_capture`, `frame_events` and `column_values` are copied unchanged from UE5-UpdateBudget's `csv_stats.py` (each repository stands alone). The additions implement 01 §6.3.

| Lines | What they do, and why |
|---|---|
| Module docstring | The rules, so every number can be reproduced: end header, events, linear-interpolation percentiles, the four windows, hitch thresholds, latency |
| `DEFAULT_COLUMNS` | Frame, game-thread, render-thread and GPU time; both spawners' `WorkMs`; the engine's own `ActorSpawning` / `ActorDestroying` columns (01b §4), for cross-checking our timing |
| `FRAME_TIME_LAG = 1` | **Found in the S2 calibration (09 S2-b):** the engine writes frame N's `FrameTime` into row N+1. It computes it at the *start* of a frame, as the time since the previous start (`FCsvProfiler::UpdateFrameTime`, `Core/Private/ProfilingDebugging/CsvProfiler.cpp:4369–4390`), while `GameThreadTime` and our own stats belong to their own row. So every window reads `FrameTime` one row later than the other columns. *Rejected:* `csv.UseLegacyFrameTime 1` (`CsvProfiler.cpp:150–153`), which restores end-of-frame timing but changes an engine default for every run |
| `HITCH_MS = 33.3`, `MISSED_FRAME_MS = 16.7` | Two and one 60 Hz refresh intervals (01 §6.3) |
| `csv.field_size_limit(1 << 30)` | The metadata row can exceed Python's default field limit |
| `percentile` | `position = p/100 × (n − 1)`, then linear interpolation between the two neighbours (numpy's default). The self-test checks 5.5 / 9.55 / 9.91 on 1…10 by hand |
| `load_capture` | Reads the whole file; a finalised capture ends with the full header and the `[key],value` metadata row. **The end header is used for column lookup**, because a stat first written mid-capture exists only there (01b B-2). A capture without them is flagged, never silently trusted |
| `frame_events` | Splits the `EVENTS` cell (`Category/Name##timestamp;…`) into names |
| `events_per_frame(header, data)` | Every frame's events, parsed **once** per capture (simplify pass: the analysis looks them up five times, and each lookup used to re-parse every row) |
| `event_frames(events, name)` | Indices of the frames that carry `SPBench/<name>` |
| `window_rows(data, starts, length, before, offset)` | Pools the frames of every window of one type over all waves; `offset` shifts every window (by `FRAME_TIME_LAG` for `FrameTime`); clips at the capture's ends, and the caller reports how many frames each window actually held |
| `summarize_window(header, data, starts, length, columns, before)` | Per window type: statistics of each column (`FrameTime` from the shifted rows, the rest from the event-aligned rows), plus `over_33_3ms` and `over_16_7ms` on `FrameTime`. `frames` counts the event-aligned rows and `frame_time_frames` the shifted ones, which can be one shorter at the end of a capture (code review: the shortfall used to be hidden) |
| `WORK_COLUMNS`, `ACTIVE_WORK_MS = 0.01`, `BUDGET_TOLERANCE = 1.10` and the `active_work` part of `summarize_window` (S3) | For each spawner's `WorkMs`, the frames of a window that did real work (above 0.01 ms: reading the clock alone costs microseconds), their statistics, and how many exceed 1.1 × the run's budget (its `spbudgetms` metadata, 2.0 ms when absent). This is SC3's statistic; a p99 over all 240 frames would hide it |
| `wave_latencies` | For each `WaveRequested`, the first `WaveComplete` at or after it and before the next request; `None` if the wave never completed (that is a failure the summary shows) |
| `analyse(...)` | One capture → events, wave count, latencies and the W / D / GC / PRE windows. Window lengths come from `--fps` and seconds, so a different fixed step only needs a flag |
| `selftest()` | Hand-worked cases: percentiles, summary, event parsing, a ten-frame capture with a wave on frame 2 (completes on 4) whose 40 ms frame time sits in row 3, a 3-frame window (40, 20, 10 ms → one frame over 33.3, two over 16.7, median 20, max 40), a pre-window with and without the lag, and a clipped window |
| `main()` | Prints per capture and window; `--json` writes everything for later processing |

### C2. `run_bench.py`

Copied from UE5-UpdateBudget's `run_bench.py` and adapted. What changed, and why:

| Part | What it does, and why |
|---|---|
| `from perf_cores import KERNEL32, applied_mask, performance_core_mask, pin_self` | The pinning code lives in one copied file (05 A9), imported from the same folder |
| `EXE = …\Build\Windows\SpawnPacer\Binaries\Win64\SpawnPacer.exe` | The **real** game executable, not the bootstrap, so the exit code is the game's own (09 F-4) |
| `STARTUP_MARGIN_SECONDS = 240.0` | Per-run timeout = warm-up + waves × cycle + this margin. Generous, because a first run once took 27 s just to exit (09 F-4a) |
| `COMMON_ARGS` | Fixed step `-deterministic -FPS=60 -novsync`, 1280×720 windowed, no sound, `-traceautostart=0`, `-SPExit`, capture on `BenchStart`/`BenchEnd` (01 §7) |
| `CONFIGS` | Command-line switch per configuration; each one is added in the step that implements it (S1: `B0`) |
| `environment_record()` | CPU, GPUs and drivers, RAM, OS build, power plan, engine version, and **`cpu_affinity: applied_mask()`**, the mask read back from Windows. AC power from `root/wmi BatteryStatus.PowerOnline`, which is true on mains whether the battery is charging or full (code review: `Win32_Battery.BatteryStatus == 2` means only \"AC, not charging\", so a charging laptop was reported as on battery) |
| `analysis_windows(args)` | The window lengths of 01 §6.3 (W 4 s, D 2 s, GC 3 frames, PRE 1 s), **clipped to this batch's script timings**, so a shorter `--life` or `--gc-after` can't make one window swallow the next event (code review). They go into `csv_stats.analyse` and into the manifest |
| `launch()` | Builds one command line with the `-SP…` settings and `--extra`; deletes `GameUserSettings.ini` (it can re-enable VSync or a frame cap); runs it with `run_and_reap` (05 E5) |
| `collect()` / `collect_files()` | A file that still can't be moved is recorded as `collect_error` instead of stopping the whole batch (code review). Moves the newest CSV, the run report (`Saved\SPRuns\<name>.csv` → `<name>_report.csv`) and a copy of the log into `Benchmarks\Raw`, refusing to overwrite; counts `Error:` and `Warning:` in the log; runs `csv_stats.analyse` |
| `is_failure()` | A run fails on a non-zero exit, a timeout, a missing or unfinalised capture, a missing log, log errors, a collect error, **a wave count different from `--waves`**, or **a wave that never completed** (code review). Failed runs are **excluded from the summary** and listed under it; their files stay in `Raw` |
| `write_summary()` | Per configuration × work × window: frames per run, FrameTime median / p99 / max as median across runs [min–max], frames over 33.3 ms (sum and worst run), then the spawn frames (count per run, p99, max, count over 1.1 × budget; S3), with spawn-work **max** (a p99 over 240 frames hides the one frame that does a whole B0 wave); then the wave latency as the median across runs of each run's median (code review: it used to pool every wave of every run, unlike every other cell) |
| `--work` default `20000` | The calibrated BeginPlay work (09 S2-c), passed as `-SPWork=` to every run, so all configurations use the same value whatever the cvar's code default is |
| `--resummarize BATCH` → `resummarize()` (S3) | Rebuilds a batch's summary from its manifest and raw CSVs with the current analysis code, without running anything; the manifest (raw data) is never changed. Used after the S3 tool change to rebuild the S2 and S3 summaries |
| `main()` | `SetThreadExecutionState` keeps the display awake while the batch runs (changes no power settings); **`pin_self(performance_core_mask())` once, before the environment is recorded or anything is started**, refusing to measure if it fails; default `--runs` = the number of configurations and **at least 2** (a median and a range need two runs; code review); one priming run (`_r0_prime`, excluded from summaries); then each round rotates the configuration order |

---

## Part D · Step S3: the baselines B1–B3

### D1. `Public\SPBaselineSpawner.h` / `.cpp`: B0–B3 (rewritten in S3)

| Line | What it does, and why |
|---|---|
| `USTRUCT() struct FSPWaveEntry { UPROPERTY() TSubclassOf<ASPWaveActor> Class; UPROPERTY() FTransform Transform; };` | One actor of a wave. `USTRUCT` + `UPROPERTY` so arrays of it can be `UPROPERTY` too. `TSubclassOf<ASPWaveActor>` is a `UClass*` that only accepts subclasses of `ASPWaveActor` (06 §11) |
| `USTRUCT() struct FSPPooledActors { UPROPERTY() TArray<TObjectPtr<ASPWaveActor>> Actors; };` | B3's parked actors of one class. A struct because a reflected `TMap` can't hold an array as its value directly (06 §18) |
| `UENUM() enum class ESPBaseline : uint8 { B0, B1, B2, B3 };` | The four baselines of 01 §6.2, one comment each |
| `class AActor; class ASPWaveActor; class UWorld;` | Forward declarations: the header only names these types (04 §1) |
| `UCLASS() class USPBaselineSpawner : public UObject` | A plain `UObject` the director owns and drives each frame (02 §4.2): two tickable subsystems have no guaranteed order (`Public/Tickable.h:62`, `Private/Tickable.cpp:66–92`) |
| `Configure(Mode, CountCap, BudgetMs)` | Called once by the director. It also builds `SpawnParameters` once, outside every timed loop (code review): `AlwaysSpawn` so a collision test never moves or rejects a seeded position, and `bDeferConstruction` only for B1 |
| `FillPool(World, Entries)` | B3: one parked actor per wave entry, spawned at the park location and parked at once. The director calls it on the first warm-up frame, when the world has begun play, so each actor's BeginPlay has already run (inside `SpawnActor`) when it is parked |
| `RequestWave(TConstArrayView<FSPWaveEntry>)` | Appends the wave to `Pending` (06 §11) |
| `RequestDespawn()` | Sets the despawn flag **and cancels the entries not brought in yet** (`Pending.Reset()`). A capped baseline that hasn't finished by the despawn time leaves its wave incomplete, which the run reports, instead of spawning the rest afterwards and leaking them into the next cycle (code review) |
| `MayStartAnother(ItemsThisFrame, FrameStartCycles)` | The **only** difference between the paced baselines. B1: `ItemsThisFrame < CountCap`. B2: elapsed `< BudgetMs`, checked **before** each item, so the item that starts just under the limit runs to completion: the overrun under test (H4), exactly like Mass and SpawnBudget (01b §5). B0 and B3: always (the whole wave in one frame) |
| `RunFrame(World)` | `Live.Reserve(...)` once; `Start = Cycles64()`; bring in pending entries while `MayStartAnother`; then, if a despawn is requested, take out live actors under the **same** frame limit; `WorkMs` from the same clock as SpawnPacer (06 §12) |
| CSV stats, once per frame | `SPBaseline/WorkMs`; `Added` and `Removed` (spawned or taken from the pool; destroyed or parked: one meaning in every baseline, so B3 doesn't report parked actors as "destroyed", code review); `Live`; for B1 also `ConstructMs` and `FinishMs` |
| `BringIn` for B3 | `TakeFromPool(Class)`; then `SetActorTransform(RootTemplate * Entry.Transform, ..., ETeleportType::ResetPhysics)` (06 §16; the class's root template as in SpawnPacer's `Unpark`, 05 H2: Stage A fix, before which a reused B3 actor came back at scale 1, larger than in every other configuration, so B3's old batches rendered bigger actors), un-hide, re-enable collision and the actor tick, `PrepareForReuse()` (the user callback, D2), then `NotifyReady()`: a reused actor doesn't run BeginPlay again, so the pool reports it ready itself. **On a pool miss it spawns**, as a competent pool does (code review) |
| `BringIn` for B0 / B2 / a B3 miss | Plain `SpawnActor`: construction, registration, construction script and BeginPlay all happen inside it |
| `BringIn` for B1 | `SpawnActor` with `bDeferConstruction` = `SpawnActorDeferred` (`Classes/Engine/World.h:3851–3871`), then `FinishSpawning(Entry.Transform)` **in the same frame** (06 §15). Two `Cycles64` reads split the time into `ConstructMs` (construction + native component registration, `Actor.cpp:4333–4337`) and `FinishMs` (construction script, `InitializeComponents`, `PostInitializeComponents`, BeginPlay, `Actor.cpp:4415–4529`). That split is H1's first measurement, made before SpawnPacer exists |
| `TakeFromPool(Class)` | Pops until a valid actor turns up: something else may have destroyed a parked one (Mass does the same, `MassActorSpawnerSubsystem.cpp:244–249`) |
| `TakeOutLast()` → `bool` | Pops the last live actor. Already gone: `false`, not counted. B3: `Park` and back into the pool. Otherwise `Destroy()` |
| `static void Park(ASPWaveActor&)` | B3's reset: `PrepareForParking()` (stops the think timer), `SetActorHiddenInGame(true)`, `SetActorEnableCollision(false)`, `SetActorTickEnabled(false)` (06 §16), move to `ParkLocation` (1 km below the arena). PoolManager's three switches plus the callback its user would write. It does **not** switch off component ticks or reset gameplay state: that unchecked reset is what SpawnPacer's pool addresses (S7, S8) |
| `UPROPERTY(Transient) TMap<TObjectPtr<UClass>, FSPPooledActors> Pool;` | GC-visible parked actors, by class (06 §18) |

### D2. `SPWaveActor` and `SPWaveBrainComponent` (S3 additions)

| Line | What it does, and why |
|---|---|
| `void NotifyReady() const;` | The one "ready" call: from the end of `BeginPlay`, and from a pool that reuses the actor. `GetSubsystem<USPBenchmarkSubsystem>()` is null without the director, so it is guarded |
| `virtual void PrepareForReuse();` | A pool is about to reuse the actor at its new place: restart what a new life starts. Base: `Brain->StartThinking()`. `ASPDrone` overrides it to also take its new location as the circle's centre (code review: a reused drone otherwise flew back to where it was first spawned, the park location) |
| `void PrepareForParking();` | A pool is parking the actor: `Brain->StopThinking()`, so parked enemies don't keep thinking (code review) |
| `USPWaveBrainComponent::StartThinking()` / `StopThinking()` | The think timer as two public calls: BeginPlay and a reuse start it; EndPlay and parking stop it (`ClearTimer`, 06 §9) |

### D3. `SPBenchmarkSubsystem` (S3 additions)

| Line | What it does, and why |
|---|---|
| `-SPCountCap=K`, `-SPBudgetMs=MS` | B1's cap and B2's budget, read in `ReadRunSettings`, validated (≥ 1, > 0), and written into the CSV metadata. `run_bench.py` passes K = 14 and 2.0 ms (09 S3) |
| `static TOptional<ESPBaseline> ParseBaseline(const FString&)` | Maps `-SPConfig` to a baseline; empty for an unknown name (06 §17). Validation refuses an unknown name |
| `if (const TOptional<ESPBaseline> Mode = ParseBaseline(...)) { Baseline->Configure(*Mode, ...); }` | Configures the spawner only when there is a baseline: from S5, the SpawnPacer configurations have none, and `GetValue()` on an empty `TOptional` would assert (code review) |
| `bPoolToFill` and the first warm-up frame | B3's pool is filled on the first warm-up frame, then that frame `break`s, so the capture can start on the next frame at the earliest: the fill's hitch never lands in it, whatever the warm-up length (code review). Filling earlier, in `OnWorldBeginPlay`, was tried and rejected: the world hasn't begun play yet, so the actors' BeginPlay would run *after* they were parked and restart their think timers |
| `-SPSpawnTimer` | Brackets the capture with the engine's `spawnactortimer start` / `stop` (`GEngine->Exec`, which passes console commands on to `IConsoleManager::ProcessUserConsoleInput`, `Private/UnrealEngine.cpp:5519, 5722`). The stop logs `<class>,<average s>,<total s>,<count>` per class (`Private/GameFramework/SpawnActorTimer.cpp:110–117`): the engine's own per-class cost, a cross-check for H2 and for our per-stage timing from S5 |

---

## Part E · Step S4: the pure policy and its unit tests

All in the plugin, `Plugins\SpawnPacerCore\Source\SpawnPacerCore\`. Plain C++: no `UObject`, no world, so the policy is tested with fake jobs (02 §4).

### E1. `Public\SpawnCostModel.h` / `Private\SpawnCostModel.cpp`: what a stage will cost

| Line | What it does, and why |
|---|---|
| `#include "UObject/ObjectKey.h"` | For `TObjectKey` (06 §20). `CoreMinimal.h` brings `TMap`, `FName`, `TOptional` and `TFunctionRef` |
| `#define UE_API SPAWNPACERCORE_API` … `#undef UE_API` | The export macro under a short local name, the engine's own pattern; `#undef` at the end so it doesn't leak into files that include this one |
| `enum class ESpawnPacerStage : uint8 { Spawn, Construct, Register, Finish, Acquire, Release, Destroy };` | The indivisible pieces of work of 02 §2, one comment each. `Spawn` is a whole spawn; `Construct` is `SpawnActor` with `bDeferConstruction`, which already registers the native components (06 §15); `Register` is one held-back component; `Finish` is `FinishSpawning` |
| `struct FSpawnCostKey { TObjectKey<UClass> Class; ESpawnPacerStage Stage; FName Component; };` | What one estimate is kept for. The component's `FName` identifies "the same component" across spawns, because a default subobject has the same name in every instance. The class is a **weak** key: a raw `UClass*` could be reused by a new class at the same address after a Blueprint recompile, and inherit the old class's learned cost (S4 code review) |
| `operator==` and `friend uint32 GetTypeHash(...)` | What `TMap` needs from a key (04 §15): equality over all three fields, and a hash combining all three with `HashCombine` |
| `class UE_API FSpawnCostModel` | Exported, so the game module and the tests can use it |
| `struct FEstimate { double MeanMs; double DeviationMs; int32 Samples; };` | RFC 6298's two numbers per key (SRTT and RTTVAR), plus a sample count, kept for the debug display and for seeding (02 §12) |
| `static constexpr double Alpha = 1.0 / 8.0; Beta = 1.0 / 4.0;` | RFC 6298 §2: "SHOULD be computed using alpha=1/8 and beta=1/4" |
| `explicit FSpawnCostModel(double InDeviationMultiplier = 2.0)` | K, 2 by default (02 §7). `explicit` so a `double` never silently becomes a model (04 §18) |
| `double Predict(const FSpawnCostKey&, double ColdPredictionMs) const` | `Mean + K × Deviation`; for a cold key, the caller's cold value. The model doesn't know the budget, so the scheduler passes it |
| `bool IsCold(const FSpawnCostKey&) const` | True if the key has never been observed or seeded |
| `void Observe(const FSpawnCostKey&, double MeasuredMs)` | **First sample R:** `Mean = R`, `Deviation = R / 2` (RFC 6298 rule 2.2). **Later:** `Deviation = (1 − β)·Deviation + β·|Mean − R|` with the **old** mean, then `Mean = (1 − α)·Mean + α·R` (rule 2.3: the order matters, the test checks it) |
| `void Seed(Key, MeanMs, DeviationMs)` | Sets an estimate directly: for tests now, for a saved table later (02 §12) |
| `const FEstimate* Find(Key) const` | The estimate, or null when cold; for tests and the debug display |
| `Get/SetDeviationMultiplier` | K, changeable at run time by the settings and cvars of S9 |

### E2. `Public\SpawnPacerScheduler.h` / `Private\SpawnPacerScheduler.cpp`: the admission rule

| Line | What it does, and why |
|---|---|
| `struct FSpawnPacerFrameStats` | One frame of the scheduler: `SpentMs` (measured), `PredictedMs` (what was predicted for the jobs that ran, before they ran), `Jobs`, `ForcedJobs`, `ColdJobs`, `bStoppedOnBudget`. Published once per frame as the `SpawnPacer` CSV stats from S5 (02 §4.1, telemetry) |
| `static FSpawnPacerFrameStats RunFrame(double BudgetMs, FSpawnCostModel& Model, TFunctionRef<TOptional<FSpawnCostKey>()> PeekHead, TFunctionRef<double()> RunHead)` | The policy, with the mechanism passed in: `PeekHead` gives the head job's key (empty when the queue is empty), `RunHead` does one stage of the head request and returns the milliseconds it measured. Borrowed for the one call (`TFunctionRef`, 04 §16, 06 §21), so nothing is allocated per frame |
| `while (const TOptional<FSpawnCostKey> Head = PeekHead())` | Tests and binds in one line (06 §17). The key is **copied** out of the queue, because `RunHead` may advance or reallocate it |
| `bCold = Model.IsCold(*Head); Predicted = Model.Predict(*Head, BudgetMs);` | A cold key is predicted as the whole budget (02 §7) |
| `if (Stats.Jobs > 0 && (bCold \|\| Stats.SpentMs + Predicted > BudgetMs)) { bStoppedOnBudget = true; break; }` | **Never start a job that is predicted not to fit**, and run a cold job only as the frame's first job. The cold check is explicit (S4 code review): with the prediction alone, after a first job that measured about 0 ms, `0 + budget > budget` is false and an unknown job would run second. The job stays at the head for the next frame |
| `ForcedJobs += (Jobs == 0 && Predicted > BudgetMs)` | Progress: the first job always runs, so a job bigger than the budget can't block the queue forever. When it is predicted over the budget, that is counted: an overrun the policy knew about (SC3 counts forced frames separately) |
| `Measured = RunHead(); Model.Observe(*Head, Measured);` | Run, then learn from what it really cost |
| `SpentMs += Measured; PredictedMs += Predicted; ++Jobs;` | What the frame really spent. An overrun shows up in `SpentMs`; it is never clipped to the budget |

### E3. `Private\Tests\SpawnPacerPolicyTests.cpp`: 8 automation tests with fake jobs

| Line | What it does, and why |
|---|---|
| `#if WITH_DEV_AUTOMATION_TESTS` | Compiled only into builds that carry developer tests (not Shipping, 06 §19) |
| `Flags = EditorContext \| ClientContext \| ProductFilter` | Runs in the editor and in a game; one filter, as the macro requires (`AutomationTest.h:4127–4133`); `ProductFilter` because these are a project's own tests, not engine tests |
| `FSpawnCostKey Key(Stage, Component)` | A key with `UObject::StaticClass()`: the policy doesn't care which class |
| `struct FFakeQueue { struct FJob { Key; CostMs; }; TArray<FJob> Jobs; int32 Next; }` | Fake jobs: each has a key and the time it "measures" when it runs. `RunFrame` passes two lambdas capturing `this` to the scheduler: peek = the job at `Next`, run = return its cost and advance. One array of jobs, not two parallel arrays (simplify) |
| `EstimatorFollowsRfc6298` | Hand-worked: 4 ms gives mean 4, deviation 2, prediction 8; then 2 ms gives deviation 2 (computed with the **old** mean 4), mean 3.75, prediction 7.75; 2 samples. `TestNotNull` before reading the estimate, so a regression fails the test instead of crashing the run (code review) |
| `ColdKeyIsPredictedAsTheBudget` | Cold → the cold value; warm after one sample; a different component name is a different key |
| `NeverStartsAJobThatWontFit` | Five 0.6 ms jobs, 2 ms budget: three run (1.8 ms), the fourth would make 2.4 and stays at the head; nothing forced |
| `FirstJobAlwaysRunsAndIsCountedForced` | A 5 ms job with a 2 ms budget runs alone and is counted forced; the second waits |
| `ColdJobRunsOnlyFirst` | Warm then cold: only the warm one runs. Cold then warm: both run, the cold one isn't "forced" (its prediction equals the budget) and is now learned. **A warm job that measures 0 ms, then a cold one: the cold one waits** (the explicit rule; this case fails without it) |
| `EmptyQueueDoesNothing` | No jobs, nothing spent, not "stopped on budget" |
| `ManyTinyJobsStopAtTheBudget` | 1,000 jobs of 0.002 ms in 0.5 ms: 249 or 250 run (floating-point rounding at the boundary, 04 §17), never more than the budget, and the frame stops on the budget |
| `OverrunIsReportedAndLearned` | Predicted 0.5, measures 1.5: `SpentMs` is 1.5 (an overrun is visible), `PredictedMs` 0.5, and the model learns (mean 0.625, prediction 1.125), so the next job (1.5 + 1.125 > 2) waits |

### E4. `Tools\run_tests.py`: run the tests and believe only what ran

| Line | What it does, and why |
|---|---|
| Docstring | Why a script: the runner **does** exit with −1 when a test reported an error (`AutomationCommandline.cpp:493–504`), but exit code 0 can't say *which* tests ran. A stale build without a new test, or a too-narrow filter, still exits 0 |
| `--expect N` (required) | The fewest **distinct** tests that must report; required, so every caller states how many it means to run (code review) |
| `os.remove(LOG)` in `try` | Never read a previous run's results; a log still locked by a running editor gives a clear `FAILED` line instead of a traceback (code review) |
| `-ExecCmds="Automation RunTests <filter>;Quit" -unattended -nullrhi -nosplash -nosound -nopause -log -abslog=…` | The editor, headless, runs the tests whose path starts with the filter, then `Quit` (a forced exit, `AutomationCommandline.cpp:39, 726–734`) once they are done |
| `run_and_reap(command, args.timeout)` | The shared launch–wait–kill (E5) |
| `RESULT` regex over the log | One line per test, `Test Completed. Result={…} Name={…} Path={…}` (`AutomationControllerManager.cpp:43, 57`) |
| `distinct = len({path ...})` | A test is counted once, even if its line appears twice |
| `exit_code != 0 or failed or distinct < args.expect` → exit 1 | Fails on a timeout (`None`), a non-zero exit, any result that isn't `Success`, or too few tests. The queue sees the exit code |

### E5. `Tools\run_bench.py`: `run_and_reap` (simplify)

| Line | What it does, and why |
|---|---|
| `def run_and_reap(command, timeout) -> int \| None` | `subprocess.Popen(command)` (one string, so `-Key="…"` reaches Unreal as written); `wait(timeout)`; `None` on a timeout; **`finally`:** if it is still running, `taskkill /F /T` its tree and wait up to 30 s, so Windows releases its files and nothing runs into the next job. Used by `launch` and by `run_tests.py`, so both tools kill and wait the same way (it replaced two copies; the test runner's copy waited without a timeout) |

---

## Part F · Step S5: the subsystem and the staged spawn (Whole, Deferred)

### F1. `Public\SpawnPacerSubsystem.h`: the public API and the request

| Line | What it does, and why |
|---|---|
| `UENUM(BlueprintType) enum class ESpawnPacerPriority : uint8 { Background, Normal, High };` | The three FIFO levels of 02 §7. `UENUM` so Blueprint can use it (S9) and tests can print it (`UEnum::GetValueAsString`) |
| `UENUM(BlueprintType) enum class ESpawnPacerSplitMode : uint8 { Whole, Deferred };` | How a class's spawn is cut into jobs (02 §2). `PerComponent` comes with S6 |
| `struct FSpawnPacerSpawnParams` | One request: class, transform, priority, batch id, collision handling (`Undefined` = the class's own choice, as `SpawnActor` does), and two optional callbacks. `Initialize` runs after construction and native registration, before the construction script and BeginPlay, **in both modes** (F2); `OnSpawned` runs once the actor has finished spawning, and never for a request that was dropped or cancelled. Moved into the subsystem (`RequestSpawn(FSpawnPacerSpawnParams&&)`), so the callbacks are not copied |
| `struct FSpawnPacerTotals { Completed; Dropped; Cancelled; }` | Requests that ended, by outcome, since the world began: for tests, the run log and the debug display |
| `enum class ESpawnPacerRequestKind : uint8 { Spawn, Release };` | Outside the `USTRUCT`: UHT reads the struct, and a plain nested enum there is not worth the risk |
| `USTRUCT() struct FSpawnPacerRequest` | One request's state machine (02 §6.2). `UPROPERTY() TSubclassOf<AActor> Class` keeps the class alive while the request waits (GC sees it through the subsystem's `UPROPERTY` arrays). `TWeakObjectPtr<AActor> Actor` is weak on purpose (06 §25): anything may destroy the actor between its stages. `NextStage` is the job it is waiting for; `bCancelled` ends it without a job |
| `USTRUCT() struct FSpawnPacerQueue { TArray<FSpawnPacerRequest> Requests; int32 Head; }` | One priority level. Requests before `Head` have ended; the front is cut off in bulk at the end of a frame (F2, step 3), so ending a request is `++Head`, not an array shift |
| `DECLARE_MULTICAST_DELEGATE_OneParam(FSpawnPacerBatchCompleteDelegate, int32)` | The native batch-complete event (06 §24); a Blueprint-assignable one comes with S9 |
| `UCLASS(MinimalAPI) class USpawnPacerSubsystem : public UWorldSubsystem` | `MinimalAPI` exports only the class's type information; the functions other modules call carry `UE_API` |
| `Initialize` / `Deinitialize` | Add and remove the global `OnWorldPostActorTick` handler (06 §22, §23) |
| `CreateBatch()` | A new id. A batch completes at the end of the first SpawnPacer frame in which none of its requests is outstanding, so its requests are added in the frame it is created (an empty batch completes at the end of the next frame) |
| `RequestSpawn(FSpawnPacerSpawnParams&&)` → `bool` | Queues a spawn into `Incoming`; false without a class |
| `RequestRelease(Actor, Priority, BatchId)` → `bool` | Queues a budgeted Destroy job (a pooled class is parked instead from S7); false for an invalid actor. An actor SpawnPacer has constructed but not finished is **never finished**: its own request becomes the release (02 §8; F2) |
| `CancelBatch(BatchId)` | Takes effect at each request's next stage: not started → ends without a job; half-spawned → a Destroy job instead of its Finish; last stage already running → completes |
| `SetClassRule(Class, Mode)` | A class's split mode from its next request on. The director calls it until the settings of S9 exist |
| `SetBudgetMs` (≥ 0), `GetNumPending`, `GetCostModel`, `GetLastFrameStats`, `GetTotals` | Small accessors; budget 0 means one job per frame (the progress rule) |
| `DoesSupportWorldType` | Game and PIE only (06 §14) |
| Private: `Queues` (`UPROPERTY`, indexed by priority), `Incoming` (`UPROPERTY`), `OpenBatches` (`TMap<int32, int32>`: outstanding per open batch), `ClassRules` (`TMap<TObjectKey<UClass>, ESpawnPacerSplitMode>`, weak keys, 06 §20), `CostModel`, `BudgetMs = 2.0`, `HeadQueue`, `Running` (the request whose stage is running), `bActive`, `FFrameCounters` (per-stage ms and outcomes, reset after each frame is published), `LastFrameStats`, `Totals`, `PostActorTickHandle` | Everything one world's pacer owns. `HeadQueue` points into `Queues`, which is sized once in `Initialize` and never resized |

### F2. `Private\SpawnPacerSubsystem.cpp`: the mechanism

| Line | What it does, and why |
|---|---|
| `CSV_DEFINE_CATEGORY(SpawnPacer, true);` | The telemetry category, on by default (06 §10) |
| `Initialize`: `Queues.SetNum(3)`; `OnWorldPostActorTick.AddUObject(this, &HandlePostActorTick)` | One FIFO per priority; the work point (06 §22) |
| `Deinitialize` | Removes the handler first; then requests still waiting end **silently**: no callbacks, no batch events (the test `WorldEndsWithRequestsPending` checks it). Half-spawned actors are in the level's actor list, so the world destroys them with the rest |
| `CreateBatch`, `AddToBatch` | Ids count up from 0; a request with an unknown batch id is logged as a warning and counted in no batch |
| `RequestSpawn` | Looks up the class rule **now** (a rule changed later applies to later requests), fills a request in `Incoming`: `Construct` first for `Deferred`, `Spawn` for `Whole`; moves the callbacks in |
| `RequestRelease` | First checks the three queue heads (a half-spawned request is always at its queue's head: it stays there from Construct to Finish): if one holds this actor and isn't the request running right now, that spawn **ends as cancelled** (its batch is told) and the same request becomes the release, keeping its place (code review: a separate release raced the Finish job, and the outcome depended on priorities). Otherwise a `Release` request whose first stage is `Destroy`, keyed on the actor's class |
| `bActive` (set by `CreateBatch`, `RequestSpawn`, `RequestRelease`) | Until the first use, `HandlePostActorTick` does nothing: a world that never uses SpawnPacer (every baseline run) has no `SpawnPacer` work and no `SpawnPacer` columns (code review: an idle pacer's 0.01 ms frame could otherwise be read as a baseline's spawn work) |
| `ForEachOpenRequest` + `CancelBatch` | Visits every request not yet ended, queued or incoming, and sets `bCancelled`: a flag only, never the arrays, so it is safe even from a callback inside a stage. **What the cancel means is decided at the head** (`FindHead`), from the request's state then. Code review: deciding at cancel time missed a cancel made inside the request's own Construct job, which left the actor half-spawned |
| `HandlePostActorTick` | The delegate is global, so it checks the world first |
| `FindHead` | From High to Background, the first request at a head. A cancelled one is resolved there: half-spawned (`Spawn` waiting for `Finish`) → its next job becomes `Destroy`; already a clean-up `Destroy` → returned as it is; anything else (not started, or a release) → ends as cancelled with no job and no cost, and the search goes on. Remembers the queue in `HeadQueue` |
| `Spawn(Request, bDefer)` | `FActorSpawnParameters` with the request's collision handling and `bDeferConstruction`; `World->SpawnActor(Class, &Transform, Parameters)` |
| `RunStage` **Spawn** (Whole) | Without `Initialize`: a plain `SpawnActor`, exactly the B0 baseline's work. With one: deferred, `Initialize`, `FinishSpawning` in the **same** job: the same engine work, because a plain `SpawnActor` is `PostSpawnInitialize` + `FinishSpawning` (`Private/Actor.cpp:4357–4360`), and `Initialize` means the same thing in both modes. If `Initialize` cancelled the request's own batch, the actor is destroyed instead of finished. A cancel during BeginPlay comes too late: the actor exists, so the request completes |
| `RunStage` **Construct** | `SpawnActor` deferred (construction + native registration, 06 §15); keeps the weak pointer; `Initialize`; next stage `Finish`; returns `false`: the request stays at the head, so its `Finish` comes next, this frame if predicted to fit, else in a later one |
| `RunStage` **Finish** | The actor is gone → `Dropped` (02 §8: destroyed between its stages); otherwise `FinishSpawning(Transform)` (construction script, initialisation, BeginPlay) |
| `Finished` (lambda) | Valid after its own BeginPlay → `OnSpawned`, `Completed`; destroyed in its own BeginPlay, or the spawn failed → `Dropped` |
| `RunStage` **Destroy** | `Destroy()` if still valid. A `Spawn` request only reaches `Destroy` by being cancelled half-spawned: `Cancelled`. A release: `Completed`, or `Dropped` if its actor was already destroyed behind our back, like every stage that finds its actor gone (code review) |
| `default: checkNoEntry()` | `Register`, `Acquire`, `Release` belong to S6 and S7 |
| `End(Request, Outcome)` | Counts the outcome (frame and totals) and takes one off its batch |
| `RunFrame` step 1 | `Incoming` joins its level in request order; `Incoming.Reset()` |
| `RunFrame` step 2 | `FSpawnPacerScheduler::RunFrame(BudgetMs, CostModel, PeekHead, RunHead)` (05 E2). **PeekHead:** `FindHead`, key `(class, next stage, NAME_None)`. **RunHead:** the head request of `HeadQueue` (nothing between the peek and this call moves a queue), marks it `Running`, times **one** `RunStage` with `Cycles64`, adds it to the stage's ms, `++Head` if it ended, returns the ms. User code inside a stage (BeginPlay, callbacks) can only add to `Incoming` (02 §8) |
| `RunFrame` step 3 | Compaction: an empty queue is reset; otherwise the ended front is removed in one `RemoveAt(0, Head)` once it is at least 64 requests and half the array. Amortised: each request is moved at most a few times |
| `RunFrame` step 4 | Batches with nothing outstanding are collected first, removed, and broadcast after the telemetry: a handler may create batches or requests |
| `WorkMs` | `Cycles64` around steps 1–4: the merge, the scheduler with every job, compaction and batch bookkeeping. Measured the way the baselines measure theirs (their whole loop), so the two columns compare like with like |
| Step 5 telemetry | Once per frame, outside `WorkMs` (13 stats, about 0.65 µs): `WorkMs`, `PredictedMs`, `Jobs`, `ForcedJobs`, `ColdJobs`, `Pending`, `Completed`, `Dropped`, `Cancelled`, `SpawnMs`, `ConstructMs`, `FinishMs`, `DestroyMs`; the frame counters are reset **after** publishing, so a request that ends between frames (a release taking over a half-spawned request) is counted in the next frame; then `CSV_EVENT(SpawnPacer, "BatchComplete %d")` and `OnBatchComplete` per completed batch |

### F3. `SPBenchmarkSubsystem`: the SPS configuration

| Line | What it does, and why |
|---|---|
| `IsPacerConfig(Config)` | `SPS` (SPP from S7). `ValidateRunSettings` accepts B0–B3 and SPS |
| `OnWorldBeginPlay`, SPS branch | No baseline spawner is created (so no `SPBaseline` column in an SPS capture). `Pacer = GetSubsystem<USpawnPacerSubsystem>()` (a `check`: the plugin is a hard dependency and this is a Game or PIE world); budget = `-SPBudgetMs` (the same value B2 gets); grunts and bosses `Deferred` (02 §7; the boss becomes `PerComponent` in S6), drones and crates `Whole`; `OnBatchComplete` → `HandleBatchComplete` |
| `NotifyActorReady()` (moved out of the header) | Counts a ready actor and **completes the wave at once** when the count reaches the wave size, with that frame's number and world time. Before S5 the check ran in the director's `Tick` after the baseline's `RunFrame`, which for a baseline is the same frame; SpawnPacer works later in the frame (02 §4.1), so the check had to move to the notification itself. Baseline results are unchanged |
| `FWaveRecord::PacerWaveBatch`, `PacerDespawnBatch` | Each cycle's two SpawnPacer batches, kept on its own record (code review: kept once for the director, a despawn that completed after the next wave began would have been written to the wrong record) |
| `RequestPacedWave(Record)` | One batch; one request per wave entry with the **baselines' spawn parameters** (`AlwaysSpawn`, 05 D1); `OnSpawned` adds the actor to `PacedLive` through a weak pointer to the director |
| `RequestPacedDespawn(Record)` | `CancelBatch(Record.PacerWaveBatch)` (nothing happens if it is already complete) (what isn't spawned yet is dropped, as the capped baselines do, 02 §9), then one release batch for every live wave actor (`RequestRelease` refuses one already gone) |
| `HandleBatchComplete(BatchId)` | Finds the record that owns the batch and clears it there; once that record's despawn was requested and **both** of its batches are complete, no actor of that wave is left: `DespawnComplete`, in the frame the last actor went |
| `Tick` | For SPS it returns after the script: SpawnPacer works later in the frame and the completion events come from the callbacks above |
| BenchEnd log | `SpawnPacer totals: … completed, … dropped, … cancelled`, so a run log shows that nothing went missing |

### F4. Tests: `Tests\SpawnPacerTestFlags.h`, `Tests\SpawnPacerTestTypes.h/.cpp`, `Tests\SpawnPacerSubsystemTests.cpp`

| Line | What it does, and why |
|---|---|
| `SpawnPacerTestFlags.h` | The shared `SpawnPacerTests::Flags` (Editor + Client, `ProductFilter`), now that two files need it; the policy tests include it |
| `UCLASS(NotBlueprintable, NotPlaceable, HideDropdown) class ASpawnPacerTestActor` | A reflected test type must be in a header (UHT reads headers only); it exists in every configuration and is hidden from editor pickers, as the engine's own test classes are. A root `USceneComponent` so the spawn transform places something; it records `BeginPlayCalls`, whether `Initialize` had run when BeginPlay started, and runs an optional per-instance `OnBeginPlay` hook, which a test sets from the request's `Initialize` (it runs before BeginPlay in both modes) |
| `FTestPacerWorld` | `FTestWorldWrapper` (06 §26): a Game world that has begun play, its `USpawnPacerSubsystem`, `Tick(N)` at 1/60 s, `TickUntilIdle()` (at most 1,000 frames, and no extra frame after, so a batch reported late would fail), `Request(Batch, Location)` with `AlwaysSpawn`. **Whatever the world's callbacks write to is declared before it**, so the world goes first |
| `FBatchLog` | Counts `OnBatchComplete` per batch id |
| `EveryRequestSpawnsOnceInBothModes` | Whole and Deferred, 20 requests: 20 spawned, 20 completed, 0 dropped, the batch completes once; each actor has begun play once, saw `Initialize` before BeginPlay, and stands at its own requested location (request order is kept) |
| `ActorDestroyedBetweenStagesIsDropped` | Deferred. After one frame the actor is constructed but hasn't begun play (its `Finish` job is cold, so it waits: the S4 rule); destroyed behind SpawnPacer's back; then: 1 dropped, 0 completed, no `OnSpawned`, the batch still completes |
| `SpawnFromInsideBeginPlay` | Both modes: the parent's BeginPlay requests a child; both complete, the child in a **later** frame than the parent (02 §8: a request made during a stage waits for the next frame) |
| `WorldEndsWithRequestsPending` | 50 deferred requests, one frame (one half-spawned, 49 queued), then the world is destroyed: no `OnSpawned`, no batch event, no error. A **second** world then spawns normally: the first world's global handler was removed |
| `CancelBatch` | 10 deferred requests, one half-spawned, then cancelled: 10 cancelled, 0 completed, no `OnSpawned`, no further construction, the half-spawned actor destroyed, the batch completes once |
| `ReleaseDestroysTheActors` | 5 spawned, released as one batch: all destroyed, 10 completed (5 spawns + 5 releases), the batch completes once; `RequestRelease(nullptr)` is refused |
| `HigherPriorityIsServedFirst` | Budget 0 (one job per frame): Background, Normal, High requested in that order are served High, Normal, Background |
| `CancelFromInsideInitialize` | Both modes: `Initialize` cancels its own batch; the actor is destroyed and never finished, 1 cancelled, no `OnSpawned`, the batch completes once (the code-review case) |
| `ReleaseOfAHalfSpawnedActor` | Deferred, one frame (constructed, not begun play), then released: still **one** pending request (the spawn became the release); the actor is destroyed, never finished; 1 cancelled (the spawn) + 1 completed (the release); both batches complete once |

### F5. Tools (S5 additions)

| Line | What it does, and why |
|---|---|
| `csv_stats.py`: `FORCED_COLUMN`, `cell_value`, the `active_work` pairs | For `SpawnPacer/WorkMs`, each frame's work is paired **row by row** with its `SpawnPacer/ForcedJobs` (both published in the same frame), so SC3 can list frames whose first job was predicted over the budget separately (01 §6.4): `forced` and `over_budget_unforced`. `cell_value` reads one cell as a number, 0 when missing |
| `csv_stats.py`: `DEFAULT_COLUMNS` | Adds `SpawnPacer/SpawnMs`, `ConstructMs`, `FinishMs`, `DestroyMs` |
| `csv_stats.py --selftest` | A hand-worked SpawnPacer case: work 3.0 (forced), 2.5, 1.0 at a 2 ms budget → 2 over, 1 forced, 1 over and not forced |
| `run_bench.py`: `CONFIGS["SPS"] = "-SPConfig=SPS -SPBudgetMs=2.0"` | SpawnPacer at B2's budget |
| `run_bench.py`: `PACER_CONFIGS`, `work_column(config)` | Each configuration's summary reads **its own** spawner's work column, never the first one that has data (code review) |
| `run_bench.py`: the summary's last column | SC3 for SpawnPacer: over-budget frames that were **not** forced / forced frames (sums); `n/a` for the baselines, which predict nothing |

---

## Part G · Step S6: the per-component split

### G1. `SpawnCostModel.h` / `.cpp`: families

| Line | What it does, and why |
|---|---|
| `static FSpawnCostKey FamilyOf(const FSpawnCostKey& Key)` | The same class and stage, without a component name |
| `Lookup(Key)` (private) | The key's own estimate; else, for a key with a component name, its family's; else null |
| `Predict` | `mean + K × deviation` of whatever `Lookup` found, or the cold value |
| `IsCold` | `Lookup(Key) == nullptr`: a component is cold only while its whole family is |
| `Observe` → `ObserveOne(Key)`, and `ObserveOne(FamilyOf(Key))` for a named key | The family learns from every one of its components, with the same RFC 6298 rules. Its deviation therefore carries the spread between the parts, so a prediction from it is cautious |
| `Find(Key)` | Unchanged: the key's **own** estimate (the test uses it to show a sibling has none of its own) |
| Why | Without families, the boss's 23 held-back parts are 23 cold keys. A cold job runs only as a frame's first job, and a split request holds its queue's head, so the first boss of a session would stall every request behind it for about 25 frames. Found by reasoning before the first run, not by a benchmark |

### G2. `SpawnPacerSubsystem.h` / `.cpp`: `PerComponent`

| Line | What it does, and why |
|---|---|
| `ESpawnPacerSplitMode::PerComponent` | Construct with the native non-root scene components held back, one Register job per component (parent first), then Finish. Its comment states both limits: native components only (01b #5), and `PostRegisterAllComponents` runs in the Construct job, before the held-back parts (02 §13) |
| `FSpawnPacerRequest::HeldBack`, `NextHeldBack`, `bHoldBackComponents` | The held-back components (weak: the actor may be destroyed between jobs), the next one to register, and whether to hold back at all |
| `RequestSpawn` | `Mode` from the class rule: `Whole` → `Spawn`; `Deferred` or `PerComponent` → `Construct`; `bHoldBackComponents` for `PerComponent` |
| `Spawn(Request, bDefer)` | For a `PerComponent` request, sets `FActorSpawnParameters::CustomPreSpawnInitialization` (06 §27) to a lambda that captures the request by reference (it outlives the call) and calls `HoldBackComponents` |
| `SpawnPacer::HoldBackComponents(Actor, OutHeldBack)` | Runs inside `SpawnActor` after `NewObject` and before `PostSpawnInitialize` registers anything (`LevelActor.cpp:729–733`). For each native (`CreationMethod == Native`) non-root scene component with `bAutoRegister` set: clears the flag (06 §28) and records its attachment depth. **All of them**, because the engine registers an unregistered parent first only if the parent's own flag is set (`GetUnregisteredParent`, `Actor.cpp:6014–6034`): a held-back parent with an auto-registering child would leave the child registering under an unregistered parent. **Scene components only**, because a non-scene component has no render or physics state and, as a family's first sample, would make the family predict the parts far too low (S6 code review). A stable sort by depth puts parents first (04 §20) |
| `IsHalfSpawned(Request)` | A spawn waiting for `Register` **or** `Finish`. Used by cancellation (`FindHead`) and by the release takeover (`RequestRelease`), which before S6 tested `Finish` only |
| `Construct` | After the deferred spawn: `NextStage = Register`, then `SkipToNextHeldBack`, which goes straight to `Finish` when nothing is held back (an actor with nothing to hold back behaves like `Deferred`) |
| `SkipToNextHeldBack(Request)` | Moves past held-back components that are gone or already registered (restoring their flags), so no near-0 ms "job" reaches the cost model (S6 code review); with none left, the next job is `Finish`. Called after Construct, after each Register job, and by `FindHead` for a `Register` head (something may have changed since its last job). One helper instead of two copies (simplify) |
| `Register` | Actor gone → `Dropped`. Otherwise `bAutoRegister = true` (restored, so a later re-registration, as in level streaming, includes it) and `RegisterComponent()` (`ActorComponent.cpp:2079`: `OnRegister`, render state, physics state, 01b #6), then `SkipToNextHeldBack`. Returns `false`: the request stays at the head |
| PeekHead's key | For a `Register` job, `(class, Register, component name)`: the next held-back component's name, valid because `FindHead` skipped the rest |
| `CSV_CUSTOM_STAT(SpawnPacer, RegisterMs, …)` | The per-stage time of the Register jobs |

### G3. Tests and test types (S6)

| Line | What it does, and why |
|---|---|
| `ASpawnPacerTestActor::RegisteredAtBeginPlay` | Counted at the start of `BeginPlay`, before `Super`: what the actor's BeginPlay sees |
| `USpawnPacerTestComponent` | A trivial non-scene component (`UActorComponent` itself is `abstract`, `ActorComponent.h:159`) |
| `ASpawnPacerTestPartsActor` | Root → `PartA` (+100 cm X) → `PartB` (+50 cm Y), a non-scene `Extra`, and a `Dormant` scene part with `bAutoRegister = false` that must stay unregistered |
| Policy: `UnseenComponentIsPredictedFromItsFamily` | Hand-worked: after `Part00` = 0.1 ms, `Part01` is not cold, has no estimate of its own, and is predicted 0.2; another actor class's part is cold. After `Part01` = 0.3: family mean 0.125, deviation 0.0875, 2 samples; an unseen `Part02` predicts 0.3; `Part01` uses its own (0.6) |
| Policy: `ColdKeyIsPredictedAsTheBudget` (changed) | Its "different key" case now uses another **stage**: a sibling component is no longer cold by design |
| `EveryRequestSpawnsOnceInEveryMode` (was `…InBothModes`) | All three modes, with the parts actor, so `PerComponent` really runs Register jobs (S6 code review) |
| `ActorDestroyedBetweenStagesIsDropped`, `ReleaseOfAHalfSpawnedActor` (extended) | Both now run `Deferred` and `PerComponent` with the parts actor: destroyed or released while waiting for a Register job |
| `PerComponentBeginPlaySeesEveryComponent` | Whole and PerComponent: BeginPlay saw 4 registered components (root, PartA, PartB, Extra) in both; `Dormant` unregistered with its own flag false; the held-back flags restored; `PartB` at spawn + 100 X + 50 Y |
| `PerComponentRegistersOneComponentPerJob` | Budget 0. After Construct: root and `Extra` registered, `PartA` and `PartB` held back. The jobs are **counted** from the frame stats: Construct + 2 Register + Finish = 4 (code review: assuming one job per frame fails if a job measures 0 ms). Checked every frame: never `PartB` without `PartA`; never BeginPlay while a part is held back |

### G4. Director and tools (S6)

| Line | What it does, and why |
|---|---|
| `-SPBossSplit=Whole\|Deferred\|PerComponent` (default `PerComponent`) | The boss's split mode for the ablation. Parsed by `ParseSplitMode`, a file-local function (04 §19) using the enum's reflected names (`GetValueByNameString`, 06 §29), bounded to the real enumerators so the generated `_MAX` entry is refused (code review). Validated; written to the CSV metadata for SpawnPacer runs only (`n/a` for the baselines) |
| `SetClassRule(ASPBoss, …)` | The boss's mode from `-SPBossSplit`; grunts stay `Deferred` |
| `run_bench.py` `CONFIGS` | `SPS` (boss PerComponent), `SPSBossDeferred`, `SPSBossWhole`, and the same three at 1 ms (`SPS1ms`, `SPSBossDeferred1ms`, `SPSBossWhole1ms`). **`SPS` changed meaning in S6:** the S5 batch ran the boss `Deferred`, which is now `SPSBossDeferred` |
| `csv_stats.py` `DEFAULT_COLUMNS` | Adds `SpawnPacer/RegisterMs` |

---

## Part H · Step S7: the pool and the reset contract

### H1. `Public\SpawnPacerPoolable.h`: the game's half of the contract

| Line | What it does, and why |
|---|---|
| `UINTERFACE(MinimalAPI, Blueprintable) class USpawnPacerPoolable : public UInterface` | The reflected half of an interface (06 §30); `Blueprintable` so Blueprint actors can implement it |
| `class SPAWNPACERCORE_API ISpawnPacerPoolable` | The C++ half. Exported, because the demo's actors in another module inherit it |
| `UFUNCTION(BlueprintNativeEvent) void OnPoolReleased();` | Put gameplay state back to fresh. Called **first** on release, so the actor can still read its components |
| `UFUNCTION(BlueprintNativeEvent) void OnPoolAcquired();` | Start a new life, already at the new transform and visible. For a pooled class BeginPlay is once-per-object setup (02 §8) |

### H2. The pool in `SpawnPacerSubsystem.h` / `.cpp`

| Line | What it does, and why |
|---|---|
| `ESpawnPacerRequestKind::Prewarm` | A spawn for the pool: parked as soon as it has spawned, never handed out |
| `FSpawnPacerRequest::FirstStage` | `Spawn` or `Construct`: where a fresh spawn starts, to go back to if the pool it was going to use is empty by the time its job comes |
| `USTRUCT FSpawnPacerParkedActor { TObjectPtr<AActor> Actor; TObjectKey<AActor> Key; TickingComponents; bActorTickWasEnabled; uint64 ParkedFrame; }` | One parked actor: the ticks `Park` switched off (so `Unpark` switches exactly those back on), its key (to remove its `ParkedActors` entry even after GC cleared the pointer) and the frame it was parked in |
| `USTRUCT FSpawnPacerPool { TArray<FSpawnPacerParkedActor> Parked; }` and `UPROPERTY TMap<TObjectPtr<UClass>, FSpawnPacerPool> Pools` | Per class; `UPROPERTY`, so GC sees the parked actors (06 §18); emptied in `Deinitialize` (the world destroys the actors) |
| `PoolCaps` (`TMap<TObjectKey<UClass>, int32>`), `ParkedActors` (`TSet<TObjectKey<AActor>>`) | The caps (absent = not pooled) and every parked actor, so a second release of one is refused at once |
| `SetClassPoolCap(Class, Cap)` | Pools this exact class (the director calls it until S9's settings) |
| `Prewarm(Class, Count, Priority = Background, BatchId)` | Clamped to the room left after the parked actors **and the pre-warms already queued**, never negative (code review); each is a normal spawn request (the class's split mode) at the park location, `AlwaysSpawn`, marked `Prewarm` |
| `GetNumParked(Class)` | Valid parked actors only; for tests and the director |
| `RequestRelease` | Refuses an actor that is gone **or already parked**; the first stage is `Release` for a pooled class, else `Destroy` |
| `IsHalfSpawned` | Now any spawn-like kind (`Spawn` or `Prewarm`) waiting for `Register` or `Finish` |
| `ResolveCancel(Request)` | The cancel rules in one place: half-spawned → a Destroy job; already cleaning up → its job; a pre-warmed actor waiting to be parked → parked as planned (left live it would be a leak); anything else → ends with no job |
| `ResolvePool(Request)` → `bool` | Decided at the head, just before the job, because the pool changes over time. A fresh `Spawn` request of a class with an acquirable actor → `Acquire`; back to `FirstStage` if there is none any more. A `Release` of an actor **already parked** (released twice before the first ran) ends with no job: parking it again would hand it out twice (code review). A `Release` (or a pre-warm's park) with no room left → `Destroy` |
| `SweepPool(Class)` | Drops every entry whose actor is gone, anywhere in the pool, with its `ParkedActors` key (code review: only the end was cleaned before) |
| `FindAcquirable(Class)` | From the most recent: the first entry **not parked this frame** (latent removal waits for the next latent update, 06 §31). Usually the last one, so O(1); a dead entry triggers one sweep |
| `PoolHasRoom(Class)` | Sweeps only when the pool looks full, the only time dead entries change the answer: the common case stays O(1) inside the measured work |
| `Finished` lambda | A pre-warm request, once spawned, stores its actor and moves to `Release`: its park is a budgeted job of its own (key `(class, Release)`) |
| `Acquire` job | Takes the acquirable entry, `Unpark`, then the request's `Initialize`; if `Initialize` cancelled the request's batch, the actor is **parked again** and the request ends cancelled (as the spawn path destroys it); else `OnSpawned`. An acquire places the actor as a teleport: the request's collision handling applies to fresh spawns only |
| `Release` job | Actor gone → `Dropped`; otherwise `Park` |
| `Destroy` outcome | `Cancelled` if the request was cancelled, else `Completed`, or `Dropped` if its actor was already gone. A pre-warm with no room in its pool ends here as completed |
| `Park(Actor)` | **Step 1:** `OnPoolReleased` if the class implements the interface (06 §30). **Steps 2–3:** `ClearAllTimersForObject` and `RemoveActionsForObject` for the actor **and every component**, unconditionally (06 §31; the engine clears none, 01b #11; latent removal takes effect at the next latent update); the actor's tick and every ticking component's tick remembered and switched off (`SetActorTickEnabled` touches only the actor, 01b #12). **Step 4:** collision and visibility off; moved to the park location with `ResetPhysics`; the frame recorded |
| `Unpark(Parked, Transform)` | **Steps 1–3:** `SetActorTransform(RootTemplate * Transform, …, ResetPhysics)`, where `RootTemplate` is the class default object's root relative transform (`USceneComponent::GetRelativeTransform`): exactly how a fresh spawn places its root (`AActor::PostSpawnInitialize`, `Actor.cpp:4312–4321`, `MultiplyWithRoot`, the spawn default). Stage A fix, found by the clean-class soak: before it, a reused drone came back at scale 1 instead of its constructor's 0.3 (09, Mega-polish finish). A Blueprint class whose root comes from its construction script has no native root on its default object and gets the request's transform as it is (02 §13); collision and visibility **as the class default object has them**, i.e. as a fresh actor (code review: not as they were at release, when a dying enemy may have hidden itself); the remembered ticks back; **step 4:** `OnPoolAcquired`. The verifier (S8) comes between these and `Initialize` |
| Telemetry | `AcquireMs`, `ReleaseMs`, `Parked` |

### H3. `ASPWaveActor` as a poolable, and SPP

| Line | What it does, and why |
|---|---|
| `class ASPWaveActor : public AActor, public ISpawnPacerPoolable` | 02 §4.2 |
| `OnPoolReleased_Implementation() { PrepareForParking(); }` | The same callback the B3 pool calls itself (stops the think timer) |
| `OnPoolAcquired_Implementation() { PrepareForReuse(); NotifyReady(); }` | Restarts thinking (and a drone's circle at its new place); the acquire is a reused actor's "ready", because it doesn't run BeginPlay again |
| Director, `-SPConfig=SPP` | As SPS, plus: every class pooled with room for its share of the wave (`SetClassPoolCap`) and pre-warmed in `OnWorldBeginPlay` at Background priority, so the warm-up pays for the spawns. **The warm-up waits for the pre-warm** (up to `MaxPrewarmWaitSeconds` = 10 s more), because a pre-warmed actor's BeginPlay during wave 1 would count as a wave actor becoming ready (code review); a pre-warm still unfinished then logs an error and the run exits with code 2 |
| `run_bench.py` `CONFIGS["SPP"]` | `-SPConfig=SPP -SPBudgetMs=2.0` |
| `csv_stats.py` | Adds `SpawnPacer/AcquireMs`, `ReleaseMs` |

### H4. The pool tests (`SpawnPacerSubsystemTests.cpp`, S7)

| Line | What it does, and why |
|---|---|
| `USpawnPacerTestTickComponent`, `ASpawnPacerTestPoolActor` | A ticking component that counts ticks and timer firings; a ticking poolable actor that counts its ticks and pool callbacks and can arm one timer on itself and one on the component |
| `FCountingLatentAction` | A latent action that never finishes and counts its updates (`FPendingLatentAction`, 06 §31) |
| `SpawnPooled`, `ReleaseAll` | Spawn N and drain; release all and drain |
| `ReleaseParksAndAcquireReuses` | Cap 3. After release: 3 parked, each still alive, `OnPoolReleased` once, hidden, no collision, actor and component ticks off; a second release of a parked actor refused. After 3 new requests: the **same** actors, `OnPoolAcquired` once, **no second BeginPlay**, visible, colliding, ticking, at the new transforms |
| `ParkedActorCostsNoTick` (03 S7) | The actor's and the component's tick counts don't move in 10 parked frames, and move again after reuse |
| `TimerFromUseNeverFiresAfterReuse` (03 S7) | Timers armed for 0.2 s on the actor and its component, and a latent action, during use; parked at once and reused; 0.5 s later neither timer has fired, and the latent action is gone and never ran again |
| `FullPoolDestroysTheRest` | Cap 2, 3 released: 2 parked, the third destroyed |
| `PrewarmFillsThePool` | `Prewarm(…, 10)` with cap 4 queues 4; they run BeginPlay once and are parked; the next 4 requests are served from the pool (acquired once, no second BeginPlay) |
| `EdgeCasesFromCodeReview` | An actor that hid itself and dropped its collision, then was released **twice**: parked once (`OnPoolReleased` once); reused visible and colliding, as a fresh actor. Then, with every key warm and a 100 ms budget, a release and a spawn request in one frame: both run, and the spawn is **not** the actor parked in that frame, which stays parked |

---

## Part I · Step S8: the reset verifier

### I1. `Public\SpawnPacerResetVerifier.h` / `Private\SpawnPacerResetVerifier.cpp`

| Line | What it does, and why |
|---|---|
| `enum class ESpawnPacerLeakKind { ActorProperty, ComponentProperty, ComponentSet, Attachment, Delegate, Tick, LatentAction }` | SC5's six seeded kinds, plus latent actions (the pool clears them, so one would be a pool bug) |
| `struct FSpawnPacerLeak { Kind; Where; Fresh; Now; }` | One difference, readable in a log |
| `struct FSpawnPacerSnapshot` | `Properties` ("Actor.Name" or "Component.Name" → exported text), `DelegateProperties`, `Components` (name → class), `TickEnabled`, `AttachedActors`, `LatentActions` |
| `IgnoredByDefault()` | `RelativeLocation`, `RelativeRotation`, `ComponentVelocity`: every reuse moves the actor (02 §11). `RelativeScale3D` added in Stage A: scale is part of a request's transform too. It was added **after** the clean soak flagged every reused root's scale, which was a real placement defect (fixed in `Unpark`, covered by `ReusedActorIsPlacedAsAFreshSpawn`), not something the verifier should compare |
| `Capture(Actor, ExtraIgnored)` | For the actor and each component: every `UPROPERTY` through `TFieldIterator<FProperty>` and `ExportTextItem_InContainer` (06 §33), except the ignored names; delegate properties remembered; then the structure. A class's per-spawn parameters are passed as `ExtraIgnored` |
| `Compare(Fresh, Now, OutLeaks)` | Structure first (an added or removed component is one leak; attachments; latent actions; tick states), then every property both snapshots have: a delegate → `Delegate`, an `Actor.` key → `ActorProperty`, else `ComponentProperty` |

### I2. The hook in `SpawnPacerSubsystem`

| Line | What it does, and why |
|---|---|
| `SetVerifyReset(bool)`, `SetClassVerifierIgnore(Class, Names)` | Off by default: it exports every property as text, which suits a soak and is too slow for timing runs |
| `Finished` lambda | With verification on, a pooled actor is snapshot once, the first time it finishes spawning, before `OnSpawned` hands it to anyone: "fresh" |
| `Acquire` job | After `Unpark` and before `Initialize` (step 5 of 02 §11): capture, compare, count per kind (`GetResetLeaks`), broadcast `OnResetVerified(Actor, Leaks)`; the `ResetLeaks` CSV stat per frame |
| `GetNumFreshSnapshots()`; `FreshSnapshots.Remove(Parked.Key)` in `SweepPool`; `FreshSnapshots.Remove(Actor)` before `Actor->Destroy()` in the `Destroy` job | **Phase 9 review fix.** A snapshot is keyed by `TObjectKey<AActor>`, which never matches a later object, so a stale entry was never *wrong*, only never freed: every pooled actor destroyed because its pool was full, or found destroyed in its pool, kept a few KB of text until the world ended. Now the snapshot goes with the actor wherever SpawnPacer sees the actor go. Not covered: a live pooled actor destroyed by gameplay outside SpawnPacer (02 §13). In timing runs (verifier off) the map is empty, and `Remove` on an empty map returns after its emptiness check, before any hashing (`Core/Public/Containers/SparseSet.h.inl:905–913`), so the earlier batches stay valid (09). The `Destroy` job removes the entry before it calls `Actor->Destroy()` and doesn't look at that call's result: see the stated weakness in 02 §13, item 16. `GetNumFreshSnapshots` exists for the test below and for debugging |
| Test `VerifierFindsAPropertyLeftChanged` | The pool test actor's reflected `Uses`: a correct reset gives 0 leaks; a skipped one gives exactly 1 `ActorProperty` leak. It also shows that the test actor's engine properties (root, ticking component) don't differ after park and unpark |

S8's rest (the leaky class, the soak mode and its runner) was finished in Stage A: Part J.

---

## Part J · Step S8, finished (Stage A, 2026-12-18): the seeded-defect class and the soak

### J1. `Public\SPLeakyGrunt.h` / `Private\SPLeakyGrunt.cpp`: a grunt that can forget one reset step

| Line | What it does, and why |
|---|---|
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE(FSPLeakyUsedEvent)` | A Blueprint-style event (06 §37). A dynamic delegate is a `UPROPERTY`, so a binding left on it is visible to the verifier; a native delegate would not be |
| `UENUM() enum class ESPSeedLeak : uint8 { None, ActorProperty, ComponentProperty, ComponentSet, Attachment, Delegate, Tick }` | SC5's six seeded kinds (01 §6.4), by the names `-SPSeedLeak=` accepts. `UENUM` so the director can parse the name with `StaticEnum` (06 §29) |
| `class ASPLeakyGrunt : public ASPGrunt` | The same enemy as the measured grunt (same components, same brain), so its reset is the real one, plus the parts a release can forget. It is never part of a timed wave |
| `static ESPSeedLeak SeededLeak` | Which step this run's releases skip. Static: one value per process, set once by the director before any actor exists. Alternative: a property per instance; rejected, the soak wants every leaky grunt to leak the same way |
| Constructor: `GetBrain()->PrimaryComponentTick.bCanEverTick = true; bStartWithTickEnabled = false` | The measured brain never ticks (it thinks on a timer). Here it may tick but starts off, so "tick switched on during use and left on" is a defect that can happen |
| `SimulateUse()` | One life: the brain's own use (damage, a think, a use timer: J2), `++Uses` (an actor property), `OnUsed.AddUniqueDynamic` (a delegate binding; unique so a leaked binding isn't duplicated every life), the brain's tick on, a new `USceneComponent` attached to the root, registered and added as an instance component (06 §42), and a plain `AActor` given a scene root and attached with `KeepWorldTransform` (a carried item) |
| `OnPoolReleased_Implementation()` | Reads the used health, calls `Super` (the measured grunt's correct reset, J2), then undoes each change **except the seeded one**: `ComponentProperty` puts the used health back with `ApplyDamage` (as if the brain had never been reset); every other kind simply skips its own undo step |
| `UPROPERTY(BlueprintAssignable, Category = "SpawnPacer Demo") FSPLeakyUsedEvent OnUsed; UFUNCTION() void HandleUsed() {}` | The event and the function bound to it. `HandleUsed` must be a `UFUNCTION`: dynamic delegates bind by name |
| `UPROPERTY(VisibleInstanceOnly) int32 Uses` | The actor property. `VisibleInstanceOnly`: shown in the details panel of a placed instance, never editable |
| `TWeakObjectPtr<USceneComponent> UseMarker; TWeakObjectPtr<AActor> AttachedMarker` | Plain members, not `UPROPERTY`: the verifier must see the component and the attachment themselves, not a pointer to them that would also change. Weak, because neither keeps the other alive |

### J2. The measured classes' reset: `SPWaveBrainComponent`, `SPWaveActor`

| Line | What it does, and why |
|---|---|
| `SimulateUse()` | `ApplyDamage(UseDamage = 10)`, one `Think()` (ammo, state, think count), and a one-shot timer `UseTimer` of `UseTimerSeconds = 0.1 s` bound to `OnUseTimer`. A member function, not a lambda: `ClearAllTimersForObject` finds a timer by its delegate's object (`TimerManager.cpp:463–488`), which a member binding always reports |
| `ApplyDamage(float)` | Health only; used by `SimulateUse` and by the leaky grunt's `ComponentProperty` defect |
| `ResetGameplayState()` | Health, ammo, state and think count back to the class default object's values. Every wave class shares the brain's defaults (their constructors set only `BeginPlayWorkScale` and `bThinks`, which never change during a life) |
| `OnUseTimer()` → `++UseTimerFires` | Can only run if a release left this life's timer armed. `UseTimerFires` is a plain member on purpose: it is the soak's instrument, and the verifier must not count it as state |
| `ASPWaveActor::OnPoolReleased_Implementation()` | `PrepareForParking()` (stop thinking) then `Brain->ResetGameplayState()`. Moved out of the header because it now does two things. The B3 baseline pool calls only `PrepareForParking` and does **not** reset gameplay state, on purpose: B3 is "a simple pool", and its benchmark never reuses state |

### J3. The soak mode in `SPBenchmarkSubsystem`

| Line | What it does, and why |
|---|---|
| `-SPSoak=N`, `-SPSeedLeak=Kind` | `FRunSettings::SoakAcquires` (0 = a normal wave run) and `SeedLeak` (default `None`) |
| `StartSoak(World)` | Validates the kind through `StaticEnum<ESPSeedLeak>` (an unknown name quits with the invalid-run code), sets `ASPLeakyGrunt::SeededLeak`, sets the pacer's budget to `SoakBudgetMs` = 1,000 ms (correctness, not pacing: every step completes in one frame once keys are warm), turns the verifier on, listens to `OnResetVerified`, and for each of five classes (drone, crate, grunt, boss, leaky grunt) sets a pool cap of `SoakPerClass` = 10 and pre-warms 10. The fresh snapshots are taken at that pre-warm, before any use |
| `TickSoak()` | Waits while anything is pending, then alternates two steps. **Acquire:** if `SoakAcquired` reached N, write the report and finish; else request all 50 actors at grid positions (each `OnSpawned` adds it to `SoakLive` and counts an acquire). **Use:** for each live actor, `SimulateUse` (leaky or measured), remember it as used, and `RequestRelease` it |
| `HandleResetVerified(Actor, Leaks)` | Counts every verified acquire and every leak per "class,kind". A seeded defect counts as **injected** when the actor is a leaky grunt that has been used at least once; as **detected** when that acquire's leaks include the seeded kind. The first 20 leak details are logged at `Display` (a seeded run is meant to find leaks; the report is the verdict) |
| `WriteSoakReport()` | Sums `GetUseTimerFires()` over every `ASPWaveActor` (`TActorRange`, 06 §41) and writes `Saved/SPRuns/<RunTag>_soak.csv`: a `#` header, then `acquired,verified,injected,detected,actors,use_timer_fires` and one row, then `class,kind,leaks` rows |
| `Tick`: `case ERunPhase::Soak: TickSoak(); return;` and the run report written only when `SoakAcquires == 0` | A soak run never writes a wave report |

### J4. `Tools\run_soak.py`

| Line | What it does, and why |
|---|---|
| `KINDS`, `MEASURED_CLASSES`, `LEAKY_CLASS`, `ARGS` | The seven runs (clean + six kinds); the four classes that must stay clean in every run; a small window (640×360), fixed step, no sound, no trace, `-SPExit` |
| `read_report` | Parses the soak CSV (skipping `#` lines): totals line, then the leak rows |
| `verdict(kind, report, target)` | SC5 for one run: at least `target` acquires, **every** acquire verified; 0 use-timer firings; 0 leaks on the measured classes; the clean run 0 leaks anywhere (the false-positive test); a seeded run injected at least once and detected in every injected acquire. Other kinds found on the leaky grunt are reported, not failed (an added component also changes `InstanceComponents`, 06 §42) |
| `main` | Runs each kind as its own game process through `run_and_reap` (timeout, process-tree kill), copies the log and moves the report into `Benchmarks\Raw` as `<batch>_<Kind>_soak.csv`, never overwriting; writes `<batch>_summary.md`; exit 1 if any run failed. Not pinned and not interleaved: it measures correctness, not time |

---

## Part K · Step S9 (Stage A, 2026-12-18): settings, console variables, Blueprint surface

### K1. `Public\SpawnPacerSettings.h`

| Line | What it does, and why |
|---|---|
| `#include "Engine/DeveloperSettings.h"` | The base class (06 §34) |
| `UENUM(BlueprintType) enum class ESpawnPacerSplitMode : uint8 { Whole, Deferred, PerComponent }` | **Moved here** from `SpawnPacerSubsystem.h` (02 §15): the settings need it, and the subsystem header includes the settings header, not the other way round. `BlueprintType` so Blueprint and the settings UI can show it |
| `USTRUCT(BlueprintType) struct FSpawnPacerClassRule` | One class's rule. A struct so a designer edits a list of rules, one row per class |
| `TSoftClassPtr<AActor> Class` | Soft: listing a Blueprint class doesn't load it at engine start (06 §35). The rule applies to the exact class, not subclasses, as the subsystem's maps do |
| `ESpawnPacerSplitMode SplitMode = Whole` | The safe default |
| `int32 PoolCap = 0` with `ClampMin = "0"` | 0 = not pooled. `int32`: a count; the editor won't let it go negative |
| `TArray<FName> VerifierIgnore` | Per-spawn parameters the verifier must not compare (02 §11). `FName`: property names are `FName`s |
| `UCLASS(MinimalAPI, config = Game, defaultconfig, meta = (DisplayName = "Spawn Pacer"))` | Saved to `DefaultGame.ini`, shown as "Spawn Pacer" (06 §34). `MinimalAPI`: other modules may get the class (`GetDefault`, `StaticClass`) without every member exported; nothing outside the plugin calls its functions |
| `UPROPERTY(config, EditAnywhere, Category = "Budget", meta = (ClampMin = "0")) float BudgetMs = 2.f` | The per-frame budget. `float` in settings (the editor's number widget), `double` inside the subsystem. 2 ms: the value the benchmarks use (01 §6.1) |
| `float DeviationMultiplier = 2.f` | K (02 §7); 2 is the Phase 3 choice. The Stage A K sweep found that K barely matters at this workload (0 to 4: all meet SC3, latency 55 to 60 frames), and the default was kept rather than tuned to the benchmark (11 §1) |
| `bool bVerifyReset = false` | Off: the verifier exports every property as text on every acquire |
| `TArray<FSpawnPacerClassRule> ClassRules` | The rules |
| No `.cpp` | Nothing to implement: the reflection code UHT generates is all the class needs |

### K2. `SpawnPacerSubsystem.h` / `.cpp`: settings, cvars, pass-through, Blueprint API, debug line

| Line | What it does, and why |
|---|---|
| `SpawnPacerCore.Build.cs`: `"DeveloperSettings"` in `PublicDependencyModuleNames` | Public, because a public header (`SpawnPacerSettings.h`) derives from `UDeveloperSettings` |
| `static TAutoConsoleVariable<int32> CVarSpawnPacerEnabled(TEXT("sp.Enabled"), 1, …, ECVF_Default)` | 1 = paced, 0 = **pass-through**. `ECVF_Default`, not `ECVF_Cheat`: a cheat variable can't be set from an ini or the command line, which the pass-through benchmark needs (06 §36) |
| `CVarSpawnPacerBudgetMs("sp.BudgetMs", -1.f)` | < 0 = use the subsystem's own budget; ≥ 0 overrides it live |
| `CVarSpawnPacerVerifyReset("sp.Pool.VerifyReset", -1)` | −1 = the subsystem's switch; 0 / 1 force it off / on |
| `CVarSpawnPacerDebug("sp.Debug", 0)` | 1 = one on-screen status line per frame |
| `Initialize` → `ApplySettings()` | Once per world, so a run can't change halfway through (the cvars still can) |
| `ApplySettings()` | `GetDefault<USpawnPacerSettings>()`; `SetBudgetMs`; `CostModel.SetDeviationMultiplier(max(0, K))`; `bVerifyReset`; for each rule `Rule.Class.LoadSynchronous()` (06 §35): unresolved → a warning and the rule is skipped; else `SetClassRule`, `SetClassPoolCap` if > 0, `SetClassVerifierIgnore` if any names. One log line states what was applied, so a run's log shows its configuration |
| `GetBudgetMs()` | The cvar if ≥ 0, else the member. `UFUNCTION(BlueprintPure)` |
| `IsVerifyingReset()` | The cvar if ≥ 0, else the member. Used where the verifier is consulted (the fresh snapshot in `Finished`, the check in `Acquire`) |
| `static IsPacingEnabled()` | `sp.Enabled != 0`. Static: the switch is process-wide |
| `RunFrame`: `PeekHead` / `RunHead` lambdas, then `if (IsPacingEnabled()) LastFrameStats = FSpawnPacerScheduler::RunFrame(...)` | Unchanged policy (02 §2) |
| `else { LastFrameStats = {}; while (Head = PeekHead()) { Measured = RunHead(); CostModel.Observe(*Head, Measured); SpentMs += Measured; ++Jobs; } }` | **Pass-through**: every job that reaches the head runs now, unbudgeted, in request order. The model keeps learning, so switching pacing back on doesn't start cold. Still staged: a Deferred or PerComponent request runs all its stages in the same frame. This is the "SpawnPacer off" comparison of SC7 |
| `if (CVarSpawnPacerDebug.GetValueOnGameThread() > 0) ShowDebugLine();` | After telemetry, outside `WorkMs` |
| `ShowDebugLine()` | "SpawnPacer paced / pass-through: spent / budget ms (predicted), jobs (forced, cold), pending, parked", orange when over the budget, via `AddOnScreenDebugMessage` keyed by the subsystem's unique id (06 §39) |
| `DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSpawnPacerBatchCompletedEvent, int32, BatchId)` and `…_TwoParams(FSpawnPacerActorSpawnedEvent, AActor*, Actor, int32, BatchId)` | The Blueprint events (06 §37). The native `OnBatchComplete` stays for C++ (cheaper; takes lambdas) |
| `UPROPERTY(BlueprintAssignable) OnBatchCompleted; OnActorSpawned;` | Broadcast in `RunFrame` after the native one, and from Blueprint spawn requests' `OnSpawned`. `Deinitialize` clears both |
| `UFUNCTION(BlueprintCallable) CreateBatch, RequestRelease, CancelBatch, SetClassRule, SetClassPoolCap, Prewarm, SetBudgetMs`; `BlueprintPure GetNumParked, GetNumPending, GetBudgetMs` | The Blueprint surface (06 §38). Default arguments (`Priority`, `BatchId = -1`) become the nodes' defaults. `-1` written out instead of `INDEX_NONE` because UHT needs a literal |
| `RequestSpawnFromBlueprint(Class, Transform, Priority, BatchId)` (`DisplayName = "Request Spawn"`) | `RequestSpawn` takes an rvalue `FSpawnPacerSpawnParams` with `TFunction` callbacks, which Blueprint can't express. This wrapper fills the params and sets `OnSpawned = [this, BatchId](AActor& Actor) { OnActorSpawned.Broadcast(&Actor, BatchId); }`. Capturing `this` is safe: the request lives in this subsystem's own queues, which `Deinitialize` empties. Blueprint gets the actor through the event, not a callback |

---

## Part L · Phase 7 tests and Phase 8 tools (Stage A, 2026-12-18)

### L1. Test support: `Tests\SpawnPacerTestWorld.h`, test-type additions

| Line | What it does, and why |
|---|---|
| `SpawnPacerTestWorld.h` | `FTestPacerWorld`, `FBatchLog`, `ModeName`, `CountRegistered`, and (moved from the pool tests) `SpawnPooled`, `ReleaseAll`, `FCountingLatentAction`, in namespace `SpawnPacerSubsystemTests`. Extracted from `SpawnPacerSubsystemTests.cpp` so the three new test files share them instead of copying. `inline` because the header is included by several `.cpp` files (one definition rule) |
| `ASpawnPacerTestPoolActor`: `UPROPERTY() FSpawnPacerTestUsedEvent OnUsed; UFUNCTION() void HandleUsed() {}` | A dynamic delegate the verifier test can leave bound |
| `ASpawnPacerTestPoolActor`: `static constexpr double RootScale = 0.5`, set on the root in the constructor | A class-level scale, as the demo enemies have, so the placement test can see whether a reuse keeps it |
| `SpawnPacer.Pool.ReusedActorIsPlacedAsAFreshSpawn` (in `SpawnPacerSubsystemTests.cpp`) | A request rotated 45° and scaled 2: the fresh actor's root scale is 2 × 0.5 = 1; after release and a second identical request, the **same** actor is back with the same location, rotation and scale |
| `USpawnPacerTestListener : UObject` with `UFUNCTION() HandleBatchCompleted(int32)` and `HandleActorSpawned(AActor*, int32)` | Stands in for a Blueprint graph: bound by function name, it records what the subsystem's Blueprint events deliver |

### L2. `Tests\SpawnPacerVerifierTests.cpp` and `Tests\SpawnPacerSurfaceTests.cpp`

| Test | What it proves |
|---|---|
| `SpawnPacer.Verifier.FindsEveryLeakKind` | On a spawned pool test actor (verifier called directly, so each kind is isolated from the pool): fresh against itself 0 leaks; a move 0 leaks (transform ignored); then each change in turn is found as its kind and undone: `Uses` → ActorProperty; `Ticker->ComponentTags` → ComponentProperty; a registered instance component → ComponentSet (also `InstanceComponents` → ActorProperty); an attached actor → Attachment (also the root's `AttachChildren` → ComponentProperty); `OnUsed` bound → Delegate; the ticker's tick off → Tick. After every undo: **0 leaks** (no false positive). Last, a latent action → LatentAction (not undone: its removal is queued, 06 §31). Every leak found is logged with its fresh and current text |
| `SpawnPacer.Verifier.IgnoresTheClassRuleNames` | With `Uses` as a per-spawn name: changing it is not a leak; a component property still is (exactly one) |
| `SpawnPacer.Verifier.SnapshotsGoWithTheirActors` | Phase 9 review: cap 1, verifier on, 2 pooled actors → 2 snapshots; release both → 1 parked, 1 destroyed (pool full) → **1** snapshot (2 before the fix); destroy the parked one behind the pool's back and request one more → the sweep drops its snapshot and the new actor adds its own → **1** |
| `SpawnPacer.Settings.RoundTripThroughIni` | A transient settings object with non-default values and one class rule is saved to `Saved/SpawnPacerTests/SettingsRoundTrip.ini` (`SaveConfig(CPF_Config, File, GConfig, false)`: not copied to the defaults), the file is read back as text (logged, section name checked), and a second object loaded from it (`LoadConfig`, 06 §40) has every value, including the rule's soft class, enum, cap and name list. The file is deleted at the end (`ON_SCOPE_EXIT`) |
| `SpawnPacer.Settings.ReachTheSubsystem` | The **mutable** settings default is changed (and restored by `ON_SCOPE_EXIT`): budget 4, K 3, verify on, PerComponent for the parts actor, pool cap 3 for the pool actor, and a rule for a class that doesn't exist. A new world's subsystem then reports budget 4 and K 3, is verifying, clamps a pre-warm of 10 to 3; and at budget 0 a parts actor is not finished after one job (split), but finishes later. The missing class logs the engine's "Failed to find object" and our "can't be found" warnings, both declared expected (06 §44) |
| `SpawnPacer.Settings.ConsoleVariablesWorkLive` | `FScopedCVar` sets a variable with `ECVF_SetByCode` and restores it. `sp.BudgetMs 7` → 7, `-1` → the subsystem's 2. With a warm class at budget 0: paced = 1 job in a frame; `sp.Enabled 0` → the other 19 in the next frame, nothing pending. `sp.Pool.VerifyReset` 1 / 0 / −1 overrides both ways and gives the switch back. `sp.Debug 1` → frames still run |
| `SpawnPacer.Blueprint.ApiWorksThroughReflection` | The listener is bound to both events by name (`FScriptDelegate::BindUFunction`). `CreateBatch`, `RequestSpawnFromBlueprint` (×3) and `GetNumPending` are found by name, checked for `FUNC_BlueprintCallable` / `FUNC_BlueprintPure`, and called with `ProcessEvent` on a `FStructOnScope` frame (06 §38): the batch id comes back, each request is accepted, 3 are pending; after draining, `OnActorSpawned` fired once per actor with the batch id, and `OnBatchCompleted` once. This is the Blueprint VM's call path; a Blueprint asset in PIE was not used (no asset, and PIE needs the editor UI; 09) |
| `Param<T>(Frame, Name)` | A parameter of the frame as its declared native type; `check`s the property exists and has that size, so a renamed parameter fails loudly |

### L3. `Tests\SpawnPacerEdgeCaseTests.cpp` (03, Phase 7)

| Test | What it proves |
|---|---|
| `SpawnPacer.EdgeCases.EmptyBatchAndSingleRequest` | An empty batch completes at the next SpawnPacer frame (once); a one-request batch spawns and completes in the first frame; neither completes twice |
| `SpawnPacer.EdgeCases.TinyBudgetStillProgresses` | 30 per-component parts actors at a 0.1 ms budget: all spawn, **no frame without a job**, and over-budget first jobs are counted as forced (09: 35 frames, 11 forced jobs) |
| `SpawnPacer.EdgeCases.AllColdClasses` | Three never-seen classes at a 100 ms budget: one job per frame, each cold, for three frames; once measured, the same three in one frame |
| `SpawnPacer.EdgeCases.ExhaustedPoolFallsBackToSpawning` | Cap 2, pre-warmed; 5 requests: 2 reused (acquired once), 3 new (never parked), pool empty |
| `SpawnPacer.EdgeCases.WorldEndsWithParkedAndHalfSpawned` | 4 parked actors and a half-spawned per-component actor when the world ends; after `CollectGarbage`, `TWeakObjectPtr::Get(true)` is null for all 5: nothing of that world stays in memory |

### L4. Director and tools for Phase 8

| Line | What it does, and why |
|---|---|
| Director: `-SPDeviationK=K` | For pacer configs, `GetCostModel().SetDeviationMultiplier(K)` before the run (the K sweep); recorded as `SPDeviationK` metadata |
| Director: `TimedRequest(TFunctionRef<void()>)` | Times the call that makes a wave's (or a despawn's) requests and publishes it as `SPBench/RequestMs` on that frame: the cost SpawnPacer adds **outside** its budget (queuing 500 requests), part of SC7 |
| Director: `CSV_METADATA("SPPacing", "on" / "pass-through" / "n/a")` | Which mode a capture measured; the pass-through config sets `sp.Enabled 0` with `-ini:Engine:[ConsoleVariables]:sp.Enabled=0` (06 §36), and the metadata proves it took effect |
| `run_bench.py` new configs | Budget sweep `B2_1ms`, `B2_4ms`, `SPS4ms`, `SPP1ms`, `SPP4ms` (`SPS1ms` existed); K sweep `SPSK0`, `SPSK1`, `SPSK4`; overhead `SPS1000ms` and pass-through `SPSOff`. All pacer configs are in `PACER_CONFIGS`, so their work column is `SpawnPacer/WorkMs` |
| `run_bench.py --realtime` | Drops `-deterministic -FPS=60`: the uncapped real-time confirmation run of SC1. The manifest records `realtime`, and the windows become times (below) |
| `run_bench.py --insights` | Replaces `-traceautostart=0` with `-trace=cpu,frame,bookmark -tracefile=Raw/<run>.utrace -statnamedevents` (as UE5-UpdateBudget): a drill-down, never a headline number |
| `csv_stats.py` `frames_for_seconds`, `analyse(..., realtime)` | In a real-time run a window is a time: per start, as many frames as it takes for FrameTime (one row late) to add up to the window's seconds. `window_rows` accepts one length per start. Self-test extended with two hand-worked cases |
| `csv_stats.py` `DEFAULT_COLUMNS` | Adds `SpawnPacer/Jobs`, `SPBench/RequestMs`, `PhysicalUsedMB`, `LLM/TrackedTotal` (absent columns are skipped; the name was read from the first `-LLM` capture: the engine publishes LLM's "Tracked Total" stat as that column, `LLM.cpp:1190`) |
| `Tools\sc_report.py` | Per batch, from the raw CSVs: per wave latency, spawn work and utilisation (spent ÷ frames × budget, 01 §6.2), request cost; SC3's share of SpawnPacer work frames within 1.10 × budget, forced frames; SC7's bookkeeping per job = (`WorkMs` − Σ stage ms) ÷ `Jobs` in µs; memory per wave (PRE window and the live span); and the **worst frame of each wave's spawn span** (request to completion, `FrameTime` read one row late), because at 2,000 and 5,000 actors a paced wave outlasts the fixed 4 s W window. On the 500-actor main batch it equals the W max exactly (a check of the row lag). Median across runs [min–max] like every summary. Writes `Summaries\<batch>_sc.md` |
| `sc_report.py`: `long_runs`, the "Drift across a long run" table | Only for runs of more than 12 waves (the stability batch). The run's waves are cut into four parts in order (the first 10, the rest of the first third, the middle third, the last third: `r["waves"][slice(first, last)]`), and for each part it gives latency, the longest wave, spawn work per wave, the worst spawn-span frame, the **idle frame time** and SpawnPacer's work frames with those over 1.10 × budget. A start-up ramp shows in the first rows, a drift as a difference between the last two; the memory table below lists waves 1–3, every 25th and the last for the same reason. Added on 2026-12-21; nothing changes for 3-wave batches |
| `analyse_run`: `wave["pre_frame_ms"]`, `wave["work_frames"]`, `wave["over_frames"]` | Per wave, for that table. `pre_frame_ms`: the median `FrameTime` of the second before the wave's request, read one row late like every frame time (01b B-7); it is the cost of a frame in which SpawnPacer does nothing, so it separates "the machine got slower" from "SpawnPacer got slower". `work_frames` / `over_frames`: SpawnPacer's work frames from this wave's request to the next one's (its spawn and its despawn), and those over 1.10 × budget, with the same thresholds as the whole-run SC3 count |

---

## Part M · Phase 8–10 tools (Stage A, 2026-12-18)

### M1. `Tools\insights_export.py`: the Insights drill-down

Copied from UE5-UpdateBudget's tool of the same name; only the batch lookup (inline `resolve_batch`) and the grouping (by configuration instead of agent count) differ.

| Line | What it does, and why |
|---|---|
| `INSIGHTS = …\UnrealInsights.exe`, `FRAME_TIMER = "FEngineLoop::Tick"` | The launcher engine's Insights, run headless; one game-thread frame is one `FEngineLoop::Tick` |
| `export(trace, out_csv)` | Runs Insights with `-OpenTraceFile=… -unattended -autoquit -noui -nullrhi -ExecOnAnalysisCompleteCmd="TimingInsights.ExportTimerStatistics <csv> -threads=GameThread -sortby=totalinclusivetime -sortorder=descending"`, the arguments Epic's own UAT script uses (`ExportTimerStatisticsFromUtrace.cs:39`) |
| The temporary folder | The export file name sits inside a quoted command where a space ends it (`TimingProfilerManager.cpp:919`), and this project's path has a space; so it exports to a temp folder without one, checks that, and moves the file |
| `read_timers`, then per configuration | Exclusive and inclusive time per frame and calls per frame for the top 25 timers by exclusive time, median across runs, into `<batch>_insights.md` |
| `SPAWN_TIMERS`, `per_run`, the table "The engine's spawn, destroy and purge timers, per whole run" | Added on 2026-12-21. For eleven engine scopes (`SpawnActor`, `ConstructObject`, `STAT_AActor_RegisterAllComponents`, `RegisterComponent`, `UActorComponent::CreatePhysicsState`, `AddPrimitive (GT)`, `PostActorConstruction`, `Actor BeginPlay`, `Destroy Actor`, `UnregisterComponent`, `IncrementalPurgeGarbage`; the names are the ones the export gives), the **total inclusive ms of a whole run** and the calls per run, median over the traced runs, one column per configuration. Why a second table: per frame, a wave's spawn scopes are a few hundredths of a millisecond among the steady work of 500 live actors and never reach the top 25; per run, the same scopes with the same call counts can be compared between a burst, a spread and a pool. Inclusive timers contain each other, so the table's note says to compare along a row |
| The docstring's warning | The trace covers start-up and warm-up too, and named events cost time: these numbers show **where** time goes, relative to each other; they are never headline results |

### M2. `Tools\make_charts.py`: the README charts

| Line | What it does, and why |
|---|---|
| `matplotlib.use("Agg")` | Renders to files without a window (it runs unattended) |
| `GREY, BLUE, ORANGE` | Baselines grey; SpawnPacer's spawn path blue and pool path orange: the first two slots of a validated colour-blind-safe palette. Orange is under 3:1 contrast on white, so every bar carries its value as a label (the palette check's rule) |
| `runs(batch)` | Reads the batch manifest: measured runs (not priming) with exit 0 and windows. Every plotted value is a statistic computed from the raw CSV (by `run_bench.py` / `csv_stats.py`, or `sc_report.analyse_run` for `span_max`); nothing is typed in |
| `w_max`, `span_max`, `over_share`, `latency` | W-window max frame time; the worst frame of a run's wave spawn spans (for the scaling chart, where large waves outlast W); the share of W spawn-work frames over 1.1 × budget (`active_work` of the config's own work column); the median wave latency of a run |
| `spread(values)` | Median and the distances to min and max: bars and points are the median across runs, error bars the [min–max] range, as in every summary table |
| `main_matrix` | Three panels (one measure each, never two y-axes): W max with the 33.3 ms line, budget overruns, latency. A footnote says B0 and B3 have no budget and that a median of 0.0 can hide single frames |
| `budget_sweep` | B2, SPS, SPP at 1 / 2 / 4 ms; the 2 ms points come from the main batch, named in the footnote |
| `scaling` | Max frame time (log y: B0 grows to hundreds of ms while the paced configs stay near 6–10 ms) and latency (linear y from 0: B0's and SPP's latencies are 0 or close to it, which a log axis couldn't show) against wave size on a log x axis |
| `main()` | `--main`, `--budget`, `--sizes 100=…,500=…` (a batch or `latest:<label>`); writes `Media\main_matrix.png`, `budget_sweep.png`, `wave_size_scaling.png` |


---

## Part N · The Showcase director (game module, media only, 2026-12-21)

### N1. `SPShowcaseDirector.h` / `.cpp`: waves of dressed benchmark actors in the Showcase map

The Showcase map (Part S) is a dressed scene for screenshots and videos: a cove at sunset with ships, a pier and a beach. This actor brings **the benchmark's own actor classes** (`ASPCrate`, `ASPGrunt`, `ASPBoss`, unchanged, with their brain, timers and `BeginPlay` work) onto that beach **through `USpawnPacerSubsystem`**, with cargo props on their mesh components instead of cubes. Nothing in the benchmark path places or references it: the bench world has no authored map, and `USPBenchmarkSubsystem` runs only with `-SPConfig=`.

**The header**

| Line(s) | What, why, and what breaks if it changes |
|---|---|
| `UENUM(BlueprintType) enum class ESPShowcaseMode : uint8 { Burst, Paced, Pooled }` | The three ways a wave can enter. `Burst` is `sp.Enabled 0` (pass-through: every job runs in the frame it is requested, the "before"); `Paced` is the spawn path under the budget; `Pooled` adds the pool. **Every mode goes through the same subsystem**, so the three are compared like for like, the way the overhead batch compared pass-through with B0 (README SC7: 1.00 × B0's work). `UENUM` so the property shows as a drop-down and can be set by name from the scene script; `uint8` is what `BlueprintType` enums must be |
| `USTRUCT(BlueprintType) struct FSPShowcasePart { Mesh, Transform, Materials }` | One mesh component's prop: which static mesh, where it sits relative to the actor, and an optional material per slot. `BlueprintType` (with `BlueprintReadWrite` members) is what lets the editor Python script build the struct (`unreal.SPShowcasePart()`): Python sees the same reflected types Blueprint does |
| `TObjectPtr<UStaticMesh> Mesh;`, `TArray<TObjectPtr<UMaterialInterface>> Materials;` | **Hard references, on purpose:** cooking the map then cooks every prop and material with it. A soft reference would need its own load and would not be cooked unless listed. `TObjectPtr` is the UE5 member pointer type for `UPROPERTY`s |
| `USTRUCT(BlueprintType) struct FSPShowcaseLook { ActorClass, Parts, Radius = 80, Weight = 1 }` | One way to dress one benchmark class. `Parts[0]` dresses the root mesh, the rest dress the child meshes in name order. `Radius` (cm) is the ground room the dressed actor needs; `Weight` is how often the look is chosen. The member is called `ActorClass`, not `Class`: `class` is a Python keyword, and the scene script sets this property by name |
| `TSubclassOf<ASPWaveActor> ActorClass;` | Only the benchmark's actor family can be chosen. The editor's class picker and the Python setter both refuse anything else |
| `meta = (ClampMin = "1")` on `Radius`, `"0"` on `Weight` and the counts | The editor refuses values the layout can't use (a zero radius would let two actors share a place) |
| `UCLASS() class ASPShowcaseDirector : public AActor` | **A placed actor, not a subsystem.** The area, the looks and the timing belong to one hand-dressed map and are saved with it. A world subsystem would exist in every world, the bench world included, and would need its own rule for "not here". No `Blueprintable`: nothing derives from it |
| `struct FSpot { FTransform Transform; int32 Look; }` (private, plain) | One place of the layout. Not a `USTRUCT`: nothing reflects, saves or collects it |
| `UPROPERTY(EditAnywhere, Category = "Showcase") TArray<FSPShowcaseLook> Looks;` | `EditAnywhere`: set per placed instance (the scene script writes it) and visible in the Details panel. Not `BlueprintReadWrite`: no Blueprint reads the director |
| `int32 WaveSize = 400;` | Actors per wave. **400, not the benchmark's 500:** a dressed actor needs 0.9 to 2.5 m of sand, and 400 of them fill the beach between the cliffs; the status line and every caption say which number is on screen. `int32` like every count in this project |
| `FVector2D AreaHalfSize`, `TArray<FVector> KeepOuts`, `FVector2D LandingPoint`, `int32 Seed` | The rectangle the wave may use (in the actor's **local** XY, so a tilted director puts the wave on the sloping beach), circles to keep free (x, y, radius: the pier's foot), the point the wave spreads out from, and the layout seed (same seed, same places and looks in every render, so a re-render matches the last one) |
| `StartMode`, `WavesPerMode = 0`, `WarmupWaves = 0` | The mode plan. `WavesPerMode 0` keeps `StartMode` for ever (stills and single shots); N > 0 runs N waves as Burst, N as Paced, then Pooled (the gameplay recording). `WarmupWaves` are extra Burst waves in front |
| `FirstWaveSeconds = 2`, `CycleSeconds = 10`, `LifeSeconds = 6`, `bHold`, `PopSeconds = 0.3` | The timeline in world seconds, and the short grow-in of a new actor. `bHold` keeps one wave on the beach for stills. All of them can be overridden on the command line (below) |
| `UPROPERTY(Transient) TObjectPtr<USpawnPacerSubsystem> Pacer;` | The subsystem, looked up once in `BeginPlay`. `UPROPERTY` so the reference is visible to the garbage collector; `Transient` keeps it out of the saved map |
| `TArray<TWeakObjectPtr<AActor>> Live;` | The current wave's actors. **Weak**, not `TObjectPtr`: the director doesn't own them, SpawnPacer and the world do. A weak pointer turns null when an actor is destroyed, so a release request is never sent for a dead actor (06 §25) |
| `TArray<TPair<TWeakObjectPtr<AActor>, double>> Growing;` | Actors still growing to full size, with the world time they arrived |
| `bEntering`, `bEntryTail`, `EntryStartSeconds`, `EntryMs`, `EntryWorstFrameMs`, `EntryFrames` | Numbers of the wave that is entering, for the log and the on-screen line only: real time in a real-time run, the fixed step under Movie Render Queue (see `Tick` below). They are **never reported as results** |
| `int32 EnabledAtStart = INDEX_NONE;` | The value `sp.Enabled` had before this actor changed it. A console variable belongs to the **process**, not to the world: without this, an editor session that played the Showcase map in Burst would leave pacing off for whatever runs next. `INDEX_NONE` means "never changed" (not a game world, or an empty layout), so `EndPlay` then leaves the cvar alone. Plain `int32`, no `UPROPERTY`: it is not an object reference and nothing edits or saves it |
| `FDelegateHandle BatchCompleteHandle;` | Identifies this actor's binding to `OnBatchComplete`, so `EndPlay` can remove exactly that binding |

**The source**

| Line(s) | What, why, and what breaks if it changes |
|---|---|
| `DEFINE_LOG_CATEGORY_STATIC(LogSPShowcase, Log, All);` | A log category private to this file. The capture script filters on the lines it writes |
| `namespace SPShowcase { constexpr int32 AttemptsPerActor = 30; constexpr double PopStartScale = 0.35; ModeName(...) }` | File-local constants and one helper, in a namespace so they can't clash with another file in a unity build. 30 tries per wanted point is the usual stopping rule of dart throwing |
| `PrimaryActorTick.bCanEverTick = true;` | The director ticks: its timeline compares the world time each frame, and new actors grow for 0.3 s. Both are a few comparisons per frame. A timer was not used because the entry measurement must see **every** frame while a wave enters |
| `RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));` | Gives the actor a transform. The scene script pitches it by −3° so the layout lies on the sloping sand |
| `BeginPlay`: `FParse::Value(FCommandLine::Get(), TEXT("SPShowcaseMode="), ModeText)` … `FParse::Param(CommandLine, TEXT("SPShowcaseHold"))` | Optional command-line overrides, the pattern the benchmark director uses for `-SPConfig=` and its other switches. `FParse::Value` leaves the variable unchanged when the switch is absent, so the map's saved values are the defaults. `FParse::Param` is for a switch without a value |
| `Pacer = GetWorld()->GetSubsystem<USpawnPacerSubsystem>(); if (!Pacer) { SetActorTickEnabled(false); return; }` | A world subsystem exists only in game worlds (and PIE). In any other world the director does nothing, and its tick is switched off so it doesn't cost an early-out every frame |
| `if (Spots.IsEmpty()) { SetActorTickEnabled(false); return; }` after the layout's log line | Nothing to bring in (no usable look, or no room): no tick, no class rules, no delegate binding, and `sp.Enabled` is not touched. The log line above it still says "0 of N places", so the reason is visible |
| `Pacer->SetClassRule(ASPGrunt::StaticClass(), ESpawnPacerSplitMode::Deferred);`, `… ASPBoss … PerComponent` | The benchmark's own split rules for SPS (05 F and G): a grunt's `BeginPlay` work may land in a later frame than its registration; a boss's 23 child parts register one per job. With `Whole` a boss would be one large job: the heaviest single item of the wave |
| `BatchCompleteHandle = Pacer->OnBatchComplete.AddUObject(this, &ASPShowcaseDirector::HandleBatchComplete);` | The native multicast delegate (06 §24). `AddUObject` holds the director weakly, and `EndPlay` removes the binding with the handle |
| `if (const IConsoleVariable* Enabled = …FindConsoleVariable(TEXT("sp.Enabled"))) EnabledAtStart = Enabled->GetInt();` | Remembers the cvar's value just before the first `ApplyMode` changes it. `const`: only read here |
| `EndPlay`: `Pacer->OnBatchComplete.Remove(BatchCompleteHandle); Pacer->CancelBatch(WaveBatch);` | Unbinds, then cancels whatever of the current wave has not arrived. If the director is destroyed while its world goes on, those spawns would still arrive, **undressed** (the dressing is done by the director's callback) and with nobody left to release them. `CancelBatch` only sets a flag on open requests and ignores `INDEX_NONE` and finished batches, so it is safe at world teardown too. Actors already on the beach are not released: at the end of a world they go with it |
| `EndPlay`: `if (EnabledAtStart != INDEX_NONE) Enabled->Set(EnabledAtStart, ECVF_SetByCode);` | Puts `sp.Enabled` back. Same priority as the director's own writes, so it lands. **Limit:** if someone typed `sp.Enabled` in the console during the run, that value has a higher priority and stays (the engine refuses the lower-priority write), which is the right outcome: a person's choice wins |
| `BuildLayout`: the `TotalWeight` loop and the early `return` | A look without a class or without parts has weight 0. With nothing usable the layout stays empty, and `BeginPlay` then switches the tick off |
| `FRandomStream Random(Seed);` | A seeded generator: the same layout every run. `FMath::Rand` would differ per run |
| `MaxAttempts = WaveSize * AttemptsPerActor`, and **every** attempt is used | Dart throwing: random candidates, rejected if too close. The loop does not stop at `WaveSize` points: it fills the whole rectangle, and the nearest `WaveSize` are kept afterwards. Stopping early gave a thin, even scatter over the whole rectangle; filling first gives a dense fan round the landing point |
| The look is picked **before** the place (`Pick = FRand() * TotalWeight`, then the weighted walk) | A look's radius decides what "too close" means for this candidate, so it has to be known first |
| `for (const FVector& KeepOut : KeepOuts)` with `DistSquared < Square(KeepOut.Z + Candidate.Radius)` | Keep-out circles: `Z` holds the radius. Squared distances: no square root per test |
| `for (… bFree && Index < Points.Num() …) bFree = DistSquared(…) >= Square(Points[Index].Radius + Candidate.Radius);` | Two actors are at least the sum of their radii apart. **A plain loop over the points so far, no grid:** 12,000 candidates, each tested against the points placed so far (several hundred), is a few million distance tests, once per run. A grid would be more code for nothing that shows |
| `Points.Sort(… DistSquared(A.Position, LandingPoint) < …); Points.SetNum(Min(Num, WaveSize));` | **Request order = arrival order.** SpawnPacer keeps requests in order (02 §6), so a paced wave visibly spreads out from the landing point. `-SPShowcaseCount=150` therefore gives the nearest 150: the "wave front" stills |
| `ClassRoot = Looks[…].ActorClass.GetDefaultObject()->GetRootComponent(); ClassScale = ClassRoot->GetRelativeScale3D();` and `FVector::OneVector / ClassScale` as the request's scale | A spawn **multiplies** the request's scale with the class's own root scale (`Actor.cpp:4312-4321`), and the pool places a reused actor the same way (the placement bug the soak found, 09). The benchmark classes scale their root (a crate 0.5, a boss (1, 1, 2)) for the cubes; the props are modelled at full size, so the request asks for the inverse and the actor ends at scale 1 |
| `const FTransform Local(FRotator(0, FRandRange(0, 360), 0), FVector(Point.Position, 0), …); Spots.Add({ Local * Area, … });` | Local place and a random yaw, moved into the world by the director's transform (`A * B` applies A first) |
| `ModeOfCycle`: `Step = Max(0, Cycle - WarmupWaves) / WavesPerMode` | Integer division picks the mode: step 0 Burst (the warm-up waves too), 1 Paced, 2 and more Pooled. **The modes never wrap round to Burst:** once actors are parked, an acquire is served from the pool whatever the cap says, so a later "Burst" wave would not be a burst of spawns |
| `ApplyMode`: `Enabled->Set(Mode == Burst ? 0 : 1, ECVF_SetByCode)` | The same switch the benchmark's overhead configuration uses. `SetByCode` outranks an `-ini` value the run started with (06 §36); a console command would still win over it |
| `ApplyMode`, the Pooled branch: `SetClassPoolCap(Class, Count)` per class, `Prewarm` only `if (Live.IsEmpty())`, `bPoolsSetUp` | Room for each class's share of the wave. When the wave on the beach will be parked anyway (the recording switches to Pooled just before a release), a prewarm would spawn a second set of actors for nothing. Once only: the caps don't change |
| `Tick`, the block under `if (bEntering \|\| bEntryTail)` | **The application's frame delta, not the world's:** a hitch is a long real frame, and the world's delta is clamped and scaled. In a real-time run (the packaged capture) `FApp::GetDeltaTime()` is the real frame length. **With a fixed time step it is the fixed step** (`UEngine::UpdateTimeAndHandleMaxTickRate` takes that branch for `-benchmark` and for `FApp::UseFixedTimeStep()`, which Movie Render Queue turns on), so under Movie Render Queue the "worst frame" is just the step and means nothing; only the real-time capture shows it. `FApp::GetDeltaTime()` in this frame is the length of the frame **before** it, so the frame a wave completed in is seen one tick later: `bEntryTail` keeps the measurement open for that one tick. Without it a burst's long frame, which is also its only frame, would be missed |
| `InCycle = Now - (FirstWaveSeconds + Cycle * CycleSeconds)` and the three branches | The timeline: request at the cycle's start; release `LifeSeconds` later (never with `bHold`); the next cycle when `CycleSeconds` have passed **and** the release batch has completed (`ReleaseBatch == INDEX_NONE`), so two waves never overlap even if a release is slow |
| The `Growing` loop: `SetActorScale3D(InterpEaseOut(PopStartScale, 1, Alpha, 2))`, backwards with `RemoveAtSwap` | A new actor grows from 35 % to full size in `PopSeconds`. Presentation only: it makes each arrival readable on camera. Iterating backwards lets `RemoveAtSwap` (O(1), order not kept) remove the current entry safely |
| `RequestWave`: `if (ModeOfCycle(Cycle) != Mode) ApplyMode(…)` | The mode changes just before the first request of a wave, on an empty beach |
| `WaveBatch = Pacer->CreateBatch();` and `Params.BatchId = WaveBatch;` | One batch per wave: `OnBatchComplete` then says when the whole wave is in |
| `Params.CollisionHandling = AlwaysSpawn;` | As the benchmark: the actors have no collision worth testing, and a spawn that is adjusted or refused would change the layout |
| `Params.Initialize = [WeakThis, LookIndex](AActor& Actor) { … Self->Dress(Actor, Self->Looks[LookIndex]); };` | **Where the props are put on.** `Initialize` runs before `BeginPlay` on a fresh spawn and after `OnPoolAcquired` on a reuse (05 H), so a dressed actor is never seen with the wrong mesh. The lambda captures a **weak** pointer to the director and an index, not `this` and not a reference: the request can outlive the director (level change), and the `Looks` array could be reallocated |
| `Params.OnSpawned = [WeakThis](AActor& Actor) { Self->Live.Add(&Actor); … Growing.Emplace(&Actor, Now); };` | Called when the actor has begun play: it joins the wave's list and starts growing |
| `Pacer->RequestSpawn(MoveTemp(Params));` | The parameter block holds two `TFunction`s; moving it avoids copying them |
| `RequestRelease`: `if (ModeOfCycle(Cycle + 1) == Pooled && Mode != Burst) ApplyMode(Pooled);` | The **next** wave's mode decides what this release does: before the first Pooled wave, the wave on the beach is parked instead of destroyed, so the pool is filled by reuse and not by a second round of spawns. Not from Burst: with `sp.Enabled 0` a release runs at once anyway |
| `Pacer->CancelBatch(WaveBatch);` | What hasn't arrived yet never will (a release during a slow entry) |
| `Pacer->RequestRelease(Actor.Get(), Normal, ReleaseBatch);` | One release per live actor, in one batch. `RequestRelease` refuses a null or already released actor, so a dead weak pointer needs no check here |
| `HandleBatchComplete`: the wave branch | Ends the entry measurement (`bEntryTail = true`, `EntryMs` from `FPlatformTime::Seconds`) |
| `HandleBatchComplete`: the release branch, `GEngine->ForceGarbageCollection(true);` | One full collection once the wave has left, as the benchmark director forces one per cycle (05 B): the destroyed actors are freed at a known moment on an empty beach, not whenever the engine's own timer fires (possibly while the next wave enters). `ForceGarbageCollection` only **asks** (it sets `TimeSinceLastPendingKillPurge` past the interval and `bFullPurgeTriggered`, `UnrealEngine.cpp:2136-2139`): the collection runs at the engine's next collection point, outside this delegate call |
| `Dress`: `TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);` then `Meshes.Sort(…)` root first, then `GetFName().LexicalLess` | The actor's mesh components in a **defined** order: the root, then `Part00`, `Part01`, … (the names `ASPWaveActor::BuildBody` gives them). The engine's component order is not promised, and a look's parts must land on the same components every time. `LexicalLess` compares the text; the default `FName` comparison is by index and is not alphabetical |
| `if (!Look.Parts.IsValidIndex(Index)) { Mesh->SetStaticMesh(nullptr); continue; }` | A class with more mesh components than the look has parts shows nothing on the extra ones (they still exist and still register: the spawn cost is the benchmark class's own) |
| `Mesh->SetStaticMesh(Part.Mesh); Mesh->EmptyOverrideMaterials();` then `SetMaterial(Slot, …)` per non-null entry | `EmptyOverrideMaterials` first: a reused actor may have worn another look whose overrides would otherwise stay on |
| `Mesh->SetCastShadow(true);` | The benchmark's cubes cast no shadow (render cost outside the measurement); the cargo should |
| `if (Index > 0) Mesh->SetRelativeTransform(Part.Transform);` | The root sits at the spawn point; only the children are moved |
| `ShowStatusLine`: `static const IConsoleVariable* Debug = …FindConsoleVariable(TEXT("sp.Debug"));`, `AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.f, FColor::White, Line)` | One line under SpawnPacer's own `sp.Debug` line: wave, mode, actors, and the last wave's entry frames and worst frame. The cvar is looked up once (`static`). Keyed by the actor's id so the line is replaced, not stacked (06 §39). Illustrative numbers, labelled as such in every video |

**Weaknesses.**
- The layout runs on the game thread in `BeginPlay` (a few million distance tests for 400 actors, once). Fine for one showcase map, not for a streamed world.
- `Dress` depends on the benchmark classes' component names sorting in creation order; a class that named its parts differently would be dressed in a different order.
- The entry numbers on the status line include the renderer's reaction to 400 new shadow casters. They show the hitch; they are not a measurement of SpawnPacer.
- The grow-in changes each new actor's scale for 0.3 s, which is extra transform work the benchmark doesn't have.
- **The mode label changes one release early.** When the last Paced wave is released, `RequestRelease` switches to Pooled first (so the wave is parked, 05 above), and that wave's "release requested" and "left" log lines and the status line already say Pooled. Correct for what the release does, misleading as a label for the wave.
- **No automated test covers the director.** The 40 tests are plugin tests. The director's evidence is the packaged probe run and the capture logs (09). It is media-only code that no bench run loads, but a regression in it would be found by eye, not by a test.
- Reviewed again on 2026-12-21 after the media commit (build and 40 tests re-run, 09). Fixed then: `sp.Enabled` was left changed after `EndPlay`, a wave still arriving was not cancelled on `EndPlay`, an idle director kept ticking, and the comment on the frame delta said "real time" without the fixed-step caveat.

---

## Part S · The Showcase media pipeline (`Tools\fetch_assets.py`, `Tools\annotate.py`, `Tools\fiverr_kit.py`, `Tools\showcase\*`; Stage B, 2026-12-21)

**Media only.** Nothing here produces or changes a result: the plugin, the bench world, the bench configs and the bench package (`Build\`) are untouched, and every number in the media is copied from a bench batch. The pipeline exists so the screenshots and videos can be rebuilt from git: the art is downloaded and checked against pinned hashes, and the map, materials, cameras and presets are written by scripts. The generated content (`Content\Showcase\`), the art (`ArtSource\`) and the Showcase package (`Build_Showcase\`) are git-ignored.

`fetch_assets.py` → `make_water_normal.py` → `ue_import_assets.py` → `ue_build_scene.py` → `ue_build_sequences.py` → `run_mrq.py` / `render_shots.py` → `package_showcase.bat` → `capture_gameplay.py` → `make_videos.py` (`cards`, `retime`, `gameplay`, `cinematic`) → `make_stills.py` → `make_architecture.py` → `fiverr_kit.py`

**Decisions recorded here** (the "why" of the scene):
- **Theme: "Smugglers' Cove".** A beach between two headlands at sunset, two ships at anchor, a pier, and cargo coming ashore. SpawnPacer is about *content entry*, so the picture is content entering: every stack of crates, barrels and lanterns on the sand is one wave actor that arrived through the subsystem. A different place and a different light from UE5-UpdateBudget's blue-hour lake.
- **The benchmark's classes, dressed.** `ASPCrate` (3 mesh components), `ASPGrunt` (6) and `ASPBoss` (24) are spawned unchanged, with their brain, timers and `BeginPlay` work; the director (Part N) only puts props on their mesh components. A boss is a cargo stack of exactly 24 props, so its per-component split is visible: the stack builds up from the ground one part per job.
- **No drones, no characters.** The benchmark's drones circle in phase, which reads as a glitch on camera. Mannequins would add skeletal animation, a cost this project doesn't pace, and the scene would show two systems at once.
- **400 actors per wave, not the benchmark's 500.** That is what the beach holds without cargo standing in the water. Every caption that carries a bench number says the number is from the bench map.
- **The "before" is the same subsystem with pacing off** (`sp.Enabled 0`), not the baseline spawner: the benchmark showed pass-through does 1.00 × B0's work (README SC7), and one code path keeps the dressing identical in all three modes.
- **The bench path is not touched.** Lumen is turned on by the Showcase map's own post-process volume; mesh distance fields only per process and for the Showcase cook (06 §47). The editor plugins the scripts need are switched on per process and are not in the `.uproject`.

### S1. `Tools\fetch_assets.py`, `Tools\assets_manifest.json`, `Tools\assets_lock.json`, `CREDITS.md`

`fetch_assets.py` is the portfolio's shared tool, copied unchanged from UE5-UpdateBudget (never referenced across projects).

| Part | Why |
|---|---|
| `assets_manifest.json`: 23 entries (1 HDRI at 8k, 19 glTF models at 2k, 1 texture set at 4k, 2 audio files by URL) | Written by hand; one entry per asset actually used. A second sand set that was tried and not used was removed again, so the credits list only what is in the media |
| Only CC0 sources: Poly Haven by source; a `url` entry must state `CC0 1.0` or `Public Domain` | Each `url` entry's page was read before adding it: both audio files are CC0 on their OpenGameArt pages (RandomMind's "Sea and river wave sounds"; The Cynic Project's "Calm Ambient 2 (Synthwave 15k)") |
| `assets_lock.json`: size and SHA-256 of every file, pinned on first download | A later fetch that gets different bytes stops with an error instead of silently changing the art |
| `CREDITS.md` generated from the manifest | One row per asset with author, licence and link. CC0 needs no attribution; it is given anyway |

### S2. `make_water_normal.py`

A tileable water normal map made in numpy (sine waves with integer wave vectors, so they repeat exactly over the tile), saved as `ArtSource/generated/T_WaterRipples_N.png`. Our own texture, so no licence question. Integer wave vectors are what make it tile: a non-integer one would leave a seam at the tile edge.

### S3. `ue_python.bat`

Runs one editor Python file as a commandlet: `UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<file>" -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities,SequencerScripting,MovieRenderPipeline -unattended -nosplash -nullrhi -nosound`. The commandlet parses `-Script=` itself (`PythonScriptCommandlet.cpp:15-38`). `-EnablePlugins=` turns plugins on for this process only (`PluginManager.cpp:1546`). **The `.uproject` is unchanged:** an enabled Movie Render Queue plugin makes every cook try to cook its editor-only widgets (found in UE5-UpdateBudget, 07). **`unreal.log` output goes to `SpawnPacer\Saved\Logs\SpawnPacer.log`,** not to the queue's job log: a 7-second job with an empty log is normal, and the project log is where a Python error shows.

### S4. `ue_import_assets.py`

| Part | Why |
|---|---|
| `scan_paths_synchronous(["/Game", "/Interchange"], True)` first | A commandlet does not scan the asset registry up front; without it the engine's pipeline assets are "not found" |
| Two copies of Epic's default glTF pipeline: `PL_ShowcaseGLTFCombined` (`combine_static_meshes_behavior = ALL`, `bake_meshes = True`) and `PL_ShowcaseGLTFSeparate` (`DO_NOT_COMBINE`, `bake_meshes = False`); both `build_nanite = True`, no collision, `force_all_mesh_as_type = IFMT_STATIC_MESH` (`InterchangeGenericAssetsPipelineSharedSettings.h:71`) | **Combined:** one static mesh per model, because one mesh component shows one mesh. **Separate** (only `wooden_barrels_01`): that set is two whole barrels and seventeen broken pieces; the Showcase uses the whole barrels one by one, each with its own pivot. Forcing static meshes matters for the cannon, which is rigged: without it the import made a skeletal mesh. Copies, so the engine's asset is never changed |
| `ImportAssetParameters.override_pipelines` = [the copy, `DefaultGLTFPipeline`], `import_asset` | The documented way to run a custom pipeline stack from script |
| `TEXTURE_SETS = {"coast_sand_01"}`: imported as plain textures | A Poly Haven texture set's glTF is only a preview sphere; the scene script builds its own sand material from the colour, normal and roughness maps |
| Normal maps → `TC_NORMALMAP`, linear data maps → `srgb = False` | Interchange can't know from a file name that a JPG holds normals or roughness; wrong settings shade the surface wrongly |
| `Saved/showcase_import_report.json` | Every mesh's bounds and material slots: the scene script's placements and the cargo looks were sized from it (a crate is 53 × 117 × 46 cm, a barrel 74 across and 92 tall, the lantern's glass is slot 1, the pier's base is 99 cm below its origin) |

### S5. `ue_build_scene.py`: the map `/Game/Showcase/Maps/Showcase`

Deletes and rebuilds every material and the whole map on each run, so the scene is defined by this file. Units are centimetres; the sea is +X and the water line runs along Y at X = 0.

| Part | Why |
|---|---|
| `enable_nanite_on_imported_materials()` | Sets an instance-level Nanite usage override on every imported material instance (06 §47) |
| `M_SC_Sky`: unlit, two-sided, `is_sky`, a Custom node that rotates the view direction by `YawDegrees` and samples the HDRI cube | The sky dome. One rotation value turns the sky and the fog's colour together |
| `M_SC_Water`: two panned world-space ripple normals (18 m and 56 m tiles), blended and flattened with distance; near-black base colour, specular 0.25, roughness 0.07 | A calm sea that carries the sun's glitter path. World-space UVs, so a large plane has no stretched texture |
| `M_SC_Sand`: Poly Haven's `coast_sand_01` on world UVs at 15 m, mixed with a 53 m copy of itself; a wet band below 22 cm (darker, roughness 0.16) | The second, larger copy hides the repeat of the first on a beach seen from 40 m up. The wet band makes the water line read as a shore instead of a hard edge between two planes |
| `M_SC_LanternGlass`: opaque, emissive (1, 0.42, 0.12) × 380, Nanite usage | Opaque on purpose: opaque glow shows up in reflections and in Lumen's screen traces. **Tuned by looking:** at a sunset exposure a weaker glow disappeared |
| `lantern.set_material(1, glass)` on the mesh asset | The imported glass is translucent, which a Nanite mesh can't draw: the engine logged a warning every time a spawn put the lantern on a component (seen in the first 4K render's log). The mesh now carries the right material itself (06 §47) |
| Sky dome (engine sphere × 200,000), sky light (**real-time capture** of the dome), a directional sun (10 lux, warm, 7° above the horizon, azimuth −8°), exponential height fog with volumetric fog, the HDRI as its inscattering colour and a **30 km cut-off** | The sun's direction matches where the HDRI's sun stands (`SKY_YAW = -46`, found from panorama renders). **Found by rendering:** without the fog cut-off the dome was fully fogged, the sky looked washed out, and turning the HDRI by 30° moved the glow by only 4° (07) |
| Unbound post-process volume: Lumen GI and reflections, manual exposure −1.0, bloom, vignette, film grain, a little chromatic aberration | Lumen for this map only |
| The sand plane, pitched 3°; `ground_z(x) = -x × tan 3°` | A beach that rises away from the sea. Everything that stands on it (rocks, props, cameras, the director) takes its height from `ground_z`. **Caught in the first scout render:** cameras placed at a fixed height were under the sand at the back of the beach |
| `place_centred(asset, centre, base_z, yaw, scale)` | Places a scan by the centre of its bounds and its lowest point, because a scan's pivot is arbitrary. It does not say which way a mesh is long: the first scout render had the cliffs turned 90° (the import report's bounds gave the right yaws) |
| `SCENE`: three cliffs (five placements at 2.0–2.2×) closing the beach at the back and on both sides, coast rocks at the water line, two pier segments, a cannon and a chest | The cliffs frame every shot and hide the edge of the world; the back cliff's caves catch the low sun |
| `SHIPS`: `dutch_ship_large_01` 62 m out, `dutch_ship_medium` 125 m out | Silhouettes against the sunset; the pier points at the nearer one |
| `cargo_looks()`: 4 looks for `ASPCrate`, 3 for `ASPGrunt`, 1 for `ASPBoss` (24 parts, checked: the script stops if the count differs) | Each look is a small still life sized from the import report. The boss's parts are listed **from the ground up**, because they register one per job in that order |
| `SPShowcaseDirector` at x = −2,000, pitched −3° with the sand: area ±16.5 m × ±62 m, landing point at the pier's foot, 400 actors, seed 2, one keep-out circle | The wave spreads out from where the cargo "comes ashore" (05 N1) |
| `PlayerStart` far below the water | The default pawn (a sphere with a shadow) spawns there, out of every shot |

### S6. `ue_build_sequences.py` and `shots.json`

| Part | Why |
|---|---|
| `shots.json` → `stills` (three **groups** of fixed cameras), `shots` (eight camera moves), `live` (the packaged run's camera path) | All cameras in one data file: changing a shot is an edit and a re-run, not editor work |
| A stills group = one sequence `SEQ_Stills_<group>` + its `args` | A group is one run of the game, so its cameras share one state of the cargo: `Full` (everything on the beach: `--hold --mode Burst`), `Front` (the nearest 150 places only: `--count 150`, the wave front), `Empty` (no wave: the first wave is set far in the future) |
| A shot's `args`: `--hold`, `--mode`, `--first-wave`, `--budget-ms`, `--life`, `--cycle` | Each move is rendered with its own director options. The arrival shots use `--mode Paced --first-wave 3.6 --budget-ms 0.25`; the pool shot `--mode Pooled --first-wave 3.0 --life 3.2 --cycle 5.4` |
| **Why `--budget-ms 0.25` in the arrival shots** | In a Movie Render Queue run the game's clock moves 1/120 s per engine frame (30 fps × 4 samples). At the real 2 ms budget the whole wave would be in within a fraction of a second of film. A smaller budget admits about one job per frame, so the arrival takes about 3 s of film and the order (nearest first) can be seen. The caption says the arrival is slowed for the camera; its timing is illustrative |
| **Why `--first-wave 3.6`** | The first film frame is at about 2.1 world seconds (start-up plus 64 warm-up frames; read off a preview: a wave requested at 3.6 s appeared at film frame 43). The value puts the arrival 1.5 s into the shot |
| `live`: three keys of one **one-way** arc behind the beach, 130 s, 20 mm | A path that never turns back keeps every frame visibly different from the one before (a ping-pong path stands almost still at its turning points; UE5-UpdateBudget's first recording had that). 130 s is longer than warm-up plus recording, so the loop point is never on screen |
| Cameras: `CineCameraActor`, manual focus, focal length and aperture per shot | A physical camera: depth of field from aperture and focus distance |
| `build_stills`: 2 frames per still, one camera cut each | Movie Render Queue warms up before every camera cut, so each still gets a settled Lumen and TSR history. The **first** frame of each cut is kept |
| One `SEQ_<shot>` per move: keys of location + look-at point, rotation computed per key, yaw unwrapped, auto tangents | Two keys give a smooth ease-in/ease-out move; unwrapping stops a 350° → 10° pair from spinning the long way |
| `CFG_Preview` (1920×1080, 1 sample), `CFG_Final` (3840×2160, 4 temporal samples), `CFG_FinalFast` (3840×2160, 2), `CFG_Final8` (3840×2160, 8), `CFG_ShotPreview` (1920×1080, 4 samples), `CFG_Still` (3840×2160, 16), `CFG_StillPreview` (1920×1080, 16); all PNG, cinematic game overrides, warm-up frames rendered | Previews in under a minute. `CFG_ShotPreview` exists because the game's clock steps once per sample: a preview with 1 sample would show a wave arriving at a different film frame than the 4-sample final. **The sample count per shot was chosen by looking at 4K frames at 100 %**, inside the brief's render budget. With 2 samples (`CFG_FinalFast`) a shot is clean where the camera moves slowly or far from the cargo (S5 pier, S6 close-up orbit, S7 pool shot). In S4 (a 35 mm glide past cargo a metre from the lens) 2 samples showed the motion blur as two separate copies of each edge, and the defocused wire handles of the buckets as faint ghost arcs, so S4 was rendered again with `CFG_Final8`. The slowed arrival shots (S2, S3, tuned and previewed with 4 samples), the empty cove (S1) and the crane over the cargo (S8) use `CFG_Final`. Sample counts don't change what the cargo does in these shots: the `--hold` shots have the wave on the beach before the first film frame, and the pooled wave is in within a few engine frames with any preset. Render times measured on this machine are in 09 |
| `build_live_map`: duplicates the map to `Showcase_Live`, removes the copied cameras, **then** makes the live camera and `SEQ_Live` in the copy, checks every binding with `locate_bound_objects`, and adds a `LevelSequenceActor` with `auto_play`, loop −1 (06 §46) | The packaged run needs a moving camera without Movie Render Queue. A separate map, because an auto-playing sequence in the render map would fight Movie Render Queue's sequence for the camera |

### S7. `run_mrq.py`, `render_shots.py`, `package_showcase.bat`, `Tools\package.bat`, `capture_gameplay.py`

| Part | Why |
|---|---|
| `run_mrq.py`: `UnrealEditor-Cmd.exe <uproject> <map> -game -LevelSequence=… -MoviePipelineConfig=…` (`MovieRenderPipelineCommandLine.cpp:148,153`), the distance-field `-ini`, the director's switches (`director_args`), `sp.BudgetMs` as `-ini:Engine:[ConsoleVariables]:sp.BudgetMs=…` | The same way the benchmark sets cvars before start-up (06 §36). Old frames of the sequence are deleted first, so a failed render can't be mistaken for a finished one; the script fails if no frame was written |
| `render_shots.py stills` / `shots`, `--config`, `--only` | One Movie Render Queue run per group or shot with its own `args`, one queue job for all: a failure stops at that run and keeps the earlier frames |
| `package_showcase.bat` | BuildCookRun with only the live map (`-map`, `-MapsToCook`), its own staging and archive folders (under `Build_Showcase\`), and distance fields for this cook only (`-AdditionalCookerOptions`). Flags verified in `AutomationUtils/ProjectParams.cs` (lines in the script's header). The cook uses the default `Saved\Cooked\Windows`, which any later cook rewrites |
| `Tools\package.bat`: `-MapsToCook=/Engine/Maps/Templates/Template_Default` (added in Stage B) | Without a named map the cooker cooks every map in `Content\`. On a machine with the git-ignored `Content\Showcase` a new bench package would then also hold the Showcase art (bigger package, same code, same bench map). Naming the bench map keeps the two packages apart. The existing `Build\` was not rebuilt |
| `capture_gameplay.py` (record) | Starts the packaged build on the live map in a borderless **1920×1080** window at 0,0 (06 §47) with `-SPShowcaseWavesPerMode=3`, a 7.5 s cycle and a 4.5 s life, `stat unitgraph`, `stat raw` (the graph plots each frame's own time, not the smoothed one, so one long frame is one spike: `UnrealClient.cpp:455-464`; added after the first take, 08), `sp.Debug 1` and `t.MaxFPS 60` with `-novsync`. It waits until the last warm-up wave has been on the beach for `--lead` seconds (3.8 s after its logged request, so that wave leaves while the recorder starts up), then records the window with ffmpeg's `gfxcapture` (Windows Graphics Capture), every presented frame once with its time stamp (`-fps_mode passthrough`), NVENC constant quality 14. It writes the director's log lines with their capture times to `gameplay_raw.json` |
| `find_window`, the client-rectangle check | From a per-monitor-DPI-aware process: the script refuses to record a window that is not exactly 1920×1080 at 0,0 (exit 4) |
| `logged_events`: four regular expressions on the `Showcase:` lines | Wave requested / entered / release requested / left, with wave number, mode and the log's own time stamp. The video's labels are placed at these times, not at planned ones |
| `capture_gameplay.py --probe` | No recording: the same run with the CSV profiler from the first frame and a clean exit when the capture is complete. Then, per mode, the frame, game-thread, render-thread and GPU time and every frame over 25 ms with its wave. **A frame's wave comes from SpawnPacer's own CSV column `SpawnPacer/Jobs`:** a stretch of frames with jobs, after a second or more without any, is a wave entering (even stretches) or leaving (odd ones); the mode is the one the director logged for that wave. The first version summed frame times from the first CSV row against the planned wave times and was a whole wave off, because the CSV starts with the map's loading frames. Used to check that the SpawnPacer modes hold 60 fps before recording (08) |

### S8. `make_stills.py`, `annotations.json`, `Tools\annotate.py`

| Part | Why |
|---|---|
| `raw`: first frame of each still's cut, named by the camera's own number (`P07_top_down` → `07_top_down`) → `Portfolio/Screenshots/Raw/<nn>_<name>.png` (3840×2160) and `Media/Screenshots/Raw/<nn>_<name>_web.jpg` (1920 px) | Full-size files stay out of git (`Portfolio\` is git-ignored; the repository hook refuses files over 20 MB); the 1920 px copies are what the README shows. A group that was not rendered this time is skipped, so its finished stills stay |
| `debug VIDEO t name …` → stills 13 and up | Frames of the real-time recording (1920×1080): the frame-time graph and the debug lines can't be in a Movie Render Queue frame (06 §46). They are labelled as real-time frames and are not counted among the 4K stills. Used: 10.4 s (just after a pacing-off wave), 17.9 s (a paced wave partly in), 39.6 s (a pooled wave coming back) of `gameplay_60.mkv` |
| `compare VIDEO t_off t_paced` → `Annotated/09_before_after` | The before/after card: a pacing-off frame (10.4 s, just after a wave, so the graph holds the spike) beside a SpawnPacer frame (18.4 s, just after a paced wave). Each side is the whole frame at a third of its size and, under it, the engine's graph cut from the same frame (`GRAPH_CROP`, read off a captured frame) at nearly its own size, under a plain label on a dark card. Both are real frames of one take; nothing is drawn over them |
| `cover` | The 4:3 part of still 01 the upload kit's cover uses, with the lower half darkened towards the bottom edge (to 40 % brightness; numpy, one multiplier per row) so the title and the numbers read over the lit cargo. The cover is a designed image; the raw still is not changed |
| `annotated`: `annotate.py` on `annotations.json` (six 4K stills) | `annotate.py` (shared portfolio tool) draws minimal Inter captions on a copy, never on the raw file. Every value in `annotations.json` is copied from the README's result tables; the script computes nothing |
| `debug_annotated`: the two real-time frames (`DEBUG_ANNOTATED`) | These get the gameplay video's caption (`make_videos.caption`) instead: `annotate.py` puts its caption bottom-left over a full-width gradient, which is exactly where the engine draws its frame-time graph. This caption starts right of the graph and leaves it as bright as the game drew it. No number is added to these two |
| Every image is re-saved by Pillow | No renderer or encoder metadata survives |

### S9. `make_videos.py`

| Part | Why |
|---|---|
| `cards`: title card, end card and caption overlays drawn with Inter (OFL, `Tools/fonts`) | The same type as the annotated stills. The end card's numbers are the bench batch's (README "Before / after comparison") |
| `retime`: `gameplay_raw.mkv` → `gameplay_60.mkv` + `gameplay_60.json` | The raw capture holds every frame the game presented, stamped with the time it reached the desktop. The desktop is composed at 165 Hz, so a frame of the 60 fps game stays up for 1 to 5 refreshes: sampling that on a fixed 60 Hz clock repeats and drops frames. `retime` keeps the frames in order, **one per 1/60 s** |
| `retime`: `HITCH_MS = 45`, `hold = round(gap × 60 / 1000)` | **The exception that is the point of this project.** A frame that stayed up 45 ms or longer is a long frame of the game (a whole wave spawned in it). Laying it out as one 1/60 s frame would *hide the hitch* and make the "before" look as smooth as the "after". So it is held for its real length. Below 45 ms a gap is ordinary 165 Hz jitter (a normal frame can stay up 30 ms) |
| `retime`: the clock offset | `capture_gameplay.py` notes the time just before it starts ffmpeg; the first captured frame comes 0.1 to 0.8 s later (ffmpeg and the capture session start up), so the log's times would put every label late by that much. Each pacing-off wave's long frame is on screen from the moment the wave is requested: the median difference between those two times is subtracted from every logged time. Found on the first take (labels 0.78 s late). The script stops if no long frame is found at a pacing-off wave |
| `TRIM = 1.2`, `GAMEPLAY_SECONDS = 60` | The first 1.2 s of the raw capture are dropped (Windows Graphics Capture starts with a short stall). With the recording starting 3.8 s after the warm-up wave's request, the first recorded wave comes about 2 s into the video and the ninth would come just after its end |
| `retime`: `STALL_MS = 60` outside the pacing-off part | With SpawnPacer on, a frame of 60 ms or more stops the script: that take is not used. The json lists every held frame with its length and mode, so the SpawnPacer part's long frames (if any) are reported, not hidden |
| `mode_intervals`: a mode's label starts 1 s before its first wave is requested | The label changes on an empty beach, just before the wave it describes |
| `gameplay`: the mode label, a hairline box and tag at `stat unit`'s "Frame:" line (`STAT_BOX`, read off a captured frame; the tag has a dark plate because it sits over bright cargo), a note that the timings are illustrative; fade in and out; ambience only; H.264 High, constant quality 17, 60 fps | The label must match what the game was doing, so it comes from the game's own log |
| `caption(..., left=LIVE_LEFT)` for the three 1080p overlays and the cinematic's two real-time captions | The engine draws its graph in the bottom-left corner, where the other captions sit. The real-time captions start 720 px from the left (of 1920), and their gradient fades out towards the left, so nothing covers or dims the graph. Caught on the first captioned frame and again in a low-quality dry run of the cinematic |
| `repeats`: repeated frames of the finished file, for the pacing-off part and the SpawnPacer part separately | The owner's smoothness rule (under 2 % repeated frames, no run of 3) applies to the SpawnPacer part; the script fails if it doesn't hold. The pacing-off part's repeats are its real hitches and are reported next to it |
| `cinematic`: title → empty cove → two arrival shots → a glide through the cargo → **two clips of the real-time run** (pacing off, then SpawnPacer; taken from `gameplay_60.mkv`, scaled up from 1920×1080 and captioned as such) → pier, close-up, pool shot, hero shot → end card; 0.8 s cross-fades; ambience plus a quiet music bed; H.264 High, yuv420p, CRF 17, `+faststart` | The frame-time graph is the engineering half of the story, and the only honest source of it is the real-time capture. `CUT` gives the seconds used of each part: 72 s of parts less 11 cross-fades of 0.8 s is 63.2 s, inside the brief's 60–68 s. S6 keeps only its first 4 s (of 6): after that the camera has slid past the barrel it is focused on and the whole frame is soft (seen on the 4K frames). The script prints the length before it encodes; check it against this sum |
| `-map_metadata -1`, `-fflags +bitexact` | No encoder or source metadata in the files |

### S10. `measure_repeats.py`

The whole-file smoothness check, copied from UE5-UpdateBudget. ffmpeg decodes to 480×270 greyscale with `-fps_mode passthrough`; a frame is a repeat when its mean absolute difference from the frame before is under 0.1. `make_videos.py` uses its `frame_differences` for both the raw capture and the finished file.

### S11. `make_architecture.py`, `fiverr_kit.json`, `Tools\fiverr_kit.py`

| Part | Why |
|---|---|
| `make_architecture.py` → `Media/architecture.png` | The overview diagram of 02 §5 as a picture (matplotlib boxes and arrows), for the PDF and the portfolio folder, which can't render the Mermaid diagram. It replaces an older picture that still said "27 automation tests" |
| `fiverr_kit.json` | The upload kit's four 1024×768 images: the cover (the darkened 4:3 part of still 01 with the project name, one line and three bench numbers: 80.94 → 7.13 ms, 18 → 0 frames over 33.3 ms, 99.83 % of spawn frames in budget), still 03, the before/after card, still 04 |
| `fiverr_kit.py images / video / doc / text / check` (shared portfolio tool) | Builds the images, encodes the cinematic to under 48 MB at 1080p, renders `Project_Explained.md` to PDF, checks the listing text's limits, and `check` verifies every limit of the kit (`KIT OK`) |
