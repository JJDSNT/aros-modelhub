# Functional roadmap

Planning only. Each milestone must deliver a demonstrable capability and regression evidence, not merely a report. Order is a proposal; independent adapters can progress in parallel after contracts stabilize. No implementation authorization is implied.

## Owner priorities (2026-12-14)

1. Complete modular, intelligent incremental build infrastructure: inspect existing progress, qualify dependency-aware rebuilds and reproducible clean builds.
2. Adopt the [local model store architecture](adr/0001-local-model-stores.md), using existing gates below. Preserve the previously recorded inference ISSUE-0029 fix before E3 qualification. Do not claim either priority complete without evidence.

| Gate | Functional outcome and acceptance |
|---|---|
| MM0 | Inventory existing ports, qualify SQLite VFS, candidate OCI parsers, filesystem capabilities and HTTP client choice; pin protocols, SDK and dependencies; prove bounded HTTP/TLS, SHA-256 and filesystem operations on target benches. |
| MM1 | Native SQLite-backed complementary catalog under MODELS: supports federated reads and directed writes; registers, lists and resolves local model identities; survives restart; rejects malformed metadata. |
| MM2 | OCI Image Layout content store imports verified blobs, deduplicates identical bytes and recovers interrupted writes; tests disk full and corruption. |
| MM3 | Import ModelPack compound model packages with dependencies, immutable revisions and safe paths; resolve a real local model for a consumer. |
| MM4 | Hugging Face adapter discovers and installs pinned model revision with progress, cancel, auth and resume where supported. |
| MM5 | OCI/ModelPack adapter installs a reference-generated package; validates manifest, media types and digests. |
| MM6 | Ollama registry adapter resolves and imports supported model layers and configuration; rejects unsupported layouts. |
| MM7 | Optional inference.library compatibility adapter reports supported/unsupported/unknown with engine and device evidence; load installed models without copying weights unnecessarily. |
| MM8 | Transactional update, rollback, leases and garbage collection; fault injection proves old versions remain usable. |
| MM9 | Remote endpoint catalog exposes models without downloading weights; explicit trust, endpoint-scoped IDs and offline behavior. |
| MM10 | Native Shell CLI supports search, import, install, list, info, verify, update, remove and cancellation; early CLI fixtures may precede this gate. |
| MM11 | Zune/MUI application uses shared API, displays progress, errors, licenses and local/remote availability. |
| MM12 | Sapience integration demonstrates agents/workflows resolving models and inference executing compatible local and remote targets; independent operation preserved. |
| MM13 | Integrated qualification: hosted x86_64 and m68k management profiles, large-file capable volumes, security/fault regression, bounded resources, packaging and ABI review. |

Final demonstration: discover and install models from independent sources, verify and reuse shared content, resolve a compatible model to inference.library, select a remote model without local weights, update and roll back, and recover from interrupted downloads. Include at least language and non-language model packages. No requirement that m68k execute large models locally. Publishing OCI artifacts and external conversion tooling are future candidates, not initial gates.

## Implementation guidance — first review (2026-12-14)

Keep MM0–MM13 and their acceptance criteria. Qualify dependencies just in time, not all ports upfront. MM0: inventory SDK and compare integrated ports, selective reuse and native composition as a dependency graph. MM1: SQLite VFS and catalog, study integrated SQL stores. MM2: OCI layout, publication/recovery, study ORAS and oci-image-store. MM3: ModelPack fixtures, archive reuse, raw and compound model resolution. MM4: shared transfer infrastructure. MM5: qualify oci-c and cross-test ORAS/modctl. MM6: reuse compatible OCI parsing/transfer without a second store. MM7: native paths and leases without unnecessary copies. MM8: reconciliation, rollback and GC fault tests. MM9–MM13 unchanged. Build modularization remains first priority; preserve ISSUE-0029/E3 dependency.

## Express II — local-first delivery plan (2026-12-14)

Owner-approved [ISSUE-0002 — Passarela Express II](../AI_context/issues/ISSUE-0002.md) sequences E4–E9: infrastructure/ports, definitive catalog, managed storage, ModelPack creation/import, local lifecycle, and functional integration. Build modularization remains first priority. Local offline functionality is mandatory; qualified remote acquisition may be incorporated opportunistically without delaying local delivery. Remote execution discovery and dedicated source adapters remain in the long-term roadmap. MM0–MM13 and their acceptance criteria are unchanged; Express delivers selected slices, not automatic completion of whole gates.

Express II coexistence refinement: conventional files and segregated managed stores share MODELS:; E4–E9 acceptance is refined in ISSUE-0002 and the ADR. No mandatory import or reverse Inference dependency; existing MM gates unchanged.
