# Bug tracker

For each defect, record an identifier, status, reproduction, affected target, evidence, resolution and regression coverage.

## BUG-0001 — hosted emul-handler reports 64-bit file sizes modulo 2^32

- Status: open; external (AROS hosted platform); not a Passarela defect.
- Target: hosted x86_64, pair `2026-12-12-37ec9a91d0-image`, `System:` (emul-handler over the Linux file system).
- Reproduction: a 5,368,721,465-byte sparse file. Results:
  - `GetFileSize64` and `ExamineFH` `fib_Size` return 1,073,754,169, the size modulo 2^32;
  - `Seek64(file, 0, OFFSET_END)` returns 0;
  - `GetFilePosition64` returns 1 afterwards.
  - Sequential `Read` returns all bytes.
  - Reproduction source and output: [`size64-probe.c`](evidence/e1/2026-12-13-hosted-x86_64/size64-probe.c), [`size64-probe.txt`](evidence/e1/2026-12-13-hosted-x86_64/size64-probe.txt).
- Impact: the E1 acceptance item "file over 4 GiB sized and hashed on a capable volume" cannot be qualified on this volume.
- Passarela handling: hashing reads to the end of the file. When more bytes are read than the reported size, by whole multiples of 4 GiB, registration and verification fail with `PAS_LARGE_FILE` and the catalog is unchanged.
- Regression: `tests/hosted.py`, check "large: refused on a volume without 64-bit sizes".
- Resolution path: qualify large files on a large-file-capable volume (to be identified), or report the emul-handler issue upstream after confirming it against the AROS source.

## BUG-0002 — AROS hosted stalls while opening Inference through the overlay lower layer

Root cause reproduced on the WSL2 hosted bench. On the x86_64 hosted reference bench, a native probe disabled
requesters and called DOS `Open()` on `SYS:Libs/inference.library`
(23,157,416 bytes). The run stopped after printing “before Open” and exceeded
the 10-second deadline. `Version FILE`, `LoadSeg` and `OpenLibrary` stalled
on the same layer. With the same binary bind-mounted read-only over a
placeholder in the merged view, the native probe opened it, read 64 bytes,
and returned zero. The AROS handler and overlay interaction remain unverified
at source level. Native AROS behavior remains unqualified.
[Lower-layer output](evidence/express-ii/e7/overlay-lower-read.txt) ·
[Read-only bind control](evidence/express-ii/e7/readonly-bind-read.txt)

The resumed investigation reproduced the failure at the host syscall boundary.
The Unix emul-handler opens existing files with `O_RDWR`, triggering an
overlay copy-up even for a DOS read. The combination of the 5 ms hosted
`SIGALRM` interval and `SA_RESTART` stalled the opening on the observed WSL2
host. A standalone Linux reproducer also stalled at the same interval.
Disabling restart exposed `EINTR`; masking only `SIGALRM` around the guest
host open let the original `O_RDWR` complete. A 20 ms timer did not reproduce
the stall. This establishes the conditions on the observed host. The candidate
Unix emul-handler correction still requires a built-module overlay regression.
[Experiments and reproducer](evidence/express-ii/e7/bug-0002/results.txt)

## Inference ISSUE-0029 — resident library uses the first consumer’s CRT context

The AI-free owner experiment has passed in Inference. This failure requires a successful
library open and a second independent consumer of the resident library.
It concerns the lifetime and ownership of the first opener’s per-task
`posixc` context. The recovered Inference branch contains the CRT-owner
variant. Final independent-consumer qualification remains open.
[Inference issue record](https://github.com/JJDSNT/aros-inference/blob/codex/passarela-express-ii/AI_context/current_state.md)
