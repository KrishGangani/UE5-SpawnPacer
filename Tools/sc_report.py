"""P02 SpawnPacer - the success-criteria numbers that run_bench.py's window summary doesn't give, per batch.

Usage:
    python -I sc_report.py BATCH [BATCH ...]     (reads Benchmarks/Raw/<BATCH>_manifest.json and the runs' CSVs)

Writes Benchmarks/Summaries/<BATCH>_sc.md with, per configuration (median across runs [min-max across runs]):
  * per wave (SC4, SC7): latency in frames and in ms (simulated time at fixed step = frames / 60; in a --realtime
    batch, the real time those frames took, the sum of their FrameTime), total spawn work of the wave (the sum of the
    configuration's work column from the WaveRequested frame to the WaveComplete frame, both included), and for
    SpawnPacer the budget utilisation = that sum / (frames in that span x budget) (01 section 6.2);
  * SC3: of all captured frames in which SpawnPacer did work (waves and despawns), the share at or under 1.10 x
    budget; frames with a forced job counted apart;
  * SC7: SpawnPacer's bookkeeping per job = (WorkMs - the sum of its per-stage ms) / Jobs, per frame with jobs, in
    microseconds (median and p99 over the frames, then across runs); and the cost of making the wave's requests
    (SPBench/RequestMs on the WaveRequested frame);
  * the worst frame of each wave's spawn span (WaveRequested to WaveComplete, both included), from FrameTime read one
    row late (01b B-7): the fixed 4 s W window of csv_stats.py ends before a large paced wave is complete, this doesn't;
    a run's value is its worst wave;
  * for runs of more than 12 waves (the stability batch): latency, the longest wave, spawn work and the worst frame
    again, the idle frame time before a wave, and SpawnPacer's work frames with those over 1.10 x budget, for four
    parts of the run's waves in order (the first 10, the rest of the first third, the middle third, the last third),
    so a start-up ramp or a drift across a long run shows;
  * SC6 and stability: PhysicalUsedMB and LLM/TrackedTotal (when captured with -LLM): median over the PRE window, and over
    the live span (from 1 s after WaveComplete to DespawnRequested); per wave, so drift across waves shows.
Every number is computed from the raw CSV; nothing is entered by hand. Frame rows follow csv_stats.py; FrameTime is
used only for the spawn-span maximum, with its one-row lag.
"""
from __future__ import annotations

import json
import os
import statistics
import sys

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS_DIR)
import csv_stats  # noqa: E402  (same folder)

PROJECT_DIR = os.path.dirname(TOOLS_DIR)
RAW_DIR = os.path.join(PROJECT_DIR, "Benchmarks", "Raw")
SUMMARY_DIR = os.path.join(PROJECT_DIR, "Benchmarks", "Summaries")
STAGE_COLUMNS = tuple(f"SpawnPacer/{s}Ms" for s in ("Spawn", "Construct", "Register", "Finish", "Destroy", "Acquire", "Release"))
FPS = 60.0   # fixed step: one frame is 1/60 s of simulated time


def cells(header: list[str], row: list[str], column: str) -> float:
    return csv_stats.cell_value(row, header.index(column) if column in header else None)


def median_of(header: list[str], rows: list[list[str]], column: str) -> float | None:
    values = [cells(header, r, column) for r in rows] if column in header else []
    values = [v for v in values if v]
    return statistics.median(values) if values else None


def analyse_run(path: str, config: str, realtime: bool = False) -> dict:
    header, data, metadata, _ = csv_stats.load_capture(path)
    events = csv_stats.events_per_frame(header, data)
    requested = csv_stats.event_frames(events, "WaveRequested")
    complete = csv_stats.event_frames(events, "WaveComplete")
    despawns = csv_stats.event_frames(events, "DespawnRequested")
    budget = float(metadata.get("spbudgetms", 2.0) or 2.0)
    paced = "SpawnPacer/WorkMs" in header and metadata.get("spconfig", config) in ("SPS", "SPP")
    work_column = "SpawnPacer/WorkMs" if paced else "SPBaseline/WorkMs"

    waves = []
    for index, start in enumerate(requested):
        done = next((c for c in complete if c >= start), None)
        if done is None:
            continue
        span = data[start:done + 1]
        work = sum(cells(header, r, work_column) for r in span)
        lagged = data[start + 1:done + 2]   # a frame's FrameTime is written into the next row
        real_ms = sum(cells(header, r, "FrameTime") for r in lagged[:-1])   # the frames start .. done - 1
        wave = {"latency_frames": done - start, "latency_ms": real_ms if realtime else (done - start) * 1000.0 / FPS,
                "work_ms": work,
                "request_ms": cells(header, data[start], "SPBench/RequestMs"),
                "span_max_ms": max((cells(header, r, "FrameTime") for r in lagged), default=None)}
        if paced:
            wave["utilisation"] = work / (len(span) * budget)
            # This wave's cycle (up to the next wave's request): its SpawnPacer work frames, and those over 1.10 x budget.
            cycle = data[start:requested[index + 1]] if index + 1 < len(requested) else data[start:]
            worked = [w for w in (cells(header, r, work_column) for r in cycle) if w > csv_stats.ACTIVE_WORK_MS]
            wave["work_frames"] = len(worked)
            wave["over_frames"] = sum(1 for w in worked if w > csv_stats.BUDGET_TOLERANCE * budget)
        despawn = next((d for d in despawns if d > done), None)
        live = data[done + int(FPS):despawn] if despawn else []
        pre = data[max(0, start - int(FPS)):start]
        # The frame time of the PRE second (rows one later, 01b B-7): the idle frame cost just before this wave.
        idle = [cells(header, r, "FrameTime") for r in data[max(1, start - int(FPS) + 1):start + 1]]
        wave["pre_frame_ms"] = statistics.median(idle) if idle else None
        for column, key in (("PhysicalUsedMB", "physical"), ("LLM/TrackedTotal", "llm")):
            wave[f"{key}_pre_mb"] = median_of(header, pre, column)
            wave[f"{key}_live_mb"] = median_of(header, live, column)
        waves.append(wave)

    result = {"waves": waves, "budget": budget, "paced": paced, "pacing": metadata.get("sppacing", "n/a")}
    if paced:
        per_job_us, within, frames, forced = [], 0, 0, 0
        for row in data:
            jobs = cells(header, row, "SpawnPacer/Jobs")
            work = cells(header, row, "SpawnPacer/WorkMs")
            if jobs > 0:
                stages = sum(cells(header, row, c) for c in STAGE_COLUMNS)
                per_job_us.append((work - stages) * 1000.0 / jobs)
            if work > csv_stats.ACTIVE_WORK_MS:
                frames += 1
                is_forced = cells(header, row, "SpawnPacer/ForcedJobs") > 0
                forced += 1 if is_forced else 0
                within += 1 if work <= csv_stats.BUDGET_TOLERANCE * budget else 0
        result.update({"bookkeeping_us_median": statistics.median(per_job_us) if per_job_us else None,
                       "bookkeeping_us_p99": csv_stats.percentile(sorted(per_job_us), 99) if per_job_us else None,
                       "work_frames": frames, "within_budget": within, "forced_frames": forced})
    return result


def across(values: list[float | None], digits: int = 2) -> str:
    values = [v for v in values if v is not None]
    if not values:
        return "n/a"
    return f"{statistics.median(values):.{digits}f} [{min(values):.{digits}f}-{max(values):.{digits}f}]"


def report(batch: str) -> str:
    with open(os.path.join(RAW_DIR, batch + "_manifest.json"), encoding="utf-8") as handle:
        manifest = json.load(handle)
    realtime = bool(manifest.get("arguments", {}).get("realtime"))
    groups: dict[str, list[dict]] = {}
    for run in manifest["runs"]:
        if run.get("priming") or run.get("exit_code") != 0 or "capture" not in run:
            continue
        groups.setdefault(run["config"], []).append(analyse_run(os.path.join(RAW_DIR, run["capture"]), run["config"], realtime))

    lines = [f"# Success-criteria numbers for batch {batch}", "",
             "Computed by `Tools/sc_report.py` from the raw CSVs (definitions in its docstring). Cells: median across runs "
             "of each run's value [min-max across runs]; a run's value is the median over its waves unless stated.", "",
             "## Waves (SC4, SC7)", "",
             "| Config | Runs | Pacing | Latency, frames | Latency, ms | Spawn work per wave, ms | Utilisation | Request cost, ms | "
             "Worst frame of the spawn span, ms |",
             "|---|---|---|---|---|---|---|---|---|"]
    for config, runs in sorted(groups.items()):
        def per_run(key: str, reduce=statistics.median) -> list[float | None]:
            values = [[w[key] for w in r["waves"] if w.get(key) is not None] for r in runs]
            return [reduce(v) if v else None for v in values]
        lines.append(f"| {config} | {len(runs)} | {runs[0]['pacing']} | {across(per_run('latency_frames'), 0)} | "
                     f"{across(per_run('latency_ms'), 1)} | {across(per_run('work_ms'))} | "
                     f"{across(per_run('utilisation')) if runs[0]['paced'] else 'n/a'} | {across(per_run('request_ms'), 3)} | "
                     f"{across(per_run('span_max_ms', max))} |")

    # A long (stability) run: the same numbers for four parts of its waves in order, so a start-up ramp or a drift shows.
    long_runs = {config: runs for config, runs in groups.items() if min(len(r["waves"]) for r in runs) > 12}
    if long_runs:
        lines += ["", "## Drift across a long run (stability)", "",
                  "Each run's waves in four parts (the first 10, the rest of the first third, the middle third, the last "
                  "third): a run's value is the median over that part's waves (for the longest wave and the worst frame, the "
                  "largest; for the frame counts, the sum); then the median across runs [min-max]. Idle frame time: the "
                  "median FrameTime of the second before a wave's request.", "",
                  "| Config | Waves | Latency, frames | Longest wave, frames | Spawn work per wave, ms | "
                  "Worst frame of the spawn span, ms | Idle frame time, ms | SpawnPacer work frames | Of them over 1.10 x budget |",
                  "|---|---|---|---|---|---|---|---|---|"]
        for config, runs in sorted(long_runs.items()):
            count = min(len(r["waves"]) for r in runs)
            third = count // 3
            for first, last in ((0, 10), (10, third), (third, 2 * third), (2 * third, count)):
                part = slice(first, last)
                def of_part(key: str, reduce=statistics.median) -> list[float | None]:
                    values = [[w[key] for w in r["waves"][part] if w.get(key) is not None] for r in runs]
                    return [reduce(v) if v else None for v in values]
                lines.append(f"| {config} | {first + 1}-{last} | {across(of_part('latency_frames'), 1)} | "
                             f"{across(of_part('latency_frames', max), 0)} | "
                             f"{across(of_part('work_ms'))} | {across(of_part('span_max_ms', max))} | "
                             f"{across(of_part('pre_frame_ms'))} | {across(of_part('work_frames', sum), 0)} | "
                             f"{across(of_part('over_frames', sum), 0)} |")

    lines += ["", "## SpawnPacer frames (SC3, SC7)", "",
              "| Config | Frames with spawn work (sum) | At or under 1.10 x budget | Share | Forced frames (sum) | "
              "Bookkeeping per job, µs: median | p99 |", "|---|---|---|---|---|---|---|"]
    for config, runs in sorted(groups.items()):
        if not runs[0]["paced"]:
            continue
        frames = sum(r["work_frames"] for r in runs)
        within = sum(r["within_budget"] for r in runs)
        lines.append(f"| {config} | {frames} | {within} | {100.0 * within / frames:.2f}% | {sum(r['forced_frames'] for r in runs)} | "
                     f"{across([r['bookkeeping_us_median'] for r in runs], 3)} | {across([r['bookkeeping_us_p99'] for r in runs], 3)} |"
                     if frames else f"| {config} | 0 | | | | | |")

    lines += ["", "## Memory per wave (SC6, stability)", "",
              "PRE: the second before the wave request; live: from 1 s after the wave completed to the despawn request. "
              "Runs with more than 12 waves list waves 1-3, every 25th and the last.", "",
              "| Config | Wave | PhysicalUsedMB PRE | PhysicalUsedMB live | LLM/TrackedTotal PRE | LLM/TrackedTotal live |",
              "|---|---|---|---|---|---|"]
    for config, runs in sorted(groups.items()):
        count = max(len(r["waves"]) for r in runs)
        # A long (stability) run lists waves 1-3, every 25th and the last, enough to show any drift.
        shown = range(count) if count <= 12 else sorted({0, 1, 2, count - 1, *range(24, count, 25)})
        for index in shown:
            def at(key: str) -> list[float | None]:
                return [r["waves"][index].get(key) if index < len(r["waves"]) else None for r in runs]
            lines.append(f"| {config} | {index + 1} | {across(at('physical_pre_mb'), 1)} | {across(at('physical_live_mb'), 1)} | "
                         f"{across(at('llm_pre_mb'), 1)} | {across(at('llm_live_mb'), 1)} |")
    os.makedirs(SUMMARY_DIR, exist_ok=True)
    path = os.path.join(SUMMARY_DIR, batch + "_sc.md")
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    return path


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    for name in sys.argv[1:]:
        print("sc report:", report(name))
