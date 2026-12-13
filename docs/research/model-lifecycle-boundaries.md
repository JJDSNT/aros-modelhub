# Model lifecycle boundaries — deferred architectural consideration

Status: discussion reference, not an accepted decision or roadmap commitment. Recorded 2026-12-13 during E2 development.

The aros-inference project currently provides model lifecycle functionality in addition to execution. As Passarela matures, revisit the division of responsibilities without prematurely migrating or removing existing capabilities.

Distinguish downloaded artifacts (bytes present locally), registered models (catalog entries), installed models (a proposed managed readiness state whose precise semantics remain to be defined), compatibility, admission and loaded runtime instances. Remote availability is distinct from local installation. Registration need not imply copying files; removal from the catalog need not imply deleting externally owned files.

A possible boundary is for Passarela to manage artifact discovery, acquisition, integrity, provenance, registration, storage, versions and removal, while inference manages inspection, compatibility, resource estimation, admission, loading, execution and release. Compatibility and admission are not guarantees of subsequent successful loading.

Inventory existing aros-inference lifecycle functionality before deciding what should remain, migrate, or be shared. Consider ownership, backward compatibility, direct-file consumers, remote models, leases and cleanup on failures. Preserve inference.library as independently usable without Passarela; managed and direct consumption should coexist.

Revisit after the integration is sufficiently mature. This note does not change E2 acceptance criteria, mandate migration, define new API states, or add a milestone. Any eventual change should be evaluated against the existing integration contract and qualified behavior.

Owner direction, 2026-12-13 (future architecture, not Express scope): Passarela is the authority on the lifecycle of models as artifacts, including acquisition, storage, installation, integrity, provenance and removal. Inference is responsible for the lifecycle of computational instances: inspection, compatibility, admission, loading, execution and release. Inference's independence must not duplicate storage responsibilities: it keeps consuming models that Passarela does not manage, without implementing a competing manager.
