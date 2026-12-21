# PLAN-RUNWAY-cave-revamp: ubd_cave revamp, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/cave-revamp`, worktree `.claude/worktrees/cave-revamp`
Concept rows: guidance/unbound - gametypes.csv rows "maps: are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)" and "spawn zones: usually approx 25% of the map close to your base; ..."; no deviation file touches them.
Source: docs/backlog/map-rework-cave.md (human-owned; quoted below), and the bullet in docs/backlog/ZZZ-housekeeping.md it grew from ("revamp map: cave -> 4 similar quarters mirrored, colored holes, round highway around, vision blockers around central arena, ball in middle crater (with flag for team-0 flag modes); interesting "outside highway" area -> correct scale houses?, rock gardens? becomes default ftdm map.").
Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").
A planner or orchestrator that picks the series up starts cold from the usual cold start plus this file, read on the branch; nothing that matters may live only in a session or in `.handover/`.

Bootstrap: this runway and its first plans were written in `main`'s checkout because the branch did not exist yet; `PLAN-cave-revamp-setup.md` makes the branch and moves them onto it.
From then on they live on the branch only.

## Goal of the series

`ubd_cave` becomes a four-quarter cave arena for ftdm: a central crater with a floating orb that carries the team-0 flag, four divider walls along the compass axes with a circular highway tunnel and a small outer tunnel each, a ring highway, four coloured skylight holes with a vertical outer cave wall under them, a pock-marked crater top with a 30 m rim wall, a large blue sun, and a two-storey house on each side of each wall with a cellar joining the pair under the wall.
`configs/ftdm.server.cfg` plays on it.
Today's cave keeps its role as a test fixture under a new internal name, so no geometry regression test loses its map.

Must not change: the simulation kernel, the wire and snapshot formats, the `.map.ubd` format, every other map.
Only map sources, map tests, one server preset and docs change; any C++ outside tests is out of scope for this series and needs the planner first.

The draft, verbatim:

> 4 walls along the compass axes, one to each side from the central plaza; height: the full cave; extend: from plaza to the edge with 2 perfectly circular tunnels through each: one for the highway that runs in a perfect circle with 2/3 of cave radius; tunnel diameter is 6m; and a smaller tunnel at the outer edge with 3m radius (heavy fits through, but not two);
> Wall thickness is 4m.
>
> Highway is a circular pipe with a 6m radius, and 1m thickness; though only the lower part. Note that the inner floor height is 1.5m deeper than the outer. The pipe cut gives a natural small slope up into the circle segment (so the outer radius of the highway pipe is exactly on the height of the inner plaza, the bottom of the highway may be a bit below that level actually, dependent on the angles you cut the pipe; target is roughly the same, optimally 0.5 m below plaza level for lowest inner surface)
>
> In the middle of the central crater, there is a flying orb with the team-0 flag ontop
> The floor exactly below the middle crater is a bowl shape.
>
> On the walls, there is a house in realistic-ish dimensions with its back to the wall. (See sketch)
>
> the outer wall shape shall be adapted such that it moves inward exactly where the 4 outer colored holes are (if the holes are not colored yet, color-code them like on skatepark).
> the idea is that the quarter of the hole wall that faces away from the center goes directly over into the wall. But: the wall then receeds back to the original outer border.
>
> The top floor stays the round-ish shape, but gets crater 30m walls all around its outside, on the "floor" of the crater (upper level), add some smaller craters (max 2m depth from bottom to rim) to give the whole floor a pock-marked moon-like design.
> Adapt the "sun" to be 8 times the normal moon size and make it blue

## Decisions that bind

All taken with the developer on 2026-12-20.

- D1 Series shape: a runway on `feature/cave-revamp`, merged into `main` once at its end.
- D2 Tunnel sizes: the highway tunnel through each wall has radius 6 m, concentric with the highway pipe's axis, so the highway trough runs on through the wall.
  The outer tunnel has radius 1.5 m (diameter 3 m): the draft's intent "heavy fits through, but not two" wins over its "3 m radius".
  Heavy suit: height 2200 mm, radius 700 mm (`unbound/common/suit/suits.hpp`).
- D3 Fixture: today's `ubd_cave` (generator, manifest, heightmaps) is frozen as the internal map `ubdev_cave_fixture`, and every test that pins its geometry moves to it (CR-1).
  `ubd_cave` is then free to change.
  The developer's follow-up: minimal geometry test maps (the repo already has some) take over that testing instead of full-size maps (CR-7).
- D4 Quarter layout: the four coloured holes sit on the quarter bisectors (45°, 135°, 225°, 315°), in the colours of `ubd_skatepark`'s `ENTRANCES` (`maps/ubd_skatepark_source/gen_skatepark.py`): NW blue (0.10, 0.55, 1.0), NE yellow (1.0, 0.90, 0.10), SE red (1.0, 0.15, 0.15), SW green (0.20, 1.0, 0.35).
  Team 1 spawns in the south half (SW and SE quarters), team 2 in the north half (NW and NE), both in the band outside the highway.
- D5 ftdm: the map declares `"modes": ["one_flag"]` with a team-0 flag stand on the orb; `configs/ftdm.server.cfg` sets `map_path = ubd_cave` (today `ubd_rabbit_hole`).
  The game's default `map_path` (`ubd_drop`) does not change.
- D6 Highway cross-section: floor inside the ring (the plaza) at level P; floor outside the ring at P + 1.5 m; the pipe's ride surface (radius 6 m, wall 1 m, concave) lowest at P − 0.5 m.
  The inner lip is cut where the ride surface reaches P, the outer lip where it reaches P + 1.5 m.
  The centreline circle has radius 2/3 of the open cavern's radius (152 m in today's generator, `RIM_INNER` 38 cells × 4 m), so 101.33 m.
- D7 Walls start at the central crater's rim and run to the cave edge, 4 m thick, from the floor to the ceiling.
  House pairs stand between the highway's outer lip and the outer tunnel, one house on each side of each wall, its back to the wall; the cellar passage runs under the wall and joins the pair (4 pairs, 8 houses).
- D8 House: a dummy two-storey gable-roof house with a cellar until the developer's sketch arrives (announced for 2026-12-21); the sketch replaces the dummy in CR-6.
- D9 Sun: `diameter_deg` = 8 × `k_default_sun_diameter_deg` (0.53°, `src/unbound/world/map_compile_lib.hpp`) = 4.24°, inside the manifest's [0, 10] range; colour blue.
- D10 Planning from `main`'s checkout (developer, 2026-12-20, while away until 2026-12-21): the planner may write this series' plans from a session in `main`'s checkout, into this worktree's `docs/plans/`, reading the branch's code through `git show feature/cave-revamp:...` and basing its probes on the branch head.

Planner decisions (2026-12-20, from the probes; a later plan changes them only through the planner):
- P1 Layer stack (CR-2): deep floor, its coincident twin, floor (spawn layer 2), ceiling, top (overview layer 4). The highway trough is a `void` circle at the outer lip and a `solid` circle at the inner lip on `base_layer` 1, so both lips are exact circles flush with the floors. Plaza P = 10 m, outer floor 11.5 m, deep floor = floor - 3 m, bowl 8 m deep under the 48 m crater; the floor step lies in the middle of the trough (102.37 m).
- P2 Hole cliffs (CR-2): one `solid` `layer_gap` polygon on `base_layer` 2 per hole: the hole's outer quarter arc (radius 28 m) and a far arc at 90 m from the hole centre.
- P2' (CR-11, reshaped by CR-16; probes `cave-revamp-9` and `-10`): no cliff regions. Behind each hole the floor rises as a terrain wedge to the ceiling. Its top line follows the hole's circle (the floor meets the ceiling outward of it) for 45 degrees around the hole each way from its outward direction, then curves out with a matched slope to the rim. The run is 8 m with a (1 - d/run)^3 profile; the foot lies outside 120 m at every bearing (closest measured 123.69 m), and the spawn zones end at 120 m. Floor and ceiling touch in the bake only over whole authored 2 m cells, so the meeting line is exact to within one authored cell's diagonal (2.83 m).
- P3 Spawn zones (CR-2; outer radius 129 m from CR-11 on, 3 m clear of the wedge's foot): eight convex pieces between 108 m (chord midpoint) and 132 m, 10 degrees clear of each axis; annular sectors break the spawn-fill fan.
- Feedback round 1 (developer, 2026-12-20, `docs/backlog/improve-cave-feedback-round1.md` in `main`'s checkout, quoted in CR-10, CR-11 and CR-13):
  - F1 "The crater on top double in size" means the top's pock marks: radius 8-20 m, depth up to 4 m (the top rim stays; it cannot double inside the 400 m map).
  - F2 The middle hole (ceiling crater) halves to 24 m. The walls keep their foot at 48 m on the plaza; their inner end is a circular arch: a vertical pier at 48 m, then a quarter circle of radius 24 m curving inward to the hole's edge. It is built like the tunnels: a box cut filled back with a quarter ring, since cuts are boxes only.
  - F3 The obsidian-black bowl (the developer chose "a terrain tint piece"; the planner then found that the map format already has `terrain_paints`, `src/unbound/world/terrain_paint.hpp`, so no renderer piece is needed): a circular terrain paint on layer 2 inside the bowl's radius, in the dressing piece. The bowl's doubled depth (16 m) lands in the shape piece.
  - F4 The sun disc is missing because the sky shader draws it only on maps with a sky image. `ubd_cave` gets a generated dark equirect sky (the skatepark's pattern); the sun stays at 50 degrees elevation.
- F6 Developer via the orchestrator, 2026-12-20:
  - Orb: radius 5 m, brilliant white with a black outline (CR-12).
  - ISSUE 26-12-20-06 (openings): no renderer plan; the structure outlines are expected to fix it. CR-13 turns on the houses' outlines (quadrant colours), and the issue reduces to a playtest check after CR-13.
  - CR-7 moves to `main`.
- F7 (developer, 2026-12-20): the branch waits for CR-6; it does not merge into `main` with the dummy house, even if the sketch is late.
- F8 (developer, 2026-12-20): the planner probes, writes and marks CR-14 ready on its own once a tree with `main` merged in exists; it follows `main`'s rule that the minimap shows the viewer's level, starting at the spawn level.
- F9 House sketch (developer, 2026-12-21; photo of a squared notebook page, 1 m per square, ground plan "G" and upper plan "U"): the house is 14 m along the wall and 10 m deep (interior; walls outside), back on the wall; doors are 2 m gaps; a 3 m deep balcony in front of the upper floor on two pillars, with a 1 m parapet; the 40-degree gable stays; the house across the wall is the sketch's mirror image, so the cellar hallway runs straight under the wall from one down ramp to the other. The up stair: a straight ramp plus a 2 x 2 m platform at its head if a heavy can climb it (probe `cave-revamp-12`), and then the two upper left rooms widen by 2 m (the sketch's L-shaped landing goes).
- F10 Minimap (developer, 2026-12-21, screenshots in `screenshots/screenshot_20261221_0955*.png`): "the minimap shows a big black box on all floors" and "it shows the stones etc. on the top floor". Causes: a bend's overview footprint is its bounding rectangle, so the full highway ring draws as a filled obsidian square of about 108 m half-size; and the overview structures are one list for every level. CR-15.
- F11 Hole wedges (developer, 2026-12-21): "the sides are not a smooth continuation but are less wide => fix it as a smooth continuation, if the wedge becomes broader overall, no issue; also minor: the slope may be a bit less steep at the bottom". The wedge's top line follows each hole's outer quarter (45 degrees either side of the hole's outward direction, about the hole's centre) and then curves C1 out to the rim; the spawn zones end at 120 m instead of 129 m (developer's choice over a shorter arc or cutting the zones near the holes). CR-16.
- F12 Branch-end decisions (developer, 2026-12-21): close ISSUE 26-12-20-06 entirely (no low issue for windows); close ISSUE 26-12-21-09 ("good enough"; the orb's light is a later graphics feature, out of the branch); the art critic's taste calls (arches fading before the rim, rocks as pills, flat bowl) are accepted and nothing is filed. CR-8 carries the closures.
- F13 Stairwell rails (developer playtest, 2026-12-21, relayed by the orchestrator; walls confirmed with the planner): "the inner wall around the up-ramp towards the central hallway (2 walls) should be made in parapet height". These are the upper floor's a 7 wall (b 2-8.2) and the b 8.1 end wall (a 7.1-8.9), each at `parapet_height_m` (1 m); the a 9 wall toward the right-hand rooms stays full height. CR-17.
- F5 Pair for the cave map pieces (developer via the orchestrator, 2026-12-20): `Pair: normal`, never art-ultra; the art critic still judges them after the reviewer.
- P4 Keep-outs for later pieces: CR-3's walls and CR-5's houses lie within 10 degrees of the axes at r >= 52 m; CR-4's orb lies within 40 m of the origin. CR-2's map test samples columns outside these, so the later pieces need not rewrite it (except its one trough check, which CR-3 replaces).

## Measured facts

Derived from the draft's numbers (no probe yet; CR-2 and CR-3 carry their own probes before they are ready):

- Highway lips (D6), ride radius 6 m, ride bottom 0.5 m below P:
  - inner lip at rise 0.5 m: half-angle acos(5.5 / 6) = 23.56°, 2.40 m inward of the bottom;
  - outer lip at rise 2.0 m: half-angle acos(4 / 6) = 48.19°, 4.47 m outward of the bottom;
  - trough 6.87 m wide, axis at P + 5.5 m, so the full-circle wall tunnel's top is at P + 11.5 m.
  - Centreline 101.33 m, so the inner lip is at 98.93 m and the outer lip at 105.80 m from the centre.
- Coloured holes today: radius 28 m at 112 m from the centre (`gen_cave.py` `SIDE_EXITS`), so they span 84 m to 140 m along their bisector and the highway passes under each of them.
  A hole's outer quarter arc reaches 140 m, 12 m inside today's open-cavern edge (152 m).
- Outer tunnel (D2): one heavy fits with 0.4 m to spare (its capsule reaches 1.1 m from the tunnel axis when centred); two side by side do not (each would reach 1.506 m > 1.5 m).
  CR-3's probe confirms this through `runScripted`.
- `probes/cave-revamp-1/` and `probes/cave-revamp-2/` (BASE `ba81b096e`; sanity: the fixture's layer 0 at the origin reads its authored 1333.0 mm): the five-layer cave bakes (13.96 MB); both lips hold at 10 angles (10000 mm inside the inner lip, 11500 mm past the outer lip, open slot between); every hole's cliff is solid from below the floor to the top at 28.1 m from its centre and open at 27.9 m; spawn surface 11500 mm; ceiling minus floor at least 31.7 m at r = 48 m, 23.6 m at 101.3 m, 17.2 m at 125 m, 11.9 m at 145 m, 9.9 m at 152 m (CR-3 and CR-5 size their walls, tunnels and houses against these); the ceiling's highest point is 41.7 m, the top lies at 48.7-50.5 m inside 158 m.
- Dependents: `rdeps(//..., //maps:ubd_cave)` = 70 targets, 46 of them tests (most through `//maps:all`); 11 tests name it directly: `world:cave_map_test`, `world:jet_clearance_test`, `world:map_flag_modes_test`, `world:refined_layered_maps_test`, `world:region_test`, `physics:cave_sim_test`, `physics:refined_terrain_smoke_test`, `render:cutaway_test`, `render:terrain_shipped_faces_test`, `net:net_session_test`, `session:client_session_test`.
  `//src/unbound/testing:map_fixtures` has 242 dependents, so no piece edits it except the cleanup.

## Branch rules

- Merges from `main`: allowed whenever the orchestrator likes (the series touches map sources and tests only).
- Kernel hash and snapshot format: must not change.
- Issue IDs: taken as on `main` (`ls docs/issues` on the branch at filing time). New playtest steps go into "Held playtest steps", area `MAP`, numbered at the branch end.
- Smoke: deferred (`.smoke-deferred` on the branch) until "Branch end".

## Pieces

- CR-0 `PLAN-cave-revamp-setup.md`: the orchestrator makes the branch and worktree and moves this runway and CR-1 onto it. No coder. State: done.
- CR-1 `PLAN-cave-revamp-fixture.md` (merged), Pair low: freeze today's cave as the internal `ubdev_cave_fixture` and retarget the geometry-pinning tests. Depends on CR-0. State: merged.
- CR-2 `PLAN-cave-revamp-shell.md`, Pair normal: the new generator for `ubd_cave` (frozen `Layout`, `--check`, the `ubd_stalactite` pattern): five layers (deep floor, its twin, floor, ceiling, top), the plaza, bowl, outer floor and highway trough, the crater shaft, four coloured holes on the bisectors with a cliff region under each, eight convex spawn zones, the D9 sun, and a map test of the layout's relations.
  It rewords P-MAP-38 and P-MAP-43's `ubd_cave` line (held). ISSUE 26-11-30-15 stays open; its link moves into the new generator.
  Depends on CR-1. State: merged.
- CR-3 `PLAN-cave-revamp-walls.md`, Pair normal: the four divider walls (boxes with square box cuts lined by closed arc rings for the two circular tunnels), the ring highway (concave bends, D6 section), the outer tunnels at the highest clear spot near the edge.
  Depends on CR-2. State: merged (probes `cave-revamp-3`, `cave-revamp-4`: tunnels exact circles, heavy/medium/light ski through the 1.5 m tunnel, the highway crossing a wall keeps 91-94 % of its speed). Note for every later plan: `solidIntervals` reads terrain and regions only; structure checks use `structureContainsPoint`.
- CR-4 `PLAN-cave-revamp-orb.md`, Pair low: the floating orb (a 3 m sphere at 26 m, `ubd_drop`'s pattern) over the bowl, the team-0 flag stand on its apex, `"modes": ["one_flag"]`, `configs/ftdm.server.cfg` `map_path = ubd_cave`.
  Depends on CR-2. State: merged. Runs after CR-2 and before or after CR-3 (both touch `gen_cave.py`; never in parallel).
- CR-5 `PLAN-cave-revamp-houses.md`, Pair normal: the dummy house (D8) placed on both sides of each wall (D7), cellars and the passage under each wall.
  Depends on CR-3. State: merged (probe `cave-revamp-5`: 10 x 8 m house at u 124 m, two 3 m storeys, 40-degree gable roof (ridge 20.86 m, ceiling 28.2+ m), floor hatches, cellar 9.0-11.5 m as a `z_span` void, a 3 x 2.5 m passage cut under the wall; a heavy and a light walk in the door, drop through the hatch and ski the passage to the other cellar). Runs after CR-3, never in parallel with CR-4.
  For CR-6: keep the house's place (u 119-129 m, v 2-10 m), the cellar region and the passage cut; only the house's shape changes.
- CR-6 `PLAN-cave-revamp-house-sketch.md`, Pair art-ultra: the house from the developer's sketch replaces the dummy.
  Depends on CR-5 and the sketch. State: planned.
- CR-7: taken off this branch (developer, 2026-12-20). It is planned on `main` as the draft `docs/plans/PLAN-cave-minimal-fixtures.md` in `main`'s checkout (Status: draft, refined after this branch merges), so `ubdev_cave_fixture` stays at the branch end.
- CR-12 `PLAN-cave-revamp-orb-look.md`, Pair normal: the orb becomes radius 5 m, brilliant white (`fill_color` 1, `grid_color` 0.93) with a black outline (developer, 2026-12-20). The centre drops to 24 m so the apex and stand stay at 29 m (CR-4's reach). State: ready. Touches `gen_cave.py`, so not in parallel with CR-10, CR-11, CR-13 or CR-14; independent of CR-10's numbers. Run before CR-8.
- CR-9 `PLAN-cave-revamp-refill.md`, Pair normal: the renderer draws a solid layer_gap refill listed after a shaft on the same base (ISSUE 26-12-20-04: the plaza inside the highway showed the deep floor). `layer_clip` gains `refill` clips and an order-dependent `drawnAt`; only `ubd_cave`'s mesh changes. State: merged. Render files only, so it may run in parallel with CR-4 and CR-5; merge it before their art review.
- CR-10 `PLAN-cave-revamp-feedback-shape.md`, Pair normal: feedback round 1's shape (F1, F2, F4): middle hole 24 m, arched wall ends (box cut + five quarter-ring sectors), bowl 16 m deep, pock marks doubled, circular play bounds, a generated dark sky image so the sun disc draws. State: merged (probe `cave-revamp-6`). Touches `gen_cave.py`.
- CR-11 `PLAN-cave-revamp-hole-wedges.md`, Pair normal: feedback "the lower wall segments that come in to the colored holes shall naturally fade back into the wall (gradually, not in a right angle; ... a slight slope that gets ever more near the ground ... a wedge shape)". Planner's design: the four cliff regions go; the floor layer rises to the ceiling around each hole's outer side with a leaning, foot-flattening profile (floor = base + (ceiling - base) (1 - x)^2 over a ~6 m run), its plan outline following the hole's outer arc and curving outward on the flanks into the cave rim, so no right-angled ends remain. State: ready (P2'; probes `cave-revamp-9` and `-10`; spawn zones to 129 m). After CR-10; not in parallel with CR-12, CR-13 or CR-14.
- CR-13 `PLAN-cave-revamp-dressing.md`, Pair normal: houses' outline colour = their quadrant's; the highway bend obsidian black with a white outline; the bowl painted obsidian (`terrain_paints`, layer 2, a circle of `crater_radius_m`); three glowing crystal clusters per quadrant on the ceiling in the quadrant colour (`features` with look crystal, capsule blocks hanging from the ceiling; one light each, 12 of 128); a dozen seeded rocks per quadrant between the bowl and the highway's inner lip (features with look rock, absolute z on the floor, 10 degrees off the walls), mirrored like the pock marks. State: ready (probe `cave-revamp-8`: 538 structures, 12 lights, crystal tips 1.1-1.6 m in the rock and 24+ m above the floor, rocks sunk at least 0.64 m and at most 3.3 m high, all 43 `ubd_cave` dependents pass apart from CR-10's known three). After CR-10 (its crystals need the 24 m middle hole). The art critic judges ISSUE 26-12-20-06's two scenes on it; if the openings read, CR-8 closes the issue (file plus the `\todo` in `render/structure_renderer.hpp`).
- Order of the `gen_cave.py` pieces (planner, 2026-12-20): CR-10, then CR-13, then CR-11; CR-12 anywhere between them, one at a time. CR-11's code is copied from probe `cave-revamp-10`, which ran on CR-10's and CR-13's patches, so this order gives its coder the tree it was measured on.
- CR-14 `PLAN-cave-revamp-main-sync.md`, Pair normal: `main`'s minimap levels on the new cave (see "CR-14 notes"): drop `overview_layer`, retarget `main`'s old-cave level tests to `ubdev_cave_fixture`, add the new cave's level tests. State: ready (probe `cave-revamp-11`, BASE f2cc76a08 with `main` 5b314b83a applied: levels [2, 4], default level 0, loaded `overview_layer` 2 (bakeMap fills the folded spawn layer, so the old note's `std::nullopt` pin is wrong), 52 of 52 map tests green; the orchestrator starts the merge in the coder's worktree). Runs after CR-11, CR-12 and CR-13. Touches `gen_cave.py` (one line), so not in parallel with CR-10, CR-11 or CR-13.
- CR-15 `PLAN-cave-revamp-minimap-structures.md`, Pair normal: per-level minimap structure lists and bends drawn as ring segments (F10). Code in `src/unbound/overview` (a new leaf), `src/unbound/shell` and `src/unbound/app`; no map file, so it may run in parallel with any `gen_cave.py` piece. `main` needs it too; it reaches `main` with the branch merge. Probe `cave-revamp-14`.
- CR-16 `PLAN-cave-revamp-wedge-sides.md`, Pair normal: the hole wedges continue the hole's circle (F11), run 8 m with a cubic foot, spawn zones to 120 m. Touches `gen_cave.py`, so not in parallel with CR-6; CR-16 goes first (CR-6 waits on probe `cave-revamp-12-r2`). State: ready (probe `cave-revamp-13`: smallest foot 123.69 m at 10.4 degrees off the bisector; the line equals the hole's circle to 8.54 degrees, then a C1 Hermite to 184 m at 30 degrees; 145 m clearance >= 10 m from 18 degrees off). Replaces P2' and P3's 129 m.
- CR-15 state: ready (probe `cave-revamp-14`).
- CR-6 state (planner, 2026-12-21): ready, `PLAN-cave-revamp-house-sketch.md`, Pair normal (F5 overrides the older art-ultra note above). The house is 14 x 10 m at u 117-131 m (the sketch moves it off CR-5's u 119-129 m place). It has a straight up ramp (26.6 degrees) with a 2 x 2 m platform, and the two outer upper rooms are widened. The down ramp (24.4 degrees) ends on a 1 m landing block; without it every suit stuck climbing out (round 1). The cellar is one straight hallway per wall through a passage at u 125 m. Probes `cave-revamp-12` and `-12-r2`: 72 of 72 routes for every suit and house. Runs after CR-16. Round 2's artifacts are in `probes/cave-revamp-12-r2/`.
- CR-8 `PLAN-cave-revamp-cleanup.md`, Pair low: ready (planner, 2026-12-21, from the leftovers as of 9792ab839; CR-6's leftovers are not in it). Always last, after CR-6. Known so far: the `gen_cave.py` comments in `src/unbound/testing/map_fixtures.hpp` (lines 369 and 407) name the frozen fixture's shapes and must say `gen_cave_fixture.py` (kept out of CR-1 because of the header's 242 dependents).
- CR-17 `PLAN-cave-revamp-stair-rails.md`, Pair normal (F5): the stairwell's two corridor-side upper walls become 1 m railings (F13): a new `Layout.upper_rails` built up to `parapet_height_m`. State: ready (planner, 2026-12-21, from head 6bf74f88c). No probe: material is only removed and footprints are kept. Added after CR-8 at the developer's playtest; it runs before the branch-end steps.

## Branch state (orchestrator)

- Forked from `main` at d60f06d7d; `main` last merged in at 5b314b83a (CR-14's merge).
- Branch head after the last merge: 09a157c5a (CR-17); unit gate green there: 1103 tests.
- Open issue files the branch filed: low-26-12-20-05 (wall shadow staircase on the plaza, shadow map; pre-existing, shown by the drawn plaza); low-26-12-21-01 (structure outlines break along coplanar seams); low-26-12-21-02 (crystals blow out, no facets); nit-26-12-21-03 (middle hole's rim outline changes colour with the viewer's quadrant); low-26-12-21-08 (sawtooth where the wedges meet the ceiling); low-26-12-21-13 (layer clip: a shaft listed after a lower refill would cut that floor).

## In flight (orchestrator)

Empty.

## Resume here (orchestrator)

Every piece (CR-0 to CR-17, cleanup CR-8 included) is merged; the developer playtested the branch on 2026-12-21 and confirmed every held step except the houses one, which CR-17 answered. Left: the branch-end steps (merge `main`, reconcile held steps, delete `.smoke-deferred`, cloud gate, merge into `main` on the developer's word). The leftovers below from CR-6 on were not in CR-8: the route-B smoke one is done; the rest are nits. CR-6's shot script: `generated/sv/cave-houses/shots.sh` in `main`'s checkout. CR-11's: `generated/sv/cave-wedges/shots.sh`; CR-12's: `generated/sv/cave-orb/shots.sh`. CR-13's shot scripts: `generated/sv/cave-dressing/{shots,extra}.sh` in `main`'s checkout. Cave shot scripts for critics: `generated/sv/cave-feedback-shape/{shots,extra}.sh` in `main`'s checkout; extra.sh's cameras are checked against the 16 m bowl (shots.sh's hole_up, sky_hole and arch_side_a/b sit in or on the terrain). The scene viewer cannot show the top's pock marks (the roof is cut away above the highest terrain) nor the bounds grid (drawn only within 50 m of the followed agent).

## Leftovers for the cleanup plan (orchestrator)

- CR-16: the plan's test contract put the wedge's outside sample 1.5 m out, inside one authored 2 m cell's diagonal; the test uses 3 m (map_compile_lib's refine contract). The Contract does not promise the outer floor flat to 123 m (tested from the plan); `TheWedgeFootStaysOutsideTheSpawnZonesAtEveryBearing` at 122 m rests on the measured 123.69 m foot. Nits: the Wedges bullet keeps CR-11's "no slit" clause; `gen_cave.py:48` and `:339` run past 105 characters. Critic: the left flank's bend shows a hard silhouette with a small aliased stair in `hole_view`; grid lines kink where the rising floor starts (competitive mode); the bluish light patch under the green hole has hard sides (pre-existing lighting). Shots: `generated/sv/cave-wedge-sides/shots.sh`.

- CR-15: the plan's acceptance "no `.at(0)` entry contains the origin" was wrong (axis walls and the plaza box cover it); the test pins "no corner-bend entry covers the origin". The plan missed the scene viewer's list (fixed in its round 1, read by the orchestrator, not re-reviewed). Critic taste: the ring is the heaviest minimap element (about 5 px black at 720p); rock marks near the noise floor at 720p; blocky terrain relief on the minimap (pre-existing); the bowl reads as a dark smudge. Review nits: `CaveHighwayRingIsThirtySixSegmentsWithinItsRadii` pins exactly one full ring; the frame-assembly smoke checks pointer identity on structure-free fixture lists. The 2D bird's-eye (`renderer2d_impl.cpp`) still draws a bend's bounding quad: ISSUE 26-12-21-12.

- CR-14: runway P1's "top (overview layer 4)" is stale (no `overview_layer` any more). Review nits: the comment above `forEachGridColumn` in `ubd_cave_map_test.cc` says it yields feet heights (it yields columns); the levels {2, 4} and closed layer 0 the tests pin sit in `gen_cave.py`'s doctrine paragraph, not in its Contract section; the 1 mm mirror tolerance is a plan literal. The minimap change was not photographed (the scene viewer has no minimap scene); P-MAP-43 above covers it.

- CR-12 review nits: `EachHouseIsOutlinedInItsQuadrantsColour` skips every sphere, not only the orb; the test helper `standZ()` duplicates the inline stand lookup of `TheOrbIsOneFloatingRun...`. The held CR-4 step's "a grey stand ... on the top of the sphere" becomes "on the white sphere".

- CR-11 departs from its plan: `wedge_tuck_m` is 0 (plan 2 m) and a solid `wedge_seal` crescent per hole closes the slit under the hole's outer arc (critic's blocker: the floor cells inside the hole's circle stuck into the shaft as a sawtooth), so `ubd_cave.json` keeps 15 regions; P2' above and the plan's measured meet radii describe the tucked form. Review nits: `wedge_seal` divides by `int(wedge_seal_deg)` with no precondition; the stale `// --- crater, holes, cliffs ---` marker in `ubd_cave_map_test.cc`; the wedge test skips the never-falls check on the meeting sample; the test literals 80 degrees and the 1.5 m foot are tuning margins.

- CR-13: fix rounds widened the highway lining and the wall's tunnel cut by `highway_lining_clear_m` after the art critic saw z-fighting; the test constant `k_highway_lining_clear` (20 mm) mirrors the Layout field. Unconfirmed critic notes (low confidence): the highway's white lip looks dotted near the tunnel mouths; a jagged unpainted band may sit at the bowl's rim (`s r3/bowl_rim_low 52000 -10000 11500 30000 -5000 8000` in `generated/sv/cave-dressing/extra.sh`).

- CR-10 review nits: `ubd_cave_map_test.cc` pins the arch constants (u_end 24.1 m, rho 23.9 m, wall top 45 m), the 200 m bounds and the 52 m pock keep-out as literals (Layout defaults, plan numbers); `MiddleHoleIsOpen...` checks only that the last interval ends at the floor, not that the column is one interval; `arch()` picks its first sector by sweep (`45.0 if s1 <= 135.0 else 180.0 - s0`), equivalent with the current `arch_split_deg`.
- Art critic CR-10, unconfirmed (low confidence): the east wall's tunnel opening reads with a pointed, stepped top from the plaza overview (possibly the highway pipe covering part of it); a small jagged notch at a far wall's arch foot (probably the highway lining). A close 720p frame would settle both.

- `src/unbound/testing/map_fixtures.hpp` lines 369 and 407: "gen_cave.py's actual ... shape" must name `maps/ubdev_cave_fixture_source/gen_cave_fixture.py` (deferred from CR-1, 242 dependents).
- `src/unbound/physics/cave_sim_test.cc` header: "these are the shipped map's own confirmation" now describes the internal fixture (CR-1 review nit).
- `src/unbound/world/map_flag_modes_test.cc:300` `ShippedMapsDeclareTheirModes` now includes the internal fixture; rename or split (CR-1 review nit).
- `maps/ubd_cave_source/gen_cave.py` docstring Contract, first bullet: "a 2 `half_extent_m` square" should read a square 2 x `half_extent_m` on a side (CR-2 review nit).
- `gen_cave.py` `build(lay)` returns `(outputs, failure)`, not the plan's `dict[str, bytes]`; `Layout` has no docstring and some fields (`bulge_outer_m`, `pock_edge_margin_m`, `hole_grid_alpha`) no comment (CR-2 review nits).
- `src/unbound/world/ubd_cave_map_test.cc` helpers `caveMap`, `rad`, `layerAt`, `column`, `hi`, `lo`, `expectFloorBand`, `inCraterOrHole`, `vertexAverage` carry no comment (CR-2 review nit).

- `world/ubd_cave_map_test.cc`: the outer-tunnel `EXPECT_NEAR(k_outer_tunnel_axis_z - k_outer_tunnel_r, k_outer, 1e-9)` only compares constants; `expectTunnel`'s outside probe is 20 mm looser than the plan at d = 0 (CR-3 review nits).
- `gen_cave.py` `walls_and_highway()`: `cut_half_y = wall_half_thickness_m + 1.0` hides a non-Layout 1.0 m; `ubd_cave.json` writes three `-0.0` coordinates; Contract "2 `wall_half_thickness_m` thick" wording (CR-3 review nits).
- Plan CR-3's `sweep_start_deg` -23.556344 is a typo for -23.556464 (acos(5.5/6)); the code is right.
- Art critic, pre-existing, not filed: structures render in one flat grey with no shading falloff, so tunnel openings do not read against the wall face (the outer tunnel looks like a porthole off the floor) and the highway's curve reads as placeholder in the cinematic mode.
- Plan CR-4's acceptance line "exactly one structure" and its `flagModeRefusal` argument order are stale (code right; CR-4 review nits).
- Art critic CR-4, taste for the developer: seen from the four axes the orb sits in front of a far wall's edge in the same grey and reads as a ball on a stick; 3 m is small for the map's only objective; the flat 3 m stand disc on a 3 m-radius dome may read as floating (its rim about 0.4 m above the sphere).
- CR-9 review nits: the plan's test contract wanted no layer-0 cover at r 9.5 m (synthetic) and I - 0.5 m (ubd_cave), more than terrain_mesh.hpp promises in cells a clip loop crosses (layer 0 is drawn 3 m under the plaza there, invisible); `refill_render_test.cc` pins I and R as literals; `drawnAt` walks all clips of a layer across gaps, so a shaft on base L after a refill on base L-1 would cut a floor (no shipped map does this).
- Cave shot set for later critics (world frame, mm): plaza overview at 35000,-80000,24000 to 80000,-35000,10000; inner lip at 76200,-44000,13000 to 90100,-52000,9000; suit on the plaza with `--spawn-xy 80000,-20000,10100`; bowl edge at 0,-30000,13000 to 40000,-60000,9000. Cameras on an axis sit inside a wall, and `--spawn-xy 0,-120000,300` puts the ego inside the south wall.
- CR-5: the plan's Design text for the cellar region (top 11.5 m, back edge at v 2 m) and the passage cut (half (1.5, 3, 1.25) m) is stale; the code has top 11.6 m, back edge 0.1 m inside the wall, passage 0.1 m wider each side and down to 8.9 m (`hidden_overlap_m`), so no face lies on a terrain plane or a wall-box face. Review nits: tests pin plan numbers (house centre 124 m, cellar 9 m, slab tops, 40 degrees, 18 m eaves); `walls_and_highway` docstring has a ~130-character line; small comment mismatches in `ubd_cave_map_test.cc` ("front 10 m from the axis") and `ubd_cave_walls_sim_test.cc` (hatch offset written inline).

- CR-6: the plan's Code block still gives the pillar capsules `"tilt_deg": 0.0, "tilt_toward_deg": 0.0`; the code omits them (the editor roundtrip drops zero tilt).
- CR-6: the route-B smoke in `ubd_cave_walls_sim_test.cc` builds a fresh `WorldState` each tick instead of carrying one through `stepWorld`; the tunnel smoke carries it.
- CR-6 art critic, taste: the upper windows' sills sit exactly at the parapet top, so from the plaza the windows look like they rest on the rail; the cellar hallway is terrain-sided under the wall and structure-sided in the channels.
- CR-6 art critic, pre-existing: some house outlines draw white beside yellow neighbours (inner-edge vs silhouette outlines?), in `generated/sv/cave-houses/h2/{scale,mirror}`.

- CR-8 review nits: two new `gen_cave.py` lines exceed 105 characters (the Walls bullet, the `Layout` docstring); `EachHouseIsOutlinedInItsQuadrantsColour` picks the orb by exact `== 0.0` centre equality.

- CR-17 review nits: gen_cave.py line 107 left unreflowed (71 characters among ~100); a `#` comment inside the `Layout` field block (plan-dictated). Critic, taste: the rail has no cap and may read as a wall stub in cinematic mode.

## Held playtest steps (orchestrator)

- New, area MAP (CR-16): `./play --host`, `/force map ubd_cave`, `bots 0`, 3D, 1280x720. Ski the outer floor past the yellow hole at about 125 m from the centre. Correct: the rock behind the hole rises as one smooth wedge whose top edge continues the hole's round outline on both sides, with no step or notch, before it bends away into the cave's outer rim; its foot runs out softly into the floor; no spawn point lies on the slope. Wrong: a narrow tongue inside the hole's flanks, a notch or step where the wedge meets the hole, a spawn on the slope.

- New, area HUD (CR-15): `./play --host`, `/force map ubd_cave`, `bots 0`, at 1280x720 and 1920x1080. Correct: on the cave floor the minimap shows the highway as a dark ring through the four walls, around a small dark bowl at the centre; rocks, houses and crystals show as small marks; jetting up through the middle hole, after the switch to the crater top the minimap shows the top's relief and the five holes with no rock, house or crystal mark and no ring. `/force map ubd_skatepark`: each floor shows its own structures. Wrong: a dark square in the middle of the minimap on either level, or the floor's marks over the top view.

- P-MAP-43's `/force map ubd_cave` sub-bullet becomes (CR-14; supersedes the CR-2 rewording below):
  - `/force map ubd_cave`, `bots 0`: Correct: map select, the spawn screen and the minimap on spawning all show the cave floor (the bowl, the plaza ring, the highway ring and the four walls); jetting straight up through the middle hole, the minimap switches once to the crater top (a disc inside its rim, five dark holes) about 3.5 m below the top lip, while still inside the hole; dropping back in, it switches back about 4.5 m below the lip, long before landing; hovering at that height gives one view or a single switch. Wrong: the top view while standing on the floor or the plaza, a switch at the ceiling inside the cave, flicker every frame.

- New, area MAP (CR-11), setup: `./play --host`, `/force map ubd_cave`, 3D, 1280x720, light. Ski from the plaza toward each coloured hole and up the slope behind it at speed. Correct: the floor bends smoothly up into the roof, you slide up and back without a jolt, nothing catches you at the foot. Wrong: a jolt or a step at the foot, a seam you snag on, or a gap under the roof you can fly into.

- New, area MAP (CR-13), setup: `./play --host`, `/force map ubd_cave`, 3D, 1280x720. Ski the highway through each wall's tunnel and look up at the tunnel's top as you pass: Correct: a steady dark surface with a clean white lip. Wrong: flicker between the black bend and the grey lining, or a dotted lip at the tunnel mouth.

- New, area MAP (CR-10), setup for all: `./play --host`, `/force map ubd_cave`, 3D, 1280x720. Rewrite the held P-MAP-38 wording that names the crater at 48 m, if any.
  - Fly onto the top and look over it: Correct: the pock marks are wide (8-20 m) and up to 4 m deep, none opens into the cave below. Wrong: small dents of about 4-10 m, or a pock with a hole into the cave.
  - Fly toward the map's corner on the top: Correct: the out-of-bounds grid is a circle around the map. Wrong: a square grid.
  - Move slowly along an arch from the plaza to the ceiling and watch where the arch meets the ceiling near the middle hole's rim: Correct: a steady surface. Wrong: flicker (z-fighting) along the contact line.

- P-MAP-38: "along the cave's long dividers and shafts" becomes "along the cave's hole wedges, the trough lips and the shafts" (CR-2).
- P-MAP-43, the `/force map ubd_cave` sub-bullet: "the minimap shows the roof as a light field with five dark shaft holes" becomes "the minimap shows the crater top: a disc inside its rim ring with five dark shaft holes" (CR-2).
- P-REN-69, P-REN-139 (c) and P-MAP-37 stay valid for the new shell as written.
- New, area MAP (CR-3), setup for all: `./play --host`, `/force map ubd_cave`, 3D, 1280x720, heavy then light.
  - Ski the highway one full lap at speed. Correct: one smooth trough through all four walls, each wall tunnel a round hole, no jolt at a tunnel mouth. Wrong: a jolt, a lip or a seam at a tunnel mouth, or a square corner in a tunnel.
  - Walk through each outer tunnel as a heavy. Correct: it passes upright at a walk. Wrong: the heavy sticks, crouches or is pushed back.

- New, area MOD (CR-4; unphotographed: the scene viewer draws no stand on real maps, ISSUE 26-12-15-27): set `server = ftdm` in `configs/active.cfg`, `./play --host`, `/force bot spawn 2 3`, ready up, 1280x720, heavy. Correct: a grey stand and the MERC flag sit on the top of the sphere floating over the crater; jetting up from the plaza on one tank, the heavy lands on the top and takes the flag on touch; carrying it, a kill costs the enemy 2 lives. Wrong: no flag on the map, flag or stand floating apart from the sphere or sunk into it, or the top out of a heavy's reach from the plaza on one tank.
- New, area MAP (houses): `./play --host`, `/force map ubd_cave`, `bots 0`, 3D, 1280x720, heavy. Walk in through a house's front door, climb the straight ramp to the upper floor and turn into the corridor. Correct: the stairwell's two corridor-side edges are 1 m rails (hip-high on the suit) you see and jet across; the wall toward the rooms stays full height. Wrong: a rail you snag on while walking the corridor, or one that reads chest-high.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches".
The orchestrator merges into `main` only on the developer's word.
No tag, no recordings to re-capture (replays name the map by stem; `replays/outdated/` already holds the old cave's).

## Open decisions for the developer

None. Resolved 2026-12-21 (F12): arches, rocks, bowl and crystal taste calls are kept as they are; ISSUE 26-12-20-06 is closed entirely; ISSUE 26-12-21-09 (grey orb) is closed (a later graphics feature); the sketch arrived (F9).

## CR-14 notes (planner)

ISSUE 26-12-11-46 (minimap roof or floor) is closed on `main` (a36713a02, PLAN-minimap-follows-level). The minimap shows the viewer's level (`world/overview_level.hpp`) and the default is the spawn level; `main`'s old cave dropped `overview_layer`. CR-2's `overview_layer` 4 is revisited when `main` is merged into the branch. The consequences for this branch are planned as CR-14 once that merge exists; the planner's prober may not merge, so the measurement waits for it:
  - Merging `main` conflicts in `maps/ubd_cave_source/gen_cave.py` and `ubd_cave.json` only (`git merge-tree`, 2026-12-20): take the branch side of both.
  - The new cave then drops `"overview_layer": 4` (generator `main()` and module docstring), so the default is the floor (spawn layer 2); `ubd_cave_map_test`'s `overview_layer` pin becomes `std::nullopt`.
  - From the generator (not yet measured): layer 1 is layer 0's twin with identical samples, so layer 0 is closed (`isClosedGroundLayer`) and folds into layer 2; the levels are [2, 4], level 0 the floor, level 1 the top.
  - `main`'s tests written for the old three-layer cave go red on the merged branch: `world:overview_level_test` `OverviewLevelCave.*` (feet on layer 0 as the floor, layer 2 as the top, the shaft boundary between layers 0 and 2) and `shell:frame_assembly_test` `MinimapLevelTest.ClimbingTheCaveShaftSwitchesToTheTopOnceAboveTheBoundary` (climbs from z 0 to layer 2 + 2 m at the origin). `world:overview_surface_test`'s shipped-map loop includes `ubd_cave` and must be rerun. CR-14 moves those old-cave tests to `ubdev_cave_fixture` (the frozen old cave, CR-1's pattern; it still names `overview_layer` 2, which CR-14 drops to match `main`'s old cave) and adds the new cave's own level tests (floor feet level 0, top feet level 1, one switch climbing the middle hole), from a probe on the merged tree.
  - Orchestrator: merge `main` into the branch together with CR-14 (or into CR-14's coder worktree), not alone, since the merge alone leaves the branch red. Tell the planner when a merged tree exists to probe.
