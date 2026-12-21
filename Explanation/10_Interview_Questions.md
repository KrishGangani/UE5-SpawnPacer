# 10 · Interview Questions: SpawnPacer

Answers are grounded in this project's code and measurements (09).

**1. Why does spawning 500 actors hitch, and what part of it is expensive?**
A plain `SpawnActor` does construction, native component registration (render and physics state), the construction script and BeginPlay in one call (01b #1, #2, #6). The baseline wave peaked at 84 ms. In the deferred baseline, `SpawnActor`, which includes registration, was 57% of the spawn time (09 S3, H1).

**2. What can a plugin do about it without engine changes?**
Spread the work over frames and cut a spawn only at the engine's public seams: after construction and registration (`SpawnActorDeferred` + `FinishSpawning`), and per native component (`bAutoRegister` cleared in `CustomPreSpawnInitialization`, then `RegisterComponent` one per job). `FinishSpawning` itself is indivisible (01b §0).

**3. Time-sliced spawners already exist. What is different here?**
They check the clock **between** items, so the item that starts under the limit can run far over it. SpawnPacer **predicts** each job's cost per class and stage (an RFC 6298 estimator, mean + 2 × deviation) and doesn't start a job that won't fit. In the final main batch, at the same 2 ms budget, the time cap was over 1.1 × budget in 37% of its spawn frames (279 of 756); SpawnPacer's spawn path in 2 of 1,182 and its pool path in 0 of 230 (09 Stage A).

**4. What happens with a job you have never measured?**
It is "cold": predicted as the whole budget, and run only as a frame's first job. A component never measured is predicted from its family (the same actor class and stage), so a 23-part boss isn't 23 cold frames (05 G1).

**5. What if one job is bigger than the budget?**
The frame's first job always runs (progress), and it is counted as **forced** when predicted over the budget. Overruns are reported, never hidden. At 1 ms, a whole boss gave 81 forced frames; split, 8–9 (09 S6).

**6. Was the per-component split worth it?**
Not for this boss. At 2 ms the three modes were equal within noise. At 1 ms the Deferred seam already removed the forced frames, and per-component added jobs without a further gain. It would matter for an actor whose registration alone exceeds the budget (09 S6).

**7. Why is the work done in `OnWorldPostActorTick` and not in a tickable subsystem?**
Tickable objects have no guaranteed order, so a request from another tickable could wait a frame by luck. The post-actor-tick broadcast comes after every tick group and every tickable, so a request is always served in the frame it is made (02 §4.1).

**8. What does pooling have to reset that the engine doesn't?**
Timers and latent actions (the engine clears neither), component ticks (`SetActorTickEnabled` touches only the actor), collision and visibility (restored to the class defaults), and the game's own state through `ISpawnPacerPoolable`. An actor parked in a frame isn't reused in that same frame, because latent removal is applied only at the next latent update (05 H2).

**9. How do you know a pooled actor was really reset?**
`FSpawnPacerResetVerifier` snapshots every reflected property and the structure of a fresh actor, and compares after each reuse. The packaged soak ran 10,000 acquires per run: 0 leaks on the clean classes, and each of 6 seeded defect kinds caught in 1,990 of 1,990 injected cycles. Its first run found a real bug instead: reused actors lost their class's root scale, because the pool placed them with the request's transform instead of root template × request, as `PostSpawnInitialize` does (09 Stage A).

**10. What does pacing cost?**
Latency: a 500-actor wave takes 56 frames on the spawn path instead of B2's 41. Most of that is the work itself: about 100 ms of spawn work per wave ÷ 2 ms ≥ 50 frames, at a utilisation of 0.89. Spreading work over many frames also costs more in total (B0's burst 72 ms, B2 91 ms, SPS 100 ms per wave), and the overhead batch shows that isn't the scheduler: at a 1,000 ms budget SPS does the same work as B0 (ratio 1.00, 0.41 µs bookkeeping per job). The pool path takes 5.5 frames (09 Stage A).

**11. Did the deviation multiplier K = 2 matter?**
Not at this workload. A sweep of K = 0, 1, 2, 4 met the 99% adherence target at every value, and latency moved only from 55 to 60 frames, because the jobs are small and steady. I kept K = 2 because it was fixed before measuring and exists for noisy stages, and I narrowed the claim in the docs instead of tuning K to the benchmark (11 §1).

**12. Which success criterion did you miss, and why?**
SC2's p99 bound: the wave-window p99 must be ≤ the pre-wave median + budget + 1 ms. SPS's p99 was 6.29 ms against 6.10, SPP's 6.48 against 6.19. The bound took the pre-wave frame as the reference, but the wave window also holds 500 newly live actors: B0, which spawns in one frame and has no spawn work in those frames, has a p99 of 6.34. So the bound mixed the cost of pacing with the cost of the wave existing. I report it as missed, with that cause, rather than redefining it after the fact. SC2's max criterion also isn't met: SPS's worst frame (7.13 [6.64–7.97] ms) is below B2's median but the run ranges overlap (09 Stage A).

**13. When would you use the pool path rather than the spawn path?**
For anything spawned repeatedly: the pool path completed a 500-actor wave in 5.5 frames with 11 ms of work instead of 56 frames and 100 ms, and its GC frames were lighter because nothing is destroyed. The costs are memory for the parked actors (SC6) and a reset contract the game must keep, which the verifier checks.

**14. In a long run (150 waves, 30 minutes of simulated time) the latency of your waves went up. Is that a leak in your scheduler?**
I checked a frame where the scheduler does nothing. In the 150-wave runs the spawn path's latency rose from 53 to 62 frames during the first 50 waves, but the idle frame time before each wave rose too, from 3.2 to 3.9 ms, and both were flat from then on; short runs made right afterwards were at the usual level. So the machine slowed (the fixed-step run renders uncapped for 8 minutes), each job took longer, and a 2 ms budget held fewer of them. That is what a time budget is for: frame cost stays bounded and latency moves. I didn't measure the cause of the slowdown, and I say so (09 Stage A).

**15. Pacing made the total spawn work bigger. Where does that time go?**
Into the engine's own scopes, not the scheduler. A traced drill-down with identical call counts showed construction 33–36% slower, registration 36% and physics-state creation 44–48% when a wave is spread over frames instead of run back to back, and the same for the plain time cap as for SpawnPacer. The overhead batch had already shown the scheduler itself costs 0.41 µs per job. The likely reason is colder caches; the trace shows where, not why (11 §7).

**16. How do you test a Blueprint API without a Blueprint asset?**
Through the same path the Blueprint VM uses: find the `UFUNCTION` by name, check its `FUNC_BlueprintCallable` flag, fill a parameter frame with `FStructOnScope`, call `ProcessEvent`, and bind the dynamic events to a `UFUNCTION` by name with `FScriptDelegate::BindUFunction`. That proves the reflected surface works; it doesn't prove a designer's graph compiles, which needs the editor (09 Stage A).

