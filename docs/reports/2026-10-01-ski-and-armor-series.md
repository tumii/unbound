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

### PLAN-ski-and-attach-remodel

One ski field replaces the attach/grip/edge-hold/carve stack: a 10 cm hover layer, a rate-limited heading with an edge, and a wall lock by ski + side key funded by thrust. reviewer_high found no defect; the failing ACs went to the developer (D4); two fix rounds applied the decisions (round 2 fixed the empty-pool regen flicker the tester caught). Art critic mergeable after a second batch (tilt, ellipse, clean rim); the attach arrow stays a playtest item.

MERGED `1fb45e5`, 311 tests + smoke green, unused-deps and dependency-graph clean.

- STATUS: touched: new "One ski field for floors, slopes and walls"; four movement paragraphs marked superseded.
- ISSUES: touched: new "Ski-remodel leftovers"; five entries marked obsolete.
- PLAYTEST: touched: §GW 1062-1071 (step 3 reworded per D5).
- KEYS: touched: the Attach row (side mode default).
- MAP: touched: `physics/ski_field.hpp` added; `physics/attach_grip.hpp`, `ui/attach_support.hpp` deleted.
- Plan file: deleted (fully landed).
- Worktree and branch: removed.
- Journals: `.handover/ski-and-attach-remodel.md` folded (ISSUES, this entry) and deleted with the worktree.

## Points of attention

- **Plans:** both plans carried numbers that contradicted their own prose (plate: half-shin chevrons cannot lap by a third inside the span; ski: seeds that make AC7 and AC9 impossible). A planner check that each AC follows from the design's numbers would have caught both before coding.
- **Art rounds:** the plate plan's rule "art rounds change only values and the Numbers constants" stopped every real visual fix; plans whose risk is the look should allow contract changes in the art round or plan a second pass up front.
- **Tools:** testers and reviewers do not keep their own worktree when the session moves; with two plans in parallel one waited on the other repeatedly. Coders (isolation) resume fine. The scene viewer cannot centre on the head, has no team-0 ego, defaults the ego colour to white, and its `--spawn-xy` exists but finding a wall in range is trial and error.

