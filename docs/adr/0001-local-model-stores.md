# ADR — Local model stores and open packaging standards

Accepted 2026-12-14 (owner direction). Architectural direction, not an ABI freeze or implementation-completion claim.

## Decision

Use MODELS: as the shared default AmigaDOS assign, including multiassigns. Users choose physical roots and explicit overrides; the library does not create assigns. No PASSARELA: fallback, migration or duplicate legacy catalog is required. Adapt Express rather than perpetuating its provisional persistence format.

Each physical MODELS: root may contain an isolated managed child directory (provisional name Passarela/) that is an independent OCI Image Layout (oci-layout, index.json, blobs/<algorithm>/<digest>). Use CNCF ModelPack for model packaging and OCI Distribution for remote registry interoperability. Local operation requires no registry, network, container runtime or cloud service. Preserve registration in place of native model files, without copying or converting them. Remote execution references need not have local weights.

Enumerate physical roots using native DOS facilities; resolve all managed package components within the selected root. Federate reads, direct writes to an explicit target or configured default, never implicit assign ordering. No mandatory global database or cross-volume deduplication. Handle offline/read-only roots explicitly.

OCI manifests and digests are authoritative for managed content; index.json is the standard entry point. SQLite is the adopted complementary catalog technology, subject to native qualification. Prefer existing open metadata conventions over a proprietary schema. Store per-root supplemental catalog data under catalogs/ (database filename/schema not frozen). Managed search indexes are rebuildable; external registrations and administrative metadata are not necessarily reconstructible and need backup. Casting is an optional name only. Preferences and secrets are separate from portable artifacts.

Publish verified immutable blobs before references; reconcile SQLite after publication and on recovery. Do not assume filesystem rename durability or cross-file SQL atomicity. Protect leases, bound parsing and extraction, reject traversal and unsafe links, enforce digest/size checks, and qualify concurrent writers, disk full, interruption and garbage collection. Require filesystem support for digest filenames and actual artifact sizes; use checked 64-bit offsets. No incompatible OCI layout workaround.

Resolve raw blobs directly when engines accept them; otherwise materialize required names/hierarchies with safe links, extraction or copies as supported. Keep lease until all file use ends. Inference receives resolved native paths or bytes, not a mandatory OCI/SQLite dependency. Direct loading remains independent.

## Implementation policy

Reuse existing SDK components first, then maintained permissively licensed ports or selective upstream modules. SQLite, libocispec (first specialized C candidate), json-c if needed, libarchive and Zstandard are candidates for qualification; reuse existing SHA-256 infrastructure. Compare libwebsockets and libcurl for HTTP/TLS, authentication, streaming, resume and large transfers; neither is mandated. ORAS and modctl are interoperability references, not mandatory Go ports. Avoid unnecessary runtime, dependencies and duplicated parsers. Pin versions, licenses, checksums and reproducible builds before adoption.

## Sequencing

First priority: modular, dependency-aware incremental build; verify actual progress and finish remaining work. Second: this storage/catalog direction within existing MM0–MM3/MM5/MM7/MM8 gates, preserving Express evidence and the existing inference defect/E3 qualification dependency. No new milestone or claim of completed implementation. See [research](../research/model-storage-and-packaging-ecosystem.md).

## Reuse policy refinement (2026-12-14)

Evaluate the entire dependency graph. Prefer existing qualified SDK components, then direct integrated subsystem ports, selective upstream reuse, or native composition following proven implementations; develop only remaining gaps. Compare retained useful code, adaptation/maintenance cost, license closure, maturity, security, CRT/runtime, footprint and target support. Qualify oci-c as a specialized acquisition candidate, not a mandatory dependency. Compare its reported curl/cJSON/libarchive dependencies with libwebsockets and libocispec/json-c; avoid duplicate parsers and HTTP stacks. Use compression/archive only when media types require it. Do not introduce Go/Rust runtimes solely for reference code without favorable native evidence. ORAS/modctl remain interoperability references. No change to accepted standards, ABI or gates.

## Conventional and managed coexistence (owner-approved direction, 2026-12-14)

Two storage modes, one optional catalog. Conventional files remain user-owned, freely organized under MODELS: or explicit paths; discovery and registration do not imply import, conversion, copying or ownership. Managed packages live in a separate literal OCI Image Layout inside each physical MODELS: root (provisional reserved child Passarela/). Catalogs live within that managed area. A root may contain only conventional models and need not be initialized for direct loading. Enumerate physical roots separately; directed writes select a root, never implicit assign order. The child name and native marker/lock/link mechanisms require qualification; never claim an existing unrelated directory, follow unsafe links, or create a second assign. Explicit managed-root overrides remain supported.

Conventional discovery excludes validated managed subtrees and reserved internal paths; do not recursively present hash blobs as independent models. Optional application-level aggregation merges native discovery with Passarela results using physical file/component identity for external records and root/package/revision identity for managed records. Do not collapse distinct revisions or external copies merely because bytes match. Missing/offline records are distinguishable from deletion. No mandatory reverse dependency on Passarela for Inference.

External registration removal removes metadata only, not user files. Automatic update/removal/GC affects only owned managed content; explicit import is voluntary and does not delete the source. Direct conventional loading works without Passarela, SQLite, OCI or network. Managed resolution returns native paths/components plus a lease held until all use ends. A raw managed blob path is not a safe substitute for a lease; qualify native locks and deletion behavior before promising protection for unmanaged direct readers. Do not rely on POSIX semantics without AROS evidence. Future acquisition may target either conventional directories or managed packages, with explicit destination and ownership; no new remote gate.

Acceptance: mixed conventional and managed roots, multiassign with offline/read-only roots, collision with existing unrelated reserved-name directory, duplicate discovery, registration/unregistration without file changes, voluntary import, GC isolation, active lease protection, and conventional loading with Passarela absent. Preserve E1–E3 evidence and existing priorities.
