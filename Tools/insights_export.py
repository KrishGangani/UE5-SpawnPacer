"""P02 SpawnPacer - the Unreal Insights drill-down: game-thread timer statistics from the traced runs of a batch.

Usage: python -I insights_export.py <batch>          (<batch> may be "latest:<label>"; a batch made with run_bench --insights)
For every <run>.utrace in Benchmarks/Raw, runs UnrealInsights headless with the arguments Epic's own UAT script uses
(Engine/Source/Programs/AutomationTool/Scripts/ExportTimerStatisticsFromUtrace.cs:39) and exports the game thread's timer
statistics to Benchmarks/Summaries/<run>_timers.csv. Then writes <batch>_insights.md: per configuration, the timers with
the largest exclusive time per frame (time spent in the timer itself, not in the timers nested inside it: that is where
the time actually goes), with their calls and inclusive time per frame. A frame = one "FEngineLoop::Tick" on the game
thread. Times in the export are in seconds (TimingProfiler.cpp:38-55 lists the columns).

A second table follows: for the engine's own spawn, registration, destroy and purge timers (SPAWN_TIMERS, by the names
the export gives them), the total inclusive time of a whole run in ms and the number of calls, per configuration. Per
frame those timers disappear among the steady work of 500 live actors; per run they show what the same engine work
costs when it is done in one frame, spread over many, or avoided by a pool.

The traces cover the whole run (start-up, warm-up and capture; the CSV events don't mark the trace), and tracing with
named events costs time itself, so these numbers show where time goes, relative to each other. They are not results:
the headline numbers come from untraced runs (08).

Copied from UE5-UpdateBudget's Tools/insights_export.py; changed only where this project differs: the batch is resolved
here (no check_stability.py), runs are grouped by configuration (no agent count), and the spawn-timer table is added.
"""
from __future__ import annotations

import csv
import json
import os
import shutil
import statistics
import subprocess
import sys
import tempfile

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)

PROJECT = os.path.dirname(TOOLS)
RAW = os.path.join(PROJECT, "Benchmarks", "Raw")
SUMMARIES = os.path.join(PROJECT, "Benchmarks", "Summaries")
INSIGHTS = r"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealInsights.exe"
FRAME_TIMER = "FEngineLoop::Tick"
TOP = 25
# The engine scopes a spawn, a despawn and the purge after it pass through, as Insights names them in the export.
SPAWN_TIMERS = ("SpawnActor", "ConstructObject", "STAT_AActor_RegisterAllComponents", "RegisterComponent",
                "UActorComponent::CreatePhysicsState", "AddPrimitive (GT)", "PostActorConstruction", "Actor BeginPlay",
                "Destroy Actor", "UnregisterComponent", "IncrementalPurgeGarbage")


def export(trace: str, out_csv: str) -> None:
    # The file name sits inside the quoted -ExecOnAnalysisCompleteCmd, where a space ends it (the command's file name is
    # its first token, TimingProfilerManager.cpp:919), and this project's path has a space. So export to a temporary
    # folder whose path has none, then move the file.
    with tempfile.TemporaryDirectory() as folder:
        temp_csv = os.path.join(folder, "timers.csv")
        if " " in temp_csv:
            raise RuntimeError(f"the temporary folder has a space in its path: {temp_csv}")
        arguments = (f'-OpenTraceFile="{trace}" -unattended -autoquit -noui -nullrhi '
                     f'-ExecOnAnalysisCompleteCmd="TimingInsights.ExportTimerStatistics {temp_csv} -threads=GameThread '
                     f'-sortby=totalinclusivetime -sortorder=descending"')
        result = subprocess.run(f'"{INSIGHTS}" {arguments}', timeout=1800)
        if result.returncode != 0 or not os.path.exists(temp_csv):
            raise RuntimeError(f"UnrealInsights failed on {trace} (exit {result.returncode})")
        shutil.move(temp_csv, out_csv)


def read_timers(path: str) -> dict[str, dict]:
    with open(path, newline="", encoding="utf-8-sig") as handle:
        return {row["Name"]: row for row in csv.DictReader(handle)}


def resolve_batch(name: str) -> str:
    """A batch name, or "latest:<label>" for the newest batch whose name ends with that label (for chained queue jobs)."""
    if not name.startswith("latest:"):
        return name
    suffix = "_" + name.split(":", 1)[1] + "_manifest.json"
    matches = sorted(f for f in os.listdir(RAW) if f.endswith(suffix))
    if not matches:
        raise SystemExit(f"no batch ends with {suffix}")
    return matches[-1][: -len("_manifest.json")]


def main(argv: list[str]) -> int:
    batch = resolve_batch(argv[0])
    with open(os.path.join(RAW, batch + "_manifest.json"), encoding="utf-8") as handle:
        runs = [r for r in json.load(handle)["runs"] if not r.get("priming")]
    per_config: dict[str, list[dict[str, float]]] = {}
    for run in runs:
        trace = os.path.join(RAW, run["name"] + ".utrace")
        if not os.path.exists(trace):
            print("no trace:", trace)
            return 1
        out_csv = os.path.join(SUMMARIES, run["name"] + "_timers.csv")
        if not os.path.exists(out_csv):
            export(trace, out_csv)
        timers = read_timers(out_csv)
        frames = float(timers[FRAME_TIMER]["Count"])
        per_frame = {name: (float(row["Excl"]) * 1000.0 / frames, float(row["Incl"]) * 1000.0 / frames,
                            float(row["Count"]) / frames) for name, row in timers.items()}
        per_run = {name: (float(timers[name]["Incl"]) * 1000.0, float(timers[name]["Count"]))
                   for name in SPAWN_TIMERS if name in timers}
        per_config.setdefault(run["config"], []).append({"frames": frames, "timers": per_frame, "per_run": per_run})

    lines = [f"# Insights drill-down: {batch}", "",
             "Written by `Tools/insights_export.py`. Game thread only; per frame (a frame = one "
             f"`{FRAME_TIMER}`), median over the traced runs; sorted by exclusive time. **Traced runs with named events "
             "on, averaged over the whole run (start-up, warm-up and capture): where the time goes, not a result** "
             "(08).", ""]
    zero = (0.0, 0.0, 0.0)
    for config, traced in per_config.items():
        def median(name: str, column: int) -> float:
            return statistics.median(t["timers"].get(name, zero)[column] for t in traced)
        names = sorted({n for t in traced for n in t["timers"]}, key=lambda n: -median(n, 0))[:TOP]
        lines += [f"## {config} ({len(traced)} traced runs, {statistics.median(t['frames'] for t in traced):.0f} frames each)", "",
                  "| Timer | Exclusive ms per frame | Inclusive ms per frame | Calls per frame |", "|---|---|---|---|"]
        lines += [f"| `{n}` | {median(n, 0):.3f} | {median(n, 1):.3f} | {median(n, 2):.1f} |" for n in names]
        lines.append("")

    configs = list(per_config)
    lines += ["## The engine's spawn, destroy and purge timers, per whole run", "",
              "Total inclusive ms of one run (median over the traced runs) and, in brackets, calls per run. Inclusive, so "
              "a timer contains the ones nested in it (`SpawnActor` contains construction and registration, and for a "
              "spawn that isn't deferred also `PostActorConstruction`; that one contains `Actor BeginPlay`): compare a row "
              "across configurations, don't add rows up. A run is start-up, warm-up (the pool fill for SPP) and 3 waves.", "",
              "| Timer | " + " | ".join(configs) + " |", "|---|" + "---|" * len(configs)]
    for name in SPAWN_TIMERS:
        row = []
        for config in configs:
            values = [t["per_run"].get(name, (0.0, 0.0)) for t in per_config[config]]
            row.append(f"{statistics.median(v[0] for v in values):.1f} ({statistics.median(v[1] for v in values):.0f})")
        lines.append(f"| `{name}` | " + " | ".join(row) + " |")
    lines.append("")
    out = os.path.join(SUMMARIES, batch + "_insights.md")
    with open(out, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines))
    print("insights:", out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
