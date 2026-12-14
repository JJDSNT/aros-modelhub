# ISSUE-0002 — Passarela Express II

Status: owner-approved roadmap, implementation and qualification pending.
Created: 2026-12-14

## Objective

Deliver the first functional native local model manager using the accepted storage architecture. Continue E1–E3 with E4–E9, without replacing the authoritative MM0–MM13 roadmap or expanding the historical Express scope. Local operation must work offline; remote capabilities remain part of the long-term architecture.

## Entry conditions and sequencing

First verify and complete the modular, intelligent incremental build priority, with dependency-aware rebuild and clean-build evidence. Preserve ISSUE-0001 evidence and the Inference ISSUE-0029 fix prerequisite for final E3 qualification. Reuse E1–E3 implementation and tests. Qualify dependencies just in time; E4 is not a requirement to port all candidates upfront. Independent work may overlap when contracts and prerequisites permit.

Read the architecture, local-store ADR, ecosystem research, security and integration contract. Follow SDK/workspace policies. Compare integrated subsystem ports, selective reuse and native composition as a dependency graph; record actual source, licenses, versions, footprint, linkage, tests and rationale. No candidate is mandatory.

## Deliveries

| Delivery | Functional outcome | Existing gates |
|---|---|---|
| E4 — Infrastructure and ports | Inventory SDK and existing ports; select and qualify the initial dependency set with native build and regression evidence. Qualify further dependencies as required by later deliveries. | MM0 |
| E5 — Definitive catalog | SQLite per-root catalog, MODELS: multiassign, federated reads, directed writes, registration in place, listing and resolution across restart. Replace provisional persistence without legacy fallback/migration. Test missing/offline/read-only roots, malformed metadata and VFS/locking. | MM1 |
| E6 — Managed storage | Literal OCI Image Layout, verified streaming import, digest-based deduplication within each root, recoverable publication and catalog reconciliation. Test corruption, disk full, interruption, digest filenames and actual large-file capability. | MM2 |
| E7 — Model packaging | Create ModelPack packages from native local models and import reference-generated packages; support simple and compound components, immutable revisions, safe materialization and direct raw paths where possible. Cross-test with host reference tools; reject unsupported media types and unsafe paths. | MM3, local slice of MM5 |
| E8 — Local lifecycle | Install, verify, update, rollback, remove and lease-aware garbage collection. Preserve previous usable revisions on failure; test interrupted operations, concurrent use and removal, and catalog recovery. | MM8 local slice |
| E9 — Functional integration | Evolve E2/E3 and CLI to use the definitive infrastructure; list, register/import, inspect, resolve, verify, update and remove local models through shared service contracts as appropriate. Demonstrate compatible execution through Inference, including compound model resolution, without mandatory dependencies or unnecessary copies. | MM7, MM10, MM11 local slices |

## Remote capability policy

- Mandatory: the local delivery works without a network, registry, cloud service or container runtime.
- Opportunistic: retain and integrate remote acquisition capabilities naturally supplied by selected ports when incremental effort is small and local delivery is not delayed. For example, qualify OCI registry acquisition through oci-c or another selected implementation during E4–E9 if appropriate. No artificial removal of upstream remote capability; no unqualified feature claims.
- Before exposing remote acquisition, qualify TLS/hostname validation, credential scope, redirects, authentication, bounded streaming, digest/size verification, cancellation, interruption/recovery and resume where supported. Record actual MM5 coverage; local interoperability alone is not remote qualification.
- Deferred by default: dedicated Hugging Face/Ollama adapters, remote execution endpoint catalog/discovery, and publishing to registries. Preserve MM4/MM5/MM6/MM9/MM12 and future publishing scope; no permanent architectural restrictions. Acquisition of weights for local use is distinct from remote execution references.

## Completion demonstration

On a qualified native bench, with networking unavailable, register an existing model without copying, create/import a managed simple and compound package, restart and resolve across MODELS: roots, inspect through CLI and Zune/MUI, execute a compatible model through Inference, verify, update, roll back and remove with lease-safe GC. Demonstrate deduplication and recovery from interrupted publication. Record language and non-language fixtures, actual filesystem limits (including BUG-0001), resource bounds and regression evidence. Do not claim unsupported large-file or target qualification. Optional remote acquisition has separate evidence and is not a completion prerequisite.

This issue defines an approved delivery plan, not completed implementation, a frozen ABI, or automatic completion of entire MM gates. Record progress and remaining acceptance criteria in the tracker. Preserve independent Inference loading and all accepted architecture decisions.

## Coexistence acceptance refinement (2026-12-14)

E4: qualify reserved child identification, collision handling, native locks/links and filesystem behavior. E5: discover and catalog conventional models without ownership; federate both modes. E6: isolate literal OCI layout under each physical root's managed child (provisional Passarela/). E7: voluntary import/creation; preserve source files and conventional access. E8: unregister external records without deleting files; restrict destructive lifecycle/GC to managed ownership and protect leases. E9: demonstrate unified optional discovery without duplicate blob entries, direct conventional loading with Passarela absent, and managed resolution with lease. Test mixed roots, multiassign, offline/read-only roots and reserved-name collisions. No new gates; remote acquisition remains opportunistic.
