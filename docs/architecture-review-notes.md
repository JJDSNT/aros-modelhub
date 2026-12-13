# Architecture review notes — future evaluation

Status: non-binding reference, 2026-12-12. These observations are candidates for evaluation when relevant milestones are approached. They do not amend the roadmap, establish acceptance criteria, authorize implementation, or imply that the existing design is deficient. Preserve the separation between Passarela acquisition/catalog/lifecycle and inference.library parsing, validation, execution and compute placement.

## Early integration evidence (MM3/MM7)
Consider whether an optional early end-to-end experiment at MM3 could resolve an installed package and execute a compatible real model through inference.library, before implementing all distribution adapters. This could expose contract issues early. MM7 remains the formal compatibility integration gate unless explicitly revised. Avoid coupling the core library to inference or requiring a stable ABI prematurely.

## Model resolution contract (MM3/MM7/MM12)
Evaluate a logical identifier or user alias resolving to an immutable package revision and artifact references, with explicit lifetime/lease semantics and error handling. Consider how consumers obtain paths or handles without unnecessary weight copies, including compound packages. Keep remote endpoint-scoped references distinct from local artifacts. Resolution is not a guarantee of executability; inference.library retains final validation and execution authority.

## Variants and quantization (MM1/MM3/MM4–MM7)
Evaluate metadata that distinguishes model family, upstream revision, representation format, variant/quantization and physical artifacts. Preserve source-specific metadata and unknown values; do not infer equivalence between independently published variants. Consider non-language models and compound dependencies such as tokenizers, vocoders and configuration files. Avoid introducing a universal model schema before real fixtures justify it.

## Native catalog notifications (MM8/MM10–MM12)
Evaluate optional Exec message-port notifications for committed catalog changes, such as installation, update and removal. Consider subscription lifetime, bounded queues, coalescing, generation counters or resynchronization, cancellation and safe teardown. Notifications should not compromise transaction correctness or require consumers to use them; polling or explicit refresh may be sufficient initially.

## Multiple storage volumes (MM2/MM8/MM11/MM13)
Evaluate configurable storage locations and volume-aware placement for large artifacts. Consider per-volume capacity and filesystem capabilities, offline/removable volumes, cross-volume deduplication tradeoffs, staging on the destination volume, leases, recovery and garbage collection. Do not assume atomic cross-volume moves or global deduplication without cost analysis. A single-volume implementation may be sufficient for early gates.

## Compatibility and resource profiles (MM7/MM9/MM12)
Evaluate whether optional adapter evidence should include engine/version, device/backend, modality, supported formats, RAM/VRAM estimates and relevant execution capabilities. Distinguish measured evidence, declared requirements and estimates; allow unknown and stale results. Resource availability can change at runtime. Passarela may expose evidence for selection, but inference.library decides execution feasibility and placement. Remote discovery must not authorize inference data egress.

## User-facing presentation (MM10/MM11)
Consider presenting discovery, installed packages, remote models, transfers, storage and source configuration through the same shared service contracts. Make local installation, download availability and remote execution availability independent visible dimensions. Surface licenses, provenance, compatibility uncertainty and errors. This is a conceptual UX suggestion, not a prescribed layout or a new feature commitment.

## Shared discovery and provider configuration (MM9/MM11/MM12)
Evaluate a configure-once experience for model sources and remote providers, including endpoint-scoped identities, aliases, protocol/capability metadata and optional consumer resolution or refresh. Consider direct discovery adapters versus backend-assisted discovery, a shared configuration service versus optional catalog queries, and how inference can expose compatible catalog entries without duplicate registration. Evaluate scoped credential references, separate discovery and execution authorization, secure storage, revocation, stale/offline behavior and explicit egress consent. Do not require shared secrets or a mandatory Passarela dependency; direct inference configuration must remain possible. RunPod, OpenAI-compatible endpoints and private servers are illustrative cases, not commitments to particular adapters. These are non-binding design candidates; existing gates and acceptance criteria remain unchanged.

## Review approach
At the relevant gate, assess each candidate against actual consumer needs, AROS runtime evidence, security, memory and filesystem constraints, and existing contracts. Record adoption, deferral or rejection with rationale if useful. No candidate is mandatory solely because it appears here.

Related: [architecture](architecture.md), [research](research.md), [roadmap](roadmap.md), [security](security.md).
