# P02 · SpawnPacer: hitch-free content entry

**Author:** Krish Gangani · [github.com/KrishGangani](https://github.com/KrishGangani)

**Domain:** Frame-time consistency · actor lifecycle · **Difficulty:** ★★★½☆ · **Engine:** UE 5.8.4

> **Status: complete (engineering: Stage A; recorded demonstration: Stage B, both finished 2026-12-21).** All 10 phases are done.
> - **Built and tested:** cost model, admission scheduler, staged spawning (Whole, Deferred, PerComponent), pool with its reset contract, reset verifier, seeded-defect soak, settings, console variables and a Blueprint API. **40 automation tests** pass; editor and game builds have 0 errors and 0 warnings; the packaged build cooks and runs clean.
> - **Measured:** both paths (spawn SPS, pool SPP) against four baselines, a budget sweep, a K sweep, an overhead batch, an uncapped real-time run, LLM memory, wave sizes from 100 to 5,000, a 150-wave stability run (30 minutes of simulated time) and an Insights drill-down.
> - **Result:** 6 of 7 success criteria met. **SC2 is not met** (the worst frame isn't separated from the paced baselines beyond run-to-run noise, and the p99 bound is missed by 0.2–0.3 ms); the root cause is stated below and in [09](Explanation/09_Testing_And_Benchmarks.md).

| Phase | 1 Problem | 2 Research | 3 Architecture | 4 Foundation | 5 Implementation | 6 Explanation | 7 Testing | 8 Profiling | 9 Review | 10 Portfolio |
|---|---|---|---|---|---|---|---|---|---|---|
| State | ✓ | ✓ | ✓ final | ✓ | ✓ S1–S9 | ✓ | ✓ 40 tests, soak, edge cases, stability, scale | ✓ full campaign | ✓ written review, 1 fix, weaknesses stated | ✓ docs, charts, results, recorded demonstration |

---

## Problem statement

Spawning a wave of enemies, projectiles or props does all its work in the frame that asks for it: constructing every actor, registering every component (render and physics state), running construction scripts and `BeginPlay`. 500 actors in one frame is a visible hitch. Epic's "Great Hitch Hunt" talk lists spawning among the top causes. Details: [Explanation/01_Problem_Analysis.md](Explanation/01_Problem_Analysis.md).

## What already exists (and why this project is narrower than it first looked)

Phase 2 read the engine and the community tools at source level ([Explanation/01b_Research_Findings.md](Explanation/01b_Research_Findings.md)):
- **Time-sliced spawning and actor pooling are not new.** The engine's own Mass actor spawner has both (Experimental, Mass-only). SpawnBudget (UE 5.8) and PoolManager (UE 5.7) have them for general actors.
- They pace by **count**, or by **time checked between spawns**, so one heavy actor still overruns. SpawnBudget's own manual says so.
- Every pool leaves the reset of a reused actor to an interface that **nobody checks**.
- The engine can already *measure* spawn cost per class (`spawnactortimer`, a CSV stat, Insights scopes), but nothing uses that measurement to *decide*.
- A plugin can split one actor's spawn **only at two engine seams**: the deferred-spawn seam, and per native component (held back with the public `bAutoRegister` flag and registered before `FinishSpawning`). Construction, one component's registration and `FinishSpawning` are indivisible without engine changes. Spawning can't leave the game thread, and asynchronous physics-state creation applies only to level streaming.

**What the baseline measurements showed (S3, 09):** at this workload, *any* pacing already removes the >33.3 ms hitches: the count cap, the time cap and even a simple pool have none. The time cap (the Mass / SpawnBudget model) still exceeds 1.1 × its own 2 ms budget in 37% of its spawn frames, and the count cap in 74%. That budget adherence, not hitch removal, is where SpawnPacer has to show a difference.

**The gap it targets (medium):** a job is started only if its **predicted** per-class, per-stage cost fits the frame's budget; spawns are split at the engine's seams where that helps; and a pooled actor's reset is **verified** against its own fresh state, with seeded defects proving the check works. None of the reviewed solutions does these, and none publishes controlled measurements. This is a statement about what was reviewed, not a claim that nobody has done it.

## Engineering approach

Every request (spawn, pool acquire, pool release, destroy) becomes a short sequence of indivisible **jobs**. Each frame a scheduler asks a cost model what the next job will cost: a smoothed mean plus twice a smoothed deviation, per class and stage, updated the way TCP estimates round-trip times (RFC 6298). It starts the job only if it fits the remaining millisecond budget. Requests keep their order, so actors begin play in request order, and a batch reports when it is complete. Pooled actors are parked with an enforced engine-level reset (ticks, timers, latent actions, collision, visibility) plus a game-level interface, and a verifier compares every reused actor with a snapshot of its own fresh state. Details: [Explanation/02_System_Architecture.md](Explanation/02_System_Architecture.md).

## Success criteria (targets, defined before implementation)

Scripted 500-actor waves (mixed classes, three waves per run), fixed step at 60 fps, packaged Development build, P-core-pinned runs, compared against four baselines: **B0** plain `SpawnActor`, **B1** the deferred-spawn pattern with a per-frame count cap, **B2** a time cap checked between spawns (the Mass/SpawnBudget model) at the same budget, **B3** a simple pool.

| # | Criterion | Target |
|---|---|---|
| SC1 | Frames over 33.3 ms during wave spawn and despawn windows | Baselines reported; SpawnPacer **0 in every run** |
| SC2 | p99 and max frame time during waves | Max < 33.3 ms and below every baseline's; p99 ≤ pre-wave median + budget + 1 ms |
| SC3 | Budget adherence | Spawn work ≤ 1.1 × budget in ≥ 99% of frames (forced over-budget jobs counted separately) |
| SC4 | Wave-completion latency (the trade-off) | Reported for all configurations; budget utilisation ≥ 0.75 |
| SC5 | State leaks across **10,000** pooled reuse cycles | **0** on correctly-reset classes; 100% of 6 seeded defect kinds detected |
| SC6 | Pool memory | MB and KB per actor for 500 parked vs 500 live (LLM); parked ≤ live + 5% |
| SC7 | Overhead | ≤ 5% over B0 with pacing switched off; ≤ 2 µs bookkeeping per job |

The full definitions, windows and protocol: [01_Problem_Analysis.md §6–7](Explanation/01_Problem_Analysis.md).

## Architecture diagram

Final (v1.0): [Explanation/02_System_Architecture.md](Explanation/02_System_Architecture.md) §5 (modules and classes), §6 (per-frame flow and the request state machine).

![SpawnPacer architecture: game code, subsystem, scheduler, cost model, pool, settings](Media/architecture.png)

## Before / after comparison

One fixed workload: a 500-actor wave (drones, crates, grunts, a few 24-part bosses), 3 waves per run, packaged Development build, fixed step at 60 fps, budget 2 ms. SpawnPacer's spawn path (**SPS**) and pool path (**SPP**) against the plain `SpawnActor` burst (B0), the deferred pattern with a count cap (B1), the time cap checked between items (B2, the Mass and SpawnBudget model) and a simple pool (B3). Batch `2026-12-18_073503_main`, 6 interleaved runs each; median [min–max] across runs.

| | B0 burst | B1 count cap | B2 time cap | B3 simple pool | **SPS** | **SPP** |
|---|---|---|---|---|---|---|
| Wave-window max frame time (ms) | 80.94 [76.57–93.64] | 8.24 [7.19–10.21] | 7.17 [6.95–8.62] | 14.56 [14.10–15.30] | **7.13 [6.64–7.97]** | **7.95 [7.12–8.69]** |
| Frames over 33.3 ms (6 runs) | 18 | 0 | 0 | 0 | **0** | **0** |
| Spawn frames over 1.1 × the 2 ms budget | all | 69% | 37% | all | **0.17%** (2 of 1,182) | **0%** (0 of 230) |
| Wave latency (frames at 60 fps) | 0 | 35 | 41 | 0 | 56 | **5.5** |
| Spawn work per wave (ms) | 72 | 90 | 91 | 8 | 100 | 11 |

![Main matrix: max frame time, budget overruns and latency per configuration](Media/main_matrix.png)

![Budget sweep: B2, SPS and SPP at 1, 2 and 4 ms](Media/budget_sweep.png)

![Wave-size scaling from 100 to 5,000 actors](Media/wave_size_scaling.png)

## Benchmark results

Against the success criteria (targets fixed in [01 §6.4](Explanation/01_Problem_Analysis.md) before the code; full evidence in [09](Explanation/09_Testing_And_Benchmarks.md#mega-polish-finish-stage-a-2026-12-18)):

| # | Result | Key numbers |
|---|---|---|
| SC1 | ✅ Met | 0 frames over 33.3 ms in every SPS and SPP run, fixed step (6 + 6) and uncapped real time (4 + 4). B1–B3 also have 0 at this workload |
| SC2 | ❌ **Not met** | Worst frame 7.13 ms (SPS) is the lowest median, but its run range overlaps B1's and B2's. p99 6.29 ms against a bound of 6.10 (SPP 6.48 against 6.19): the wave window also holds 500 newly live actors, and B0, with no spawn work in those frames, already has a p99 of 6.34 |
| SC3 | ✅ Met | 99.83% (SPS) and 100% (SPP) of SpawnPacer frames within 1.1 × budget, 0 forced. Also at 1 and 4 ms and in real time. B2: 63%, B1: 31% |
| SC4 | ✅ Met at 2 ms | Utilisation 0.89 (SPS), 0.90 (SPP). Latency is the price on the spawn path: 56 frames against B2's 41. At 1 ms SPS's utilisation is 0.74 |
| SC5 | ✅ Met | 10,000 verified reuse cycles per run: 0 leaks on clean classes, each of 6 seeded defect kinds caught in 1,990 of 1,990 cycles, the use timer fired 0 times. Its first run caught a real placement bug (below) |
| SC6 | ✅ Met | 500 parked actors ≈ 3.4–3.8 MB (7–8 KB each) against 16.4–18.3 MB live (34–37 KB each), LLM |
| SC7 | ✅ Met | With pacing effectively off (1,000 ms budget) SPS did 1.00 × B0's spawn work; 0.41 µs of bookkeeping per job |

**Honest reading:**
- At this workload *every* paced baseline already removes the >33.3 ms hitches. SpawnPacer's measurable difference is **budget adherence**: it keeps spawn work under its budget where the time cap overruns in 37% of its spawn frames.
- It does **not** produce a worst frame lower than the time cap's by more than run-to-run noise.
- The **pool path** is the strongest result: a 500-actor wave in 5.5 frames under the budget, lighter GC frames, a reset that is verified, and a parked actor that costs about a fifth of a live one.
- The spawn path pays in latency (about 0.9 s per wave at 2 ms; 23 frames at 4 ms). Most of that is the work itself (100 ms per wave ÷ 2 ms), not the scheduler: at an unlimited budget SpawnPacer costs the same as B0.
- **Found by measurement:** the first clean soak reported every reused actor at the wrong scale: the pool placed reused actors without the class's root transform, unlike a fresh spawn. Fixed in SpawnPacer and in the B3 baseline, with a test.
- The deviation multiplier K turned out not to matter at this workload (K = 0 to 4 all meet SC3); the default was kept rather than tuned to the benchmark ([11](Explanation/11_Optimization_Decisions.md)).

**Scale (100 to 5,000 actors per wave):** B0's hitch grows with the wave (19 → 81 → 346 → 763 ms). SpawnPacer keeps 99.5–100% of its frames within 1.1 × budget at every size and has no frame over 33.3 ms up to 5,000 actors, as does the time cap; at 5,000 the frames carry about 20 ms of live actors, so the margin is the live actors' cost, not spawning. Latency grows with the work: 533 frames for 5,000 actors on the spawn path, 50 on the pool path.

**Stability (150 waves per run, 30 minutes of simulated time, 2 runs per path; batch `2026-12-21_055754_stability`):** 0 frames over 33.3 ms in 600 waves, and 99.4% (SPS) and 99.1% (SPP) of SpawnPacer's frames within 1.1 × budget with none forced, a smaller margin than in the 3-wave batches. Nothing drifts after the first 50 waves. During those, the machine itself slowed (the idle frame went from 3.2 to 3.9 ms in a run that renders uncapped for 8 minutes), and the spawn path's latency followed it from 53 to 62 frames: a time budget holds fewer jobs on a slower machine. One wave took 118 frames when its work briefly cost twice as much; the budget held.

**Where the extra work of pacing goes (traced runs, a breakdown and not a result):** with identical call counts, the engine's own construction, registration and physics-state scopes cost 33–48% more when a wave is spread over frames than in one burst, and the same for the time cap as for SpawnPacer (within 4%). The pool avoids that work: 5 destroys per run instead of 1,505.

Raw data and protocol: [Benchmarks/](Benchmarks/README.md).

## Recorded demonstration

Two videos and 24 images of a **Showcase** scene (below): a 4K cinematic, a 1080p60 real-time recording, 12 stills at 3840×2160, 3 real-time frames and 9 annotated images. The real-time recording is one take of the packaged build with the engine's frame-time graph on screen: the same wave of 400 actors enters with pacing off (one spike per wave), then paced at 2 ms, then from the pool. Its SpawnPacer part has **0 repeated frames of 2,566**; the pacing-off part's two hitches are kept at their real length and labelled (measured, [Media/README.md](Media/README.md); method in [08](Explanation/08_Debugging_And_Profiling.md)).

The charts above are drawn from the benchmark data by [Tools/make_charts.py](Tools/make_charts.py).

## Showcase

![A full wave of 400 benchmark actors, dressed as cargo, in the Showcase scene](Media/Screenshots/Annotated/02_worst_frame_annotated_web.jpg)

![Before and after: the engine's frame-time graph with pacing off and with SpawnPacer, two frames of the real-time recording](Media/Screenshots/Annotated/09_before_after_web.jpg)

![The paced wave in real time, with the sp.Debug line and the frame-time graph](Media/Screenshots/Annotated/07_debug_paced_annotated_web.jpg)

![Lanterns and cargo on the beach, the ship behind](Media/Screenshots/Raw/03_low_lanterns_web.jpg)

- **What it is:** "Smugglers' Cove", a beach between two cliffs at sunset with two ships and a pier. Every stack of cargo is one of the bench's own actors (`ASPCrate`, `ASPGrunt`, `ASPBoss`, unchanged, with their brain, timers and `BeginPlay` work), brought in through `USpawnPacerSubsystem` and dressed with props. Placed by `ASPShowcaseDirector` ([05 Part N](Explanation/05_Line_By_Line_Code_Explanation.md)); the scene, cameras and renders are built by scripts in [Tools/showcase/](Tools/showcase/) ([05 Part S](Explanation/05_Line_By_Line_Code_Explanation.md)).
- **Media only.** Every number in a caption comes from the bench batches in *Benchmark results*, not from this scene. The on-screen timings of the real-time recording are illustrative: Lumen, 400 new shadow casters per wave, a screen recorder and a 60 fps cap run beside the game, and a wave is 400 actors, not the bench's 500.
- **The "before" is real.** With pacing off the whole wave spawns in one frame, and that frame is long (about 76 ms in the take). The recording keeps those frames at their real length instead of smoothing them away; the label on screen says so. In the camera moves of the cinematic the arrival is slowed for the camera (a 0.25 ms budget) and captioned as such.
- **SC2 is still not met.** The media shows the hitch a plain burst causes and that pacing removes it. It does not show SpawnPacer beating the simpler pacing methods on the worst frame, because it doesn't (see *Before / after comparison*).
- **Art:** CC0 only (Poly Haven models, sky and sand; audio from OpenGameArt), listed with links in [CREDITS.md](CREDITS.md). The art is downloaded by `Tools/fetch_assets.py` and not stored in git.
- **Files:** git holds the 1920 px JPGs ([Media/README.md](Media/README.md) lists every shot). The full-size PNGs, both videos, `SpawnPacer_Cinematic_4K.mp4` (3840×2160, 30 fps, 63.2 s) and `SpawnPacer_Gameplay_1080p60.mp4` (1920×1080, 60 fps, 60 s), and the upload kit (`Fiverr/`: four 1024×768 images, a 47.7 MB video, a 9-page PDF that explains the project, the listing text) are in the git-ignored `Portfolio/` folder and in the portfolio's shared drive folder.

## Main risk

Splitting one actor's spawn is possible only at the two engine seams, so an actor whose single indivisible stage exceeds the budget still overruns (counted, never hidden). The latency a paced wave adds is the price, and it is reported.

## Source code

The UE project is in [SpawnPacer/](SpawnPacer/) (UE 5.8.4, C++):
- the reusable system is the plugin `SpawnPacerCore`;
- the demo actors, the benchmark harness and the Showcase director (media only) are in the game module `SpawnPacer`.

Build and run scripts are in [Tools/](Tools/). Every Unreal job on the development machine goes through a shared job queue, so builds never disturb a benchmark.

## Documentation

| File | Contents |
|---|---|
| [00_Project_Overview](Explanation/00_Project_Overview.md) | Identity, demonstration, presentation, industry relevance |
| [01_Problem_Analysis](Explanation/01_Problem_Analysis.md) | Problem, existing work, root-cause hypotheses, workload, configurations, success criteria, measurement plan |
| [01b_Research_Findings](Explanation/01b_Research_Findings.md) | Phase 2: what the UE 5.8.4 spawn path actually does, what a plugin can split, existing solutions, and what each finding changed |
| [02_System_Architecture](Explanation/02_System_Architecture.md) | Final v1.0: modules, classes, admission rule, cost model, request state machine, reset contract and verifier, safety rules, rejected alternatives |
| [03_Implementation_Roadmap](Explanation/03_Implementation_Roadmap.md) | Phase 4 steps, then S1–S9, with the baselines captured before system code |
| [04](Explanation/04_CPP_Fundamentals.md) · [05](Explanation/05_Line_By_Line_Code_Explanation.md) · [06](Explanation/06_Unreal_APIs_And_Macros.md) · [07](Explanation/07_Common_Mistakes.md) | Language fundamentals, line-by-line code (every file), APIs and macros, common mistakes. Written step by step with the code, complete for the final code |
| [09](Explanation/09_Testing_And_Benchmarks.md) | Every check and benchmark batch, the code review and the final success-criteria verdict |
| [08](Explanation/08_Debugging_And_Profiling.md) · [10](Explanation/10_Interview_Questions.md) · [11](Explanation/11_Optimization_Decisions.md) · [12](Explanation/12_Future_Scalability.md) | Debugging and profiling, interview questions, optimisation decisions (budget, K, overhead, pool), future scalability |
| [Phase2_Raw_Notes/](Explanation/Phase2_Raw_Notes/README.md) | The Phase 2 audit trail: every engine line and web page behind the findings |
| [Research/](Explanation/Research/) | The portfolio-wide research this project draws on: job market, technical challenges, existing solutions, local engine verification |

## Why studios care

Epic's hitch talk and shader-stutter blog name spawning among the causes of stutter. CDPR's Expert Gameplay Programmer (AI) posting names "spawning and systemic open world". Profiling roles such as Riot's Engine Performance ask for exactly this kind of measured frame-time work. Sources: [Research/01](Explanation/Research/01_job_market.md), [Research/02](Explanation/Research/02_technical_challenges.md).

## Folder layout

```text
P02_SpawnPacer\
├── README.md        ← this page (the project's portfolio page)
├── Explanation\     ← 00–12, 01b, Phase2_Raw_Notes\, Research\
├── Benchmarks\      ← README, Raw\ (captures; only manifests in git), Summaries\
├── Media\           ← charts drawn from the benchmark data, the architecture picture, Showcase screenshots (README there)
├── Tools\           ← build, package, smoke and test scripts; CPU pinning; benchmark, soak, report, Insights and chart scripts; showcase\ (the media pipeline)
├── CREDITS.md       ← every CC0 asset of the Showcase, with author and link
└── SpawnPacer\      ← the Unreal Engine project (SpawnPacer.uproject, Source\, Plugins\SpawnPacerCore\, Config\)
```

## License

MIT, see [LICENSE](LICENSE). Unreal Engine itself is not included and is covered by Epic Games' own license.
