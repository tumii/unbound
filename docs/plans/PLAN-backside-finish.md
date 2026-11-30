# PLAN-backside-finish: the backside's last art residuals

Status: draft (umbrella; planner, 2026-11-26: split into three plans, planned in this order:
- F1 `backside-finish-shoulder`: ISSUE 26-11-25-14, landed 18ef6ca. Art critic notes for F2/F3:
  - the top and back cameras cannot see the shoulder bases, which the arm tubes hide, so use close above-behind shots;
  - from the heavy's rear-right quarter the shoulder pod still reads as touching the pad in projection;
  - a small grey blob sits at the heavy trunk's cyan-trim end;
- F2 `backside-finish-deep`: 26-11-24-11, 26-11-25-06, 26-11-25-07, 26-11-26-01, the ridge and pack skin, pair art-ultra;
- F3 `backside-finish-shading`: 26-11-24-19 and the two heavy blobs, `entity.frag` and the tube skin, pair art-ultra.)
Pair: to decide (recommendation: `art-ultra`)
Backlog source: docs/backlog/final-backside-redesign.md, closing the series: "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float. The shoulder thrusters get an extended ridge where they can originate from, the utility arm root shall sit also on the ridge."
Concept sources: none beyond the backlog draft (render look).

## Decided with the developer

- The series closes with this plan and `PLAN-backside-slide-rows`; the issues the series opened are fixed here or there, not left open.
- ISSUE 26-11-25-07 (anvil top bare): the faction skin (CORE hex, DEEP scales) continues over the anvil's top face.
- ISSUE 26-11-25-14 (shoulder trunks against the arm pads): fix both. Planned in F1: one 20 mm drop of the shoulder root's walk start on every suit, the pad-cone clause covering the lead-in, and the medium's 0.65 mm root-sample graze on its stows accepted (developer, 2026-11-30).
- ISSUE 26-11-24-11 (DEEP's resting tube roots stand off its shallower ridge) moved here from `PLAN-backside-handover` 9b3 (developer, 2026-11-26). It is fixed on DEEP's render side, by covering or socketing the root region of its ridge. `k_tube_rows` roots stay, because the rows are per suit, not per faction, and CORE's roots read right.
- In scope as well (planner, 2026-11-26, the developer away; moved from `PLAN-backside-cleanup`): the heavy's specular blobs, ISSUE 26-11-16-18 (a) (a bright blob on the gun at the hand-over) and ISSUE 26-11-17-02 (b) (the chest dome as a soft white blob in front_left frames). Both are render shading.
- In scope as well: ISSUE 26-11-25-06 (DEEP pauldron runs into the anvil: plate clears the anvil or visibly rests on it), ISSUE 26-11-26-01 (DEEP heavy foot scale streaks and glints), ISSUE 26-11-24-19 (cyan slivers on striped tube outlines: fade per fragment or drop the edge-on stripe sides).
- Accepted and closed (developer ruling, planner session 2026-11-26; the orchestrator deletes the files and their links): ISSUE 26-11-24-07 (heavy mortar-active M launcher hip hold), ISSUE 26-11-16-01 (main trunk taste points (c); the whole issue).

## Current state

To establish in the planner session: `render/pack_ridge.cpp` (anvil, `anvilOutsideMm`, `buildSpineRidgeMesh`), `render/thruster_root.hpp` (shoulder rule), `render/entity_effects.cpp` (CORE shoulder lead-in), `render/suit_mesh.cpp` (DEEP ridge mail), `render/shaders/entity.frag` + `render/tube_skin.hpp` (`tubeStripeEdgeWeight`). Shots named in each issue file.

## Open questions (for the planner session)

- Blast radius: `entity.frag` and `suit_mesh.cpp` are shared; whether the sliver fix (26-11-24-19) is its own small step.
- P-REN step numbers.
