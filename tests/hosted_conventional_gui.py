#!/usr/bin/env python3
"""Zune conventional catalog smoke test with Passarela as the only extra library."""
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time

import hosted
from hosted_sqlite import prepare_afs


def main():
    if not os.environ.get("DISPLAY"):
        raise SystemExit("run under xvfb-run -a")
    sdk = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current")).resolve(strict=True)
    stage = hosted.BUILD / "conventional/library/stage"
    if not (stage / "Tools/Passarela").is_file():
        raise SystemExit("build first: make hosted-x86_64-conventional")
    subprocess.run([Path.home() / "aros-sdk/tools/disk-check.sh", hosted.BUILD], check=True)
    checks = hosted.BUILD / "checks"
    checks.mkdir(parents=True, exist_ok=True)
    hosted.OUT = Path(tempfile.mkdtemp(prefix="conventional-gui-", dir=checks))
    guest = hosted.mount_guest(hosted.OUT, [stage, sdk / "guest"], {})
    mount, format_disk = prepare_afs(guest, hosted.OUT)
    (guest / "fixture").write_bytes(b"catalog fixture for independent Zune qualification\n")
    (guest / "discovery-fixture").write_bytes(b"unregistered discovery fixture\n")
    register = "Passarela REGISTER gui E4:Models/fixture.onnx ROLES=weights FORMATS=onnx ROOT=E4:Models CONVENTIONAL"
    # Format takes confirmation from stdin in the headless bootstrap. Under
    # X11 it opens a console window and waits for an interactive keystroke.
    display = os.environ.pop("DISPLAY")
    try:
        setup = hosted.sections(hosted.boot(guest, "setup", [
            mount, format_disk, "MakeDir E4:Models", "Copy SYS:fixture E4:Models/fixture.onnx", register,
            "Copy SYS:discovery-fixture E4:Models/new.onnx",
        ], 20))
    finally:
        os.environ["DISPLAY"] = display
    if hosted.step(setup, register)[0][1] != "0":
        return 1
    snapshots = (("catalog", ""), ("statistics-demo", "STATS DEMO"))
    for name, options in snapshots:
        if not snapshot(guest, mount, name, options):
            return 1
    display = os.environ.pop("DISPLAY")
    try:
        inspect = "Passarela REFRESH gui ROOT=E4:Models CONVENTIONAL"
        deleted = "List E4:Models/new.onnx"
        verification = hosted.sections(hosted.boot(guest, "inspect", [mount, inspect, deleted], 20))
    finally:
        os.environ["DISPLAY"] = display
    output, rc = hosted.step(verification, inspect)[0]
    if rc != "0" or "last=verified" not in output:
        print(f"FAIL Zune checksum verification did not persist: {output}")
        return 1
    output, rc = hosted.step(verification, deleted)[0]
    if rc == "0" or "object not found" not in output.lower():
        print(f"FAIL confirmed deletion of discovered file: {output}")
        return 1
    print("PASS Zune discovery and confirmed physical deletion of an unregistered file")
    print("PASS checksum button persisted verification through a guest restart")
    if not snapshot(guest, mount, "unregister", ""):
        return 1
    display = os.environ.pop("DISPLAY")
    try:
        preserved = "List E4:Models/fixture.onnx"
        result = hosted.sections(hosted.boot(guest, "inspect-unregister", [mount, inspect, preserved], 20))
    finally:
        os.environ["DISPLAY"] = display
    output, rc = hosted.step(result, inspect)[0]
    listing, file_rc = hosted.step(result, preserved)[0]
    if rc == "0" or "not found" not in output or file_rc != "0" or "fixture.onnx" not in listing:
        print(f"FAIL Zune unregistration did not preserve the source: {output} {listing}")
        return 1
    print("PASS Zune unregistration removed catalog metadata and preserved the source")
    display = os.environ.pop("DISPLAY")
    try:
        restored = hosted.sections(hosted.boot(guest, "restore", [mount, register], 20))
    finally:
        os.environ["DISPLAY"] = display
    if hosted.step(restored, register)[0][1] != "0":
        return 1
    if not snapshot(guest, mount, "delete-registered", ""):
        return 1
    display = os.environ.pop("DISPLAY")
    try:
        result = hosted.sections(hosted.boot(guest, "inspect-delete", [mount, inspect, preserved], 20))
    finally:
        os.environ["DISPLAY"] = display
    output, rc = hosted.step(result, inspect)[0]
    listing, file_rc = hosted.step(result, preserved)[0]
    if rc == "0" or "not found" not in output or file_rc == "0" or "object not found" not in listing.lower():
        print(f"FAIL Zune registered deletion did not remove the file and placement: {output} {listing}")
        return 1
    print("PASS Zune confirmed physical deletion removed the registered file and its catalog placement")
    print(f"PASS conventional Zune catalog and labeled statistics preview without Inference. Evidence: {hosted.OUT}")
    return 0


def snapshot(guest, mount, name, options):
    view = guest / "viewer.log"
    view.write_text("")
    (guest / "S/Startup-Sequence").write_text("\n".join([
        "FailAt 21", "Stack 262144", "Assign ENV: RAM:", "Assign T: RAM:", mount,
        "Assign MODELS: E4:Models",
        f"SYS:Tools/Passarela CONVENTIONAL ROOT=E4:Models SELECT=gui {options} >>SYS:viewer.log",
        "C:Shutdown",
    ]) + "\n")
    bootlog = hosted.OUT / f"{name}.boot.log"
    with bootlog.open("wb") as output:
        process = subprocess.Popen(["./boot/linux/AROSBootstrap"], cwd=guest, stdin=subprocess.PIPE,
                                   stdout=output, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            process.stdin.write(b"Execute S:Startup-Sequence\nEndCLI\n")
            process.stdin.close()
            deadline = time.monotonic() + 30
            while "E3 WINDOW OPEN" not in view.read_text(errors="replace"):
                if process.poll() is not None or time.monotonic() >= deadline:
                    print(bootlog.read_text(errors="replace"))
                    print(view.read_text(errors="replace"))
                    return False
                time.sleep(0.2)
            report = view.read_text(errors="replace")
            (hosted.OUT / f"{name}.log").write_text(report)
            if ("E3 CATALOG ROWS 1\n" not in report or
                ("DEMO" in options) != ("E3 STATISTICS DEMONSTRATION\n" in report)):
                print(report)
                return False
            time.sleep(0.5)
            subprocess.run(["import", "-window", "root", hosted.OUT / f"{name}.png"], check=True)
            if name == "catalog":
                click(479, 508)  # Verify checksum
                subprocess.run(["import", "-window", "root", hosted.OUT / "verified.png"], check=True)
                click(390, 271)  # Discovered files tab
                click(226, 525)  # Refresh discovered files
                subprocess.run(["import", "-window", "root", hosted.OUT / "discovery.png"], check=True)
                click(175, 299)  # Unregistered discovery
                click(560, 525)  # Request physical deletion
                subprocess.run(["import", "-window", "root", hosted.OUT / "delete-request.png"], check=True)
                click(528, 318)  # Cancel the first confirmation
                click(560, 525)  # Request deletion again
                click(262, 318)  # Approve the second confirmation
                subprocess.run(["import", "-window", "root", hosted.OUT / "after-delete.png"], check=True)
                click(88, 52)  # Window close gadget
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    print("FAIL Zune did not close after the window gadget was clicked")
                    return False
            if name == "unregister":
                click(394, 524)
                subprocess.run(["import", "-window", "root", hosted.OUT / "unregister-request.png"], check=True)
                click(275, 322)  # Confirm unregistration
                click(88, 52)  # Close the viewer
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    print("FAIL Zune did not close after confirming unregistration")
                    return False
            if name == "delete-registered":
                click(603, 524)
                subprocess.run(["import", "-window", "root", hosted.OUT / "delete-registered-request.png"], check=True)
                click(262, 335)  # Confirm physical deletion
                click(88, 52)  # Close the viewer
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    print("FAIL Zune did not close after confirming registered deletion")
                    return False
            return True
        finally:
            if process.poll() is None:
                os.killpg(process.pid, signal.SIGKILL)
            process.wait()


def click(x, y):
    subprocess.run(["xdotool", "mousemove", str(x), str(y), "click", "1"], check=True)
    time.sleep(0.4)


if __name__ == "__main__":
    hosted.enter_mount_namespace()
    raise SystemExit(main())
