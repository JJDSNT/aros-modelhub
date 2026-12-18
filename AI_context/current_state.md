# Current state

Updated: 2026-12-13

- Project: AROS Passarela. License: MIT.
- Active increment: [ISSUE-0001 — Passarela Express](issues/ISSUE-0001.md); delivery order E1 library, E2 Inference integration, E3 Zune/MUI application. Decisions D1–D11 are approved; D2 keeps the quick check distinct from integrity verification.
- Target: hosted x86_64, pair `2026-12-12-37ec9a91d0-image` (`~/aros-sdk/hosted-x86_64/current`).
- Identity: the project was renamed from ModelHub to Passarela on 2026-12-13 (ISSUE-0001, Identity).
- E1 (`passarela.library`, `Passarela` CLI fixture): implemented in `5ee4339`, renamed in `b30da1d`, then revalidated in full.
  - Host tests pass; the hosted qualification passes 32/32 (evidence in `evidence/e1/2026-12-13-hosted-x86_64-passarela/`).
  - Open: qualification of a file over 4 GiB, because the hosted volume is not large-file capable ([BUG-0001](bugs.md)). The library refuses such files explicitly.
- E2 (Passarela × Inference): implemented; functionally qualified on hosted x86_64, 14/14 (evidence in `evidence/e2/2026-12-13-hosted-x86_64/`).
  - Inference side: model query `InfQueryModelFileA` on aros-inference branch `e2-model-query` (`ee80285`, ISSUE-0028), not merged into its `main` yet.
  - Known limitation: a second process cannot reuse a resident inference.library (aros-inference ISSUE-0029, priority pending, present before E2). The checks isolate it per boot and keep a reproduction (`KNOWN`).
- Build: `make hosted-x86_64`. Checks: `make check-host`, `make check-hosted-x86_64`, `make check-hosted-x86_64-e2` (aros-inference dialogue profile in `INFERENCE_ROOT`, and uv).
- Next action: root-cause fix of aros-inference ISSUE-0029 (priority, owner decision 2026-12-13); E3 (Zune/MUI viewer) may be implemented in parallel, qualified after the fix.

## Owner priorities (2026-12-14)
- First: modular, intelligent incremental build; progress must be checked against current implementation, not assumed complete.
- Second: [accepted model storage architecture](../docs/adr/0001-local-model-stores.md); [research](../docs/research/model-storage-and-packaging-ecosystem.md). Adapt Express persistence without legacy fallback. Existing ISSUE-0029/E3 qualification dependency remains. No implementation or qualification claimed by this documentation update.

## First documentation review (2026-12-14)

Priorities: (1) verify and complete modular intelligent incremental build, (2) qualify integrated model infrastructure and adapt Express persistence, (3) continue existing functional gates. Compare direct subsystem ports, selective reuse and native composition. oci-c is a candidate, not a commitment. Preserve ISSUE-0029/E3 qualification dependency. Documentation only; no build or implementation completion claimed.

## Approved next increment — Express II (2026-12-14)

[ISSUE-0002](issues/ISSUE-0002.md) defines E4–E13, local-first, with conventional checkpoint E7 and cumulative managed/hybrid checkpoint E13. E4/E5 foundations anticipate remote references without implementing remote execution. First verify and complete modular incremental build. Preserve ISSUE-0001 status/evidence and ISSUE-0029/E3 qualification dependency. Remote acquisition may be included when naturally supplied by qualified ports and without delaying local delivery; remote execution discovery remains future scope. Existing MM0–MM13 remain authoritative. Planning approved; no implementation or qualification claimed.

Owner-approved coexistence refinement: conventional models and isolated managed OCI stores under MODELS: (provisional Passarela/ child), optional in-place cataloging, ownership-safe GC and independent Inference. See ADR and ISSUE-0002. Qualification pending; no implementation claimed.

Renumbering supersedes the prior E4–E9 plan; traceability in ISSUE-0002. No new MM gates or implementation claims.

Inference intervention checkpoints recorded in ISSUE-0002 and linked technical review: E5/E7 conventional, E9–E11 compound assessment, E12 leases, E13 hybrid. Documentation only; no new milestones or code changes.

## Joint discovery/routing research checkpoint (2026-12-18)

Owner-requested [joint research record](https://github.com/JJDSNT/aros-inference/blob/main/docs/inference-routing-research.md) reviews current placement/lease interfaces and future remote offerings and compares optional candidate handoff/resolver approaches. Existing MM7/MM9/MM12 and Express II alignment remain unchanged. No code/build/qualification or implementation authorization; preserve E7/ISSUE-0029 obligations. Next research is metadata fixtures and capability/lifetime boundary review.


2026-12-18 — [Optional dependency constraints](../docs/inference-passarela-contract.md) and [FinOps follow-up](../docs/research/finops-model-catalog.md): owner requires explicit scoped opening failure and no circular library dependency. Catalog-only path must not call Inference; PasAssess must remain a non-reentrant direct assessment. Expanded bidirectional economics research, no new gate or implementation; preserve E7/ISSUE-0029 and current priorities.
