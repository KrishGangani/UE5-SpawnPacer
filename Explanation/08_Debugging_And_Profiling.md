# 08 · Debugging And Profiling: SpawnPacer

**Status:** complete for the built system (Stage A, finished 2026-12-21). Every command below was used in this project; job ids and batches are in 09.

## Reading a capture (S2)

- **Run one analysis:** `python -I Tools\csv_stats.py Benchmarks\Raw\<run>.csv` prints, per window (W, D, GC, PRE), the frame count, frames over 33.3 ms and over 16.7 ms, and median / p95 / p99 / max of each column; `--json OUT.json` keeps everything.
- **`FrameTime` is one row late.** A frame's duration is written into the next row (01b B-7). Looking at a spike by hand: find the event row (`SPBench/WaveRequested`), read `SPBaseline/WorkMs` and `GameThreadTime` there, and `FrameTime` in the row after it.
- **Columns that first appear mid-capture** (the engine's `Exclusive/GameThread/ActorSpawning` on the first wave) are only in the end header; `csv_stats.py` reads that one.
- **Self-description:** the last row's metadata holds `spconfig`, `spwavesize`, `spwork`, `spwavehash` and the full command line, so a capture can be identified without its file name.

## Seeing SpawnPacer work

| Want to see | Do this | What you get |
|---|---|---|
| The live state | Console: `sp.Debug 1` | One line per world: `SpawnPacer paced: 1.84 / 2.00 ms (predicted 1.90), 9 jobs (0 forced, 0 cold), 431 pending, 0 parked`, orange when the frame went over its budget (05 K2) |
| Pacing off, for an A/B by eye | `sp.Enabled 0`, then `1` | Every waiting job runs in one frame (the hitch comes back); the cost model keeps learning |
| Another budget, live | `sp.BudgetMs 1` (back to the settings value: `sp.BudgetMs -1`) | Longer waves, fewer jobs per frame |
| Reset checking in a play session | `sp.Pool.VerifyReset 1` | Every acquire of a pooled class is compared with its fresh snapshot; leaks counted in `SpawnPacer/ResetLeaks` and broadcast through `OnResetVerified`. Snapshots are taken only while it is on, so turn it on before the first spawn of a class |
| What the settings applied | The log line `LogSpawnPacer: Spawn Pacer settings: budget 2.000 ms, K 2.00, verify reset 0, 0 of 0 class rules applied.` at every world start | A rule whose class can't be found logs a warning and is skipped |
| Which mode a capture measured | The capture's metadata `SPPacing` (`on`, `pass-through`, `n/a` for the baselines), `SPBudgetMs`, `SPDeviationK`, `SPBossSplit` | Every capture identifies its own configuration |

## The telemetry columns (CSV category `SpawnPacer`)

| Column | Meaning | Healthy in a wave |
|---|---|---|
| `WorkMs` | The whole `RunFrame`, bookkeeping included | ≤ 1.1 × budget, except forced frames |
| `PredictedMs` | What the model predicted for the jobs that ran | Close to `WorkMs`; consistently far above means too much headroom (low utilisation) |
| `Jobs`, `ForcedJobs`, `ColdJobs` | Jobs this frame; first jobs predicted over the budget; jobs with no estimate yet | Cold only on a class's first spawns; forced only for jobs larger than the budget |
| `Pending`, `Completed`, `Dropped`, `Cancelled` | Queue length and per-frame outcomes | `Dropped` 0 unless gameplay destroys half-spawned actors |
| `SpawnMs`, `ConstructMs`, `RegisterMs`, `FinishMs`, `AcquireMs`, `ReleaseMs`, `DestroyMs` | Time per stage kind this frame | `WorkMs` minus their sum is the bookkeeping (SC7) |
| `Parked`, `ResetLeaks` | Pooled actors parked; leaks found this frame | `ResetLeaks` 0 |
| `SPBench/RequestMs` (director) | The cost of making the wave's (or despawn's) requests, on the request frame | Outside SpawnPacer's budget: reported in SC7 |

## Reading a reset-verifier report

- In a soak, the first 20 leaks are logged: `LogSPBench: Display: Leak ComponentProperty on SPDrone_…: Root.RelativeScale3D fresh=[(X=0.300000,…)] now=[(X=1.000000,…)]`. `Where` is `<component>.<property>` (or `Actor.<property>`); `fresh` and `now` are the exported texts.
- **Ask why it differs before you ignore it.** That exact line was the first clean-soak result: not engine bookkeeping but a real placement defect in `Unpark` (09, Mega-polish finish).
- One defect can appear as two kinds: a run-time component also changes the actor's `InstanceComponents`; an attached actor also changes the root's `AttachChildren`.
- The report (`Saved/SPRuns/<tag>_soak.csv`) has the totals and one row per (class, kind); `Tools\run_soak.py` checks it and writes `Benchmarks/Summaries/<batch>_summary.md`.

## Captures and analysis

| Tool | Command (through the queue) | Use |
|---|---|---|
| CSV profiler, per run | `Tools\run_bench.py --configs B0,…,SPP` (the game starts and stops the capture on `BenchStart` / `BenchEnd`) | Every headline number |
| Window statistics | `python -I Tools\csv_stats.py <capture>.csv` | W / D / GC / PRE windows; `--realtime` captures use time-based windows (05 L4) |
| SC numbers | `python -I Tools\sc_report.py <batch>` | Latency (frames; ms of simulated time, or real ms in a `--realtime` batch), work per wave, utilisation, SC3 share, bookkeeping per job, request cost, the worst frame of each wave's spawn span, memory per wave |
| Real-time confirmation | `run_bench.py … --realtime` | No fixed step: real frame deltas (SC1) |
| Memory | `run_bench.py --configs SPS,SPP --extra=-LLM` (with `=`: as a separate word, argparse reads `-LLM` as an option and stops; that cost one batch in campaign 1, 09) | `LLM/*` and `PhysicalUsedMB` columns (06 §43); never mixed with timing runs |
| Insights drill-down | `run_bench.py … --insights` | `Raw/<run>.utrace` with CPU, frame and bookmark channels and named stat events; open in Unreal Insights and look at the engine's own scopes inside a SpawnPacer frame (`STAT_PostActorConstruction`, `STAT_ActorBeginPlay`, component registration) |
| Insights export | `python -I Tools\insights_export.py <batch>` (through the queue: it starts Unreal Insights) | Game-thread timer statistics per traced run (`Summaries\<run>_timers.csv`, kept local) and `<batch>_insights.md`: per configuration the top 25 timers by exclusive time per frame, then the engine's spawn, destroy and purge timers per whole run (05 M1). Per frame, a wave's spawn scopes vanish among the steady work of 500 live actors; the per-run table is the one that compares configurations |
| A traced run's exit code | — | Every traced packaged run ends with **777003** (`CrashReporterCrashed`, `GenericPlatformCrashContext.h:45`) after its capture and log are complete: file tracing in a packaged build of this engine, not project code (09). `run_bench.py` still reports such runs as failed, so the batch's window summary is empty; the trace export doesn't depend on it |
| A long run | `run_bench.py --configs SPS,SPP --runs 2 --waves 150 --no-prime --label stability`, then `sc_report.py <batch>` | The drift table: latency, longest wave, work per wave, worst frame, idle frame time and over-budget frames for four parts of the run. Read the idle frame time first: if it moves, the machine moved (09: a fixed-step run renders uncapped and slowed during its first minutes) |
| Charts | `python -I Tools\make_charts.py --main … --budget … --sizes …` | The README charts (05 M2, Media README) |
| Engine cross-check | Console `spawnactortimer start` / `stop` in a play session | The engine's own per-class spawn cost |
| Automation tests | `Tools\run_tests.py --expect 40` (editor, `-nullrhi`, filter `SpawnPacer`) | Exit code and a per-test list; anything not "Success" fails the job |
