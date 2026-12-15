# Follow-up tracker

Record deferred findings with rationale, dependencies and links to relevant issues or evidence. The functional roadmap remains in docs/roadmap.md; this file does not duplicate it.

| Item | Rationale | Depends on | Origin |
|---|---|---|---|
| Asynchronous job API (bounded queue, progress, cancel, one terminal result) | Express hashes synchronously with a progress/cancel hook; transfers need jobs | MM4 | ISSUE-0001 D7 |
| Persist compatibility and execution evidence (contract operation 6) | Express returns assessments without storing them | E2, MM7/MM12 | ISSUE-0001 D8 |
| Inference property "file retained after load" to allow early lease release | Leases are held until InfReleaseModel for now | Inference M6/M8 | ISSUE-0001 D4 |
| Format identification by Inference for unknown files | Passarela only declares or sniffs container magic | Inference query (D8) | ISSUE-0001 D6 |
| Unregister/removal with lease checks; managed storage and import | Outside the Express scope | MM2, MM8 | ISSUE-0001 scope |
| Catalog notifications, multiple storage volumes | Non-binding review candidates | MM8, MM11 | architecture-review-notes |
| m68k qualification of the library | Express qualifies hosted x86_64 only | m68k pair, MM13 | ISSUE-0001 D11 |
| Qualify a file over 4 GiB on a large-file-capable volume | Hosted emul-handler truncates sizes (BUG-0001) | A capable volume for the target | ISSUE-0001 E1 |
| Disk-full fault injection for index and manifest writes | Only open failures are injected in E1 | A small volume or a fault hook | ISSUE-0001 E1 |
| Enumeration pairs aliases with packages in O(aliases × packages) | Acceptable at Express scale; sorted index allows a linear merge | Catalog size evidence | ISSUE-0001 E1 |
| Library calling convention for m68k (genmodule `cfunctionlist`, as aros-inference uses) | Register-based LVOs may be needed on m68k | m68k pair, MM13 | ISSUE-0001 D11 |
| Repeat the E2 sequence check without isolation once inference.library reuse across processes is fixed | aros-inference ISSUE-0029; E2 checks isolate per boot | ISSUE-0029 fix | ISSUE-0001 E2 |
| Merge aros-inference `e2-model-query` (model query, ISSUE-0028) and refresh `ports/inference` from its `main` | The Passarela build pins the branch commit `ee80285` | Owner merge | ISSUE-0001 E2 |
| Configuration tags of the model query (context length, session count) | Reserved; no consumer needs them in Express | Configurable contexts in Inference | ISSUE-0001 E2 |

## Express II hosted qualification

- E4 VFS, locking and storage checks passed 33/33 on qualified hosted AFS.
- E5/E6 public conventional administration passed 29/29 on hosted AFS.
  The checks cover persistence, federated resolution, quick status and
  checksum, reconciliation, unregistration, confirmed physical deletion,
  independent lease protection and preservation of shared files and other
  placements. See [public catalog results](evidence/express-ii/e5-e6/public-catalog.txt).
- Zune opened the conventional catalog and the labeled statistics preview
  with Passarela alone. See the [catalog](evidence/express-ii/gui/catalog.png)
  and [statistics preview](evidence/express-ii/gui/statistics-demo.png).
- E7 recorded eight preliminary hosted checks using the read-only bind control
  for the Inference library. These include direct GGUF with multiassign and
  Passarela absent, equal direct and catalog tokens, equal Piper PCM, and an
  ORT resource estimate. See [hosted integration output](evidence/express-ii/e7/hosted-integration.txt).
- Final E7 qualification remains pending. The overlay stall blocks the usual
  hosted guest deployment path. ISSUE-0029 leaves simultaneous or successive
  independent consumers of the resident Inference library to be qualified.
  The deferred engine-backed Zune compatibility exercise and native E7
  qualification remain outstanding. See [the separate issue records](bugs.md).

## Passarela branch consolidation

The persistent Passarela checkout now follows `main`. The qualified Zune
registered-file deletion check confirms after reboot that both the selected
file and its catalog placement were removed.
[Guest evidence](evidence/express-ii/gui/delete-registered-reboot.txt)

The original checkout retains the local recovery stash `0e2dc65`. It
contains an older E3 screenshot-runner change for modified, missing, empty
and absent-assign views. Its engine-backed run is unqualified and remains
a reference for later E3/E7 regression work.

## E7 resume checkpoint

- **BUG-0002, platform.** Linux overlayfs copy-up via `open(O_RDWR)`
  stalled with the hosted 5 ms timer and `SA_RESTART` in a standalone
  Linux reproducer. The native DOS probe reached the same syscall. The
  candidate Unix emul-handler defers virtual IRQs during a non-truncating
  writable host open and preserves the access mode and host error. It is
  experimental and published on the AROS fork at `509de0b`. The module
  target linked successfully. Its first overlay smoke reached the emergency
  Shell, where both `Execute` and `EndCLI` returned object not found. No
  probe command ran. Build the unmodified handler with the same toolchain
  and configuration to distinguish module compatibility from the patch.
  [Controls and failed boot logs](evidence/express-ii/e7/bug-0002/results.txt)
- **BUG-0002 acceptance.** Test the rebuilt handler as a single overlay
  layer over the reference guest. Run DOS Open/Read, Version FILE,
  LoadSeg and OpenLibrary on the unmodified lower-layer Inference binary
  with neither diagnostic interception nor a library bind. Exercise
  writes on existing files, protected input, and creation/truncation.
  Then run the E7 corpus through the same normal overlay. Keep the
  reference pair intact until any platform change is separately accepted.
- **ISSUE-0029, Inference.** Legacy and owner-linked versions of the same
  AI-free library reproduced and isolated the first consumer's umask.
  The owner passed repeated opens, concurrent consumers of shared
  allocated state, free, Expunge from another task and reopen. The
  dialogue profile relinked incrementally. Qualification with actual
  backend CRT calls, threads, callbacks, I/O and shared resources
  remains open. [Inference checkpoint and integration plan](https://github.com/JJDSNT/aros-inference/blob/codex/passarela-express-ii/AI_context/current_state.md)
- **E7.** Pending the normal overlay run, resident backend and catalog
  regressions, engine-backed Zune compatibility, and final contract
  and evidence synchronization. The test checkpoint adds resident
  consumer scenarios for these runs. The local E3 screenshot stash
  remains preserved for the Zune regression.
