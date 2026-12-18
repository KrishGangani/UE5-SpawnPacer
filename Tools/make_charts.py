"""P02 SpawnPacer - the README charts, drawn from the benchmark data (every value is a run statistic computed from the
raw CSV: by run_bench.py / csv_stats.py into the batch manifest, or by sc_report.py for the spawn-span worst frame;
nothing is typed in).

Usage: python -I make_charts.py --main BATCH --budget BATCH --sizes 100=BATCH,500=BATCH,2000=BATCH,5000=BATCH
       (a batch may be "latest:<label>", the newest batch with that label)

Writes Media/main_matrix.png, Media/budget_sweep.png, Media/wave_size_scaling.png.
Style: baselines grey, SpawnPacer's spawn path (SPS) blue, its pool path (SPP) orange (the first two slots of the
validated reference palette; orange is below 3:1 contrast on white, so every bar carries a value label). Every point
is the median across runs, with [min-max] across runs as error bars, as in every summary table.
"""
from __future__ import annotations

import argparse
import json
import os
import statistics

import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.lines import Line2D  # noqa: E402

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)
import sc_report  # noqa: E402  (same folder: the spawn-span worst frame, computed from the raw CSV)
PROJECT = os.path.dirname(TOOLS)
RAW = os.path.join(PROJECT, "Benchmarks", "Raw")
MEDIA = os.path.join(PROJECT, "Media")
INK, SECONDARY, GRID = "#191919", "#666666", "#e8eaed"
GREY, BLUE, ORANGE = "#9aa0a6", "#257de0", "#f47230"
PACER = {"SPS": BLUE, "SPP": ORANGE}


def resolve(name: str) -> str:
    if not name.startswith("latest:"):
        return name
    suffix = "_" + name.split(":", 1)[1] + "_manifest.json"
    matches = sorted(f for f in os.listdir(RAW) if f.endswith(suffix))
    if not matches:
        raise SystemExit(f"no batch ends with {suffix}")
    return matches[-1][: -len("_manifest.json")]


def runs(batch: str) -> dict[str, list[dict]]:
    """Measured, successful runs per configuration."""
    with open(os.path.join(RAW, batch + "_manifest.json"), encoding="utf-8") as handle:
        manifest = json.load(handle)
    groups: dict[str, list[dict]] = {}
    for run in manifest["runs"]:
        if not run.get("priming") and run.get("exit_code") == 0 and "windows" in run:
            groups.setdefault(run["config"], []).append(run)
    return groups


def w_max(run: dict) -> float:
    return run["windows"]["W"]["columns"]["FrameTime"]["max"]


def span_max(run: dict) -> float:
    """The worst frame from a wave's request to its completion, worst wave of the run (sc_report.py). For large waves
    the paced spawning outlasts the fixed 4 s W window, so W's max would miss its later frames."""
    waves = sc_report.analyse_run(os.path.join(RAW, run["capture"]), run["config"])["waves"]
    return max(w["span_max_ms"] for w in waves)


def over_share(run: dict) -> float:
    """Percent of the W window's spawn-work frames above 1.10 x budget."""
    active = run["windows"]["W"].get("active_work", {})
    stats = active.get("SpawnPacer/WorkMs") or active.get("SPBaseline/WorkMs")
    return 100.0 * stats["over_budget"] / stats["n"] if stats else 0.0


def latency(run: dict) -> float:
    return statistics.median(run["wave_latency_frames"])


def spread(values: list[float]) -> tuple[float, float, float]:
    middle = statistics.median(values)
    return middle, middle - min(values), max(values) - middle


def colour(config: str) -> str:
    return PACER.get(config[:3], GREY)


def style(ax, title: str, ylabel: str) -> None:
    ax.set_title(title, fontsize=11, color=INK)
    ax.set_ylabel(ylabel, color=SECONDARY)
    ax.grid(axis="y", color=GRID)
    ax.set_axisbelow(True)
    for side in ("top", "right"):
        ax.spines[side].set_visible(False)
    ax.tick_params(colors=SECONDARY)


def main_matrix(batch: str) -> None:
    groups = runs(batch)
    configs = [c for c in ("B0", "B1", "B2", "B3", "SPS", "SPP") if c in groups]
    panels = [("Wave window: max frame time", "ms", w_max, ".1f"),
              ("Spawn frames over 1.1 x budget", "% of frames with spawn work", over_share, ".1f"),
              ("Wave latency", "frames (fixed step, 60 per s)", latency, ".3g")]
    fig, axes = plt.subplots(1, 3, figsize=(14, 4.6))
    for ax, (title, unit, metric, fmt) in zip(axes, panels):
        for x, config in enumerate(configs):
            middle, low, high = spread([metric(r) for r in groups[config]])
            ax.bar(x, middle, width=0.62, color=colour(config), yerr=[[low], [high]], capsize=4, ecolor=INK)
            ax.annotate(format(middle, fmt), (x, middle + high), xytext=(0, 3), textcoords="offset points",
                        ha="center", fontsize=8, color=INK)
        if metric is w_max:
            ax.axhline(33.3, color=SECONDARY, ls=":", lw=1.2)
            ax.annotate("33.3 ms", (len(configs) - 0.5, 33.3), xytext=(0, 3), textcoords="offset points", ha="right",
                        fontsize=8, color=SECONDARY)
        ax.set_xticks(range(len(configs)), configs)
        style(ax, title, unit)
    fig.legend(handles=[Line2D([], [], color=GREY, lw=8, label="baselines B0-B3"),
                        Line2D([], [], color=BLUE, lw=8, label="SpawnPacer, spawn path (SPS)"),
                        Line2D([], [], color=ORANGE, lw=8, label="SpawnPacer, pool path (SPP)")],
               loc="upper center", ncol=3, frameon=False, fontsize=9)
    fig.text(0.01, 0.01, f"Batch {batch}: 500 actors per wave, 3 waves per run, budget 2 ms. Bars: median across runs; "
             "error bars: [min-max] across runs.\nB0 and B3 have no budget: their 3 spawn frames per run are measured "
             "against the same 2 ms. A median of 0.0 can hide single frames: the summary lists every one.",
             fontsize=8, color=SECONDARY)
    fig.tight_layout(rect=(0, 0.07, 1, 0.92))
    fig.savefig(os.path.join(MEDIA, "main_matrix.png"), dpi=110)
    plt.close(fig)


def lines(ax, xs: list[float], series: dict[str, list[list[float]]], fmt: str = "o") -> None:
    for name, per_x in series.items():
        points = [(x, spread(v)) for x, v in zip(xs, per_x) if v]
        if not points:
            continue
        ax.errorbar([p[0] for p in points], [p[1][0] for p in points],
                    yerr=[[p[1][1] for p in points], [p[1][2] for p in points]],
                    color=colour(name), marker=fmt, ms=6, lw=2, capsize=4,
                    ls="--" if name == "B0" else "-", label=name)


def budget_sweep(budget_batch: str, main_batch: str) -> None:
    sweep, main = runs(budget_batch), runs(main_batch)
    budgets = [1.0, 2.0, 4.0]
    names = {"B2": ("B2_1ms", "B2", "B2_4ms"), "SPS": ("SPS1ms", "SPS", "SPS4ms"), "SPP": ("SPP1ms", "SPP", "SPP4ms")}
    def column(metric) -> dict[str, list[list[float]]]:
        return {n: [[metric(r) for r in (main if c in ("B2", "SPS", "SPP") else sweep).get(c, [])] for c in cs]
                for n, cs in names.items()}
    fig, axes = plt.subplots(1, 3, figsize=(14, 4.4))
    for ax, (title, unit, metric) in zip(axes, [("Spawn frames over 1.1 x budget", "% of frames with spawn work", over_share),
                                               ("Wave window: max frame time", "ms", w_max),
                                               ("Wave latency", "frames", latency)]):
        lines(ax, budgets, column(metric))
        ax.set_ylim(bottom=0)   # a zero baseline, so a small difference isn't drawn as a large one
        ax.set_xticks(budgets, ["1 ms", "2 ms", "4 ms"])
        ax.set_xlabel("budget", color=SECONDARY)
        style(ax, title, unit)
    axes[0].legend(frameon=False, fontsize=9)
    fig.text(0.01, 0.01, f"Batches {budget_batch} (1 and 4 ms) and {main_batch} (2 ms). B2 checks the clock between "
             "spawns; SPS and SPP predict each job. Median across runs, [min-max] error bars.", fontsize=8, color=SECONDARY)
    fig.tight_layout(rect=(0, 0.04, 1, 1))
    fig.savefig(os.path.join(MEDIA, "budget_sweep.png"), dpi=110)
    plt.close(fig)


def scaling(sizes: dict[int, str]) -> None:
    by_size = {n: runs(b) for n, b in sizes.items()}
    xs = sorted(by_size)
    configs = ("B0", "B2", "SPS", "SPP")
    fig, axes = plt.subplots(1, 2, figsize=(12, 4.4))
    for ax, (title, unit, metric) in zip(axes, [("Worst frame while a wave spawns", "ms (log scale)", span_max),
                                               ("Wave latency", "frames", latency)]):
        series = {c: [[metric(r) for r in by_size[n].get(c, [])] for n in xs] for c in configs}
        lines(ax, xs, series)
        ax.set_xscale("log")
        if metric is span_max:
            ax.set_yscale("log")   # B0 grows to hundreds of ms while the paced configs stay near 6-10 ms
        else:
            ax.set_ylim(bottom=0)  # linear: B0's and SPP's latencies are 0 or close to it, which a log axis can't show
        ax.set_xticks(xs, [f"{n:,}" for n in xs])
        ax.set_xlabel("actors per wave", color=SECONDARY)
        style(ax, title, unit)
        if metric is span_max:
            ax.axhline(33.3, color=SECONDARY, ls=":", lw=1.2)
    axes[0].legend(frameon=False, fontsize=9)
    fig.text(0.01, 0.01, "Batches " + ", ".join(f"N={n}: {b}" for n, b in sorted(sizes.items())) +
             ".\nBudget 2 ms; dotted line: 33.3 ms. Larger waves use longer warm-up, life and cycle times (Benchmarks README). "
             "Median across runs, [min-max] error bars.", fontsize=8, color=SECONDARY)
    fig.tight_layout(rect=(0, 0.08, 1, 1))
    fig.savefig(os.path.join(MEDIA, "wave_size_scaling.png"), dpi=110)
    plt.close(fig)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--main", required=True)
    parser.add_argument("--budget", required=True)
    parser.add_argument("--sizes", required=True, help="N=BATCH pairs, comma separated")
    args = parser.parse_args()
    os.makedirs(MEDIA, exist_ok=True)
    main_batch, budget_batch = resolve(args.main), resolve(args.budget)
    main_matrix(main_batch)
    budget_sweep(budget_batch, main_batch)
    scaling({int(n): resolve(b) for n, b in (pair.split("=") for pair in args.sizes.split(","))})
    print("charts written to", MEDIA)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
