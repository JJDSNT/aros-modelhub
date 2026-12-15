#!/usr/bin/env python3
"""Conventional direct and catalog-resolved GGUF execution for Express II E7."""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

import hosted
from hosted_sqlite import prepare_afs


def require(path):
    if not path.is_file():
        raise SystemExit(f"missing E7 input: {path}")


def configure_memory(guest):
    path = guest / "boot/linux/AROSBootstrap.conf"
    path.write_text(path.read_text() + "\nmemory 512\n")


def main():
    sdk = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current")).resolve(strict=True)
    inference = Path(os.environ["INFERENCE_ROOT"]).resolve(strict=True)
    inference_stage = Path(os.environ["INFERENCE_STAGE"]).resolve(strict=True)
    passarela_stage = hosted.BUILD / "conventional/library/stage"
    require(inference_stage / "Libs/inference.library")
    require(passarela_stage / "Libs/passarela.library")
    require(inference / "tests/e4/conventional-path.c")
    subprocess.run([Path.home() / "aros-sdk/tools/disk-check.sh", hosted.BUILD], check=True)
    checks = hosted.BUILD / "checks"
    checks.mkdir(parents=True, exist_ok=True)
    output = Path(tempfile.mkdtemp(prefix="express-e7-", dir=checks))
    client = output / "client"
    (client / "C").mkdir(parents=True)
    handler = os.environ.get("E7_HOSTED_HANDLER")
    if handler:
        target = client / "boot/linux/L/emul-handler"
        target.parent.mkdir(parents=True)
        shutil.copy2(Path(handler).resolve(strict=True), target)
    subprocess.run([
        sdk / "bin/x86_64-aros-gcc", "-I", inference_stage / "Developer/include",
        inference / "tests/e4/conventional-path.c", "-o", client / "C/e7-direct",
    ], check=True)
    fixtures = hosted.fixtures()
    models = {"smollm.gguf": fixtures["smollm"][0]}
    piper_root = os.environ.get("E7_PIPER_REFERENCE")
    cases = ("1", "2", "3a", "3b", "fast", "slow", "repeat")
    piper_models = {}
    if piper_root:
        reference = Path(piper_root).resolve(strict=True)
        piper_models = {
            "faber.ort": reference / "pt_BR-faber-medium.basic.ort",
            "faber.json": fixtures["piper-faber-config"][0],
            **{f"{case}.in": reference / f"{case}.in" for case in cases},
        }
        for path in piper_models.values():
            require(path)
    # Optional negative control against the reference handler's BUG-0002.
    library = None
    if os.environ.get("E7_BIND_LIBRARY") == "1":
        (client / "Libs").mkdir()
        (client / "Libs/inference.library").touch()
        library = {"Libs/inference.library": inference_stage / "Libs/inference.library"}
    direct = "e7-direct SYS:Models/smollm.gguf MODELS:smollm.gguf"
    hosted.OUT = output / "direct"
    hosted.OUT.mkdir()
    guest = hosted.mount_guest(hosted.OUT, [client, inference_stage, sdk / "guest"], models, files=library)
    configure_memory(guest)
    direct_result = hosted.sections(hosted.boot(guest, "direct", [
        "MakeDir SYS:EmptyModels", "Assign MODELS: SYS:EmptyModels",
        "Assign MODELS: SYS:Models ADD", direct,
        direct,
    ], 90))
    reports = hosted.step(direct_result, direct)
    report, rc = reports[0]
    hosted.record("Inference native multiassign works with Passarela absent",
                  rc == "0" and "E7 DIRECT PASS" in report, report.strip())
    hosted.record("independent direct consumers reuse resident Inference in the same Shell",
                  len(reports) == 2 and all(code == "0" and "E7 DIRECT PASS" in log
                                            for log, code in reports))

    hosted.OUT = output / "resolved"
    hosted.OUT.mkdir()
    guest = hosted.mount_guest(hosted.OUT, [client, passarela_stage, inference_stage, sdk / "guest"],
                               {**models, **piper_models}, files=library)
    configure_memory(guest)
    mount, format_volume = prepare_afs(guest, hosted.OUT)
    register = "Passarela REGISTER smollm SYS:Models/smollm.gguf ROLES=weights ROOT=E4: CONVENTIONAL"
    resolved = "pasinfer language smollm MODELS:smollm.gguf CONVENTIONAL"
    resident = "pasinfer language smollm MODELS:smollm.gguf RESIDENT CONVENTIONAL"
    assess_gguf = "Passarela ASSESS smollm CONVENTIONAL"
    result = hosted.sections(hosted.boot(guest, "resolved", [
        mount, format_volume, "Assign MODELS: E4:", "Assign MODELS: SYS:Models ADD", register,
        assess_gguf, resident, assess_gguf, resolved,
    ], 180))
    report, rc = hosted.step(result, register)[0]
    hosted.record("actual GGUF registered in place", rc == "0" and "registered" in report, report.strip())
    report, rc = hosted.step(result, resolved)[0]
    hosted.record("catalog and native paths produce the same golden tokens",
                  rc == "0" and "E2 LANGUAGE PASS" in report and "E2 EXPUNGED PASS" in report, report.strip())
    report, rc = hosted.step(result, resident)[0]
    assessments = hosted.step(result, assess_gguf)
    hosted.record("catalog consumer and assessments reuse both libraries before expunge",
                  rc == "0" and "E7 BOTH LIBRARIES RESIDENT" in report and
                  len(assessments) == 2 and all(code == "0" and "result=supported" in log
                                                for log, code in assessments), report.strip())
    if piper_models:
        register_piper = ("Passarela REGISTER piper SYS:Models/faber.ort SYS:Models/faber.json"
                          " ROLES=weights,config FORMATS=ort,unknown ROOT=E4: CONVENTIONAL")
        paths = " ".join(f"SYS:Models/{case}.in" for case in cases)
        render = f"pasinfer piper piper MODELS:faber.ort {paths} CONVENTIONAL"
        assessment = "Passarela ASSESS piper CONVENTIONAL"
        piper = hosted.sections(hosted.boot(guest, "piper", [
            mount, "Assign MODELS: E4:", "Assign MODELS: SYS:Models ADD",
            register_piper, assessment, render,
        ], 150))
        report, rc = hosted.step(piper, assessment)[0]
        hosted.record("ORT compatibility query reports a resource estimate",
                      rc == "0" and "result=unknown" in report and "estimate context=" in report)
        report, rc = hosted.step(piper, render)[0]
        hosted.record("catalog and native paths produce identical Piper PCM",
                      rc == "0" and "E2 PIPER PASS" in report and "E2 EXPUNGED PASS" in report,
                      report.strip())
    summary = output / "summary.txt"
    summary.write_text("".join(f"{'PASS' if ok else 'FAIL'} {name}\n" for name, ok, _ in hosted.results))
    print(f"Evidence: {summary}")
    return 0 if all(ok for _, ok, _ in hosted.results) else 1


if __name__ == "__main__":
    hosted.enter_mount_namespace()
    raise SystemExit(main())
