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
