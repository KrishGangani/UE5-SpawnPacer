"""Build and check the per-project upload kit: 4 images at 1024x768, one video under 50 MB, a PDF, the listing text.

    python -I fiverr_kit.py images kit.json     # 4 x 1024x768 PNG (image 1 = the cover with project details)
    python -I fiverr_kit.py video  in.mp4 out.mp4 [--max-mb 48] [--max-seconds 70]
    python -I fiverr_kit.py doc    Project_Explained.md out.pdf
    python -I fiverr_kit.py text   Fiverr_Portfolio.txt
    python -I fiverr_kit.py check  <kit folder>  # verifies every limit; exit 1 on any miss

kit.json (paths relative to the json file):
  {"project": "UpdateBudget", "accent": "#F2B366", "out_dir": "Portfolio/Fiverr",
   "images": [
     {"input": "Portfolio/Screenshots/Raw/01_waterline.png", "name": "01_cover", "focus": [0.5, 0.55],
      "kicker": "Unreal Engine 5 · C++ · Performance", "title": "UpdateBudget",
      "subtitle": "A frame-time budget for gameplay logic",
      "metrics": [{"value": "16.98 > 3.93 ms", "label": "game thread, 4,000 agents"}, ...]},
     {"input": "...", "name": "02_...", "focus": [0.5, 0.5], "caption": "one short line (optional)"}, ...]}
Fiverr_Portfolio.txt:  line 1 "TITLE: ..." (under 50 characters), then "DESCRIPTION:" and the text (under 1200 characters).
Metric values must be copied from measured bench results; nothing here computes them.
"""
import json
import os
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONTS = os.path.join(HERE, "fonts")
AUTHOR = "KRISH GANGANI"
W, H, SS = 1024, 768, 2          # final size; SS = supersampling factor (drawn at 2x, then reduced)
TITLE_MAX, DESC_MAX = 50, 1200   # both limits are "under", so the text must be shorter than these
BROWSERS = [r"C:\Program Files\Google\Chrome\Application\chrome.exe",
            r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"]


def font(name, size):
    return ImageFont.truetype(os.path.join(FONTS, name), size)


def tracked(draw, xy, text, f, fill, tracking):
    x, y = xy
    for ch in text:
        draw.text((x, y), ch, font=f, fill=fill)
        x += draw.textlength(ch, font=f) + tracking
    return x


def tracked_w(draw, text, f, tracking):
    return sum(draw.textlength(c, font=f) for c in text) + tracking * max(len(text) - 1, 0)


def crop_43(img, focus):
    """Largest 4:3 crop of img centred on focus (fractions of width/height), then resized to the working size."""
    w, h = img.size
    cw, ch = (h * 4 // 3, h) if w * 3 >= h * 4 else (w, w * 3 // 4)
    x = min(max(int(focus[0] * w - cw / 2), 0), w - cw)
    y = min(max(int(focus[1] * h - ch / 2), 0), h - ch)
    return img.crop((x, y, x + cw, y + ch)).resize((W * SS, H * SS), Image.LANCZOS)


def shade(size, frac, strength, bottom=True):
    w, h = size
    col = Image.new("L", (1, h), 0)
    n = int(h * frac)
    for i in range(n):
        t = (i + 1) / n
        y = h - n + i if bottom else n - 1 - i
        col.putpixel((0, y), int(strength * t ** 1.5))
    layer = Image.new("RGBA", size, (0, 0, 0, 255))
    layer.putalpha(col.resize(size))
    return layer


def rgb(hexcode):
    hexcode = hexcode.lstrip("#")
    return tuple(int(hexcode[i:i + 2], 16) for i in (0, 2, 4))


def fit_font(draw, text, name, size, max_w):
    f = font(name, size)
    while draw.textlength(text, font=f) > max_w and size > 20:
        size -= 2
        f = font(name, size)
    return f


def compose(spec, shot, accent):
    s = SS
    img = crop_43(Image.open(shot["input"]).convert("RGB"), shot.get("focus", [0.5, 0.5])).convert("RGBA")
    d = ImageDraw.Draw(img)
    white, soft, dim = (255, 255, 255, 255), (255, 255, 255, 220), (255, 255, 255, 165)
    m = 56 * s
    is_cover = "title" in shot
    if is_cover or shot.get("caption"):
        img = Image.alpha_composite(img, shade(img.size, 0.70 if is_cover else 0.30, 235 if is_cover else 190))
        img = Image.alpha_composite(img, shade(img.size, 0.16, 110, bottom=False))
        d = ImageDraw.Draw(img)

    f_mark = font("Inter-Medium.ttf", 11 * s)
    mark = f"{AUTHOR}  ·  UNREAL ENGINE 5"
    tracked(d, (W * s - m - tracked_w(d, mark, f_mark, 3 * s), 34 * s), mark, f_mark, dim, 3 * s)

    if is_cover:
        metrics = shot.get("metrics", [])
        f_val, f_lab = font("InterDisplay-Light.ttf", 30 * s), font("Inter-Medium.ttf", 10 * s)
        y = H * s - m - (58 * s if metrics else 0)
        if metrics:                                                    # metric row along the bottom
            x = m
            for it in metrics:
                d.text((x, y), it["value"], font=f_val, fill=white)
                tracked(d, (x, y + 42 * s), it["label"].upper(), f_lab, dim, 2 * s)
                x += max(d.textlength(it["value"], font=f_val), tracked_w(d, it["label"].upper(), f_lab, 2 * s)) + 44 * s
            y -= 26 * s
            d.rectangle([m, y, W * s - m, y + max(s // 2, 1)], fill=(255, 255, 255, 70))  # hairline
            y -= 22 * s
        f_sub = fit_font(d, shot.get("subtitle", ""), "Inter-Regular.ttf", 21 * s, W * s - 2 * m)
        f_title = fit_font(d, shot["title"], "InterDisplay-Light.ttf", 84 * s, W * s - 2 * m)
        y -= f_sub.size + 6 * s
        d.text((m, y), shot.get("subtitle", ""), font=f_sub, fill=soft)
        y -= f_title.size + 16 * s
        d.text((m - 3 * s, y), shot["title"], font=f_title, fill=white)
        y -= 34 * s
        tracked(d, (m, y), shot.get("kicker", "").upper(), font("Inter-SemiBold.ttf", 12 * s), soft, 3 * s)
        y -= 20 * s
        d.rectangle([m, y, m + 44 * s, y + 2 * s], fill=rgb(accent) + (255,))
    elif shot.get("caption"):
        f_cap = fit_font(d, shot["caption"], "Inter-Regular.ttf", 19 * s, W * s - 2 * m)
        y = H * s - m - f_cap.size
        d.text((m, y), shot["caption"], font=f_cap, fill=white)
        d.rectangle([m, y - 18 * s, m + 44 * s, y - 16 * s], fill=rgb(accent) + (255,))
    return img.convert("RGB").resize((W, H), Image.LANCZOS)


def cmd_images(path):
    spec = json.load(open(path, encoding="utf-8"))
    base = os.path.dirname(os.path.abspath(path))
    out = os.path.join(base, spec["out_dir"])
    os.makedirs(out, exist_ok=True)
    if len(spec["images"]) != 4 or "title" not in spec["images"][0]:
        raise SystemExit("need exactly 4 images, and image 1 must be the cover (with a title)")
    for shot in spec["images"]:
        shot["input"] = os.path.join(base, shot["input"])
        compose(spec, shot, spec.get("accent", "#FFFFFF")).save(os.path.join(out, shot["name"] + "_1024x768.png"), optimize=True)
        print("wrote", shot["name"])


def probe(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                          "stream=width,height,r_frame_rate:format=duration,size", "-of", "json", path],
                         capture_output=True, text=True, check=True).stdout
    j = json.loads(out)
    return j["streams"][0], float(j["format"]["duration"]), int(j["format"]["size"])


def cmd_video(src, dst, max_mb=48.0, max_seconds=70.0):
    """Two-pass H.264 at the bitrate that lands just under max_mb: the best quality the size limit allows."""
    stream, dur, _ = probe(src)
    if dur >= max_seconds:
        raise SystemExit(f"{src}: {dur:.1f} s is not under {max_seconds} s; cut it first")
    audio_k = 192
    video_k = int(max_mb * 8000 / dur - audio_k - 30)            # kbit/s; 30 kbit/s kept for container overhead
    vf = "scale=1920:1080:flags=lanczos" if int(stream["height"]) > 1080 else "null"
    common = ["ffmpeg", "-v", "error", "-y", "-i", src, "-map_metadata", "-1", "-vf", vf, "-c:v", "libx264",
              "-preset", "slow", "-profile:v", "high", "-pix_fmt", "yuv420p", "-b:v", f"{video_k}k"]
    log = os.path.join(tempfile.mkdtemp(), "x264pass")           # a temp folder without spaces in its path
    subprocess.run(common + ["-pass", "1", "-passlogfile", log, "-an", "-f", "null", "NUL"], check=True)
    subprocess.run(common + ["-pass", "2", "-passlogfile", log, "-c:a", "aac", "-b:a", f"{audio_k}k",
                             "-movflags", "+faststart", "-fflags", "+bitexact", "-flags:v", "+bitexact", "-flags:a", "+bitexact",
                             dst], check=True)   # bitexact: no encoder/muxer name is written into the file
    s2, d2, size = probe(dst)
    print(f"{dst}: {s2['width']}x{s2['height']} {s2['r_frame_rate']} fps, {d2:.1f} s, {size / 1e6:.1f} MB, video {video_k} kbit/s")
    if size >= 50_000_000:
        raise SystemExit("still 50 MB or more: lower --max-mb")


CSS = """
@font-face{font-family:Inter;src:url('file:///FONTS/Inter-Regular.ttf');font-weight:400}
@font-face{font-family:Inter;src:url('file:///FONTS/Inter-SemiBold.ttf');font-weight:600}
@font-face{font-family:InterD;src:url('file:///FONTS/InterDisplay-Light.ttf');font-weight:300}
@page{size:A4;margin:20mm 18mm}
body{font-family:Inter,Segoe UI,sans-serif;font-size:10.5pt;line-height:1.55;color:#1b1d22}
h1{font-family:InterD,Inter;font-weight:300;font-size:30pt;margin:0 0 4pt;letter-spacing:-.5pt}
h2{font-size:13.5pt;font-weight:600;margin:20pt 0 6pt;padding-top:8pt;border-top:1px solid #d9dce3;break-after:avoid}
h3{font-size:11pt;font-weight:600;margin:12pt 0 4pt;break-after:avoid}
p,li{orphans:3;widows:3} img{max-width:100%;border-radius:3px;margin:6pt 0}
table{border-collapse:collapse;width:100%;font-size:9.5pt;margin:8pt 0;break-inside:avoid}
th,td{border-bottom:1px solid #e1e4ea;padding:5pt 7pt;text-align:left;vertical-align:top}
th{font-weight:600;border-bottom:1.5px solid #9aa1ad}
code{font-family:Consolas,monospace;font-size:9pt;background:#f1f3f6;padding:1px 3px;border-radius:2px}
pre{background:#f1f3f6;padding:8pt;border-radius:3px;font-size:8.8pt;white-space:pre-wrap;break-inside:avoid}
pre code{background:none;padding:0} blockquote{margin:8pt 0;padding:2pt 12pt;border-left:3px solid #c9ced8;color:#454a55}
a{color:#1f5fbf;text-decoration:none}
"""


def cmd_doc(md_path, pdf_path):
    import markdown
    md_path, pdf_path = os.path.abspath(md_path), os.path.abspath(pdf_path)
    body = markdown.markdown(open(md_path, encoding="utf-8").read(), extensions=["tables", "fenced_code", "sane_lists"])
    base = "file:///" + os.path.dirname(md_path).replace("\\", "/").replace(" ", "%20") + "/"
    css = CSS.replace("FONTS", FONTS.replace("\\", "/").replace(" ", "%20"))
    html = f"<!doctype html><html><head><meta charset='utf-8'><base href='{base}'><style>{css}</style></head><body>{body}</body></html>"
    tmp = os.path.join(tempfile.mkdtemp(), "doc.html")
    open(tmp, "w", encoding="utf-8").write(html)
    browser = next((b for b in BROWSERS if os.path.exists(b)), None)
    if not browser:
        raise SystemExit("no Chrome or Edge found for PDF printing")
    subprocess.run([browser, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--allow-file-access-from-files",
                    f"--user-data-dir={tempfile.mkdtemp()}", f"--print-to-pdf={pdf_path}", "file:///" + tmp.replace("\\", "/")],
                   check=True, timeout=180, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print(f"{pdf_path}: {os.path.getsize(pdf_path) / 1e6:.2f} MB")


def read_listing(path):
    text = open(path, encoding="utf-8").read().replace("\r\n", "\n")
    m = re.match(r"TITLE:[ \t]*(.+)\n+DESCRIPTION:[ \t]*\n?(.*)\Z", text, re.S)
    if not m:
        raise SystemExit(f"{path}: expected 'TITLE: ...' then 'DESCRIPTION:' and the text")
    return m.group(1).strip(), m.group(2).strip()


def cmd_text(path):
    title, desc = read_listing(path)
    ok = len(title) < TITLE_MAX and len(desc) < DESC_MAX
    print(f"title {len(title)}/{TITLE_MAX - 1} max, description {len(desc)}/{DESC_MAX - 1} max: {'OK' if ok else 'TOO LONG'}")
    if not ok:
        raise SystemExit(1)


def cmd_check(folder):
    """The whole kit against the owner's limits. Prints one line per item and exits 1 on any miss."""
    bad = []
    names = sorted(os.listdir(folder))
    imgs = [n for n in names if n.endswith("_1024x768.png")]
    if len(imgs) != 4:
        bad.append(f"{len(imgs)} images named *_1024x768.png (need 4)")
    for n in imgs:
        if Image.open(os.path.join(folder, n)).size != (W, H):
            bad.append(f"{n} is not {W}x{H}")
    vids = [n for n in names if n.endswith(".mp4")]
    if len(vids) != 1:
        bad.append(f"{len(vids)} videos (need 1)")
    for n in vids:
        _, dur, size = probe(os.path.join(folder, n))
        print(f"{n}: {dur:.1f} s, {size / 1e6:.1f} MB")
        if dur >= 70 or size >= 50_000_000:
            bad.append(f"{n}: must be under 70 s and under 50 MB")
    if not any(n.endswith(".pdf") for n in names):
        bad.append("no PDF project document")
    if "Fiverr_Portfolio.txt" in names:
        title, desc = read_listing(os.path.join(folder, "Fiverr_Portfolio.txt"))
        print(f"title {len(title)} chars, description {len(desc)} chars")
        if len(title) >= TITLE_MAX or len(desc) >= DESC_MAX:
            bad.append("listing text too long")
    else:
        bad.append("no Fiverr_Portfolio.txt")
    for b in bad:
        print("MISSING/BAD:", b)
    print("KIT OK" if not bad else "KIT NOT OK")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    a = sys.argv[1:]
    if not a:
        raise SystemExit(__doc__)
    if a[0] == "images":
        cmd_images(a[1])
    elif a[0] == "video":
        opt = {a[i].lstrip("-").replace("-", "_"): float(a[i + 1]) for i in range(3, len(a) - 1, 2)}
        cmd_video(a[1], a[2], **opt)
    elif a[0] == "doc":
        cmd_doc(a[1], a[2])
    elif a[0] == "text":
        cmd_text(a[1])
    elif a[0] == "check":
        cmd_check(a[1])
    else:
        raise SystemExit(__doc__)
