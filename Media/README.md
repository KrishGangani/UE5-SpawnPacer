# P02 · Media

Charts, the architecture picture and the Showcase screenshots. Every number in a chart or a caption comes from the bench batches ([README](../README.md) "Benchmark results", [09](../Explanation/09_Testing_And_Benchmarks.md)); the Showcase scene measures nothing.

## Charts and diagram

Every chart here is drawn by [`Tools/make_charts.py`](../Tools/make_charts.py) from the benchmark data in [`Benchmarks/`](../Benchmarks/README.md); no value is typed in. To redraw them:

```text
python -I Tools\make_charts.py --main 2026-12-18_073503_main --budget 2026-12-18_074614_budget --sizes 100=2026-12-18_082154_n100,500=2026-12-18_073503_main,2000=2026-12-18_082655_n2000,5000=2026-12-18_083753_n5000
```

| File | What it shows | Batches |
|---|---|---|
| `main_matrix.png` | The main matrix at 2 ms: worst frame of the wave window, share of spawn frames over 1.1 × budget, wave latency, for B0–B3, SPS and SPP | `2026-12-18_073503_main` |
| `budget_sweep.png` | B2, SPS and SPP at 1, 2 and 4 ms: budget overruns, worst frame, latency | `2026-12-18_074614_budget` + the main batch's 2 ms |
| `wave_size_scaling.png` | B0, B2, SPS and SPP at 100, 500, 2,000 and 5,000 actors per wave: worst frame while a wave spawns (log scale), latency | `n100`, `main`, `n2000`, `n5000` |
| `architecture.png` | The overview diagram of [02 §5](../Explanation/02_System_Architecture.md) as a picture, drawn by [`Tools/showcase/make_architecture.py`](../Tools/showcase/make_architecture.py) | none (no measured value) |

**Style:** baselines grey, SpawnPacer's spawn path (SPS) blue, its pool path (SPP) orange; one measure per panel (no second y-axis); points and bars are the median across runs, error bars the [min–max] range across runs; every footnote names its batches.

## Showcase screenshots

Git holds 1920 px JPGs. The full-size PNGs (twelve stills at 3840×2160; three real-time frames at 1920×1080) are in the git-ignored `Portfolio/Screenshots/` and in the portfolio's shared drive folder. Made by [Tools/showcase/make_stills.py](../Tools/showcase/make_stills.py) ([05 S8](../Explanation/05_Line_By_Line_Code_Explanation.md)).

**Raw** (no text added). Stills 01–12 are rendered with Movie Render Queue at 3840×2160, 16 temporal samples (2026-12-21). 13–15 are frames of the real-time capture of the packaged build and are not counted as 4K stills:

| File | Shot |
|---|---|
| [01_cove_wide_web.jpg](Screenshots/Raw/01_cove_wide_web.jpg) | The whole cove from behind the beach, 20 mm f/8: both ships, the pier, a full wave of 400 actors as cargo |
| [02_high_field_web.jpg](Screenshots/Raw/02_high_field_web.jpg) | From 13 m up, 20 mm f/5.6: the cargo field, the pier and the near ship |
| [03_low_lanterns_web.jpg](Screenshots/Raw/03_low_lanterns_web.jpg) | Low among the cargo, 28 mm f/4: lanterns in front, the ship and the far cliff behind |
| [04_barrel_close_web.jpg](Screenshots/Raw/04_barrel_close_web.jpg) | One barrel 3.2 m from the lens, 50 mm f/2.8, the ships out of focus |
| [05_from_the_water_web.jpg](Screenshots/Raw/05_from_the_water_web.jpg) | From the water under the pier towards the beach and the back cliff, 28 mm f/5.6 |
| [06_ship_web.jpg](Screenshots/Raw/06_ship_web.jpg) | The near ship over the pier's end, 40 mm f/4 |
| [07_top_down_web.jpg](Screenshots/Raw/07_top_down_web.jpg) | Straight down from 90 m, 20 mm: the first 150 places of a wave, the fan round the pier's foot |
| [08_cliff_side_web.jpg](Screenshots/Raw/08_cliff_side_web.jpg) | From the side cliff along the beach, 22 mm f/5.6 |
| [09_wave_front_high_web.jpg](Screenshots/Raw/09_wave_front_high_web.jpg) | From above the water back to the beach, 24 mm f/5.6: the first 150 places |
| [10_wave_front_low_web.jpg](Screenshots/Raw/10_wave_front_low_web.jpg) | Low at the edge of the wave front, 28 mm f/4: a lantern on a crate, the pier behind |
| [11_empty_cove_web.jpg](Screenshots/Raw/11_empty_cove_web.jpg) | The camera of still 01 before any wave: the empty beach |
| [12_ships_at_anchor_web.jpg](Screenshots/Raw/12_ships_at_anchor_web.jpg) | The near ship from beside the pier, 35 mm f/5.6, no cargo |
| [13_debug_burst_web.jpg](Screenshots/Raw/13_debug_burst_web.jpg) | Real-time frame, pacing off, just after a wave: the engine's frame-time graph with the spike of the frame that spawned 400 actors. 1920×1080 |
| [14_debug_paced_web.jpg](Screenshots/Raw/14_debug_paced_web.jpg) | Real-time frame, SpawnPacer at 2 ms, a wave half in: the `sp.Debug` line shows the jobs and the pending count, the graph stays flat. Same take |
| [15_debug_pooled_web.jpg](Screenshots/Raw/15_debug_pooled_web.jpg) | Real-time frame, pool path, a wave coming back. Same take |

**Annotated** (Inter captions; values copied from the bench batches). 01–05 and 08 are drawn by `Tools/annotate.py` from [Tools/showcase/annotations.json](../Tools/showcase/annotations.json); 06, 07 and 09 by `make_stills.py`:

| File | Caption | Numbers |
|---|---|---|
| [01_cove_annotated_web.jpg](Screenshots/Annotated/01_cove_annotated_web.jpg) | A wave arrives. The frame time stays flat. | 0 frames over 33.3 ms with SpawnPacer, 18 with a plain burst (6 runs, main batch) |
| [02_worst_frame_annotated_web.jpg](Screenshots/Annotated/02_worst_frame_annotated_web.jpg) | From an 81 ms hitch to a 7 ms frame. | 80.94 ms plain burst, 7.13 ms SpawnPacer at 2 ms (500-actor wave, median of 6); the body says simpler pacing reaches a similar worst frame |
| [03_budget_annotated_web.jpg](Screenshots/Annotated/03_budget_annotated_web.jpg) | It keeps the budget it is given. | 99.83 % of spawn frames within 1.1 × budget; 63 % for the time-cap baseline |
| [04_pool_annotated_web.jpg](Screenshots/Annotated/04_pool_annotated_web.jpg) | Leave, park, come back clean. | 5.5 frames for a 500-actor wave from the pool; 7–8 KB per parked actor (34–37 KB live); 10,000 cycles, 0 leaks, 6 defect kinds caught |
| [05_staged_annotated_web.jpg](Screenshots/Annotated/05_staged_annotated_web.jpg) | A heavy actor arrives one part at a time. | none |
| [06_debug_burst_annotated_web.jpg](Screenshots/Annotated/06_debug_burst_annotated_web.jpg) | One frame takes the whole wave. (real-time frame 13) | None added. The numbers in the picture are the game's own on-screen timings: illustrative, not bench results |
| [07_debug_paced_annotated_web.jpg](Screenshots/Annotated/07_debug_paced_annotated_web.jpg) | The same wave, a few actors per frame. (real-time frame 14) | None added, as 06 |
| [08_honest_annotated_web.jpg](Screenshots/Annotated/08_honest_annotated_web.jpg) | 6 of 7 targets met. One missed. | SC2 missed; 56 frames of latency on the spawn path |
| [09_before_after_web.jpg](Screenshots/Annotated/09_before_after_web.jpg) | Before/after card: a pacing-off frame beside a SpawnPacer frame of the same take, each with the engine's frame-time graph cut out below it (1440×1080) | None added. On-screen timings are illustrative |

## Videos (not in git)

In the git-ignored `Portfolio/Video/` and the portfolio's shared drive folder. Made by [Tools/showcase/make_videos.py](../Tools/showcase/make_videos.py) ([05 S9](../Explanation/05_Line_By_Line_Code_Explanation.md)); how the real-time part was recorded and checked is in [08, "Showcase media"](../Explanation/08_Debugging_And_Profiling.md).

| File | Format | Contents |
|---|---|---|
| `SpawnPacer_Cinematic_4K.mp4` | 3840×2160, 30 fps, 63.2 s (1,896 frames), H.264 High, yuv420p, AAC 48 kHz, 176.8 MB | Title card (Krish Gangani) → the empty cove → a wave arriving, seen from above and from the sand (the arrival is slowed for the camera with a 0.25 ms budget and captioned as such) → a glide through the cargo → two clips of the real-time run (pacing off, then SpawnPacer at 2 ms; taken from the gameplay capture, scaled up from 1920×1080 and captioned as such) → the pier, a close-up, the pool shot (a wave leaves, parks and comes back) and a wide closing shot → end card with the bench numbers and the credits. 0.8 s cross-fades; CC0 wave ambience and a quiet CC0 music bed |
| `SpawnPacer_Gameplay_1080p60.mp4` | 1920×1080, 60 fps, 60.0 s (3,600 frames), H.264 High, yuv420p, AAC 48 kHz, 92.6 MB | One real-time take of the packaged Showcase build with `stat unitgraph` (raw timings), `stat unit` and the `sp.Debug` lines. The same wave of 400 actors enters eight times: twice with pacing off (2.4 s, 9.75 s), three times paced at 2 ms (17.2 s, 24.6 s, 32.1 s), three times from the pool (39.5 s, 46.8 s, 54.3 s). The label follows the times logged by the game; a box marks `stat unit`'s "Frame:" line. Ambience only. On-screen timings are illustrative |

**The cinematic, part by part** (`CUT` in `make_videos.py`; 72 s of parts, 11 cross-fades of 0.8 s). Every shot is a Movie Render Queue render at 3840×2160 and 30 fps; the temporal sample count was chosen per shot by looking at 4K frames at 100 % (05 S6):

| Part | Seconds used | Source |
|---|---|---|
| Title card | 4.0 | Inter, drawn by `make_videos.py cards` |
| S1 empty cove | 6.5 | 24 mm f/5.6, 4 samples |
| S2 arrival from above | 8.0 | 24 mm f/5.6, 4 samples, paced wave at 0.25 ms, captioned |
| S3 arrival from the sand | 6.0 | 28 mm f/4, 4 samples, paced wave at 0.25 ms |
| S4 glide through the cargo | 6.5 | 35 mm f/2.8, **8 samples** (2 showed doubled motion-blur edges on the near cargo) |
| Real time, pacing off | 5.0 | `gameplay_60.mkv`, from 1.6 s before a pacing-off wave, scaled to 2160, captioned |
| Real time, SpawnPacer | 6.0 | `gameplay_60.mkv`, from 1.0 s before a paced wave, scaled to 2160, captioned |
| S5 pier | 6.0 | 28 mm f/5.6, 2 samples |
| S6 barrel close-up | 4.0 | 50 mm f/2, 2 samples; the shot's last 2 s are left out (the camera slides past the barrel it focuses on) |
| S7 pool shot | 8.0 | 20 mm f/5.6, 2 samples, pooled waves, captioned |
| S8 crane over the cargo | 6.0 | 20 mm f/8, 4 samples |
| End card | 6.0 | Bench numbers, CC0 credits, Krish Gangani |

**Smoothness of the gameplay recording** (measured by `make_videos.py gameplay` with [Tools/showcase/measure_repeats.py](../Tools/showcase/measure_repeats.py), 2026-12-21; a frame is a repeat when it differs from the one before by less than 0.1 at 480×270 greyscale):

| Part | Frames | Repeated | Longest run |
|---|---|---|---|
| **SpawnPacer** (paced and pooled, 16.2 s to 59 s) | 2,566 | **0 (0.0 %)** | 0 |
| Pacing off (1 s to 16.2 s), labelled on screen | 913 | 10 (1.1 %) | 5 |

The limit (under 2 %, no run of 3 or more) applies to the SpawnPacer part. The pacing-off part's 10 repeats are its two bursts: each long frame stayed on screen for 97 ms and is kept at that length (6 output frames) instead of being retimed away. The video runs 1 % faster than real time (08).

## Upload kit (not in git)

In `Portfolio/Fiverr/` and the shared drive folder. Built and checked by [Tools/fiverr_kit.py](../Tools/fiverr_kit.py) from [Tools/showcase/fiverr_kit.json](../Tools/showcase/fiverr_kit.json) ([05 S11](../Explanation/05_Line_By_Line_Code_Explanation.md)). `fiverr_kit.py check` prints `KIT OK`.

| File | What it is |
|---|---|
| `01_cover_1024x768.png` | The cover: a 4:3 part of still 01, darkened towards the bottom for the text, with the project name, one line and three bench numbers (80.94 → 7.13 ms worst frame of a 500-actor wave; 18 → 0 frames over 33.3 ms; 99.83 % of spawn frames in budget) |
| `02_cargo_1024x768.png` | Still 03: lanterns and cargo, the ship behind |
| `03_before_after_1024x768.png` | The before/after card (annotated 09) |
| `04_cove_1024x768.png` | Still 04: the barrel close-up |
| `SpawnPacer_Fiverr.mp4` | The cinematic at 1920×1080, 30 fps, 63.2 s, two-pass H.264, 47.7 MB |
| `SpawnPacer_Project_Explained.pdf` | 9 pages in plain English: problem, investigation, solution and architecture, tests, measured results with their limits, the Showcase. Built from `Project_Explained.md` in the same folder |
| `Fiverr_Portfolio.txt` | Listing title (46 characters) and description (1,198 characters) |
