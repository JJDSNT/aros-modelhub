#!/usr/bin/env python3
"""Exercise native MODELS: discovery through passarela.library and the CLI."""
import os
import tempfile
from pathlib import Path

import hosted


def main():
    sdk = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current")).resolve()
    if not (hosted.STAGE / "Libs/passarela.library").is_file():
        raise SystemExit("build first: make hosted-x86_64")
    checks = hosted.BUILD / "checks"
    checks.mkdir(parents=True, exist_ok=True)
    hosted.OUT = Path(tempfile.mkdtemp(prefix="roots-", dir=checks))
    guest = hosted.mount_guest(hosted.OUT, [hosted.STAGE, sdk / "guest"], {})
    command = "Passarela ROOTS"
    report = hosted.sections(hosted.boot(guest, "roots", [
        "Assign MODELS: REMOVE", command,
        "MakeDir SYS:ModelsOne RAM:ModelsTwo",
        "Assign MODELS: SYS:ModelsOne", command,
        "Assign MODELS: RAM:ModelsTwo ADD", command,
        "Assign MODELS: SYS:ModelsOne ADD", command,
    ], 15))
    calls = hosted.step(report, command)
    hosted.record("absent MODELS: fails cleanly", len(calls) == 4 and calls[0][1] != "0")
    if len(calls) == 4:
        for label, (output, rc), expected in zip(
            ("single root", "two roots", "duplicate assign target"),
            calls[1:],
            (["modelsone"], ["modelsone", "modelstwo"], ["modelsone", "modelstwo"]),
        ):
            # The root's physical volume name varies by bench.
            paths = [line.split(":", 1)[-1].lower() for line in output.splitlines()]
            hosted.record(label, rc == "0" and paths == expected, output.strip())
    return 0 if all(ok for _, ok, _ in hosted.results) else 1


if __name__ == "__main__":
    hosted.enter_mount_namespace()
    raise SystemExit(main())
