#!/usr/bin/env python3
"""SQLite journal barriers and locking on an AFS image in the hosted bench."""
import os
import re
import subprocess
import tempfile
from pathlib import Path
import sys

import hosted

sys.path.insert(0, str(hosted.ROOT / "build_support"))
from sqlite_hosted import build_catalog




def prepare_afs(guest, output, device="E4", label="E4Scratch"):
    image = output / f"afs-{device.lower()}.img"
    with image.open("wb") as disk:
        disk.truncate(8 * 1024 * 1024)
    mountlist = f"{device}Mount"
    (guest / mountlist).write_text(f"""
{device}:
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
    mount = f"Mount {device}: FROM SYS:{mountlist}"
    format_disk = f"SYS:System/Format DRIVE {device}: NAME {label} QUICK NOICONS"
    return mount, format_disk


def main():
    sdk_root = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current"))
    sdk = sdk_root.resolve(strict=True)
    subprocess.run([Path.home() / "aros-sdk/tools/disk-check.sh", hosted.BUILD], check=True)
    checks = hosted.BUILD / "checks"
    checks.mkdir(parents=True, exist_ok=True)
    hosted.OUT = Path(tempfile.mkdtemp(prefix="sqlite-", dir=checks))
    work = hosted.OUT / "compile"
    work.mkdir()
    stage = build_catalog(sdk, work, probe=True)
    guest = hosted.mount_guest(hosted.OUT, [stage, sdk / "guest"], {})

    mount, format_disk = prepare_afs(guest, hosted.OUT)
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
    weights = guest / "fixture-weights"
    config = guest / "fixture-config"
    weights.write_bytes(b"synthetic weights for catalog qualification\n")
    config.write_bytes(b"{}\n")
    (guest / "fixture-other").write_bytes(b"different synthetic weights\n")
    catalog = "sqlite-probe E4:catalog-a/catalog.db"
    other = "sqlite-probe E4:catalog-b/catalog.db"
    add_a = f"{catalog} catalog-add-a"
    add_b = f"{catalog} catalog-add-b"
    lookup = f"{catalog} catalog-read"
    scoped = f"{other} catalog-read"
    alias_lookup = f"{catalog} catalog-read-alias"
    foreign = "sqlite-probe E4:foreign.db catalog-foreign"
    retained = f"{catalog} catalog-retained"
    wrote = hosted.sections(hosted.boot(guest, "catalog-write", [
        mount, "MakeDir E4:set-a E4:set-b E4:catalog-a E4:catalog-b",
        "Copy SYS:fixture-weights E4:set-a/voice.onnx", "Copy SYS:fixture-config E4:set-a/voice.json",
        "Copy E4:set-a/voice.onnx E4:set-b/voice.onnx",
        "Copy E4:set-a/voice.json E4:set-b/voice.json",
        "Copy SYS:fixture-other E4:set-a/other.onnx",
        add_a, add_b, f"{catalog} catalog-conflict", f"{catalog} catalog-alias",
        f"{other} catalog-add-a", scoped, foreign,
    ], 25))
    resolved = hosted.sections(hosted.boot(guest, "catalog-reboot", [
        mount, lookup, scoped, f"{catalog} catalog-federate", f"{catalog} catalog-unregister", lookup, alias_lookup,
        f"{catalog} catalog-unregister-alias", alias_lookup, scoped,
        retained,
    ], 25))
    check_result(wrote, add_a, "first external placement registered", ["0"])
    check_result(wrote, add_b, "second external placement registered", ["0"])
    first_id = re.search(r"package=([0-9a-f]{64})", hosted.step(wrote, add_a)[0][0])
    second_id = re.search(r"package=([0-9a-f]{64})", hosted.step(wrote, add_b)[0][0])
    hosted.record("manifest identity independent of path", bool(first_id and second_id and
                                                              first_id[1] == second_id[1]))
    hosted.record("conflicting alias rejected", "catalog=4" in
                  hosted.step(wrote, f"{catalog} catalog-conflict")[0][0])
    hosted.record("unrelated database refused", "catalog=6" in hosted.step(wrote, foreign)[0][0])
    check_result(resolved, lookup, "catalog persisted, then alias was removed", ["0", "20"])
    locations = hosted.step(resolved, lookup)
    hosted.record("two complete placements survived reboot", "placements=2" in locations[0][0])
    check_result(resolved, alias_lookup, "second alias retained revision until removed", ["0", "20"])
    check_result(resolved, scoped, "different root kept its independent metadata", ["0", "0"])
    report, rc = hosted.step(resolved, f"{catalog} catalog-federate")[0]
    hosted.record("federation returned both catalogs and the offline root", rc == "0" and all(
        line in report for line in ("root=E4:catalog-a status=0 placements=2",
                                    "root=E4:catalog-b status=0 placements=1",
                                    "root=Offline:catalog status=10 placements=0")))
    report, rc = hosted.step(resolved, retained)[0]
    for placement in ("set-a", "set-b"):
        for filename, fixture in (("voice.onnx", weights), ("voice.json", config)):
            path = f"E4:{placement}/{filename}"
            expected = f"retained={path} sha256={hosted.sha256(fixture)}"
            hosted.record(f"source unchanged: {path}", rc == "0" and expected in report)
    summary = hosted.OUT / "summary.txt"
    summary.write_text("".join(f"{'PASS' if ok else 'FAIL'} {name}\n" for name, ok, _ in hosted.results))
    print(f"Evidence: {summary}")
    return 0 if all(ok for _, ok, _ in hosted.results) else 1


if __name__ == "__main__":
    hosted.enter_mount_namespace()
    raise SystemExit(main())
