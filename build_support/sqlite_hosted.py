#!/usr/bin/env python3
"""Build Passarela with the conventional SQLite catalog on hosted x86_64."""
import fcntl
import hashlib
import os
import re
import subprocess
import tempfile
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / ".passarela-build"


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def write_if_changed(path, contents):
    if not path.is_file() or path.read_bytes() != contents:
        path.write_bytes(contents)


def build_catalog(sdk, work, probe=False):
    with (work / "build.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        return build_locked(sdk, work, probe)


def build_locked(sdk, work, probe):
    rows = (ROOT / "ports/sources.tsv").read_text().splitlines()
    _, filename, url, digest, _ = next(row.split("\t") for row in rows if row.startswith("sqlite\t"))
    archive = BUILD / "downloads" / filename
    archive.parent.mkdir(parents=True, exist_ok=True)
    if not archive.exists():
        with tempfile.TemporaryDirectory(dir=archive.parent) as temporary:
            download = Path(temporary) / filename
            subprocess.run(["curl", "-fsSL", "-o", download, url], check=True)
            if sha256(download) != digest:
                raise RuntimeError("SQLite archive checksum mismatch")
            download.replace(archive)
    if sha256(archive) != digest:
        raise RuntimeError(f"SQLite archive checksum mismatch: {archive}")

    output = work / "library"
    stage = output / "stage"
    cc = sdk / "bin/x86_64-aros-gcc"
    conf = work / "passarela.conf"
    base_config = (ROOT / "src/passarela.conf").read_text()
    vector = "LONG PasProbeSqlite(CONST_STRPTR path, CONST_STRPTR action) (A0, A1)"
    config = base_config.replace("##end cfunctionlist", vector + "\n##end cfunctionlist") if probe else base_config
    write_if_changed(conf, config.encode())
    objects = []
    jobs = []
    with ZipFile(archive) as bundle:
        header = bundle.read(f"{archive.stem}/sqlite3.h")
    write_if_changed(work / "sqlite3.h", header)

    inputs = {
        "src/aros/sqlite_vfs.c": ["src/aros/storage_barrier.h"],
        "src/aros/sqlite_crt.c": [],
        "src/aros/storage_barrier.c": ["src/aros/storage_barrier.h"],
        "src/core/sqlite_catalog.c": ["src/core/sqlite_catalog.h", "src/core/core.h"],
    }
    if probe:
        inputs.update({
            "tests/aros/sqlite_probe.c": [],
            "tests/aros/sqlite_catalog_probe.c": ["src/core/sqlite_catalog.h", "src/core/core.h"],
        })
    common = (digest, str(sdk), sha256(sdk / "pair.json"), sha256(Path(__file__)), str(probe))
    for source_path, dependencies in inputs.items():
        source = ROOT / source_path
        obj = work / (source.stem + ".o")
        stamp = obj.with_suffix(".inputs")
        key = ("\n".join((*common, sha256(source), *(sha256(ROOT / dep) for dep in dependencies)))
               + "\n").encode()
        objects.append(obj)
        if not obj.is_file() or not stamp.is_file() or stamp.read_bytes() != key:
            jobs.append((source, obj, stamp, key))

    if jobs:
        with tempfile.TemporaryDirectory(dir=work) as temporary:
            sources = Path(temporary)
            if any(source.name == "sqlite_vfs.c" for source, *_ in jobs):
                with ZipFile(archive) as bundle:
                    source = bundle.read(f"{archive.stem}/sqlite3.c").decode()
                # AROS SDK headers also define GLOBAL.
                (sources / "sqlite3.c").write_text(re.sub(r"\bGLOBAL\b", "SQLITE_GLOBAL", source))
            for source, obj, stamp, key in jobs:
                pending = sources / obj.name
                subprocess.run([
                    cc, "-O1", "-I", sources, "-I", work,
                    "-fno-pic", "-fno-pie", "-Wa,-mrelax-relocations=no",
                    "-DSQLITE_OMIT_LOAD_EXTENSION", "-DSQLITE_OMIT_WAL", "-DSQLITE_TEMP_STORE=3",
                    *(["-DPAS_SQLITE_TEST"] if probe else []), "-c", source, "-o", pending,
                ], check=True)
                pending.replace(obj)
                write_if_changed(stamp, key)

    jobserver = re.search(r"--jobserver-auth=(\d+),(\d+)", os.environ.get("MAKEFLAGS", ""))
    inherited = () if not jobserver else tuple(map(int, jobserver.groups()))
    subprocess.run([
        "make", "hosted-x86_64", f"OUT={output}", f"AROS_SDK={sdk}",
        f"PASSARELA_CONF={conf}", "PASSARELA_EXTRA_OBJECTS=" + " ".join(map(str, objects)),
        "PASSARELA_EXTRA_LIBS=-lpthread -lm",
        f"PASSARELA_EXTRA_CPPFLAGS=-DPAS_CONVENTIONAL_SQLITE -I{work}",
    ], cwd=ROOT, check=True, pass_fds=inherited)
    if probe:
        subprocess.run([
            cc, "-I", stage / "Developer/include", ROOT / "tests/aros/sqlite_consumer.c",
            "-o", stage / "C/sqlite-probe",
        ], check=True)
    return stage


if __name__ == "__main__":
    sdk = Path(os.environ.get("AROS_SDK", Path.home() / "aros-sdk/hosted-x86_64/current")).resolve(strict=True)
    subprocess.run([Path.home() / "aros-sdk/tools/disk-check.sh", BUILD], check=True)
    work = BUILD / "conventional"
    work.mkdir(parents=True, exist_ok=True)
    print(build_catalog(sdk, work))
