"""Private overlay guests for the hosted Passarela checks."""
import atexit
import json
import os
import shutil
import subprocess
import sys


def enter_mount_namespace():
    if os.environ.get("PASSARELA_MOUNT_NAMESPACE") != "1":
        env = dict(os.environ, PASSARELA_MOUNT_NAMESPACE="1")
        os.execvpe("unshare", ["unshare", "-Urm", sys.executable, *sys.argv], env)


def mount_guest(output, layers, models, *, model_directory=None, files=None):
    """Mount immutable inputs in precedence order and retain the writable layer."""
    upper = output / "upper"
    work = output / "overlay-work"
    guest = output / "guest"
    for directory in (upper, work, guest):
        directory.mkdir()

    mounted = []
    scratch_dirs = [work]

    def unmount():
        for path in reversed(mounted):
            subprocess.run(["umount", path], check=True)
        for scratch in scratch_dirs:
            internal = scratch / "work"
            if internal.exists():
                internal.chmod(0o700)
            shutil.rmtree(scratch)

    atexit.register(unmount)

    def overlay(lowers, writable, scratch, target):
        options = ",".join((
            "userxattr",
            "lowerdir=" + ":".join(map(str, lowers)),
            f"upperdir={writable}",
            f"workdir={scratch}",
        ))
        subprocess.run(["mount", "-t", "overlay", "overlay", "-o", options, target], check=True)
        mounted.append(target)

    overlay(layers, upper, work, guest)
    model_mount = guest / "Models"
    model_mount.mkdir(exist_ok=True)
    if model_directory is not None:
        model_upper = output / "models-upper"
        model_work = output / "models-work"
        model_upper.mkdir()
        model_work.mkdir()
        scratch_dirs.append(model_work)
        overlay([model_directory], model_upper, model_work, model_mount)
    else:
        for name, source in models.items():
            target = model_mount / name
            target.touch()
            subprocess.run(["mount", "--bind", source, target], check=True)
            mounted.append(target)
            subprocess.run(["mount", "-o", "remount,bind,ro", target], check=True)
    for name, source in (files or {}).items():
        target = guest / name
        if not target.is_file():
            raise FileNotFoundError(target)
        subprocess.run(["mount", "--bind", source, target], check=True)
        mounted.append(target)
        subprocess.run(["mount", "-o", "remount,bind,ro", target], check=True)
    (output / "guest-manifest.json").write_text(json.dumps({
        "lower_layers": [str(layer) for layer in layers],
        "models": {name: str(path) for name, path in models.items()},
        "bound_files": {name: str(path) for name, path in (files or {}).items()},
        "upper_layer": str(upper),
        "model_lower_layer": str(model_directory) if model_directory else None,
        "model_upper_layer": str(model_upper) if model_directory else None,
    }, indent=2) + "\n")
    return guest
