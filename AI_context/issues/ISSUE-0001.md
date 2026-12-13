# ISSUE-0001 — ModelHub Express

Status: planned
Created: 2026-12-13

## Objective

Deliver a first functional vertical increment of ModelHub, preserving its long-term roadmap and independent operation.

## Deliveries (in order)

- E1 — Functional native modelhub.library.
- E2 — Functional integration between ModelHub and Inference, in accordance with the existing project documentation.
- E3 — Functional native Zune/MUI application for viewing local models.

## Planning responsibility

Before implementation, study the existing project documentation in full, including docs/roadmap.md, the architecture and the integration contract. The existing documentation is the authority for component responsibilities and integration design; this tracker defines delivery outcomes, not a new architecture. Record any gaps or contradictions and present them for review rather than assuming architectural decisions. Inspect the relevant Inference implementation and target SDK. Identify which roadmap points, partial milestones and prerequisites are necessary for each delivery. Record the resulting plan, dependencies, decisions and acceptance checks here. Do not assume that any entire milestone must be completed solely because it relates to a delivery. Select implementation mechanisms based on investigation, not on a predetermined design in this tracker.

## Scope

Keep the first increment focused on the three functional deliveries. Downloads, import/copy/storage management, updates, removal, remote models and KITTY integration are outside this increment unless an essential prerequisite is identified and agreed. The original roadmap remains unchanged.

## Qualification and tracking

Demonstrate each delivery with real functional evidence and relevant regression tests. Record target, build, test results, limitations and commit references. Update current_state.md as work progresses; record bugs and deferred work in their respective trackers. No implementation or qualification has been performed yet.
