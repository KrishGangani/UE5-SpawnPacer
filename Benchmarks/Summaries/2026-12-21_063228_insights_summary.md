# Benchmark batch 2026-12-21_063228_insights

## Environment

```json
{
  "date": "2026-12-21T06:32:28",
  "engine": "5.8.4 (CL 58902052)",
  "build_config": "Development (packaged)",
  "compiler": "MSVC 14.44.35229, Windows SDK 10.0.22621.0",
  "cpu": "Intel(R) Core(TM) i7-14650HX",
  "gpus": "Intel(R) UHD Graphics (driver 32.0.101.7088); NVIDIA GeForce RTX 5070 Laptop GPU (driver 32.0.16.2147)",
  "ram_gb": "31.6",
  "os": "Microsoft Windows 11 Home Single Language build 26300",
  "power_plan": "Power Scheme GUID: 6fecc5ae-f350-48a5-b669-b472cb895ccf  (Turbo)",
  "on_ac_power": true,
  "resolution": "1280x720 windowed, default scalability",
  "common_args": "-windowed -ResX=1280 -ResY=720 -nosound -unattended -traceautostart=0 -deterministic -FPS=60 -novsync -SPExit -csvStartOnEvent=BenchStart -csvStopOnEvent=BenchEnd",
  "cpu_affinity": "0xFFFF (performance cores only; hybrid CPU)"
}
```

## Results per analysis window (01_Problem_Analysis.md 6.3)

FrameTime cells: median across runs of each run's statistic, then [min-max across runs], in ms. Hitch columns: frames over 33.3 ms, summed over runs, and the largest count in one run.

| Config | Work | Runs | Window | Frames/run | FrameTime median | p99 | max | >33.3 ms (sum / worst run) | Spawn frames/run | Spawn work p99 (ms) | Spawn work max (ms) | Spawn frames > 1.1 x budget (sum / worst run) | SC3: of them unforced / forced frames (sum) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|

Excluded runs (non-zero exit, timeout, bad capture or log, wrong wave count, or a wave that never completed; their files stay in Raw): 2026-12-21_063228_insights_B0_W20000_r1, 2026-12-21_063228_insights_B2_W20000_r1, 2026-12-21_063228_insights_SPS_W20000_r1, 2026-12-21_063228_insights_SPP_W20000_r1, 2026-12-21_063228_insights_B2_W20000_r2, 2026-12-21_063228_insights_SPS_W20000_r2, 2026-12-21_063228_insights_SPP_W20000_r2, 2026-12-21_063228_insights_B0_W20000_r2, 2026-12-21_063228_insights_SPS_W20000_r3, 2026-12-21_063228_insights_SPP_W20000_r3, 2026-12-21_063228_insights_B0_W20000_r3, 2026-12-21_063228_insights_B2_W20000_r3, 2026-12-21_063228_insights_SPP_W20000_r4, 2026-12-21_063228_insights_B0_W20000_r4, 2026-12-21_063228_insights_B2_W20000_r4, 2026-12-21_063228_insights_SPS_W20000_r4.

Raw files: `Benchmarks/Raw/2026-12-21_063228_insights_*` (CSV, run report and log per run) and `2026-12-21_063228_insights_manifest.json`.
