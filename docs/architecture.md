# Architecture

ModelHub owns acquisition, catalog, immutable artifact storage and installed-version lifecycle. inference.library owns model parsing, compatibility validation, execution and compute placement. Neither requires the other for basic operation. Compatibility is a query through optional adapters, not a promise inferred from filename.

## Components
Native C library (candidate modelhub.library), source adapters, transfer workers, catalog, content store, lifecycle coordinator, CLI and Zune/MUI client. Keep HTTP/TLS, JSON and hashing reusable; choose dependencies after qualification. Native asynchronous jobs should have bounded queues, progress, cancellation and exactly one terminal result after worker quiescence. No stable ABI before evidence.

## Identity and storage
Separate source identity/revision, immutable artifact digest, installed package manifest and user alias. Remote service model IDs are scoped to authenticated endpoint and version where known; never equate them with local weights without evidence. Installed, downloadable and remotely executable are independent availability dimensions. Record format, modality, dependencies, license, size, provenance and compatibility evidence (engine version, device and profile). Unknown is valid.

Store blobs by SHA-256; manifests reference blobs; stage downloads on the destination volume, verify before publication, recover interrupted transactions, retain old version until new one commits. Use leases or equivalent coordination to prevent deletion while consumers use files. Garbage collect only unreferenced, unleased content. Do not assume symlinks, atomic rename durability or large-file support on every filesystem. Stream bounded chunks and use checked 64-bit sizes and offsets.

## Integration
Expose immutable package resolution to inference.library, agents and workflows. Keep remote catalog discovery separate from execution transport; inference.library controls execution and egress. No automatic model conversion or code execution. Conversion tools may be integrated explicitly later. CLI and GUI use the same service contracts. Optional DNS-SD discovery is not authentication.
