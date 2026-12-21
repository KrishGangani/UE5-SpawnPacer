"""Assemble the Showcase videos (media only; Pillow + numpy + ffmpeg, no engine).

    python -I make_videos.py cards
        Title card, end card and the caption overlays (Inter, drawn by Pillow) -> Portfolio/Video/_parts/
    python -I make_videos.py retime
        Portfolio/Video/_capture/gameplay_raw.mkv (every frame the game presented, with the time it reached the desktop;
        capture_gameplay.py) -> gameplay_60.mkv: the same frames, in order, at a constant 60 fps, a long frame held for
        its real length, plus gameplay_60.json with the pacing numbers and the wave times on the new time line.
    python -I make_videos.py gameplay
        Portfolio/Video/SpawnPacer_Gameplay_1080p60.mp4: gameplay_60.mkv (1920x1080, 60 fps) with a label for the mode on
        screen (placed at the wave times the game logged) and a note that its numbers are illustrative; ambience only.
        Then counts the repeated frames of the finished file, for the pacing-off part and the SpawnPacer part separately
        (gameplay_repeats.json); the SpawnPacer part must pass the smoothness rule.
    python -I make_videos.py cinematic
        Portfolio/Video/SpawnPacer_Cinematic_4K.mp4: title, the Movie Render Queue shots (3840x2160, 30 fps), two clips of
        the real-time run taken from gameplay_60.mkv (scaled up from 1920x1080, labelled), end card; 0.8 s cross-fades;
        CC0 ambience plus a quiet CC0 music bed.
Both files: H.264 High, yuv420p, +faststart, no metadata (-map_metadata -1, and the muxer's own tags are switched off).
Every number on a card comes from the bench batches (README "Results"); none is computed here.
"""
import json
import os
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)     # python -I leaves the script's folder off the path
import measure_repeats  # noqa: E402  (same folder)
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
FONTS = os.path.join(ROOT, "Tools", "fonts")
VIDEO = os.path.join(ROOT, "Portfolio", "Video")
PARTS = os.path.join(VIDEO, "_parts")
RAW_CAPTURE = os.path.join(VIDEO, "_capture", "gameplay_raw.mkv")     # capture_gameplay.py: the frames with their desktop times
CAPTURE = os.path.join(VIDEO, "_capture", "gameplay_60.mkv")          # retime(): the same frames at a constant 60 fps
GAMEPLAY = os.path.join(VIDEO, "SpawnPacer_Gameplay_1080p60.mp4")
TRIM = 1.2             # seconds dropped from the start of the raw capture (Windows Graphics Capture starts with a stall)
GAMEPLAY_SECONDS = 60  # length of the gameplay video: two waves with pacing off, three paced, three from the pool
HITCH_MS = 45.0        # a captured frame that stayed up this long is a long frame of the game, held for its real length
STALL_MS = 60.0        # with SpawnPacer on, a frame this long means the game or the capture stalled: record again
LABEL_LEAD = 1.0       # the mode label changes this long before the mode's first wave is requested (the beach is empty then)
STAT_BOX = (1670, 214, 1846, 240)   # the "Frame: NN.NN ms" line of stat unit in the 1920x1080 window
LIVE_LEFT = 1440       # the gameplay captions start here (3840-wide units): right of the engine's frame-time graph
RENDERS = os.path.join(ROOT, "SpawnPacer", "Saved", "MovieRenders")
AUDIO = os.path.join(ROOT, "SpawnPacer", "ArtSource", "url")
AMBIENCE = os.path.join(AUDIO, "vistula_waves", "VistulaShort.mp3")
MUSIC = os.path.join(AUDIO, "synthwave_15k", "002_Synthwave_15k.mp3")
ACCENT = (255, 176, 96)
FADE = 0.8
ENCODE_TAIL = ["-map_metadata", "-1", "-fflags", "+bitexact", "-movflags", "+faststart"]
MODES = ("Burst", "Paced", "Pooled")
# The cinematic, in order: ("card", file, seconds) | ("shot", name, seconds used, caption or None) | ("live", mode, lead, seconds, caption)
# 72 s of parts minus 11 cross-fades of 0.8 s = 63.2 s: inside the brief's 60-68 s. S6 uses its first 4 s only: after
# about 3.3 s the camera has slid past the barrel it focuses on (3.2 m, f/2) and the whole frame is soft.
CUT = [("card", "title.png", 4.0),
       ("shot", "S1_empty", 6.5, None),
       ("shot", "S2_arrive_high", 8.0, "cap_arrive_4k.png"),
       ("shot", "S3_arrive_low", 6.0, None),
       ("shot", "S4_glide", 6.5, None),
       ("live", "Burst", 1.6, 5.0, "cap_burst_4k.png"),
       ("live", "Paced", 1.0, 6.0, "cap_paced_4k.png"),
       ("shot", "S5_pier", 6.0, None),
       ("shot", "S6_close", 4.0, None),
       ("shot", "S7_pool", 8.0, "cap_pool_4k.png"),
       ("shot", "S8_hero", 6.0, None),
       ("card", "end.png", 6.0)]


def font(name, size):
    return ImageFont.truetype(os.path.join(FONTS, name), size)


def tracked(d, xy, text, f, fill, tr):
    x, y = xy
    for ch in text:
        d.text((x, y), ch, font=f, fill=fill)
        x += d.textlength(ch, font=f) + tr


def card(path, lines, w=3840, h=2160):
    """lines: (kind, text) drawn top to bottom, left-aligned at a fixed margin, vertically centred as a block."""
    s = w / 3840
    img = Image.new("RGB", (w, h), (8, 7, 9))
    d = ImageDraw.Draw(img)
    styles = {"kicker": (font("Inter-SemiBold.ttf", int(36 * s)), ACCENT, 8, 90),
              "title": (font("InterDisplay-Light.ttf", int(210 * s)), (255, 255, 255), 0, 290),
              "sub": (font("Inter-Regular.ttf", int(58 * s)), (255, 255, 255, 215), 0, 96),
              "fact": (font("InterDisplay-Light.ttf", int(64 * s)), (235, 235, 235), 0, 92),
              "note": (font("Inter-Regular.ttf", int(36 * s)), (170, 170, 170), 0, 60),
              "gap": (None, None, 0, 60),
              "author": (font("Inter-Medium.ttf", int(32 * s)), (190, 190, 190), 7, 60)}
    total = sum(int(styles[k][3] * s) for k, _ in lines)
    x, y = int(300 * s), (h - total) // 2
    for kind, text in lines:
        f, fill, tr, step = styles[kind]
        if f is not None:
            if kind == "kicker":
                d.rectangle([x, y - int(40 * s), x + int(120 * s), y - int(36 * s)], fill=ACCENT)
            if tr:
                tracked(d, (x, y), text.upper(), f, fill, int(tr * s))
            else:
                d.text((x, y), text, font=f, fill=fill)
        y += int(step * s)
    img.save(path)


def caption(path, kicker, title, note, w=3840, h=2160, stat=None, dark=False, left=190):
    """Transparent overlay: a caption at the bottom over a soft gradient, starting `left` (in 3840-wide units) from the left
    edge. stat (1080p overlays only): a small tag and a hairline box round the "Frame:" line of stat unit, so the viewer
    knows which number to watch. dark: a stronger gradient, for the real-time clips (their own debug text is bright).
    With left > 190 the gradient also fades out towards the left, so the engine's frame-time graph in the bottom-left
    corner of the real-time picture stays as bright as the game drew it."""
    s = w / 3840
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    grad = Image.new("L", (1, h), 0)
    for y in range(int(h * 0.62), h):
        t = max(0.0, (y - h * 0.62) / (h * 0.38))
        grad.putpixel((0, y), int((235 if dark else 185) * t ** (1.1 if dark else 1.5)))
    shade = Image.new("RGBA", (w, h), (0, 0, 0, 255))
    alpha = np.asarray(grad.resize((w, h)), dtype=np.float32)
    if left > 190:
        columns = np.arange(w, dtype=np.float32)
        alpha *= np.clip((columns - (left - 120) * s) / (100 * s), 0.0, 1.0)[None, :]
    shade.putalpha(Image.fromarray(alpha.astype(np.uint8)))
    img = Image.alpha_composite(img, shade)
    d = ImageDraw.Draw(img)
    x, y = int(left * s), h - int(430 * s)
    d.rectangle([x, y, x + int(120 * s), y + int(4 * s)], fill=ACCENT + (255,))
    tracked(d, (x, y + int(48 * s)), kicker.upper(), font("Inter-SemiBold.ttf", int(34 * s)), (255, 255, 255, 220), int(7 * s))
    d.text((x, y + int(110 * s)), title, font=font("InterDisplay-Light.ttf", int(110 * s)), fill=(255, 255, 255, 255))
    d.text((x, y + int(260 * s)), note, font=font("Inter-Regular.ttf", int(36 * s)), fill=(255, 255, 255, 170))
    if stat:
        box = STAT_BOX      # stat unit draws "Frame:" at a fixed place in a 1920x1080 window (measured on a captured frame)
        d.rectangle(box, outline=ACCENT + (255,), width=2)
        f = font("Inter-SemiBold.ttf", 15)
        tw = sum(d.textlength(c, font=f) for c in stat.upper()) + 2 * (len(stat) - 1)
        d.rectangle([box[0] - 26 - tw, box[1], box[0] - 4, box[3]], fill=(0, 0, 0, 170))     # a dark plate: the tag sits over bright cargo
        tracked(d, (box[0] - 15 - tw, box[1] + 4), stat.upper(), f, ACCENT + (255,), 2)
    img.save(path)


def cards():
    os.makedirs(PARTS, exist_ok=True)
    card(os.path.join(PARTS, "title.png"), [
        ("kicker", "Project 02  \u00b7  Unreal Engine 5.8  \u00b7  C++"), ("title", "SpawnPacer"),
        ("sub", "Hitch-free content entry: a frame budget for spawning"), ("gap", ""), ("author", "Krish Gangani")])
    card(os.path.join(PARTS, "end.png"), [
        ("kicker", "Measured on the bench map"), ("title", "SpawnPacer"),
        ("fact", "Worst frame while a wave enters: 80.94 ms unpaced, 7.13 ms paced"),
        ("fact", "Frames over 33.3 ms: 18 unpaced, 0 with SpawnPacer"),
        ("fact", "10,000 pool reuse cycles verified, 0 leaks"),
        ("note", "Packaged Development build, bench batches. The cove scene is for show; it is not a benchmark."),
        ("note", "Art: Poly Haven (CC0)  \u00b7  Music: The Cynic Project (CC0)  \u00b7  Ambience: RandomMind (CC0)"),
        ("gap", ""), ("author", "Krish Gangani")])
    slow = "Movie render. The arrival is slowed for the camera with a smaller budget; its timing is illustrative."
    caption(os.path.join(PARTS, "cap_arrive_4k.png"), "One wave  \u00b7  400 actors requested in one frame",
            "SpawnPacer brings them in a few per frame.", slow)
    caption(os.path.join(PARTS, "cap_pool_4k.png"), "Actor pool  \u00b7  park and reuse",
            "The wave leaves, parks, and comes back.", "Movie render. A parked actor is reset before it is reused; nothing is spawned for the second wave.")
    live4k = "Real-time capture of the packaged build, scaled from 1080p. On-screen timings are illustrative."
    caption(os.path.join(PARTS, "cap_burst_4k.png"), "Real time  \u00b7  pacing off",
            "The whole wave lands in one frame: a hitch.", live4k, dark=True, left=LIVE_LEFT)
    caption(os.path.join(PARTS, "cap_paced_4k.png"), "Real time  \u00b7  SpawnPacer, 2 ms budget",
            "The same wave, spread over many frames.", live4k, dark=True, left=LIVE_LEFT)
    note = "Real-time capture of the packaged build. On-screen timings are illustrative; headline numbers come from the bench."
    caption(os.path.join(PARTS, "cap_Burst_1080.png"), "Pacing off  \u00b7  sp.Enabled 0  \u00b7  the long frames are real",
            "400 actors spawn in the frame that asks for them.", note, 1920, 1080, stat="frame time: hitch on every wave", dark=True, left=LIVE_LEFT)
    caption(os.path.join(PARTS, "cap_Paced_1080.png"), "SpawnPacer  \u00b7  2 ms budget  \u00b7  spawn path",
            "The same wave, spread over many frames.", note, 1920, 1080, stat="frame time: flat", dark=True, left=LIVE_LEFT)
    caption(os.path.join(PARTS, "cap_Pooled_1080.png"), "SpawnPacer  \u00b7  2 ms budget  \u00b7  actor pool",
            "Parked actors come back. Nothing is spawned.", note, 1920, 1080, stat="frame time: flat", dark=True, left=LIVE_LEFT)
    print("cards written to", PARTS)


def mode_intervals(meta):
    """[(start, end, mode)] on the time line of meta["events"]: a mode's label starts LABEL_LEAD before its first wave is
    requested and lasts until the next mode's label starts."""
    key = "seconds" if "frames" in meta else "capture_seconds"
    first = {}
    for e in meta["events"]:
        if e["kind"] == "requested" and e[key] is not None and e[key] >= 0.0:
            first.setdefault(e["mode"], e[key])
    starts = sorted((max(0.0, t - LABEL_LEAD), m) for m, t in first.items())
    # The recording starts inside the mode of the first recorded wave, whatever was logged before it.
    starts[0] = (0.0, starts[0][1])
    end = meta["seconds"] if "frames" in meta else 1e9
    return [(t, starts[i + 1][0] if i + 1 < len(starts) else end, m) for i, (t, m) in enumerate(starts)]


def retime():
    """gameplay_raw.mkv holds every frame the game presented, once, stamped with the time it reached the desktop. The desktop
    is composed at the display's 165 Hz, so those times are multiples of 6.06 ms: a frame of the 60 fps game stays up for 1 to
    5 refreshes (6 to 30 ms), 16.7 ms on average. Sampling that at a fixed 60 Hz clock (ffmpeg's fps filter) repeats one
    frame and drops another every time two of them land in the same 16.7 ms slot, although the game made 60 frames every
    second. So the frames are kept in order, one per 1/60 s: each rendered frame is shown for the game's own time step
    (t.MaxFPS 60). Nothing is interpolated or dropped.
    The exception is the point of this project: a frame that stayed up for HITCH_MS or more is a long frame of the game (a
    whole wave spawned in it), and it is held for its real length, rounded to 1/60 s. With pacing off those frames are
    expected and the on-screen label says so. With SpawnPacer on, a frame of STALL_MS or more stops the script (record
    again); the json lists every held frame with its length and the mode it fell in.
    Checks: a frame equal to the one before it would be skipped (the count is in the json). The json also keeps the pacing
    numbers and the wave times on the new time line (the game log's times, moved onto the capture's clock: see below)."""
    raw_meta = json.load(open(os.path.splitext(RAW_CAPTURE)[0] + ".json", encoding="utf-8"))
    pts = sorted(float(x) for x in subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "packet=pts_time", "-of", "csv=p=0", RAW_CAPTURE],
        capture_output=True, text=True, check=True).stdout.split())
    diffs, _ = measure_repeats.frame_differences(RAW_CAPTURE)
    if len(diffs) + 1 != len(pts):
        sys.exit(f"{len(pts)} packets but {len(diffs) + 1} decoded frames")
    start_pts = pts[0]
    pts = np.array(pts) - start_pts
    new = np.concatenate([[True], diffs >= 0.1])
    keep = np.flatnonzero(new & (pts >= TRIM))
    gaps = np.diff(pts[keep]) * 1000.0                          # how long each kept frame stayed up
    hold = np.where(gaps >= HITCH_MS, np.rint(gaps * 60.0 / 1000.0).astype(int), 1)
    # The log's clock against the capture's: capture_gameplay.py notes the time just before it starts ffmpeg, and the first
    # captured frame comes a little later (ffmpeg and the capture session start up). The pacing-off waves give the
    # difference: each one's long frame is on screen from the moment the wave is requested. Median over those waves.
    long_at = pts[keep][:-1][gaps >= HITCH_MS]
    long_ms = gaps[gaps >= HITCH_MS]
    offsets = []
    for e in raw_meta["events"]:
        if e["kind"] == "requested" and e["mode"] == "Burst" and e["capture_seconds"] > TRIM:
            near = [(ms, e["capture_seconds"] - at) for at, ms in zip(long_at, long_ms) if -0.3 <= e["capture_seconds"] - at <= 2.5]
            if near:
                offsets.append(max(near)[1])
    if not offsets:
        sys.exit("no long frame at a pacing-off wave: the log's clock cannot be set against the capture")
    clock_offset = float(np.median(offsets))
    for e in raw_meta["events"]:
        e["capture_seconds"] = round(e["capture_seconds"] - clock_offset, 3)
    first_out = np.concatenate([[0], np.cumsum(hold)])          # the output frame each kept frame starts at
    wanted = GAMEPLAY_SECONDS * 60
    if first_out[-1] < wanted:
        sys.exit(f"only {first_out[-1]} output frames after the first {TRIM} s; {wanted} needed")
    used = int(np.searchsorted(first_out, wanted, side="left"))  # kept frames that are written
    keep, gaps, hold = keep[:used], gaps[:used], hold[:used]
    hold[-1] = wanted - first_out[used - 1]
    t0 = pts[keep[0]]

    def out_seconds(capture_seconds):
        """A moment of the capture on the new time line: the first written frame shown at or after it."""
        return round(float(first_out[min(used - 1, int((pts[keep] < capture_seconds).sum()))]) / 60.0, 3)

    events = [dict(e, seconds=out_seconds(e["capture_seconds"]) if pts[keep[0]] <= e["capture_seconds"] <= pts[keep[-1]] else None)
              for e in raw_meta["events"]]
    for e in events:           # a wave requested just before the first frame still names the mode the video starts in
        if e["seconds"] is None and e["capture_seconds"] < pts[keep[0]]:
            e["seconds"] = -1.0
    meta = {"frames": wanted, "seconds": wanted / 60.0, "events": events}
    intervals = mode_intervals(meta)
    held = []
    for i in np.flatnonzero(gaps >= HITCH_MS):
        t = float(first_out[i]) / 60.0
        mode = next(m for a, b, m in intervals if a <= t < b)
        held.append({"seconds": round(t, 3), "ms": round(float(gaps[i]), 1), "frames_held": int(hold[i]), "mode": mode})
    stalls = [h for h in held if h["mode"] != "Burst" and h["ms"] >= STALL_MS]
    normal = gaps[gaps < HITCH_MS]
    refresh_ms = 1000.0 / raw_meta["capture_hz"]
    refreshes = np.rint(normal / refresh_ms).astype(int)
    real = float(pts[keep[-1]] - t0)
    per_second = [int(((pts[keep] >= t0 + k) & (pts[keep] < t0 + k + 1)).sum()) for k in range(int(real))]
    meta.update({"source": os.path.basename(RAW_CAPTURE), "capture_hz": raw_meta["capture_hz"],
                 "log_clock_minus_capture_clock_seconds": round(clock_offset, 3),
                 "captured_frames": int(len(pts)), "repeated_frames_skipped": int((~new[keep[0]:keep[-1] + 1]).sum()),
                 "trim_seconds": TRIM, "game_frames_written": used, "real_seconds": round(real + 1 / 60.0, 3),
                 "game_frames_per_real_second_min_max": [min(per_second), max(per_second)],
                 "refreshes_on_screen": {str(int(k)): int((refreshes == k).sum()) for k in np.unique(refreshes)},
                 "normal_gap_ms_mean_p99_max": [round(float(normal.mean()), 2), round(float(np.percentile(normal, 99)), 2),
                                                round(float(normal.max()), 2)],
                 "held_frames": held, "modes": [{"start": a, "end": b, "mode": m} for a, b, m in intervals]})
    print(json.dumps(meta, indent=1), flush=True)
    if stalls:
        sys.exit(f"long frames with SpawnPacer on: {stalls}: record again")

    size = 1920 * 1080 * 3 // 2              # one yuv420p frame
    dec = subprocess.Popen(["ffmpeg", "-v", "error", "-i", RAW_CAPTURE, "-an", "-fps_mode", "passthrough", "-pix_fmt", "yuv420p",
                            "-f", "rawvideo", "-"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    enc = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "yuv420p", "-s", "1920x1080",
                            "-framerate", "60", "-i", "-", "-c:v", "libx264", "-preset", "fast", "-crf", "10",
                            "-pix_fmt", "yuv420p", "-map_metadata", "-1", CAPTURE], stdin=subprocess.PIPE)
    times = {int(k): int(n) for k, n in zip(keep, hold)}
    index = 0
    while True:
        frame = dec.stdout.read(size)
        if len(frame) < size:
            break
        for _ in range(times.get(index, 0)):
            enc.stdin.write(frame)
        index += 1
    enc.stdin.close()
    if dec.wait() != 0 or enc.wait() != 0:
        sys.exit("ffmpeg failed")
    json.dump(meta, open(os.path.splitext(CAPTURE)[0] + ".json", "w", encoding="utf-8"), indent=1)
    print("wrote", CAPTURE, flush=True)


def run(cmd):
    print(" ".join(cmd), flush=True)
    subprocess.check_call(cmd)


def capture_meta():
    return json.load(open(os.path.splitext(CAPTURE)[0] + ".json", encoding="utf-8"))


def repeats(path, intervals):
    """Repeated frames of the finished file, for the pacing-off part and the SpawnPacer part separately (the first and last
    second are left out: the fades). The SpawnPacer part must keep the smoothness rule: under 2 % and no run of 3."""
    diffs, fps = measure_repeats.frame_differences(path)
    repeat = diffs < 0.1
    out = {"video": os.path.basename(path), "threshold": 0.1, "parts": {}}
    for name, wanted in (("pacing_off", ("Burst",)), ("spawnpacer", ("Paced", "Pooled"))):
        frames = repeated = longest = 0
        for a, b, m in intervals:
            if m in wanted:
                lo, hi = int(max(a, 1.0) * fps), int(min(b, len(diffs) / fps - 1.0) * fps)
                part = repeat[lo:hi]
                frames += len(part)
                repeated += int(part.sum())
                run_length = 0
                for r in part:
                    run_length = run_length + 1 if r else 0
                    longest = max(longest, run_length)
        out["parts"][name] = {"frames": frames, "repeated_frames": repeated,
                              "repeated_percent": round(100.0 * repeated / max(1, frames), 3), "longest_run": longest}
    part = out["parts"]["spawnpacer"]
    out["spawnpacer_pass"] = part["repeated_percent"] < 2.0 and part["longest_run"] < 3
    return out


def gameplay():
    meta = capture_meta()
    intervals = [(m["start"], m["end"], m["mode"]) for m in meta["modes"]]
    total = meta["seconds"]
    inputs, chain, prev = ["-i", CAPTURE], ["[0:v]setsar=1[b0]"], "b0"
    for k, mode in enumerate(MODES):
        inputs.extend(["-loop", "1", "-framerate", "60", "-i", os.path.join(PARTS, f"cap_{mode}_1080.png")])
        enable = "+".join(f"between(t,{a:.3f},{b - 1 / 120:.3f})" for a, b, m in intervals if m == mode) or "0"
        chain.append(f"[{k + 1}:v]format=rgba[o{k}];[{prev}][o{k}]overlay=0:0:enable='{enable}'[b{k + 1}]")
        prev = f"b{k + 1}"
    chain.append(f"[{prev}]fade=t=in:d=0.5,fade=t=out:st={total - 1:.3f}:d=1,format=yuv420p[vout]")
    chain.append(f"[{len(MODES) + 1}:a]atrim=0:{total:.3f},volume=0.6,afade=t=in:d=2,afade=t=out:st={total - 3:.3f}:d=3[aout]")
    run(["ffmpeg", "-hide_banner", "-y", *inputs, "-ss", "60", "-i", AMBIENCE, "-filter_complex", ";".join(chain),
         "-map", "[vout]", "-map", "[aout]",
         "-c:v", "libx264", "-profile:v", "high", "-preset", "slow", "-crf", "17", "-pix_fmt", "yuv420p", "-r", "60",
         "-c:a", "aac", "-b:a", "192k", "-ar", "48000", "-t", f"{total:.3f}", *ENCODE_TAIL, GAMEPLAY])
    result = repeats(GAMEPLAY, intervals)
    print(json.dumps(result, indent=1), flush=True)
    json.dump(result, open(os.path.join(VIDEO, "_capture", "gameplay_repeats.json"), "w", encoding="utf-8"), indent=1)
    if not result["spawnpacer_pass"]:
        sys.exit("the SpawnPacer part fails the smoothness rule")


def cinematic():
    meta = capture_meta()
    norm = "fps=30,scale=3840:2160:flags=lanczos,format=yuv420p,setsar=1,settb=AVTB"
    inputs, chains, durations, labels = [], [], [], []
    idx = 0

    def overlay_input(name, seconds):
        inputs.extend(["-loop", "1", "-framerate", "30", "-t", str(seconds), "-i", os.path.join(PARTS, name)])

    for k, item in enumerate(CUT):
        kind, seconds = item[0], item[2] if item[0] != "live" else item[3]
        if kind == "card":
            inputs.extend(["-loop", "1", "-framerate", "30", "-t", str(seconds), "-i", os.path.join(PARTS, item[1])])
            cap = None
        elif kind == "shot":
            d = os.path.join(RENDERS, "SEQ_" + item[1])
            pngs = sorted(f for f in os.listdir(d) if f.endswith(".png"))
            # Movie Render Queue names the frames of a sequence with one camera cut "no shot.NNNN.png".
            stem = pngs[0].rsplit(".", 2)[0]
            if len(pngs) < seconds * 30:
                sys.exit(f"SEQ_{item[1]}: {len(pngs)} frames, {seconds * 30:.0f} needed")
            inputs.extend(["-framerate", "30", "-start_number", "0", "-t", str(seconds), "-i", os.path.join(d, stem + ".%04d.png")])
            cap = item[3]
        else:
            # The first recorded wave of the mode that was requested at least `lead` seconds into the video.
            t = next(e["seconds"] for e in meta["events"]
                     if e["kind"] == "requested" and e["mode"] == item[1] and e["seconds"] is not None and e["seconds"] >= item[2])
            inputs.extend(["-ss", f"{t - item[2]:.3f}", "-t", str(seconds), "-i", CAPTURE])
            cap = item[4]
        if cap:
            overlay_input(cap, seconds)
            chains.append(f"[{idx}:v]{norm}[c{k}];[{idx + 1}:v]format=rgba,scale=3840:2160,fade=t=in:st=0.6:d=0.6:alpha=1,"
                          f"fade=t=out:st={seconds - 1.2:.2f}:d=0.6:alpha=1[o{k}];"
                          f"[c{k}][o{k}]overlay=0:0:format=auto,format=yuv420p,settb=AVTB[v{k}]")
            idx += 2
        else:
            chains.append(f"[{idx}:v]{norm}[v{k}]")
            idx += 1
        durations.append(seconds)
        labels.append(f"v{k}")
    prev, offset = labels[0], 0.0
    for k in range(1, len(labels)):
        offset += durations[k - 1] - FADE
        out = f"x{k}"
        chains.append(f"[{prev}][{labels[k]}]xfade=transition=fade:duration={FADE}:offset={offset:.3f}[{out}]")
        prev = out
    total = sum(durations) - FADE * (len(durations) - 1)
    chains.append(f"[{prev}]fade=t=in:d=1.0,fade=t=out:st={total - 1.5:.3f}:d=1.5[vout]")
    a, m = idx, idx + 1
    inputs.extend(["-ss", "20", "-i", AMBIENCE, "-i", MUSIC])
    chains.append(f"[{a}:a]atrim=0:{total:.3f},volume=0.5,afade=t=in:d=2,afade=t=out:st={total - 3:.3f}:d=3[amb];"
                  f"[{m}:a]atrim=0:{total:.3f},volume=0.3,afade=t=in:d=3,afade=t=out:st={total - 4:.3f}:d=4[mus];"
                  f"[amb][mus]amix=inputs=2:normalize=0,alimiter=limit=0.9[aout]")
    out = os.path.join(VIDEO, "SpawnPacer_Cinematic_4K.mp4")
    print(f"cinematic: {total:.2f} s", flush=True)
    run(["ffmpeg", "-hide_banner", "-y", *inputs, "-filter_complex", ";".join(chains), "-map", "[vout]", "-map", "[aout]",
         "-c:v", "libx264", "-profile:v", "high", "-preset", "slow", "-crf", "17", "-pix_fmt", "yuv420p", "-r", "30",
         "-c:a", "aac", "-b:a", "256k", "-ar", "48000", "-t", f"{total:.3f}", *ENCODE_TAIL, out])


if __name__ == "__main__":
    {"cards": cards, "retime": retime, "gameplay": gameplay, "cinematic": cinematic}.get(sys.argv[1] if len(sys.argv) > 1 else "",
                                                                             lambda: sys.exit(__doc__))()
