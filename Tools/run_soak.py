"""P02 SpawnPacer - the reset soak (SC5): 10,000 verified pool reuses per run, one clean run and one per seeded defect.

Usage (through tools/ue_queue.py on the development machine, never directly):
    python -I -u run_soak.py [--acquires 10000] [--kinds None,ActorProperty,...] [--label soak] [--timeout 900]

Each run starts the packaged game with -SPSoak=N -SPSeedLeak=<kind> (USPBenchmarkSubsystem's soak mode): pooled demo
actors of five classes are acquired, used and released until N acquires have been verified against each actor's fresh
snapshot. The game writes a soak report; this script collects it with the log and checks SC5 (01 section 6.4):
  * every acquire is verified (verified == acquired; prewarm spawns are not acquires);
  * the clean run (None) finds 0 leaks on every class: the false-positive test;
  * each seeded run detects its kind in 100% of the acquires where it was injected (and injects at least once);
  * the four measured demo classes have 0 leaks in every run;
  * a use timer armed during a life never fires (use_timer_fires == 0 over every pooled actor).
Other kinds found on the leaky grunt in a seeded run are reported (a component left behind also changes its owner's
component list), not failed. Not timed, so not pinned; the runs are sequential.
"""
from __future__ import annotations

import argparse
import datetime as dt
import os
import shutil
import sys
import time

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS_DIR)
from run_bench import EXE, RAW_DIR, SAVED, SUMMARY_DIR, run_and_reap, unique_path  # noqa: E402  (same folder)

KINDS = ("None", "ActorProperty", "ComponentProperty", "ComponentSet", "Attachment", "Delegate", "Tick")
MEASURED_CLASSES = ("SPDrone", "SPCrate", "SPGrunt", "SPBoss")
LEAKY_CLASS = "SPLeakyGrunt"
ARGS = "-windowed -ResX=640 -ResY=360 -nosound -unattended -traceautostart=0 -deterministic -FPS=60 -novsync -SPExit"


def read_report(path: str) -> dict:
    """The soak report: totals, and leaks per (class, kind)."""
    with open(path, encoding="utf-8") as handle:
        lines = [line.strip() for line in handle if line.strip() and not line.startswith("#")]
    acquired, verified, injected, detected, actors, use_timer_fires = (int(v) for v in lines[1].split(","))
    leaks = {}
    for line in lines[3:]:
        cls, kind, count = line.split(",")
        leaks[(cls, kind)] = int(count)
    return {"acquired": acquired, "verified": verified, "injected": injected, "detected": detected,
            "actors": actors, "use_timer_fires": use_timer_fires, "leaks": leaks}


def verdict(kind: str, report: dict, target: int) -> list[str]:
    """SC5's checks for one run; an empty list is a pass."""
    problems = []
    if report["acquired"] < target or report["verified"] != report["acquired"]:
        problems.append(f"{report['verified']} of {report['acquired']} acquires verified")
    if report["use_timer_fires"]:
        problems.append(f"a use timer fired {report['use_timer_fires']} times after release")
    for (cls, leak_kind), count in report["leaks"].items():
        if cls in MEASURED_CLASSES and count:
            problems.append(f"{count} {leak_kind} leaks on the correctly reset class {cls}")
    if kind == "None":
        total = sum(report["leaks"].values())
        if total:
            problems.append(f"{total} leaks in the clean run (false positives)")
    else:
        if report["injected"] == 0:
            problems.append("the defect was never injected")
        elif report["detected"] != report["injected"]:
            problems.append(f"{kind} detected in {report['detected']} of {report['injected']} injected acquires")
    return problems


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--acquires", type=int, default=10000)
    parser.add_argument("--kinds", default=",".join(KINDS))
    parser.add_argument("--label", default="soak")
    parser.add_argument("--timeout", type=float, default=900.0)
    args = parser.parse_args(argv)

    batch = dt.datetime.now().strftime("%Y-%m-%d_%H%M%S") + f"_{args.label}"
    os.makedirs(RAW_DIR, exist_ok=True)
    rows, failed = [], False
    for kind in args.kinds.split(","):
        name = f"{batch}_{kind}"
        started = time.time()
        exit_code = run_and_reap(f'"{EXE}" {ARGS} -SPSoak={args.acquires} -SPSeedLeak={kind} -SPRunTag={name}', args.timeout)
        report_path = os.path.join(SAVED, "SPRuns", name + "_soak.csv")
        log = os.path.join(SAVED, "Logs", "SpawnPacer.log")
        if os.path.exists(log) and os.path.getmtime(log) >= started:
            shutil.copy(log, unique_path(os.path.join(RAW_DIR, name + ".log")))
        if exit_code != 0 or not os.path.exists(report_path):
            print(f"  {name}: exit {exit_code}, report {'found' if os.path.exists(report_path) else 'missing'}: FAILED", flush=True)
            rows.append((kind, None, [f"exit {exit_code}, no report"]))
            failed = True
            continue
        destination = unique_path(os.path.join(RAW_DIR, name + "_soak.csv"))
        shutil.move(report_path, destination)
        report = read_report(destination)
        problems = verdict(kind, report, args.acquires)
        failed |= bool(problems)
        rows.append((kind, report, problems))
        print(f"  {name}: {report['acquired']} acquired, {report['verified']} verified, detected {report['detected']}"
              f"/{report['injected']}, leaks {sum(report['leaks'].values())}, use-timer firings {report['use_timer_fires']}: "
              f"{'PASS' if not problems else 'FAIL: ' + '; '.join(problems)}", flush=True)

    os.makedirs(SUMMARY_DIR, exist_ok=True)
    lines = [f"# Reset soak {batch} (SC5)", "",
             f"{args.acquires} acquires per run; 10 pooled actors per class (drone, crate, grunt, boss, leaky grunt); the "
             "reset verifier on. Raw files: `Benchmarks/Raw/" + batch + "_*`.", "",
             "| Seeded defect | Acquired | Verified | Injected | Detected | Leaks on the measured classes | Leaks on the leaky grunt, by kind | Use-timer firings | SC5 |",
             "|---|---|---|---|---|---|---|---|---|"]
    for kind, report, problems in rows:
        if report is None:
            lines.append(f"| {kind} | | | | | | | | FAIL: {'; '.join(problems)} |")
            continue
        measured = sum(c for (cls, _), c in report["leaks"].items() if cls in MEASURED_CLASSES)
        leaky = ", ".join(f"{k} {c}" for (cls, k), c in sorted(report["leaks"].items()) if cls == LEAKY_CLASS) or "none"
        rate = f"{report['detected']}/{report['injected']}" if kind != "None" else "n/a"
        lines.append(f"| {kind} | {report['acquired']} | {report['verified']} | {report['injected'] if kind != 'None' else 'n/a'} | "
                     f"{rate} | {measured} | {leaky} | {report['use_timer_fires']} | {'pass' if not problems else 'FAIL: ' + '; '.join(problems)} |")
    path = os.path.join(SUMMARY_DIR, batch + "_summary.md")
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    print("summary:", path, flush=True)
    print("run_soak:", "FAILED" if failed else "PASSED", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
