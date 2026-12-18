# Inference–Passarela integration: semantic contract proposal

2026-12-12. Joint design reference for Inference M3/M6/M8/M10 and Passarela MM7/MM9/MM12. Not a frozen API/ABI, new milestone or implementation mandate. Preserve active work and existing roadmap obligations.

## Authority and dependency
Passarela owns discovery, source/package identity, immutable artifacts, aliases, leases, endpoint configuration references and historical evidence. Inference owns engine/device discovery, compatibility, resource estimates, admission, effective placement, execution and egress. Optional Passarela adapter consumes Inference; no reverse library dependency. Applications resolve a package or endpoint through Passarela and pass it to Inference, or configure Inference directly. Inference need not know Passarela exists. Hold package lease until all file use ends; caller/adapter coordinates lifetime. Neither library is mandatory for the other's basic operation.

## Shared model namespace (accepted 2026-12-14)
MODELS: is the shared default assign, including multiassigns and explicit user paths. Conventional model files and directories remain freely organized and directly loadable. Each physical MODELS: root may contain an isolated managed OCI Image Layout under a reserved child directory (provisional name Passarela/), with ModelPack packages and complementary SQLite catalogs. Passarela can discover and catalog conventional models in place without assuming ownership, copying or conversion. Inference does not open those catalogs or require OCI, ModelPack or SQLite; applications may load native paths/bytes directly or obtain resolved paths/components and a lease from Passarela. Conventional discovery must exclude identified managed subtrees and internal blobs; optional application-level aggregation distinguishes conventional, externally cataloged and managed identities without duplicate entries. Remote references do not require local weights. No PASSARELA: compatibility fallback is required. This does not change active Inference priorities or freeze an ABI.

## Conventional resolution and execution at E5–E7

- An application can choose a direct path or a catalog reference. A direct native path goes to Inference as supplied, including an explicit `MODELS:relative/path`. Direct loading and supported byte loads work without Passarela. Backend tests establish native assign and multiassign behavior.
- A catalog reference is an alias or immutable package ID. Passarela reads across the selected physical roots and reports the originating root, candidates and unavailable roots. Assign order does not choose a catalog write target or silently disambiguate an alias. Writes select a physical root explicitly or through a configured default.
- Package identity comes from the canonical ordered component manifest, independent of storage paths. Each placement binds the package to one ordered set of physical component paths. Resolution selects a complete placement without mixing sidecars from different placements. Duplicate bytes can appear at more than one placement. Conventional files remain externally owned.
- A successful catalog handoff supplies the selected component roles and native paths with a lease. The application or adapter holds the lease through model use, including sessions and asynchronous work that retain the model. Inference assesses or loads the supplied components according to its own capabilities and performs final admission. Catalog locks are released before entering Inference.
- Root or file unavailability, ambiguous aliases, unsupported format and failed execution admission remain distinguishable. An application can select another offered placement explicitly. A future remote reference can convey endpoint and model identity without a local path or digest, and future managed packages can use the same component and lease contract.

## Semantic operations (names illustrative)
1. Enumerate targets and engine profiles: distinguish physical device, runtime/provider, local/remote service/engine-managed remote compute; stable scoped identity where evidenced, unknown otherwise; architecture, ISA, engine revision/build, supported formats/modalities and optional capabilities. Multiple providers may share a device. Opaque remote services do not imply physical GPU identity.
2. Describe model/package: immutable manifest identity and ordered file roles/digests, format, architecture, quantization, dependencies and source revision; remote endpoint-scoped model/version reference instead of local digest when unavailable. Catalog metadata is untrusted until validated. Allow metadata-only preliminary queries without downloading weights; distinguish inferred from parsed/qualified evidence.
3. Assess compatibility for model × engine profile × target × execution parameters (context, batch, precision, modality, etc.): supported/unsupported/unknown with reason, evidence scope and timestamp; distinguish full acceleration, partial offload and CPU fallback where evidenced. Do not infer support from format or device alone. Strict target requirements differ from preferences.
4. Estimate resources: host/device/shared memory, largest contiguous allocation where relevant, persistent model vs session vs transient allocations, optional remote quota/cost information; units, assumptions, uncertainty and unknown fields. Avoid double-counting shared heaps. Estimates are not reservations. Report current availability separately, with freshness.
5. Resolve and execute: Passarela resolves immutable local package with lease or authorized endpoint reference; application supplies execution policy to Inference. Inference revalidates compatibility and performs admission at actual load/session/request boundaries; report effective target(s), fallback and reason. No implicit remote egress or silent replay of stateful work. Catalog presence is not authorization. Credentials remain scoped; no secrets in evidence.
6. Observe and persist: Inference may expose measured load/latency/throughput/peak resource data and effective placement; Passarela may retain evidence keyed by package identity, engine build, target/driver, parameters and measurement method. Separate observed statistics from qualification results and estimates. Invalidate or mark stale on relevant changes; never promote historical success to guaranteed current admission.

## Versioning and safety
Use versioned extensible descriptors with explicit sizes, fixed-width units, checked lengths and ownership rules; negotiate optional capabilities, tolerate unknown fields, no C++ ABI leakage. No signatures or vector numbers fixed here. Bound enumeration and queries; avoid holding catalog locks across backend calls. Queries must not silently load executable modules, allocate full models, download weights or contact remote services. Explicit probe operations may be separately authorized. Local-only policy prohibits network egress. Separate unavailable, incompatible, unknown and insufficient resources.

## Qualification sequence
MM7 may begin with existing CPU profiles (GGUF scalar/AVX2, ORT speech) and a mock target for unknown/mixed capability; mock is not accelerator evidence. Test absent Inference, absent Passarela, missing artifacts, stale evidence, same device through multiple providers, insufficient memory after successful query, lease during update/delete, strict target vs fallback. M3/M6 add real target descriptors when qualified; M8 covers admission and contention; MM9/MM12 cover remote references, explicit trust, offline behavior and local-only negative tests. M10 reviews ABI and integrated evidence. No GPU/NPU support claim without native qualification.

## References
- https://github.com/JJDSNT/aros-inference/blob/main/docs/heterogeneous-compute.md
- https://github.com/JJDSNT/aros-modelhub/blob/main/docs/architecture.md
- https://github.com/JJDSNT/aros-modelhub/blob/main/docs/roadmap.md
- https://github.com/JJDSNT/aros-sapience/blob/main/docs/research/model-artifact-lifecycle.md
- https://onnxruntime.ai/docs/execution-providers/ (engine-internal provider capability and partitioning; not an AROS implementation claim).

## Conventional and managed coexistence (owner-approved direction, 2026-12-14)

Two storage modes, one optional catalog. Conventional files remain user-owned, freely organized under MODELS: or explicit paths; discovery and registration do not imply import, conversion, copying or ownership. Managed packages live in a separate literal OCI Image Layout inside each physical MODELS: root (provisional reserved child Passarela/). Catalogs live within that managed area. A root may contain only conventional models and need not be initialized for direct loading. Enumerate physical roots separately; directed writes select a root, never implicit assign order. The child name and native marker/lock/link mechanisms require qualification; never claim an existing unrelated directory, follow unsafe links, or create a second assign. Explicit managed-root overrides remain supported.

Conventional discovery excludes validated managed subtrees and reserved internal paths; do not recursively present hash blobs as independent models. Optional application-level aggregation merges native discovery with Passarela results using physical file/component identity for external records and root/package/revision identity for managed records. Do not collapse distinct revisions or external copies merely because bytes match. Missing/offline records are distinguishable from deletion. No mandatory reverse dependency on Passarela for Inference.

External registration removal removes metadata only, not user files. Automatic update/removal/GC affects only owned managed content; explicit import is voluntary and does not delete the source. Direct conventional loading works without Passarela, SQLite, OCI or network. Managed resolution returns native paths/components plus a lease held until all use ends. A raw managed blob path is not a safe substitute for a lease; qualify native locks and deletion behavior before promising protection for unmanaged direct readers. Do not rely on POSIX semantics without AROS evidence. Future acquisition may target either conventional directories or managed packages, with explicit destination and ownership; no new remote gate.

Acceptance: mixed conventional and managed roots, multiassign with offline/read-only roots, collision with existing unrelated reserved-name directory, duplicate discovery, registration/unregistration without file changes, voluntary import, GC isolation, active lease protection, and conventional loading with Passarela absent. Preserve E1–E3 evidence and existing priorities.

## Cumulative architecture: conventional, managed and remote

Express II is a progressive implementation of the definitive architecture, not a disposable local-only design. From E4/E5, review catalog schema, model identity, component roles, revisions, source/location references, ownership, service contracts, CLI and UI against conventional files, managed packages and remote execution references. Identity is not a physical path; a model may have multiple locations. Remote references may have no local weights, digest or file path; represent unknown metadata honestly and distinguish acquisition sources from execution endpoints. Resolution contracts must be extensible beyond local paths without requiring remote execution implementation now. Keep credentials out of catalog evidence and retain Inference authority over execution and egress. External records and remote references do not confer ownership of files or infrastructure. Use additive schema evolution where feasible, with migration/recovery evidence when necessary; do not freeze ABI or build speculative adapters. At E5 review representative conventional, managed and remote records/contracts (design fixtures, not claims of implemented remote support); at E7 and E13 review extension compatibility and preserve prior functional regressions. Later MM4/MM5/MM6/MM9/MM12 must extend, not gratuitously replace, the qualified foundations.

Coordinated Express II checkpoints are defined in [ISSUE-0002](https://github.com/JJDSNT/aros-modelhub/blob/main/AI_context/issues/ISSUE-0002.md); technical rationale and candidate adjustments are in the [Inference source review](https://github.com/JJDSNT/aros-inference/blob/main/docs/passarela-integration-review.md). E5/E7 conventional, E9–E11 compound assessment, E12 leases, E13 hybrid. Preserve existing priorities and independent loading.

## Open discovery/routing research (2026-12-18)

See [joint intermediate checkpoint](https://github.com/JJDSNT/aros-inference/blob/main/docs/inference-routing-research.md) for candidate-set handoff and optional discovery interface hypotheses. The present single-reference handoff and accepted dependency direction remain in force. No new ABI, remote execution gate or reverse dependency is accepted here.

## Owner research refinement (2026-12-18)

The owner clarified that a justified dependency specific to a catalog-backed feature need not be avoided merely for architectural purity. Compare direct optional Passarela use with external handoff and a resolver; direct local execution stays independent. If chosen, review the Inference ADR 0002 and both contracts before implementing. Catalog price references/history are possible; live budget admission belongs to Inference; durable accounting ownership is not decided. See [FinOps and feature-scoped dependency refinement](https://github.com/JJDSNT/aros-inference/blob/main/docs/inference-routing-research.md#9-owner-refinement--feature-scoped-dependency-and-finops-2026-12-18).


### Bidirectional economic catalog research (2026-12-18)

See [Passarela and FinOps](research/finops-model-catalog.md). Candidate distinction: model/offer identity and scoped pricing references are catalog concerns; actual pricing and billing evidence come from suppliers; Inference retains runtime admission and dispatch; the authority and persistence of shared financial policy/reservations/accounting remain open. Paid acquisition may independently consult that authority. Financial feedback may inform catalog lifecycle recommendations but confers no authority to remove artifacts or purchase/provision resources. This is research, not a change to the accepted contract or ABI.


### Owner constraints on optional dependency and circular references (2026-12-18)

The direct feature-scoped OpenLibrary candidate must fail explicitly and
locally when the dependency cannot open, including absent/old/failing
Passarela; NULL alone is not a specific diagnosis. Preserve direct
Inference operations. No mutual initial/open or persistent reference cycle.
Catalog-only metadata/resolve/lease operations must not call Inference;
explicit PasAssess must use an already resolved direct Inference assessment
path that cannot call back into Passarela. No cross-library calls under
catalog/scheduler locks; qualify retained leases, close/expunge and recovery
including ISSUE-0029. See [research acceptance matrix](https://github.com/JJDSNT/aros-inference/blob/main/docs/inference-routing-research.md#13-owner-constraints-optional-open-failure-and-no-circular-execution-2026-12-18).
These are constraints on the candidate, not a replacement of the accepted
dependency direction or Express delivery scope.
