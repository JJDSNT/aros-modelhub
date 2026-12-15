# ISSUE-0002 — Passarela Express II

Status: E4 and E5 accepted within hosted scope. E6 public administration accepted on hosted AFS, with graphical qualification in progress. E7 open.
Created: 2026-12-14

## Objective

Deliver the first functional native local model manager using the accepted storage architecture. Continue E1–E3 with E4–E13, without replacing the authoritative MM0–MM13 roadmap or expanding the historical Express scope. Local operation must work offline; remote capabilities remain part of the long-term architecture.

## Entry conditions and sequencing

First verify and complete the modular, intelligent incremental build priority, with dependency-aware rebuild and clean-build evidence. Preserve ISSUE-0001 evidence and the Inference ISSUE-0029 fix prerequisite for final E3 qualification. Reuse E1–E3 implementation and tests. Qualify dependencies just in time; E4 is not a requirement to port all candidates upfront. Independent work may overlap when contracts and prerequisites permit.

Read the architecture, local-store ADR, ecosystem research, security and integration contract. Follow SDK/workspace policies. Compare integrated subsystem ports, selective reuse and native composition as a dependency graph; record actual source, licenses, versions, footprint, linkage, tests and rationale. No candidate is mandatory.

## Deliveries (renumbered, sequential)

### Stage A — conventional local models

| Delivery | Functional outcome | Existing gates |
|---|---|---|
| E4 — Fundamental infrastructure | Inventory SDK, qualify initial dependencies and native filesystem behavior; preserve modular incremental build priority. | MM0 |
| E5 — Definitive catalog and discovery | SQLite per physical root, MODELS: multiassign, federated reads, directed writes, in-place registration and restart resolution. Design for all three modalities; qualify VFS, locking, malformed metadata, offline/read-only roots and reserved child collisions. | MM1 |
| E6 — Conventional administration | Metadata, integrity verification, external ownership and unregister without deleting user files; exclude managed internals from discovery. | MM1, MM8 conventional slice |
| E7 — Conventional integration | Evolve E2/E3, CLI and Zune/MUI; demonstrate conventional discovery, registration, inspection, resolution and compatible Inference execution offline, including direct loading without Passarela. | MM7/MM10/MM11 conventional slices |

### Stage B — managed local models, preserving Stage A

| Delivery | Functional outcome | Existing gates |
|---|---|---|
| E8 — Specialized infrastructure | Qualify additional ports and dependencies just in time; native locks, links, large-file capability, archive and OCI tooling. | MM0 |
| E9 — Catalog extension | Extend the same catalog for managed identities, revisions, components and ownership; preserve external records and prior regressions. | MM1 |
| E10 — Managed storage | Literal OCI Image Layout in isolated child (provisional Passarela/), verified streaming import, per-root deduplication, recoverable publication and reconciliation; disk full, corruption, interruption and digest filenames. | MM2 |
| E11 — ModelPack | Create/import simple and compound packages, immutable revisions, safe materialization, raw paths where compatible; cross-test reference tools, reject unsafe paths/media; voluntary import preserves source. | MM3, local MM5 slice |
| E12 — Managed lifecycle | Install, verify, update, rollback, remove and lease-aware GC; preserve usable revisions on failure, test concurrent use, recovery and external file isolation. | MM8 local slice |
| E13 — Hybrid integration | Unified optional discovery without duplicate internal blobs; CLI/Zune and Inference integration for both modes, compound resolution with leases, offline and absent-Passarela conventional tests. | MM7/MM10/MM11 local slices |

### Traceability to previous Express II numbering

| Previous | Revised |
|---|---|
| E4 | E4, E8 |
| E5 | E5, E9 |
| E6 | E10 |
| E7 | E11 |
| E8 | E6, E12 |
| E9 | E7, E13 |

E1–E3 and MM0–MM13 remain unchanged. Stage A is an independently usable release checkpoint; Stage B is cumulative. Independent tasks may overlap without bypassing prerequisites.

## Cumulative architecture: conventional, managed and remote

Express II is a progressive implementation of the definitive architecture, not a disposable local-only design. From E4/E5, review catalog schema, model identity, component roles, revisions, source/location references, ownership, service contracts, CLI and UI against conventional files, managed packages and remote execution references. Identity is not a physical path; a model may have multiple locations. Remote references may have no local weights, digest or file path; represent unknown metadata honestly and distinguish acquisition sources from execution endpoints. Resolution contracts must be extensible beyond local paths without requiring remote execution implementation now. Keep credentials out of catalog evidence and retain Inference authority over execution and egress. External records and remote references do not confer ownership of files or infrastructure. Use additive schema evolution where feasible, with migration/recovery evidence when necessary; do not freeze ABI or build speculative adapters. At E5 review representative conventional, managed and remote records/contracts (design fixtures, not claims of implemented remote support); at E7 and E13 review extension compatibility and preserve prior functional regressions. Later MM4/MM5/MM6/MM9/MM12 must extend, not gratuitously replace, the qualified foundations.

## Remote capability policy

- Mandatory: the local delivery works without a network, registry, cloud service or container runtime.
- Opportunistic: retain and integrate remote acquisition capabilities naturally supplied by selected ports when incremental effort is small and local delivery is not delayed. For example, qualify OCI registry acquisition through oci-c or another selected implementation during E4–E13 if appropriate. No artificial removal of upstream remote capability; no unqualified feature claims.
- Before exposing remote acquisition, qualify TLS/hostname validation, credential scope, redirects, authentication, bounded streaming, digest/size verification, cancellation, interruption/recovery and resume where supported. Record actual MM5 coverage; local interoperability alone is not remote qualification.
- Deferred by default: dedicated Hugging Face/Ollama adapters, remote execution endpoint catalog/discovery, and publishing to registries. Preserve MM4/MM5/MM6/MM9/MM12 and future publishing scope; no permanent architectural restrictions. Acquisition of weights for local use is distinct from remote execution references.

## Completion demonstration

Stage A (E7): demonstrate conventional registration without copying, restart, multiassign discovery, integrity verification, CLI/Zune inspection, unregister without deleting source, and compatible execution offline with direct loading independent of Passarela. Stage B (E13): retain Stage A regressions and demonstrate the following integrated acceptance.

On a qualified native bench, with networking unavailable, register an existing model without copying, create/import a managed simple and compound package, restart and resolve across MODELS: roots, inspect through CLI and Zune/MUI, execute a compatible model through Inference, verify, update, roll back and remove with lease-safe GC. Demonstrate deduplication and recovery from interrupted publication. Record language and non-language fixtures, actual filesystem limits (including BUG-0001), resource bounds and regression evidence. Do not claim unsupported large-file or target qualification. Optional remote acquisition has separate evidence and is not a completion prerequisite.

This issue defines an approved delivery plan, not completed implementation, a frozen ABI, or automatic completion of entire MM gates. Record progress and remaining acceptance criteria in the tracker. Preserve independent Inference loading and all accepted architecture decisions.

Coexistence acceptance is incorporated into the renumbered deliveries above. Test mixed roots, multiassign, offline/read-only roots and reserved-name collisions. Remote acquisition remains opportunistic.

## Coordinated Inference interventions (2026-12-14)

Passarela leads Express II sequencing; Inference owns technical changes and evidence. Consult the [Inference source review](https://github.com/JJDSNT/aros-inference/blob/main/docs/passarela-integration-review.md) before intervening. E5: inspect MODELS: defaults, explicit paths, multiassign and contracts; E7: conventional qualification and existing compatibility query integration (verify ISSUE-0028 status); E9–E11: assess compound loading and backend-specific sidecars/splits, implement only confirmed gaps; E12: coordinate leases across sessions and async work, prefer application/adapter ownership; E13: hybrid qualification. Remote integration remains MM9/MM12 and existing Inference gates. Preserve ISSUE-0029/E3 dependency and independent Inference priorities. Do not add recursive discovery to Inference solely for Passarela or impose OCI/SQLite/ModelPack dependencies. No new milestones or preemptive implementation issues; qualify actual gaps and record evidence in the respective repository.

## E4 work in progress

- Workspace branch: `codex/express-ii-e4-e7`, based on `9c3d5ca`.
- Replaced unconditional hosted rebuilds with a Make dependency graph for generated interfaces, native library, client helper, CLI, GUI and test tools. Verified a clean hosted x86_64 build, no-op repeat, GUI-only recompilation after touching its source, and the portable core checks.
- Converted hosted runners to mount overlays in a private namespace. E1 passed 33/33 in the overlay. E2/E3 runtime qualification remains pending.
- The qualified SDK has no SQLite files. The [AROS contrib port](https://github.com/aros-development-team/contrib/tree/master/sqlite3) packages SQLite 3.2.2 as a shell program with its own AROS OS layer. Use this layer as a reference when evaluating a maintained amalgamation. Native filesystem and rollback-journal locking qualification remain required before E5.
- SQLite 3.55.0 (official amalgamation, SHA3-256 `d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214`) compiled and linked for a native test executable after disambiguating the SQLite `GLOBAL` macro from the AROS SDK macro. The probe created and committed an in-memory database. The unadapted Unix VFS returned `SQLITE_CANTOPEN` for relative, `/SYS/`, and `RAM:` paths. The next qualification must adapt path and file operations and demonstrate cross-process rollback-journal locking before switching catalog persistence.

### Hosted SQLite locking and recovery probe

Reproduce with `python3 tests/hosted_sqlite.py` on the qualified hosted x86_64 pair `2026-12-12-37ec9a91d0-image`. The SQLite source ZIP is pinned in `ports/sources.tsv` and verified before compilation. The guest uses an overlay, and the harness saves both guest output and the summary.

- The Unix VFS expanded `SYS:sqlite-test.db` to `/System:/SYS:sqlite-test.db`. Passing the native path through made the open succeed, but `fcntl(F_SETLK)` returned `EINVAL` and the first write failed with extended code 3850 (`SQLITE_IOERR_LOCK`).
- DOS `LockRecord` returned `209` on both `SYS:` and `RAM:`. DOS `Lock(..., EXCLUSIVE_LOCK)` on the hosted `SYS:` volume admitted a second process while the first held the lock. On `RAM:`, the same operation returned `ERROR_OBJECT_IN_USE` (202) to both shared and exclusive contenders and was available after release.
- The probe serializes the entire database lifetime with one exclusive `RAM:` lock before entering SQLite's `unix-none` VFS. A second shell process was blocked while a writer held a transaction. After the writer closed, the reader saw the previously committed value.
- With a transaction still open at guest shutdown and a rollback journal present, the next boot replayed two pages, preserved the committed value, discarded the uncommitted table and removed the journal.
- The Unix VFS still logs `openDirectory(.)` with errno 22 when syncing journal directory metadata. The probe uses a standalone CLI, a single test lock and already-qualified native input paths. A production adapter still needs canonical physical-root identity, library runtime ownership, directory durability evidence and bounded concurrent catalog access before switching persistence in E5.

### E4 refinement: real volume barrier and independent library clients

`python3 tests/hosted_sqlite.py` builds a test variant of the normal `passarela.library` with a private probe vector and its own CRT owner, based on the Inference runtime approach. It uses two independent Shell processes against the resident library. The production vector list does not include the probe.

- AROS DOS `Flush(file)` drains its file buffer. The hosted `emul-handler` does not implement `ACTION_FLUSH`; the probe observed DOS error 209, and the adapter propagated `SQLITE_IOERR_DIR_FSYNC` before creating a database there.
- In the same hosted bench, the **native AFS handler** ran on a private image using `hostdisk.device`. At SDK revision `37ec9a91d0`, AFS `ACTION_FLUSH` writes dirty blocks and the root block, then issues `CMD_UPDATE` and checks its result. The Linux hostdisk backend implements that update via host `fsync`. The test does not claim these semantics for other handlers, device drivers or physical native hardware.
- The strict adapter preserves SQLite's file sync and uses the native volume barrier for journal namespace changes. It propagates barrier failures on sync and deletion. Injecting the unsupported `SYS:` barrier at a journal sync rejected the write with extended error 1290. The previous committed value remained readable.
- Hosted x86_64 on AFS/hostdisk: 17 checks passed, including lock contention between separate library consumers, error propagation, journal presence at the next boot, two pages replayed, and journal cleanup. Volume/device qualification on a native deployment stack remains separate.

### E5 started: MODELS: root discovery

`PasGetModelRoots` and `Passarela ROOTS` enumerate physical roots via the DOS multiassign API, show an unavailable root when its path cannot be resolved, and report the volume's DOS write-protection flag. The hosted regression checks absent assign, single root, two roots and duplicate targets. This is root discovery only. The per-root SQLite catalog, federated reads, directed writes and reserved-child validation remain open.

### E5 Inference checkpoint

The Inference remote `main` at [b381995](https://github.com/JJDSNT/aros-inference/tree/b381995fea38bca84081d041423e69819ea91ee4) includes the common architectural direction and the coordinated source review. Its runtime passes explicit native paths to the selected file backend through `InfLoadModelFile` and supports direct byte input in formats that have a memory loader. `MODELS:` appears in documentation, while the reviewed runtime has no separate default-root selection. Direct assign syntax and multiassign lookup therefore require backend-specific runtime evidence. The remote `main` still lacks `InfQueryModelFileA`; E2's `ee80285` is available in the existing Inference work. The model release API can leave a model alive through its session references, so the optional adapter contract requires sessions and asynchronous work to finish before dropping the package lease.

The conventional resolution section defines the agreed handoff for both projects. E7 requires corresponding Inference implementation and documentation, actual offline direct and resolved loads on both sides, and qualification of the reused query and runtime lifetime fix. The E5 source checkpoint alone does not close E7.

### E5 per-root storage and federation qualification

The SQLite catalog core reuses the existing manifest encoder, SHA-256 and case-insensitive aliases. Package rows are immutable by content identity. Placement rows group ordered component locations, mark external ownership, and retain DOS datestamps and verification metadata. Registration commits package, placement and alias together. The root visitor reports each physical catalog's result or unavailability separately. It never writes or chooses a root on behalf of the caller.

The AFS/hostdisk library qualification exercises two catalog databases, two complete placements with the same package ID, conflicting aliases, unrelated database refusal and restart resolution. The metadata-only unregister primitive removes one alias and preserves references from another alias or another root. All four external files kept their SHA-256 digests after unregistering. At this qualification stage the production CLI and library catalog entry points still used the existing Express storage. The public conventional profile below now covers native root selection, catalog directory ownership and public lease construction.

### E6 conventional administration acceptance

- **Unregister** removes catalog metadata only. **Delete files** is a separate explicit action against the selected physical placement, including a discovered placement that has no catalog registration. The interface confirms the exact physical target and planned files before executing deletion.
- Deletion obeys active leases and preserves other placements of the same package and files referenced by other models. The operation affects only the chosen conventional files and corresponding metadata. If a filesystem operation fails after some changes, reconciliation reports the resulting state and preserves all remaining references.
- Refresh and verification detect externally added, missing or modified files. A temporarily unavailable volume is distinct from confirmed absence. Keep valid alternate placements and support explicit correction or removal of stale records.
- Fast checks cover existence, availability and recorded metadata. Full integrity verification recalculates checksums. The user can invoke both checks, reconciliation, unregister and confirmed deletion from Passarela interfaces. These conventional operations do not require managed garbage collection.

### Recovered E5–E6 public checkpoint

The conventional hosted profile links SQLite and the qualified native VFS into the regular Passarela library vectors, without the qualification-only probe vector. The CLI exercises registration to an explicit physical root, federated reads, ambiguity handling, catalog directory ownership, confirmed physical deletion, metadata-only unregister, fast refresh, checksum verification, and correction of individually selected missing placements. The Zune viewer builds in conventional mode with refresh, checksum verification and administration of a selected root. Its interactive administration remains to be qualified. CLI discovery and deletion of an unregistered candidate were exercised on the scratch image.

The interrupted checkout was replayed against `7103365` in a persistent registered tree. A separate replay matched the recovered source edits, with two Makefile dependency corrections in the same file for absolute checkout paths and clean serial builds. The [public test results](../evidence/express-ii/e5-e6/public-catalog.txt) are from the AFS scratch-image bench on SDK `2026-12-12-37ec9a91d0-image`. Reproduce with `make hosted-x86_64-conventional` and `python3 tests/hosted_conventional.py`.

## E4–E6 hosted acceptance checkpoint

| Delivery | Disposition | Evidence and scope |
|---|---|---|
| E4 | Accepted on hosted x86_64 with AFS on hostdisk.device | 33/33 storage and library checks, including independent locking, rollback and failure propagation. The emul handler rejects the directory barrier. Native physical storage and other handlers remain unqualified. [Results](../evidence/express-ii/e5-e6/sqlite-library.txt) |
| E5 | Accepted for conventional hosted catalogs | Per-root SQLite, restart, explicit roots and federated multiassign resolution. Physical paths remain independent of model identity. [Public results](../evidence/express-ii/e5-e6/public-catalog.txt) |
| E6 | Public administration accepted on hosted AFS. Graphical acceptance in progress | CLI 29/29. Zune exercised discovery, confirmed deletion of an unregistered file and checksum verification unregistration that preserved the source, and confirmed registered-file deletion, with persistent results checked after guest restart. Remaining Zune coverage includes registration, placement selection, quick refresh and reconciliation. [GUI confirmation](../evidence/express-ii/gui/delete-request.png) · [Reboot checks](../evidence/express-ii/gui/admin-reboot.txt) |
