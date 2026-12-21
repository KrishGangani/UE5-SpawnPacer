"""Draw the architecture overview as a picture (media only; matplotlib): Media/architecture.png.

    python -I Tools/showcase/make_architecture.py

The same boxes and arrows as the diagram in Explanation/02_System_Architecture.md section 5, for the places that cannot
render that diagram (the project PDF, the portfolio folder). If the architecture changes, both change together.
"""
import os

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "Media", "architecture.png"))
CORE, OTHER, INK = "#1F4E79", "#8A94A3", "#222222"

# name: (x, y, width, height, title, lines, colour)
BOXES = {
    "game": (0.3, 6.0, 4.3, 2.3, "Game code", ["RequestSpawn / RequestRelease", "Prewarm, CancelBatch", "OnBatchComplete"], OTHER),
    "sub": (5.5, 4.6, 6.0, 3.7, "USpawnPacerSubsystem", ["once per frame, after every actor tick", "requests in 3 first-in-first-out priority queues",
                                                       "one request = a short list of jobs:", "construct, register each part, finish",
                                                       "pool acquire, pool release, destroy", "telemetry to the CSV profiler"], CORE),
    "sch": (12.4, 6.3, 5.3, 2.0, "FSpawnPacerScheduler", ["plain C++ policy: start a job only if", "spent + predicted cost fits the budget"], CORE),
    "cost": (12.4, 3.4, 5.3, 2.2, "FSpawnCostModel", ["smoothed mean + K x deviation", "per class, stage and component", "(the RFC 6298 estimator)"], CORE),
    "pool": (5.5, 0.5, 6.0, 3.2, "Pool and reset contract", ["park: timers and latent actions cleared,", "ticks off, hidden, no collision",
                                                           "unpark: transform and class defaults restored", "ISpawnPacerPoolable for game state",
                                                           "FSpawnPacerResetVerifier: reused actor", "against a snapshot of its fresh state"], CORE),
    "set": (12.4, 0.5, 5.3, 2.0, "USpawnPacerSettings", ["budget, K, pool caps, split rules", "console variables sp.*"], CORE),
    "eng": (0.3, 2.2, 4.3, 3.2, "Unreal Engine 5.8.4", ["SpawnActor (deferred)", "RegisterComponent", "FinishSpawning (BeginPlay)", "DestroyActor",
                                                       "public API only, one stage per job"], OTHER),
}
# Arrows as point lists (the last segment carries the head), with an optional label at a given place.
ARROWS = [([(4.6, 7.15), (5.5, 7.15)], "requests", (5.05, 7.45)),
          ([(11.5, 7.3), (12.4, 7.3)], "next job", (11.95, 7.6)),
          ([(15.05, 6.3), (15.05, 5.6)], "predict", (15.75, 5.95)),
          ([(8.5, 4.6), (8.5, 3.7)], "", None),
          ([(5.5, 5.0), (4.6, 5.0)], "", None),
          ([(12.4, 1.5), (11.95, 1.5), (11.95, 5.0), (11.5, 5.0)], "", None)]


def main():
    fig, ax = plt.subplots(figsize=(16, 8.2), dpi=120)
    ax.set_xlim(0, 18)
    ax.set_ylim(0, 9.4)
    ax.axis("off")
    ax.text(0.3, 9.0, "SpawnPacer: a job starts only if its predicted cost fits the frame's budget", fontsize=19, weight="bold", color=INK, va="center")
    for x, y, w, h, title, lines, colour in BOXES.values():
        ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.02,rounding_size=0.08", linewidth=2.2, edgecolor=colour, facecolor="white"))
        ax.text(x + w / 2, y + h - 0.38, title, fontsize=14.5, weight="bold", color=colour, ha="center", va="center")
        for i, line in enumerate(lines):
            ax.text(x + w / 2, y + h - 0.86 - 0.38 * i, line, fontsize=10.5, color=INK, ha="center", va="center")
    for points, label, where in ARROWS:
        for start, end in zip(points[:-2], points[1:-1]):
            ax.plot([start[0], end[0]], [start[1], end[1]], color="#333333", lw=1.8, solid_capstyle="round")
        ax.annotate("", xy=points[-1], xytext=points[-2], arrowprops=dict(arrowstyle="-|>", color="#333333", lw=1.8, shrinkA=0, shrinkB=1))
        if label:
            ax.text(where[0], where[1], label, fontsize=9.5, color="#444444", ha="center", va="center")
    ax.text(0.3, 0.12, "Blue: the plugin SpawnPacerCore (C++). The scheduler and the cost model are plain C++ and are unit-tested without a world. "
            "40 automation tests.", fontsize=10.5, color="#444444", va="center")
    fig.savefig(OUT, facecolor="white", bbox_inches="tight", pad_inches=0.25, metadata={"Software": None})
    print("wrote", OUT)


if __name__ == "__main__":
    main()
