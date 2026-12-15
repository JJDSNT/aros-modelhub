#!/usr/bin/env python3
"""Experimental hosted SQLite file and cross-process locking checks for E4."""
import os
import re
import subprocess
import tempfile
from pathlib import Path
from zipfile import ZipFile

import hosted


def build_probe(sdk, work):
    rows = (hosted.ROOT / "ports/sources.tsv").read_text().splitlines()
    _, filename, url, digest, _ = next(row.split("\t") for row in rows if row.startswith("sqlite\t"))
    archive = hosted.BUILD / "downloads" / filename
    archive.parent.mkdir(parents=True, exist_ok=True)
    if not archive.exists():
        with tempfile.TemporaryDirectory(dir=archive.parent) as temporary:
            download = Path(temporary) / filename
            subprocess.run(["curl", "-fsSL", "-o", download, url], check=True)
            if hosted.sha256(download) != digest:
                raise RuntimeError("SQLite archive checksum mismatch")
            download.replace(archive)
    if hosted.sha256(archive) != digest:
        raise RuntimeError(f"SQLite archive checksum mismatch: {archive}")

    stage = work / "stage"
    (stage / "C").mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=work) as temporary:
        sources = Path(temporary)
        with ZipFile(archive) as bundle:
            directory = archive.stem
            source = bundle.read(f"{directory}/sqlite3.c").decode()
            # AROS SDK headers also define GLOBAL. Rename the amalgamation's macro only.
            (sources / "sqlite3.c").write_text(re.sub(r"\bGLOBAL\b", "SQLITE_GLOBAL", source))
            (sources / "sqlite3.h").write_bytes(bundle.read(f"{directory}/sqlite3.h"))
        subprocess.run([
            sdk / "bin/x86_64-aros-gcc", "-O1", "-I", sources,
            "-DSQLITE_OMIT_LOAD_EXTENSION", "-DSQLITE_OMIT_WAL",
            hosted.ROOT / "tests/aros/sqlite_probe.c", sources / "sqlite3.c",
            "-lpthread", "-lm", "-o", stage / "C/sqlite-probe",
        ], check=True)
    return stage


def main():
    sdk_root = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current"))
    sdk = sdk_root.resolve(strict=True)
    subprocess.run([Path.home() / "aros-sdk/tools/disk-check.sh", hosted.BUILD], check=True)
    checks = hosted.BUILD / "checks"
    checks.mkdir(parents=True, exist_ok=True)
    hosted.OUT = Path(tempfile.mkdtemp(prefix="sqlite-", dir=checks))
    work = hosted.OUT / "compile"
    work.mkdir()
    stage = build_probe(sdk, work)
    guest = hosted.mount_guest(hosted.OUT, [stage, sdk / "guest"], {})

    probe = "sqlite-probe SYS:passarela-test.db"
    read = f"{probe} read"
    create = f"{probe} create"
    first = hosted.sections(hosted.boot(guest, "locking", [
        create, read, f"Run >NIL: {probe} hold", "Wait 1 SECS",
        "List RAM:sqlite-ready", read, "Wait 5 SECS", read,
    ], 25))
    interrupted = hosted.sections(hosted.boot(guest, "interrupt", [
        f"Run >NIL: {probe} interrupt", "Wait 2 SECS", "List RAM:sqlite-ready",
    ], 12))
    journal = guest / "passarela-test.db-journal"
    hosted.record("rollback journal present after shutdown", journal.is_file())
    reboot = hosted.sections(hosted.boot(guest, "reboot", [read], 12))

    def check_result(steps, command, name, codes):
        outcomes = hosted.step(steps, command)
        hosted.record(name, [rc for _, rc in outcomes] == codes, str(outcomes))

    check_result(first, create, "file database committed", ["0"])
    check_result(first, "List RAM:sqlite-ready", "separate writer held transaction", ["0"])
    check_result(first, read, "reader blocked by writer, then sees rolled-back value", ["0", "5", "0"])
    check_result(interrupted, "List RAM:sqlite-ready", "interrupted writer reached transaction", ["0"])
    check_result(reboot, read, "only committed value survives guest restart", ["0"])
    report, _ = hosted.step(reboot, read)[0]
    hosted.record("SQLite replayed journal pages", bool(re.search(r"recovered [1-9]\d* pages?", report)))
    hosted.record("rollback journal removed after recovery", not journal.exists())
    summary = hosted.OUT / "summary.txt"
    summary.write_text("".join(f"{'PASS' if ok else 'FAIL'} {name}\n" for name, ok, _ in hosted.results))
    print(f"Evidence: {summary}")
    return 0 if all(ok for _, ok, _ in hosted.results) else 1


if __name__ == "__main__":
    hosted.enter_mount_namespace()
    raise SystemExit(main())
