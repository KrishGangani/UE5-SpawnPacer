"""Render one Showcase Level Sequence with Movie Render Queue from the command line (media only; run it through the queue).

    python -I -u Tools/showcase/run_mrq.py SEQ_Stills_Full CFG_Preview [director and SpawnPacer options] [-- extra engine args]

The editor binary runs the map in -game mode and Movie Render Queue renders the sequence with the preset, then quits
(-LevelSequence= / -MoviePipelineConfig=: MovieRenderPipelineCommandLine.cpp:148,153; usage example at :203-209).
The Showcase director's options go on the command line (SPShowcaseDirector.h); sp.BudgetMs is set through the ini system
before start-up, as the benchmark sets its cvars. Mesh distance fields (needed by Lumen's software tracing) are switched
on for this process only; the project's own config, which the benchmark uses, keeps the engine default (off).
"""
import argparse
import glob
import os
import subprocess
import sys

UE = r"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "SpawnPacer"))
UPROJECT = os.path.join(PROJECT_DIR, "SpawnPacer.uproject")
MAP = "/Game/Showcase/Maps/Showcase"
SHOWCASE_INI = "-ini:Engine:[/Script/Engine.RendererSettings]:r.GenerateMeshDistanceFields=True"
# Movie Render Queue (and the sequence tools) for this process only (-EnablePlugins=, PluginManager.cpp:1546): the .uproject
# doesn't list them, because an enabled Movie Render Queue plugin makes every cook try to cook its editor-only widgets.
PLUGINS = "-EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities,SequencerScripting,MovieRenderPipeline"


def director_args(args) -> list:
    """The command-line switches ASPShowcaseDirector reads, from this script's options."""
    out = [f"-SPShowcaseMode={args.mode}", f"-SPShowcaseFirstWave={args.first_wave}"]
    if args.count >= 0:
        out.append(f"-SPShowcaseCount={args.count}")
    if args.hold:
        out.append("-SPShowcaseHold")
    if args.life >= 0:
        out.append(f"-SPShowcaseLife={args.life}")
    if args.cycle >= 0:
        out.append(f"-SPShowcaseCycle={args.cycle}")
    if args.budget_ms >= 0:
        out.append(f"-ini:Engine:[ConsoleVariables]:sp.BudgetMs={args.budget_ms}")
    return out


def add_director_options(ap) -> None:
    ap.add_argument("--mode", default="Burst", choices=["Burst", "Paced", "Pooled"], help="-SPShowcaseMode")
    ap.add_argument("--count", type=int, default=-1, help="-SPShowcaseCount (default: the map's wave size)")
    ap.add_argument("--hold", action="store_true", help="-SPShowcaseHold: one wave that never leaves")
    ap.add_argument("--first-wave", type=float, default=0.2, help="-SPShowcaseFirstWave: world seconds of the first wave")
    ap.add_argument("--life", type=float, default=-1.0, help="-SPShowcaseLife: seconds a wave stays before it is released")
    ap.add_argument("--cycle", type=float, default=-1.0, help="-SPShowcaseCycle: seconds from one wave to the next")
    ap.add_argument("--budget-ms", type=float, default=-1.0, help="sp.BudgetMs (default: the settings' 2 ms)")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("sequence")
    ap.add_argument("config")
    add_director_options(ap)
    ap.add_argument("extra", nargs="*", help="extra engine arguments, passed through unchanged")
    args = ap.parse_args()

    out_dir = os.path.join(PROJECT_DIR, "Saved", "MovieRenders", args.sequence)
    for old in glob.glob(os.path.join(out_dir, "*.png")):
        os.remove(old)

    cmd = [UE, UPROJECT, MAP, "-game",
           f"-LevelSequence={'/Game/Showcase/Cinematics/' + args.sequence}.{args.sequence}",
           f"-MoviePipelineConfig={'/Game/Showcase/Cinematics/' + args.config}.{args.config}",
           "-windowed", "-resx=1280", "-resy=720", "-unattended", "-nosplash", "-nosound", "-log", "-stdout",
           SHOWCASE_INI, PLUGINS] + director_args(args) + args.extra
    print("RUN", " ".join(cmd), flush=True)
    code = subprocess.call(cmd)
    frames = sorted(glob.glob(os.path.join(out_dir, "*.png")))
    print(f"MRQ exit {code}; {len(frames)} frames in {out_dir}", flush=True)
    return code if code != 0 else (0 if frames else 3)


if __name__ == "__main__":
    sys.exit(main())
