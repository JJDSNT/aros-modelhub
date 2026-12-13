#!/usr/bin/env python3
"""E1 hosted x86_64 qualification of passarela.library (ISSUE-0001).

Runs in a private writable copy of the pair's reference guest:
  boot 1  pascheck: API regression (SHA-256 vectors on mbedcrypto, quick check
          vs integrity, offline, recovery, manifests, cancel, leases,
          concurrency, expunge).
  boot 2  Passarela CLI on real fixtures (SmolLM GGUF, Piper and JVscribe
          multi-file packages) and a sparse file over 4 GiB.
  boot 3  after a reboot: the catalog persists; resolve and verify.
Digests reported inside AROS are compared with sha256 computed on Linux.
Evidence: .passarela-build/checks/e1/ (logs and summary.txt)."""
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / ".passarela-build"
STAGE = BUILD / "hosted-x86_64/stage"
OUT = BUILD / "checks/e1"
FIXTURES = BUILD / "downloads/fixtures"
# Fixtures already verified by aros-inference may seed the download cache;
# every file is checked against tests/fixtures.tsv either way.
SEED = Path(os.environ.get("PASSARELA_FIXTURE_SEED",
                           Path.home() / "aros-inference/.inference-build/downloads/test-fixtures"))
CRASH = re.compile(r"Trap signal|\[UserAlert\]|task suspended|Guru Meditation|Segmentation fault", re.I)
LARGE_BYTES = 5 * 1024 ** 3 + 12345  # sparse, over 4 GiB

results = []


def record(name, ok, detail=""):
    results.append((name, ok, detail))
    print(f"{'PASS' if ok else 'FAIL'} {name} {detail}".rstrip(), flush=True)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def fixtures():
    FIXTURES.mkdir(parents=True, exist_ok=True)
    found = {}
    for line in (ROOT / "tests/fixtures.tsv").read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        ident, name, url, digest = line.split("\t")[:4]
        target = FIXTURES / name
        if not target.is_file() or sha256(target) != digest:
            seed = SEED / name
            if seed.is_file() and sha256(seed) == digest:
                subprocess.run(["cp", "--reflink=auto", seed, target], check=True)
            else:
                subprocess.run(["curl", "-sSfL", "-o", f"{target}.part", url], check=True)
                Path(f"{target}.part").replace(target)
        if sha256(target) != digest:
            sys.exit(f"fixture {name}: SHA-256 mismatch")
        found[ident] = (target, digest)
    return found


def label(command):
    """Step marker in the guest log: the command without double quotes."""
    return command.replace('"', "")


def step(parts, command, default=("", "?")):
    return parts.get(label(command), [default])


def boot(guest, name, commands, timeout):
    """Replaces the startup sequence with commands; output goes to SYS:<name>.log."""
    log = guest / f"{name}.log"
    log.write_text("")
    script = ["FailAt 21", "SetClock LOAD", "Stack 262144", "Assign ENV: RAM:", "Assign T: RAM:"]
    for command in commands:
        script.append(f'Echo "> {label(command)}" >>SYS:{name}.log')
        script.append(f"{command} >>SYS:{name}.log")
        script.append(f'Echo "rc=$RC" >>SYS:{name}.log')
    script.append("C:Shutdown")
    (guest / "S/Startup-Sequence").write_text("\n".join(script) + "\n")
    boot_log = OUT / f"{name}.boot.log"
    started = time.monotonic()
    with boot_log.open("wb") as out:
        p = subprocess.Popen(["./boot/linux/AROSBootstrap"], cwd=guest, stdin=subprocess.PIPE,
                             stdout=out, stderr=subprocess.STDOUT, start_new_session=True)
        p.stdin.write(b"Execute S:Startup-Sequence\nEndCLI\n")
        p.stdin.close()
        crashed = False
        while p.poll() is None and time.monotonic() - started < timeout:
            if CRASH.search(boot_log.read_text(errors="replace")):
                crashed = True
                break
            time.sleep(0.1)
        if p.poll() is None:
            os.killpg(p.pid, 9)
            p.wait()
    shutil.copy2(log, OUT / f"{name}.log")
    text = log.read_text(errors="replace")
    elapsed = time.monotonic() - started
    record(f"{name}: guest ran without crash", not crashed, f"({elapsed:.1f} s)")
    return text


def sections(text):
    """Splits a boot log into {command: (output, rc)}."""
    parts = {}
    for block in re.split(r"^> ", text, flags=re.MULTILINE)[1:]:
        command, _, rest = block.partition("\n")
        m = re.search(r"^rc=(\S*)$", rest, re.MULTILINE)
        parts.setdefault(command, []).append((rest[:m.start()] if m else rest, m.group(1) if m else "?"))
    return parts


def digests_in(output):
    return re.findall(r"^file \d+ (\S+) .*sha256=([0-9a-f]{64})$", output, re.MULTILINE)


def main():
    sdk = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current")).resolve()
    if not (STAGE / "Libs/passarela.library").is_file():
        sys.exit("build first: make hosted-x86_64")
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    found = fixtures()
    guest = OUT / "guest"
    subprocess.run(["cp", "-a", "--reflink=auto", sdk / "guest", guest], check=True)
    shutil.rmtree(guest / "Developer")
    shutil.copy2(STAGE / "Libs/passarela.library", guest / "Libs")
    for tool in ("Passarela", "pascheck"):
        shutil.copy2(STAGE / "C" / tool, guest / "C")
    models = guest / "Models"
    models.mkdir()
    for path, _ in found.values():
        subprocess.run(["cp", "--reflink=auto", path, models / path.name], check=True)
    large = guest / "Large"
    large.mkdir()
    with open(large / "large.bin", "wb") as f:
        f.truncate(LARGE_BYTES - 8)
        f.seek(LARGE_BYTES - 8)
        f.write(b"PSTAIL!\n")
    large_digest = sha256(large / "large.bin")

    # Boot 1: API regression.
    text = boot(guest, "pascheck", ["MakeDir SYS:pascheck-root SYS:pascheck-data",
                                   "pascheck ROOT=SYS:pascheck-root DATA=SYS:pascheck-data"], 300)
    record("pascheck: all API checks", "pascheck=pass" in text,
           "; ".join(re.findall(r"^FAIL .*$", text, re.MULTILINE)[:8]))

    # Boot 2: CLI on real fixtures.
    register = [
        "Passarela REGISTER smollm SYS:Models/e4-model.gguf ROLES=weights MODALITY=text-generation "
        "LICENSE=Apache-2.0 PROVENANCE=\"SmolLM2-135M-Instruct Q4_K_M (QuantFactory)\"",
        "Passarela REGISTER piper SYS:Models/pt_BR-faber-medium.onnx "
        "SYS:Models/pt_BR-faber-medium.onnx.json ROLES=weights,config MODALITY=speech-synthesis",
        "Passarela REGISTER jvscribe SYS:Models/jvscribe.onnx SYS:Models/jvscribe-tokens.txt "
        "ROLES=weights,vocabulary FORMATS=onnx MODALITY=speech-recognition",
        "Passarela REGISTER large SYS:Large/large.bin ROLES=weights",
    ]
    text = boot(guest, "cli", ["MakeDir SYS:Passarela", "Assign PASSARELA: SYS:Passarela", *register,
                               "Passarela LIST", "Passarela INFO smollm", "Passarela INFO piper",
                               "Passarela INFO jvscribe"], 900)
    parts = sections(text)
    for command in register[:3]:
        out, rc = step(parts, command)[0]
        record(f"cli: {command.split()[2]} registered", rc == "0" and "registered" in out, out.strip()[:200])
    expected = {path.name: digest for path, digest in found.values()}
    reported = {}
    for alias in ("smollm", "piper", "jvscribe"):
        out, rc = step(parts, f"Passarela INFO {alias}")[0]
        reported.update(digests_in(out))
        record(f"cli: INFO {alias} rc", rc == "0", rc)
    for name, digest in expected.items():
        record(f"digest {name} equals Linux sha256", reported.get(name) == digest,
               f"aros={reported.get(name)} linux={digest}")
    info_smollm = step(parts, "Passarela INFO smollm")[0][0]
    record("smollm: format gguf inferred, license declared",
           "format=gguf(inferred)" in info_smollm and "license Apache-2.0 (declared)" in info_smollm)
    info_jv = step(parts, "Passarela INFO jvscribe")[0][0]
    record("jvscribe: two files, declared onnx, roles kept",
           "files 2 " in info_jv and "format=onnx(declared)" in info_jv and "role=vocabulary" in info_jv)
    # The hosted emul-handler reports sizes modulo 2^32 (bugs.md BUG-0001):
    # the volume is not large-file capable and registration must say so.
    out, rc = step(parts, register[3])[0]
    record("large: refused on a volume without 64-bit sizes", rc == "20" and
           "status file system cannot report this file's size" in out, out.strip()[:120])
    list_before = step(parts, "Passarela LIST")[0][0].strip()
    record("cli: LIST shows the three packages", "entries 3" in list_before, list_before[-60:])

    # Boot 3: persistence after reboot; resolve and verify.
    text = boot(guest, "reboot", ["Assign PASSARELA: SYS:Passarela", "Passarela LIST",
                                  "Passarela RESOLVE smollm", "Passarela VERIFY piper",
                                  "Passarela VERIFY jvscribe", "Passarela ASSESS smollm"], 900)
    parts = sections(text)
    list_after = step(parts, "Passarela LIST")[0][0].strip()
    record("reboot: LIST identical to before reboot", list_after == list_before and bool(list_after))
    out, rc = step(parts, "Passarela RESOLVE smollm")[0]
    record("reboot: RESOLVE smollm", rc == "0" and "availability=unchanged" in out and
           re.search(r"^  path \S+:Models/e4-model\.gguf$", out, re.MULTILINE) is not None, rc)
    for alias in ("piper", "jvscribe"):
        out, rc = step(parts, f"Passarela VERIFY {alias}")[0]
        record(f"reboot: VERIFY {alias}", rc == "0" and out.count("integrity=verified") == 2, rc)
    # No inference.library in this guest (E2): the assessment is unavailable.
    out, rc = step(parts, "Passarela ASSESS smollm")[0]
    record("no engine: ASSESS reports unavailable (rc 5)", rc == "5" and
           "result=unavailable" in out and "inference.library 7 or later is not available" in out, rc)

    # Boot 4: same size, same date, other content (changed on Linux). The
    # quick check cannot see it; integrity verification does (D2).
    config = models / "pt_BR-faber-medium.onnx.json"
    original = config.read_bytes()
    stat = config.stat()
    changed = bytearray(original)
    changed[10] = ord("X") if changed[10] != ord("X") else ord("Y")
    config.write_bytes(bytes(changed))
    os.utime(config, ns=(stat.st_atime_ns, stat.st_mtime_ns))
    text = boot(guest, "same-size", ["Assign PASSARELA: SYS:Passarela", "Passarela RESOLVE piper",
                                     "Passarela VERIFY piper", "Passarela INFO piper"], 300)
    parts = sections(text)
    out, rc = step(parts, "Passarela RESOLVE piper")[0]
    record("same-size change: quick check reports unchanged (rc 0)",
           rc == "0" and out.count("availability=unchanged") == 2, rc)
    out, rc = step(parts, "Passarela VERIFY piper")[0]
    record("same-size change: verification reports mismatch (rc 10)", rc == "10" and
           "integrity=mismatch" in out and "status integrity mismatch" in out, rc)
    out, rc = step(parts, "Passarela INFO piper")[0]
    record("same-size change: mismatch is recorded", rc == "0" and "last=mismatch" in out, rc)

    # Boot 5: size changed: the quick check reports modified; the original
    # content restored verifies again.
    config.write_bytes(original + b" ")
    text = boot(guest, "modified", ["Assign PASSARELA: SYS:Passarela", "Passarela RESOLVE piper"], 300)
    out, rc = step(sections(text), "Passarela RESOLVE piper")[0]
    record("size change: RESOLVE refuses with modified (rc 10)",
           rc == "10" and "availability=modified" in out and "status file modified" in out, rc)
    config.write_bytes(original)
    text = boot(guest, "restored", ["Assign PASSARELA: SYS:Passarela", "Passarela VERIFY piper",
                                    "Passarela RESOLVE piper"], 300)
    parts = sections(text)
    out, rc = step(parts, "Passarela VERIFY piper")[0]
    record("restored content: VERIFY passes", rc == "0" and out.count("integrity=verified") == 2, rc)
    out, rc = step(parts, "Passarela RESOLVE piper")[0]
    record("restored content: quick check baseline follows verification", rc == "0", rc)

    failed = [r for r in results if not r[1]]
    with (OUT / "summary.txt").open("w") as f:
        f.write(f"pair {sdk}\n")
        f.write(f"kernel {sha256(guest / 'boot/linux/kernel')}\n")
        f.write((BUILD / "hosted-x86_64/build-manifest.txt").read_text())
        for name, ok, detail in results:
            f.write(f"{'PASS' if ok else 'FAIL'} {name} {detail}".rstrip() + "\n")
        f.write(f"e1-hosted={'fail' if failed else 'pass'} ({len(results) - len(failed)}/{len(results)})\n")
    print(f"e1-hosted={'fail' if failed else 'pass'} ({len(results) - len(failed)}/{len(results)})")
    if not failed:
        shutil.rmtree(guest)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
