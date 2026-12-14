# Architecture

Passarela owns acquisition, catalog, immutable artifact storage and installed-version lifecycle. inference.library owns model parsing, compatibility validation, execution and compute placement. Neither requires the other for basic operation. Compatibility is a query through optional adapters, not a promise inferred from filename.

## Components
Native C library (candidate passarela.library), source adapters, transfer workers, catalog, content store, lifecycle coordinator, CLI and Zune/MUI client. Keep HTTP/TLS, JSON and hashing reusable; choose dependencies after qualification. Native asynchronous jobs should have bounded queues, progress, cancellation and exactly one terminal result after worker quiescence. No stable ABI before evidence.

## Identity and storage
Separate source identity/revision, immutable artifact digest, installed package manifest and user alias. Remote service model IDs are scoped to authenticated endpoint and version where known; never equate them with local weights without evidence. Installed, downloadable and remotely executable are independent availability dimensions. Record format, modality, dependencies, license, size, provenance and compatibility evidence (engine version, device and profile). Unknown is valid.

Store blobs by SHA-256; manifests reference blobs; stage downloads on the destination volume, verify before publication, recover interrupted transactions, retain old version until new one commits. Use leases or equivalent coordination to prevent deletion while consumers use files. Garbage collect only unreferenced, unleased content. Do not assume symlinks, atomic rename durability or large-file support on every filesystem. Stream bounded chunks and use checked 64-bit sizes and offsets.

The accepted storage direction is [OCI Image Layout, ModelPack, SQLite and MODELS: multiassigns](adr/0001-local-model-stores.md). It supersedes Express persistence decisions. Each physical managed root is independently interoperable; catalog federation and directed writes are native Passarela responsibilities. No mandatory remote service or container runtime.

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
