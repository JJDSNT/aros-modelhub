# Architecture

Passarela owns acquisition, catalog, immutable artifact storage and installed-version lifecycle. inference.library owns model parsing, compatibility validation, execution and compute placement. Neither requires the other for basic operation. Compatibility is a query through optional adapters, not a promise inferred from filename.

## Components
Native C library (candidate passarela.library), source adapters, transfer workers, catalog, content store, lifecycle coordinator, CLI and Zune/MUI client. Keep HTTP/TLS, JSON and hashing reusable; choose dependencies after qualification. Native asynchronous jobs should have bounded queues, progress, cancellation and exactly one terminal result after worker quiescence. No stable ABI before evidence.

## Identity and storage
Separate source identity/revision, immutable artifact digest, installed package manifest and user alias. Remote service model IDs are scoped to authenticated endpoint and version where known; never equate them with local weights without evidence. Installed, downloadable and remotely executable are independent availability dimensions. Record format, modality, dependencies, license, size, provenance and compatibility evidence (engine version, device and profile). Unknown is valid.

Store blobs by SHA-256; manifests reference blobs; stage downloads on the destination volume, verify before publication, recover interrupted transactions, retain old version until new one commits. Use leases or equivalent coordination to prevent deletion while consumers use files. Garbage collect only unreferenced, unleased content. Do not assume symlinks, atomic rename durability or large-file support on every filesystem. Stream bounded chunks and use checked 64-bit sizes and offsets.

The accepted storage direction is [OCI Image Layout, ModelPack, SQLite and MODELS: multiassigns](adr/0001-local-model-stores.md). It supersedes Express persistence decisions. Each physical MODELS: root may contain a segregated, independently interoperable managed OCI layout; catalog federation and directed writes are native Passarela responsibilities. No mandatory remote service or container runtime.

## Integration
Expose immutable package resolution to inference.library, agents and workflows. Keep remote catalog discovery separate from execution transport; inference.library controls execution and egress. No automatic model conversion or code execution. Conversion tools may be integrated explicitly later. CLI and GUI use the same service contracts. Optional DNS-SD discovery is not authentication.

## Discovery and access configuration
Passarela is a central discovery and catalog layer for local artifacts, downloadable models and remotely executable models. Its configuration scope includes model sources, provider identities, endpoint references, aliases and access metadata. A configured source may expose model references to inference.library, agents, workflows and other consumers through optional integration, avoiding duplicate registration. Remote execution references do not imply ownership or management of remote weights or infrastructure. Discovery may use source adapters or optional backend queries. inference.library retains authority over execution transport, backend selection, runtime parameters, compatibility, credentials used for execution and data egress. Direct configuration and independent operation remain supported; catalog presence does not grant execution permission. The precise configuration and credential-sharing contracts remain subject to qualification.

## Internal composition and reuse

Internal responsibility boundaries (not separate public libraries or frozen ABI):

| Boundary | Responsibility | Reuse direction |
|---|---|---|
| Management | Lifecycle, jobs, aliases, resolution and leases | Native coordination |
| Catalog | Per-root SQLite, external registrations, federation and directed writes | Existing SQLite and integrated SQL-store references |
| Store | OCI layout, immutable blobs, verification, publication and recovery | Compatible upstream storage modules |
| Package | ModelPack descriptors, roles and safe materialization | OCI parsers and archive/codec libraries |
| Distribution | Source adapters, auth, streaming, cancellation and resume | Integrated OCI client and shared HTTP/TLS |

An upstream subsystem may cover several boundaries if compatible with the accepted standards. Keep dependency details private, modules independently testable and builds incremental. Reconcile catalog and store without assuming shared atomic transactions. Return raw weights directly when supported; materialize only when necessary. Distribution is optional locally. Inference remains independent. Avoid duplicate parsers, transports and hashing implementations unless justified by evidence.

## Conventional and managed coexistence (owner-approved direction, 2026-12-14)

Two storage modes, one optional catalog. Conventional files remain user-owned, freely organized under MODELS: or explicit paths; discovery and registration do not imply import, conversion, copying or ownership. Managed packages live in a separate literal OCI Image Layout inside each physical MODELS: root (provisional reserved child Passarela/). Catalogs live within that managed area. A root may contain only conventional models and need not be initialized for direct loading. Enumerate physical roots separately; directed writes select a root, never implicit assign order. The child name and native marker/lock/link mechanisms require qualification; never claim an existing unrelated directory, follow unsafe links, or create a second assign. Explicit managed-root overrides remain supported.

Conventional discovery excludes validated managed subtrees and reserved internal paths; do not recursively present hash blobs as independent models. Optional application-level aggregation merges native discovery with Passarela results using physical file/component identity for external records and root/package/revision identity for managed records. Do not collapse distinct revisions or external copies merely because bytes match. Missing/offline records are distinguishable from deletion. No mandatory reverse dependency on Passarela for Inference.

External registration removal removes metadata only, not user files. Automatic update/removal/GC affects only owned managed content; explicit import is voluntary and does not delete the source. Direct conventional loading works without Passarela, SQLite, OCI or network. Managed resolution returns native paths/components plus a lease held until all use ends. A raw managed blob path is not a safe substitute for a lease; qualify native locks and deletion behavior before promising protection for unmanaged direct readers. Do not rely on POSIX semantics without AROS evidence. Future acquisition may target either conventional directories or managed packages, with explicit destination and ownership; no new remote gate.

Acceptance: mixed conventional and managed roots, multiassign with offline/read-only roots, collision with existing unrelated reserved-name directory, duplicate discovery, registration/unregistration without file changes, voluntary import, GC isolation, active lease protection, and conventional loading with Passarela absent. Preserve E1–E3 evidence and existing priorities.

## Cumulative architecture: conventional, managed and remote

Express II is a progressive implementation of the definitive architecture, not a disposable local-only design. From E4/E5, review catalog schema, model identity, component roles, revisions, source/location references, ownership, service contracts, CLI and UI against conventional files, managed packages and remote execution references. Identity is not a physical path; a model may have multiple locations. Remote references may have no local weights, digest or file path; represent unknown metadata honestly and distinguish acquisition sources from execution endpoints. Resolution contracts must be extensible beyond local paths without requiring remote execution implementation now. Keep credentials out of catalog evidence and retain Inference authority over execution and egress. External records and remote references do not confer ownership of files or infrastructure. Use additive schema evolution where feasible, with migration/recovery evidence when necessary; do not freeze ABI or build speculative adapters. At E5 review representative conventional, managed and remote records/contracts (design fixtures, not claims of implemented remote support); at E7 and E13 review extension compatibility and preserve prior functional regressions. Later MM4/MM5/MM6/MM9/MM12 must extend, not gratuitously replace, the qualified foundations.
