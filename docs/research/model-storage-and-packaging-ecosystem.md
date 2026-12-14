# Model storage and packaging ecosystem — research record

2026-12-14. Consolidates the exploratory discussion; candidates are not mandatory dependencies. No native builds, full source/license audits or reproducible popularity measurements were performed in this research. Recheck current releases, activity, license files and transitive dependencies at selection time. Prefer maintained, widely adopted, permissively licensed C code with small dependency footprint; popularity alone is not suitability.

## Standards and layouts

- [OCI Image Layout](https://github.com/opencontainers/image-spec/blob/main/image-layout.md): standard index, descriptors, manifests and content-addressed blobs; adopted for managed stores. Additional operational files do not replace the standard inventory.
- [OCI Distribution](https://github.com/opencontainers/distribution-spec): registry protocol; adopted for remote distribution, not a local runtime prerequisite.
- [CNCF ModelPack](https://github.com/modelpack/model-spec): model-specific OCI packaging, raw weights and packaged components; qualify modalities, media types and materialization against pinned spec. Do not require conversion of native models.
- [Hugging Face cache](https://huggingface.co/docs/huggingface_hub/guides/manage-cache): refs/snapshots/blobs; useful source/cache reference, not the common store format.
- [Ollama](https://github.com/ollama/ollama): manifests/blobs and registry adapter; not a second mandatory store.
- [ComfyUI](https://github.com/comfyanonymous/ComfyUI): model categories and multiple search paths; useful discovery reference, not package identity.
- No established universal SQL catalog schema covering external registrations, remote references and federated local model stores was identified. OCI metadata should be reused before adding supplemental fields.

## Code candidates

| Project | Language / reported license (verify pinned files) | Role and assessment |
|---|---|---|
| [libocispec](https://github.com/containers/libocispec) | C / Apache-2.0 | First specialized port candidate; generated schema parsers, json-c dependency; verify actual image-spec coverage and selective generation versus existing parser. Not a full store. |
| [ORAS Go](https://github.com/oras-project/oras-go) | Go / Apache-2.0 | Mature OCI ecosystem reference: layout, content transfer, registry auth, ingestion, integrity, safe extraction. Use as host interoperability oracle; no mandatory Go runtime. |
| [modctl](https://github.com/modelpack/modctl) | Go / Apache-2.0 | ModelPack reference; package creation, inspection and transfer; use fixtures and cross-tool tests. |
| [KitOps](https://github.com/kitops-ml/kitops) | Go / Apache-2.0 | Broader model packaging ecosystem, compound components and extraction; ModelKit not a mandatory second format. |
| [docker/oci](https://github.com/docker/oci) | Go / verify | Investigate modular layout, registry, auth, federation and large transfers; evolving API. |
| [ohseeeye/oci](https://github.com/ohseeeye/oci) | Go / verify | Investigate ocisqlite, ocilayout, ociunify and client modules; early maturity. SQLite and layout may be alternative stores, not a combined standard. Verify relationship to docker/oci before treating as independent. |
| [SQLite](https://sqlite.org/) | C / public domain | Preferred embedded catalog, mature broad adoption, transactions and optional FTS; qualify VFS, locking, rollback journal first, WAL only after evidence. |
| [AROS contrib sqlite3](https://github.com/aros-development-team/contrib/tree/master/sqlite3) | C / verify port files | Existing port candidate; Express SDK inventory reported no SQLite. Inspect version, integration and update feasibility. |
| [json-c](https://github.com/json-c/json-c) | C / MIT | libocispec dependency; avoid duplicate JSON implementations. |
| [libarchive](https://github.com/libarchive/libarchive) | C / predominantly BSD | Mature streaming TAR and extraction; qualify safe paths and bounded memory. |
| [Zstandard](https://github.com/facebook/zstd) | C / BSD or GPLv2 | Widely adopted compression; prefer BSD option. |
| [curl](https://github.com/curl/curl) | C / curl license | Mature HTTP/TLS transfer candidate, not mandatory. |
| [libwebsockets](https://github.com/warmcat/libwebsockets) | C / verify pinned license | Existing AROS port priority; evaluate HTTP client suitability before adding curl. |
| [mbed TLS](https://github.com/Mbed-TLS/mbedtls) | C / verify pinned license | Existing Express SDK SHA-256 infrastructure; reuse if qualified. |

## Qualification and selection

No complete portable C implementation covering all Passarela requirements was identified. Do not interpret this as proof none exists. Inventory SDK and existing ports; compare libocispec generated subset against simpler parser integration. Check native linkage/CRT rules, dependency size, memory, license compatibility with MIT, upstream maintenance, security fixes, reproducible pinning and host/native tests. Study ORAS for transfer and publication, modctl for ModelPack, KitOps for compound models, OCI modules for federation and SQL metadata. Do not port a large runtime solely to reuse a reference implementation.

Validate 64-character digest filenames, dos64 APIs and actual large-file support (Express BUG-0001), SQLite VFS and locking, interrupted publication, offline volumes, safe extraction, digest validation and leases. Test raw GGUF and compound speech packages with native engine paths; no assumption that hash-named files always work. Keep catalog reconstruction separate from backup of external records. Compare libwebsockets and curl for auth, resume, TLS and streaming. Pin exact spec versions and cross-test with host reference tools. See [accepted direction](../adr/0001-local-model-stores.md).

## Integrated implementations — first review (2026-12-14)

Exploratory leads, not audited capabilities or mandatory dependencies. Verify upstream availability, pinned source, licenses, dependency closure, maintenance and native builds before adoption.

| Candidate | Reported integration to verify | Direction |
|---|---|---|
| [oci-c](https://github.com/nubificus/oci-c) ([article](https://nubis-pc.eu/blog/fetch_models_in_c/)) | C, reported Apache-2.0, curl/cJSON/libarchive, OCI acquisition/auth/extraction | Specialized direct/selective port candidate; verify streaming, integrity, resume and safety; not complete catalog/store |
| [LLMMan](https://docs.rs/llmman/latest/llmman/storage/oci/struct.OciStore.html) | Rust, ModelPack, streaming, refs, serde_json/tar; possible Go build dependencies | Model lifecycle reference; verify layout/index differences and GC; avoid execution scope |
| [Bux OCI](https://docs.rs/bux-oci/latest/bux_oci/) | Rust, SQLite, blobs, oci-client, tar/flate2, VM rootfs | SQL/store integration reference, not registry; avoid VM code and incompatible layout |
| [oci-image-store](https://docs.rs/oci-image-store/latest/oci_image_store/) | Rust, OCI layout, integrity, archive/layers, registry | Store reference; inspect Unix-specific extraction and dependencies |
| [sqlite-objstore](https://github.com/augmem/sqlite-objstore) | Reported C/C++, SQL/file backends, modern CMake/toolchain | Verify availability and whether backend preserves OCI layout |
| [Fossil](https://fossil-scm.org/) | C, SQLite, zlib, hashes, delta/history | Integration reference; own repository format, not suitable as model store |
| [libostree](https://github.com/ostreedev/ostree) | C, immutable content, dedup, versions | Lifecycle reference; inspect GLib/platform/license |
| [Nix](https://github.com/NixOS/nix) | C++, package store and dependency lifecycle | Reference; different semantics and broad dependencies |
| [libmamba](https://github.com/mamba-org/mamba) | C++, resolution, transfer, extraction | Composition reference; Conda semantics differ |
| [Go AROS lead](https://github.com/tomaszstaniak/go-aros) | Reported early target work, access/runtime unconfirmed | Do not assume modern Go compatibility from gccgo |
| [Rust AROS lead](https://github.com/pomaros/rust-aros) | Reported port/application work, target/std unconfirmed | Verify actual crate graph and target support |

Retain earlier ORAS, modctl, KitOps, docker/oci and ohseeeye/oci research. ocisqlite is a registry-oriented reference, not proof of a combined local OCI layout and SQL manager. Verify which ORAS layer supplies archive operations. No complete suitable C/C++ manager established. Integrated projects compose JSON, SQL, HTTP, crypto and archive/codec libraries with their own policies; favor this pattern when full ports bring incompatible layouts or unnecessary runtimes. Compare oci-c/libocispec parsing overlap and curl/libwebsockets transport overlap. Record pinned revisions, licenses, maintenance, feature coverage, retained code, adaptation costs, dependency graph and host/native evidence; document adoption/rejection/deferral. Raw ModelPack weights need not be archived or compressed. No native builds or comparative effort measurements performed.

## Conventional/managed coexistence references (2026-12-14)

Hugging Face Hub supports conventional local_dir downloads and managed cache_dir storage (https://huggingface.co/docs/huggingface_hub/guides/download and https://huggingface.co/docs/huggingface_hub/guides/manage-cache). Study separation of ownership, revisions and link fallback; do not copy its cache layout. OCI Image Layout (https://github.com/opencontainers/image-spec/blob/main/image-layout.md) supplies explicit layout markers and index/blob boundaries. llama.cpp (https://github.com/ggml-org/llama.cpp) provides a reference for direct paths and compound model handling; inspect exact discovery behavior before reuse. Ollama/llamafile direct blob access is an exploratory interoperability reference, not a lease guarantee. Segregated managed child selected to avoid conventional discovery and GC overlap; qualify native DOS multiassign, markers, locks, links, deletion and collisions. No native tests or source audit performed.
