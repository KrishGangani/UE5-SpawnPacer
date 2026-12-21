# Benchmark batch 2026-12-21_055754_stability

## Environment

```json
{
  "date": "2026-12-21T05:57:54",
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
| SPP | 20000 | 2 | W | 36000 | 5.33 [5.30-5.35] | 7.15 [7.14-7.17] | 9.64 [9.59-9.68] | 0 / 0 | 900 | 2.19 [2.18-2.20] | 2.38 [2.34-2.42] | 15 / 8 | 15 / 0 |
| SPP | 20000 | 2 | D | 18000 | 4.00 [3.90-4.09] | 6.67 [6.67-6.68] | 8.58 [8.20-8.96] | 0 / 0 | 722 | 2.19 [2.18-2.20] | 2.37 [2.27-2.47] | 15 / 8 | 15 / 0 |
| SPP | 20000 | 2 | GC | 450 | 5.54 [5.51-5.56] | 12.43 [12.10-12.76] | 13.68 [13.48-13.87] | 0 / 0 | 1 | 0.04 [0.04-0.04] | 0.04 [0.04-0.04] | 0 / 0 | 0 / 0 |
| SPP | 20000 | 2 | PRE | 8940 | 3.98 [3.89-4.06] | 5.41 [5.28-5.54] | 7.64 [7.22-8.05] | 0 / 0 | 14 | 0.08 [0.07-0.09] | 0.09 [0.08-0.10] | 0 / 0 | 0 / 0 |
| SPP | 20000 | 2 | latency | | wave latency, frames (per-run median): 5.00 [5.00-5.00] | | | | | | | | |
| SPS | 20000 | 2 | W | 36000 | 5.19 [5.18-5.20] | 6.98 [6.93-7.02] | 9.79 [8.87-10.72] | 0 / 0 | 9187 | 2.15 [2.14-2.16] | 3.15 [2.45-3.85] | 105 / 64 | 105 / 0 |
| SPS | 20000 | 2 | D | 18000 | 3.86 [3.84-3.88] | 8.52 [8.41-8.63] | 12.82 [11.82-13.82] | 0 / 0 | 722 | 2.14 [2.12-2.16] | 2.59 [2.49-2.69] | 9 / 6 | 9 / 0 |
| SPS | 20000 | 2 | GC | 450 | 7.77 [7.71-7.82] | 11.46 [11.30-11.62] | 12.42 [12.40-12.44] | 0 / 0 | 3 | 0.03 [0.03-0.03] | 0.03 [0.03-0.03] | 0 / 0 | 0 / 0 |
| SPS | 20000 | 2 | PRE | 8940 | 3.85 [3.83-3.88] | 5.33 [5.27-5.39] | 7.63 [7.30-7.95] | 0 / 0 | 26 | 0.15 [0.14-0.17] | 0.17 [0.15-0.19] | 0 / 0 | 0 / 0 |
| SPS | 20000 | 2 | latency | | wave latency, frames (per-run median): 61.00 [60.00-62.00] | | | | | | | | |

Excluded runs (non-zero exit, timeout, bad capture or log, wrong wave count, or a wave that never completed; their files stay in Raw): none.

Raw files: `Benchmarks/Raw/2026-12-21_055754_stability_*` (CSV, run report and log per run) and `2026-12-21_055754_stability_manifest.json`.
