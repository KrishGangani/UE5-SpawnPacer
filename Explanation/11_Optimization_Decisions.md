# 11 · Optimization Decisions: SpawnPacer

**Rule:** an optimisation is made only when a measurement points at it, and every candidate is recorded, including the ones the data rejected. Every number below comes from a batch named in [09](09_Testing_And_Benchmarks.md) (Stage A, 2026-12-18), measured on the packaged Development build, pinned to the performance cores, at fixed step unless stated. Cells are the median across runs with the [min–max] range.

---

## 1. The deviation multiplier K (prediction = mean + K × deviation)

**Question:** K = 2 was chosen in Phase 3 (02 §7) to leave headroom for noisy stages. Does it buy budget adherence, and what does it cost in latency?

**Measured:** batch `2026-12-18_075722_ksweep`, SPS at 2 ms, 4 runs each.

| K | Spawn frames within 1.1 × budget | Utilisation | Wave latency, frames |
|---|---|---|---|
| 0 | 758 of 759 (99.87%) | 0.94 [0.93–0.95] | 55 [53–57] |
| 1 | 774 of 777 (99.61%) | 0.92 [0.90–0.94] | 56 [53–59] |
| **2 (default)** | 787 of 791 (99.49%) | 0.90 [0.89–0.90] | 57 [55–58] |
| 4 | 855 of 855 (100%) | 0.83 [0.82–0.84] | 60 [57–64] |

**What it shows:**
- **At this workload K barely matters.** All four meet SC3's 99% (the 1–4 overruns per batch are within run-to-run noise), and latency moves by 5 frames from K = 0 to K = 4.
- The reason is the jobs themselves: most are small and steady (a drone or crate spawn, one component's registration), so their deviation is small next to the 2 ms budget, and K × deviation rarely changes whether the next job fits.
- **Latency is set by the work, not by K:** about 101 ms of spawn work per wave ÷ 2 ms = at least 51 frames, before any headroom. The measured 55–60 is that minimum divided by the utilisation.

**Decision: K stays 2, and the claim is narrowed.** The data doesn't show K = 2 beating K = 0 here, so the docs no longer say it does. K = 2 is kept because it was fixed before the measurements and because its purpose is the noisy case this workload doesn't have (cold starts, a machine-wide slowdown like S6's round 6); changing it after seeing the result would be tuning to the benchmark. A game with noisier stages should run the same sweep (`run_bench.py --configs SPSK0,SPSK1,SPS,SPSK4`).

## 2. The budget (1, 2, 4 ms)

**Measured:** batch `2026-12-18_074614_budget` (6 runs each) and the 2 ms row from `2026-12-18_073503_main`.

| Budget | Config | Spawn frames over 1.1 × budget | Utilisation | Wave latency, frames | Spawn work per wave, ms |
|---|---|---|---|---|---|
| 1 ms | B2 | 972 of ~1614 (60%) | n/a | 88 [85–89] | 106.7 |
| 1 ms | SPS | 25 of 3246 (0.8%), 2 forced | 0.74 [0.71–0.74] | 163 [156–194] | 119.9 |
| 1 ms | SPP | 2 of 426 (0.5%) | 0.93 [0.92–0.99] | 11.5 [10–15] | 12.0 |
| 2 ms | B2 | 279 of 756 (37%) | n/a | 41 [39–42] | 90.8 |
| 2 ms | SPS | 2 of 1182 (0.2%) | 0.89 [0.87–0.91] | 56 [52–62] | 100.2 |
| 2 ms | SPP | 0 of 230 | 0.90 [0.86–0.97] | 5.5 [4–6] | 11.0 |
| 4 ms | B2 | 36 of 372 (10%) | n/a | 20 [19–20] | 84.5 |
| 4 ms | SPS | 0 of 529 | 0.94 [0.93–0.95] | 23 [21–23] | 84.3 |
| 4 ms | SPP | 0 of 157 | 0.77 [0.75–0.84] | 2 [2–3] | 10.2 |

(B2 frame counts are the W window's spawn frames × runs; SpawnPacer's come from `sc_report.py` over the whole capture.)

**What it shows:**
- **Prediction holds the budget at every setting**; the time cap's overrun share falls as the budget grows (60% → 37% → 10%) because one actor is a smaller fraction of a bigger budget.
- **The price of 1 ms is large on the spawn path:** 163 frames (2.7 s) per wave, and utilisation falls to 0.74, just under SC4's 0.75 (SC4 is defined at the 2 ms default; reported, not reframed). At 1 ms, more of the boss's and grunts' stages are close to the whole budget, so more frames end with room no next job fits into.
- **Total work grows as the budget shrinks** (SPS 84 → 100 → 120 ms per wave; B2 85 → 91 → 107 ms): work spread over more frames costs more in total, most likely because each frame's spawn work starts with colder caches. The overhead batch (§3) shows it isn't SpawnPacer's bookkeeping, and the traced runs (§7) show the growth inside the engine's own scopes.
- **The pool path is barely affected:** an acquire costs about 0.02 ms, so 500 of them fit in a few frames at any budget.

**Decision: the 2 ms default stays.** It is the point where SPS meets SC3 and SC4 with a latency (≈ 0.9 s) a spawn behind a door or a cut can hide. 4 ms is the better choice for a game whose frame has the room (23 frames, 0 overruns); 1 ms only with a pool.

## 3. Overhead (SC7)

**Measured:** batch `2026-12-18_080237_overhead`, 3 runs each: B0; SPS with a 1,000 ms budget (so the whole wave runs in its request frame, through every SpawnPacer code path); SPS in pass-through (`sp.Enabled 0`; the capture's metadata says `pass-through`).

| | B0 | SPS, 1,000 ms | SPS pass-through |
|---|---|---|---|
| Spawn work per wave, ms | 74.23 [73.21–76.47] | 73.92 [72.34–75.08] | 73.68 [73.39–76.47] |
| Ratio to B0 | 1 | **1.00** (target ≤ 1.05) | 0.99 |
| Bookkeeping per job, µs (median) | n/a | **0.41** (target ≤ 2) | 0.23 |
| Cost of making 500 requests, ms | 0.006 | 0.022 | 0.022 |

**What it shows:** SpawnPacer's own cost is invisible next to the spawn work it schedules. The extra ~30% of work at a 2 ms budget (§2) comes from spreading the work, not from the scheduler: B2, which has no cost model at all, shows the same growth.

**The bookkeeping p99 is much higher than the median** (main batch: SPS 8.3 µs, SPP 96 µs per job). It is a per-frame figure divided by that frame's jobs, and it has two sources outside any stage: moving the frame's new requests into their queues (500 requests in the request frame) and compacting a queue's ended requests (`RemoveAt` of up to a few hundred requests). In a pool frame with only a few jobs, those spread over a few jobs give a high per-job number. It is still tens of µs per frame. It is measured in `SpawnPacer/WorkMs` but sits **outside** the job budget (the budget admits jobs; the queue moves and compaction run around them), which is why a frame's `WorkMs` can exceed its jobs' sum by that much. **Not optimised:** a ring buffer would remove the compaction copy, but at this cost it would be complexity without a measurable gain.

## 4. The pool (SPP) against the spawn path

**Measured:** main batch.

- Wave latency **5.5 [4–6] frames** against SPS's 56 and B2's 41; spawn work per wave 11 ms against 100 ms; 0 of 230 frames over 1.1 × budget.
- The GC frames are lighter with a pool: GC-window median frame time 5.14 ms (SPP) and 5.47 (B3) against 7.07 (SPS) and 6.84 (B0), because no actors are destroyed and collected each cycle. The GC maxima are similar for all (7.9–9.5 ms).
- **The cost is memory** (SC6, 09) and the reset contract the game must honour, which the verifier checks (SC5).

**Decision:** recommend SPP for anything spawned repeatedly (enemies, projectiles, pickups) and SPS for one-off or rarely repeated content.

## 5. Candidates considered and not done

| Candidate | Why not |
|---|---|
| **Look-ahead filling** (run a smaller job from further back when the head doesn't fit) | Utilisation is already 0.89–0.90 at 2 ms, so the gain is at most about 10% of latency, and it breaks request order (BeginPlay in request order, 02 §6). Recorded as a future opt-in (12) |
| **Seeding the cost model from a previous session** | The main batch's 0 forced frames at 2 ms show the cold start isn't costing budget; it costs latency only in each world's first wave. Worth doing in a game (12), not needed to meet any criterion here |
| **A cheaper verifier** (hashing instead of text export) | The verifier is off in timing runs. In the clean soak run it verified 10,000 acquires within 418 frames (18 s of wall time including engine start-up and exit, `2026-12-18_073250_soak_None.log`); nobody waits on it |
| **A ring buffer instead of compaction** | See §3: tens of µs per frame at most |
| **Changing K after the sweep** | See §1: it would tune the system to this benchmark |

## 6. Correctness fixes found by measurement (not speed, but found the same way)

- **Reused actors placed without the class's root template transform** (found by the first clean-class soak, `2026-12-18_072746_soak`: every acquire of every class reported `Root.RelativeScale3D`). Fixed in `Unpark` and in B3, with a test (`ReusedActorIsPlacedAsAFreshSpawn`); the soak `2026-12-18_073250_soak` then passed (09).
- **Fresh snapshots outliving destroyed pooled actors** (Phase 9 review): fixed, with a test (`SnapshotsGoWithTheirActors`). It affected memory while the verifier was on, never a timing run.

## 7. Where the extra work of pacing goes, and what a long run adds

**Question (from §2):** a paced wave does 25–40% more spawn work in total than B0's burst. Is that the scheduler, or the engine's work costing more?

**Looked at:** the traced batch `2026-12-21_063228_insights` (4 traced runs per configuration; a breakdown, not a result; full table in 09). Total inclusive time of the engine's own scopes over a whole run, with identical call counts in B0, B2 and SPS:

| Engine scope | B0 burst | B2 time cap | SPS | Spread against burst |
|---|---|---|---|---|
| `ConstructObject`, ms | 58.9 | 78.6 | 79.9 | +33% to +36% |
| `STAT_AActor_RegisterAllComponents`, ms | 86.0 | 116.6 | 117.0 | +36% |
| `UActorComponent::CreatePhysicsState`, ms | 40.7 | 58.4 | 60.1 | +44% to +48% |
| `PostActorConstruction` (construction script, BeginPlay), ms | 109.4 | 126.6 | 129.6 | +16% to +18% |

**What it shows:** the growth is inside the engine's scopes and is the same for the time cap and for SpawnPacer (within 4%). It is what spreading costs, whoever does the spreading; colder caches are the likely reason **[inferred]**. The part that is the BeginPlay loop (pure computation in a small loop) grows least, and the parts that touch many engine objects (physics state, registration) grow most, which fits that reading but doesn't prove it.

**Decision: nothing to optimise in SpawnPacer here.** The only lever is doing less engine work, which is the pool (§4), or more per frame, which is a larger budget (§2: at 4 ms SPS's work per wave falls from 100 to 84 ms).

**A long run** (batch `2026-12-21_055754_stability`, 150 waves per run, 09): adherence stayed above 99% (99.43% SPS, 99.12% SPP) and nothing drifted after the run's first minutes. Two things a 3-wave batch can't show:
- **Latency follows the machine's speed.** While the machine slowed during the first 50 waves (idle frame 3.2 → 3.9 ms), a wave's spawn work rose from 93 to 104–108 ms and its latency from 53 to 60–62 frames. A millisecond budget is a promise about frame time, so it is latency that moves when the hardware is slower. A count cap behaves the other way round: its latency is fixed by the count (B1: 35 frames in every run of the main batch) and its frame cost grows with the machine's slowness **[inferred for the slower machine; not run in the stability batch]**. Bounded frame cost with moving latency is the trade this design makes on purpose (02 §1).
- **A slow stretch costs one long wave.** One wave of 300 took 118 frames because its work briefly cost twice as much; no frame of it went over the budget. Not optimised: a decaying deviation would shorten the recovery (12 item 2), and nothing here measured how much.

## 8. Weaknesses kept, and what each would cost to remove

Stated here so nobody has to find them by reading the code. None of them changes a measured number; each is also listed where it lives (02 §13, 07, 09 Phase 9).

| Weakness | Why it is kept | What removing it would take |
|---|---|---|
| The spawn path's latency (56 frames against the time cap's 41 at 2 ms) | It is the price of never starting a job that won't fit: the last part of each frame's budget often stays unused (utilisation 0.89) | Look-ahead filling (§5), which gives up strict request order |
| The work outside the budget: queue moves and compaction in `RunFrame`, and the cost of making the requests (`SPBench/RequestMs`: 0.02 ms for 500 requests, 0.76 ms for 5,000) | Tens of microseconds per frame at 500 actors (§3) | A ring buffer for the queues; spreading very large request batches over frames in the caller |
| The verifier exports every property as text | It is a development check, off in timing runs and in the defaults | Hashing each property's bytes instead of exporting text; reflection would still be walked |
| A late snapshot when the verifier is switched on mid-session (02 §13 item 15) | The soak and the tests switch it on before the first spawn; the alternative, never verifying older actors, hides more | A flag per pooled actor saying whether its snapshot is truly fresh, and a report of how many acquires were checked against a late one |
| A snapshot outlives an actor that gameplay destroys while it is live (02 §13 item 14) | Memory only, verifier on only | An `OnDestroyed` binding per pooled actor (12 item 4) |
| The `Destroy` job doesn't read `AActor::Destroy`'s result (02 §13 item 16) | No refusal is possible in a single-player world | Read the result and end the request as dropped; needed before any networked use |
| Pass-through (`sp.Enabled 0`) still stages Deferred and PerComponent requests (02 §13 item 11) | One code path; the overhead batch shows it costs nothing measurable (§3) | A true bypass that calls `SpawnActor` directly (12 item 6) |
| One slow stretch inflates a key's deviation for a while (09 S6) | Latency pays, never the budget | A capped or decaying deviation (12 item 2) |
| The cost model starts cold in every world | It costs latency in the first wave only; 0 forced frames at 2 ms | Saved estimates loaded at world start (12 item 1) |
