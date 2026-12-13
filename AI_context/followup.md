# Follow-up tracker

Record deferred findings with rationale, dependencies and links to relevant issues or evidence. The functional roadmap remains in docs/roadmap.md; this file does not duplicate it.

| Item | Rationale | Depends on | Origin |
|---|---|---|---|
| Asynchronous job API (bounded queue, progress, cancel, one terminal result) | Express hashes synchronously with a progress/cancel hook; transfers need jobs | MM4 | ISSUE-0001 D7 |
| Persist compatibility and execution evidence (contract operation 6) | Express returns assessments without storing them | E2, MM7/MM12 | ISSUE-0001 D8 |
| Inference property "file retained after load" to allow early lease release | Leases are held until InfReleaseModel for now | Inference M6/M8 | ISSUE-0001 D4 |
| Format identification by Inference for unknown files | Passarela only declares or sniffs container magic | Inference query (D8) | ISSUE-0001 D6 |
| Unregister/removal with lease checks; managed storage and import | Outside the Express scope | MM2, MM8 | ISSUE-0001 scope |
| Catalog notifications, multiple storage volumes | Non-binding review candidates | MM8, MM11 | architecture-review-notes |
| m68k qualification of the library | Express qualifies hosted x86_64 only | m68k pair, MM13 | ISSUE-0001 D11 |
| Qualify a file over 4 GiB on a large-file-capable volume | Hosted emul-handler truncates sizes (BUG-0001) | A capable volume for the target | ISSUE-0001 E1 |
| Disk-full fault injection for index and manifest writes | Only open failures are injected in E1 | A small volume or a fault hook | ISSUE-0001 E1 |
| Enumeration pairs aliases with packages in O(aliases × packages) | Acceptable at Express scale; sorted index allows a linear merge | Catalog size evidence | ISSUE-0001 E1 |
| Library calling convention for m68k (genmodule `cfunctionlist`, as aros-inference uses) | Register-based LVOs may be needed on m68k | m68k pair, MM13 | ISSUE-0001 D11 |
| Repeat the E2 sequence check without isolation once inference.library reuse across processes is fixed | aros-inference ISSUE-0029; E2 checks isolate per boot | ISSUE-0029 fix | ISSUE-0001 E2 |
| Merge aros-inference `e2-model-query` (model query, ISSUE-0028) and refresh `ports/inference` from its `main` | The Passarela build pins the branch commit `ee80285` | Owner merge | ISSUE-0001 E2 |
| Configuration tags of the model query (context length, session count) | Reserved; no consumer needs them in Express | Configurable contexts in Inference | ISSUE-0001 E2 |
