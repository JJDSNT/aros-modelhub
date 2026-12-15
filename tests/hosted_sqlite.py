#!/usr/bin/env python3
"""SQLite journal barriers and locking on an AFS image in the hosted bench."""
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

    output = work / "library"
    stage = output / "stage"
    cc = sdk / "bin/x86_64-aros-gcc"
    conf = work / "passarela.conf"
    base_config = (hosted.ROOT / "src/passarela.conf").read_text()
    vector = "LONG PasProbeSqlite(CONST_STRPTR path, CONST_STRPTR action) (A0, A1)"
    conf.write_text(base_config.replace("##end cfunctionlist", vector + "\n##end cfunctionlist"))
    objects = []
    with tempfile.TemporaryDirectory(dir=work) as temporary:
        sources = Path(temporary)
        with ZipFile(archive) as bundle:
            directory = archive.stem
            source = bundle.read(f"{directory}/sqlite3.c").decode()
            # AROS SDK headers also define GLOBAL. Rename the amalgamation's macro only.
            (sources / "sqlite3.c").write_text(re.sub(r"\bGLOBAL\b", "SQLITE_GLOBAL", source))
            (sources / "sqlite3.h").write_bytes(bundle.read(f"{directory}/sqlite3.h"))
        for source_path in (
            "tests/aros/sqlite_probe.c", "tests/aros/sqlite_strict_vfs.c",
            "tests/aros/sqlite_crt.c", "src/aros/storage_barrier.c",
        ):
            source = hosted.ROOT / source_path
            obj = work / (source.stem + ".o")
            subprocess.run([
                cc, "-O1", "-I", sources, "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
                "-DSQLITE_OMIT_LOAD_EXTENSION", "-DSQLITE_OMIT_WAL", "-DSQLITE_TEMP_STORE=3",
                "-c", source, "-o", obj,
            ], check=True)
            objects.append(obj)

    subprocess.run([
        "make", "-j4", "hosted-x86_64", f"OUT={output}", f"AROS_SDK={sdk}",
        f"PASSARELA_CONF={conf}", "PASSARELA_EXTRA_OBJECTS=" + " ".join(map(str, objects)),
        "PASSARELA_EXTRA_LIBS=-lpthread -lm",
    ], cwd=hosted.ROOT, check=True)
    subprocess.run([
        cc, "-I", stage / "Developer/include", hosted.ROOT / "tests/aros/sqlite_consumer.c",
        "-o", stage / "C/sqlite-probe",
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

    image = hosted.OUT / "afs.img"
    with image.open("wb") as disk:
        disk.truncate(8 * 1024 * 1024)
    (guest / "E4Mount").write_text(f"""
E4:
    FileSystem = L:afs-handler
    Device = hostdisk.device
    Unit = "{image}"
    BlockSize = 512
    Surfaces = 1
    BlocksPerTrack = 32
    LowCyl = 0
    HighCyl = 511
    Reserved = 2
    DosType = 0x444f5301
    Activate = 1
#
""")
    mount = "Mount E4: FROM SYS:E4Mount"
    format_disk = "SYS:System/Format DRIVE E4: NAME E4Scratch QUICK NOICONS"
    probe = "sqlite-probe E4:passarela-test.db"
    read = f"{probe} read"
    create = f"{probe} create"
    sync_error = f"{probe} sync-error"
    unsupported = "sqlite-probe SYS:unsupported.db create"
    first = hosted.sections(hosted.boot(guest, "locking", [
        unsupported, mount, format_disk, create, sync_error, read,
        f"Run >NIL: {probe} hold", "Wait 1 SECS", "List RAM:sqlite-ready",
        read, "Wait 5 SECS", read,
    ], 25))
    journal = "List E4:passarela-test.db-journal"
    interrupted = hosted.sections(hosted.boot(guest, "interrupt", [
        mount, f"Run >NIL: {probe} interrupt", "Wait 2 SECS", "List RAM:sqlite-ready",
    ], 12))
    reboot = hosted.sections(hosted.boot(guest, "reboot", [mount, journal, read, journal], 12))

    def check_result(steps, command, name, codes):
        outcomes = hosted.step(steps, command)
        hosted.record(name, [rc for _, rc in outcomes] == codes, str(outcomes))

    check_result(first, unsupported, "hosted volume rejected without a barrier", ["20"])
    output, _ = hosted.step(first, unsupported)[0]
    hosted.record("barrier error reaches SQLite", "sqlite=1290" in output)
    hosted.record("rejected volume unchanged", not (guest / "unsupported.db").exists())
    check_result(first, format_disk, "native AFS handler formatted scratch image", ["0"])
    check_result(first, create, "file database committed", ["0"])
    check_result(first, sync_error, "failed journal sync rejects the transaction", ["20"])
    output, _ = hosted.step(first, sync_error)[0]
    hosted.record("journal sync error reaches SQLite", "sqlite=1290" in output)
    check_result(first, "List RAM:sqlite-ready", "separate writer held transaction", ["0"])
    check_result(first, read, "reader blocked by writer, then sees rolled-back value", ["0", "5", "0"])
    check_result(interrupted, "List RAM:sqlite-ready", "interrupted writer reached transaction", ["0"])
    check_result(reboot, read, "only committed value survives guest restart", ["0"])
    report, _ = hosted.step(reboot, read)[0]
    hosted.record("SQLite replayed journal pages", bool(re.search(r"recovered [1-9]\d* pages?", report)))
    check_result(reboot, journal, "journal present after shutdown and removed after recovery", ["0", "20"])
    hosted.record("recovered journal path is absent", "object not found" in hosted.step(reboot, journal)[1][0])
    summary = hosted.OUT / "summary.txt"
    summary.write_text("".join(f"{'PASS' if ok else 'FAIL'} {name}\n" for name, ok, _ in hosted.results))
    print(f"Evidence: {summary}")
    return 0 if all(ok for _, ok, _ in hosted.results) else 1


if __name__ == "__main__":
    hosted.enter_mount_namespace()
    raise SystemExit(main())
