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
- P3 Spawn zones (CR-2): eight convex pieces between 108 m (chord midpoint) and 132 m, 10 degrees clear of each axis; annular sectors break the spawn-fill fan.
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
- CR-7 `PLAN-cave-revamp-minimal-fixtures.md`: minimal geometry test maps take over the tests CR-1 moved to `ubdev_cave_fixture`; the full-size fixture is deleted where nothing needs it any more (D3).
  Depends on CR-1. State: follow-up, not planned.
- CR-9 `PLAN-cave-revamp-refill.md`, Pair normal: the renderer draws a solid layer_gap refill listed after a shaft on the same base (ISSUE 26-12-20-04: the plaza inside the highway showed the deep floor). `layer_clip` gains `refill` clips and an order-dependent `drawnAt`; only `ubd_cave`'s mesh changes. State: merged. Render files only, so it may run in parallel with CR-4 and CR-5; merge it before their art review.
- CR-8 `PLAN-cave-revamp-cleanup.md`: always last, written at the branch end. Known so far: the `gen_cave.py` comments in `src/unbound/testing/map_fixtures.hpp` (lines 369 and 407) name the frozen fixture's shapes and must say `gen_cave_fixture.py` (kept out of CR-1 because of the header's 242 dependents).

## Branch state (orchestrator)

- Forked from `main` at d60f06d7d; `main` never merged in.
- Branch head after the last merge: d0e0b50f2 (CR-5); unit gate green there: 1100 tests.
- Open issue files the branch filed: high-26-12-20-06 (doors, windows and hatches do not read as openings: flat structure shading; for CR-6 or the structure renderer); low-26-12-20-05 (wall shadow staircase on the plaza, shadow map; pre-existing, shown by the drawn plaza).

## In flight (orchestrator)

Empty.

## Resume here (orchestrator)

CR-0 to CR-5 and CR-9 are merged. Waiting on the developer: the sketch for CR-6 (which also has to close ISSUE 26-12-20-06 or hand it to the renderer) and the orb-size decision. CR-7 is not planned yet; CR-8 is last.

## Leftovers for the cleanup plan (orchestrator)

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

## Held playtest steps (orchestrator)

- P-MAP-38: "along the cave's long dividers and shafts" becomes "along the cave's hole cliffs, the trough lips and the shafts" (CR-2).
- P-MAP-43, the `/force map ubd_cave` sub-bullet: "the minimap shows the roof as a light field with five dark shaft holes" becomes "the minimap shows the crater top: a disc inside its rim ring with five dark shaft holes" (CR-2).
- P-REN-69, P-REN-139 (c) and P-MAP-37 stay valid for the new shell as written.
- New, area MAP (CR-3), setup for all: `./play --host`, `/force map ubd_cave`, 3D, 1280x720, heavy then light.
  - Ski the highway one full lap at speed. Correct: one smooth trough through all four walls, each wall tunnel a round hole, no jolt at a tunnel mouth. Wrong: a jolt, a lip or a seam at a tunnel mouth, or a square corner in a tunnel.
  - Walk through each outer tunnel as a heavy. Correct: it passes upright at a walk. Wrong: the heavy sticks, crouches or is pushed back.

- New, area MOD (CR-4; unphotographed: the scene viewer draws no stand on real maps, ISSUE 26-12-15-27): set `server = ftdm` in `configs/active.cfg`, `./play --host`, `/force bot spawn 2 3`, ready up, 1280x720, heavy. Correct: a grey stand and the MERC flag sit on the top of the sphere floating over the crater; jetting up from the plaza on one tank, the heavy lands on the top and takes the flag on touch; carrying it, a kill costs the enemy 2 lives. Wrong: no flag on the map, flag or stand floating apart from the sphere or sunk into it, or the top out of a heavy's reach from the plaza on one tank.
- New, area MAP (CR-5): `./play --host`, `/force map ubd_cave`, 3D, 1280x720, heavy. Walk into a house by its door, drop through the floor hatch, run through the cellar passage under the wall, jet up through the other house's hatch and walk out of its door. Correct: every opening passable at a walk or a short jet; the cellar enclosed (no sky, no gap to the outside); the house's back flat on the wall; a plain gable roof. Wrong: snagging on a hatch rim or door frame, a gap between house and wall, light into the cellar from outside. CR-6 rewrites the shape wording.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches".
The orchestrator merges into `main` only on the developer's word.
No tag, no recordings to re-capture (replays name the map by stem; `replays/outdated/` already holds the old cave's).

## Open decisions for the developer

- ISSUE 26-12-11-46 (should `ubd_cave`'s minimap show its roof or its floor): the new top is a crater with its own relief, which changes the trade-off. Blocks CR-2's `overview_layer` line only; CR-2 merged with `overview_layer` 4 (the top of the five-layer stack); a "floor" decision changes it to 2.
- Orb size and look (art critic on CR-4, see Leftovers): planner's recommendation is a larger orb (radius 5 m, stand still on its apex at 31 m; the ceiling over the crater leaves room, 31.7 m clearance at r 48 m and the crater is open to the sky) and a stand colour that contrasts with the walls. Needs the developer's word; a small Pair-low plan once decided, run before CR-8.
- ISSUE 26-12-20-06 (doors, windows, hatches and tunnel mouths do not read as openings: structures shade in one flat grey). The fix is structure shading in `src/unbound/render/structure_renderer`, which changes how every map with structures looks, in both presentations, so it needs the developer's taste first. Planner's recommendation: plan it as an art-ultra renderer piece after the sketch house (CR-6) is in, judged on CR-6's openings, instead of patching the dummy house's colours.
- CR-7 (minimal test maps instead of the frozen full-size `ubdev_cave_fixture`): nothing in `ubd_cave` depends on it, and its seven users are tests across `physics`, `world` and `render` (`cave_sim_test`, `cave_map_test` with its in-test twin builder, `refined_terrain_smoke_test`, `refined_layered_maps_test`, `cutaway_test`, `camera_boom_maps_test`, `map_flag_modes_test`). Planner's recommendation: take it off this branch and plan it on `main` after the merge (its own small series: first map each test to an existing small `ubdev_` map or a new minimal one, then delete the fixture). That keeps the branch to CR-6, the orb decision and CR-8. Needs the developer's word.
