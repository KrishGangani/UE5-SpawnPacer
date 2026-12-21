"""Render the Showcase's stills groups and camera moves with Movie Render Queue (media only; one queue job).

    python -I -u Tools/showcase/render_shots.py stills [--config CFG_Still] [--only Full ...]
    python -I -u Tools/showcase/render_shots.py shots  [--config CFG_Final] [--only S2_arrive_high ...]

Every group or shot of Tools/showcase/shots.json is its own run of run_mrq.py (one start of the game per run) with the
director options of its "args", so each one sees the cargo in the state it asks for: everything on the beach, a wave on
its way in, an empty beach. A failure stops at the run that failed; the frames of the runs before it stay on disk.
Output: SpawnPacer/Saved/MovieRenders/SEQ_Stills_<group>/ and SEQ_<shot>/.
"""
import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["stills", "shots"])
    ap.add_argument("--config")
    ap.add_argument("--only", nargs="*")
    args = ap.parse_args()
    data = json.load(open(os.path.join(HERE, "shots.json"), encoding="utf-8"))
    prefix = "SEQ_Stills_" if args.what == "stills" else "SEQ_"
    config = args.config or ("CFG_Still" if args.what == "stills" else "CFG_Final")
    for item in data[args.what]:
        if args.only and item["name"] not in args.only:
            continue
        seq = prefix + item["name"]
        print(f"== {seq} {' '.join(item['args'])}", flush=True)
        code = subprocess.call([sys.executable, "-I", "-u", os.path.join(HERE, "run_mrq.py"), seq, config] + item["args"])
        if code != 0:
            print(f"{seq} failed with exit {code}", flush=True)
            return code
    return 0


if __name__ == "__main__":
    sys.exit(main())
