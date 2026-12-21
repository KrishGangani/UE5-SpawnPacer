"""Count repeated (stuck) frames in a video: the smoothness check of the gameplay recording (media only; ffmpeg + numpy).

    python -I measure_repeats.py VIDEO [--threshold 0.1] [--json OUT.json]

Every frame is decoded by ffmpeg to 480x270 greyscale and compared with the frame before it: the mean absolute difference
of the pixel values (0 to 255). A frame the game really rendered differs from the last one everywhere (the camera moves,
the frame-time graph scrolls, the film grain changes), while a frame the recorder repeated differs only by encoder noise. The values
split into two groups with a wide gap between them; the script prints the largest "repeat" value and the smallest "new"
value, so the threshold can be checked instead of trusted.
Reports: frames, repeated frames and their share, the longest run of repeats, and the new frames per second.
The owner's rule for the gameplay recording: under 2 % repeated frames and no run of 3 or more. Exit 1 if it fails.
"""
import argparse
import json
import subprocess
import sys

import numpy as np

W, H = 480, 270


def frame_differences(path):
    """Mean absolute difference of each frame against the one before it (the first frame has none), and the frame rate."""
    rate = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=r_frame_rate",
                           "-of", "csv=p=0", path], capture_output=True, text=True, check=True).stdout.strip()
    num, den = (int(x) for x in rate.split("/"))
    proc = subprocess.Popen(["ffmpeg", "-v", "error", "-i", path, "-an", "-vf", f"scale={W}:{H}:flags=area,format=gray",
                             "-fps_mode", "passthrough", "-f", "rawvideo", "-"], stdout=subprocess.PIPE)
    diffs, prev = [], None
    while True:
        buf = proc.stdout.read(W * H)
        if len(buf) < W * H:
            break
        cur = np.frombuffer(buf, dtype=np.uint8).astype(np.int16)
        if prev is not None:
            diffs.append(float(np.abs(cur - prev).mean()))
        prev = cur
    proc.wait()
    return np.array(diffs), num / den


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("video")
    ap.add_argument("--threshold", type=float, default=0.1)
    ap.add_argument("--json")
    args = ap.parse_args()
    diffs, fps = frame_differences(args.video)
    repeat = diffs < args.threshold
    longest = run = 0
    runs = {}
    for r in repeat:
        if r:
            run += 1
        elif run:
            runs[run] = runs.get(run, 0) + 1
            longest, run = max(longest, run), 0
    if run:
        runs[run] = runs.get(run, 0) + 1
        longest = max(longest, run)
    frames = len(diffs) + 1
    share = 100.0 * int(repeat.sum()) / frames
    result = {"video": args.video.replace("\\", "/").rsplit("/", 1)[-1], "frames": frames, "fps": round(fps, 3),
              "repeated_frames": int(repeat.sum()), "repeated_percent": round(share, 3), "longest_run": longest,
              "runs_by_length": {str(k): v for k, v in sorted(runs.items())},
              "new_frames_per_second": round((frames - int(repeat.sum())) / (frames / fps), 2),
              "threshold": args.threshold,
              "largest_repeat_difference": round(float(diffs[repeat].max()), 4) if repeat.any() else None,
              "smallest_new_difference": round(float(diffs[~repeat].min()), 4) if (~repeat).any() else None,
              "median_new_difference": round(float(np.median(diffs[~repeat])), 4) if (~repeat).any() else None}
    result["pass"] = share < 2.0 and longest < 3
    print(json.dumps(result, indent=1))
    if args.json:
        json.dump(result, open(args.json, "w"), indent=1)
    return 0 if result["pass"] else 1


if __name__ == "__main__":
    sys.exit(main())
