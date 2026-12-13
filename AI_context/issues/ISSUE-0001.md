# ISSUE-0001 — ModelHub Express

Status: planned
Created: 2026-12-13

## Objective

Deliver a first functional vertical increment of ModelHub, preserving its long-term roadmap and independent operation.

## Deliveries (in order)

- E1 — Native modelhub.library: a functional, tested library providing the minimum model catalog capabilities required by the increment.
- E2 — Integration with inference.library: establish working communication and discover/list actual local models already available to Inference. Preserve component independence and the documented responsibility boundaries.
- E3 — Native Zune/MUI application: consume modelhub.library and display the actual local models made available through the integration.

## Planning responsibility

Before implementation, read docs/roadmap.md and the architecture, integration contract and related documentation. Inspect the relevant Inference implementation and target SDK. Identify which roadmap points, partial milestones and prerequisites are necessary for each delivery. Record the resulting plan, dependencies, decisions and acceptance checks here. Do not assume that any entire milestone must be completed solely because it relates to a delivery. Select implementation mechanisms based on investigation, not on a predetermined design in this tracker.

## Scope

Keep the first increment focused on the three functional deliveries. Downloads, import/copy/storage management, updates, removal, remote models and KITTY integration are outside this increment unless an essential prerequisite is identified and agreed. The original roadmap remains unchanged.

## Qualification and tracking

Demonstrate each delivery with real functional evidence and relevant regression tests. Record target, build, test results, limitations and commit references. Update current_state.md as work progresses; record bugs and deferred work in their respective trackers. No implementation or qualification has been performed yet.
