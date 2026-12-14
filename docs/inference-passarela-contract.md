# Inference–Passarela integration: semantic contract proposal

2026-12-12. Joint design reference for Inference M3/M6/M8/M10 and Passarela MM7/MM9/MM12. Not a frozen API/ABI, new milestone or implementation mandate. Preserve active work and existing roadmap obligations.

## Authority and dependency
Passarela owns discovery, source/package identity, immutable artifacts, aliases, leases, endpoint configuration references and historical evidence. Inference owns engine/device discovery, compatibility, resource estimates, admission, effective placement, execution and egress. Optional Passarela adapter consumes Inference; no reverse library dependency. Applications resolve a package or endpoint through Passarela and pass it to Inference, or configure Inference directly. Inference need not know Passarela exists. Hold package lease until all file use ends; caller/adapter coordinates lifetime. Neither library is mandatory for the other's basic operation.

## Shared model namespace (accepted 2026-12-14)
MODELS: is the shared default assign, including multiassigns and explicit user paths. Passarela manages independent physical OCI Image Layout stores, ModelPack packages and complementary SQLite catalogs. Inference does not open those catalogs or require OCI, ModelPack or SQLite; applications may load native paths/bytes directly or obtain resolved paths/components and a lease from Passarela. Remote references do not require local weights. No PASSARELA: compatibility fallback is required. This does not change active Inference priorities or freeze an ABI.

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
- https://github.com/JJDSNT/aros-passarela/blob/main/docs/architecture.md
- https://github.com/JJDSNT/aros-passarela/blob/main/docs/roadmap.md
- https://github.com/JJDSNT/aros-sapience/blob/main/docs/research/model-artifact-lifecycle.md
- https://onnxruntime.ai/docs/execution-providers/ (engine-internal provider capability and partitioning; not an AROS implementation claim).
