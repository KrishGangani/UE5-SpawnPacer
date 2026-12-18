# Benchmark batch 2026-12-18_080546_realtime

## Environment

```json
{
  "date": "2026-12-18T08:05:46",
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
| B0 | 20000 | 4 | W | 2428 | 4.77 [4.71-4.84] | 6.42 [6.29-6.70] | 85.87 [85.67-86.16] | 12 / 3 | 3 | 81.65 [81.27-81.79] | 81.75 [81.41-81.85] | 12 / 3 | n/a |
| B0 | 20000 | 4 | D | 1593 | 3.67 [3.66-3.69] | 5.12 [4.98-5.50] | 16.12 [15.24-17.31] | 0 / 0 | 3 | 11.57 [10.32-12.32] | 11.60 [10.32-12.35] | 12 / 3 | n/a |
| B0 | 20000 | 4 | GC | 9 | 7.51 [5.93-7.72] | 9.22 [8.58-11.66] | 9.26 [8.58-11.83] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| B0 | 20000 | 4 | PRE | 536 | 3.68 [3.63-3.72] | 4.98 [4.93-5.44] | 5.66 [5.19-6.99] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| B0 | 20000 | 4 | latency | | wave latency, frames (per-run median): 0.00 [0.00-0.00] | | | | | | | | |
| B2 | 20000 | 4 | W | 2482 | 4.75 [4.71-4.90] | 6.51 [6.49-6.81] | 7.68 [7.48-8.46] | 0 / 0 | 143 | 2.64 [2.61-2.70] | 2.79 [2.71-2.91] | 233 / 67 | n/a |
| B2 | 20000 | 4 | D | 1564 | 3.75 [3.70-3.81] | 5.94 [5.80-6.02] | 9.21 [8.77-9.76] | 0 / 0 | 16 | 2.05 [2.03-2.18] | 2.05 [2.03-2.20] | 1 / 1 | n/a |
| B2 | 20000 | 4 | GC | 9 | 7.17 [6.84-7.93] | 9.04 [8.36-9.73] | 9.06 [8.38-9.83] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| B2 | 20000 | 4 | PRE | 522 | 3.77 [3.71-3.83] | 5.14 [4.86-5.60] | 5.45 [5.04-6.36] | 0 / 0 | 1 | 0.21 [0.21-0.21] | 0.21 [0.21-0.21] | 0 / 0 | n/a |
| B2 | 20000 | 4 | latency | | wave latency, frames (per-run median): 45.50 [44.00-47.00] | | | | | | | | |
| SPP | 20000 | 4 | W | 2473 | 4.78 [4.76-4.80] | 6.44 [6.40-6.64] | 7.67 [7.43-7.98] | 0 / 0 | 24 | 2.06 [2.04-2.19] | 2.06 [2.04-2.23] | 1 / 1 | 1 / 0 |
| SPP | 20000 | 4 | D | 1588 | 3.70 [3.65-3.76] | 5.65 [5.46-5.85] | 7.94 [7.31-11.71] | 0 / 0 | 20 | 2.08 [2.06-2.11] | 2.08 [2.07-2.12] | 0 / 0 | 0 / 0 |
| SPP | 20000 | 4 | GC | 9 | 6.72 [5.79-7.07] | 10.99 [10.43-13.78] | 11.19 [10.55-14.18] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| SPP | 20000 | 4 | PRE | 524 | 3.76 [3.71-3.84] | 4.98 [4.83-5.35] | 5.36 [5.25-5.79] | 0 / 0 | 1 | 0.01 [0.01-0.01] | 0.01 [0.01-0.01] | 0 / 0 | 0 / 0 |
| SPP | 20000 | 4 | latency | | wave latency, frames (per-run median): 5.00 [5.00-6.00] | | | | | | | | |
| SPS | 20000 | 4 | W | 2490 | 4.76 [4.72-4.81] | 6.36 [6.12-6.45] | 7.36 [7.16-7.47] | 0 / 0 | 192 | 2.04 [2.03-2.21] | 2.17 [2.09-2.35] | 4 / 3 | 4 / 0 |
| SPS | 20000 | 4 | D | 1584 | 3.71 [3.70-3.80] | 6.18 [5.96-6.58] | 9.18 [8.28-9.95] | 0 / 0 | 24 | 2.06 [2.05-2.07] | 2.06 [2.05-2.08] | 0 / 0 | 0 / 0 |
| SPS | 20000 | 4 | GC | 9 | 8.02 [7.29-8.48] | 10.14 [8.47-11.10] | 10.28 [8.48-11.25] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| SPS | 20000 | 4 | PRE | 520 | 3.77 [3.69-3.85] | 5.13 [4.87-5.21] | 5.39 [5.14-5.68] | 0 / 0 | 1 | 0.04 [0.01-0.04] | 0.04 [0.01-0.04] | 0 / 0 | 0 / 0 |
| SPS | 20000 | 4 | latency | | wave latency, frames (per-run median): 61.50 [60.00-72.00] | | | | | | | | |

Excluded runs (non-zero exit, timeout, bad capture or log, wrong wave count, or a wave that never completed; their files stay in Raw): none.

Raw files: `Benchmarks/Raw/2026-12-18_080546_realtime_*` (CSV, run report and log per run) and `2026-12-18_080546_realtime_manifest.json`.
