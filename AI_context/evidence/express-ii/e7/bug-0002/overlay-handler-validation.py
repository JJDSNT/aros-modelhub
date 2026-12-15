from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path.cwd()
sys.path.insert(0, str(root / 'tests'))
import hosted

hosted.enter_mount_namespace()
sdk = (Path.home() / 'aros-sdk/hosted-x86_64/current').resolve()
handler = (Path.home() / 'aros-build-base-linux-x86_64-codex/bin/linux-x86_64'
           / 'AROS/boot/linux/L/emul-handler')
stage = root.parent / 'inference/.inference-build/express-ii/owner-2e5c0ed/stage'
base = Path(tempfile.mkdtemp(prefix='bug-0002-patched-', dir=root / '.passarela-build/checks'))
client = base / 'client'
(client / 'C').mkdir(parents=True)
target = client / 'boot/linux/L/emul-handler'
target.parent.mkdir(parents=True)
shutil.copy2(handler, target)
subprocess.run([sdk / 'bin/x86_64-aros-gcc', root / 'AI_context/evidence/express-ii/e7/loader-probe.c',
                '-o', client / 'C/e7-loader'], check=True)
print(base, flush=True)
for name, command in (
    ('read', 'e7-loader read'),
    ('version', 'Version SYS:Libs/inference.library FILE'),
    ('segment', 'e7-loader segment'),
    ('library', 'e7-loader library'),
):
    hosted.OUT = base / name
    hosted.OUT.mkdir()
    guest = hosted.mount_guest(hosted.OUT, [client, stage, sdk / 'guest'], {})
    print(name, hosted.boot(guest, 'probe', [command], 8), flush=True)
