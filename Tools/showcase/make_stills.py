"""Collect the Showcase screenshots (media only; plain Python + Pillow + ffmpeg, no engine).

    python -I make_stills.py raw
        Movie Render Queue 4K stills (the SEQ_Stills_<group> sequences rendered with CFG_Still) ->
        Portfolio/Screenshots/Raw/<nn>_<name>.png (full 3840x2160, git-ignored) and
        Media/Screenshots/Raw/<nn>_<name>_web.jpg (1920 px, committed).
    python -I make_stills.py debug VIDEO SECONDS NAME [SECONDS NAME ...]
        Frames of the real-time capture of the packaged build (1920x1080, with stat unitgraph and the sp.Debug lines) ->
        the same two folders. Movie Render Queue cannot show them: see Explanation/08, "Showcase media pipeline".
    python -I make_stills.py compare VIDEO SECONDS_OFF SECONDS_PACED
        Before/after card (two frames of the gameplay video side by side) -> Annotated/09_before_after.
    python -I make_stills.py cover
        The 4:3 part of still 01 used for the upload kit's cover -> _wip/cover_source.png (input of fiverr_kit.json).
    python -I make_stills.py annotated
        Runs Tools/annotate.py on Tools/showcase/annotations.json (full PNGs to Portfolio/Screenshots/Annotated) and copies
        the 1920 px _web.jpg files to Media/Screenshots/Annotated.
Every file is written fresh by Pillow, so no metadata from the renderer is carried over.
"""
import json
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
RENDERS = os.path.join(ROOT, "SpawnPacer", "Saved", "MovieRenders")
FULL = os.path.join(ROOT, "Portfolio", "Screenshots")
WEB = os.path.join(ROOT, "Media", "Screenshots")
FIRST_DEBUG = 13          # the real-time frames are numbered after the 12 rendered stills
# The engine's frame-time graph (stat unitgraph) with its labels in a 1920x1080 real-time frame, read off a captured frame.
GRAPH_CROP = (96, 676, 676, 1024)
# Annotated real-time frames: (raw still, name, kicker, title, note). No number is added: the numbers in the picture are the
# game's own on-screen timings, which are illustrative.
DEBUG_ANNOTATED = (
    ("13_debug_burst", "06_debug_burst_annotated", "Real time  \u00b7  pacing off", "One frame takes the whole wave.",
     "Packaged Showcase build. The spike in the engine's graph is the frame that spawned 400 actors. Timings are illustrative."),
    ("14_debug_paced", "07_debug_paced_annotated", "Real time  \u00b7  SpawnPacer, 2 ms budget", "The same wave, a few actors per frame.",
     "The same run with pacing on: the frame-time line stays flat while the cargo arrives. Timings are illustrative."))


def save_pair(img, kind, stem):
    os.makedirs(os.path.join(FULL, kind), exist_ok=True)
    os.makedirs(os.path.join(WEB, kind), exist_ok=True)
    img = img.convert("RGB")
    img.save(os.path.join(FULL, kind, stem + ".png"), optimize=True)
    web = img.resize((1920, round(img.height * 1920 / img.width)), Image.LANCZOS)
    web.save(os.path.join(WEB, kind, stem + "_web.jpg"), quality=90, subsampling=0)
    print(f"{kind}/{stem}: {img.width}x{img.height}")


def raw():
    data = json.load(open(os.path.join(HERE, "shots.json"), encoding="utf-8"))
    for group in data["stills"]:
        folder = os.path.join(RENDERS, "SEQ_Stills_" + group["name"])
        for i, s in enumerate(group["cams"]):
            # Every still is a 2-frame camera cut; Movie Render Queue names the cuts "no shot(1)", "no shot(2)", ... and the
            # first frame of each cut is the one kept. The camera's name carries its number: "P07_top_down" -> 07_top_down.
            src = os.path.join(folder, f"no shot({i + 1}).{2 * i:04d}.png")
            if os.path.exists(src):      # a group that was not rendered this time keeps the stills it already has
                number, name = s["name"].split("_", 1)
                save_pair(Image.open(src), "Raw", f"{number[1:]}_{name}")


def grab(video, seconds):
    tmp = os.path.join(ROOT, "_wip", "frame.png")
    os.makedirs(os.path.dirname(tmp), exist_ok=True)
    subprocess.check_call(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-ss", f"{float(seconds):.3f}", "-i", video,
                           "-frames:v", "1", tmp])
    return Image.open(tmp).convert("RGB")


def debug(video, pairs):
    for k in range(0, len(pairs), 2):
        save_pair(grab(video, pairs[k]), "Raw", f"{FIRST_DEBUG + k // 2:02d}_{pairs[k + 1]}")


def compare(video, t_off, t_paced):
    """Before/after card from the gameplay capture: a pacing-off frame (taken just after a wave, so the graph holds the
    long frame) beside a SpawnPacer frame taken at the same point of its wave. Each side is the whole frame at a third of
    its size and, under it, the engine's frame-time graph cut from the same frame at nearly its own size. 1440x1080, so it
    also crops to 4:3 cleanly; the top-right corner stays empty for the upload kit's author mark. Nothing is drawn over
    the frames."""
    card = Image.new("RGB", (1440, 1080), (8, 7, 9))
    d = ImageDraw.Draw(card)
    fonts = os.path.join(ROOT, "Tools", "fonts")

    def tracked(x, y, text, f, fill, gap):
        for ch in text:
            d.text((x, y), ch, font=f, fill=fill)
            x += d.textlength(ch, font=f) + gap

    tracked(40, 44, "REAL-TIME CAPTURE  \u00b7  THE SAME WAVE OF 400 ACTORS  \u00b7  ILLUSTRATIVE TIMINGS",
            ImageFont.truetype(os.path.join(fonts, "Inter-Medium.ttf"), 15), (170, 170, 170), 3)
    f = ImageFont.truetype(os.path.join(fonts, "Inter-SemiBold.ttf"), 22)
    small = ImageFont.truetype(os.path.join(fonts, "Inter-Regular.ttf"), 17)
    x0, y0, x1, y1 = GRAPH_CROP
    w = 640
    h = round((y1 - y0) * w / (x1 - x0))
    sides = ((t_off, "PACING OFF: ONE LONG FRAME", "The green line is the frame time. The spike is the frame the wave spawned in."),
             (t_paced, "SPAWNPACER, 2 MS BUDGET", "The same wave, a few actors per frame. The line stays flat."))
    for k, (t, label, note) in enumerate(sides):
        x = 40 + 720 * k                                  # 40 px margin, 640 px wide, 80 px between the two sides
        frame = grab(video, t)
        tracked(x, 110, label, f, (255, 176, 96), 4)
        card.paste(frame.resize((w, 360), Image.LANCZOS), (x, 160))
        card.paste(frame.crop(GRAPH_CROP).resize((w, h), Image.LANCZOS), (x, 544))
        d.text((x, 544 + h + 22), note, font=small, fill=(190, 190, 190))
    save_pair(card, "Annotated", "09_before_after")


def cover():
    """The upload kit's cover uses a 4:3 part of still 01 (2880x2160 of 3840x2160): both ships and the pier, the lit cargo
    along the bottom. The lower half is darkened towards the bottom edge (to 40 % brightness) so the title and the
    numbers read over the cargo; the cover is a designed image, the raw still stays as rendered."""
    out = os.path.join(ROOT, "_wip", "cover_source.png")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    img = np.asarray(Image.open(os.path.join(FULL, "Raw", "01_cove_wide.png")).convert("RGB").crop((480, 0, 3360, 2160)), dtype=np.float32)
    rows = np.linspace(0.0, 1.0, img.shape[0], dtype=np.float32)
    shade = 1.0 - 0.6 * np.clip((rows - 0.42) / 0.5, 0.0, 1.0) ** 1.3
    Image.fromarray(np.clip(img * shade[:, None, None], 0, 255).astype(np.uint8)).save(out)
    print("wrote", out)


def annotated():
    spec = os.path.join(HERE, "annotations.json")
    subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "Tools", "annotate.py"), spec])
    out = os.path.join(HERE, json.load(open(spec, encoding="utf-8"))["out_dir"])
    os.makedirs(os.path.join(WEB, "Annotated"), exist_ok=True)
    for f in os.listdir(out):
        if f.endswith("_web.jpg"):
            shutil.move(os.path.join(out, f), os.path.join(WEB, "Annotated", f))
            print("Annotated/" + f)
    debug_annotated()


def debug_annotated():
    """The two real-time frames get the gameplay video's caption (make_videos.caption), not annotate.py's: that one sits
    bottom-left over a full-width gradient, which is where the engine draws its frame-time graph. This caption starts to
    the right of the graph and leaves it as bright as the game drew it."""
    sys.path.insert(0, HERE)
    import make_videos
    tmp = os.path.join(ROOT, "_wip", "overlay.png")
    mark_font = ImageFont.truetype(os.path.join(ROOT, "Tools", "fonts", "Inter-Medium.ttf"), 14)
    for source, name, kicker, title, note in DEBUG_ANNOTATED:
        make_videos.caption(tmp, kicker, title, note, 1920, 1080, dark=True, left=make_videos.LIVE_LEFT)
        img = Image.alpha_composite(Image.open(os.path.join(FULL, "Raw", source + ".png")).convert("RGBA"), Image.open(tmp))
        d = ImageDraw.Draw(img)
        mark = "KRISH GANGANI  \u00b7  UE5  \u00b7  SPAWNPACER"
        x = 1920 - 95 - sum(d.textlength(ch, font=mark_font) + 3 for ch in mark)
        for ch in mark:
            d.text((x, 55), ch, font=mark_font, fill=(255, 255, 255, 200))
            x += d.textlength(ch, font=mark_font) + 3
        save_pair(img, "Annotated", name)


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd == "raw":
        raw()
    elif cmd == "debug":
        debug(sys.argv[2], sys.argv[3:])
    elif cmd == "compare":
        compare(sys.argv[2], sys.argv[3], sys.argv[4])
    elif cmd == "cover":
        cover()
    elif cmd == "annotated":
        annotated()
    else:
        sys.exit(__doc__)
