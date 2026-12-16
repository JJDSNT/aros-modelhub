# Development instructions

Read README, docs/architecture.md, docs/roadmap.md, docs/inference-passarela-contract.md and AI_context/current_state.md before work. Track work in AI_context/ (active issue, bugs.md, followup.md); the roadmap in docs/ is the authority and is not changed by trackers.

## AROS toolchains, SDKs and shared workspaces

AROS toolchains, SDKs and working rules live in `~/aros-sdk` (own git repository). Follow `~/aros-sdk/POLICY.md` and `~/aros-sdk/WORKFLOW.md`; read and update `~/aros-sdk/WORKSPACES.md` before creating, switching, building in, testing with or deleting any AROS worktree, build, image or shared host resource. Work only in directories your agent owns.

## Reuse and integration review

Read the accepted local-store ADR and ecosystem research before storage work. Inventory SDK components; compare integrated ports, selective reuse and native composition as a dependency graph. Record evidence and rationale in the tracker. Avoid redundant parsers/transports and unnecessary runtimes. Candidates are not mandatory ports; qualify as needed by functional gates. Preserve architecture and priorities.

## Endianness independence (required)

Follow the [shared endianness policy](https://github.com/JJDSNT/aros-sdk/blob/main/POLICY.md#7-endianness-independence). Design portable code for both little-endian and big-endian targets; never implicitly depend on host byte order. Use explicit format/protocol conversions at binary boundaries, preserving existing native ABI semantics. Do not infer big-endian runtime qualification from cross-compilation or host tests.

Priority retrospective audit: record a dedicated open work item in the existing tracker and integrate audit findings into the current development cycle without changing existing Express acceptance or reopening qualified milestones.

Audit focus: MODELS: artifact metadata and catalogs, SQLite and OCI/ModelPack dependencies, checksums and binary I/O, model package records and Inference integration; preserve portable formats and verify independent locations. Record exact revisions, configurations, findings, corrective actions, byte-vector/interoperability tests and actual LE/BE qualification or blockers. Preserve approved priorities and Express scope.
