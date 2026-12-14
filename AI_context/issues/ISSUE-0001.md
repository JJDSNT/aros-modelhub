# ISSUE-0001 — Passarela Express

Status: E1 in progress (2026-12-13); D1–D4 and D8 approved, D2 clarified
Created: 2026-12-13

## Objective

Deliver a first functional vertical increment of Passarela, preserving its long-term roadmap and independent operation.

## Deliveries (in order)

- E1 — Functional native passarela.library.
- E2 — Functional integration between Passarela and Inference, in accordance with the existing project documentation.
- E3 — Functional native Zune/MUI application for viewing local models.

## Planning responsibility

Before implementation, study the existing project documentation in full, including docs/roadmap.md, the architecture and the integration contract. The existing documentation is the authority for component responsibilities and integration design; this tracker defines delivery outcomes, not a new architecture. Record any gaps or contradictions and present them for review rather than assuming architectural decisions. Inspect the relevant Inference implementation and target SDK. Identify which roadmap points, partial milestones and prerequisites are necessary for each delivery. Record the resulting plan, dependencies, decisions and acceptance checks here. Do not assume that any entire milestone must be completed solely because it relates to a delivery. Select implementation mechanisms based on investigation, not on a predetermined design in this tracker.

## Scope

Keep the first increment focused on the three functional deliveries. Downloads, import/copy/storage management, updates, removal, remote models and KITTY integration are outside this increment unless an essential prerequisite is identified and agreed. The original roadmap remains unchanged.

Owner direction (2026-12-13): preserve the documented responsibilities; changes to Inference are acceptable when they make E2 functional, reusable and coherent with the architecture; introduce no permanent architectural limitation to simplify the first increment; keep implementation proportional to the three deliveries.

## Identity (2026-12-13)

Owner decision: the project is **Passarela**. This changes identity only; architecture, functionality and the approved decisions are unchanged.

| Element | Before | Now |
|---|---|---|
| Project | ModelHub | Passarela |
| Library | `modelhub.library` | `passarela.library` |
| Repository | `aros-modelhub` | `aros-passarela` |
| Shell command, graphical application | `ModelHub` | `Passarela` |
| Public API | `Mh*`, `MH_*`, `MHA_Root`, `struct Mh*`, `libraries/modelhub.h`, `ModelHubBase` | `Pas*`, `PAS_*`, `PASA_Root`, `struct Pas*`, `libraries/passarela.h`, `PassarelaBase` |
| Internal core | `mh_*` | `pas_*` |
| Catalog assign | `MODELHUB:` | `PASSARELA:` |
| Catalog formats | `modelhub-manifest 1`, `modelhub-index 1` | `passarela-manifest 1`, `passarela-index 1` |
| Build and tests | `.modelhub-build/`, `mhcheck`, `MODELHUB_FIXTURE_SEED` | `.passarela-build/`, `pascheck`, `PASSARELA_FIXTURE_SEED` |
| Integration contract | `docs/inference-modelhub-contract.md` | `docs/inference-passarela-contract.md` |

Retained as stable identifiers, because sibling repositories cite them: milestones MM0–MM13, deliveries E1–E3, issue numbers and the decisions D1–D11.

Consequences:
- The manifest header is part of the package id, so package ids computed before the rename differ from those computed now. No catalog existed outside test guests.
- The E1 evidence from before the rename keeps the old names as a historical record. It was revalidated after the rename (see E1 status).

## Investigation findings (2026-12-13)

Source findings, not executed tests.

- **Target and SDK.** Only hosted x86_64 has a qualified pair: `~/aros-sdk/hosted-x86_64/current` → `2026-12-12-37ec9a91d0-image` (AROS `37ec9a91d0`, GCC 10.5.0). Its `guest/Developer` provides:
  - mbedtls 3.6.7 headers and static `libmbedcrypto.a`. `sha256.o` depends only on `mbedtls_platform_zeroize`, but `platform_util.o` also pulls `gmtime` and `mbedtls_free`, which matter inside a shared library.
  - `dos64.library` (`Seek64`, `GetFileSize64`, `SetFileSize64`, `GetFilePosition64`). `FileInfoBlock` sizes are 32-bit.
  - muimaster, Zune and NList/NListview classes, plus expat and zlib.
  - No SQLite and no C JSON library.
  - No genmodule binary. aros-inference builds genmodule from a pinned AROS source archive.
- **Inference loading.**
  - `InfLoadModelFile(backend, format, path)` handles only GGUF v3 (llama.cpp) and ORT format files.
  - ncnn, SNN and MNIST models load from memory through `InfLoadModel(bytes)`.
  - llama.cpp loads with `use_mmap = false`, and ORT reads the whole file. Neither keeps the file open after load, but Inference exposes no property saying so.
  - Both backends already compute a pure estimate from the artifact (`read_metadata` + `estimate` for GGUF; file size for ORT), kept separate from `admit`. ADR 0002 lists a feasibility query as "kept possible, not implemented".
- **Consumer packages are multi-file.** The real fixtures in `aros-inference/tests/hosted-fixtures.tsv` include Piper (`.onnx` + `.onnx.json`) and JVscribe (`.onnx` + `tokens.txt`). The ORT-format files used at runtime are derived from those `.onnx` files. Sapience research (model-artifact-lifecycle) describes package identity as the ordered roles and digests of every required file.
- **Reusable patterns.**
  - aros-inference: Makefile plus Python driver, pair fingerprinting, genmodule from a pinned archive, private writable guest copies for checks (`tests/e3/run_hosted.py`).
  - aros-kitt: Zune application with checks under `xvfb-run -a`.

## Gaps and contradictions found

| # | Finding | Proposed handling |
|---|---|---|
| G1 | Architecture assumes immutable, content-addressed stored artifacts. Express excludes import and storage, so the files registered stay outside Passarela control and can change. | D1, D2: identity separated from location; verification state explicit. |
| G2 | The contract requires holding a lease "until all file use ends", but Inference does not report when a backend stops using a file. | D4: conservative rule; an Inference retention property is deferred. |
| G3 | Contract operations 2–4 and MM7 presuppose an Inference model query. ADR 0002 keeps it possible but unimplemented. | D8: add the query to Inference. |
| G4 | MM1 speaks of "local model identities", while architecture and Sapience research require multi-file packages. Single-file identity would be a permanent limitation. | D1: package identity covers all files from the start. |
| G5 | The contract assigns parsing to Inference, while Passarela must record format. Who identifies the format of a registered file is undefined. | D6: declared or magic-inferred, with evidence level; content parsing stays in Inference. |
| G6 | Architecture requires asynchronous jobs with progress and cancellation. Hashing a large local file is long-running, but Express has no transfers. | D7: synchronous operation with a progress and cancel hook, wrappable by a later job API. |
| G7 | The roadmap places the CLI at MM10 and the GUI at MM11. Express needs registration before MM10 and pulls a viewing subset of MM11 forward. The roadmap allows early CLI fixtures. | D9 |
| G8 | E2 needs Inference changes, but the next Inference increment is already scheduled (ISSUE-0026, build system). | Owner scheduling decision. |
| G9 | The MIT project license is still pending owner confirmation. | Confirm before the first code commit. |

## Proposed decisions

**A** marks decisions with relevant architectural consequences.

Owner review (2026-12-13):
- D1–D4 and D8 approved. D5–D7 and D9–D11 are followed as recorded.
- D2 clarified: keep the quick availability and change check distinct from cryptographic integrity verification (see D2).
- The MIT license is confirmed.
- aros-inference ISSUE-0026 remains that project's next increment. The Inference changes required by E2 belong to Passarela Express and do not wait for it.

### D1 (A) — Identity model

Three layers, as `architecture.md` separates them:

- **Artifact**: SHA-256 plus 64-bit size of one file's bytes.
- **Package revision**: a canonical manifest listing the ordered files, each with its role, relative name and artifact identity, plus the declared package metadata. The package id is the SHA-256 of the canonical manifest. A package revision is immutable.
- **Model name or alias**: a mutable pointer to a package revision.

A **source record** (kind, origin, registration time) and a **location** (where the bytes are now) are kept outside the identity. In Express the only source kind is `local-reference`.

Future evolution:
- MM2 adds a managed location for the same artifact digests without changing package ids.
- MM4–MM6 add source kinds with upstream revisions.
- MM9 remote references are a distinct reference kind that never carries a local digest.

Rejected: file path as identity; single-file identity; identity that includes the location.

### D2 (A) — Registration in place; quick check distinct from integrity verification

Registering a package hashes each file once, in bounded chunks, and records location, size and DOS datestamp. Nothing is copied.

Two distinct checks, reported in separate fields of the API and of the index records. Neither stands in for the other.

- **Quick check (availability and change)** runs on every resolve. It compares size and datestamp with the registration record and reports one of:
  - `unchanged`;
  - `modified`;
  - `missing`;
  - `offline`: the volume is absent; requesters are suppressed with `pr_WindowPtr = -1`.

  `unchanged` means only that the metadata matches. It is never reported as integrity.
- **Integrity verification (cryptographic)** runs only when requested, by an explicit verify operation or a resolve flag. It rehashes the content and reports `verified` or `mismatch`, with the time of verification. Otherwise integrity is reported as `unverified`, with the time of the last verification, if any.

`Referenced` remains a storage class beside `managed` (MM2). Managed copies later add the full immutability guarantee.

Rejected:
- Copying into a store: that is MM2 and outside the Express scope.
- Rehashing on every resolve: too costly for large models, especially on m68k.
- No hashing: it breaks identity.

### D3 (A) — Persistence

**Historical Express decision, superseded for future implementation on 2026-12-14:** see [accepted local model stores ADR](../../docs/adr/0001-local-model-stores.md). Replace PASSARELA: and provisional text persistence with MODELS:, OCI/ModelPack and SQLite; no legacy migration/fallback requirement. Preserve evidence below; SDK absence of SQLite is a qualification task, not a permanent rejection. D1 package identity must follow standard managed manifests rather than preserve provisional Express package IDs.

Catalog root:
- The default root is the logical assign `PASSARELA:`, which will also hold the future content store.
- A catalog-open tag can override it, for tests and future volumes.
- The library never creates assigns. A missing root is a clear error.

Layout:
- `Catalog/Packages/<package sha256>.manifest`: immutable, content-addressed text manifests. They are verified against their name when read.
- `Catalog/Index.<generation>`: the small mutable index of aliases, locations and verification records.
  - Each generation is written complete, with a trailing SHA-256.
  - Open loads the highest valid generation and keeps the previous one.
  - Stale temporaries are removed on open.
  - Correctness does not rely on atomic or durable rename.

Text format:
- versioned header, UTF-8;
- one `key value` per line, with escaping;
- explicit size and count limits;
- unknown keys tolerated;
- endian-neutral.

Rejected:
- SQLite: absent from the SDK, an extra dependency, and a cost for m68k.
- A binary format: endianness and debugging cost.
- `ENV:`/`ENVARC:`: preference semantics and a RAM copy.

### D4 (A) — Leases

- A successful resolve returns a lease. It is an in-memory object holding an immutable snapshot of the package's paths, roles, digests and status.
- Later catalog changes never invalidate a lease.
- The library refuses expunge while leases exist.
- Leases are not persisted: they end with their processes, and a reboot leaves none.
- Integration rule: hold the lease until `InfReleaseModel`. This is correct today and stays correct for future backends that map files.
- Future evolution: MM8 removal and garbage collection check leases. A later Inference "file retained after load" property could allow earlier release (follow-up).

### D5 — SHA-256

- Use mbedcrypto 3.6.7 from the SDK through an internal `pas_sha256` interface. This is the same library that MM0/MM4 TLS will use.
- MM0 slice checks:
  - library linkage without per-opener C runtime state, avoiding or replacing `platform_util.o`;
  - FIPS 180-4 vectors;
  - hosted throughput.
- Fallback: a vendored implementation behind the same interface.
- Reads use 64 KiB chunks and dos64 for sizes over 4 GiB.

### D6 — Metadata

Package fields:
- display name;
- modality: an open string, `unknown` by default;
- license: declared, `unknown` by default;
- provenance note and source record.

File fields:
- role, from an open vocabulary: `weights`, `tokenizer`, `config`, `vocabulary`, `other`;
- format.

Every value carries an evidence level: `declared`, `inferred` or `unknown`. Format is either declared or inferred from container magic only (GGUF v3; the ORT flatbuffer identifier); everything else is `unknown`.

Passarela does not parse model content. Descriptive metadata such as architecture and parameter count comes from Inference through E2 and is not persisted in Express. There is no universal schema before fixtures justify one.

### D7 — Library API and implementation rules

- genmodule library, version 0.x, with no ABI stability claim.
- A catalog handle, size-tagged versioned structures, TagItem options and a `struct Hook` for progress and cancellation.
- Operations (names illustrative): open/close catalog, register package, set alias, enumerate, describe, resolve → lease, lease file info, release lease, verify, assess (E2).
- Uses Exec, DOS, dos64 and utility only; no C runtime inside the library.
- Shared catalog state per root is protected by a SignalSemaphore. No lock is held while hashing or calling an adapter.
- Hashing runs synchronously in the caller's task and stays bounded. An asynchronous job API arrives with the transfers in MM4.

### D8 (A, cross-repository) — E2 integration

1. **In aros-inference** (M6 experimental interface, implementing ADR 0002's feasibility query), add a model query.
   - Input: backend or `AUTO`, format, path and configuration tags.
   - Output: a size-tagged report containing:
     - status `supported`, `unsupported` or `unknown`, with a reason;
     - descriptive metadata where the backend parses it;
     - the resource estimate (model, contiguous and session bytes), with unknown flags;
     - an advisory verdict against the memory available now, with a timestamp.
   - The query never loads a model or allocates weights.
   - Implemented for llama.cpp, reusing `read_metadata` and `estimate`, and for ORT. Other backends report `unknown`.
2. **In passarela.library**, an optional Inference adapter:
   - opens inference.library only when an assessment is requested;
   - maps Passarela formats to `INF_FORMAT_*`;
   - returns an engine-tagged assessment with evidence: library version, backend, profile and time;
   - reports `unavailable` when Inference is absent;
   - persists nothing in Express (contract operation 6 is deferred).
3. **Consumer path**: resolve alias → lease → assess → `InfLoadModelFile(path)`, or `InfLoadModel(bytes)` for memory-loaded formats → run → `InfReleaseModel` → release lease. This is demonstrated by a reusable client helper and checks.

Rejected:
- Resolve and load only, without an Inference change: it works, but leaves compatibility and MM7 empty.
- Passarela parsing GGUF/ORT itself: it violates Inference's authority.
- A reverse dependency, with Inference opening Passarela: forbidden by ADR 0002.

The Inference change needs its own Inference issue, and a scheduling decision relative to ISSUE-0026.

### D9 — Tools

- **CLI fixture**: a minimal Shell `Passarela` command (REGISTER, ALIAS, LIST, INFO, RESOLVE, VERIFY, ASSESS), as the roadmap allows ahead of MM10. It is not MM10 completion.
- **E3 application**: a Zune `Passarela` app showing a list, details, status and refresh, with compatibility on demand when the adapter is available.
- Both use only the public API.

### D10 — Build and tests

- Makefile plus a small driver following the aros-inference pattern.
- `AROS_SDK` defaults to the current pair.
- genmodule is built from an AROS archive pinned to the pair revision `37ec9a91d0` and locked by SHA-256.
- Builds are staged in the ignored `.passarela-build/`.
- Host unit tests (ASan/UBSan) cover the portable core.
- AROS checks run on private guest copies; the GUI checks use `xvfb-run -a`.
- Fixtures are acquired by hash from the locks of aros-inference.
- No shared host resource is needed, so there is no WORKSPACES entry. Register one if that changes.

### D11 — Target

- Express qualifies hosted x86_64 only.
- Code remains endian-neutral and m68k-conscious: explicit 64-bit types, bounded memory.
- m68k qualification stays in MM13.

## Plan per delivery

### E1 — passarela.library

Roadmap points:
- MM0 slice: SHA-256, dos64 file operations, genmodule build, bounded I/O; no HTTP/TLS.
- MM1: register, list and resolve; survives restart; rejects malformed metadata.
- MM3 subset: compound packages with roles, immutable revisions, safe paths, resolving a real model.
- MM8 slice: lease objects only.
- CLI fixture.

Steps:
1. Build skeleton, genmodule and pair checks; SHA-256 linkage and vectors.
2. Portable core (canonical manifest, index generations, parser bounds) with host tests.
3. Library: catalog, registration, aliases, enumeration, resolve and leases, verify.
4. CLI fixture.
5. Hosted qualification.

Acceptance:
- Host:
  - SHA-256 vectors, including empty input and one million `a`;
  - stable canonical manifest;
  - the parser rejects malformed, oversized, duplicate-path, traversal, absolute-path and unknown-version input, and tolerates unknown keys.
- Hosted AROS, packages:
  - register SmolLM GGUF (1 file), Piper (2 files) and JVscribe (2 files), with digests equal to host `sha256sum`;
  - alias, list and resolve;
  - the catalog persists across guest reboots.
- Hosted AROS, corruption and file state:
  - a corrupted newest index generation makes open fall back to the previous one;
  - a truncated or renamed manifest is rejected;
  - a modified file reports `modified`, a deleted file `missing`, an unmounted volume `offline`, with no requester;
  - verify detects changed content when size and date have been restored.
- Hosted AROS, robustness:
  - a file over 4 GiB is sized and hashed correctly, on a capable volume;
  - cancelling during hashing leaves the catalog unchanged;
  - an injected write failure preserves the previous index.
- Hosted AROS, leases and concurrency:
  - a lease survives alias changes;
  - expunge is refused while a lease is open;
  - two processes registering and resolving concurrently stay consistent.

### E2 — Passarela × Inference

Roadmap points:
- contract operations 2–5 (partial);
- MM7 partial, with CPU profiles;
- Inference M6 addition (D8).

Ordering: depends on E1 steps 1–3. The Inference query can proceed in parallel after E1 step 1.

Acceptance:
- Inference:
  - the query returns metadata and an estimate for SmolLM with no model allocation (`INFERENCE_TEST_ALLOCATIONS`);
  - an unsupported architecture reports `unsupported`;
  - an unknown format reports `unknown` or `unsupported`;
  - the ORT estimate is reported;
  - low memory yields an "insufficient" verdict with an unchanged estimate;
  - existing Inference regressions pass unchanged.
- Passarela:
  - assessing by alias reports `supported` with evidence;
  - without inference.library the assessment reports `unavailable`, and all E1 checks still pass.
- End to end:
  - a resolved SmolLM generates the same deterministic tokens as a direct-path load;
  - a resolved non-language package (Piper ORT plus config) loads and synthesizes through Inference;
  - the lease is held until `InfReleaseModel`.

### E3 — Zune/MUI viewer

Roadmap point: MM11 viewing subset. Depends on the E1 API. It can proceed in parallel with E2.

Acceptance:
- The application lists the E1 fixture catalog through the API: name, format, modality, size and status.
- Details show files, roles, digests, license and provenance.
- `modified` and `missing` states are visible.
- An empty catalog and a missing `PASSARELA:` show a clear message.
- Refresh shows packages registered by the CLI.
- On quit no lease remains and the library can be expunged.
- Evidence: screenshots and a log marker under `xvfb-run -a`. Compatibility is shown on demand when Inference is present.

## Deferred (see followup.md)

Asynchronous job API, evidence persistence, catalog notifications, multiple volumes, unregister and removal, import and copy, an Inference file-retention property, format identification by Inference, m68k qualification.

## Qualification and tracking

Demonstrate each delivery with real functional evidence and relevant regression tests. Record target, build, test results, limitations and commit references. Update current_state.md as work progresses; record bugs and deferred work in their respective trackers. No implementation or qualification has been performed yet.

## Progress

- 2026-12-13: decisions approved; E1 step 1 started.
- 2026-12-13: project renamed to Passarela (see Identity); E1 revalidated in full after the rename.
- 2026-12-13: E1 implemented and qualified on hosted x86_64, with one acceptance item blocked by the platform (see E1 status). Implementation commit `5ee4339`; evidence produced from the clean tree at `d3d9166`.
- 2026-12-13: owner accepted proceeding to E2. E2 implemented and functionally qualified on hosted x86_64; the integrated reuse of a resident inference.library is a known limitation of aros-inference (see E2 status).
- 2026-12-13: E2 consolidated from the clean tree `9ee7f67` (14/14 plus the KNOWN limitation; E1 33/33). Owner set the ISSUE-0029 fix as the priority before E3 qualification.
- 2026-12-13: E3 implementation started in parallel with the ISSUE-0029 fix: `src/gui/passarela_gui.c` (`SYS:Tools/Passarela`), list, details, refresh and on-demand assessment; first screenshot in `evidence/e3/2026-12-13-first-screenshot/`. Not qualified.

## E1 status (2026-12-13)

Target and build:
- hosted x86_64, pair `2026-12-12-37ec9a91d0-image` (kernel `8e76fe85…`);
- genmodule built from the AROS archive pinned in `ports/sources.tsv` (`641a9cda…`, identical to git `37ec9a91d0` `tools/genmodule`);
- library linked with mbedcrypto `sha256.o` only, with no C runtime members (link map checked).

Evidence:
- Current, after the rename: [`evidence/e1/2026-12-13-hosted-x86_64-passarela/`](../evidence/e1/2026-12-13-hosted-x86_64-passarela/summary.txt). Built from the clean tree at `b30da1d`; host tests pass and the hosted qualification passes 32/32, with the same acceptance results as below.
- Before the rename, with the ModelHub names: [`evidence/e1/2026-12-13-hosted-x86_64/`](../evidence/e1/2026-12-13-hosted-x86_64/summary.txt), from `d3d9166`.

Results before the rename:
- `make check-host`: pass;
- `make check-hosted-x86_64`: 32/32;
- repeated three more times on the same day without failure.

Acceptance:

| Check | Result |
|---|---|
| Host: SHA-256 vectors; stable canonical manifest; rejection of malformed, oversized, duplicate, traversal and absolute names, CR/NUL, overflow and unknown version; unknown keys tolerated | pass; a mutation check showed the tests catch injected defects |
| SHA-256 vectors on the SDK mbedcrypto, inside AROS | pass (pascheck) |
| SmolLM (1 file), Piper (2), JVscribe (2) registered; digests equal Linux `sha256sum`; alias, list, resolve | pass |
| Catalog persists across guest reboots (identical LIST) | pass |
| Corrupted or truncated newest index generation: previous one used; next write supersedes it | pass |
| Newer index version: neither bypassed nor overwritten (`PAS_UNSUPPORTED`) | pass |
| Truncated manifest, or another package's manifest under the name: rejected; re-registering republishes | pass |
| Quick check: `modified` on a size or date change, `missing` when deleted, `offline` for an unmounted volume, without a requester | pass |
| D2: same size, same date, other content: quick check `unchanged`; verification `mismatch`, recorded; restored content verifies again and resets the baseline (pascheck and the real Piper config) | pass |
| Cancelling during hashing leaves the catalog unchanged; a failed index write keeps the previous generation; stale manifest temporaries removed | pass |
| Leases survive alias replacement; expunge refused while a lease is open, allowed after release | pass |
| Two processes registering concurrently (16 packages) stay consistent | pass |
| File over 4 GiB sized and hashed on a capable volume | **not qualified**: the hosted volume is not large-file capable ([BUG-0001](../bugs.md)). The library refuses such a file explicitly (`PAS_LARGE_FILE`) and records nothing; checked with a 5 GiB sparse file |
| Disk full during an index write | not tested; covered only by the open-failure injection |

Implementation notes:
- The CLI uses AmigaDOS argument style: `REGISTER <alias> <path>... ROLES=… FORMATS=…`, since `ReadArgs` splits items at `=`. Its integrity switch is `HASH`, because a `VERIFY` switch captured the `VERIFY` action.
- `PasGetLeaseStatus` was added so that clients can resolve with `PAS_RESOLVE_ANY_STATE`, show the states of that operation and still obtain the library's strict verdict without hashing twice.
- The quick check depends on the file system's timestamp resolution: one second on the hosted emul-handler. A same-size rewrite within that resolution is visible only to verification, consistent with D2.
- AROS reports a missing volume and a missing file with the same error (205). `offline` is therefore decided from the DOS list.
- Stale temporaries are removed at the next catalog write rather than at open, so read-only use (E3) never modifies the catalog. This is a deviation from the D3 wording.

## E2 status (2026-12-13)

Implementation:
- aros-inference, branch `e2-model-query`, commit `ee80285` ([ISSUE-0028](https://github.com/JJDSNT/aros-inference/blob/e2-model-query/AI_context/issues/ISSUE-0028.md)): `InfQueryModelFileA`, library version 7, the feasibility query of its ADR 0002. It reports support with the reason a load would give, descriptive metadata, the resource estimate and an advisory admission verdict, without loading. llama.cpp shares the header read, family check and estimate with its load. ORT reports its file-size estimate with support unknown, because operator coverage is known only when the session is created.
- passarela.library 0.2: `PasAssess(lease, index, tags, assessment)` and `struct PasAssessment`, engine-neutral. The adapter (`src/aros/engine.c`) opens inference.library only for the call, maps `gguf` and `ort` to Inference formats, translates the report and adds evidence (engine, version, backend, profile, time). It persists nothing and holds no catalog lock. Without inference.library 7 the result is `unavailable`.
- The inference.library interface used to build the adapter is pinned in `ports/inference/` (copies of `inference.conf` and `libraries/inference.h` from `ee80285`, with SHA-256 sums). genmodule generates its headers at build time; Passarela does not install them.
- Consumer path: `libpasinference.a` with `<passarela/inference.h>`. `pas_inf_load` resolves, selects the weights file, assesses, refuses an unsupported model before loading, and calls `InfLoadModelFile`; `pas_inf_release` releases the model before the lease. `PAS_ENGINE` reports an engine refusal.
- CLI: `Passarela ASSESS <alias|id> [HASH]`; return code 5 without an engine, 10 for an unsupported file.

Qualification, hosted x86_64, pair `2026-12-12-37ec9a91d0-image`. Evidence: [`evidence/e2/2026-12-13-hosted-x86_64/`](../evidence/e2/2026-12-13-hosted-x86_64/summary.txt).

Functional results, approved:

| Acceptance | Check | Result |
|---|---|---|
| Inference: metadata and estimate for SmolLM with no model allocation | `check-hosted-x86_64-model-query`: free memory unchanged by the query; with 52 MB free, below the 104 MB of weights, the query still answers with the same estimate and an `insufficient` verdict, and a load at that moment is refused with `INF_NO_MEMORY` | pass |
| Inference: unsupported architecture | generated GGUF of architecture `gpt2`: metadata, support no, reason `INF_UNSUPPORTED`, no estimate | pass |
| Inference: unknown format | unknown format, memory-only format, backend/format mismatch: `unsupported`; garbage as GGUF or ORT: reason `INF_MALFORMED` | pass |
| Inference: ORT estimate | Piper Faber: 144,303,040 bytes, 63,762,912 contiguous; support unknown | pass |
| Inference: low memory gives `insufficient`, estimate unchanged | as above; with a model loaded the verdict is `busy` | pass |
| Inference: existing regressions unchanged | `core`, `language`, `language-reuse`, `language-admission` (five cases) pass on the branch; `tts` and `stt` (ORT) pass | pass |
| Passarela: assessment by alias reports supported with evidence | `ASSESS smollm`: supported, inference.library 7.0, llama.cpp CPU, scalar, architecture llama, estimate, verdict fits | pass |
| Passarela: without inference.library, `unavailable`, E1 unchanged | E1 qualification 33/33, including `ASSESS` rc 5 `unavailable`; pascheck step `assess-without-engine` | pass |
| End to end: resolved SmolLM gives the same deterministic tokens as a direct-path load | 16 tokens equal to the direct load and to the golden tokens of aros-inference E4 | pass |
| End to end: a resolved non-language package loads and synthesizes | Piper ORT + JSON config: sample rate read from the leased config; PCM identical to a direct-path load; aros-inference's Linux comparison: SNR 83–94 dB, correlation 1.0 on all seven cases | pass |
| End to end: lease held until `InfReleaseModel` | lease valid while the model is loaded and generating; released after the model; both libraries expunge afterwards (nothing held), also after a refused load | pass |

Known limitation of the integrated qualification (not a pass):
- **Reuse of a resident inference.library by a second process.** When a process reads a model through inference.library and ends without expunging it, the next process that reads a model through the still-resident library traps in posixc or hangs. Two Shell commands in a row show it, for example `Passarela ASSESS smollm` then `Passarela ASSESS piper`. The defect belongs to inference.library, is present on its `main` before E2, and reproduces without Passarela. It is recorded there as [ISSUE-0029](https://github.com/JJDSNT/aros-inference/blob/e2-model-query/AI_context/issues/ISSUE-0029.md), priority pending, with its reproduction and diagnosis hypotheses; the owner decided not to start the fix within Express.
- The E2 checks isolate it: each assessment runs in its own boot, and each consumer client expunges inference.library when it ends. This is a test isolation measure, not a solution: a real Shell session meets the limitation.
- The check `sequence` keeps the failing case and reports it as `KNOWN`, apart from the functional verdict, so that the fix can be validated.

## Next action

Owner decision, 2026-12-13, after the E3 impact assessment (a single long-lived GUI process can assess model after model; reopening it, or alternating with Shell commands, meets ISSUE-0029):
- E2 is consolidated with the known limitation recorded above.
- Priority: root-cause fix of aros-inference ISSUE-0029, in aros-inference, bounded to that defect. No workaround in Passarela and no artificial restriction on the library's lifecycle.
- E3 (Zune/MUI viewer, scope unchanged) may be implemented in parallel; its final qualification follows the ISSUE-0029 fix, and then includes the E2 `sequence` check without isolation.

## Post-Express implementation direction (2026-12-14)

Preserve historical evidence and Express delivery scope. Accepted ADR supersedes D3 and managed identity implications of D1. Adapt to MODELS: and standard managed store without legacy fallback or migration. Preserve registration in place, quick check versus cryptographic verification and leases. Plan subsequent work under existing gates, not expanded Express criteria. Compare integrated ports/selective reuse/native composition and record qualification evidence. Build modularization first; ISSUE-0029/E3 dependency unchanged.
