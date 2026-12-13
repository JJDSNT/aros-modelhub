# Current state

Updated: 2026-12-13

- Project: AROS ModelHub.
- Baseline: planning documentation; no implementation qualified.
- Active increment: [ISSUE-0001 — ModelHub Express](issues/ISSUE-0001.md); delivery order E1 library, E2 Inference integration, E3 Zune/MUI application.
- Status: technical investigation and plan recorded; proposed decisions D1–D11 await owner review. Those with architectural consequences are D1 identity, D2 in-place registration, D3 persistence, D4 leases and D8, an Inference model query plus an optional ModelHub adapter.
- Target: hosted x86_64, pair `2026-12-12-37ec9a91d0-image` (`~/aros-sdk/hosted-x86_64/current`).
- Blocking owner decisions: approve or amend D1–D4 and D8; schedule the Inference change relative to aros-inference ISSUE-0026; confirm the MIT license.
- Next action after approval: E1 step 1, which covers the build skeleton, genmodule, pair checks, SHA-256 linkage and vectors.
- No tests or implementation results yet.
