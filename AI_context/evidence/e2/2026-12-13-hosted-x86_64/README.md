# E2 qualification, hosted x86_64, 2026-12-13

Passarela tree `9ee7f67` (clean), passarela.library 0.2, with inference.library 7.0
from aros-inference `e2-model-query` at `ee80285` (dialogue profile). Pair
`2026-12-12-37ec9a91d0-image`.

- `summary.txt`: the verdict (14/14), with the KNOWN line apart from it.
- `e2.log`: registration and the three consumer clients (language, piper, refused).
- `assess-*.log`: one boot per `Passarela ASSESS`.
- `sequence.log`, `sequence.boot.excerpt.log`: the kept reproduction of
  aros-inference ISSUE-0029 (`ASSESS smollm` then `ASSESS piper` in one boot);
  the second process hangs. Known limitation, not a pass.
- `piper-compare.log`: native audio compared with the Linux reference.
- `e1-regression/`: E1 qualification (33/33) and host tests on the same tree.

Inference-side evidence (model query check, regressions of all profiles, the
ISSUE-0029 reproductions) lives in aros-inference under
`AI_context/research/evidence/issue-0028/` and `issue-0029/`.
