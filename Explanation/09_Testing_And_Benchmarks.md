# 09 · Testing And Benchmarks: SpawnPacer

**Rule:** every check is recorded with its date, its exact command and its result, **including failures**. Results are recorded as they happen, step by step. The final state of every phase and every success criterion is the last section, [Mega-polish finish](#mega-polish-finish-stage-a-2026-12-18).

**Every Unreal job below ran through the machine-wide queue** (`tools\ue_queue.py run --project P02 …`), never directly. The queue's job id is given so the full log can be found on the development machine.

---

## Phase 4 · Foundation checks (2026-11-21)

**Job `20261121_005146_3cea9c`** ("P02 Phase 4: build editor + game (Development), package Development, packaged smoke run"), one chained command, exit 0, 271.4 s:
`Tools\build.bat SpawnPacerEditor Development && Tools\build.bat SpawnPacer Development && Tools\package.bat Development && Tools\smoke_game.bat packaged`

| # | Check | Command (from `P02_SpawnPacer\`) | Result |
|---|---|---|---|
| F-1 | Editor target builds | `Tools\build.bat` (`SpawnPacerEditor Win64 Development`) | ✅ `Result: Succeeded` in 50.3 s; 12 actions (shared PCH, both module `.cpp`, two DLLs); **0 errors, 0 warnings**. Toolchain: MSVC 14.44.35229, Windows SDK 10.0.22621.0 |
| F-2 | Game target builds | `Tools\build.bat SpawnPacer Development` | ✅ `Result: Succeeded` in 38.3 s; 24 actions, linking one `SpawnPacer.exe`; **0 errors, 0 warnings** |
| F-3 | Package a **Development** build | `Tools\package.bat` | ✅ `BUILD SUCCESSFUL`, `BuildCookRun time: 144.70 s`; cook: 516 packages cooked (7 skipped by platform), **`Success - 0 error(s), 0 warning(s)`**; three `UnrealPak` runs exit 0. Output `Build\Windows\` (≈ 983 MB, git-ignored) |
| F-4a | Packaged game on the real GPU (first run) | `Tools\smoke_game.bat packaged` (then the bootstrap `Build\Windows\SpawnPacer.exe -windowed -ResX=1280 -ResY=720 -nosound -unattended -traceautostart=0 -ExecCmds="quit" -log -abslog=…`) | ✅ exit 0. `SpawnPacerCore` mounted; D3D12, SM6; **chosen adapter 0 = NVIDIA GeForce RTX 5070 Laptop GPU** (driver 610.47), not the integrated Intel GPU; `Template_Default` loaded in 0.144 s; clean `RequestExit(0)`. **0 errors, ⚠ 1 warning:** `LogEnhancedInput: Warning: UEnhancedInputLocalPlayerSubsystem … does not have a valid PlayerInput object. Failed to load user settings.` |
| F-4b | The same after the fix: `DefaultInput.ini` with the template's two input-class keys (05 A7), and the smoke script switched to the real game exe (05 A8) | Job `20261121_011548_19bb05`: `Tools\package.bat Development && Tools\smoke_game.bat packaged` (`Build\Windows\SpawnPacer\Binaries\Win64\SpawnPacer.exe -windowed -ResX=1280 -ResY=720 -nosound -unattended -traceautostart=0 -ExecCmds="quit" -log -abslog=…`) | ✅ job exit 0 in 70.1 s. Package: `BUILD SUCCESSFUL`, `BuildCookRun time: 64.45 s`, 516 packages cooked, cook **`Success - 0 error(s), 0 warning(s)`**. Game: exit 0; base directory `Build/Windows/SpawnPacer/Binaries/Win64/` (the real exe); `SpawnPacerCore` mounted; adapter 0 = RTX 5070 Laptop; `Template_Default` loaded in 0.087 s; clean `RequestExit(0)`. **0 errors, 0 warnings** (`: Warning:` and `: Error:` counts in the game log are both 0) |
| F-5 | Remove the engine-written `SecurityToken`: the `AndroidFileServer` plugin disabled in the `.uproject` and its block deleted from `DefaultEngine.ini` (05 A1, A7) | Job `20261121_014927_d6d7e7`: `Tools\build.bat SpawnPacerEditor Development && Tools\build.bat SpawnPacer Development && Tools\package.bat Development && Tools\smoke_game.bat packaged` | ✅ job exit 0 in 104.4 s. Editor build `Result: Succeeded` (4 actions, 10.9 s), game build `Result: Succeeded` (20.4 s), **0 errors, 0 warnings**. Package: `BUILD SUCCESSFUL` (66.3 s), 516 packages cooked, cook **`Success - 0 error(s), 0 warning(s)`**. **After the cook (which runs the editor), `DefaultEngine.ini` is unchanged: 0 `AndroidFileServer` or `SecurityToken` lines**, so the block is no longer written. Smoke run: exit 0, adapter 0, map in 0.092 s, **0 warnings, 0 errors** |

**What F-4a taught us:**
1. **A warning in a run is a defect, even when the build is clean.** The cause was read in the plugin source (`EnhancedInputSubsystems.cpp:115–119`): Enhanced Input is enabled by default, but without a `DefaultPlayerInputClass` setting the engine creates the classic player input. The fix is the two lines Epic's template uses, not a copy of the template's whole input file.
2. **The real exe, not the bootstrap.** The first run used `Build\Windows\SpawnPacer.exe`, a small launcher that starts the real game. For a smoke run that is harmless, but the benchmark launcher must see the game's own exit code, so both now use `Build\Windows\SpawnPacer\Binaries\Win64\SpawnPacer.exe`.

**Observations recorded for later steps (not defects):**
- **PSO creation on the first frame:** `LogPSOHitching: Encountered 50 PSO creation hitches so far (4 graphics, 46 compute). 0 of them were precached.` and `Waited for PSO creation for 100.000000ms`, both on frame 0 at startup, before any gameplay. F-4b, the second run of the same build, logged one PSO precache miss instead. This cold/warm difference is the evidence behind H6 (cold first spawn) and why every batch has a discarded priming run and a warm-up. The benchmark CSV records the `PSO/*` columns (seen in UE5-UpdateBudget captures) so first-use PSO cost during a wave is visible.
- **Slow shutdown, first run only:** in F-4a, 27 s passed between `Slate User Destroyed` and `LogExit: Preparing to exit`; in F-4b the same gap was 5 ms. The cause was not investigated **[unverified]**. F-4a was the first run of a fresh build on this machine, and it also had 50 PSO creation hitches where F-4b had one PSO precache miss (`Encountered a new graphics PSO … (PSOPrecacheState: Missed)`). So first-run work that a warm driver cache avoids is the likely explanation **[inferred]**. It doesn't affect measurements (captures end before exit), but the benchmark launcher's per-run timeout must allow for a slow first run, and the priming run absorbs it.
- **Engine-written config:** the first cook's editor run appended an `AndroidFileServerRuntimeSettings` block, with a random `SecurityToken`, to `DefaultEngine.ini`. It was first left as written, then removed in F-5 by disabling the plugin (05 A1, A7).

**CPU-pinning helper:** `python -I Tools\perf_cores.py` prints `0xFFFF` (P-cores = logical CPUs 0–15) on this machine, 2026-11-21. The copied `KERNEL32` setup, `performance_core_mask`, `pin_self` and `applied_mask` are identical to UE5-UpdateBudget's current `run_bench.py` (`diff` empty). A one-off check in a throwaway Python process: `applied_mask()` read `0xFFFFFF (all logical processors)`, `pin_self(0xFFFF)` returned `True`, and `applied_mask()` then read `0xFFFF (performance cores only; hybrid CPU)`. Builds and smoke runs are not pinned; timed runs will be (01 §7).


---

## Step S1 · Workload and baseline B0 (2026-11-21)

All runs: packaged Development build, real GPU (RTX 5070 Laptop, adapter 0), 1280×720 windowed, fixed step `-deterministic -FPS=60`, P-core pinned (`applied_mask` 0xFFFF), AC power, power plan "Turbo". These are **checks, not results**.

| # | Check | Result |
|---|---|---|
| S1-a | **Build** (jobs `20261121_024900_6928b5` and, after the exit-code fix, `20261121_025813_920cda`) | ✅ Editor and game Development targets `Result: Succeeded`, the four new `.cpp` files compiled, **0 errors, 0 warnings**; package `BUILD SUCCESSFUL`, cook `Success - 0 error(s), 0 warning(s)` (519 packages, 3 more than in Phase 4, after `/Engine/BasicShapes` was added to the cook) |
| S1-b | **Determinism:** the same seed gives the same wave | ✅ All 9 runs of batch `2026-11-21_031105_calib` (seed 1) logged `wave hash 0x29FD2F1C` |
| S1-c | **A run with invalid settings quits at once with a failure code** (`-SPWaveSize=10 -SPConfig=B1 -SPExit`, B1 not implemented in S1) | ❌ then ✅. First run: the error was logged and the game quit after 2.5 s, but with **exit code 0**. Cause: a clean `RequestExitWithStatus` on Windows only posts a quit message and the process returns the engine's own error level (05 B4). Fixed (`QuitRun` forces the exit for a non-zero code); re-run: **exit code 2 after 1.5 s** |
| S1-d | **B0 behaves as designed** | ✅ In every run: 3 waves; the run report shows `ready` = 500 and latency 0 frames for every wave (the whole wave in its request frame); every wave and despawn event present; `DespawnComplete` on the despawn frame; 0 log errors and 0 log warnings; 2 PSO events per run |
| S1-e | **The B0 wave hitches** | ✅ Every wave frame is over 33.3 ms (3 of 3 per run). How much over depends on the BeginPlay work: the S2 calibration below |

The S1 checks above ran inside the S2 calibration job, using the S2 harness (`run_bench.py`) before it was committed: one job instead of two in a busy machine queue.

**Audit trail for S1:**
- `code-review` (medium): 8 findings, 1 important + 7 nits, **all fixed**:
  - (important) timing validation accepted a negative `-SPGCAfter`;
  - "ready" was sent from the brain's BeginPlay, before the actor's own BeginPlay finished;
  - a refused run with `-SPExit` idled until its timeout;
  - an incomplete wave reported `ready=0`;
  - bosses took the rounding remainder (10% of a 10-actor wave);
  - the grid was off-centre when the last row is partly filled;
  - `AActor` / `UWorld` were not forward-declared in `SPBaselineSpawner.h`;
  - the run tag was not sanitised, and `-SPExit` would have closed the editor in PIE.
- `simplify`: done as a structured self-review on the four angles (reuse, simplification, efficiency, altitude) instead of four review agents, because the project brief allows no sub-agents. Applied:
  - (efficiency) part names built once instead of `FString::Printf` in every spawned actor's constructor, which was measured cost a real class doesn't have;
  - (simplification) two completion booleans replaced by the wave record's own fields, and the spawn counter derived from `Live`;
  - (altitude) one `QuitRun` decides whether to quit.
  - Reuse: nothing to reuse yet; the engine's `Algo::RandomShuffle` uses the global random stream, so the seeded Fisher–Yates stays.
- Found by the first run: the exit-code behaviour (S1-c).


---

## Step S2 · Harness and calibration (2026-11-21)

Batch **`2026-11-21_031105_calib`** (job `20261121_025813_920cda`): B0 only, BeginPlay work 0 / 2000 / 4000 / 8000 iterations, 2 runs each + 1 priming run, wave size 500, 3 waves per run. Same build and environment as S1 (the manifest records `cpu_affinity: 0xFFFF (performance cores only; hybrid CPU)`, AC power, power plan Turbo). A run takes about 12 s of wall time: fixed step runs as fast as the frames allow, so 36 simulated seconds of capture at about 4 ms per frame pass quickly.

| # | Check | Result |
|---|---|---|
| S2-a | **Tool self-test** (`python -I csv_stats.py --selftest`) | ✅ percentiles 5.5 / 9.55 / 9.91 on 1…10; event parsing; windows; the FrameTime lag; hitch counts; latency |
| S2-b | **Where a frame's time is written** | ⚠ finding: on every B0 wave row, `SPBaseline/WorkMs` ≈ 34–55 ms and `GameThreadTime` ≈ 40–59 ms, but `FrameTime` ≈ 2–11 ms; the **next** row's `FrameTime` holds the spike. The engine computes `FrameTime` at the start of the next frame (01b B-7). `csv_stats.py` now reads `FrameTime` one row later (`FRAME_TIME_LAG`); the summary below was recomputed from the raw CSVs with that rule (the manifest is unchanged) |
| S2-c | **Calibration of the BeginPlay work** | Table below |
| S2-d | **Despawn and GC** (H5) | B0's destroy of 500 actors costs about 6–9 ms of spawner work (D-window max 11–14 ms frame time), and the forced full GC frame about 7–10 ms. **No frame over 33.3 ms in any D or GC window.** At this workload, H5 ("destroy and GC hitch like spawning") is not supported for B0; the S3 baseline batch measures it properly |
| S2-e | **Run-to-run spread of a single spike frame** | Large: the same setting gives wave-frame maxima from 41 to 61 ms (work 2000). One frame's cost depends on cache and scheduler state, so hitch metrics need several waves and runs, which the protocol already has (3 waves × 6 runs in the main batch) |

**S2-c: B0 wave frame against BeginPlay work** (median across 2 runs [min–max]; 100 enemies per wave do the work):

| Work (iterations) | Wave window FrameTime max (ms) | Spawner work in the wave frame, max (ms) | Pre-wave median (ms) | Frames > 33.3 ms per run |
|---|---|---|---|---|
| 0 | 43.11 [40.50–45.72] | 38.90 [36.44–41.36] | 2.91 | 3 (one per wave) |
| 2000 | 51.03 [41.30–60.76] | 46.25 [37.74–54.76] | 2.92 | 3 |
| 4000 | 49.17 [43.82–54.53] | 44.93 [40.39–49.48] | 2.87 | 3 |
| 8000 | 56.40 [53.73–59.07] | 52.27 [49.77–54.77] | 2.92 | 3 |

**Decision: 20000 iterations.**
- Across the 24 wave frames, the spawner's work grows about **1.7 ms per 1,000 iterations** for the wave's 100 enemies: about 17 ns per iteration per enemy (mean spawner work over the six wave frames of each setting: 36.5 ms at 0, 49.8 ms at 8000).
- The 01 §6.1 target is a plain-`SpawnActor` wave frame of at least 66.7 ms. Extrapolating linearly, 20000 iterations give about 36.5 + 1.66 × 20 ≈ 70 ms of spawn work, so the frame lands above the target with some margin. Each enemy's BeginPlay then does about 0.33 ms of set-up work. That is heavy, but plausible for an enemy that builds its AI and loads its data, and it is synthetic and stated as such (02 §13).
- The steady state stays far below the 12 ms ceiling: pre-wave median 2.9 ms, wave-window median about 3.7 ms with 500 live actors. So the 2 ms budget fits easily.
- `run_bench.py` now passes `-SPWork=20000` by default. **The extrapolation is checked, not assumed:** the S3 baseline batch reports B0's wave-frame maximum at 20000, and if it is below 66.7 ms the value is raised before any SpawnPacer code exists.

**Audit trail for S2:**
- The tools are copies of UE5-UpdateBudget's, adapted. S2-b was found by reading the calibration CSVs row by row before trusting the summary. The summary's spawn-work column was changed from p99 to max for the same reason (a p99 over 240 frames hides the one frame that does a whole B0 wave).
- `code-review` (medium) on both tools: 9 findings, 5 important + 4 nits, **all fixed** (05 C1–C2):
  - windows now clipped to the batch's own script timings;
  - failed runs excluded from the summary and listed;
  - wait after `taskkill` and catch a locked file;
  - AC power from `PowerOnline`;
  - a wave that never completes is a failure;
  - FrameTime rows counted separately;
  - at least 2 runs per combination;
  - `_W<work>` in the naming rule;
  - latency as median across runs.
- `simplify` (self-review, four angles): events parsed once per capture (efficiency). Nothing to reuse beyond the copied functions; no altitude issue.
- The calibration summary was recomputed with the reviewed tools; every number in S2-c is unchanged.


---

## Step S3 · Baselines B1–B3 and the baseline batch (2026-11-21)

Job `20261121_032954_d2b651`: build, package, then batch **`2026-11-21_035912_baseline`** (B0, B1, B2, B3 × 4 interleaved runs + 1 priming run; wave size 500, 3 waves, BeginPlay work 20000, B1 cap K = 14, B2 budget 2.0 ms) and batch **`2026-11-21_040413_spawntimer`** (one B0 run with the engine's `spawnactortimer`). Same environment as S1/S2 (`applied_mask` 0xFFFF, AC power, power plan Turbo). **This is the bar SpawnPacer must clear, captured before any SpawnPacer code exists.**

| # | Check | Result |
|---|---|---|
| S3-a | **Build** | ✅ Editor and game Development targets `Result: Succeeded`, **0 errors, 0 warnings**; package `BUILD SUCCESSFUL`, cook 0 errors, 0 warnings |
| S3-b | **Every run valid** | ✅ 17 runs + 1: all exit 0, 3 waves each, every wave completed, 0 log errors, 0 log warnings; no run excluded from the summary |
| S3-c | **Calibration confirmed** (S2-c) | ✅ B0's wave frame at work 20000: max **84.2 ms** [75.6–97.6], above the 66.7 ms target in every run |

**The baseline matrix** (median across 4 runs [min–max]; ms; summary [2026-11-21_035912_baseline](../Benchmarks/Summaries/2026-11-21_035912_baseline_summary.md)):

| Config | W max FrameTime | Frames > 33.3 ms (W, sum of 4 runs) | Spawn frames / run | Spawn work p99 | Spawn work max | Spawn frames > 1.1 × 2 ms | Wave latency (frames) | D max FrameTime | GC max FrameTime |
|---|---|---|---|---|---|---|---|---|---|
| B0 plain `SpawnActor` | 84.17 [75.59–97.56] | **12** (every wave) | 3 | 79.52 | 79.61 | 12 / 12 | 0 | 12.91 | 9.01 |
| B1 deferred, 14 per frame | 8.81 [7.95–11.33] | 0 | 108 | 4.40 [3.83–4.85] | 4.63 [4.35–5.71] | **320 / 432 (74%)** | 35 | 5.48 | 8.95 |
| B2 time cap 2 ms, checked between items | 7.57 [6.40–8.07] | 0 | 132 | 2.60 [2.51–2.69] | 2.75 [2.64–2.86] | **197 / 528 (37%)** | 42 [41–43] | 8.07 | 8.93 |
| B3 simple pool | 17.37 [16.53–17.84] | 0 | 3 | 10.87 | 10.92 [9.85–11.43] | 12 / 12 | 0 | 13.12 | 8.91 |

The pre-wave median is 3.1 ms in every configuration and the wave-window median 4.0–4.2 ms, so the scene is light and the spawn work dominates the spikes.

**Hypotheses after the baseline batch:**

| # | Hypothesis | Status |
|---|---|---|
| H1 | Registration dominates spawn cost | **Supported, partly.** In B1, `SpawnActor` with `bDeferConstruction` (construction **and** native registration) is **57%** of the spawn time in every run (145–177 ms against 110–129 ms for `FinishSpawning`, over 3 waves). `FinishSpawning` includes the enemies' calibrated BeginPlay work (about 33 ms per wave), so without it construction + registration would dominate further. Separating construction from registration needs the per-stage timing of S5 |
| H2 | Cost grows with component count | **Supported.** Engine `spawnactortimer`, per class: drone (1 part) 0.046 ms, crate (3 colliding parts) 0.110 ms, grunt (6 parts, + ~0.33 ms BeginPlay work) 0.446 ms, boss (24 parts, + the same work) 0.648 ms. Without the BeginPlay work, about 0.12 ms for 6 parts and 0.32 ms for 24: close to linear, about 13–16 µs per visual part; colliding parts cost about twice as much |
| H3 | A count cap fails with mixed classes | **Confirmed.** B1's spawn frames swing with the classes at the head of the queue: 74% of them are over 1.1 × the 2 ms budget it was tuned for, max 4.6 ms |
| H4 | A time cap checked between items overruns by up to one item | **Confirmed.** B2 is over 1.1 × budget in 37% of its spawn frames; max 2.75 ms = the budget plus about one grunt or boss |
| H5 | Destroy and GC hitch like spawning; pooling removes them | **Not supported at this scale.** Destroying 500 actors costs at most 8.9 ms (B0), and the forced GC frame peaks at about 9 ms in **every** configuration, pooled or not. No D or GC frame is over 33.3 ms |
| H6 | First spawns cost more | **Weak at this scale.** The priming run's B0 wave frame (85.2 ms) is within the measured runs' range (75.6–97.6 ms); PSO events: 2 per run, at start-up |
| H7 | Re-activating a whole pool in one frame is not free | **Confirmed.** B3's acquire frame does 10.9 ms of work (500 actors: about 22 µs each) and parking 7.4 ms. Still about **7×** cheaper than spawning (9.3 ms per wave against B0's 76.5 ms of spawn work) |
| new | **Spreading spawns costs more in total** | B1 and B2 do 98 and 95 ms of spawn work per wave against B0's 76.5 ms in one burst: about **25% more**, presumably because a burst runs with warm caches [inferred]. A cost of pacing that SpawnPacer will pay too, and is reported |

**What this changes (stated plainly):**
- **At this workload, any pacing removes the hitch.** B1, B2 and even the simple pool B3 have **0 frames over 33.3 ms**. So SC1 still has to pass, but it **cannot distinguish** SpawnPacer from the existing patterns here.
- The measurable difference that remains is **budget adherence (SC3)**. B2, the Mass / SpawnBudget model, exceeds 1.1 × its own budget in 37% of its spawn frames, and B1 in 74%. Then the **tail** (SC2: B2's max 7.57 ms is the bar), the **latency** paid (SC4: B2 takes 42 frames), and the pool (SC5, SC6).
- **No single actor exceeds the 2 ms budget** (the boss is 0.65 ms), so the per-component split (S6) has nothing to fix at 2 ms. It can only matter at the 1 ms budget of the sweep or with heavier actors, and the ablation will show whether it does, not assume it.
- The targets of 01 §6.4 stay as they were fixed; nothing is reframed. The README and 01 say this in one line each.

**Audit trail for S3:**
- `code-review` (medium) on the diff: 9 findings, 5 important + 4 nits, **all fixed** (05 D1–D3):
  - a reused drone flew back to the park location;
  - a despawn left unserved spawns that leaked into the next cycle;
  - a pool miss dropped the request;
  - the pool fill could land in the capture with a zero warm-up;
  - parked enemies kept thinking;
  - per-item setup inside the timed loop;
  - "Destroyed" overcounted;
  - `TOptional::GetValue` without a check;
  - docs not yet updated.
- While fixing them, one of my own fixes (filling the pool in `OnWorldBeginPlay`) was found wrong before it was built: the world hadn't begun play, so BeginPlay would have run after parking. It was reverted to the first warm-up frame (05 D3).
- `simplify` (self-review, four angles): no further change.
- Tools: `csv_stats.py` gained per-window statistics of the frames that did spawn work, with the count over 1.1 × budget (SC3), and `run_bench.py --resummarize` rebuilds a summary from raw data. The S2 calibration and S3 baseline summaries were rebuilt with it; their manifests are unchanged.
- Shared-scratchpad rule (brief §2 rule 11): drafts now live in the git-ignored `_wip\`. My files in the shared scratchpad were checked by content and moved to `scratchpad\p02_spawnpacer\`. Every tracked and pending file was searched for other projects' identifiers: none.


---

## Step S4 · Pure policy and its unit tests (2026-11-21)

Job `20261121_041329_4292c1`: build the editor and game Development targets, then `Tools\run_tests.py --filter SpawnPacer --expect 8` (the editor, headless, runs every test whose path starts with `SpawnPacer`; 05 E4). Nothing timed: S4 has no benchmark.

| # | Check | Result |
|---|---|---|
| S4-a | **Build** | ✅ Editor and game Development targets `Result: Succeeded`, **0 errors, 0 warnings** |
| S4-b | **8 policy tests, all passed** | ✅ `run_tests: 8 tests (expected at least 8), 0 not passed, editor exit code 0` |

| Test (`SpawnPacer.Policy.…`) | What it proves (roadmap S4 check) |
|---|---|
| `EstimatorFollowsRfc6298` | The estimator matches a hand calculation, including the deviation updated with the **old** mean |
| `ColdKeyIsPredictedAsTheBudget` | Cold key = the cold value (the budget); one sample warms it; another component is another key |
| `NeverStartsAJobThatWontFit` | Never starts a job predicted not to fit (3 of 5 × 0.6 ms in 2 ms) |
| `FirstJobAlwaysRunsAndIsCountedForced` | The first job always runs and is counted forced when predicted over the budget |
| `ColdJobRunsOnlyFirst` | A cold job runs only as a frame's first job, **also after a first job that measured 0 ms** (the code-review case) |
| `EmptyQueueDoesNothing` | An empty queue is fine |
| `ManyTinyJobsStopAtTheBudget` | 1,000 tiny jobs stop at the budget, never above it |
| `OverrunIsReportedAndLearned` | An overrun is reported as spent, never hidden, and the model learns from it |

**Audit trail for S4:**
- `code-review` (medium) on the diff: 6 findings, 1 important + 5 nits, **all fixed**:
  - **important:** a cold job could run second after a first job that measured about 0 ms (`0 + budget > budget` is false). The rule is now an explicit check, with a test for that case (05 E2, E3; 02 §2, §6.3, §7 updated: the design said "cold = predicted as the budget" and relied on it);
  - the docs were not yet written (they are now: 04 §15–18, 05 Part E, 06 §19–21, 07, this section);
  - `--expect` had a default of 1, so a stale build could pass: it is now required, and tests are counted once each by path;
  - the class in the cost key was a raw `UClass*`, which a Blueprint class recompiled at the same address could inherit: now `TObjectKey<UClass>` (06 §20);
  - a log still locked by a running editor crashed the runner with a traceback: it now fails with a clear line;
  - two tests read `Find()` without a null check: now `TestNotNull` first.
- While checking the runner I found its draft docstring wrong: the engine's automation runner **does** exit with −1 when a test reports an error (`AutomationCommandline.cpp:493–504`). The script now checks the exit code too; it still parses the result lines, because exit code 0 can't say which tests ran.
- `simplify`: run as a structured self-review on the four angles (the brief allows no sub-agents, so the skill's parallel reviewers were not started):
  - **reuse:** `run_tests.py` repeated `run_bench.py`'s launch–wait–kill, without the wait timeout after a kill: both now call one `run_and_reap` (05 E5), checked on a normal exit (code 3) and a timeout (killed after 1.2 s);
  - **simplification:** the fake queue's two parallel arrays became one array of jobs;
  - **efficiency:** the scheduler looks a key up twice per job (`IsCold`, `Predict`): tens of nanoseconds against jobs of microseconds, and folding them would duplicate the prediction formula. **Skipped**;
  - **altitude:** the explicit cold check *is* the design's rule, not a patch on it. No change.
- Tests flags: `ProductFilter` (a project's tests) with Editor and Client contexts, as UE5-UpdateBudget's tests use.
- Audits before the commit: `check_links.py` 0 problems; no banned words, personal paths or emails; no stray control characters; `git status` shows only this project's files.


---

## Step S5 · Subsystem, staged spawn, and the first SPS run (2026-11-21)

Job `20261121_051002_175d01`: build both Development targets; `run_tests.py --filter SpawnPacer --expect 17`; package; then batch **`2026-11-21_061433_sps_first`** (SPS × 1 run + 1 priming run; wave 500, work 20000, budget 2.0 ms; grunts and bosses `Deferred`, drones and crates `Whole`). Environment as in S1–S3 (`applied_mask` 0xFFFF, AC power, Turbo).

| # | Check | Result |
|---|---|---|
| S5-a | **Build** | ✅ Editor and game `Result: Succeeded`, **0 errors, 0 warnings**; package `BUILD SUCCESSFUL`, cook 0 errors, 0 warnings |
| S5-b | **17 tests, all passed** | ✅ 8 policy (S4) + 9 subsystem tests (05 F4), `editor exit code 0` |
| S5-c | **The run is valid and the same workload** | ✅ exit 0, 3 waves, every wave complete, 0 log errors or warnings; wave hash `0x29FD2F1C`, the same as every baseline run; `SpawnPacer totals: 3000 completed, 0 dropped, 0 cancelled` (1,500 spawns + 1,500 releases) |

The roadmap's three named tests are `ActorDestroyedBetweenStagesIsDropped`, `SpawnFromInsideBeginPlay` and `WorldEndsWithRequestsPending`. The other six check both split modes, cancellation (including from inside a request's own callback), release (including of a half-spawned actor) and priorities.

**The first SPS run against the S3 baselines** (one run, so no spread yet; ms; summary [2026-11-21_061433_sps_first](../Benchmarks/Summaries/2026-11-21_061433_sps_first_summary.md)):

| | SPS (1 run) | B2, the time cap (4 runs, 09 S3) | B1, the count cap |
|---|---|---|---|
| W max FrameTime | **6.59** | 7.57 [6.40–8.07] | 8.81 [7.95–11.33] |
| W p99 FrameTime | 5.88 | 6.42 [5.98–6.73] | — |
| Frames > 33.3 ms (W and D) | **0** | 0 | 0 |
| Spawn frames per run (W) | 152 | 132 | 108 |
| Spawn work p99 / max | **2.18 / 2.35** | 2.60 / 2.75 | 4.40 / 4.63 |
| Spawn frames > 1.1 × budget | **2 of 152 (1.3%)**, neither forced | 197 of 528 (37%) | 320 of 432 (74%) |
| Wave latency, frames (per wave) | 47, 55, 47 | 42 [41–43] | 35 |
| Spawn work per wave | 81 / 100 / 88 ms | 95 ms | 98 ms |
| Mean work in a spawn frame (utilisation of 2 ms) | 1.69–1.83 ms (**0.85–0.92**) | about 2.16 ms (1.08) | — |

**Against the targets of 01 §6.4, on this one run (the matrix decides):**
- **SC1 ✅:** 0 frames over 33.3 ms in W and D.
- **SC2, not yet:**
  - the max (6.59 ms) is far below B0, B1 and B3 but inside B2's run range, so it isn't separated;
  - the p99 (5.88 ms) is 0.07 ms over its bound (pre-wave median 2.81 + budget 2.0 + 1.0 = 5.81 ms).
- **SC3, narrowly missed:** 98.7% of spawn frames within 1.1 × budget, against the ≥ 99% target (B2: 63%, B1: 26%).
  - Both overruns are in wave 3, not in the cold start, and neither was forced.
  - In one, 3 jobs predicted at 0.75 ms together took 2.35 ms: an outlier no history predicts.
  - The other ran 14 jobs to 2.27 ms.
- **SC4 ✅ on utilisation (0.85–0.92 ≥ 0.75), and latency is the price, as stated:** 47–55 frames against B2's 42.
  - The summed predictions were about 1.6 × the measured work (K = 2): headroom that buys adherence and costs frames.
  - That trade-off is what the K sweep of Phase 8 measures. Nothing is tuned to this run.
- The deferred split's own cost is small: per wave, `ConstructMs` + `FinishMs` = 46–55 ms for the 100 deferred enemies, and `SpawnMs` = 35–45 ms for the 400 whole ones.

**Audit trail for S5:**
- `code-review` (medium) on the diff: 5 findings, 3 important + 2 nits, **all fixed**, with 2 new tests:
  - **important:** a cancel from inside a request's own Construct job left the actor half-spawned. Cancellation is now a flag, resolved from the request's state when it reaches the head (05 F2; test `CancelFromInsideInitialize`);
  - **important:** releasing a half-spawned actor queued a second request that raced its Finish job. The spawn request itself now becomes the release, as 02 §8 requires (test `ReleaseOfAHalfSpawnedActor`);
  - **important:** the plugin's subsystem ran and published in every Game world, so an idle 0.01 ms frame could be read as a baseline's spawn work. It now does nothing until first used, and the summary reads each configuration's own column (05 F2, F5);
  - a release whose actor was already gone counted as completed: now `Dropped`;
  - the director kept one pair of batch ids, so a late despawn could be written to the next cycle's record: now per record (05 F3).
- `simplify` (self-review, four angles): one candidate (sharing a struct between the per-frame and total outcome counters) **skipped**, because it made `End()` harder to read for three fields. No other change.
- **Two design changes, recorded in 02 §15:**
  - SpawnPacer works on `OnWorldPostActorTick` instead of as a tickable, so requests are always served in the frame they are made. This resolves the one-frame risk 02 §15 recorded in S1.
  - "Whole" with an `Initialize` callback is a deferred spawn finished in the same job (the same engine work, `Actor.cpp:4357–4360`).
- The director's wave completion moved into `NotifyActorReady()`. For the baselines this is the same frame as before, so their results stand.
- The S3 baseline summary was rebuilt with `--resummarize` for the new SC3 column. Every earlier cell is unchanged and the new one is `n/a`.
- Audits before the commit: `check_links.py` 0 problems; no banned words, personal paths or emails; no stray control characters; `git status` shows only this project's files.


---

## Step S6 · Per-component split and the split ablation (2026-11-21)

Jobs:
- `20261121_062926_ec426f`: build both targets; `run_tests.py --expect 20`; package; a first ablation batch (`2026-11-21_081704_split`, 4 runs each).
- `20261121_082445_89a529`: the **balanced** ablation, `2026-11-21_090236_split_balanced`, with 6 configurations × 6 runs + 1 priming run.
- `20261121_082530_a65b28`: build both targets and the 20 tests again, after the simplify change.

| # | Check | Result |
|---|---|---|
| S6-a | **Build** | ✅ both targets `Result: Succeeded`, **0 errors, 0 warnings**, in both build jobs; package `BUILD SUCCESSFUL`, cook 0 errors, 0 warnings |
| S6-b | **20 tests, all passed** | ✅ 9 policy (new: `UnseenComponentIsPredictedFromItsFamily`) + 11 subsystem (new: `PerComponentBeginPlaySeesEveryComponent`, `PerComponentRegistersOneComponentPerJob`; three extended to PerComponent), `editor exit code 0`, in both test runs |
| S6-c | **Every ablation run valid** | ✅ 37 of 37 runs exit 0, 3 waves complete, 0 log errors or warnings |
| S6-d | **Rotation balanced** | ⚠ → ✅ The first batch passed `--runs 4` for 6 configurations, and the script warned "the rotation is unbalanced". The brief requires balanced runs, so it was **re-run with 6 runs**. The first batch's files are kept and labelled superseded; nothing below uses it |

The roadmap's test is `PerComponentBeginPlaySeesEveryComponent`: a split spawn shows BeginPlay the same 4 registered components as a whole spawn, and the parts stand where they should.

**The split ablation, balanced** (6 runs each, median [min–max]; W window; summary [2026-11-21_090236_split_balanced](../Benchmarks/Summaries/2026-11-21_090236_split_balanced_summary.md)). `SPS` has the boss PerComponent (the S6 default); grunts are Deferred in every row.

| Budget | Boss | Frames > 33.3 ms | W max FrameTime | Spawn frames over 1.1 × budget, of about N (the median spawn frames per run × 6 runs) | Forced frames | Spawn work max | Wave latency, frames |
|---|---|---|---|---|---|---|---|
| 2 ms | **PerComponent** | 0 | 6.47 [6.25–7.60] | **3 of ~996 (0.3%)** | 0 | 2.22 [2.08–2.33] | 54 [50–63] |
| 2 ms | Deferred | 0 | 6.56 [6.31–8.73] | 1 of ~996 (0.1%) | 4 | 2.04 [1.99–2.60] | 54.5 [51–101] |
| 2 ms | Whole | 0 | 6.55 [6.34–11.63] | 9 of ~1002 (0.9%) | 7 | 2.37 [2.29–2.78] | 54 [49–128] |
| 1 ms | PerComponent | 0 | 5.83 [5.43–6.85] | 25 of ~2748 (0.9%) | 8 | 1.41 [1.17–1.47] | 153 [144–162] |
| 1 ms | Deferred | 0 | 5.94 [5.38–10.77] | 16 of ~2754 (0.6%) | 9 | 1.32 [1.16–1.45] | 152 [142–157] |
| 1 ms | Whole | 0 | 5.61 [5.45–8.09] | 24 of ~2676 (0.9%) | **81** | 1.43 [1.23–1.78] | 144 [139–217] |

**What the ablation shows (stated plainly):**
- **Splitting the boss matters only where one boss no longer fits the budget.**
  - At 2 ms the three modes are the same within noise: no hitches, the same latency, and 0.1–0.9% of spawn frames over 1.1 × budget.
  - At 1 ms the whole boss is predicted over the budget, so it runs alone as a **forced** job: 81 forced frames, against 8–9 when it is split.
- **PerComponent buys nothing over Deferred for this boss.**
  - Its 23 cones have no collision, and registering all of them costs less than the 1 ms budget.
  - The Deferred seam (registration in one job, BeginPlay in the next) already cuts the boss below the budget.
  - PerComponent adds 23 jobs and has slightly more overruns at 1 ms (25 against 16), which is within noise across 6 runs.
  - The per-component seam would matter for actors whose registration alone exceeds the budget (many colliding parts, 01 H2). This demo has none, and the result is reported as it is.
- **A whole boss completes slightly sooner at 1 ms** (144 against 152–153 frames), because a forced job finishes in one frame. That speed is bought with the 81 frames over budget.
- **SC3 at the project's 2 ms budget:** 99.7% of SPS spawn frames are within 1.1 × budget (≥ 99% target met in this batch). The S5 single run had 98.7%.
- **One environmental disturbance, reported and not excluded.**
  - In rotation round 6, three consecutive runs took 13–19 s instead of 11–12 s, with wave latency 101–128 frames (2 ms) and 217 (1 ms).
  - That points to a machine-wide slowdown at that time, not to a configuration. The rotation spread it over three configurations, and the medians are unaffected.
  - It also shows a weakness worth knowing: a burst of slow measurements inflates the estimator's deviation, so jobs run alone for a while. That costs latency, never budget.

**Audit trail for S6:**
- **Design check before any code:** per-component keys would have made each of the boss's 23 parts a cold job, and a split request holds its queue's head. The first boss would have stalled its queue for about 25 frames. Fixed with the **family prior** (05 G1; 02 §7, §15).
- `code-review` (medium): 9 findings, all nits, **all fixed**:
  - a comment stated engine behaviour wrongly (`GetUnregisteredParent` registers a parent first only if its own flag is set); corrected after reading the function;
  - the brain was held back too: now scene components only, which also keeps the family's samples comparable;
  - gone or already-registered parts made near-0 ms "jobs": now skipped;
  - `-SPBossSplit` accepted the generated `_MAX`: now bounded;
  - a three-way ablation needs `SPSBossDeferred`: added;
  - the every-mode test never reached a Register job: now uses the parts actor;
  - the per-job test assumed budget 0 means one job per frame: now counts jobs;
  - `PostRegisterAllComponents` runs before the held-back parts: documented as a limit (02 §13);
  - the split-mode metadata appeared in baseline runs: now `n/a` there.
- `simplify` (self-review, four angles): one change. The "skip held-back parts, then Finish" logic existed twice, and is now one helper, `SkipToNextHeldBack`. That change was built and tested again in job `20261121_082530_a65b28`.
- `SPS` changed meaning in S6 (boss PerComponent; the S5 batch had it Deferred, now `SPSBossDeferred`), as stated in `run_bench.py` and 05 G4.
- Audits before the commit: `check_links.py` 0 problems; no banned words, personal paths or emails; no stray control characters; `git status` shows only this project's files.


---

## Steps S7 and S8 · Pool, reset contract, reset verifier (2026-11-21)

Job `20261121_102634_03cb67`: build both Development targets, then all automation tests. The owner's direction of 2026-11-21 ended Phase 5 here: one build-and-test job, no new benchmark campaign, no further code review.

| # | Check | Result |
|---|---|---|
| S7-a | **Build** | ✅ editor and game `Result: Succeeded`, **0 errors, 0 warnings** |
| S7-b | **27 tests, all passed** | ✅ 9 policy, 11 subsystem, 7 pool (`ReleaseParksAndAcquireReuses`, `ParkedActorCostsNoTick`, `TimerFromUseNeverFiresAfterReuse`, `FullPoolDestroysTheRest`, `PrewarmFillsThePool`, `EdgeCasesFromCodeReview`, `VerifierFindsAPropertyLeftChanged`); `editor exit code 0` |

- **S7 (pool) is complete**, and its two roadmap checks pass: a parked actor costs no tick, and a timer set during use never fires after reuse. Its code review (7 findings) was done before the owner's direction, and every finding was fixed (05 H2, 07).
- **S8 is partial.** `FSpawnPacerResetVerifier` (snapshot, compare, leak kinds) and its hook in the pool (fresh snapshot after the first spawn, check after each acquire) are built, and one test passes. The seeded-defect class, the soak mode and its runner were drafted but **not built or run**, so SC5 is **not measured**.
- **S9 (settings, cvars, Blueprint surface) was not built.** The director still sets class rules and pool caps through `SetClassRule` / `SetClassPoolCap`.
- **SPP was never benchmarked.** The S7 batch was cancelled before it ran.

---

## Success criteria: status on 2026-11-21 (superseded by the Mega-polish finish below)

The SpawnPacer row is batch `2026-11-21_090236_split_balanced`, configuration `SPS` (6 runs, boss PerComponent, 2 ms). The baselines are batch `2026-11-21_035912_baseline` (4 runs). Both are on the same workload: wave hash `0x29FD2F1C`, 500 actors, work 20000. The two batches were built from different steps, S6 and S3. Nothing below was measured for this table: every number comes from those batches.

| # | Criterion (01 §6.4) | Result | Data |
|---|---|---|---|
| SC1 | 0 frames over 33.3 ms in W and D, every SPS/SPP run | **Met for SPS** (fixed-step): 0 in 6 of 6 runs. The uncapped real-time confirmation run: **not measured**. SPP: **not measured** | `split_balanced`, SPS |
| SC2 | W max < 33.3 ms and below every baseline with non-overlapping ranges; p99 ≤ pre-wave median + budget + 1 ms | **Partly met.** Max 6.47 [6.25–7.60] ms: far below B0 (84.17), B3 (17.37), B1 (8.81), and below B2's median (7.57), but **its range overlaps B2's [6.40–8.07]**, so not separated. p99 5.71 ms ≤ 3.19 + 2.0 + 1.0 = 6.19 ms: met | `split_balanced` vs `baseline` |
| SC3 | Spawn work ≤ 1.1 × budget in ≥ 99% of SpawnPacer spawn frames; forced frames listed apart | **Met:** 3 of ~996 spawn frames over (99.7% within), 0 forced. B2 at the same budget: 63% within; B1: 26% | `split_balanced` vs `baseline` |
| SC4 | Latency reported for all; utilisation ≥ 0.75 | **Met on utilisation:** 0.86 [0.83–0.87] of the 2 ms budget in frames with spawn work. **Latency is the price:** 54 [50–63] frames per wave against B2's 42, B1's 35, B0's and B3's 0. SPP: **not measured** | `split_balanced` (utilisation computed from the raw captures), `baseline` |
| SC5 | 10,000-cycle soak: 0 leaks on clean classes; each seeded kind detected in 100% | **Not measured.** The verifier is built and tested (`VerifierFindsAPropertyLeftChanged`: a correct reset gives 0 leaks, a skipped one exactly 1); the leaky class and the soak were not built (09 S8) | — |
| SC6 | Pool memory: parked ≤ live + 5% | **Not measured** | — |

---

## Mega-polish finish (Stage A, 2026-12-18)

The owner's direction of 2026-11-21 had ended Phase 5 early (S8 partial, S9 not built, SPP never measured). Stage A finished the project engineering-wise: every open item below was closed or is explained, with its evidence. The work ran on 2026-12-18 and, after a pause, was finished on 2026-12-21 (the verification of the Phase 9 fix, the stability batch and the Insights drill-down; their batch names carry that date). Every Unreal job went through the machine queue (`tools\ue_queue.py run --project P02 …`); job ids are given so each full log can be found.

**Two builds, stated per batch.** Every 2026-12-18 batch (main, budget, K, overhead, real time, memory, wave sizes) ran on commit `3d26cd6` (placement fix), packaged in job `20261218_073118_4b95c2`. One later code change, the Phase 9 snapshot fix (below), touches only the verifier's bookkeeping: in a timing run the verifier is off, the snapshot map is empty, and the added line is a `Remove` on an empty map in each destroy job, which returns after an emptiness check without hashing (`Core/Public/Containers/SparseSet.h.inl:905–913`). The 2026-12-18 batches were therefore **not** re-run. The final build (with the fix) was built, tested, packaged, smoke-run and soaked again on 2026-12-21 (jobs below), and the stability batch, the Insights runs and the final soak ran on that final build. No table below compares numbers across the two builds.

### Checklist: every open item

| # | Open item (README status, 03, 01 §7) | Result | Evidence |
|---|---|---|---|
| 1 | S8's rest: seeded-defect class, soak mode, runner | ✅ built: `ASPLeakyGrunt`, `-SPSoak` / `-SPSeedLeak`, `Tools\run_soak.py` | 05 J1–J4 |
| 2 | **SC5** leak soak | ✅ **met**: 10,000 acquires per run, 0 leaks on the clean classes, each of 6 seeded kinds detected in 1,990 of 1,990 injected cycles, use timer fired 0 times | `2026-12-18_073250_soak`; re-run on the final build with the same result: `2026-12-21_055452_soak` |
| 3 | S9: settings, cvars, Blueprint surface, `sp.Debug` | ✅ built and tested (settings round-trip, cvars live, Blueprint call path by reflection) | 05 K1–K2, L2 |
| 4 | **Any SPP benchmark** | ✅ SPP in the main, budget, memory, real-time, scalability and stability batches | below |
| 5 | **SC6** pool memory | ✅ **met**: parked ≈ 7–8 KB per actor against ≈ 34–37 KB live (LLM) | `2026-12-18_082000_memory` |
| 6 | Phase 7: edge cases (0 and 1 requests, budget 0.1 ms, all-cold classes, release during spawn, world teardown mid-wave, exhausted pool, 5,000-actor wave) | ✅ 5 new edge-case tests + the existing S5–S7 tests; the 5,000-actor wave as a benchmark | 05 L3; scalability below |
| 7 | Phase 7: stability (a 30-minute soak) | ✅ 150 waves per run (30 minutes of simulated time), SPS and SPP × 2 runs: 0 frames over 33.3 ms in 600 waves, SC3 still met (99.43% and 99.12%), no drift after a start-up ramp of the machine itself | `2026-12-21_055754_stability` |
| 8 | Phase 7: scalability (wave-size sweep) | ✅ 100, 500, 2,000, 5,000 actors per wave: SpawnPacer's adherence holds at every size; 0 frames over 33.3 ms for SPS and SPP up to 5,000 | `n100`, `main`, `n2000`, `n5000` |
| 9 | Phase 8: main batch, 6 configs × 6 runs + priming | ✅ | `2026-12-18_073503_main` |
| 10 | Phase 8: budget sweep (1 / 2 / 4 ms) | ✅ 6 runs each (more than the 3 planned: runs = number of configs) | `2026-12-18_074614_budget` |
| 11 | Phase 8: K sweep (02 §7, named in 11) | ✅ | `2026-12-18_075722_ksweep` |
| 12 | Phase 8: overhead batch (SC7) | ✅ **met** | `2026-12-18_080237_overhead` |
| 13 | Phase 8: uncapped real-time confirmation (SC1) | ✅ 4 runs per config (one was planned) | `2026-12-18_080546_realtime` |
| 14 | Phase 8: Insights drill-down | ✅ 4 traced runs each of B0, B2, SPS, SPP; timer statistics exported headless. The extra work of paced spawning is inside the engine's own scopes and the same for B2 and SPS | `2026-12-21_063228_insights` |
| 15 | Phase 9: code review | ✅ written self-review below; one fix (snapshot lifetime) with a test; the fix and its documents re-read before they were built (2026-12-21), two more weaknesses stated | 07, 11 |
| 16 | Phase 6: Explanation complete for all code | ✅ 05 Parts J–M, 06 §34–44, 04 §21–25, 07, 08, 10, 11, 12 rewritten | — |
| 17 | Charts from data, by script | ✅ `Tools\make_charts.py` → `Media\*.png` | 05 M2, [Media](../Media/README.md) |
| 18 | Demo recording | **Not done here:** Stage B's job (owner's brief) | — |

### Builds and automation tests

| Job | What | Result |
|---|---|---|
| `20261218_070403_f11436` | The committed state before Stage A: editor + game builds, tests | ✅ both `Result: Succeeded`, 27 passed |
| `20261218_072152_fc6212` | After S8's rest, S9 and the Phase 7 tests | ✅ 0 errors, 0 warnings; 38 passed (42.2 s) |
| `20261218_072435_b5802c` | The same + package + packaged smoke | ✅ `BUILD SUCCESSFUL`, cook 0 errors, 0 warnings; smoke exit 0, 0 warnings or errors in the log |
| `20261218_072746_cb944e` | First packaged soak | ❌ **failed, and rightly** (below) |
| `20261218_073118_4b95c2` | Placement fix: builds, tests, package, smoke, soak | ✅ 0 warnings; **39 passed**; cook 0 errors, 0 warnings; smoke OK; soak all pass |
| `20261221_055203_acfd0e`, `20261221_055230_040d09` | Phase 9 fix (2026-12-21): editor and game builds, one job each | ✅ both `Result: Succeeded`, 0 errors, 0 warnings (26.8 s and 26.1 s; the changed files and their dependants recompiled) |
| `20261221_055256_6cb304` | The same build: all automation tests | ✅ **40 passed**, 0 not passed, editor exit code 0, 0 warnings in the log (49.9 s) |
| `20261221_055346_c14c02` | Package (BuildCookRun, Development) | ✅ `BUILD SUCCESSFUL`; cook `Success - 0 error(s), 0 warning(s)` |
| `20261221_055447_14fd54` | Packaged smoke run (real GPU, 1280×720) | ✅ exit 0; 0 `Warning:` or `Error:` lines in `SmokePackaged.log` |
| `20261221_055452_f8aa7e` | SC5 soak on the final package | ✅ all 7 runs pass (batch `2026-12-21_055452_soak`, 180 s) |

**The 40 tests** (`Tools\run_tests.py --expect 40`): 9 policy, 19 subsystem (11 spawn, 7 pool, 1 placement), 3 verifier, 4 settings/cvars/Blueprint, 5 edge cases. Their exact checks: 05 E3, F4, G3, H4, L1–L3. A few logged facts from the runs:
- `TinyBudgetStillProgresses`: 30 per-component actors at 0.1 ms took 35 frames with 11 forced jobs in job `20261218_072152_fc6212`, and 32 frames with 7 forced jobs in the final job (real timings, so the counts vary from run to run); no frame without a job in either.
- `FindsEveryLeakKind` logged each leak with its fresh and current text, e.g. `ActorProperty Actor.Uses: 0 -> 5`, `Tick Ticker: on -> off`, `LatentAction: 0 -> 1`.
- `RoundTripThroughIni` logged the saved section, including `BudgetMs=3.500000` and `ClassRules=(Class="/Script/SpawnPacerCore.SpawnPacerTestPartsActor",SplitMode=PerComponent,PoolCap=7,VerifierIgnore=("Uses"))`.
- `ReachTheSubsystem` passes with the engine's "Failed to find object" warning (from loading a class that doesn't exist, on purpose) declared expected, not ignored.

### SC5: the reset soak

`Tools\run_soak.py` runs the packaged game 7 times (`-SPSoak=10000 -SPSeedLeak=<kind>`): pools of 10 per class (drone, crate, grunt, boss, leaky grunt), the verifier on, simulated use between cycles (damage, a 0.5 s use timer, gameplay state), 10,000 verified acquires per run. Verdict rules (05 J4): acquired ≥ 10,000 and verified = acquired exactly; use-timer firings 0; 0 leaks on the measured classes; in the clean run 0 leaks at all; in a seeded run, injected > 0 and detected = injected.

**First run: failed** (batch `2026-12-18_072746_soak`, kept as evidence). Every acquire of every class reported `Root.RelativeScale3D` (fresh 0.3, now 1.0): 2,000 per class, 10,000 in the clean run. **Root cause:** `Unpark` placed a reused actor with the request's transform as it is, while a fresh spawn multiplies the class's root template transform by it (`AActor::PostSpawnInitialize`, `Actor.cpp:4312–4324`, `TransformScaleMethod` default `MultiplyWithRoot`, `World.h:457`). Every demo class scales its root in the constructor, so every reused actor came back at the wrong size. The B3 baseline had the same defect. **Fix** (commit `3d26cd6`): both place the root as root template × request (05 H2, D1); a new test (`ReusedActorIsPlacedAsAFreshSpawn`); and only then was scale added to the verifier's ignore list, as a per-spawn parameter with a written reason (05 I1). The soak did exactly what it is for: it found a reset defect nobody had seeded.

**Second run: all pass** (batch `2026-12-18_073250_soak`, summary [here](../Benchmarks/Summaries/2026-12-18_073250_soak_summary.md)):

| Seeded defect | Acquired / verified | Detected / injected | Leaks on the measured classes | Use-timer firings |
|---|---|---|---|---|
| None (clean, the false-positive test) | 10,000 / 10,000 | n/a (0 leaks anywhere) | 0 | 0 |
| ActorProperty | 10,000 / 10,000 | 1,990 / 1,990 | 0 | 0 |
| ComponentProperty | 10,000 / 10,000 | 1,990 / 1,990 | 0 | 0 |
| ComponentSet | 10,000 / 10,000 | 1,990 / 1,990 | 0 | 0 |
| Attachment | 10,000 / 10,000 | 1,990 / 1,990 | 0 | 0 |
| Delegate | 10,000 / 10,000 | 1,990 / 1,990 | 0 | 0 |
| Tick | 10,000 / 10,000 | 1,990 / 1,990 | 0 | 0 |

- **Injected = 1,990, not 2,000:** the leaky grunt's 2,000 acquires include its 10 actors' first acquires, which come straight from a fresh spawn with nothing to leak.
- **Companion kinds are reported, not hidden:** the ComponentSet run also shows ActorProperty 1,990 (`InstanceComponents`) and ComponentProperty 1,990, and ComponentSet 199,000 (each cycle leaves one more component, and every one of them is a difference); the Attachment run also shows ComponentProperty 1,990 (the root's `AttachChildren`).
- A run takes about 418 frames (18 s of wall time with start-up), so the verifier's text export is affordable in a soak and stays off in timing runs.

### Phase 8 campaign: batches

Every batch: packaged Development, pinned to the performance cores (`applied_mask` 0xFFFF), AC power, Turbo plan, 1280×720 windowed, one discarded priming run, configuration order rotated each round, runs per configuration = number of configurations (at least 2). Same workload in every run: wave hash `0x29FD2F1C`, 500 actors, BeginPlay work 20000, 3 waves. Exceptions, each stated in its section: the wave-size batches (other sizes and timings), the stability batch (150 waves, no priming run) and the traced Insights batch. **Excluded runs: none in any measured batch.** (The traced runs all end with a non-zero exit code after a complete capture, so the run script lists them as excluded; they are a drill-down only.) Each batch has its csv_stats summary and an `_sc.md` from `Tools\sc_report.py` in `Benchmarks\Summaries\`.

| Batch | Job | Configs × runs | For |
|---|---|---|---|
| `2026-12-18_073503_main` | `20261218_073351_ba99c9` (campaign 1) | B0, B1, B2, B3, SPS, SPP × 6 | SC1–SC4 |
| `2026-12-18_074614_budget` | same | B2, SPS, SPP at 1 and 4 ms × 6 | SC3, SC4 sensitivity |
| `2026-12-18_075722_ksweep` | same | SPS with K = 0, 1, 2, 4 × 4 | 11 §1 |
| `2026-12-18_080237_overhead` | same | B0, SPS at 1,000 ms, SPS pass-through × 3 | SC7 |
| `2026-12-18_080546_realtime` | same | B0, B2, SPS, SPP × 4, uncapped real time | SC1 confirmation |
| — | same | memory: **not run** in campaign 1 (`--extra -LLM` was rejected by argparse: a value starting with `-` needs `--extra=-LLM`). Re-queued correctly in campaign 2 | — |
| `2026-12-18_082000_memory` | `20261218_073406_9953ba` (campaign 2) | SPS, SPP × 2 with `-LLM` | SC6 |
| `2026-12-18_082154_n100` | same | B0, B2, SPS, SPP × 4, 100 actors | scalability |
| `2026-12-18_082655_n2000` | same | the same, 2,000 actors | scalability |
| `2026-12-18_083753_n5000` | same | the same, 5,000 actors, 2 waves | scalability (the 5,000-actor edge case) |
| `2026-12-18_085903_stability` | same | SPS, SPP × 2, 150 waves | **Interrupted, not used:** the job was stopped (the owner's pause) during the fourth run. Three complete runs are in `Raw\`; no summary was made and no number here comes from it. Re-run as the next row |
| `2026-12-21_055754_stability` | `20261221_055754_ea7ea4` (2,073 s) | SPS, SPP × 2, 150 waves, no priming run | stability |
| `2026-12-21_063228_insights` | `20261221_063228_36573c` (runs), `20261221_063725_9f79dc` (export) | B0, B2, SPS, SPP × 4, traced | Insights drill-down (not evidence) |

### The main matrix (SC1–SC4)

Batch `2026-12-18_073503_main`, 6 runs each, fixed step, budget 2 ms. Median [min–max] across runs; W = the wave windows, D = the despawn windows.

| | B0 burst | B1 count cap | B2 time cap | B3 simple pool | **SPS** | **SPP** |
|---|---|---|---|---|---|---|
| W max frame time, ms | 80.94 [76.57–93.64] | 8.24 [7.19–10.21] | 7.17 [6.95–8.62] | 14.56 [14.10–15.30] | **7.13 [6.64–7.97]** | **7.95 [7.12–8.69]** |
| W p99, ms | 6.34 | 7.14 | 6.47 | 6.65 | 6.29 [5.90–6.65] | 6.48 [5.71–6.85] |
| Pre-wave median, ms | 3.13 | 3.00 | 3.00 | 3.03 | 3.10 | 3.19 |
| Frames > 33.3 ms, W and D (sum of 6 runs) | 18 | 0 | 0 | 0 | **0** | **0** |
| D max frame time, ms | 14.48 | 5.53 | 8.71 | 12.78 | 8.75 | 7.39 |
| GC window median / max, ms | 6.84 / 8.81 | 7.55 / 9.50 | 7.18 / 8.90 | 5.47 / 7.89 | 7.07 / 8.99 | 5.14 / 8.80 |
| Spawn frames over 1.1 × 2 ms | 100% (3 per run) | 446 of 648 (69%) | 279 of 756 (37%) | 100% (3 per run) | **2 of 1,182 (0.17%)**, 0 forced | **0 of 230**, 0 forced |
| Wave latency, frames | 0 | 35 [35–35] | 41 [39–42] | 0 | 56 [52–62] | **5.5 [4–6]** |
| Spawn work per wave, ms | 71.8 | 90.4 | 90.8 | 7.6 | 100.2 | 11.0 |
| Utilisation of the budget | n/a | n/a | n/a | n/a | 0.89 [0.87–0.91] | 0.90 [0.86–0.97] |

(SpawnPacer's frame counts are from `sc_report.py` over the whole capture, waves and despawns; B1's and B2's are the W window's spawn frames × 6.)

**What it shows:**
- **SC1:** SPS and SPP have 0 frames over 33.3 ms in every run, fixed step and real time (below). So do B1–B3: at this workload any pacing removes the hitch, as S3 found.
- **The difference is the budget:** the time cap overruns 1.1 × its budget in 37% of its spawn frames, the count cap in 69%; SpawnPacer in 0.17% (spawn path) and 0% (pool path).
- **SC2 is not met.** SPS's max is the lowest median, but its range overlaps B2's and B1's, so no improvement is claimed for the max. The p99 bound (pre-wave median + 2 + 1 ms) is missed by 0.19 ms (SPS: 6.29 against 6.10) and 0.29 ms (SPP: 6.48 against 6.19). **Root cause:** the W window also holds the first seconds of 500 live actors, which cost about 1.3 ms per frame on their own (W median 4.4 ms against a pre-wave median of 3.1 ms in every configuration). B0, which does all its spawning in one frame, has a W p99 of 6.34 ms: the bound sits below the cost of the wave merely existing. The target was fixed before the code and is reported as missed, not redefined.
- **SC4:** utilisation 0.89 (SPS) and 0.90 (SPP), above 0.75. Latency is the price on the spawn path (56 frames, about 0.93 s, against B2's 41); the pool path is the fastest paced configuration (5.5 frames).
- **The pool helps the GC frames:** the GC-window median is 5.1–5.5 ms with a pool (SPP, B3) against 6.8–7.6 ms without, because nothing is destroyed. GC maxima are similar for all.
- **B3, the naive pool, still has a 14.6 ms frame:** 500 activations in one frame. SPP spreads the same activations over 5.5 frames under the budget.

### Budget sweep, K sweep, overhead

Full tables and decisions: [11](11_Optimization_Decisions.md) §1–3. In short:
- **Budget** (`2026-12-18_074614_budget`): SpawnPacer held 1.1 × budget in ≥ 99.2% of its frames at 1, 2 and 4 ms; B2 overran in 60%, 37% and 10%. SPS latency 163 / 56 / 23 frames; at 1 ms its utilisation is 0.74, just under 0.75 (SC4 is defined at the 2 ms default; reported as it is).
- **K** (`2026-12-18_075722_ksweep`): K = 0, 1, 2, 4 all met the 99% target; latency 55 to 60 frames. K barely matters at this workload; the default stays 2 and the docs no longer claim K = 2 is what buys adherence.
- **SC7 overhead** (`2026-12-18_080237_overhead`): at a 1,000 ms budget SPS did 73.92 ms of spawn work per wave against B0's 74.23 (**ratio 1.00**, target ≤ 1.05); bookkeeping **0.41 µs per job** (median; 0.78 µs in the main batch), target ≤ 2 µs. Pass-through (`sp.Enabled 0`, metadata `pass-through` in every capture): 73.68 ms per wave.

### Real-time confirmation (SC1)

Batch `2026-12-18_080546_realtime`: no `-deterministic -FPS=60`, the game runs uncapped (about 2,400 frames per W window set), windows measured in seconds (05 L4). 4 runs each.

| | B0 | B2 | SPS | SPP |
|---|---|---|---|---|
| Frames > 33.3 ms, W and D (sum) | 12 | 0 | **0** | **0** |
| W max frame time, ms | 85.87 | 7.68 | 7.36 | 7.67 |
| Spawn frames over 1.1 × budget | 100% | 233 of 572 (41%) | 4 of 916 (0.4%) | 1 of 193 (0.5%) |
| Wave latency, frames (uncapped, so not comparable with fixed step) | 0 | 45.5 | 61.5 | 5 |
| Wave latency, real ms (sum of those frames' FrameTime) | 0 | 242 [233–245] | 297 [295–362] | 30 [30–40] |

SC1 holds under real frame deltas too. Uncapped, the frames are short (about 4.8 ms), so a paced wave completes in about 0.3 s of real time; at a 60 fps cap the same wave takes about 0.93 s (main batch).

### SC6: pool memory

Batch `2026-12-18_082000_memory` (SPS and SPP, 2 runs each, `-LLM`; never used for timing: LLM itself slows the frame, which is why its latencies are longer). LLM's `LLM/TrackedTotal`, median over each window (PRE = the second before a wave; live = from 1 s after the wave completed to the despawn).

| | Wave 2 | Wave 3 |
|---|---|---|
| SPS before the wave (nothing alive, nothing parked) | 1315.6 MB | 1317.4 MB |
| SPS with 500 live actors | 1333.9 MB | 1333.8 MB |
| SPP before the wave (500 parked) | 1319.4 MB | 1320.8 MB |
| SPP with 500 live actors | 1332.5 MB | 1333.8 MB |
| **500 live actors** (SPS live − SPS before) | **18.3 MB (37 KB per actor)** | **16.4 MB (34 KB per actor)** |
| **500 parked actors** (SPP before − SPS before) | **3.8 MB (7.8 KB per actor)** | **3.4 MB (7.0 KB per actor)** |
| Parked → live, within the same SPP runs | 13.1 MB | 13.0 MB |

- **SC6 met:** 500 parked actors cost about a fifth of the same 500 live (target: parked ≤ live + 5%). A parked actor keeps its objects but is hidden with collision off, so it has no render proxy and no physics state; making it live again recreates those (the 13 MB within one run).
- **Uncertainty, stated:** the run ranges are about ±1.5 MB, so "parked" is 3.4–3.8 MB ± about 2 MB. The within-run parked → live difference (13.0–13.1 MB) agrees with it.
- `PhysicalUsedMB` is too coarse for this: the allocator keeps freed memory, so SPS's PRE (after a despawn and GC) is the same as SPP's with 500 parked (1369.2 against 1369.0 MB, wave 2). That is why LLM is the SC6 measure (06 §43).

### Phase 7 scalability: wave sizes 100 to 5,000

Batches `2026-12-18_082154_n100` (3 waves, the default timing), `2026-12-18_082655_n2000` (3 waves; warm-up 15 s, life 10 s, cycle 20 s) and `2026-12-18_083753_n5000` (2 waves; warm-up 25 s, life 20 s, cycle 40 s), with the 500-actor main batch; B0, B2, SPS, SPP × 4 runs each, budget 2 ms, the same class mix and seed. Larger waves need longer lives and cycles so every wave can complete before its despawn. **The worst frame is taken over each wave's whole spawn span** (request to completion, `sc_report.py`), because at 2,000 and 5,000 actors a paced wave outlasts the fixed 4 s W window; on the main batch the two are identical.

| Actors per wave | | B0 | B2 | SPS | SPP |
|---|---|---|---|---|---|
| 100 | worst frame, ms | 18.8 | 5.0 | 6.1 | 4.8 |
| | latency, frames | 0 | 8 | 9 | 0.5 |
| | over 1.1 × budget | all | 45 of 112 | 1 of 191 | 0 of 64 |
| 500 | worst frame, ms | 80.9 | 7.2 | 7.1 | 8.0 |
| | latency, frames | 0 | 41 | 56 | 5.5 |
| 2,000 | worst frame, ms | 346.4 [322.1–362.6] | 14.8 [14.6–15.7] | 14.3 [13.5–20.2] | 13.8 [13.0–15.6] |
| | latency, frames | 0 | 184 | 240 | 22 |
| | over 1.1 × budget | all | 889 of 2,208 (W) | 4 of 3,288 | 1 of 508 |
| | frames > 33.3 ms, W and D (4 runs) | 48 | 0 | 0 | 0 |
| 5,000 | worst frame, ms | 762.9 [757.9–869.4] | 30.8 [28.3–31.6] | 29.2 [28.5–30.5] | 27.0 [25.9–28.7] |
| | latency, frames | 0 | 424 | 533 | 50 |
| | over 1.1 × budget | all | 708 of 1,920 (W) | 4 of 4,696 | 2 of 737 |
| | frames > 33.3 ms, W and D (4 runs) | 37 | 0 | 0 | 0 |

**What it shows:**
- **B0's hitch grows linearly with the wave** (19 → 81 → 346 → 763 ms); it stays under 33.3 ms only at 100 actors. Its despawn also hitches from 2,000 actors (D max 57 and 165 ms).
- **SpawnPacer's adherence doesn't degrade with size:** 99.5–100% of its frames within 1.1 × budget at every size, 0 forced. B2 overruns in 37–40% of its spawn frames at every size.
- **At 100 actors SPS's worst frame (6.05 [5.31–6.48] ms) is a little higher than B2's (5.04 [4.53–5.82])**, with overlapping ranges: at that size a wave is a few frames of work for either, and no difference is claimed either way.
- **SpawnPacer's worst frame grows only with what is already alive:** at 5,000 actors the frames near the end of a wave carry about 20 ms of live actors plus the 2 ms budget (SPP's W median with all 5,000 live is 22 ms). All paced configurations stay under 33.3 ms, but with little margin at 5,000: at that size the cost of the live actors, not their spawning, is what a game would have to address.
- **Latency scales with the work:** the spawn path takes about 0.107 frames per actor (533 frames for 5,000), the time cap about 0.085; the pool path about 0.010 (50 frames for 5,000). Making 5,000 requests costs 0.76 ms in one frame (SPS; B2 0.09 ms), a cost outside the budget (02 §15, `SPBench/RequestMs`) that a game making very large batches would want to spread.
- Every run in all three batches was valid (exit 0, every wave complete, 0 log errors or warnings).

### Phase 7 stability: 150 waves per run

Batch `2026-12-21_055754_stability` (job `20261221_055754_ea7ea4`, on the final build): SPS and SPP, 2 runs each in rotated order, **150 waves per run** at the usual timing (12 s cycle), budget 2 ms. That is 108,000 captured frames per run: **30 minutes of simulated time**. A fixed-step run isn't held to real time, so a run took 499–520 s of wall time. **No priming run** (`--no-prime`): the question here is how a run changes from its first wave to its last, so the first waves are data, and the same executable had just run the smoke test and seven soak runs. Every run: exit 0, 150 of 150 waves complete, 0 errors and 0 warnings in its log. Summaries: [windows](../Benchmarks/Summaries/2026-12-21_055754_stability_summary.md) · [SC and drift](../Benchmarks/Summaries/2026-12-21_055754_stability_sc.md).

| Whole run, median [min–max] of the 2 runs | SPS | SPP |
|---|---|---|
| Frames over 33.3 ms, W and D (54,000 frames per run) | **0** | **0** |
| W max frame time, ms | 9.79 [8.87–10.72] | 9.64 [9.59–9.68] |
| D max frame time, ms | 12.82 [11.82–13.82] | 8.58 [8.20–8.96] |
| GC window max, ms | 12.42 [12.40–12.44] | 13.68 [13.48–13.87] |
| SpawnPacer work frames within 1.1 × budget (sum) | 19,915 of 20,029 (**99.43%**), 0 forced | 3,366 of 3,396 (**99.12%**), 0 forced |
| Largest spawn work in one frame, ms (W) | 3.15 [2.45–3.85] | 2.38 [2.34–2.42] |
| Wave latency, frames (median of 150) | 61 [60–62] | 5 [5–5] |
| Utilisation | 0.87 | 0.94 |

Across the run (`sc_report.py`'s drift table: the first 10 waves, the rest of the first third, the middle third, the last third; a run's value is the median over the part's waves, the largest for the longest wave and the worst frame, the sum for frame counts):

| Config | Waves | Latency, frames | Longest wave, frames | Spawn work per wave, ms | Worst frame of the spawn span, ms | Idle frame time, ms | Work frames | Over 1.1 × budget |
|---|---|---|---|---|---|---|---|---|
| SPS | 1–10 | 52.8 [46.5–59.0] | 62 [54–71] | 93.10 [83.89–102.30] | 7.84 [7.55–8.12] | 3.16 [2.81–3.51] | 600 | 4 [2–6] |
| SPS | 11–50 | 61.2 [61.0–61.5] | 73 [69–77] | 107.51 [107.09–107.93] | 8.41 [8.28–8.53] | 3.71 [3.55–3.87] | 2,700 | 12 [9–14] |
| SPS | 51–100 | 59.8 [56.5–63.0] | 78 [69–88] | 103.96 [99.11–108.81] | 8.11 [8.06–8.15] | 3.85 [3.84–3.86] | 3,328 | 20 [17–24] |
| SPS | 101–150 | 62.0 [61.0–63.0] | 95 [72–118] | 107.38 [105.61–109.16] | 8.94 [8.14–9.74] | 3.91 [3.85–3.97] | 3,386 | 21 [16–26] |
| SPP | 1–10 | 5.0 [5.0–5.0] | 7 | 10.65 [10.59–10.71] | 7.77 [7.74–7.79] | 3.65 [3.59–3.71] | 114 | 0 [0–1] |
| SPP | 11–50 | 5.0 [5.0–5.0] | 6 | 10.56 [10.36–10.76] | 8.79 [8.55–9.03] | 3.99 [3.90–4.08] | 454 | 6 [4–7] |
| SPP | 51–100 | 5.0 [5.0–5.0] | 6 | 10.73 [10.69–10.78] | 8.79 [8.78–8.80] | 3.98 [3.85–4.10] | 556 | 2 [2–3] |
| SPP | 101–150 | 4.5 [4.0–5.0] | 7 | 10.40 [10.06–10.73] | 8.63 [8.26–8.99] | 3.95 [3.86–4.04] | 574 | 6 [6–7] |

("Idle frame time" is the median FrameTime of the second before each wave's request: nothing is spawning and, on the spawn path, nothing of the previous wave is left.)

**What it shows:**
- **No hitch in 600 waves** (300 on each path): 0 frames over 33.3 ms in W and D in every run. The worst frames of a whole run are 9–14 ms, including the GC frames.
- **SC3 holds over a long run, with less margin than in the 3-wave batches:** 99.43% (SPS) and 99.12% (SPP) of SpawnPacer's work frames within 1.1 × budget, against 99.83% and 100% in the main batch. No frame was forced; the largest frame of spawn work was 3.85 ms (SPS, one run) and 2.47 ms (SPP, in a despawn window). The pool path sits closest to the 99% line: 30 of 3,396 frames over.
- **The first waves are a ramp of the machine, not of SpawnPacer.** The idle frame time, in frames where SpawnPacer does nothing, rises from 3.16 ms (waves 1–10) to 3.85–3.91 ms and then stays there. The spawn work of a wave rises with it (93 → 104–108 ms), and so does the spawn path's latency (53 → 60–62 frames): when everything on the machine takes longer, a 2 ms budget holds fewer jobs. The pool path shows the same idle ramp (3.65 → 3.95–3.99 ms) with an unchanged latency of 5 frames. **The cause of the slowdown was not measured.** What the data does say: it is in frames without SpawnPacer work too, and the 3-wave traced runs made right after this batch on the same build have the usual pre-wave median (3.06–3.16 ms, against 3.00–3.19 in the main batch), so it comes with the long run, not with the build. A fixed-step run renders as fast as it can for more than 8 minutes; heat on a laptop is the likely cause **[inferred]**.
- **After the ramp nothing drifts:** from the middle third to the last third the spawn path's latency is 59.8 [56.5–63.0] against 62.0 [61.0–63.0] frames (overlapping ranges), the idle frame 3.85 against 3.91 ms, and the over-budget share 0.60% against 0.62% of work frames. The pool path is flat throughout.
- **One slow stretch, paid in latency:** wave 118 of SPS's first run took 118 frames (the next five longest waves in that run: 77–88). Its spawn work was 194 ms where its neighbours took 112–123 ms, so the same work briefly cost almost twice as much; no frame of it went over the budget and its utilisation was 0.82. That is the behaviour stated in 02 §13 and 12 item 2: a slow stretch costs latency, never the budget.
- **Memory doesn't grow steadily.** `PhysicalUsedMB` before waves 3 / 50 / 100 / 150: SPS 1,348 / 1,364 / 1,370 / 1,358 MB; SPP 1,359 / 1,377 / 1,379 / 1,358 MB. It climbs by about 20 MB over the first 100 waves and is back near its start by wave 125. `PhysicalUsedMB` is coarse (the allocator keeps freed memory, see SC6), and this was a timing run without LLM, so this shows the absence of a steady leak of megabytes, not more.
- **Not compared with other batches:** the frame times of this batch sit about 0.8 ms above the 3-wave batches' because of the ramp, so no number above is set against the main matrix.

**The interrupted first attempt** (`2026-12-18_085903_stability`): the queue job was stopped during its fourth run. Its three complete runs stay in `Raw\` with the manifest; nothing here uses them.

### Phase 8: Insights drill-down (where the time goes, not evidence)

Batch `2026-12-21_063228_insights` (final build): run job `20261221_063228_36573c` (`run_bench.py --configs B0,B2,SPS,SPP --insights`: one priming run and 4 traced runs per configuration, `-trace=cpu,frame,bookmark -statnamedevents`, one `.utrace` of about 70 MB per run); export job `20261221_063725_9f79dc` (`Tools\insights_export.py`: Unreal Insights headless, the game thread's timer statistics, 68 s for 16 traces). [Summary](../Benchmarks/Summaries/2026-12-21_063228_insights_insights.md). A trace covers the whole run (start-up, the 5 s warm-up, 3 waves), and named events cost time themselves, so read these as a breakdown, never as results.

**Per frame**, the largest exclusive timers are the same in all four configurations: the game thread waiting (`Game thread idle time` 1.13–1.17 ms, `WaitForTasks` 0.34–0.36 ms), then the live wave moving: `Phys SetBodyTransform`, `Component UpdateNavData`, `Component PostUpdateNavData` and `UpdateOverlaps`, each 0.11–0.15 ms per frame at 100–110 calls per frame (the drones, which move every tick; `SPDrone` 0.73–0.77 ms inclusive per frame). Averaged over a run in which the wave is alive for less than half the frames, that is consistent with the 1.3 ms by which the W window's median sits above the pre-wave median in every configuration, the root cause of SC2's missed p99 bound **[inferred: the traced figure is an average with tracing overhead, not the untraced 1.3 ms itself]**.

**Per whole run**, the engine's own spawn, destroy and purge timers (total inclusive ms, median of 4 traced runs; calls per run in brackets; inclusive timers contain each other, so compare along a row):

| Timer | B0 burst | B2 time cap | SPS | SPP |
|---|---|---|---|---|
| `SpawnActor` | 230.1 (1,522) | 301.4 (1,522) | 186.8 (1,522) | 60.1 (522) |
| `ConstructObject` | 58.9 (8,964) | 78.6 (8,964) | 79.9 (8,963) | 48.7 (4,183) |
| `STAT_AActor_RegisterAllComponents` | 86.0 (1,522) | 116.6 (1,522) | 117.0 (1,522) | 35.4 (522) |
| `UActorComponent::CreatePhysicsState` | 40.7 (5,708) | 58.4 (5,708) | 60.1 (5,708) | 19.4 (1,928) |
| `AddPrimitive (GT)` | 31.5 (4,182) | 37.9 (4,182) | 39.4 (4,182) | 14.7 (1,822) |
| `PostActorConstruction` | 109.4 (1,522) | 126.6 (1,522) | 129.6 (1,522) | 44.6 (522) |
| `Actor BeginPlay` | 108.6 (1,527) | 125.5 (1,527) | 128.4 (1,527) | 44.1 (527) |
| `Destroy Actor` | 27.2 (1,505) | 29.1 (1,505) | 31.0 (1,505) | 0.2 (5) |
| `UnregisterComponent` | 20.2 (5,708) | 21.3 (5,708) | 22.9 (5,708) | 3.2 (1,928) |
| `IncrementalPurgeGarbage` | 52.4 (12) | 52.8 (12) | 50.3 (12) | 60.7 (12) |

(`SpawnActor` isn't comparable between B0/B2 and SPS: a plain spawn runs `PostActorConstruction` inside it, a deferred one after it. 1,522 spawns = 3 waves of 500 and 22 other actors, the same 22 in every configuration.)

**What it shows:**
- **The same engine work costs more when it is spread, and it costs B2 and SPS the same.** With identical call counts, construction takes 33–36% longer than in B0's one-frame burst, component registration 36%, physics-state creation 44–48%, `AddPrimitive` 20–25%, and `PostActorConstruction` (construction script and BeginPlay, mostly the calibrated BeginPlay loop) 16–18%. B2 and SPS are within 4% of each other on every one of these. So the extra total work of paced spawning (11 §2) is inside the engine's own scopes: a few actors spawned per frame, between the rest of the frame's work, instead of 500 back to back. SpawnPacer's own code is not where it goes (SC7 measured that directly). Colder caches remain the likely reason **[inferred]**; the trace shows where, not why.
- **Not explained by these scopes:** in the untraced main batch SPS did about 10% more spawn work per wave than B2 (100 against 91 ms). The traced engine scopes differ by 4% at most, and tracing changes what it measures, so that difference stays open.
- **The pool avoids the work instead of spreading it:** 522 `SpawnActor` calls per run instead of 1,522 (500 of them the pool fill during the warm-up), 5 `Destroy Actor` calls instead of 1,505, and no registration or physics-state creation during a wave.
- **The purge after the scripted GC isn't cheaper with the pool in these traces** (`IncrementalPurgeGarbage` 60.7 ms against 50–53 ms over the whole run, start-up included). The untraced main batch showed lighter GC frames with a pool (GC-window median 5.1 against 6.8–7.6 ms). The two measure different things, and only the untraced one is a result; the traced figure is recorded here because it doesn't point the same way.

**Every traced run ended with exit code 777003**, after its capture, run report and log were complete (3 waves, capture finalised, 0 log errors, `Log file closed` as the last line). The engine defines 777003 as `CrashReporterCrashed` (`Core/Public/GenericPlatform/GenericPlatformCrashContext.h:45`), raised when the crash-reporting thread itself fails and terminates the process (`Core/Private/Windows/WindowsPlatformCrashContext.cpp:1345`). UE5-UpdateBudget isolated the same code to file tracing in a packaged build on this engine (no trace: exit 0). `run_bench.py` treats any non-zero exit as a failed run, so its window summary for this batch lists all 16 runs as excluded and is empty; the timer export reads the traces themselves and doesn't depend on it. The per-run timer exports (`Summaries\<run>_timers.csv`, 16 files of about 0.6 MB) stay local like the raw captures; the summary above is in git.

### Phase 9: code review (written self-review)

Read file by file without tools that start agents (owner's rule for Stage A): the plugin (`SpawnPacerSubsystem`, scheduler, cost model, verifier, settings), the game module's Stage A code (`SPLeakyGrunt`, the soak mode, `TimedRequest`), the tests and the Python tools. Earlier steps' reviews are recorded in their sections above (S3–S7).

**Fixed:**
- **Fresh snapshots outlived the pooled actors SpawnPacer destroyed** (a full pool's overflow, or a parked actor destroyed behind the pool's back). `TObjectKey` kept a stale entry from ever matching a new actor, so it was a memory leak while the verifier was on, never a wrong result. Fixed in the `Destroy` job and `SweepPool`; test `SnapshotsGoWithTheirActors` (05 I2, L2). Still open, stated: an actor destroyed by gameplay while live keeps its snapshot (02 §13 item 14).

**Weaknesses kept, each stated where it lives (07, 11, 02 §13):**
- `ASPLeakyGrunt::SeededLeak` is a static, process-wide setting. Fine for a single-world soak run; two worlds in one process would share it. It is demo code, not plugin code.
- The soak builds string keys per acquire for its report (soak mode only, never in a timing run).
- Pass-through (`sp.Enabled 0`) still stages Deferred and PerComponent requests and doesn't count cold jobs; it is "SpawnPacer without a budget", not "no SpawnPacer" (02 §13 item 11).
- The verifier exports every property as text: correct and simple, but too slow to leave on in a shipped game (02 §13 item 7).
- Reuse placement applies a native root's template transform only; a Blueprint root from the construction script gets the request's transform as it is (02 §13 item 10).
- The Blueprint surface is tested through reflection, not from a Blueprint asset in PIE (02 §13 item 12).
- Settings are read once per world; a change in Project Settings applies to the next world (the cvars are the live override). Intentional, so a run can't change halfway.
- The benchmark director sets its class rules in code and bypasses the settings on purpose: a benchmark must not depend on a developer's local settings.
- One slow stretch inflates the cost model's deviation for a while (S6, round 6); latency pays, never the budget (12 item 2).
- The queue's compaction copies up to a few hundred requests (tens of µs in a frame, measured as the bookkeeping p99, 11 §3).
- A seeded defect can register as two leak kinds at once (07); the soak's verdict requires the seeded kind and lists the others.

**Review of the review (2026-12-21).** The Phase 9 fix and the documents written with it were left unbuilt when the work was paused, so before anything was built the diff was read again line by line against the code and the engine source. Result: the fix is correct as written (the test's three expectations follow from `ResolvePool`, the `Destroy` job and `SweepPool`); one sentence about its cost in timing runs was wrong ("one hash of an empty map": an empty map returns before hashing, `SparseSet.h.inl:905–913`) and is corrected in 05; and two more weaknesses were found and are stated rather than fixed, because neither can occur in this project's runs and each fix would add code with no test to justify it here:
- Switching the verifier on mid-session gives actors that already lived a late snapshot, so a constant leak they already carry is never reported (02 §13 item 15, 07).
- The `Destroy` job doesn't read `AActor::Destroy`'s result; where the engine can refuse a destroy (a replicated actor on a client, `LevelActor.cpp:877–881`) the request would still end as completed (02 §13 item 16, 07).

### Success criteria: final verdict

Targets as fixed in 01 §6.4 before any SpawnPacer code; nothing was changed after the data.

| # | Criterion | Result | Data |
|---|---|---|---|
| SC1 | 0 frames > 33.3 ms in W and D, every SPS/SPP run, fixed step and uncapped | ✅ **Met.** 0 in 6 + 6 fixed-step runs and 4 + 4 real-time runs (B0: 18 and 12). B1–B3 also have 0 at this workload, so SC1 doesn't separate SpawnPacer from the paced baselines | `main`, `realtime` |
| SC2 | W max < 33.3 ms and below every baseline with non-overlapping ranges; p99 ≤ pre-wave median + budget + 1 ms | ❌ **Not met.** Max < 33.3 ms ✅ (SPS 7.13, SPP 7.95), below B0 and B3 with separated ranges, but **overlapping B1's and B2's**. p99 missed by 0.19 ms (SPS) and 0.29 ms (SPP); root cause: the window holds the live wave's own cost, which already puts B0's p99 at 6.34 ms (above) | `main` |
| SC3 | ≤ 1.1 × budget in ≥ 99% of SpawnPacer work frames; forced listed | ✅ **Met.** SPS 99.83% (2 of 1,182 over, 0 forced); SPP 100% (230 of 230). Comparison: B2 63%, B1 31% within. Also met at 1 ms (99.2%, 2 forced) and 4 ms (100%), and in real time (99.6%, 99.5%) | `main`, `budget`, `realtime` |
| SC4 | Latency for all; utilisation ≥ 0.75 | ✅ **Met at the 2 ms default:** utilisation 0.89 (SPS), 0.90 (SPP). Latency: B0 0, B3 0, B1 35, B2 41, **SPS 56**, **SPP 5.5** frames. At 1 ms SPS's utilisation is 0.74 (reported) | `main`, `budget` |
| SC5 | 10,000 cycles: 0 leaks on clean classes; each of 6 seeded kinds detected in 100%; timer fires 0 times | ✅ **Met** after a real defect was found and fixed (above): 10,000 of 10,000 acquires verified in every run, 0 leaks on the clean classes, 1,990 of 1,990 detected for each kind, 0 timer firings; identical on the final build | `073250_soak`, `2026-12-21_055452_soak` |
| SC6 | Parked ≤ live + 5% (LLM), in MB and KB per actor | ✅ **Met.** Parked 3.4–3.8 MB (7–8 KB per actor), live 16.4–18.3 MB (34–37 KB per actor) | `memory` |
| SC7 | SPS at 1,000 ms ≤ 1.05 × B0's spawn work per wave; bookkeeping median ≤ 2 µs per job | ✅ **Met.** Ratio 1.00 (73.92 against 74.23 ms); 0.41 µs per job (0.78 in the main batch, 1.6 at 1 ms) | `overhead`, `main`, `budget` |

**Honest reading:** SpawnPacer's measurable win is **budget adherence** (SC3) at the same or lower worst frame, with no measurable scheduling overhead (SC7) and a verified pool (SC5) that is also the fastest paced way to bring a wave in (5.5 frames) and cheap to keep parked (SC6). It does **not** beat the paced baselines on the worst frame by a margin larger than run-to-run noise (SC2), and its spawn path costs 15 more frames of latency than the time cap.

### What remains not done, and why

- ~~The demo recording~~: done in Stage B (2026-12-21), next section.
- **A Blueprint asset driving the API in PIE:** PIE needs the interactive editor, which the unattended queue doesn't run; the reflection test covers the same call path (02 §13 item 12).
- **A shipped game's content:** the demo classes are synthetic, calibrated to realistic per-actor costs (02 §13 item 13).
- **The Test build configuration:** the launcher engine can't build it (01 §7); every number is from Development.
- **A long run in real time:** the stability batch is fixed step like every headline batch (30 minutes of simulated time in about 8.5 minutes of wall time). Uncapped real time is covered by the 3-wave real-time batch only.
- **The cause of the slowdown during a long run's first minutes:** seen in the idle frames too and reported; no temperature or clock-frequency data was recorded, so heat is an inference.
- **Why SPS does about 10% more spawn work per wave than B2** in the untraced main batch: the traced engine scopes don't show it (Insights section).
- **The two late review findings** (a late snapshot when the verifier is switched on mid-session; `Destroy`'s result not read): stated in 02 §13 items 15–16, not fixed, because neither can occur in this project's runs.

## Showcase media (Stage B, 2026-12-21)

**Media only: no result in this document changes.** The plugin `SpawnPacerCore`, the bench world, the bench configs and the bench package (`Build\`) were not touched. One class was added to the game module (`ASPShowcaseDirector`, 05 Part N); nothing in the bench path references it. How the media was made and checked: 08 "Showcase media"; the scripts: 05 Part S; every file: `Media\README.md`.

### What the Showcase holds

| Part | Count |
|---|---|
| CC0 assets (`Tools\assets_manifest.json`, pinned by hash in `assets_lock.json`, credited in `CREDITS.md`) | 23: 1 HDRI (8k), 19 models (2k textures), 1 sand texture set (4k), 2 audio files |
| Scene dressing placed by `ue_build_scene.py` | 5 cliff placements (3 models), 8 rock groups (5 models), 2 pier segments, 2 ships, a cannon, a chest and a lantern at the back of the beach; sky dome, sea plane, sand plane; sun, sky light, height fog, one post-process volume |
| Wave actors | 400 per wave: the bench classes `ASPCrate` (3 mesh components), `ASPGrunt` (6) and `ASPBoss` (24), in 8 cargo looks (4 + 3 + 1), from 10 prop meshes |
| Cameras | 12 still cameras in 3 groups, 8 camera moves, 1 live path (`shots.json`) |

### Queue jobs

| Job | What | Result |
|---|---|---|
| `20261221_082050_179405`, `20261221_082758_6b143b`, `20261221_083304_10a352` | Editor build with the director (three iterations of the class) | ✅ each `Result: Succeeded`, 0 errors, 0 warnings |
| `20261221_082339_e6fb6e` | `ue_import_assets.py`: Interchange import of the 20 Poly Haven models and textures | ✅ 93 s; bounds and material slots in `Saved/showcase_import_report.json` |
| `20261221_082827_5265ac` … `20261221_084527_608163` (22 jobs) | `ue_build_scene.py` / `ue_build_sequences.py` while the scene was dressed: cliffs, sky yaw, fog cut-off, layout, cameras | ✅ 7 to 12 s each |
| `20261221_082912_9fef1f` … `20261221_085012_82c779` (10 jobs) | Movie Render Queue previews at 1920×1080 (scout cameras, the 12 stills, the 8 moves), looked at before any 4K render | ✅ 23 to 133 s each |
| `20261221_085052_afa4a2` | **The 12 stills at 3840×2160, 16 temporal samples** (`render_shots.py stills`) | ✅ 2,384 s. Its log showed the lantern-glass warning (07): the glass was already drawn with the right material, and the mesh asset was fixed before the next step |
| `20261221_093553_be493e`, `20261221_093602_20cf67` | Scene and sequences rebuilt (lantern glass on the mesh asset; the one-way live path) | ✅ |
| `20261221_093616_2187f2` | **`package_showcase.bat`**: game target built, the live map cooked and staged to `Build_Showcase\` | ✅ game build `Result: Succeeded`, 0 warnings (the director's file and the module's generated code compiled, `SpawnPacer.exe` linked); cook `Success - 0 error(s), 0 warning(s)`, 657 packages; `BUILD SUCCESSFUL` |
| `20261221_093734_4d2f3f` | Probe of the packaged Showcase run (CSV profiler, no recorder) | ✅ paced and pooled: 0 frames over 25 ms; numbers in 08 |
| `20261221_094030_6629ab` | Real-time capture, take 1 | ✅ recorded, not used (smoothed graph; 08) |
| `20261221_094604_576146` | **Real-time capture, take 2** (`stat raw`) | ✅ the take in the videos |
| `20261221_095007_225873` | **The 8 camera moves at 3840×2160, 4 temporal samples** (`render_shots.py shots`, 1,650 frames) | ⚠ S1, S2, S3 rendered (210 + 240 + 180 frames in 56 min: 4.5 to 6.5 s per frame), then stopped by hand at the start of S4: all eight at that rate would have taken about 2 hours, over the brief's 75-minute budget. Recorded as `failed` (exit 1) because it was stopped |
| `20261221_104739_8eb551` | Sequences rebuilt with the preset `CFG_FinalFast` (2 samples) | ✅ |
| `20261221_104803_d502a4` | S4, S5, S6, S8 with `CFG_FinalFast` | S4 and S5 rendered (2.2 and 2.7 s per frame); stopped mid-S6 when the owner paused the work (11:15), so the queue has no end record for it. S6 and S8 were rendered again below, S4 too after a look at its frames |
| `20261221_135944_fa3b8c` | Sequences rebuilt with the preset `CFG_Final8` (8 samples) | ✅ 0 errors |
| `20261221_140014_b21d50` | **S6 and S7, `CFG_FinalFast`** | ✅ 180 + 240 frames in 991 s (1.75 and 2.0 s per frame) |
| `20261221_141645_6cfed0` | **S8, `CFG_Final`** | ✅ 180 frames in 847 s (4.1 s per frame) |
| `20261221_143100_a228a4` | **S4 again, `CFG_Final8`** | ✅ 210 frames in 1,571 s (7.0 s per frame). The three jobs above took 57 minutes together. None of the four render logs after 09:35 has the lantern-glass warning |
| `20261221_145732_1603cd` | `make_videos.py cinematic` (ffmpeg only, queued because it is CPU-heavy) | ✅ but 58.2 s: a hand-summed trim of `CUT` was wrong. Replaced by the next job |
| `20261221_150010_78449d` | **`make_videos.py cinematic`**, the final cut | ✅ 63.2 s in 118 s of encoding |
| `20261221_125950_3d5beb`, `20261221_130834_6b2cf7` | Editor and game build after the last director change (commit `9efc960`: `sp.Enabled` restored and a pending wave cancelled on `EndPlay`, no idle tick) | ✅ `SPShowcaseDirector.cpp` compiled in both, 0 errors, 0 warnings |
| `20261221_132719_e40ce5` | **All automation tests after the Showcase work** (`Tools\run_tests.py --expect 40`, on `9efc960`) | ✅ 40 passed, 0 failed |
| `20261221_140028_2d793c` | **Packaged smoke of the unchanged bench package** (`Tools\smoke_game.bat packaged`, `Build\`) | ✅ exit 0 in 5.1 s; `SmokePackaged.log`: bench map `Template_Default` loaded in 0.10 s, clean exit, 0 `Error:` lines |

### Checks on the bench path

| Check | Result |
|---|---|
| `git diff` on `SpawnPacer/Config`, `SpawnPacer/SpawnPacer.uproject`, `SpawnPacer/Plugins` after the media work | Empty: no config, plugin list or plugin code changed |
| The bench package `Build\` | Not rebuilt and not modified (its files keep their 2026-12-21 05:5x times from job `20261221_055346_c14c02`); the paks and the exe keep 05:52–05:54. The only newer files are the smoke run's log (`Build\SmokePackaged.log`) and what any run of the game writes to its own `Saved\` folder |
| `Tools\package.bat` | One change: `-MapsToCook=/Engine/Maps/Templates/Template_Default` (`ProjectParams.cs:1193`), so a future bench package cooks its own map and never the git-ignored Showcase content. **Not exercised:** the bench package was not rebuilt with it in this project; the same flag was run in UE5-UpdateBudget's bench package (526 packages, as before) |
| The project's cooked folder | `Saved\Cooked\Windows` now holds the Showcase cook. Any later `package.bat` run rewrites it; the bench package in `Build\` does not read it |
| The 40 automation tests and the packaged smoke | The two rows above |

### Media checks (measured on the files)

| File | ffprobe | Checked |
|---|---|---|
| 12 stills, `Portfolio\Screenshots\Raw\01–12_*.png` | 3840×2160 PNG each | Looked at every one at 1920 px; no missing texture, no default material, nothing floating |
| `SpawnPacer_Gameplay_1080p60.mp4` | H.264 High, 1920×1080, yuv420p, 60 fps, 3,600 frames, 60.000 s, AAC 48 kHz, 92.6 MB | SpawnPacer part: **0 repeated frames of 2,566**, longest run 0. Pacing-off part: 10 of 913 (its two bursts, held at their real 97 ms), longest run 5 (08). ffmpeg `mpdecimate` agrees: 2,508 of 2,508 frames of the SpawnPacer part kept |
| `SpawnPacer_Cinematic_4K.mp4` | H.264 High, 3840×2160, yuv420p, 30 fps, 1,896 frames, 63.2 s, AAC 48 kHz, 176.8 MB | 60–68 s as the brief asks; `+faststart`. ffprobe shows no descriptive metadata (no title, author, comment or date): only the MP4's structural tags (handler names, brand, the generic encoder name `Lavc libx264`). ffmpeg `blackdetect` (0.1 s, pixel threshold 0.10): 0–3.27 s (the dark title card, its text is a small part of the frame) and 62.6–63.17 s (the closing fade). `freezedetect` (0.5 s): 0.93–3.23 s and 58.0–61.83 s, the two still cards. Nothing black or frozen inside the shots. Frames looked at: title, end card at full size, and eight frames between |
| `Portfolio\Fiverr\` | 4 PNGs at 1024×768; `SpawnPacer_Fiverr.mp4` 1920×1080, 63.2 s, 47.7 MB; PDF 9 pages; title 46 characters, description 1,198 | `fiverr_kit.py check` prints `KIT OK`. The video: H.264 High, 30 fps, the same tags, and the same black and freeze spans as the master (cards and the closing fade only); two frames looked at |
| Links and names | `check_links.py`: 0 problems; the banned-names search over the project (scratch folder included): 0 |

### Weaknesses of the media, stated

- **The scene's timings are not results** and are labelled illustrative everywhere they are visible.
- **A wave is 400 actors, the bench's is 500**, and the scene's classes are a mix of crates, grunts and bosses without the bench's drones.
- **The camera moves slow the arrival** with a 0.25 ms budget so that the order of arrival can be seen; at the real 2 ms budget and Movie Render Queue's 1/120 s clock step the wave would be in within a fraction of a second of film.
- **The real-time picture is upscaled** by the engine's default (72.9 %, about 788 lines to 1080), and the cinematic's two real-time clips are upscaled again to 2160.
- **The recorded game ran at 59.2 frames per second on average** with the recorder beside it, so the gameplay video is 1 % faster than real time.
- **The film's render time went over the brief's 75-minute budget:** about 131 minutes of 4K rendering in all (56 for S1–S3 at 4 samples before the rate was measured, 18 for S4 and S5 at 2 samples, 57 for the final S4, S6, S7 and S8), because the per-frame cost was measured only after the first job had run for an hour. The kept frames are the ones listed above.
- **When the pooled wave leaves (S7), faint warm patches stay on the sand for about 6 frames (0.2 s)** where the lanterns stood: Lumen's lighting history fading out. Real-time Lumen does the same; it was left in.
- **SC2 stays not met.** Nothing in the media says otherwise: the annotated stills and the PDF say that simpler pacing reaches a similar worst frame.
