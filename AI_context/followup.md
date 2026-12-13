# Follow-up tracker

Record deferred findings with rationale, dependencies and links to relevant issues or evidence. The functional roadmap remains in docs/roadmap.md; this file does not duplicate it.

| Item | Rationale | Depends on | Origin |
|---|---|---|---|
| Asynchronous job API (bounded queue, progress, cancel, one terminal result) | Express hashes synchronously with a progress/cancel hook; transfers need jobs | MM4 | ISSUE-0001 D7 |
| Persist compatibility and execution evidence (contract operation 6) | Express returns assessments without storing them | E2, MM7/MM12 | ISSUE-0001 D8 |
| Inference property "file retained after load" to allow early lease release | Leases are held until InfReleaseModel for now | Inference M6/M8 | ISSUE-0001 D4 |
| Format identification by Inference for unknown files | ModelHub only declares or sniffs container magic | Inference query (D8) | ISSUE-0001 D6 |
| Unregister/removal with lease checks; managed storage and import | Outside the Express scope | MM2, MM8 | ISSUE-0001 scope |
| Catalog notifications, multiple storage volumes | Non-binding review candidates | MM8, MM11 | architecture-review-notes |
| m68k qualification of the library | Express qualifies hosted x86_64 only | m68k pair, MM13 | ISSUE-0001 D11 |
