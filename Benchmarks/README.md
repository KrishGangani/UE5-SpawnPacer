# P02 · Benchmarks

Every number in this project's write-up must trace back to a file in this folder. The method is in [../Explanation/01_Problem_Analysis.md §6–7](../Explanation/01_Problem_Analysis.md). The results, batch by batch, are in [../Explanation/09_Testing_And_Benchmarks.md](../Explanation/09_Testing_And_Benchmarks.md).

**State (2026-12-21):** complete. The S2 calibration and the S3 baselines were captured before any SpawnPacer code existed. The Phase 8 campaign ran in Stage A: the 2026-12-18 batches (main, budget, K, overhead, real time, memory, wave sizes) on the build of commit `3d26cd6`, and the 2026-12-21 batches (stability, Insights, the final SC5 soak) on the final build, which differs by one verifier-only fix that does nothing in a timing run (09). Results and verdicts: [09, Mega-polish finish](../Explanation/09_Testing_And_Benchmarks.md#mega-polish-finish-stage-a-2026-12-18).

## Measurement rules

1. **Baselines first.** B0–B3 are captured before SpawnPacer exists, on the same workload, build and machine as every later run.
2. **Packaged Development build only** (never PIE, never the editor). The launcher engine can't build the Test configuration, and Shipping has no CSV profiler.
3. **Fixed step** (`-deterministic -FPS=60 -novsync`), so every run simulates the same frames while CSV `FrameTime` still records each frame's real cost. The capture window is opened and closed by the game itself (`BenchStart` / `BenchEnd` CSV events), never by a timer. One **uncapped real-time** run per configuration confirms SC1.
4. **Real GPU**, windowed 1280×720, default scalability, no VSync, no sound, `-traceautostart=0`; `GameUserSettings.ini` deleted before every run.
5. **Pinned to the performance cores.** `Tools\run_bench.py` pins **itself** once with `pin_self(performance_core_mask())` (`Tools\perf_cores.py`; 0xFFFF on this machine) before it records the environment or starts anything, so every game it launches inherits the mask from its first instruction. It records `applied_mask()` (the mask read back from Windows) in the environment. It starts the real game executable (`Build\Windows\SpawnPacer\Binaries\Win64\SpawnPacer.exe`) with `subprocess.Popen`, waits with a timeout, and kills its process tree in a `finally` block.
6. **One discarded priming run per batch**, then **interleaved runs with the configuration order rotated each round**. Runs per combination = **the number of configurations** in the batch (and at least 2), so every configuration sits in every order position exactly once. Combinations no success criterion needs are skipped. One stated exception: the 150-wave stability batch has no priming run, because its first waves are part of what it examines (09).
7. **Statistics:** `FrameTime` is read one row later than the other columns, because the engine writes a frame's duration into the next row (01b B-7). Per run and per analysis window (wave, despawn, GC, pre-wave; 01 §6.3), the median, p95, p99 (linear-interpolation percentiles) and max frame time, and the count of frames over 33.3 ms and over 16.7 ms. Then the median across runs with the [min–max] range; counts are also summed. An improvement is claimed only when run ranges don't overlap. FPS is never used as evidence.
8. **Memory runs are separate** (`-LLM`), because LLM adds its own cost.
9. **The environment is recorded with every batch** (below), automatically, by `Tools\run_bench.py`.
10. **Every benchmark batch is one job in the machine-wide queue** (`tools\ue_queue.py`), so no build or other project's job runs beside it.

## Folders

| Folder | What goes in it | Rule |
|---|---|---|
| `Raw\` | CSV profiler captures (`.csv`), per-run reports, game logs (`.log`), Unreal Insights traces (`.utrace`), one `_manifest.json` per batch | **Never edited.** Anything re-processed is written to `Summaries\`. Only the manifests are in git (exact command lines, environment, per-run statistics). Captures are too large for git and UE logs hold machine-specific paths. The captures of the v1 batches (up to 2026-11-21) are in `P02_SpawnPacer_raw_benchmarks.zip` on this repository's **Releases** page (`raw-data-v1`); the captures of later batches stay on the author's PC |
| `Summaries\` | Computed statistics, SC1–SC7 pass/fail tables, charts | Each summary names the batch it was computed from |

## File naming

`<batch>_<Config>[_W<work>][_B<budget>]_r<run>.<ext>`, with `<batch>` = `YYYY-MM-DD_HHMMSS[_label]` (time-stamped, so two batches can never collide; the run script refuses to overwrite).

- `<Config>`: `B0` plain `SpawnActor` · `B1` deferred, count cap · `B2` time cap checked between spawns · `B3` simple pool · `SPS` SpawnPacer spawn path · `SPP` SpawnPacer pool path (plus `SPS-Whole` for the split ablation).
- `_W<work>`: the BeginPlay work (`-SPWork=`) of the run, e.g. `_W20000` (always written; the calibrated value is 20000).
- Since Stage A, a variant's settings are part of its configuration name instead of a `_B` suffix: `B2_1ms`, `SPS4ms`, `SPP1ms` (budget sweep), `SPSK0`…`SPSK4` (K sweep), `SPS1000ms` and `SPSOff` (overhead; `SPSOff` = `sp.Enabled 0`), and `SPSBossDeferred` etc. (split ablation). `run_bench.py` lists each one's arguments.
- Soak runs: `<batch>_<SeededKind>_soak.csv` + `.log` (`run_soak.py`), one per seeded kind, `None` = the clean run.
- Insights runs: `<batch>_<Config>_W<work>_r<run>.utrace`, and `Summaries\<run>_timers.csv` + `<batch>_insights.md`. The `_timers.csv` exports (about 0.6 MB per run) stay local like the raw captures and travel with the batch's raw zip; `_insights.md` is in git.
- Every batch also gets `Summaries\<batch>_sc.md` from `sc_report.py` (latency, utilisation, SC3 shares, bookkeeping per job, memory per wave).
- Example: `2026-11-25_101500_B2_W20000_r3.csv` (+ `_report.csv` + `.log`), `2026-11-25_101500_manifest.json` in `Raw\`, and `2026-11-25_101500_summary.md` in `Summaries\`.
- `_r0_prime` files are the discarded priming run. They are kept for transparency and excluded from every summary.

## Environment record (written into every manifest and summary)

```text
Engine:            UE 5.8.4 (CL 58902052), launcher build
Build:             Development, standalone packaged (never PIE)
Compiler:          MSVC 14.44.35229 (VS 2022), Windows SDK 10.0.22621.0
CPU / GPU / RAM:   i7-14650HX (8P + 8E) / RTX 5070 Laptop (driver 610.47) / 32 GB
CPU affinity:      performance cores only: applied_mask() read back after pin_self (0xFFFF on this machine)
Storage:           project on D: (Kingston NVMe), engine on C: (WD NVMe)
OS:                Windows 11 build 26200
Power:             AC, power plan recorded per batch
Resolution:        1280x720 windowed, default scalability, no VSync, no sound
Command line:      exact, per run, in the manifest
Warm-up:           5 s (pool fill for B3/SPP)     Capture: 3 wave cycles x 12 s     Runs: = number of configs, interleaved + 1 priming run
```

## Run log

| Batch | Configs | Runs | Purpose | Summary |
|---|---|---|---|---|
| `2026-12-21_063228_insights` | B0, B2, SPS, SPP, traced (`--insights`) | 4 each + priming | **Insights drill-down** (09 Stage A; not evidence): the engine's spawn scopes cost 33–48% more spread than in one burst, the same for B2 and SPS. Every traced run exits with 777003 after a complete capture, so the window summary lists all runs as excluded | [insights](Summaries/2026-12-21_063228_insights_insights.md) · [summary](Summaries/2026-12-21_063228_insights_summary.md) |
| `2026-12-21_055754_stability` | SPS, SPP, **150 waves** per run (30 minutes of simulated time), no priming run | 2 each | **Stability** (09 Stage A): 0 frames over 33.3 ms in 600 waves; 99.43% / 99.12% of work frames within 1.1 × budget; no drift after a start-up ramp of the machine | [summary](Summaries/2026-12-21_055754_stability_summary.md) · [SC and drift](Summaries/2026-12-21_055754_stability_sc.md) |
| `2026-12-21_055452_soak` | Soak: clean + 6 seeded kinds, on the final build | 1 each, 10,000 acquires | **SC5 met** again after the snapshot-lifetime fix: identical counts | [summary](Summaries/2026-12-21_055452_soak_summary.md) |
| `2026-12-18_085903_stability` | SPS, SPP, 150 waves | 3 of 4 complete | **Interrupted, not used:** the job was stopped during its fourth run. Raw files and manifest kept, no summary; re-run as `2026-12-21_055754_stability` | — |
| `2026-12-18_083753_n5000` | B0, B2, SPS, SPP, **5,000 actors**, 2 waves, warm-up 25 s, life 20 s, cycle 40 s | 4 each + priming | **Scalability** (09 Stage A): B0 763 ms; paced configs 27–31 ms worst frame, 0 over 33.3 ms | [summary](Summaries/2026-12-18_083753_n5000_summary.md) · [SC](Summaries/2026-12-18_083753_n5000_sc.md) |
| `2026-12-18_082655_n2000` | B0, B2, SPS, SPP, **2,000 actors**, warm-up 15 s, life 10 s, cycle 20 s | 4 each + priming | **Scalability**: B0 346 ms; paced 14–15 ms | [summary](Summaries/2026-12-18_082655_n2000_summary.md) · [SC](Summaries/2026-12-18_082655_n2000_sc.md) |
| `2026-12-18_082154_n100` | B0, B2, SPS, SPP, **100 actors** | 4 each + priming | **Scalability**: B0 19 ms; paced 5–6 ms | [summary](Summaries/2026-12-18_082154_n100_summary.md) · [SC](Summaries/2026-12-18_082154_n100_sc.md) |
| `2026-12-18_082000_memory` | SPS, SPP with `-LLM` | 2 each + priming | **SC6** (09 Stage A): 500 parked ≈ 3.4–3.8 MB, 500 live ≈ 16.4–18.3 MB (LLM/TrackedTotal) | [summary](Summaries/2026-12-18_082000_memory_summary.md) · [SC](Summaries/2026-12-18_082000_memory_sc.md) |
| `2026-12-18_080546_realtime` | B0, B2, SPS, SPP, uncapped real time | 4 each + priming | **SC1 confirmation**: 0 frames over 33.3 ms for SPS and SPP (B0: 12) | [summary](Summaries/2026-12-18_080546_realtime_summary.md) · [SC](Summaries/2026-12-18_080546_realtime_sc.md) |
| — | SPS, SPP with `-LLM` (campaign 1) | — | **Not run:** `--extra -LLM` was rejected by the script's argument parser (a value starting with `-` needs `--extra=-LLM`); re-run as `082000_memory` | — |
| `2026-12-18_080237_overhead` | B0, SPS at 1,000 ms, SPS pass-through | 3 each + priming | **SC7**: work per wave 1.00 × B0; 0.41 µs bookkeeping per job | [summary](Summaries/2026-12-18_080237_overhead_summary.md) · [SC](Summaries/2026-12-18_080237_overhead_sc.md) |
| `2026-12-18_075722_ksweep` | SPS with K = 0, 1, 2, 4 | 4 each + priming | **K sweep** (11 §1): all meet SC3; latency 55–60 frames | [summary](Summaries/2026-12-18_075722_ksweep_summary.md) · [SC](Summaries/2026-12-18_075722_ksweep_sc.md) |
| `2026-12-18_074614_budget` | B2, SPS, SPP at 1 and 4 ms | 6 each + priming | **Budget sweep** (11 §2) | [summary](Summaries/2026-12-18_074614_budget_summary.md) · [SC](Summaries/2026-12-18_074614_budget_sc.md) |
| `2026-12-18_073503_main` | B0, B1, B2, B3, SPS, SPP | 6 each + priming | **The main matrix** (SC1–SC4) | [summary](Summaries/2026-12-18_073503_main_summary.md) · [SC](Summaries/2026-12-18_073503_main_sc.md) |
| `2026-12-18_073250_soak` | Soak: clean + 6 seeded kinds | 1 each, 10,000 acquires | **SC5 met** | [summary](Summaries/2026-12-18_073250_soak_summary.md) |
| `2026-12-18_072746_soak` | Soak: clean + 6 seeded kinds | 1 each | **Failed, kept as evidence:** every reused actor reported `Root.RelativeScale3D`; found the placement defect fixed in `3d26cd6` (09 Stage A) | [summary](Summaries/2026-12-18_072746_soak_summary.md) |
| `2026-11-21_090236_split_balanced` | SPS with the boss PerComponent, Deferred, Whole; at 2 ms and 1 ms | 6 each + priming | **The split ablation** (09 S6): the split matters only at 1 ms (81 forced frames whole, 8–9 split); PerComponent buys nothing over Deferred for this boss | [summary](Summaries/2026-11-21_090236_split_balanced_summary.md) |
| `2026-11-21_081704_split` | The same six | 4 each + priming | **Superseded:** unbalanced rotation (4 runs for 6 configurations); re-run as `split_balanced` | [summary](Summaries/2026-11-21_081704_split_summary.md) |
| `2026-11-21_061433_sps_first` | SPS (budget 2 ms; grunts and bosses Deferred) | 1 + priming | **The first SpawnPacer run** (09 S5): SC1 met; SC3 2 of 152 spawn frames over 1.1 × budget; latency 47–55 frames | [summary](Summaries/2026-11-21_061433_sps_first_summary.md) |
| `2026-11-21_035912_baseline` | B0, B1 (K = 14), B2 (2 ms), B3; work 20000 | 4 each + priming | **The baseline matrix** SpawnPacer must beat, captured before SpawnPacer code existed (09 S3) | [summary](Summaries/2026-11-21_035912_baseline_summary.md) |
| `2026-11-21_040413_spawntimer` | B0 with `-SPSpawnTimer` | 1 | The engine's per-class spawn time (H2), in the run's log | [summary](Summaries/2026-11-21_040413_spawntimer_summary.md) |
| `2026-11-21_031105_calib` | B0, BeginPlay work 0 / 2000 / 4000 / 8000 | 2 each + priming | S2 calibration of the BeginPlay work (chosen: 20000) and the S1 checks (same wave hash in all runs, B0 hitches on every wave) | [summary](Summaries/2026-11-21_031105_calib_summary.md) |
