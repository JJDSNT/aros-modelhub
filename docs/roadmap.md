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

Owner-approved [ISSUE-0002](../AI_context/issues/ISSUE-0002.md) now sequences E4–E13 in two cumulative deliveries: E4–E7 conventional (infrastructure, catalog/discovery, administration, integration); E8–E13 managed (specialized infrastructure, catalog extension, OCI, ModelPack, lifecycle, hybrid integration). Preserve E1–E3, build priority and ISSUE-0029/E3 dependency. Local offline functionality mandatory; qualified remote acquisition opportunistic. Dedicated remote adapters and execution discovery remain in MM4/MM5/MM6/MM9/MM12. Existing MM0–MM13 acceptance unchanged; Express delivers slices only.

## Cumulative architecture: conventional, managed and remote

Express II is a progressive implementation of the definitive architecture, not a disposable local-only design. From E4/E5, review catalog schema, model identity, component roles, revisions, source/location references, ownership, service contracts, CLI and UI against conventional files, managed packages and remote execution references. Identity is not a physical path; a model may have multiple locations. Remote references may have no local weights, digest or file path; represent unknown metadata honestly and distinguish acquisition sources from execution endpoints. Resolution contracts must be extensible beyond local paths without requiring remote execution implementation now. Keep credentials out of catalog evidence and retain Inference authority over execution and egress. External records and remote references do not confer ownership of files or infrastructure. Use additive schema evolution where feasible, with migration/recovery evidence when necessary; do not freeze ABI or build speculative adapters. At E5 review representative conventional, managed and remote records/contracts (design fixtures, not claims of implemented remote support); at E7 and E13 review extension compatibility and preserve prior functional regressions. Later MM4/MM5/MM6/MM9/MM12 must extend, not gratuitously replace, the qualified foundations.

## Inference discovery and routing — joint research checkpoint (2026-12-18)

See the [joint intermediate research checkpoint](https://github.com/JJDSNT/aros-inference/blob/main/docs/inference-routing-research.md) for the current local placement/lease API review, candidate snapshot vs optional resolver hypotheses, remote reference/provider capability gaps and open experiments. MM7/MM9/MM12 remain the natural long-roadmap tracks; Express II remains local-first and only preserves extension compatibility at E5/E7/E13. The current integration contract is unchanged: Passarela owns catalog/identity/locations and leases, Inference owns compatibility, admission and execution. No mandatory reverse dependency, new ABI, remote execution gate or implementation is authorized.

### Economic catalog and lifecycle feedback (research, 2026-12-18)

See [Passarela and FinOps — bidirectional research checkpoint](research/finops-model-catalog.md). Catalog identity and offering/price references can support financial attribution and placement; demand/cost/SLO evidence can inform acquisition and lifecycle recommendations in return. Budget authority, accounting persistence and provider tariff integration remain open. MM4–MM9/MM11/MM12 are research anchors, not new Express gates. Existing lifecycle safeguards, dependencies and priorities remain accepted as documented.

## Endianness independence — priority audit (pending)

Owner-directed cross-cutting work item (2026-12-16), governed by [aros-sdk POLICY.md, section 7](https://github.com/JJDSNT/aros-sdk/blob/main/POLICY.md#7-endianness-independence). It is an explicit retrospective audit and a design constraint for new/changed work; it does not alter accepted milestones, their qualification scope, or the approved Express cutoff.

- [ ] Inventory and review MODELS: artifact metadata and catalogs, SQLite and OCI/ModelPack dependencies, checksums and binary I/O, model package records and Inference integration; preserve portable formats and verify independent locations. Separate own code, port/adaptation code and pinned third-party dependencies; identify byte-order contracts and implicit host-order assumptions.
- [ ] Record findings with exact affected source revisions and minimal regression cases; schedule and correct confirmed defects within the appropriate workstream rather than introduce speculative conversions or duplicate formats.
- [ ] Verify canonical byte vectors, relevant interoperability and regressions on little-endian and big-endian runtimes with the applicable SDK; report any unavailable target as pending with its blocker, not as qualified. Preserve existing accepted evidence and document new evidence in the project tracker.

Audit status: pending. Existing validation remains valid only for its documented scope. No new implementation authorization or change of delivery priority is implied.


## Proposed RunPod Express — remote execution reference

The [joint Sapience RX0–RX8 roadmap](https://github.com/JJDSNT/aros-sapience/blob/main/docs/runpod-express-roadmap.md) is a concrete reference
for MM9/MM12 remote catalog/discovery, not a replacement or requirement for
Express II E4–E13 local acceptance. Passarela would register remote-only
model/offering references, optionally enumerate authorized existing
endpoints and expose provenance, freshness, identity and pricing references
without downloading weights. Runtime readiness/admission stays Inference;
financial authorization and reconciliation are FinOps concerns. No automatic
provisioning, reverse mandatory dependency, contract freeze, implementation
or account access authorized. Existing E7/ISSUE-0029 priorities remain.
