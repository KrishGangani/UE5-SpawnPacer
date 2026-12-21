# 07 · Common Mistakes: SpawnPacer

**Rule:** for every module, the mistakes that are easy to make here, **how to spot them, how to prevent them and how to debug them**. Mistakes this project **actually made or caught** are marked ⚠ caught; they are the real interview stories.

**State (Phase 4):** only the build and run pipeline exists, so the first table is about that. The second table lists the spawn and pool mistakes the Phase 2 research showed are easy to make. Each one becomes a test or a design rule in the step named, and moves to a module section once that code exists.

---

## Build and run pipeline (Phase 4)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| ⚠ caught: **no `DefaultInput.ini` while Enhanced Input is enabled** | One startup warning in the packaged log: "UEnhancedInputLocalPlayerSubsystem … does not have a valid PlayerInput object" (09 F-4a) | Set the template's two class keys (05 A7) | Grep the packaged log for `Warning`; find the message in the plugin source to see the condition |
| ⚠ caught (in research): **passing flags the engine doesn't parse** (`-ExitAfterSeconds`) | Nothing happens, so nothing tells you | Grep `Engine/Source` for a flag before using it | `grep -rn "FlagName" Engine/Source --include=*.cpp` |
| ⚠ caught: **an engine plugin writes a random token into the project config** (Android File Server, on by default) | A `SecurityToken=` line appears in `DefaultEngine.ini` after the first editor run or cook | Disable plugins the project doesn't use in the `.uproject` (05 A1) | `git diff` after every cook; grep the config for values you didn't write |
| **Batch files with LF line endings** | `goto` reports a missing label, or lines run in the wrong place | `.gitattributes` forces CRLF for `*.bat`; check with `file *.bat` | Open the file in a hex view or run `file` |
| **Running the bootstrap exe when the exit code matters** | A failed run reports success | Run `Build\Windows\<Name>\Binaries\Win64\<Name>.exe` (05 A8, A9) | Compare the bootstrap's exit code with the real exe's on a run that fails on purpose |
| **`cmd /c start /wait` for pinned runs** | Every run "succeeds" (exit code 0 always, found by UE5-TestTrust) | Pin the batch script once with `pin_self`, then start each game with `subprocess.Popen` (05 A9) | Launch a command that exits 3 and check what comes back |
| **Starting a UE build or run outside the machine queue** | Another project's benchmark has an outlier | Every UE job through `tools\ue_queue.py` (stated in every script header) | `ue_queue.py status`; the queue's job history |
| **Expecting the Test configuration on a launcher engine** | "Targets cannot be built in the Test configuration with this engine distribution" | Headline builds are packaged Development (05 A8) | Read the UAT log |
| **An asset referenced only from C++ isn't cooked** (from S1) | Invisible actors in the packaged game; "Failed to load" in its log | `DirectoriesToAlwaysCook` for `/Engine/BasicShapes` | Grep the packaged log for the asset path |

## Spawn, split and pool mistakes the research predicts (become tests in Phase 5)

| Mistake | Why it happens | Prevention (design rule) | Test (step) |
|---|---|---|---|
| **Believing `SpawnActorDeferred` defers the expensive part** | Native components are registered inside it (01b #1) | Time the stages separately; per-component holding (S6) | Per-stage timing shows registration inside Construct (S3, S5) |
| **Registering held-back components after `FinishSpawning`** | It "works", but BeginPlay ran without them and their own BeginPlay runs at registration (01b #4) | The state machine runs `Finish` only when nothing is held back (02 §8) | BeginPlay sees every component registered (S6) |
| **Holding back the root, or registering a child before its parent** | Children attach to the root; the engine registers parents first (01b §2.2) | Never hold back the root; register in attachment order | Boss with nested components (S6) |
| **Trying to split Blueprint components** | They are created inside `FinishSpawning` (01b #5) | Per-component mode is native-only; stated in the setting's tooltip (S9) | — |
| **A half-spawned actor destroyed behind the scheduler's back** | Level unload or gameplay destroys it between stages | Weak pointer + `IsValid` before every stage; drop and count | Destroy between stages (S5) |
| **Changing the queue while iterating it** | BeginPlay requests more spawns | Requests made during the loop go to an incoming list (02 §8) | Spawn from inside BeginPlay (S5) |
| **Checking the clock after the job** | Overruns by one job (H4) | Predict before admitting (02 §2) | SC3 vs B2 (S5, Phase 8) |
| **Cold start treated as cheap** | An unknown class predicted as 0 ms is admitted into a full frame | Cold key = whole budget (02 §7) | Unit test (S4) |
| **Parked actors that keep ticking** | `SetActorTickEnabled` doesn't touch components (01b #12) | Park switches off and remembers component ticks | A parked actor costs no tick (S7) |
| **Timers surviving into the next life** | The engine never clears them on EndPlay or destroy, and a pooled actor isn't destroyed (01b #11) | Park clears timers and latent actions for actor and components | A timer set during use never fires after reuse (S7) |
| **Gameplay setup in BeginPlay for a pooled class** | BeginPlay runs once per object, not once per use | Per-use setup goes in `OnPoolAcquired` (02 §8) | Leaky class, seeded kinds (S8) |
| **Trusting a reset nobody checked** | Reset code covers what its author remembered | The verifier compares with the fresh snapshot (02 §11) | SC5 soak (S8) |
| **A verifier that reports nothing because it checks nothing** | An empty comparison passes everything | Seeded defects must be caught (SC5) | S8 |
| **A pool cap below the live population** | Release silently destroys | Count `Destroyed instead of parked` in telemetry | S7 |

## Game module: workload, director and baseline B0 (step S1)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| ⚠ caught (design): **two tickable subsystems assumed to tick in a fixed order** | A request is served this frame in one run and next frame in another; latency off by one | Drive one object from the other: the director calls `USPBaselineSpawner::RunFrame()` itself (02 §4.2) | Log `GFrameCounter` at the request and at the spawn |
| ⚠ caught (code review): **"ready" sent from a component's BeginPlay** | The actor's own BeginPlay work runs after the wave counts as complete | Notify from the actor's `BeginPlay`, after `Super::BeginPlay()` and a hook, and mark it `final` (05 B1) | Read `AActor::BeginPlay`: component BeginPlays run inside it (`Actor.cpp:4808–4845`) |
| ⚠ caught (code review): **a validation that accepts nonsense timing** (a negative `-SPGCAfter` passed) | A capture whose windows overlap, which still looks valid | Check every step's order, not only the sum | Feed the validator edge values on purpose |
| ⚠ caught (simplify): **string formatting in a spawned actor's constructor** | Spawn cost includes work a real class doesn't do | Build subobject names once (`PartNames()`, 05 B1) | Insights: `FString::Printf` under `NewObject` |
| ⚠ caught (first S1 run): **trusting a clean exit to carry an exit code** | A failed run reports 0 | On Windows, return a failure with a forced exit (`QuitRun`, 05 B4); a clean `RequestExitWithStatus` only posts a quit message | A deliberate invalid run, checking the code it returns (09 S1-c) |
| ⚠ caught (code review): **a refused benchmark run that idles until its timeout** | A batch stalls for minutes per bad run | Quit at once with a non-zero exit code (`QuitRun(2)`) | Run with an invalid `-SPConfig` and time it |
| **One shared static `FObjectFinder` in a helper used by several classes** | Every class shows the first class's mesh | Each class keeps its own static finder and passes the mesh in (05 B1) | Look at the packaged game: are the drones spheres? |
| **A non-static `FObjectFinder`** | Spawn cost includes an asset lookup per actor | `static` local: once per class (04 §12) | Insights: `LoadObject` inside `SpawnActor` |
| **Measured work the optimiser deletes** | Cost doesn't change with `-SPWork=` | Store the result (`WorkSink`) and make each step depend on the last (04 §11) | Sweep `-SPWork=` in the calibration batch (S2) and check the cost scales |
| **A collision test that moves or rejects spawns** | Different configurations spawn different waves | `AlwaysSpawn` for the seeded wave | Wave hash and actor count per wave in the run report |
| **`FMath::Rand` for the wave** | The wave hash differs run to run | A seeded `FRandomStream` | The S1 check: same seed, same hash |
| **Despawn or GC outside its cycle** | Analysis windows overlap; a GC lands in the next wave's window | `ValidateRunSettings` refuses such a run with an `Error:` | The run's log |
| **Wave completion counted differently per configuration** | Latency isn't comparable | Every configuration completes through `NotifyActorReady()` at the end of BeginPlay (02 §9) | Compare `ready` in the run report with the wave size |
| **Expecting `ForceGarbageCollection` to collect now** | The GC frame is the next frame or later | Treat it as "armed"; the GC window is 3 frames (01 §6.3) | CSV: the frame after `GCForced` |

## Baselines B1–B3 (step S3): mistakes the S3 code review and its fixes caught

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| ⚠ caught: **a reused actor still holds state captured at its first BeginPlay** (the drone's circle centre) | Reused drones fly back to the park location | A per-use callback (`PrepareForReuse`) for everything BeginPlay captured | Watch one pooled drone over two waves |
| ⚠ caught: **parked actors keep running timers** | Frame time between waves differs from the other baselines | `PrepareForParking` stops the think timer; SpawnPacer's pool will clear all timers (02 §11) | `ListTimers` on the timer manager; count `Think` calls while parked |
| ⚠ caught: **filling a pool before the world has begun play** | Parked actors still think: their BeginPlay ran *after* they were parked | Fill on the first warm-up frame, once the world has begun play (05 D3) | Log BeginPlay and park order for one actor |
| ⚠ caught: **a despawn that leaves unserved spawns pending** | Actors from one wave appear in the next; `DespawnComplete` never fires | `RequestDespawn` cancels what wasn't brought in yet; the wave is reported incomplete | Compare `Added` per wave with the wave size |
| ⚠ caught: **a pool that silently drops a request on a miss** | One actor short per wave; `WaveComplete` never fires | Pop until valid, then spawn on a miss (05 D1) | Destroy a parked actor on purpose |
| ⚠ caught: **a "Destroyed" counter that also counts parked or already-gone actors** | Stats disagree with what happened | One meaning per stat: `Added` / `Removed`, and only what the spawner really did | Destroy actors behind the spawner's back and read the stats |
| **Building per-item setup inside a timed loop** (spawn parameters, array growth) | Baseline work includes bookkeeping the pattern doesn't need | Build parameters once in `Configure`; `Reserve` before the loop | Compare `WorkMs` with the engine's `ActorSpawning` column |
| **A count cap tuned for one class mix** | B1's frames swing with the classes at the head of the queue | That is the measured weakness (H3), not a bug to fix in the baseline | `SPBaseline/WorkMs` distribution in B1 |

## Policy and unit tests (step S4): mistakes the S4 code review and its fixes caught

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| ⚠ caught: **a rule implemented as a side effect of a number** ("cold = predicted as the whole budget, so it runs only first") | A cold job runs second after a first job that measured about 0 ms (0 + budget is not > budget) | State the rule as its own check (`bCold` in the admission test) and test the edge case (05 E3, `ColdJobRunsOnlyFirst`) | A fake first job of 0 ms, then a cold job |
| ⚠ caught: **a raw `UClass*` as a long-lived map key** | After a Blueprint recompile in the editor, a new class predicts warm with an old class's cost | `TObjectKey<UClass>` (06 §20) | Recompile a Blueprint between PIE sessions and print the model's entries |
| ⚠ caught: **believing a test runner's exit code 0 means the intended tests passed** | A new test is missing from a stale build and nobody notices | Parse each test's result line and require `--expect` distinct tests (05 E4) | Run with a filter that matches nothing: the script must fail |
| ⚠ caught: **dereferencing a lookup result in a test without checking it** | One regression crashes the whole test run, with no failing test named | `if (!TestNotNull(...)) return false;` | The run log ends without `Test Completed` lines |
| **Comparing floating-point sums at a boundary exactly** | A test that passes on one compiler and fails on another | A tolerance, or accept both sides of the boundary (04 §17) | Print the sum with 17 digits |
| **Storing a `TFunctionRef`** | A crash or garbage after the call returned | Only as a parameter; `TFunction` or a delegate to keep one (06 §21) | Address sanitiser; check where the callable lived |

## Subsystem and staged spawn (step S5)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| **Serving requests from a tickable that may tick before the requester** | Latency differs by a frame between runs, or between two machines | Do the work on `OnWorldPostActorTick`, after every tickable (06 §22) | Log `GFrameCounter` at the request and at the spawn |
| **Detecting completion in your own tick when the work happens later in the frame** | The completion event is one frame late for one configuration only | Complete where the last piece of work reports (the ready notification, the batch callback) (05 F3) | Compare the completion frame with the frame of the last spawn |
| **Modifying the queue being iterated** (a BeginPlay that spawns more, a callback that cancels) | Crashes or skipped requests, only with re-entrant gameplay | Requests made during a stage go to `Incoming`; `CancelBatch` changes flags only (02 §8) | The test `SpawnFromInsideBeginPlay`; an ensure on the queue size around `RunStage` |
| **Keeping a raw pointer to a half-spawned actor across frames** | A crash on `FinishSpawning` after a level unload or gameplay destroy | `TWeakObjectPtr` and a validity check in every stage (06 §25) | The test `ActorDestroyedBetweenStagesIsDropped` |
| **Callbacks firing during world teardown** | Code runs against a world that is being destroyed | `Deinitialize` ends waiting requests silently and clears the delegate | The test `WorldEndsWithRequestsPending` |
| **Forgetting to remove a global delegate handler** | A crash in a later world after the subsystem is gone | `Remove(Handle)` in `Deinitialize` (06 §23) | Create a second world after destroying the first (the same test) |
| ⚠ caught: **deciding what a cancel means at the moment it is made** | A cancel from inside a request's own callback leaves a half-spawned actor in the level | Set a flag; decide at the request's next stage, from its state then (05 F2) | The test `CancelFromInsideInitialize` |
| ⚠ caught: **a release that races the spawn of the same actor** | Whether a released half-spawned actor runs BeginPlay depends on two requests' priorities | The spawn request itself becomes the release (02 §8) | The test `ReleaseOfAHalfSpawnedActor` |
| ⚠ caught: **an idle system that still publishes** | A baseline run's summary shows another spawner's numbers | Publish nothing until first use; analyse each configuration's own column | Open a baseline capture and look for `SpawnPacer/*` columns |
| ⚠ caught: **"the last record" as the owner of an asynchronous result** | A slow completion is written to the next cycle's record | Keep the id on the record it belongs to and look it up | Shorten the cycle until the despawn overlaps the next wave |
| **Different spawn parameters for different spawners** | One configuration's actors are moved or refused on collision | The director gives SpawnPacer exactly the baselines' parameters (`AlwaysSpawn`) | Compare actor counts and positions between configurations |

## Per-component split (step S6)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| ⚠ caught before any run: **one cold key per component** | The first split actor of a session stalls its queue for as many frames as it has parts | A family prior: an unseen part is predicted from its class's other parts (05 G1) | `ColdJobs` per frame in the first wave |
| ⚠ caught: **a comment that states engine behaviour from memory** | The code is right for the wrong reason, and the next edit breaks it | Read the function the comment cites (`GetUnregisteredParent`, 06 §28) | Grep the engine for the function and read its condition |
| ⚠ caught: **a cheap job as a family's first sample** | The heavy parts that follow are predicted far too low and overrun | Hold back only components with real registration work (scene components) | Compare a family's first sample with its later mean |
| ⚠ caught: **a test that "covers" a mode without reaching its code** | A PerComponent bug passes the spawn test | Use an actor that has something to hold back | Count `Register` jobs in the test |
| ⚠ caught: **assuming budget 0 means one job per frame** | An intermittent test failure | Count the jobs from the frame stats | Run the test many times |
| ⚠ caught: **accepting the `_MAX` entry of a reflected enum** | A bogus mode runs as another and is recorded as itself | Bound the parsed value to the real enumerators (06 §29) | Pass `-SPBossSplit=ESpawnPacerSplitMode_MAX` |
| **Registering a held-back component after BeginPlay** | The actor's BeginPlay doesn't see the part | `Finish` only when nothing is held back (02 §8) | The test `PerComponentBeginPlaySeesEveryComponent` |
| **Reading parts in `PostRegisterAllComponents` with PerComponent** | Cached state from parts that weren't registered yet | Keep such a class Whole or Deferred (02 §13) | Log the registered count there |

## Pool and reset contract (step S7)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| **Clearing only the actor's timers** | A component's timer fires in the next life | Clear the actor and every component (05 H2) | The test `TimerFromUseNeverFiresAfterReuse` |
| **Switching every component tick on at unpark** | A component that was meant to be off ticks after reuse | Remember which were on, restore exactly those | Compare tick states before park and after unpark |
| **Deciding "acquire or spawn" when the request is made** | A request spawns although a parked actor was released meanwhile, or acquires from an emptied pool | Decide at the head, just before the job (`ResolvePool`) | Release and request in the same frame |
| **A cancelled pre-warm left live** | A visible actor at the park location, never pooled | A pre-warm that has spawned is parked even if cancelled (`ResolveCancel`) | Count live actors at the park location |
| ⚠ caught: **releasing an actor twice before the first release ran** | It is parked twice and handed out to two callers | Refuse a release of a parked actor, **and** end a queued second release at the head (05 H2) | The test `EdgeCasesFromCodeReview` |
| ⚠ caught: **restoring the state an actor had at release** | A reused enemy is invisible: it hid itself while dying | Restore the fresh state (the class defaults) | The same test |
| ⚠ caught: **reusing an actor in the frame it was parked** | A Delay started in `OnPoolAcquired` never fires | Not acquirable until the next frame, after the latent update (06 §31) | The same test |
| ⚠ caught: **cleaning dead pool entries only at the end** | Releases are destroyed although the pool has room | Sweep the whole pool when it looks full (05 H2) | Destroy parked actors in the middle of a pool |
| ⚠ caught: **a run that starts before its pre-warm finished** | Wave 1 completes early: pre-warmed actors' BeginPlay counted as wave actors | The warm-up waits for the pre-warm, and the run fails after a timeout | Lower the warm-up and watch the director's log |
| **Calling the `I`-class function instead of `Execute_`** | A Blueprint implementation never runs | `ISpawnPacerPoolable::Execute_OnPoolReleased(Actor)` (06 §30) | A Blueprint poolable that prints |

## Reset verifier (step S8)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| **Snapshotting "fresh" after first use** | The verifier never reports the leaks of the first life | Snapshot when the actor first finishes spawning, before `OnSpawned` (05 I2) | Seed a leak in the first life only |
| **Comparing values that every reuse changes** | Every acquire reports leaks | Ignore the transform, and a class's per-spawn parameters (`SetClassVerifierIgnore`) | Log the leak's `Where` |
| **Expecting it to see plain C++ members** | A leak in a non-`UPROPERTY` field passes | Keep per-life gameplay state in `UPROPERTY`s | Stated limit (02 §13) |
| ⚠ caught (Stage A): **placing a reused actor with the request's transform as it is** | The clean-class soak's first run: every acquire of every class reported `Root.RelativeScale3D` (fresh 0.3, now 1.0); 10,000 "leaks" with no seeded defect | Place the root as `PostSpawnInitialize` does: the class's root template transform × the request's transform (05 H2). The B3 baseline had the same bug | The verifier's log line names the property with both values; then read `AActor::PostSpawnInitialize` (`Actor.cpp:4312–4321`) |
| **"Fixing" a false positive by ignoring the property without asking why it differs** | The same report as above | Find what changed it first. Here it was a real placement defect, fixed and tested (`ReusedActorIsPlacedAsAFreshSpawn`); only then was scale added to the ignore list, as a per-spawn parameter with a written reason | Compare a reused actor with a fresh spawn of the **same** request |
| ⚠ caught (Phase 9 review): **a per-actor side table that only ever grows** | `FreshSnapshots` kept the snapshot of every pooled actor destroyed because its pool was full; nothing failed, memory just grew while the verifier was on | Remove the entry wherever the owner sees the actor go: the `Destroy` job and the pool sweep (05 I2). `TObjectKey` keeps a stale entry from matching a new actor, but it doesn't free it | Count the table (`GetNumFreshSnapshots`) before and after a churn; test `SnapshotsGoWithTheirActors` |
| **Switching the verifier on after actors have already lived** (kept, stated: 02 §13 item 15) | An actor spawned while the verifier was off is first snapshot at its next acquire, after use: a leak that is already there and constant becomes part of its "fresh" state and is never reported | Switch it on before a pooled class's first spawn (`bVerifyReset` in the settings, or `sp.Pool.VerifyReset 1` on the command line), as the soak does | Compare `GetNumFreshSnapshots()` with the number of pooled actors alive right after the first wave |
| **Ignoring `Destroy()`'s result** (kept, stated: 02 §13 item 16) | A request reported as completed whose actor is still alive (possible only where the engine refuses the destroy, e.g. a replicated actor on a client) | Read the result where a refusal is possible; this project's worlds are single-player | `IsValid(Actor)` after the batch completes |
| **One defect counted as one kind** | A seeded "component added" also shows as an `ActorProperty` leak (`InstanceComponents`), and an attached actor as a `ComponentProperty` leak (the root's `AttachChildren`) | Judge detection by "the seeded kind was found", and report the companion kinds instead of failing on them (05 J4) | The verifier test lists every leak it finds (09) |

## Soak, settings, cvars and Blueprint surface (Stage A: S8's rest, S9)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| **A soak instrument the verifier can see** | The use-timer counter shows up as a leak | Keep instruments in plain members (`UseTimerFires`), state in `UPROPERTY`s (05 J2) | Read the leak's `Where` |
| **A use timer bound through a lambda** | `ClearAllTimersForObject` misses it and it fires after reuse | Bind timers to a member function (or a weak lambda), so the timer manager knows the object (`TimerManager.cpp:463–488`) | The soak's `use_timer_fires` column |
| **Counting verified acquires loosely** ("at least N − 50") | A verifier hook that silently skips acquires still passes | `verified == acquired` exactly (05 J4) | Compare both counts in the report |
| **Settings read every frame** | A string lookup or a class load inside the frame | Read once per world in `Initialize` (`ApplySettings`); the cvars are the live override | Insights: `ApplySettings` appears once per world |
| **`LoadSynchronous` during play** | A hitch when a rule's Blueprint class is first loaded | Resolve rules at world start only | A stat or Insights capture at world start |
| **Cheat cvars** | `-ini:` or `[ConsoleVariables]` silently does nothing | `ECVF_Default` (06 §36) | The capture's `SPPacing` metadata shows the mode actually used |
| **A test that changes a cvar or the settings default and doesn't restore it** | Later tests behave differently depending on order | `FScopedCVar`, `ON_SCOPE_EXIT` (05 L2) | Run one test alone and in the full set |
| **`SaveConfig` in a test with the default arguments** | The settings defaults change for every later test | `bAllowCopyToDefaultObject = false` and a scratch file (06 §40) | Print `GetDefault<USpawnPacerSettings>()` before and after |
| **Exposing a function with `TFunction` or rvalue parameters to Blueprint** | UHT error, or a node nobody can call | A Blueprint wrapper with plain parameters and an event (`RequestSpawnFromBlueprint`) | — |
| **Binding a dynamic delegate to a non-`UFUNCTION`** | Nothing is called; an ensure at bind time | Every handler is a `UFUNCTION` | The listener test (05 L2) |
| **`BlueprintPure` on something with side effects** | It runs once per connected pin | Pure only for getters (`GetNumPending`, `GetNumParked`, `GetBudgetMs`) | — |


## Benchmark campaign and analysis (Phase 8, Stage A)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| ⚠ caught: **passing an engine flag as a separate word to a Python option** (`--extra -LLM`) | argparse stops with "expected one argument"; a chained queue job carries on with the next batch, so only the log shows it | `--extra=-LLM` (08) | Read the job log, not just the exit code: campaign 1 exited 0 with one batch missing |
| ⚠ caught: **a fixed analysis window shorter than the event** | At 2,000 and 5,000 actors a paced wave takes 4–9 s, past the 4 s W window; W's max would miss its last frames | Measure over the event itself: the spawn span (`sc_report.py`, 05 L4). Check the new measure against the old where both apply (equal on the 500-actor batch) | Compare a wave's latency with the window length |
| ⚠ caught: **converting frames to ms with a fixed rate in an uncapped run** | Real-time latency of "1,025 ms" for a wave that took 0.3 s | Sum the frames' own `FrameTime` when the run is uncapped | Check `arguments.realtime` in the manifest |
| **A bound whose reference ignores part of the load** (SC2's p99: pre-wave median + budget + 1 ms) | Even B0, with no spawn work in those frames, breaks the bound | Define a bound against a reference that holds the same steady load (here: the wave's live actors), before measuring. This one was fixed before the code and is reported as missed, not redefined (09) | Compute the statistic for a configuration that does none of the measured work |
| **Tuning a parameter after seeing which value wins** | A K sweep picks the value that looks best on the benchmark it was measured on | Keep the pre-registered value unless a reason other than "it scored better" exists; narrow the claim instead (11 §1) | — |
| ⚠ caught: **reading a long run's first waves as the system's behaviour** | In the 150-wave runs the spawn path's latency rose from 53 to 62 frames over the first 50 waves | Look at a frame in which the system does nothing: the idle frame time rose from 3.2 to 3.9 ms too, so the machine slowed (a fixed-step run renders uncapped), not SpawnPacer. Report parts of a long run, never one median (05 L4) | `sc_report.py`'s drift table; compare with a short run made right after |
| ⚠ caught: **looking for spawn cost in a per-frame top list** | The Insights top 25 per frame is the same in every configuration: waiting and the drones' movement | Sum the spawn scopes over the whole run and compare the same scope between configurations (05 M1) | The per-run table in `<batch>_insights.md` |
| **Treating a traced run's exit code as a result** | Every traced packaged run ends with 777003 after a complete capture | Know the engine's exit codes (`GenericPlatformCrashContext.h:45`); keep traced runs out of every measured table anyway (09) | The run's log ends with `Log file closed` |
| **Reading memory from `PhysicalUsedMB`** | Freed memory isn't returned at once: a world after despawn looks the same as one with 500 parked actors | LLM's `LLM/TrackedTotal`, in `-LLM` runs only (06 §43) | Compare PRE windows of SPS and SPP |

## Showcase media pipeline (`ASPShowcaseDirector`, `Tools\showcase\*`; media only, Stage B)

| Mistake | How to spot it | How to prevent it | How to debug it |
|---|---|---|---|
| **Showing a Showcase timing as a result** | A caption or a card quotes "worst frame 33 ms" from the status line | Every number on an image, card or page is copied from a bench batch (README); the Showcase's own numbers are labelled illustrative on screen (05 N1, S9) | Search the media texts for a number that is not in the README's tables |
| **Changing project config for the Showcase** (Lumen, distance fields, plugins) | A bench capture's GPU time or cook output changes after media work | Lumen in the Showcase map's own post-process volume; distance fields per process (`-ini:`) and per Showcase cook (`-AdditionalCookerOptions`); editor plugins with `-EnablePlugins=` (06 §47) | `git diff SpawnPacer/Config SpawnPacer/SpawnPacer.uproject` must be empty after media work |
| **A bench package that also cooks the Showcase** | With no map named, the cooker cooks every map in `Content\`; on a machine with the git-ignored `Content\Showcase` a new bench package would hold the cove and its art | `Tools\package.bat` names its map with `-MapsToCook=/Engine/Maps/Templates/Template_Default` (`ProjectParams.cs:1193`); the Showcase has its own `package_showcase.bat` with its own staging and archive folders | The cook log prints the maps it was given |
| **Listing Movie Render Queue in the `.uproject`** | Every cook fails on the plugin's editor-only widget assets (found in UE5-UpdateBudget) | Leave the `.uproject` as committed; `ue_python.bat` and `run_mrq.py` switch the plugins on per process | `git diff` on the `.uproject` |
| ⚠ caught in the first sky renders: **height fog over the sky dome** | A washed-out sky with no clouds; turning the HDRI by 30° moved the glow by about 4° (the fog's own inscattering colour was what the camera saw) | `fog_cutoff_distance` = 30 km on the height fog (`ExponentialHeightFogComponent.h:128`): the dome, 2,000 km away, is past it and is not fogged | Render a panorama (one camera, several yaws) before and after a yaw change |
| ⚠ caught in the first scout render: **placing a scan by its pivot and guessing its long side** | Cliffs turned 90° to the beach | `place_centred` uses the bounds' centre and lowest point; yaws come from the import report's bounds (05 S4, S5) | `Saved/showcase_import_report.json` |
| ⚠ caught in the first scout render: **camera heights from sea level on a sloping beach** | Cameras at the back of the beach were under the sand: a frame of nothing | Every height is "above the sand at this x" (`ground_z`) | A top-down scout render with the camera positions |
| **Forgetting that a spawn multiplies scales** | Props at the wrong size: the benchmark classes scale their root for the cubes (a crate 0.5, a boss (1, 1, 2)) | The request's scale is the inverse of the class's root scale (`Actor.cpp:4312-4321`, 05 N1) | Print the spawned actor's root scale |
| ⚠ caught in the first 4K render's log: **a translucent material on a Nanite mesh** | `LogStaticMesh: Warning: Invalid material [...] used on Nanite static mesh` once per spawned lantern | The scene script sets the lantern's glass slot on the mesh asset to the opaque emissive glass (05 S5) | Grep the render log for "Invalid material" |
| **Measuring a one-frame burst in the frame it happens** | The logged worst frame of a burst is an ordinary frame's length although the picture plainly hitched: `FApp::GetDeltaTime()` is the length of the frame before | Keep the measurement open one more tick (`bEntryTail`, 05 N1) | Compare with `stat unitgraph` in the same run |
| **Overrides left on a reused actor** | A pooled crate comes back with the previous look's material on its new mesh | `EmptyOverrideMaterials` before the new look's materials (05 N1) | Run Pooled for several waves and look for a prop with the wrong surface |
| **A reflected property called `Class`** | The editor Python script can't set it by keyword: `class` is a Python keyword | The member is `ActorClass` | The Python traceback |
| **Looking for an editor script's output in the queue's job log** | A job that ends in 7 s with an empty log and no assets | `unreal.log` writes to `SpawnPacer\Saved\Logs\SpawnPacer.log`; the scripts print `SHOWCASE …` lines there (05 S3) | Grep that file for `Traceback` |
| **Previewing a timed shot with another sample count** | The wave arrives at a different film frame in the final than in the preview: the game's clock steps once per temporal sample | `CFG_ShotPreview`: 1080p with the final's 4 samples (05 S6) | Compare the director's log times with the film frame numbers |
| ⚠ caught on the 4K frames of S4: **choosing the temporal sample count from a downsized frame** | At 1600 px a 2-sample frame looks clean; at 100 % the near cargo of a fast camera move shows each edge twice (two shutter positions) and thin defocused wires turn into ghost arcs | Look at one full-size crop of a moving and a slow shot before rendering the rest; spend samples where the parallax is close to the lens (S4: 8), keep 2 where the camera is slow or far (05 S6) | Crop the same region of two frames rendered with different presets |
| ⚠ caught on the 4K frames of S6: **a shallow-focus move that leaves its subject** | The last seconds of the close-up are soft all over: the camera slid past the barrel focused at 3.2 m | Use only the part of the shot that holds focus (`CUT` keeps 4 of 6 s), or animate the focus distance | A contact sheet of every 20th frame |
| **Summing the cut by hand** | The film comes out at a length you didn't plan (58.2 s instead of the 63.2 s meant, during this work) | Read the length `make_videos.py cinematic` prints, and ffprobe the file | `ffprobe -show_entries format=duration` |
| **Wrapping the modes round to Burst** | A "Burst" wave after a Pooled one arrives smoothly: parked actors are reused, nothing is spawned | The mode plan never goes back (`ModeOfCycle`, 05 N1) | The director's log line names the mode; `sp.Debug` shows the parked count |
| ⚠ caught in the first layout: **stopping the dart throwing at the wave size** | A thin, even scatter over the whole beach, and no visible wave front | Fill the rectangle, then keep the nearest N to the landing point (05 N1) | A top-down still |
| ⚠ caught in the first preview of the full beach: **a top-down still of a full wave** | A flat pattern that says nothing | The top-down still shows the nearest 150 places only, from 90 m: the half-disc of a wave front | Look at the still at thumbnail size |
| **A live camera path that turns back** (learned in UE5-UpdateBudget) | At the turning point the picture stands almost still and reads as a hang; the repeat check counts those frames | One one-way arc, longer than the recording (05 S6) | `measure_repeats.py` on the capture |
| **Retiming a hitch away** | The pacing-off part of the recording looks as smooth as the SpawnPacer part: each presented frame was laid out as one 1/60 s frame, whatever its real length | Frames that stayed up 45 ms or longer are held for their real length; the pacing-off part's repeats are reported separately (05 S9) | `gameplay_60.json` lists every held frame |
| ⚠ caught on the first take: **showing one long frame with the engine's smoothed graph** | The pacing-off wave's 76 ms frame is a small bump in `stat unitgraph`; before and after look nearly the same | `stat raw`: the graph plots each frame's own time (`UnrealClient.cpp:455-464`, 06 §47) | Look at the graph's title: "(Filtered timings)" or "(Raw timings)" |
| ⚠ caught on the first take: **two clocks treated as one** | Every label and every "wave requested" time is late by the same amount (0.78 s): the log's times were measured from the moment before ffmpeg was started, the video's from its first captured frame | Set the log's clock against the capture's with an event visible in both: the pacing-off waves' long frames (05 S9). The offset is written to `gameplay_60.json` | Compare a held frame's time with the logged request of the same wave |
| ⚠ caught in the first probe: **mapping CSV rows to waves by summed frame time** | Every slow frame was reported one wave late ("Paced: 205.9 ms"): the CSV starts with the map's loading frames, so its clock is not the world's | Take the wave from data in the same file: SpawnPacer's `Jobs` column marks each wave's entry and exit (05 S7) | A "paced" frame as long as a burst, exactly one cycle after the last real burst |
| ⚠ caught on the first frames: **a caption over the engine's graph** | The video's bottom-left caption and its gradient cover the frame-time graph, the one thing the viewer should watch | The real-time captions start right of the graph and their gradient fades out towards it (`LIVE_LEFT`, 05 S9); the two annotated real-time stills use the same caption for the same reason | Look at one captioned frame before encoding a minute of video |
| **Reading the graph's "budget" line as SpawnPacer's budget** | "33.9 ms (budget)" next to a system whose budget is 2 ms | It is the engine's `t.TargetFrameTimeThreshold` (`UnrealClient.cpp:1046-1049`); said in 08 and not relabelled in the picture | The engine source |
| **Reading a capped run's "worst frame 16.7 ms" as a cost** | A paced wave "costs 16.7 ms" | With `t.MaxFPS 60` no frame can be shorter than 16.7 ms: the value means no frame was late. The cost per frame is on the `sp.Debug` line (1.84 / 2.00 ms) | Compare with the bench's uncapped fixed-step numbers (README) |
