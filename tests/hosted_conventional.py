#!/usr/bin/env python3
"""Exercise the public conventional catalog commands on an AFS scratch volume."""
import hashlib
import os
import subprocess
import tempfile
from pathlib import Path

import hosted
from hosted_sqlite import prepare_afs


def main():
    sdk = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current")).resolve(strict=True)
    stage = hosted.BUILD / "conventional/library/stage"
    if not (stage / "Libs/passarela.library").is_file():
        raise SystemExit("build first: make hosted-x86_64-conventional")
    checks = hosted.BUILD / "checks"
    checks.mkdir(parents=True, exist_ok=True)
    hosted.OUT = Path(tempfile.mkdtemp(prefix="public-catalog-", dir=checks))
    extra = hosted.OUT / "clients"
    (extra / "C").mkdir(parents=True)
    subprocess.run([sdk / "bin/x86_64-aros-gcc", "-I", stage / "Developer/include",
                    hosted.ROOT / "tests/aros/hold_conventional_lease.c",
                    "-o", extra / "C/hold-conventional-lease"], check=True)
    guest = hosted.mount_guest(hosted.OUT, [extra, stage, sdk / "guest"], {})
    mount, format_disk = prepare_afs(guest, hosted.OUT)
    mount_extra, format_extra = prepare_afs(guest, hosted.OUT, "E6", "OfflineFixture")
    (guest / "weights-fixture").write_bytes(b"synthetic weights used for metadata qualification\n")
    (guest / "other-fixture").write_bytes(b"different synthetic weights\n")
    (guest / "config-fixture").write_bytes(b"{}\n")
    (guest / "consent").write_bytes(b"DELETE\n")
    (guest / "cancel").write_bytes(b"no\n")

    root_a = "ROOT=E4:ModelsA CONVENTIONAL"
    root_b = "ROOT=E4:ModelsB CONVENTIONAL"
    register = f"Passarela REGISTER voice E4:ModelsA/voice.onnx E4:ModelsA/voice.json ROLES=weights,config FORMATS=onnx,unknown {root_a}"
    copied = ("E4Scratch:ModelsA/copy/voice.onnx", "E4Scratch:ModelsA/copy/voice.json")
    placement = hashlib.sha256(b"".join(path.encode() + b"\0" for path in copied)).hexdigest()
    register_copy = f"Passarela REGISTER voice E4:ModelsA/copy/voice.onnx E4:ModelsA/copy/voice.json ROLES=weights,config FORMATS=onnx,unknown {root_a}"
    list_placements = f"Passarela PLACEMENTS voice {root_a}"
    refresh = f"Passarela REFRESH voice PLACEMENT={placement} {root_a}"
    forget = f"Passarela FORGETMISSING voice PLACEMENT={placement} {root_a}"
    register_other = f"Passarela REGISTER voice E4:ModelsB/voice.onnx {root_b}"
    trash_paths = ("E4Scratch:ModelsA/trash.onnx", "E4Scratch:ModelsA/voice.json")
    trash_placement = hashlib.sha256(b"".join(path.encode() + b"\0" for path in trash_paths)).hexdigest()
    trash = f"Passarela REGISTER trash E4:ModelsA/trash.onnx E4:ModelsA/voice.json ROLES=weights,config {root_a}"
    trash_copy = f"Passarela REGISTER trash E4:ModelsA/copy/trash.onnx E4:ModelsA/copy/voice.json ROLES=weights,config {root_a}"
    delete = f"Passarela DELETE trash PLACEMENT={trash_placement} {root_a}"
    delete_yes = delete + " <SYS:consent"
    delete_no = delete + " <SYS:cancel"
    delete_discovered = "Passarela DELETEFILE E4:ModelsA/new.onnx CONVENTIONAL <SYS:consent"
    register_offline = f"Passarela REGISTER external E6:external.onnx {root_a}"
    offline_placement = hashlib.sha256(b"OfflineFixture:external.onnx\0").hexdigest()
    offline_refresh = f"Passarela REFRESH external PLACEMENT={offline_placement} {root_a}"
    offline_forget = f"Passarela FORGETMISSING external PLACEMENT={offline_placement} {root_a}"
    misuse = "Passarela REGISTER no-root E4:ModelsA/voice.onnx CONVENTIONAL"
    collision = "Passarela REGISTER collision E4:Collision/voice.onnx ROOT=E4:Collision CONVENTIONAL"
    resolve = "Passarela RESOLVE voice CONVENTIONAL"
    assigns = ["Assign MODELS: E4:ModelsA", "Assign MODELS: E4:ModelsB ADD"]
    commands = [
        mount, format_disk, mount_extra, format_extra, "Copy SYS:other-fixture E6:external.onnx",
        "MakeDir E4:ModelsA E4:ModelsB E4:Collision",
        "MakeDir E4:Collision/Passarela", "Copy SYS:weights-fixture E4:ModelsA/voice.onnx",
        "Copy SYS:config-fixture E4:ModelsA/voice.json", "Copy SYS:other-fixture E4:ModelsB/voice.onnx",
        "Copy SYS:weights-fixture E4:Collision/voice.onnx", *assigns,
        "MakeDir E4:ModelsA/copy", "Copy E4:ModelsA/voice.onnx E4:ModelsA/copy/voice.onnx",
        "Copy E4:ModelsA/voice.json E4:ModelsA/copy/voice.json",
        "Copy SYS:other-fixture E4:ModelsA/trash.onnx",
        "Copy SYS:other-fixture E4:ModelsA/copy/trash.onnx",
        misuse, collision, register, register_copy, list_placements, resolve, register_other, resolve, register_offline, trash,
    ]
    first = hosted.sections(hosted.boot(guest, "public-register", commands, 25))
    verify = f"Passarela VERIFY voice {root_a}"
    unregister = f"Passarela UNREGISTER voice {root_a}"
    list_models = "Passarela LIST CONVENTIONAL"
    discover = "Passarela DISCOVER CONVENTIONAL"
    commands = [
        mount, *assigns, delete_no,
        "Run >NIL: hold-conventional-lease E4:ModelsA trash", "Wait 1 SECS",
        "List RAM:passarela-lease-held", delete_yes, "Wait 5 SECS", trash_copy, delete_yes,
        "List E4:ModelsA/trash.onnx", "List E4:ModelsA/copy/trash.onnx",
        refresh, forget, "Delete E4:ModelsA/copy/voice.onnx", refresh, forget,
        list_placements, verify, offline_refresh, offline_forget, list_models, unregister, resolve,
        "Copy SYS:other-fixture E4:ModelsA/new.onnx", discover, delete_discovered, "List E4:ModelsA/new.onnx",
        "List E4:ModelsA/voice.onnx", "List E4:ModelsA/voice.json",
    ]
    reboot = hosted.sections(hosted.boot(guest, "public-reboot", commands, 25))

    def outcome(parts, command, title, expected, count=1):
        results = hosted.step(parts, command)
        hosted.record(title, len(results) == count and all(rc == expected for _, rc in results), str(results))

    outcome(first, register, "public registration on explicit root", "0")
    outcome(first, register_copy, "same revision registered at a second placement", "0")
    output, rc = hosted.step(first, list_placements)[0]
    hosted.record("both placements visible to CLI",
                  rc == "0" and output.count("placement ") == 2 and placement in output)
    outcome(first, register_other, "second catalog updated independently", "0")
    output, rc = hosted.step(first, misuse)[0]
    hosted.record("write without selected root refused", rc != "0" and "invalid argument" in output)
    output, rc = hosted.step(first, collision)[0]
    hosted.record("unowned reserved directory refused", rc != "0" and "unsupported" in output)
    matches = hosted.step(first, resolve)
    hosted.record("federated resolve finds one root and rejects ambiguity",
                  len(matches) == 2 and matches[0][1] == "0" and matches[1][1] != "0")
    refreshes = hosted.step(reboot, refresh)
    hosted.record("quick check distinguishes externally missing component",
                  len(refreshes) == 2 and "availability=unchanged" in refreshes[0][0] and
                  "availability=missing" in refreshes[1][0] and "integrity=unverified" in refreshes[1][0])
    corrections = hosted.step(reboot, forget)
    hosted.record("only confirmed missing placement can be forgotten",
                  len(corrections) == 2 and corrections[0][1] != "0" and corrections[1][1] == "0")
    output, rc = hosted.step(reboot, list_placements)[0]
    hosted.record("valid alternate retained after reconciliation",
                  rc == "0" and output.count("placement ") == 1 and placement not in output)
    outcome(reboot, verify, "restarted library resolves and verifies checksum", "0")
    canceled, rc = hosted.step(reboot, delete_no)[0]
    hosted.record("physical deletion requires confirmation", rc != "0" and "canceled" in canceled)
    outcome(reboot, "List RAM:passarela-lease-held", "separate consumer held a live lease", "0")
    attempts = hosted.step(reboot, delete_yes)
    hosted.record("physical deletion respects the lease and succeeds after release",
                  len(attempts) == 2 and attempts[0][1] != "0" and "busy" in attempts[0][0] and attempts[1][1] == "0",
                  str(attempts))
    outcome(reboot, "List E4:ModelsA/trash.onnx", "selected file removed physically", "20")
    outcome(reboot, "List E4:ModelsA/copy/trash.onnx", "other placement preserved", "0")
    outcome(reboot, delete_discovered, "confirmed deletion of an unregistered discovery", "0")
    outcome(reboot, "List E4:ModelsA/new.onnx", "unregistered file removed physically", "20")
    outcome(first, register_offline, "registered a file on an independent volume", "0")
    observed, rc = hosted.step(reboot, offline_refresh)[0]
    hosted.record("temporarily unmounted volume reports offline", rc == "0" and "availability=offline" in observed)
    observed, rc = hosted.step(reboot, offline_forget)[0]
    hosted.record("offline placement is preserved", rc != "0" and "unavailable" in observed)
    entries, rc = hosted.step(reboot, list_models)[0]
    hosted.record("list reports both roots and retains the offline record", rc == "0" and "entries 4" in entries)
    candidates, rc = hosted.step(reboot, discover)[0]
    hosted.record("discovery refresh finds an uncatalogued model on disk",
                  rc == "0" and "ModelsA/new.onnx format=onnx" in candidates and
                  "ModelsA/Passarela/" not in candidates and "ModelsA/copy/voice.onnx" not in candidates)
    outcome(reboot, unregister, "public unregister removes metadata", "0")
    output, rc = hosted.step(reboot, resolve)[0]
    hosted.record("other root remains resolvable", rc == "0" and "ModelsB" in output)
    outcome(reboot, "List E4:ModelsA/voice.onnx", "external weights preserved", "0")
    outcome(reboot, "List E4:ModelsA/voice.json", "external sidecar preserved", "0")
    summary = hosted.OUT / "summary.txt"
    summary.write_text("".join(f"{'PASS' if ok else 'FAIL'} {name}\n" for name, ok, _ in hosted.results))
    print(f"Evidence: {summary}")
    return 0 if all(ok for _, ok, _ in hosted.results) else 1


if __name__ == "__main__":
    hosted.enter_mount_namespace()
    raise SystemExit(main())
