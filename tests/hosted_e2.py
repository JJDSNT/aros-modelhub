#!/usr/bin/env python3
"""E2 hosted x86_64 qualification: Passarela x inference.library (ISSUE-0001).

Inputs:
  - the Passarela stage (make hosted-x86_64);
  - inference.library of an aros-inference checkout, dialogue profile
    (llama.cpp and ONNX Runtime; INFERENCE_ROOT, default ~/aros-inference,
    built with make hosted-x86_64-dialogue);
  - the Piper Faber ORT package and phoneme bindings made by aros-inference's
    own Linux reference (tests/voice/piper_fixture.py prepare), whose compare
    step also judges the native audio.

One boot in a private copy of the pair's reference guest:
  - Passarela ASSESS on a language package (SmolLM2 GGUF), a speech package
    (Piper ORT + JSON config) and a GGUF of an unqualified architecture;
  - pasinfer: resolve -> assess -> InfLoadModelFile -> run -> InfReleaseModel
    -> release lease, against direct-path loads of the same files.
A last boot runs two Shell processes in a row with inference.library
resident in between. It reproduces aros-inference ISSUE-0029 (known
limitation) and is reported as KNOWN, apart from the functional verdict;
it will show when the fix lands.
Evidence: .passarela-build/checks/e2/ (logs and summary.txt)."""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hosted as e1  # noqa: E402  boot, sections, step, record, fixtures

ROOT = e1.ROOT
OUT = e1.BUILD / "checks/e2"
INFERENCE = Path(os.environ.get("INFERENCE_ROOT", Path.home() / "aros-inference")).resolve()
INFERENCE_STAGE = INFERENCE / ".inference-build/hosted-x86_64/dialogue"
CASES = ("1", "2", "3a", "3b", "fast", "slow", "repeat")  # piper_fixture.py


def run(*args, **options):
    subprocess.run([str(a) for a in args], check=True, **options)


def piper_reference(model, config):
    """The pinned Linux reference environment of aros-inference (voice checks)."""
    uv = shutil.which("uv")
    if uv is None:
        sys.exit("Install uv to prepare the pinned Piper Linux reference")
    env = dict(os.environ, UV_CACHE_DIR=str(e1.BUILD / "downloads/uv"))
    venv = OUT / "venv"
    run(uv, "venv", "--python", "3.11", venv, env=env)
    python = venv / "bin/python"
    run(uv, "pip", "install", "--python", python, "--require-hashes", "--only-binary", ":all:",
        "-r", INFERENCE / "tests/voice/jvscribe-requirements.txt", env=env)
    piper = OUT / "piper"
    piper.mkdir()
    run(python, INFERENCE / "tests/voice/piper_fixture.py", "prepare", model, config, piper)
    return python, piper


def describe(path):
    result = subprocess.run(["git", "-C", path, "describe", "--always", "--dirty"],
                            capture_output=True, text=True)
    return result.stdout.strip() or "unknown"


def main():
    sdk = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current")).resolve()
    for required in (e1.STAGE / "Libs/passarela.library", e1.STAGE / "C/pasinfer",
                     INFERENCE_STAGE / "Libs/inference.library"):
        if not required.is_file():
            sys.exit(f"missing {required}: build Passarela and aros-inference's dialogue profile")
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    e1.OUT = OUT
    found = e1.fixtures()
    model, config = found["piper-faber-model"][0], found["piper-faber-config"][0]
    python, piper = piper_reference(model, config)

    guest = OUT / "guest"
    known = []
    run("cp", "-a", "--reflink=auto", sdk / "guest", guest)
    shutil.rmtree(guest / "Developer")
    boot_conf = guest / "boot/linux/AROSBootstrap.conf"
    boot_conf.write_text(boot_conf.read_text() + "\nmemory 512\n")
    shutil.copy2(e1.STAGE / "Libs/passarela.library", guest / "Libs")
    shutil.copy2(INFERENCE_STAGE / "Libs/inference.library", guest / "Libs")
    for tool in ("Passarela", "pasinfer"):
        shutil.copy2(e1.STAGE / "C" / tool, guest / "C")
    models = guest / "Models"
    models.mkdir()
    shutil.copy2(found["smollm"][0], models / "e4-model.gguf")
    shutil.copy2(piper / f"{model.stem}.basic.ort", models / "faber.ort")
    shutil.copy2(config, models / config.name)
    run(sys.executable, INFERENCE / "tests/e4/make-architecture-gguf.py", "gpt2", models / "gpt2.gguf")
    bindings = guest / "Piper"
    bindings.mkdir()
    for case in CASES:
        shutil.copy2(piper / f"{case}.in", bindings)

    register = [
        "Passarela REGISTER smollm SYS:Models/e4-model.gguf ROLES=weights MODALITY=text-generation",
        f"Passarela REGISTER piper SYS:Models/faber.ort SYS:Models/{config.name} ROLES=weights,config "
        "MODALITY=speech-synthesis",
        "Passarela REGISTER gpt2 SYS:Models/gpt2.gguf ROLES=weights",
    ]
    consumers = [
        "pasinfer language smollm SYS:Models/e4-model.gguf",
        "pasinfer piper piper SYS:Models/faber.ort " + " ".join(f"SYS:Piper/{c}.in" for c in CASES),
        "pasinfer refused gpt2",
    ]
    # Each consumer expunges inference.library when it ends. ASSESS from the
    # Shell does not, and a later process that reads a model through the
    # resident library fails or hangs (aros-inference ISSUE-0029). Each
    # assessment therefore gets its own boot; the sequence is checked last.
    text = e1.boot(guest, "e2", ["MakeDir SYS:Passarela", "Assign PASSARELA: SYS:Passarela", *register,
                                 "Stack 1048576", *consumers], 900)
    parts = e1.sections(text)
    for command in register:
        out, rc = e1.step(parts, command)[0]
        e1.record(f"register {command.split()[2]}", rc == "0" and "registered" in out, out.strip()[:120])
    for alias in ("smollm", "piper", "gpt2"):
        text = e1.boot(guest, f"assess-{alias}", ["Assign PASSARELA: SYS:Passarela",
                                                  f"Passarela ASSESS {alias}"], 300)
        parts.update(e1.sections(text))
    out, rc = e1.step(parts, "Passarela ASSESS smollm")[0]
    e1.record("ASSESS smollm: supported, with evidence, metadata, estimate and verdict", rc == "0" and
              "result=supported" in out and
              re.search(r"engine inference\.library 7\.\d+ backend=llama\.cpp CPU profile=scalar at \S+",
                        out) is not None and
              "metadata architecture=llama " in out and re.search(r"estimate context=\d+ model_bytes=[1-9]",
                                                                  out) is not None and
              "verdict=fits" in out, rc)
    out, rc = e1.step(parts, "Passarela ASSESS piper")[0]
    e1.record("ASSESS piper: ORT weights unknown before load, with estimate; config has no engine format",
              rc == "0" and re.search(r"assess 0 faber\.ort result=unknown\n  reason the engine can tell "
                                      r"only when it loads the model\n  engine inference\.library 7\.\d+ "
                                      r"backend=ONNX Runtime CPU", out) is not None and
              "estimate context=0 model_bytes=" in out and
              re.search(r"assess 1 \S+\.json result=unknown\n  reason the file's format has no engine "
                        r"mapping", out) is not None, rc)
    out, rc = e1.step(parts, "Passarela ASSESS gpt2")[0]
    e1.record("ASSESS gpt2: unsupported architecture (rc 10)", rc == "10" and "result=unsupported" in out and
              "metadata architecture=gpt2 " in out and "estimate" not in out, rc)

    out, rc = e1.step(parts, consumers[0])[0]
    e1.record("language: resolved SmolLM generates the golden tokens, equal to a direct-path load",
              rc == "0" and "E2 LANGUAGE PASS" in out and "E2 EXPUNGED PASS" in out, rc)
    out, rc = e1.step(parts, consumers[1])[0]
    e1.record("piper: resolved ORT package synthesizes, equal to a direct-path load",
              rc == "0" and "E2 PIPER PASS" in out and "sample_rate=22050" in out and
              "E2 EXPUNGED PASS" in out, rc)
    out, rc = e1.step(parts, consumers[2])[0]
    e1.record("refused: unsupported package is not loaded and nothing is held",
              rc == "0" and "E2 REFUSED PASS" in out and "E2 EXPUNGED PASS" in out, rc)

    # Known limitation, kept as a reproduction for aros-inference ISSUE-0029
    # and to validate its fix: two Shell processes in a row, the library
    # resident in between. Reported apart from the functional verdict.
    before = len(e1.results)
    text = e1.boot(guest, "sequence", ["Assign PASSARELA: SYS:Passarela", "Passarela ASSESS smollm",
                                       "Passarela ASSESS piper"], 300)
    runs = e1.sections(text)
    first = e1.step(runs, "Passarela ASSESS smollm")[0]
    second = e1.step(runs, "Passarela ASSESS piper")[0]
    crashed = not e1.results[before][1]
    del e1.results[before:]
    reproduced = first[1] == "0" and (crashed or second[1] != "0")
    known.append(("ISSUE-0029 resident inference.library: second process "
                  + ("fails (limitation reproduced)" if reproduced else "passes (limitation not reproduced)"),
                  f"first rc={first[1]} second rc={second[1]} crash={'yes' if crashed else 'no'}"))
    print(f"KNOWN {known[-1][0]} {known[-1][1]}", flush=True)

    native = OUT / "native"
    native.mkdir()
    for case in CASES:
        if (bindings / f"{case}.pcm").is_file():
            shutil.copy2(bindings / f"{case}.pcm", native)
    compare = subprocess.run([python, INFERENCE / "tests/voice/piper_fixture.py", "compare", piper, native],
                             capture_output=True, text=True)
    (OUT / "piper-compare.log").write_text(compare.stdout + compare.stderr)
    e1.record("piper: native audio through Passarela matches the Linux reference (aros-inference compare)",
              compare.returncode == 0, compare.stderr.strip()[-200:])

    results = e1.results
    failed = [r for r in results if not r[1]]
    with (OUT / "summary.txt").open("w") as f:
        f.write(f"pair {sdk}\n")
        f.write(f"kernel {e1.sha256(guest / 'boot/linux/kernel')}\n")
        f.write((e1.BUILD / "hosted-x86_64/build-manifest.txt").read_text())
        f.write(f"aros-inference {INFERENCE} {describe(INFERENCE)}\n")
        f.write(f"inference.library {e1.sha256(INFERENCE_STAGE / 'Libs/inference.library')} "
                f"({INFERENCE_STAGE.resolve()})\n")
        f.write(f"faber.ort {e1.sha256(models / 'faber.ort')} (converted for this run)\n")
        for name, ok, detail in results:
            f.write(f"{'PASS' if ok else 'FAIL'} {name} {detail}".rstrip() + "\n")
        for name, detail in known:
            f.write(f"KNOWN {name} {detail}\n")
        f.write(f"e2-hosted={'fail' if failed else 'pass'} ({len(results) - len(failed)}/{len(results)})\n")
    print(f"e2-hosted={'fail' if failed else 'pass'} ({len(results) - len(failed)}/{len(results)})")
    if not failed:
        shutil.rmtree(guest)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
