# Current state

Updated: 2026-12-13

- Project: AROS Passarela. License: MIT.
- Active increment: [ISSUE-0001 — Passarela Express](issues/ISSUE-0001.md); delivery order E1 library, E2 Inference integration, E3 Zune/MUI application. Decisions D1–D11 are approved; D2 keeps the quick check distinct from integrity verification.
- Target: hosted x86_64, pair `2026-12-12-37ec9a91d0-image` (`~/aros-sdk/hosted-x86_64/current`).
- Identity: the project was renamed from ModelHub to Passarela on 2026-12-13 (ISSUE-0001, Identity).
- E1 (`passarela.library`, `Passarela` CLI fixture): implemented in `5ee4339`, renamed in `b30da1d`, then revalidated in full.
  - Host tests pass; the hosted qualification passes 32/32 (evidence in `evidence/e1/2026-12-13-hosted-x86_64-passarela/`).
  - Open: qualification of a file over 4 GiB, because the hosted volume is not large-file capable ([BUG-0001](bugs.md)). The library refuses such files explicitly.
- Build: `make hosted-x86_64`. Checks: `make check-host`, `make check-hosted-x86_64`.
- Next action: owner review of E1 with that limitation; then E2 (Inference model query in aros-inference under its own issue, then the Passarela adapter and the consumer path).
