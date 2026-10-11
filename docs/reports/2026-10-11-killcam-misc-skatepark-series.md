# Run log 2026-10-11: killcam, misc playtest findings, skatepark chain

Next: D10, O2

Plans in this run (all developer-approved 2026-10-11): PLAN-killcam-slowmo, PLAN-misc-playtest-findings, and the skatepark chain in order PLAN-tapered-box (T1), PLAN-structure-cuts (T2), PLAN-pipe-slope-bend (T3, High pair), PLAN-region-style (T4), PLAN-skatepark-map (T5).
Out of scope by the developer's word: PLAN-armor-refit and its `.handover/armor-handover.md` (waits for the developer and the planner).

## Decisions (D)

- D1 (PLAN-killcam-slowmo, reviewer finding 2): K1 reads "the fatal round". On a joiner, game events arrive in snapshot-period batches after the kill match event, so the fatal round's end is recorded up to one batch period after the death. `fatalShotTime` accepts end events up to that slack after the death; the shot time stays at or before the death.
- D2 (PLAN-killcam-slowmo): to honour D1, a pending `k_killed` kill-cam now waits until the buffer head passes death + 50 ms before it starts (inside the shell's 300 ms start grace). A skip or interact request during that wait is a no-op; accepted as is.
- D3 (PLAN-misc-playtest-findings): no art critic. The visible parts are the visibility gate of the existing Player Debug window (the scene viewer forces it by flag, so pictures would not change) and a 1 m earlier flag reach (a timing a still cannot judge); both are playtest steps.
- D4 (PLAN-structure-cuts, reviewer finding 1): the tunnel's concave inside edges (floor and ceiling against the walls) keep their outline. A buried coplanar piece face must not count as a crease continuation; the plan's "Over-corrected: tunnel edges without outline" and the old four-box flagstand set the intent. Fixed in round 1 rather than filed.
- D5 (PLAN-structure-cuts, re-review finding A): the round-1 crease rule is all-or-nothing per edge, so a third structure resting on one sample point of a seam between two touching coplanar structures brings the whole seam line back. Not measurable across the 18 shipped maps from the sandbox; filed as an accepted-risk issue with a playtest look instead of a third round.
- D6 (PLAN-structure-cuts, art critic): DC T2 sets no structure outline colour, so the outline half of the plan (seam suppression, rim and inside-edge creases) cannot be photographed. It is pinned by `box_cuts_mesh_test` and the direct `creaseContinues` tests, and the visual check is a playtest step with outlines on; no throwaway map build was made for pictures.
- D7 (PLAN-pipe-slope-bend, art critic should-fix): corners and bowls read faceted at the 15° revolution step (flat shading bands about 9.5 m wide on a R 30 m outer wall, kinked rims). The plan sets `k_bend_step_rad` = π/12 explicitly, so it is not changed in this branch; filed as an issue for the developer to decide a finer or arc-length-based step.
- D8 (PLAN-pipe-slope-bend, re-review N1): the bowl-join fix halves every bowl's section segments, which cracks a hand-placed bowl joined at one end to a one-sided pipe. No map has one and the round budget was spent; filed as issue 26-10-11-11 (a) and named in the T5 coder brief instead of a third round. The plan's "`k_arc_segments` steps around the cross-section" for bowls is read as "the arc's angular step" (half the count over half the section).
- D9 (PLAN-region-style): no art critic for T4 itself. No shipped map has a styled region until T5's skatepark, and unstyled walls are pinned unchanged by the mesh tests; T5's critic run judges the styled walls on their first real map.

## Open points (O)

- O1: no `docs/reports/` file records a debt-critic run. One is offered for the next attended session.

## Plans

### PLAN-killcam-slowmo
An un-interacted kill-cam now eases from 100 % to 25 % over the second before the fatal shot, holds 25 % to the death and is back to 100 % 250 ms later; the shot is found in the live buffer by the fatal round's id and weapon. One fix round: the weapon filter on the fire match, the joiner round-end slack (D1, D2), doc nits. Residuals of the slack filed as issue 26-10-11-05.
MERGED bb7e585, 359 targets + smoke green.
- STATUS: touched "Replay, spectating, kill-cam" (Kill-cam bullet); trimmed the HUD types list and the body.hpp detail (both in headers) to stay under 45 KiB.
- issues: touched, filed low-26-10-11-05 (link at `fatalShotTime`); none closed.
- PLAYTEST: touched, P-REP-12, P-REP-13.
- KEYS: unchanged, no bindings.
- MAP: unchanged, no header added, moved or deleted.
- plan: deleted. Worktree and branch: removed. Journals: none.

### PLAN-misc-playtest-findings
Dash costs 500/1300/3200 give the light two half-pool dashes and the medium 13/20 (kernel hash re-pinned), the chaingun fire is a falling sine thump, the Player Debug window follows F3, and the flag reach lead is 3 m. No fix round; the reviewer's contract gap on velocity quantisation (pre-existing) and three comment nits are filed.
MERGED 44f4750, 359 targets + smoke green.
- STATUS: touched "Simulation core" (kernel hash, which was stale), "Movement" (dash cost), "Suits and loadouts" (dash share invariant).
- issues: touched, filed low-26-10-11-06 (link at `PlayerState::velocity`) and nit-26-10-11-07 (link at the F3 handler); low-26-10-03-06 now names 500,1300,3200.
- PLAYTEST: touched, P-MOV-11 rewritten, P-MOV-12 folded into it, P-AUD-11, P-HUD-12, P-ARM-20.
- KEYS: touched, F3 row names the Player Debug window.
- MAP: unchanged, no header added, moved or deleted.
- plan: deleted. Worktree and branch: removed. Journals: none.

### PLAN-tapered-box (T1)
Boxes take per-side top insets (`top_inset_mm` / `top_scale`): containment, collision, footprint, spawn top, 3D mesh, 2D slice, bake mirroring and the editor plan view agree on one convex solid, and plain boxes are unchanged (kernel hash untouched). DC T2's flagstand bases taper to 0.9, with team 1's ground-relative walls re-seated in z, a justified deviation from the plan's "keep z". One header-only round closed the confirmed contract gap on mirroring and added the `half_z > 0` precondition; it did not count against the budget. Art critic: mergeable, no blockers. Taste for the developer: both towers are plain grey grid boxes with no team landmark, and the first-person weapon covers about the lower-right quarter of the frame.
MERGED f082d93, 360 targets + smoke green.
- STATUS: touched "Simulation core" (Structures bullet).
- issues: touched, filed low-26-10-11-08 (link at `fillSlicePolygon`); none closed.
- PLAYTEST: touched, P-MAP-13, P-MAP-14.
- KEYS: unchanged, no bindings.
- MAP: touched, world gains `box_section.hpp` and `:structure_reflect`.
- plan: deleted. Worktree and branch: removed. Journals: none.

### PLAN-structure-cuts (T2)
A box's manifest `cuts` are carved out at bake into box pieces with render-only grid offsets that keep one grid phase. Each DC T2 flagstand is now one tapered tower with a flag tunnel. One fix round: the tunnel's concave inside edges kept their outline (D4), plus .fpsmap layout and grid-offset contract sentences; a direct `creaseContinues` test followed. Art critic: no artifacts, the grid is continuous across seams, and outlines are unverifiable on this map (D6). Taste for the developer: at 0.9 the towers read as plain blocks next to the strongly tapered Tribes 2 original, and the flag window sits under a thin 2 m roof.
MERGED 0090f0c, 362 targets + smoke green.
- STATUS: touched "Simulation core" (Structures bullet: cuts).
- issues: touched, filed low-26-10-11-09 (link at `creaseContinues`); extended low-26-09-13-02 (c) and (d).
- PLAYTEST: touched, P-MAP-13 reworded for the one-piece tower, P-MAP-15, P-MAP-16.
- KEYS: unchanged, no bindings.
- MAP: unchanged, no public header added or moved (new test files only; `expandBoxCuts` lives in `map_compile_lib.hpp`).
- plan: deleted. Worktree and branch: removed. Journals: none.

### PLAN-pipe-slope-bend (T3, High pair)
Pipes can slope along their axis, a new `bend` primitive gives level corners and bowls, `bowl_ends` closes a straight with half-ball bowls at bake, and the bake joins pipe ends that meet head-on with no seam and a carried grid; dev map `pipe_park`. Two fix rounds, tie-breaker not used: round 1 the unused-deps gate, Doxygen and comment fixes and four test gaps (−u bowl collision, both-ends bowl mesh, bounding-sphere brute force, footprints); round 2 the art critic's blocker, pinholes at the bowl-to-straight join (T-junctions), fixed by matching the bowl's section vertices to the arc's (D8). Should-fix faceting of corners at the plan's 15° step filed for the developer (D7); taste: a corner's far-rim outline is faint.
MERGED 8876f42, 366 targets + smoke green.
- STATUS: touched "Simulation core" (Structures bullet: slope, bend, bowl_ends, joins, `pipe_park`); trimmed Scene viewer and Arm wording to stay under 45 KiB.
- issues: touched, filed low-26-10-11-10 (link at `capsuleArcOverlap`), low-26-10-11-11 (links at `addBend`, `markJoinedPipeEnds`), low-26-10-11-12 (link at `k_bend_step_rad`); low-26-07-20-01 (a) narrowed to pitch/roll and sloped joins.
- PLAYTEST: touched, P-MAP-17 (skiing), P-MAP-18 (look and the unphotographed 2D view), P-MAP-19 (editor).
- KEYS: unchanged, no bindings.
- MAP: touched, world: `pipe_bend.hpp`, `structure_primitive.hpp` lists bend.
- plan: deleted. Worktree and branch: removed. Journals: `.handover/pipe-slope-bend.md` (worktree-only, folded here) removed with the worktree.


### PLAN-region-style (T4)
A region can carry its own structure style (manifest `fill_color`/`grid_color`/`outline_color`, fpsmap, export, mirror, editor); styled region walls are drawn by the structure pass with grid and rim outlines, unstyled ones exactly as before. One fix round, comments only (a false editor doc claim, a missing brief, inline comments). No art critic (D9). Accepted deviations for the planner: an all-default style still exports `fill_color`, caps grid in plan from the loop centroid, a degenerate styled region keeps an empty batch, the editor gained a "styled" checkbox; "bake identically" means same content, one extra byte per region.
MERGED 93b42ee, 366 targets + smoke green.
- STATUS: touched "Rendering" (Structures style overrides per region; Terrain: styled walls in the structure pass).
- issues: touched, low-26-09-12-02 (d) editor/C++ default grid colour mismatch (link at `DEFAULT_STRUCTURE_GRID_COLOR` in `model.js`); none closed.
- PLAYTEST: unchanged, the plan's region steps run on T5's skatepark and are filed with T5.
- KEYS: unchanged, no bindings.
- MAP: unchanged, no header added or moved (new dependency edges are inside render).
- plan: deleted. Worktree and branch: removed. Journals: none.
