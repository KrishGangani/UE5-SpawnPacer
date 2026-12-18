# P02 · Media

Every chart here is drawn by [`Tools/make_charts.py`](../Tools/make_charts.py) from the benchmark data in [`Benchmarks/`](../Benchmarks/README.md); no value is typed in. To redraw them:

```text
python -I Tools\make_charts.py --main 2026-12-18_073503_main --budget 2026-12-18_074614_budget --sizes 100=2026-12-18_082154_n100,500=2026-12-18_073503_main,2000=2026-12-18_082655_n2000,5000=2026-12-18_083753_n5000
```

| File | What it shows | Batches |
|---|---|---|
| `main_matrix.png` | The main matrix at 2 ms: worst frame of the wave window, share of spawn frames over 1.1 × budget, wave latency, for B0–B3, SPS and SPP | `2026-12-18_073503_main` |
| `budget_sweep.png` | B2, SPS and SPP at 1, 2 and 4 ms: budget overruns, worst frame, latency | `2026-12-18_074614_budget` + the main batch's 2 ms |
| `wave_size_scaling.png` | B0, B2, SPS and SPP at 100, 500, 2,000 and 5,000 actors per wave: worst frame while a wave spawns (log scale), latency | `n100`, `main`, `n2000`, `n5000` |

**Style:** baselines grey, SpawnPacer's spawn path (SPS) blue, its pool path (SPP) orange; one measure per panel (no second y-axis); points and bars are the median across runs, error bars the [min–max] range across runs; every footnote names its batches.

**Not here yet:** the recorded demonstration (produced separately).
