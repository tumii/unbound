# Run log 2026-10-11: killcam, misc playtest findings, skatepark chain

Next: D19, O4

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
- D10 (PLAN-skatepark-map): `spawnSurfaceHeight` read only layer 0 and structure tops (issue 26-07-31-03 (a)), so every skatepark spawn started inside a solid hill lobe at 20 m and was pushed up to 300 m over about a second. The SpawnZone contract already promised "the highest surface", so (a) is fixed inside T5 rather than shipping the map with it; the coder reports every shipped map whose spawn height moves.
- D11 (PLAN-skatepark-map, following D10): "the highest surface" would have moved the under-ceiling spawns of cave_stress and testbed onto the slab above. Chosen rule: start at the layer-0 surface; only when it is buried in solid, climb to the top of that solid run; then the max with structure tops as before. Unchanged wherever layer 0 is open; the skatepark gets its 300 m hills. The skatepark spawn circles shrank to radius 14 m at (±372, ±420) to stay clear of the flag and midline pipes (plan S4 said radius 45 at (±340, ±435)).
- D12 (PLAN-skatepark-map, art critic blocker): the plan's open cave (|y| <= 100) reached the map's long edges with nothing between floor and ceiling, so the sky showed from the lower floor. Closed by two styled solid strips at |x| 396..400 m (lobe style), as round 2.
- D13 (PLAN-skatepark-map, art critic blocker 2): dashed outlines along floor contacts and patchy region rims are the outline renderer, not the map; filed as issue 26-09-13-02 (e) instead of holding the map.
- D14 (PLAN-skatepark-map): a narrow third fix round, against the two-round budget: the round-2 strips had a flat top (one 200 m edge, wall tops follow the ceiling only at loop vertices), leaving sky slivers. Same finding as round 2, coder and critic agreed on cause and fix (densify to 4 m), so it ran under the developer's "decide" instruction instead of stopping. Resolved.
- D15 (PLAN-skatepark-map): stopped before a fourth round. The critic rates the corner lobes' own wall tops (the plan's 2° arc, about 14 m between vertices against a 4 m ceiling grid) as a blocker: 1-3 px sky slits where the ceiling crests between vertices, and a 4 m recess where each strip meets its lobe. Not merged; see O2.
- D16: the developer's eight skatepark items went to the T5 coder as new scope, outside the round budget. Their two fix rounds (the x = 0 seam overlap and pipe bedding, then the corner-shading sliver) used up the budget for that scope; no tie-breaker was needed.
- D17: the roof shaft, the wall-run wall size and both ends of the tower ways cannot be photographed: the first-person pitch rendered level at 85°, and the top camera is clamped (ISSUE 26-09-03-15). The data shows the shaft open, so they were merged as PLAYTEST steps P-MAP-21/22, not held.
- D18: the engine corner-shading defect is worked around in the generator (10 mm slivers) and filed as low-26-10-11-13, not fixed in render; this plan does not touch the engine.

## Open points (O)

- O1: no `docs/reports/` file records a debt-critic run. One is offered for the next attended session.
- O2 (resolved by the developer's answer below; merged as 7fdbd74): PLAN-skatepark-map was not merged. Branch `worktree-agent-adf5c68249cc73d98` (worktree kept), all gates green (367 + smoke), reviewer mergeable; one art blocker open (D15). Recommendation: one more generator-only round, the lobe arcs at <= 4 m vertex spacing (about 0.5°) and the strip's inner edge meeting the lobe arc flush, then a re-shoot (`/tmp/unbound_sv/skatepark/r3.sh` plus a close shot along a lobe wall) and merge. Say go, or accept the slits and merge as is.
- O3: skatepark look, for you to decide since the plan fixes the colours: the dull-black 400 m central mountain barely separates from the default dark sky seen from the spawn hills; the canyon and entrance walls read black from below with the yellow-orange grid barely visible. Taste: the lobe walls' fine grid buzzes at range, the round stadium wall shows its flat segments, the far flag pipe reads as a free-floating tube. Unphotographed (scene viewer cannot raise the ego above the upper field): flag stands, canyon and entrance rims from above, the purple border; these are for the plan's PrintScreen step.
- Developer answer to O2/O3 (in chat): go, with an expanded round on the T5 branch. The stadium seams get matching style, no contour lines and no ceiling gaps. The start ramps no longer clip the hills. The wall-ride walls are doubled in length and height and alternate sides. The sky gets a smoky grey. The flag-tower grids get a muted team colour. The lower-floor elements are sunk below ground, preferably by extrusion from the terrain. Each tower gets a shaft from the roof to the flag and an irregular three-line wall-run way to the central hill. This is new developer scope, not a fix round; it goes to the T5 coder (resumed).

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

### PLAN-skatepark-map (T5)
A two-floor skatepark (five layers): the lower course is sunk into void-region pits, and the stadium walls run round into straight in one style. On top are flag towers with roof shafts and three-line wall-run ways to the central mountain, start pipes bedded in the hills, alternating double wall-run walls, team-tinted tower grids and a smoky grey per-map sky. `spawnSurfaceHeight` now climbs a buried layer-0 ground. It held for one art blocker, then took the developer's eight items plus two fix rounds; the final tester, reviewer and art critic verdicts were all mergeable.
MERGED 7fdbd74, 367 targets + smoke green.
- STATUS: touched "Maps, world, editor, tools" (skatepark, the ground-spawn rule); trimmed wording in Structures, Kill-cam, Flag and Thrusters to stay under the cap.
- issues: touched. Filed low-26-10-11-13 (polygon corner shading), -14 (layer-0 readers), -15 (baked tower team colours) and nit-26-10-11-16 (leftovers), each with code links. Issue 26-07-31-03 was narrowed on the branch.
- PLAYTEST: touched, P-MAP-20..24 (skatepark) and P-REN-20 (styled regions, from T4).
- KEYS: unchanged, no bindings.
- MAP: unchanged, no header added or moved (map_data.hpp, spawn_zone.hpp and scene_runner.hpp modified only).
- plan: deleted. Worktree and branch: removed. Journals: none.

## Points of attention

- Plans: map plans should state how region walls meet layers (wall tops follow layer heights only at loop vertices, so every region edge under a ragged layer needs vertices at the layer's grid spacing) and close every cave edge explicitly; both T5 blockers came from that.
- Plans: a plan's "keep z" rule fails for moved ground_relative boxes, and test contracts named files that `map_compile_lib` visibility forbids (T1/T2).
- Plans: T3 fixed a tessellation step (15°) that the art critic found too coarse; leave such constants to the coder with a visual criterion.
- Maps without an outline colour (DC T2) make outline work unphotographable; the T2 art check had to become a playtest step.
- Scene viewer: the ego cannot be placed at a chosen height, and inside a two-floor stadium a ground spawn lands on the lower floor, so upper fields of layered maps are unphotographable except from spots where layer 0 is buried. A `--spawn-z` (or `--spawn-layer`) flag would close this; the top camera is still clamped (issue 26-09-03-15).
- Agents: a coder's hand-back sometimes does not arrive as a message (check `git log` on the branch); a coder left running background test jobs keeps its worktree locked after reporting.
- Orchestrator: `cd /ai/unbound` before a `SendMessage` to an agent whose worktree the session stands in; `main` is read-only while standing in a worktree, so run-log edits wait until after `ExitWorktree`.
- Sandbox: a read-only empty `.git/config.lock` makes every `git branch -d` print a harmless "could not lock config file" warning.
- Load: the joint_limit animation tests and the collision_performance smoke fail on timing under parallel agent builds; every agent reran them alone.
- Scene viewer: a scripted first-person pitch of 85° rendered level (shaft shots), so vertical features cannot be photographed either; this is worth a look next to ISSUE 26-09-03-15.
- Shading: an artifact can look like geometry; ask the coder to check the data first, then the mesh shading, before moving geometry (the first seam round moved geometry for nothing).
