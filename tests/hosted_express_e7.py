#!/usr/bin/env python3
"""Conventional direct and catalog-resolved GGUF execution for Express II E7."""
import os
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
    subprocess.run([
        sdk / "bin/x86_64-aros-gcc", "-I", inference_stage / "Developer/include",
        inference / "tests/e4/conventional-path.c", "-o", client / "C/e7-direct",
    ], check=True)
    models = {"smollm.gguf": hosted.fixtures()["smollm"][0]}
    direct = "e7-direct SYS:Models/smollm.gguf MODELS:smollm.gguf"
    hosted.OUT = output / "direct"
    hosted.OUT.mkdir()
    guest = hosted.mount_guest(hosted.OUT, [client, inference_stage, sdk / "guest"], models)
    configure_memory(guest)
    direct_result = hosted.sections(hosted.boot(guest, "direct", [
        "MakeDir SYS:EmptyModels", "Assign MODELS: SYS:EmptyModels",
        "Assign MODELS: SYS:Models ADD", direct,
    ], 90))
    report, rc = hosted.step(direct_result, direct)[0]
    hosted.record("Inference native multiassign works with Passarela absent",
                  rc == "0" and "E7 DIRECT PASS" in report, report.strip())

    hosted.OUT = output / "resolved"
    hosted.OUT.mkdir()
    guest = hosted.mount_guest(hosted.OUT, [passarela_stage, inference_stage, sdk / "guest"], models)
    configure_memory(guest)
    mount, format_volume = prepare_afs(guest, hosted.OUT)
    register = "Passarela REGISTER smollm SYS:Models/smollm.gguf ROLES=weights ROOT=E4: CONVENTIONAL"
    resolved = "pasinfer language smollm MODELS:smollm.gguf CONVENTIONAL"
    result = hosted.sections(hosted.boot(guest, "resolved", [
        mount, format_volume, "Assign MODELS: E4:", "Assign MODELS: SYS:Models ADD", register,
        "Passarela ASSESS smollm CONVENTIONAL", resolved,
    ], 120))
    report, rc = hosted.step(result, register)[0]
    hosted.record("actual GGUF registered in place", rc == "0" and "registered" in report, report.strip())
    report, rc = hosted.step(result, resolved)[0]
    hosted.record("catalog and native paths produce the same golden tokens",
                  rc == "0" and "E2 LANGUAGE PASS" in report and "E2 EXPUNGED PASS" in report, report.strip())
    summary = output / "summary.txt"
    summary.write_text("".join(f"{'PASS' if ok else 'FAIL'} {name}\n" for name, ok, _ in hosted.results))
    print(f"Evidence: {summary}")
    return 0 if all(ok for _, ok, _ in hosted.results) else 1


if __name__ == "__main__":
    hosted.enter_mount_namespace()
    raise SystemExit(main())
