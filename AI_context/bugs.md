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
