# Run log 2026-10-01: ski remodel and armor redesign

Next: D6, O1

Started on the developer's word ("the ski plan is ready ... once the armor plan has landed, also start that; they should not touch the same files - you check and decide what to run when"). PLAN-ski-and-attach-remodel is `ready` (High pair) at start; the armor plan is still being written by the planner.

## Decisions (D)

- D1 PLAN-plate-redesign-first-pass runs in parallel with PLAN-ski-and-attach-remodel: no file appears in both plans (render suit mesh/effects/visuals and modelling armor vs physics, input, app, HUD overlays), and the plate plan states the same.
- D2 PLAN-plate-redesign-first-pass: the plan's shin chevron numbers (height l/2 at pitch 2l/3) leave an l/6 gap between chevrons, against the developer's draft ("overlap by 1/3rd of their length"), the plan's own prose and AC9; the orchestrator resolved it from the draft as height = l at pitch 2l/3 (lap l/3) and sent it to the coder instead of back to the planner.
- D3 PLAN-plate-redesign-first-pass merged after one fix round with its art round 2 stopped: the four remaining visual fixes need contract changes beyond the plan's art-round rule (none is a hard artifact); they are filed as one follow-up for the planner rather than a third round. The developer chose "shorter chevrons, keep the span" over D1's half-shin chevrons. Also merged on this branch: the `audio -> game` dependency rule that PLAN-unify-force-damage's write-back missed (main's dependency-graph check was red).
- D4 PLAN-ski-and-attach-remodel, developer decisions after reviewer_high (no implementation defect; ACs failed on the plan's rules): lock heading stays rate-limited as planned (the lip-entry slide is accepted); the single nearest surface stays (a nearer floor hides the wall); gravity's bearing fades across the layer ramp and AC2's band becomes ±10 mm; no regen on ticks the lock assist uses thrust, consistent with jetting.
- D5 Orchestrator's calls on the same review: AC7 rewritten to "forward turns least, both side modes turn" (the edge only brakes lateral speed, never rotates it; speed ordering kept); the smoke hold measured from the tick the entry fall is arrested; the coder's region-boundary sweep fix (step 11) and the roof jet-vectoring change (structure roofs now vector like terrain) accepted.

## Open points (O)

## Plans

### PLAN-plate-redesign-first-pass

The light and medium (and the heavy's shared parts) got scale mail, chevron cascades, lapping shin chevrons with a notched rear tube, forearm hulls, a new helmet and team-coloured plates with the player colour glowing under laps. One fix round (shin lap, thigh clearance, tube contract), reviewer mergeable; art critic: no hard artifacts, four visual follow-ups and the helmet likeness left for a follow-up plan (D3).

MERGED `80ed862`, 310 tests + smoke green, unused-deps and dependency-graph clean.

- STATUS: touched: the suit-model paragraph (plate redesign line).
- ISSUES: touched: new "Plate-redesign leftovers"; "Deep-plates leftovers" (d) closed, (e) partly.
- PLAYTEST: touched: §GV 1056-1061; §GO marked superseded for light and medium.
- KEYS: unchanged: no binding.
- MAP: touched: `suit/armor.hpp` and the suit_mesh builders (no header added, moved or deleted).
- Plan file: deleted (fully landed; D1 change recorded in STATUS).
- Worktree and branch: removed.
- Journals: none.

