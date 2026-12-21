# 00 · Project Overview: SpawnPacer

> *"This was the problem. This was my investigation. This was my solution. These were my technical decisions. This was how I measured the results."*

**Status (2026-12-21):** complete. Phases 1–9 are done, Phase 10's documents, charts and results are written, and the recorded demonstration (Stage B: Showcase scene, stills, two videos) was produced on 2026-12-21. 6 of 7 success criteria are met; SC2 (a worst frame separated from the paced baselines, and a p99 bound) is not, with its root cause in `09`. Results: [README](../README.md#benchmark-results), evidence: [09](09_Testing_And_Benchmarks.md#mega-polish-finish-stage-a-2026-12-18).

---

## A. Identity

| | |
|---|---|
| **Name** | SpawnPacer: hitch-free content entry |
| **Technical category** | Frame-time consistency: actor lifecycle, spawn and despawn cost, pooling |
| **Main objective** | Let a 500-actor wave enter (and leave) the world with **no frame over 33.3 ms**, by running each spawn stage only when its **predicted** cost fits a per-frame millisecond budget, and let pooled actors be reused with a reset that is **checked**, not assumed |
| **Difficulty** | ★★★½☆ Advanced |
| **Core UE technologies** | `UWorld::SpawnActor` with `FActorSpawnParameters` (`bDeferConstruction`, `CustomPreSpawnInitialization`), `AActor::FinishSpawning`, component registration (`bAutoRegister`, `RegisterComponent`), the actor lifecycle (`PostSpawnInitialize` → `BeginPlay` → `EndPlay`), `UTickableWorldSubsystem`, `UINTERFACE`, `UDeveloperSettings`, reflection (`FProperty`), timers and latent actions, the CSV profiler, Unreal Insights, LLM |
| **Relation to existing work** | Time-sliced spawning and actor pooling already exist: in the engine's own Mass spawner (Experimental), in SpawnBudget and in PoolManager. They pace by **count** or by **time checked between items**, and leave pool reset to an interface nobody checks. SpawnPacer adds predicted-cost admission, staged spawns at the engine's two public seams, and a reset verifier with a seeded-defect test. Details: `01` §3, `01b` §5 |

## B–D. Problem, solution, architecture

- Problem, root-cause hypotheses, success criteria and the measurement plan: **[01_Problem_Analysis.md](01_Problem_Analysis.md)**
- What the engine actually does, and what that changed: **[01b_Research_Findings.md](01b_Research_Findings.md)**
- Solution and architecture (final v1.0): **[02_System_Architecture.md](02_System_Architecture.md)**
- Build steps, baselines first: **[03_Implementation_Roadmap.md](03_Implementation_Roadmap.md)**

## E. Technical demonstration

**What the viewer sees**
- A fixed camera over an arena. Every 12 seconds a wave of 500 actors appears: drones, crates, grunts and five bosses.
- An on-screen frame-time graph with two lines drawn on it: 16.7 ms (60 fps) and 33.3 ms (a visible hitch).
- A text overlay with the active configuration and the wave's completion time.

*The before/after pictures below were written in Phase 1 as predictions (01 §4). What Phase 8 measured (09, Stage A): B0 spikes to about 81 ms on every wave as predicted; B1 and B2 stayed under 33.3 ms (their overruns are of the budget, not hitches); B3's one-frame activation peaked at about 15 ms, not a hitch; SPS and SPP stayed under 33.3 ms in every run, with spawn work under the budget line in 99.8% and 100% of frames; SPP's GC frames were lighter, as predicted; and the soak printed 0 leaks on clean classes with every seeded leak caught, after it first caught a real placement bug.*

**Before** (B0 plain `SpawnActor`, then B1–B3)
- B0: the whole wave appears in one frame, and the graph shows a single tall spike far above 33.3 ms. The despawn and the garbage collection after it spike again.
- B1 (N per frame) and B2 (time cap checked between spawns): the wave arrives over several frames, but frames where heavy grunts or a boss land poke above the budget, and with B1 sometimes above 33.3 ms.
- B3 (simple pool): no construction cost, but re-activating 500 actors at once is still one heavy frame.

**After** (SPS and SPP)
- The wave fills in over tens of frames. The goal is a graph that stays below 33.3 ms, with spawn work per frame under the budget line (SC1, SC3: targets, not results).
- A boss appears in pieces over a few frames (its components are registered one per job) before it starts moving.
- SPP: the pool is filled during warm-up, so no actor is constructed or destroyed during any wave, and the garbage-collection frame should get much smaller (H5, to be measured).
- A soak run prints the reset verifier's result: 10,000 reuse cycles with 0 leaks on the clean classes, and every seeded leak caught.

**Recorded material:**
- a side-by-side video of B0 and SPS on the same wave;
- frame-time charts of every configuration over the three waves;
- a per-stage cost chart per class (construct, register, finish);
- the latency-versus-hitch trade-off chart;
- the soak report.

**What was recorded in the end (Stage B, 2026-12-21).** The plan above was written in Phase 1 for the bench arena. The recorded demonstration uses a dressed Showcase scene instead ("Smugglers' Cove": the bench's own actor classes with cargo props, 05 Part N and Part S), because a grey arena with cubes shows the numbers but not the work:
- **One real-time take, not a side-by-side:** the same wave of 400 actors enters with pacing off, then paced, then from the pool, with the engine's frame-time graph and the `sp.Debug` line on screen (`SpawnPacer_Gameplay_1080p60.mp4`). The "before" is the subsystem with `sp.Enabled 0` (pass-through, measured at 1.00 × B0's work, README SC7), so one code path dresses the actors in all three modes. A side-by-side of two windows would have halved the picture and doubled the load on one GPU.
- A 4K cinematic of the scene with two clips of that take, 12 stills at 3840×2160, annotated stills with bench numbers, and a before/after card.
- The **charts** are the three in `Media/`, drawn from the bench batches: the main matrix (worst frame, budget overruns and latency per configuration, which is the latency-versus-hitch trade-off), the budget sweep and the wave-size scaling. A per-stage cost chart was not drawn. The soak summaries are in `Benchmarks/Summaries/`.
- The media measures nothing. How it was made and checked: 08 "Showcase media"; every file: `Media/README.md`.

## G. Portfolio presentation (produced in Phase 10)

1. Problem statement, one paragraph (from `01` §1).
2. The investigation: the spawn path read line by line, what a plugin can and cannot split (`01b` §0), and what the baseline captures showed for H1–H7.
3. The architecture diagram (`02` §5) and the per-frame flow (`02` §6).
4. Key decisions and rejected alternatives: prediction instead of check-after, head-of-line order, staged spawning opt-in per class, reflection snapshot instead of hand-written reset checks, no async physics.
5. Before/after benchmarks against **all four** baselines, with the full environment and method.
6. What didn't work or didn't improve, stated plainly.
7. Video, source repository and the complete `Explanation/` folder.

## H. Industry relevance

**Skills demonstrated:**
- engine-level understanding of the actor lifecycle: what `SpawnActor`, `SpawnActorDeferred`, `FinishSpawning` and component registration actually do, read from the 5.8.4 source;
- frame-time thinking: budgets, tail latency (p99, max), hitch counts, and the latency trade-off;
- online cost estimation (mean plus deviation, as TCP estimates its round-trip time);
- object lifetime safety: half-spawned actors, actors destroyed behind the pool's back, re-entrant spawns from BeginPlay;
- testing a test: a reset verifier is only trusted after it catches seeded defects;
- honest benchmarking against the engine's and the community's existing solutions.

**Studios and roles that ask for this:**
- CDPR's Expert Gameplay Programmer (AI): "spawning and systemic open world", "monitoring performance and memory";
- Riot's Engine Performance role: profiling with Unreal Insights;
- Epic's own hitch-hunting talk lists spawning among the top causes, and Epic staff said studios build their own time-sliced spawners.

Sources: [research/01](Research/01_job_market.md) (C4, R1), [research/02](Research/02_technical_challenges.md) [T1-A, T1-D].

**Interview questions it prepares you for:**
- "What actually happens, step by step, when you call `SpawnActor`? Which part is expensive?"
- "What does `SpawnActorDeferred` defer, and what doesn't it?"
- "You need 500 enemies in an ambush without a hitch. What do you do, and what does it cost you?"
- "Why is 'stop when the time is up' not a budget? How do you never start work that won't fit?"
- "How do you predict the cost of something you've only measured a few times?"
- "Your pooled enemies sometimes come back with zero health. How do you find every bug of that kind, not just this one?"
- "What can't be reset by reflection, and how do you handle it?"
- "Why not spawn on another thread?"
- "How do you prove your spawner removed hitches, rather than moved them somewhere you didn't measure?"
