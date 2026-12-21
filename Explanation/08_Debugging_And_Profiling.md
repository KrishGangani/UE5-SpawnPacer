# 08 · Debugging And Profiling: SpawnPacer

**Status:** complete for the built system (Stage A, finished 2026-12-21). Every command below was used in this project; job ids and batches are in 09. The last section covers the Showcase media (Stage B).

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

## Showcase media: how the real-time recording was made and checked (Stage B, 2026-12-21)

Media only. Nothing here is a headline measurement: the project's numbers come from the bench batches (09). The pipeline's scripts are explained in 05 Part S, the director in 05 Part N.

**Why a real-time capture.** A Movie Render Queue frame can't hold the engine's frame-time graph or the `sp.Debug` line (they are drawn by the game viewport, and Movie Render Queue renders outside it), and a movie render has no real frame times anyway: it takes as long per frame as it needs. So everything that shows SpawnPacer *working* is a recording of the packaged Showcase build (`Build_Showcase\`, its own package of the map `/Game/Showcase/Maps/Showcase_Live`, 05 S7) running in real time.

**What is on screen**

| Element | Where it comes from |
|---|---|
| `SpawnPacer paced: 1.84 / 2.00 ms (predicted 2.41), 8 jobs (0 forced, 0 cold), 128 pending, 0 parked` | The plugin's own `sp.Debug 1` line ("Seeing SpawnPacer work" above). With pacing off it reads `SpawnPacer pass-through` |
| `Showcase wave 3, Paced: 400 actors, entering (265 here)` / `entered in 56 frames, worst frame 16.8 ms` | The Showcase director's line (05 N1): real time of this run, illustrative |
| `Frame:`, `Game:`, `Draw:`, `RHIT:`, `GPU Time:` … on the right | `stat unit`, switched on by `stat unitgraph` (`UnrealEngine.cpp:19886-19893`). These values are smoothed |
| The graph bottom-left, titled "(Raw timings)" | `stat unitgraph` with `stat raw`: each frame's own time instead of the smoothed one (`UnrealClient.cpp:455-464`, title at `:1123`), so one long frame is one spike. The green line is the frame time |
| "33.9 ms (budget)" inside the graph | **The engine's own line, not SpawnPacer's budget:** `t.TargetFrameTimeThreshold` (`UnrealClient.cpp:1046-1049`, drawn at `:1144`). The engine also prints the value of a spike that goes over it ("76.9") |
| `RenderRes: 72.9% (1400x788)` | The engine's default for a desktop game, not a setting of this project: `r.ScreenPercentage` defaults to 0 (`LegacyScreenPercentageDriver.cpp:38`), which hands the choice to `r.ScreenPercentage.Default.Desktop.Mode` = based on display resolution (`:18`), and TSR upscales the result to the window. So the picture is a 1080p output upscaled from about 788 lines |
| The mode label, the box round "Frame:", the note | Added in the edit (`make_videos.py gameplay`), placed at the times the game logged |

**The path** (`Tools\showcase\capture_gameplay.py`, then `Tools\showcase\make_videos.py retime` and `gameplay`):

| Step | What it does | Engine facts and findings |
|---|---|---|
| Window | A borderless 1920×1080 window at 0,0 of the 2560×1600 display: `-windowed -ResX=1920 -ResY=1080 -ForceRes -WinX=0 -WinY=0`, `bUseBorderlessWindow=True`, `bAllowHighDPIInGameMode=True` (06 §47) | Without `-ForceRes` the engine may shrink the window to the work area (`GameEngine.cpp:413-414`). Without the DPI setting Windows stretches the back buffer on this 150 % display. Both are set for this run only |
| Size check | From a per-monitor-DPI-aware Python process, reads the window's client rectangle until it covers 1920×1080 at 0,0 and has kept its size for three polls | The script refuses to record a wrong size (exit 4) |
| Frame pacing | `t.MaxFPS 60` (`UnrealEngine.cpp:12137`) with `-novsync` (`UnrealEngine.cpp:2559`) | The engine's own limiter paces the frames; VSync on a 165 Hz display would not give 60 |
| Camera | `SEQ_Live`: one slow, one-way arc of 130 s behind the beach (`shots.json` "live"), auto-played by a Level Sequence Actor | A path that never turns back: every frame differs from the one before, which is also what lets the repeat check tell a repeated frame from a new one |
| Waves | `-SPShowcaseWavesPerMode=3 -SPShowcaseCycle=7.5 -SPShowcaseLife=4.5 -SPShowcaseFirstWave=6`: a wave of 400 every 7.5 s, on the beach for 4.5 s; waves 0–2 with pacing off, 3–5 paced, 6 and later from the pool. The director logs every step; `-FORCELOGFLUSH` (`OutputDeviceFile.cpp:575`) writes each line at once | Wave 0 is warm-up and is not recorded: by wave 1 the shaders, shadows and Lumen have seen every prop. The recording starts 3.8 s after wave 0's logged request |
| Recording | ffmpeg `gfxcapture` (Windows Graphics Capture of that window, cursor off, `max_framerate=165`), `hwdownload`, `-fps_mode passthrough`, NVENC constant quality 14, `-map_metadata -1` → `gameplay_raw.mkv` (66 s) | Every presented frame once, with the time it reached the desktop. No frame-rate filter here |
| Retime | Drops the first 1.2 s (the capture starts with a stall of about 0.2 s), then lays the frames out in order, **one per 1/60 s** → `gameplay_60.mkv` (x264, constant quality 10) and `gameplay_60.json` | The desktop is composed at 165 Hz, so a frame of the 60 fps game stays up for 1 to 6 refreshes; sampling that on a fixed 60 Hz clock would repeat and drop frames the game did not repeat or drop (measured in UE5-UpdateBudget: 17–24 % repeats) |
| **Retime: long frames are kept long** | A frame that stayed on screen for 45 ms or more is held for its real length (`round(ms × 60 / 1000)` output frames) | **Otherwise the retime would hide the hitch this project is about.** Below 45 ms a gap is ordinary 165 Hz jitter (in this take normal frames stayed up 6 to 37 ms). With SpawnPacer on, a frame of 60 ms or more stops the script: that take would not be used |
| Clock offset | The game log's times are moved onto the capture's clock: each pacing-off wave's long frame is on screen from the moment the wave is requested; the median difference over those waves is the offset | ⚠ **found on the first take:** the labels were 0.78 s late. `capture_gameplay.py` notes the time just before it starts ffmpeg, and the first captured frame comes later by however long ffmpeg and the capture session take to start (0.78 s in take 1, 0.15 s in take 2). The offset is in `gameplay_60.json` |
| Edit | Mode label and note (right of the engine's graph, so nothing covers it), an accent box and tag at `stat unit`'s "Frame:" line, fade in and out, CC0 wave ambience; x264 High, constant quality 17, 60 fps | `SpawnPacer_Gameplay_1080p60.mp4` |

**Before recording: the probe** (`capture_gameplay.py --probe`, queue job `20261221_093734_4d2f3f`). The same run with the CSV profiler from the first frame and no recorder. A frame's wave comes from SpawnPacer's own `Jobs` column (a stretch of frames with jobs after a second without any is a wave entering or leaving), its mode from the director's log. Frames after the warm-up wave:

| Mode | Frames | Frame time median / p99 / max (ms) | Frames over 25 ms | Game thread median / p99 / max (ms) | GPU median / p99 / max (ms) |
|---|---|---|---|---|---|
| Pacing off | 869 | 16.67 / 20.91 / 224.69 | 8 | 2.37 / 17.20 / 205.43 | 8.56 / 13.41 / 16.06 |
| Paced | 1,350 | 16.67 / 18.47 / 22.93 | 0 | 1.63 / 7.08 / 10.77 | 9.00 / 11.35 / 12.59 |
| Pooled | 2,456 | 16.67 / 18.48 / 23.82 | 0 | 1.63 / 10.47 / 14.87 | 10.82 / 14.50 / 15.58 |

- The 8 slow pacing-off frames are two per wave entering (205.9 and 52.1 ms; 224.7 and 36.3 ms) and two per wave leaving (44.9 and 34.2 ms; 44.3 and 26.5 ms): the burst of spawns, the renderer's reaction to 400 new shadow casters, and 400 destroys in one frame.
- With SpawnPacer on, no frame was over 25 ms, the forced garbage collection after each wave included, and the GPU had room under the 16.7 ms frame. So nothing in the renderer was lowered for the recording: the only `r.` setting on the command line is `r.GenerateMeshDistanceFields`, which Lumen needs (06 §47).
- **A probe's burst is not the take's burst.** In the probe a pacing-off wave cost one frame of 206 to 225 ms; in both recorded takes it cost about 76 ms. The CSV capture is the only difference between the runs; the cause was not investigated, and neither number is a result. The bench's number for a 500-actor burst is 80.94 ms (README).

**The takes**

| Take | Queue job | Used? | Why |
|---|---|---|---|
| 1 | `20261221_094030_6629ab` | No | The graph showed the engine's default **smoothed** timings: a 76 ms frame was a small bump. `stat raw` was added so one long frame is one spike. This take also showed the 0.78 s clock offset |
| 2 | `20261221_094604_576146` | **Yes** | `stat unitgraph` + `stat raw` |

**No CSV profiler in the take.** A running CSV capture draws "CsvProfiler frame: N" with the on-screen messages (`UnrealEngine.cpp:13796`), so the profiler ran in the probe only.

**Verified on the final file** (`gameplay_60.json`, `gameplay_repeats.json`, ffprobe):

| Check | Result |
|---|---|
| Format | H.264 High, 1920×1080, yuv420p, 60 fps constant, 3,600 frames, 60.000 s, AAC 48 kHz, 92.6 MB |
| Captured frames | 3,901 in 66 s; 0 equal to the frame before |
| **Repeated frames, SpawnPacer part** (paced + pooled, 16.2 s to 59 s) | **0 of 2,566 (0.0 %), longest run 0.** The limit was under 2 % with no run of 3 or more. Method: mean absolute difference of consecutive frames at 480×270 greyscale, repeat = under 0.1 (`measure_repeats.py`); the first and last second (the fades) are left out |
| **Repeated frames, pacing-off part** (1 s to 16.2 s), reported separately | **10 of 913 (1.1 %), longest run 5:** the two recorded bursts. Each one's long frame stayed on screen for 97 ms and is held for 6 output frames (5 repeats). The label on screen says "the long frames are real" |
| Second opinion: ffmpeg `mpdecimate` (default thresholds; it drops a frame that is nearly the same as the one kept before it) | SpawnPacer part (17.2 s to 59 s): **2,508 of 2,508 frames kept**. Pacing-off part (1 s to 16.2 s): 902 of 912 kept, the 10 dropped being the two held hitch frames. Same answer as `measure_repeats.py` |
| Long frames with SpawnPacer on | None of 45 ms or more. The longest time any frame stayed on screen outside the two bursts was 37 ms |
| Game pacing during the take | 54 to 61 new frames in every real second |
| Real time against video time | The 3,590 game frames of the video took **60.62 s** to play and fill **60.00 s**: with the recorder running the game averaged 59.2 frames per second, so the video runs 1 % faster than real time. Stated here because a retimed file must say so |
| Waves (video time) | Pacing off: 2.4 s and 9.75 s. Paced: 17.2 s, 24.6 s, 32.1 s. Pooled: 39.5 s, 46.8 s, 54.3 s. Label changes at 16.2 s and 38.5 s |
| The director's log for the recorded waves | Pacing off: 400 actors in 1 frame, worst frame 75.5 and 76.9 ms. Paced: 56, 63 and 54 frames (0.89 to 1.04 s), worst frame 16.7 to 16.8 ms. Pooled: 15, 14 and 17 frames (0.23 to 0.28 s), worst frame 16.7 ms |

**What the on-screen numbers are.** They are the game's own, live, and they are **illustrative**: the run has Lumen, a dressed scene with 400 new shadow casters per wave, a screen recorder, a 60 fps cap, 400 actors per wave instead of the bench's 500, and no CPU pinning. A capped game can't show a frame shorter than 16.7 ms, so "worst frame 16.7 ms" means "no frame was late", not "the wave cost 16.7 ms". The headline numbers stay the bench's.

**Known flaws, left in.**
- A faint grey line, "'DisableAllScreenMessages' to suppress", sits under the two debug lines. The engine draws it with every on-screen message in a Development build (`UnrealEngine.cpp:13748-13753`); hiding it would hide the `sp.Debug` line too.
- The pacing-off hitch on screen (about 76 ms) is close to the bench's 80.94 ms by coincidence: another map, another wave size, real rendering.
- When a pacing-off wave *leaves*, 400 actors are destroyed in one frame (44 ms in the probe). In the take those frames stayed on screen for less than the 45 ms hold threshold (the longest frame outside the two bursts: 37 ms), so each is shown as one frame. They fall inside the "pacing off" label.
- The paced waves took 54 to 63 frames to arrive here. The bench's 56 frames is for another wave size on another map; that the two are close is a coincidence.

**The cinematic** (`make_videos.py cinematic`) uses two clips of this same take (one burst, one paced wave), scaled up from 1920×1080 and captioned as real-time captures. Its other shots are Movie Render Queue renders at 3840×2160 with 2, 4 or 8 temporal samples, chosen per shot by looking at 4K frames at 100 % (05 S6; the list is in `Media\README.md`); in the arrival shots the arrival is slowed for the camera with a 0.25 ms budget (05 S6), and the caption says so.
