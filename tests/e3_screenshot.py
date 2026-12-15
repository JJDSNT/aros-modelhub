#!/usr/bin/env python3
"""E3 visual check: boots a private guest copy under the X display given by
xvfb-run, opens the Passarela viewer and captures screenshots.

Not the formal E3 qualification. Run as:
    xvfb-run -a -s "-screen 0 1280x1024x24" python3 tests/e3_screenshot.py
Uses the E2 guest fixtures (SmolLM, Piper, gpt2) and inference.library from
INFERENCE_ROOT (default ~/aros-inference) for the on-demand assessment."""
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hosted as e1  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / ".passarela-build/checks/e3-screenshot"
INFERENCE = Path(os.environ.get("INFERENCE_ROOT", Path.home() / "aros-inference")).expanduser()
PIPER = ROOT / ".passarela-build/checks/e2/piper/pt_BR-faber-medium.basic.ort"


def guest_copy():
    sdk = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current")).resolve()
    g = OUT / "guest"
    subprocess.run(["cp", "-a", "--reflink=auto", sdk / "guest", g], check=True)
    shutil.rmtree(g / "Developer")
    conf = g / "boot/linux/AROSBootstrap.conf"
    conf.write_text(conf.read_text() + "\nmemory 512\n")
    shutil.copy2(e1.STAGE / "Libs/passarela.library", g / "Libs")
    shutil.copy2(INFERENCE / ".inference-build/hosted-x86_64/dialogue/Libs/inference.library", g / "Libs")
    shutil.copy2(e1.STAGE / "C/Passarela", g / "C")
    shutil.copy2(e1.STAGE / "Tools/Passarela", g / "Tools/Passarela")
    models = g / "Models"
    models.mkdir()
    shutil.copy2(e1.FIXTURES / "e4-model.gguf", models)
    shutil.copy2(PIPER, models / "faber.ort")
    shutil.copy2(e1.FIXTURES / "pt_BR-faber-medium.onnx.json", models)
    subprocess.run([sys.executable, INFERENCE / "tests/e4/make-architecture-gguf.py", "gpt2",
                    models / "gpt2.gguf"], check=True)
    return g


def main():
    if not os.environ.get("DISPLAY"):
        sys.exit("run under xvfb-run -a")
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    e1.OUT = OUT
    g = guest_copy()
    assign = "Assign PASSARELA: SYS:Passarela"
    e1.boot(g, "setup", ["MakeDir SYS:Passarela", assign,
        "Passarela REGISTER smollm SYS:Models/e4-model.gguf ROLES=weights MODALITY=language LICENSE=Apache-2.0 PROVENANCE=\"HuggingFaceTB SmolLM2 135M (aros-inference E4 fixture)\"",
        "Passarela REGISTER piper SYS:Models/faber.ort SYS:Models/pt_BR-faber-medium.onnx.json ROLES=weights,config MODALITY=speech-synthesis LICENSE=MIT",
        "Passarela REGISTER gpt2 SYS:Models/gpt2.gguf ROLES=weights"], 600)

    shot(g, "e3-passarela", [assign], "SELECT=smollm ASSESS")
    # Quick-check states: gpt2's file grows (modified), Piper's config goes (missing).
    with (g / "Models/gpt2.gguf").open("ab") as f:
        f.write(b"\0")
    (g / "Models/pt_BR-faber-medium.onnx.json").rename(g / "Models/moved.json")
    shot(g, "e3-states", [assign], "SELECT=piper")
    # An empty catalog, then no PASSARELA: assign at all.
    (g / "Empty").mkdir()
    shot(g, "e3-empty", ["Assign PASSARELA: SYS:Empty"], "")
    shot(g, "e3-no-assign", [], "")


def shot(g, name, setup, arguments):
    """Boots, starts the viewer with arguments, captures the screen once it
    reports its window open, and stops the guest."""
    log = g / "gui.log"
    log.write_text("")
    (g / "S/Startup-Sequence").write_text("\n".join([
        "FailAt 21", "SetClock LOAD", "Stack 262144", "Assign ENV: RAM:", "Assign T: RAM:", *setup,
        f"SYS:Tools/Passarela {arguments} >>SYS:gui.log", "C:Shutdown"]) + "\n")
    path = OUT / f"{name}.png"
    with (OUT / f"{name}.boot.log").open("wb") as out:
        p = subprocess.Popen(["./boot/linux/AROSBootstrap"], cwd=g, stdin=subprocess.PIPE,
                             stdout=out, stderr=subprocess.STDOUT, start_new_session=True)
        p.stdin.write(b"Execute S:Startup-Sequence\nEndCLI\n")
        p.stdin.close()
        started = time.monotonic()
        while "E3 WINDOW OPEN" not in log.read_text(errors="replace"):
            if p.poll() is not None or time.monotonic() - started > 180:
                break
            time.sleep(0.5)
        time.sleep(3)
        subprocess.run(["import", "-window", "root", "-crop", "800x600+0+0", "+repage", path], check=False)
        os.killpg(p.pid, 9)
        p.wait()
    print(name, log.read_text(errors="replace").strip(), path if path.exists() else "missing")

if __name__ == "__main__":
    main()
