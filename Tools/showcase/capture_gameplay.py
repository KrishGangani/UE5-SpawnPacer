"""Real-time capture of the packaged Showcase build for the gameplay video (media only; run it through the queue).

    python -I -u Tools/showcase/capture_gameplay.py [--seconds 66] [--waves-per-mode 3] [--skip-waves 1] [--out FILE]
    python -I -u Tools/showcase/capture_gameplay.py --probe

Record (default):
  1. Starts Build_Showcase/Windows/SpawnPacer.exe on the live map (one slow camera arc over the beach) in a borderless
     1920x1080 window at the top-left of the display, capped at 60 frames per second (t.MaxFPS 60, no VSync). The Showcase
     director (SPShowcaseDirector.cpp) brings the same wave of 400 dressed benchmark actors to the beach every --cycle
     seconds and releases it --life seconds later: first with pacing off (sp.Enabled 0, the whole wave in the frame that
     asks for it), then paced on the spawn path, then from the pool. It logs every step with its time.
     "stat unitgraph" (the engine's frame-time lines and graph; it switches "stat unit" on, UnrealEngine.cpp:19886-19893),
     "stat raw" (the graph plots each frame's own time instead of the smoothed one, UnrealClient.cpp:455-464, so one long
     frame is one spike) and sp.Debug 1 (SpawnPacer's own line plus the director's) are switched on with -ExecCmds.
     Render settings are the Showcase's own; nothing is lowered.
  2. Waits until the wave before the first recorded one has been on the beach for --lead seconds (--skip-waves waves are
     only warm-up: shaders, shadows, Lumen and SpawnPacer's cost model have then seen every prop), and records --seconds
     of the window with
     ffmpeg's gfxcapture source (Windows Graphics Capture: it follows the window, not the desktop). Every frame the game
     presents is written once, with the time it reached the desktop (-fps_mode passthrough; max_framerate = the display's
     refresh rate, so no frame is held back). No frame-rate conversion happens here: Tools/showcase/make_videos.py
     "retime" turns those frames into a 60 fps file (Explanation/08 section 10). NVENC, constant quality 14.
  3. Stops the game and writes <out>.json: the capture start time (UTC) and every "Showcase:" line of the game log in
     capture time (wave requested / entered / release requested / left, with the mode).
Probe (--probe): no recording. The same run with the CSV profiler from the first frame (-csvCaptureFrames=,
  CsvProfiler.cpp:5177); the game exits when the capture is complete (-ExitAfterCsvProfiling, :4309). Prints the
  director's log lines and, per mode, for the frames after the warm-up waves, the frame, game-thread, render-thread and
  GPU time, and every frame over 25 ms with its wave and mode. It is how the wave timing was checked before recording.
The headline numbers of this project come from the benchmark batches (Benchmarks/), never from this capture.
"""
import argparse
import ctypes
import datetime as dt
import glob
import json
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")))
import csv_stats  # noqa: E402  (Tools/csv_stats.py)

# Per-monitor-v2 DPI awareness for this script, so window rectangles are physical pixels.
ctypes.windll.user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
GAME_DIR = os.path.join(ROOT, "Build_Showcase", "Windows")
EXE = os.path.join(GAME_DIR, "SpawnPacer.exe")
SAVED = os.path.join(GAME_DIR, "SpawnPacer", "Saved")
GAME_LOG = os.path.join(SAVED, "Logs", "SpawnPacer.log")
CSV_DIR = os.path.join(SAVED, "Profiling", "CSV")
MAP = "/Game/Showcase/Maps/Showcase_Live"
W, H = 1920, 1080
STAMP = r"^\[(\d{4})\.(\d\d)\.(\d\d)-(\d\d)\.(\d\d)\.(\d\d):(\d{3})\].*Showcase: "
EVENTS = (("requested", re.compile(STAMP + r"wave (\d+) requested \((\w+)")),
          ("entered", re.compile(STAMP + r"wave (\d+) entered \((\w+)\): (.*)$")),
          ("release", re.compile(STAMP + r"wave (\d+) release requested \((\w+)")),
          ("left", re.compile(STAMP + r"wave (\d+) left")))
TIMES = ("FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime")


def find_window(timeout_s):
    """The game's top-level window (class UnrealWindow) once its client area covers W x H at the top-left of the screen
    and has kept the same size for three polls in a row (the window first appears at a default size and is resized when
    the engine applies -ResX/-ResY); returns (hwnd, client rect in screen pixels), or the last seen values at the timeout."""
    user32 = ctypes.windll.user32
    end = time.time() + timeout_s
    hwnd, client, same = None, None, 0
    while time.time() < end:
        hwnd = user32.FindWindowW("UnrealWindow", None)
        if hwnd:
            rect = (ctypes.c_long * 4)()
            user32.GetClientRect(hwnd, rect)
            pt = (ctypes.c_long * 2)(0, 0)
            user32.ClientToScreen(hwnd, pt)
            now = (pt[0], pt[1], rect[2], rect[3])
            same = same + 1 if now == client else 0
            client = now
            if same >= 2 and client[:2] == (0, 0) and client[2] >= W and client[3] >= H:
                break
        time.sleep(0.5)
    return hwnd, client


def display_refresh_hz():
    """The primary display's refresh rate (GetDeviceCaps VREFRESH = 116)."""
    hdc = ctypes.windll.user32.GetDC(0)
    hz = ctypes.windll.gdi32.GetDeviceCaps(hdc, 116)
    ctypes.windll.user32.ReleaseDC(0, hdc)
    return hz if hz > 1 else 60


def logged_events():
    """Every step the director has logged so far: [{"kind", "wave", "mode", "utc", "text"}] in log order."""
    out = []
    if os.path.exists(GAME_LOG):
        for line in open(GAME_LOG, encoding="utf-8", errors="replace"):
            for kind, pattern in EVENTS:
                m = pattern.match(line.rstrip())
                if m:
                    y, mo, d, h, mi, s, ms = (int(g) for g in m.groups()[:7])
                    rest = m.groups()[7:]
                    out.append({"kind": kind, "wave": int(rest[0]), "mode": rest[1] if len(rest) > 1 else None,
                                "utc": dt.datetime(y, mo, d, h, mi, s, ms * 1000, tzinfo=dt.timezone.utc),
                                "text": rest[2] if len(rest) > 2 else ""})
    return out


def game_command(args, csv_frames):
    # A packaged game is not DPI aware by default ([/Script/Engine.UserInterfaceSettings] bAllowHighDPIInGameMode=False,
    # BaseEngine.ini:1477, read by FSlateApplication::InitHighDPI, SlateApplication.cpp:1010-1035), so on this 150 % display
    # Windows would stretch the back buffer. Turning it on for this run makes -ResX/-ResY physical pixels; -ForceRes stops
    # the engine shrinking the window to fit the work area (GameEngine.cpp:413-414). -FORCELOGFLUSH (OutputDeviceFile.cpp:575)
    # writes every log line at once, so this script sees a step when it happens. -novsync: UnrealEngine.cpp:2559.
    return [EXE, MAP, "-windowed", f"-ResX={W}", f"-ResY={H}", "-ForceRes", "-WinX=0", "-WinY=0",
            "-ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True",
            "-ini:Game:[/Script/EngineSettings.GeneralProjectSettings]:bUseBorderlessWindow=True",
            "-ini:Engine:[/Script/Engine.RendererSettings]:r.GenerateMeshDistanceFields=True",
            f"-SPShowcaseWavesPerMode={args.waves_per_mode}", f"-SPShowcaseWarmupWaves={args.warmup_waves}",
            f"-SPShowcaseFirstWave={args.first_wave}", f"-SPShowcaseCycle={args.cycle}", f"-SPShowcaseLife={args.life}",
            f"-ExecCmds=stat unitgraph,stat raw,sp.Debug 1,t.MaxFPS {args.max_fps}",
            "-novsync", "-FORCELOGFLUSH", "-nosound", "-nosplash", "-log"] + ([f"-csvCaptureFrames={csv_frames}"] if csv_frames else [])


def kill(game):
    subprocess.call(["taskkill", "/T", "/F", "/PID", str(game.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def probe(args):
    before = set(glob.glob(os.path.join(CSV_DIR, "*.csv")))
    cmd = game_command(args, args.probe_frames) + ["-ExitAfterCsvProfiling"]
    print("GAME", " ".join(cmd), flush=True)
    game = subprocess.Popen(cmd)
    try:
        game.wait(timeout=400)
    except subprocess.TimeoutExpired:
        kill(game)
        print("probe: the game did not exit by itself", flush=True)
        return 3
    events = logged_events()
    for e in events:
        print("EVENT", e["utc"].strftime("%H:%M:%S.%f")[:-3], e["kind"], e["wave"], e["mode"] or "", e["text"], flush=True)
    new = sorted(set(glob.glob(os.path.join(CSV_DIR, "*.csv"))) - before, key=os.path.getmtime)
    if not new:
        print("probe: no CSV written", flush=True)
        return 3
    header, rows, _, _ = csv_stats.load_capture(new[-1])
    col = {name: header.index(name) for name in TIMES + ("SpawnPacer/Jobs",)}
    frames = []
    for row in rows:
        try:
            frames.append({k: float(row[i]) for k, i in col.items()})
        except (ValueError, IndexError):
            continue
    # The CSV has no wall clock, so a frame's wave comes from SpawnPacer's own column: a stretch of frames with jobs,
    # after a second or more without any, is a wave entering (even stretches) or leaving (odd ones). The wave's mode is
    # the one the director logged for it. Frames before the first recorded wave (start-up, warm-up waves) are left out.
    modes = {e["wave"]: e["mode"] for e in events if e["kind"] == "requested"}
    stretch, idle_ms, per_mode, slow = -1, 1e9, {}, []
    for f in frames:
        if f["SpawnPacer/Jobs"] > 0:
            if idle_ms >= 1000.0:
                stretch += 1
            idle_ms = 0.0
        else:
            idle_ms += f["FrameTime"]
        wave = stretch // 2
        if wave < args.skip_waves or wave not in modes:
            continue
        per_mode.setdefault(modes[wave], []).append(f)
        if f["FrameTime"] > 25.0:
            slow.append((wave, modes[wave], "entering" if stretch % 2 == 0 else "leaving", round(f["FrameTime"], 1)))
    for mode, kept in per_mode.items():
        out = {"mode": mode, "frames": len(kept), "frames_over_25_ms": sum(1 for f in kept if f["FrameTime"] > 25.0)}
        for k in TIMES:
            st = csv_stats.summarize([f[k] for f in kept])
            out[k] = {"median": round(st["median"], 2), "p99": round(st["p99"], 2), "max": round(st["max"], 2)}
        print("PROBE", json.dumps(out), flush=True)
    for item in slow:
        print("SLOW (wave, mode, part of the cycle, frame ms)", item, flush=True)
    return 0


def record(args):
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    cmd = game_command(args, 0)
    print("GAME", " ".join(cmd), flush=True)
    game = subprocess.Popen(cmd)
    try:
        hwnd, client = find_window(60)
        if not hwnd:
            print("no game window", flush=True)
            return 2
        print(f"window {hwnd:#x}, client area (x, y, w, h) = {client}", flush=True)
        if not (client[:2] == (0, 0) and client[2] >= W and client[3] >= H):
            print(f"client area does not cover {W}x{H} at 0,0; refusing to record a scaled or clipped capture", flush=True)
            return 4
        # Warm-up ends with the last skipped wave: the recording starts --lead seconds after its request, so that wave
        # leaves while the recorder starts up and the first recorded wave comes about a second into the video.
        last_skipped = args.skip_waves - 1
        end = time.time() + args.first_wave + args.skip_waves * args.cycle + 90.0
        while not any(e["kind"] == "requested" and e["wave"] == last_skipped for e in logged_events()):
            if time.time() > end:
                print(f"the game never logged wave {last_skipped}", flush=True)
                return 5
            time.sleep(0.05)
        time.sleep(args.lead)

        hz = display_refresh_hz()
        ff = ["ffmpeg", "-hide_banner", "-y", "-f", "lavfi",
              "-i", f"gfxcapture=hwnd={hwnd}:capture_cursor=0:max_framerate={hz}"
                    f":crop_right={client[2] - W}:crop_bottom={client[3] - H},hwdownload,format=bgra",
              "-t", str(args.seconds), "-fps_mode", "passthrough", "-c:v", "h264_nvenc", "-preset", "p5", "-tune", "hq",
              "-rc", "vbr", "-cq", "14", "-b:v", "0", "-pix_fmt", "yuv420p", "-map_metadata", "-1", args.out]
        print("FFMPEG", " ".join(ff), flush=True)
        start_utc = dt.datetime.now(dt.timezone.utc)
        code = subprocess.call(ff)
    finally:
        kill(game)

    time.sleep(1.0)
    events = [{"kind": e["kind"], "wave": e["wave"], "mode": e["mode"], "text": e["text"],
               "capture_seconds": round((e["utc"] - start_utc).total_seconds(), 3)} for e in logged_events()]
    meta = {"capture_start_utc": start_utc.isoformat(), "seconds": args.seconds, "cycle": args.cycle, "life": args.life,
            "waves_per_mode": args.waves_per_mode, "warmup_waves": args.warmup_waves, "skip_waves": args.skip_waves,
            "max_fps": args.max_fps, "capture_hz": hz, "events": events, "ffmpeg_exit": code}
    json.dump(meta, open(os.path.splitext(args.out)[0] + ".json", "w"), indent=1)
    print("META", json.dumps(meta), flush=True)
    return code


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=float, default=66.0)
    ap.add_argument("--cycle", type=float, default=7.5, help="-SPShowcaseCycle: seconds from one wave to the next")
    ap.add_argument("--life", type=float, default=4.5, help="-SPShowcaseLife: seconds a wave stays")
    ap.add_argument("--first-wave", type=float, default=6.0, help="-SPShowcaseFirstWave: world seconds of the first wave")
    ap.add_argument("--waves-per-mode", type=int, default=3, help="-SPShowcaseWavesPerMode: waves as Burst, then as Paced; the rest are Pooled")
    ap.add_argument("--warmup-waves", type=int, default=0, help="-SPShowcaseWarmupWaves: extra Burst waves in front")
    ap.add_argument("--skip-waves", type=int, default=1, help="waves that run before the recording starts (warm-up, not recorded)")
    ap.add_argument("--lead", type=float, default=3.8, help="seconds between the last skipped wave's request and the recording's start")
    ap.add_argument("--max-fps", type=int, default=60, help="t.MaxFPS (UnrealEngine.cpp:12137); 0 = uncapped")
    ap.add_argument("--probe", action="store_true")
    ap.add_argument("--probe-frames", type=int, default=5400)
    ap.add_argument("--out", default=os.path.join(ROOT, "Portfolio", "Video", "_capture", "gameplay_raw.mkv"))
    args = ap.parse_args()
    if os.path.exists(GAME_LOG):
        os.remove(GAME_LOG)
    return probe(args) if args.probe else record(args)


if __name__ == "__main__":
    sys.exit(main())
