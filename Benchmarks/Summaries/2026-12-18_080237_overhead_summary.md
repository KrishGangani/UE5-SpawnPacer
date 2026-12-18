# Benchmark batch 2026-12-18_080237_overhead

## Environment

```json
{
  "date": "2026-12-18T08:02:37",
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
| B0 | 20000 | 3 | W | 720 | 4.39 [4.35-4.50] | 6.35 [5.94-6.40] | 79.42 [78.98-89.07] | 9 / 3 | 3 | 74.49 [73.88-83.63] | 74.50 [73.89-83.77] | 9 / 3 | n/a |
| B0 | 20000 | 3 | D | 360 | 3.16 [3.15-3.21] | 11.59 [11.13-12.01] | 16.40 [14.84-16.61] | 0 / 0 | 3 | 11.39 [10.57-11.53] | 11.42 [10.60-11.54] | 9 / 3 | n/a |
| B0 | 20000 | 3 | GC | 9 | 7.80 [7.24-7.95] | 9.10 [8.60-10.47] | 9.12 [8.67-10.65] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| B0 | 20000 | 3 | PRE | 120 | 3.11 [3.11-3.18] | 4.39 [4.24-4.50] | 7.33 [7.17-7.76] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| B0 | 20000 | 3 | latency | | wave latency, frames (per-run median): 0.00 [0.00-0.00] | | | | | | | | |
| SPS1000ms | 20000 | 3 | W | 720 | 4.55 [4.35-4.57] | 7.21 [6.82-7.32] | 76.37 [74.92-80.22] | 9 / 3 | 10 | 73.75 [72.67-77.67] | 73.92 [72.71-77.93] | 0 / 0 | 0 / 0 |
| SPS1000ms | 20000 | 3 | D | 360 | 3.18 [3.17-3.27] | 11.51 [11.36-11.64] | 15.33 [14.95-15.45] | 0 / 0 | 6 | 11.05 [10.05-11.16] | 11.12 [10.21-11.19] | 0 / 0 | 0 / 0 |
| SPS1000ms | 20000 | 3 | GC | 9 | 7.47 [5.70-7.60] | 8.48 [8.23-9.55] | 8.51 [8.24-9.59] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| SPS1000ms | 20000 | 3 | PRE | 120 | 3.14 [3.07-3.16] | 4.53 [4.13-5.24] | 7.58 [6.93-7.87] | 0 / 0 | 1 | 0.24 [0.24-0.24] | 0.24 [0.24-0.24] | 0 / 0 | 0 / 0 |
| SPS1000ms | 20000 | 3 | latency | | wave latency, frames (per-run median): 0.00 [0.00-0.00] | | | | | | | | |
| SPSOff | 20000 | 3 | W | 720 | 4.35 [4.30-4.55] | 6.07 [5.72-7.16] | 77.50 [77.50-78.91] | 9 / 3 | 4 | 75.15 [73.81-76.53] | 75.19 [73.82-76.54] | 9 / 3 | 9 / 0 |
| SPSOff | 20000 | 3 | D | 360 | 3.18 [3.17-3.24] | 11.41 [11.29-11.94] | 17.24 [15.47-17.41] | 0 / 0 | 3 | 12.00 [10.94-12.21] | 12.02 [10.95-12.29] | 9 / 3 | 9 / 0 |
| SPSOff | 20000 | 3 | GC | 9 | 7.13 [6.81-7.80] | 9.00 [8.32-9.23] | 9.00 [8.37-9.29] | 0 / 0 | 0 | n/a | n/a | n/a | n/a |
| SPSOff | 20000 | 3 | PRE | 120 | 3.16 [3.11-3.18] | 4.18 [4.10-4.29] | 7.59 [7.22-7.65] | 0 / 0 | 1 | 0.05 [0.05-0.05] | 0.05 [0.05-0.05] | 0 / 0 | 0 / 0 |
| SPSOff | 20000 | 3 | latency | | wave latency, frames (per-run median): 0.00 [0.00-0.00] | | | | | | | | |

Excluded runs (non-zero exit, timeout, bad capture or log, wrong wave count, or a wave that never completed; their files stay in Raw): none.

Raw files: `Benchmarks/Raw/2026-12-18_080237_overhead_*` (CSV, run report and log per run) and `2026-12-18_080237_overhead_manifest.json`.
