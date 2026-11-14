# PLAN-rabbit-hole-v2: Rabbit Hole doubled, sunk skate bowls, painted tunnels, clean hill

Status: ready
Requires: `PLAN-terrain-paint-data` and `PLAN-terrain-paint-render` merged (the manifest key `terrain_paints` and its drawing), and `PLAN-carve-normals` merged. Without that plan's `pinchDepth` case (5), a suit bearing on the pad would be held at each skate pit's rim: the pad's raw height (the lip) lies in the pit's void (`generated/probe/carve-pinch-1/`).
Pair: normal
Backlog source: docs/backlog/improve-rabbit-hole.md, quoted whole:
> * dark patches on central hill shall be gone
> * overall size shall be double of the current
>   - height of outer part may be raised by 50 %, but number of hills shall be roughly the same (so frequency is halfed)
>   - central hill shall become fully longer (double) but only 150% broader, height shall remain as today (so all in all, a flatter structure)
>   - tunnel diameters shall not increase
> * skate park element shall be embedded into the ground, make 4 of them (each hill corner) and do the wall on both north and south side
> * flats around the central hill shall not increase in widths (so the central hill increases and the mountain sides, but the flat area remains roughly the same)
> * colored sphere shall be within the playable area, so they can be used to swing around before hitting the outer bound.
> * utilize the colored regions to have a brown inside and entry of the central tunnel

Developer decisions in the planning session:
- **Dark patches.** These are the stepped dark lines in `screenshots/screenshot_20261110_213902.png`.
- **Skate bowls.** Four, at the hill's diagonal corners, each sunk so that its lips and table are flush with the ground.
- **Tunnels.** They scale with the hill: positions ×2 in x and ×1.5 in y, cross-sections unchanged.
- **Paint.** Every tunnel's floor and ceiling is painted: the W-E tunnel and the cavern brown, each cross tunnel in its trench's hue.

Concept sources: none. Map design has no guidance CSV row.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Rabbit Hole becomes a 600 m arena with the same character:
- a long, flatter central hill over the tunnel system;
- four sunk skate bowls at the hill's corners;
- a floating wall over each of the two pads;
- grapple spheres inside the bounds;
- tunnels whose floors and ceilings carry their colour.

The dark stepped lines on the hill go away. Their cause is measured, not guessed: the hill surface was drawn from layer 0, whose normals take their slope from the tunnel floor beside it.

## Scope

- In: `maps/rabbit_hole_source/gen_rabbit_hole.py` and its outputs (`rabbit_hole.json`, `rabbit_hole_layer0..2.png`); the existing Rabbit Hole tests updated to the new map contract; `tools/scene_viewer/scenes/map_c_rabbit_hole.sh` shots moved to the new geometry; one line in `maps/tools/README.md`.
- Out (non-goals and follow-ups):
  - Any C++ outside tests. In particular, the bake's normal rule for coincident layers is not changed: any map whose layers 0..2 meet beside a tunnel shows the same dark band (the tutorial tunnel is a candidate). That is a follow-up for the developer, not this plan.
  - Changes to the skate square's structure (sections, table, bends), to the wall's size, or to the sphere radius.
  - Server presets (`rabbit`, `ftdm`), scoring and spawn rules.
  - Fixing ISSUE high-26-10-28-00 (bowl exits) or 26-11-10-13 (zero-thickness slab). Their triangles move with the new map but are not addressed.

## Current state

Read at `005009f`.

- `maps/rabbit_hole_source/gen_rabbit_hole.py` (445 lines) generates the map; its module docstring is the map contract.
  - Grid: 401 × 401 samples, 1 m cells; play bounds ±150 m; `Z_STEP_MM = 2`; `LIFT_M = 1`.
  - Hill: `hill_m` semi-axes (50, 25), height 30. The hill + apron ellipse is `e = hypot(x/62, y/36)`, ramp `ss((e-1)/0.4)`.
  - Main tunnel |x| 8..50; cross tunnels at x = ±25 to |y| 25; cavern r 12; shaft r 3.
  - Six trench rectangles; ROOF octagon; pads at y = ±65 holding the halfpipe square (south) and the floating wall (north).
  - Spheres at ±155.6 m on the diagonals, outside the bounds.
  - Layer rule: a non-tunnel sample has all three layers equal to the surface.
  - Guards: layer order, quantisation clamps, slab ≥ 1 m, `roof_border_faults`, `roof_cover_faults`; `--check` compares regenerated output with the files.
- The halfpipe square (`halfpipe_square(cx, cy, z0)`):
  - a 9 × 9 m, 3 m table (two boxes, four corner frustums);
  - four arcs at offset 7.5 m and four 90° bends of bend radius 4.5 m about (±3, ±3);
  - every arc and bend is a U section of radius 3 m about an axis at lip height `z0 + 3` (sweep 180° from −90°, `structure_primitive.hpp` "angles measured from directly below the axis"), wall 0.3 m.

  So both lips and the table top lie at `z0 + 3`. The outer shell reaches 10.8 m from the centre on the sides, and 7.8 m from (±3, ±3) at the bends.
- Tests that pin today's contract:
  - `src/unbound/world/rabbit_hole_map_test.cc` (23 tests: sizes, bounds, region list, apron, spawn strips, flag, slab, coincidence, structure count);
  - `src/unbound/physics/rabbit_hole_map_test.cc` (tunnel walks at fixed coordinates);
  - `src/unbound/render/first_person_eye_rabbit_hole_test.cc` (one fixed pose);
  - `src/unbound/render/region_wall_rabbit_hole_test.cc` (region loops; passed with the new layer rule in probe round 1);
  - generic shipped-map tests that include rabbit_hole: `terrain_clip_test`, `terrain_shipped_faces_test`, `spawn_zone_mesh_test`, `top_surface_test`;
  - `src/unbound/app/rabbit_preset_smoke_test.cc`.
- Issues: ISSUE 26-11-10-08 (faint shapes on the central hill at overview distance, "not located yet") is very likely the same normal fault seen from far away. ISSUE 26-11-09-05 is linked by the generator's `LIFT_M`.
- `maps/tools/README.md` says "`rabbit_hole`'s three terrain layers coincide everywhere outside its tunnels". That sentence becomes false.

## Measured premises (probes)

All at BASE `005009fddc0b0551babd4d92ae17e1210106425a`. The sanity line passed in every round: outside the hill all layers are identical, so the drawn normal equals the central difference, and the measured `far_max_deg` was 0.0002-0.0003 against a limit of 0.05.

Metric: per sample, the angle between the normal of the drawn top surface and the central-difference normal of layer 2's heights. Layer 0 is the drawn surface where layers 0, 1 and 2 coincide; elsewhere layer 2 is.

1. `generated/probe/rabbit-dark-1/`, today's map. In the window |x| ≤ 60, |y| ≤ 30, 290 samples deviate more than 10° (max 146°). They form bands exactly along every tunnel outline and around the shaft. This is the "dark patches" fault.
2. Same probe, with the new layer rule: inside ROOF and off the tunnels, layers 0 and 1 sit at 0.0 m (before the lift) and layer 2 at the surface. Result: 8 samples over 10°, max 13.33°, all on the apron beside the cross trenches. The generator writes (min slab 2.025 m). Of the existing tests, only `TheHillBesideATunnelIsOneRunToLayerTwo` (it pins the old layer rule) and the first-person pose premise fail; all other listed tests pass.
3. `generated/probe/rabbit-dark-2/`: the full v2 geometry as below, except that the ROOF corners were (±64, ±39). The generator refused with `roof_border_faults=8`, because those corners lie at e = 0.986, so the 1.5 m guard band crosses e = 1, where the ramp begins.
4. `generated/probe/rabbit-dark-3/`: round 3 with the ROOF corners at (±60, ±39), plus `"base_layer": 0` on the pit regions (required by the manifest parser, `map_compile_lib.cpp` line 338; the bake's own carves use 0).
   - Generator: exit 0, `min_slab_m=2.443 slab_samples=1699 order_violations=0 quantise_clamps=0 roof_border_faults=0 roof_cover_faults=0`.
   - Every pit: `in_roof=0 min_roof_dist_m=7.103`.
   - Bake: succeeds, 3 layers, 62 structures, no warnings. `.fpsmap` size 39 743 745 bytes.
   - Normals over |x| ≤ 120, |y| ≤ 60 (29 161 samples): 16 samples over 10°, max 13.33°. All 16 are 1 m outside a cross-trench rectangle's side (x = ±46 or ±54) at |y| 32..34.
   - The physics tunnel walks fail at their old coordinates, as expected.

**The generator edits are the generator hunks of `generated/probe/rabbit-dark-3/probe.patch`.** Apply those hunks to `gen_rabbit_hole.py`, then make the additions below. The patch's `probe_layer_normals_test.cc` and BUILD block are not part of this plan.

## Design

### Geometry (all numbers in the probe-3 generator; source: the draft rule named)

| Item | Today | v2 | Rule |
|---|---|---|---|
| Grid | 401², ±200 m | 801², ±400 m | size ×2 |
| Play bounds | ±150 m | ±300 m | size ×2 |
| `Z_STEP_MM` | 2 | 3 | Outer peaks reach about 144 m; 2 mm steps top out at 111 m (65535 × 2 − 20000 mm). The apron's 1000 mm is exact in 3 mm steps (21000 / 3 = 7000). |
| Rolling wavelengths | 90/70, 47/53, 31/37 m | ×2 | same hill count |
| `median_m` | 35, slope 60/r | 52.5, slope 90/r | outer +50 % |
| `amplitude_m` | 3 + 22 | 4.5 + 33 | outer +50 % |
| Hill + apron ellipse | (62, 36) | (112, 48.5) | apron widths 12 m and 11.5 m kept; the ramp scales with the axes |
| `hill_m` | (50, 25), 30 m | (100, 37.5), 30 m | ×2 long, ×1.5 broad, same height |
| Main tunnel | \|x\| 8..50, axis floor −6 at 12 → 0 at 50, depth 3.5 to 32, 0 at 46 | \|x\| 8..100, −6 at 24 → 0 at 100, depth 3.5 to 64, 0 at 92 | ×2 in x; half-width 5 and rise 5 kept; the start at 8 stays inside the cavern |
| Cross tunnels | x = ±25, \|y\| ≤ 25, depth 2 to 13, 0 at 22 | x = ±50, \|y\| ≤ 37.5, depth 2 to 19.5, 0 at 33 | ×2 x, ×1.5 y; dx ≤ 3 and rise 3 kept |
| Cavern, shaft | r 12, r 3 | unchanged | diameters kept |
| Trenches | main x 32..50; cross x 22..28, y 13..25 | main x 64..100 (portal 64); cross x 47..53, y 19.5..37.5 (portal 19.5) | scaled with their tunnels |
| ROOF | (51, ±10), (32, ±26) | (102, ±15), (60, ±39) and mirrors | scaled; top corners pulled in to x = 60 (probe 3) |
| Wall pads | one at y = 65 (halfpipe pad at −65) | at y = ±88, segment \|x\| ≤ 25, r 16/28, each with the floating wall (half 25 × 0.25 × 2.5 m, 27.5 m over its pad) | e = 65/36 kept: 1.806 × 48.5 ≈ 88 |
| Skate pads | none | at (±95, ±41), flattened to the apron (0.0 before lift) within 14 m, blended out by 24 m | hill corners; the 12 m apron is narrower than the 21.6 m square, so the pads sit on the ramp's foot just outside ROOF (7.1 m clear) |
| Skate squares | one, standing on the south pad | four, `halfpipe_square(c, LIFT_M − 3)`: lips and table at the apron height | sunk flush |
| Skate pits | none | four void `z_span` regions, `base_layer` 0, z from `LIFT_M − 3.3` to `LIFT_M + 10` m; outline: corner arcs of radius 7.9 m about (c ± 3, c ± 3), circumscribed with 6 edges per corner (24 vertices) | 0.1 m outside the shell (10.8 m sides, 7.8 m bends); floor 0.3 m under the U's outer bottom |
| Spheres | ±155.6 m on the diagonals | (±255, ±255), surface + 35 m, r 8 m, quadrant hues | inside the bounds, 37 m from each wall (255 + 8 = 263 < 300) |
| Spawn strips | \|y\| ≥ 90 m | \|y\| ≥ 180 m | the 20 % strip kept |
| Flag stand | origin, cavern floor | unchanged | |

Layer rule (fixes the dark lines, probe rounds 1-3):

| Sample | L0 | L1 | L2 |
|---|---|---|---|
| tunnel_void gives (f, c) | f | min(c, s) | s |
| no tunnel, inside ROOF (`in_roof`) | 0 | 0 | s |
| no tunnel, outside ROOF | s | s | s |

All values are lifted by `LIFT_M`. Inside ROOF, `s >= 0` holds because ROOF lies inside the e < 1 ellipse, where the base is 0. Under the hill, layers 0 and 1 meet (a gap of zero height, drawn by neither), so layer 2 is the visible surface and its normals come from its own smooth heights.

### Paints (new; manifest `terrain_paints`, `PLAN-terrain-paint-data` grammar)

Each paint uses `"layers": [0, 1]`, fill = the hue with alpha 1, and grid = `darker(hue)`, the generator's existing helper. Order in the manifest:

| # | outline (m; `arc_deg` where given) | hue |
|---|---|---|
| 1 | NE cross: (47, 5), (53, 5), (53, 37.5), (47, 37.5) | `HUES["NE"]` |
| 2 | NW cross: (−53, 5), (−47, 5), (−47, 37.5), (−53, 37.5) | `HUES["NW"]` |
| 3 | SE cross: (47, −37.5), (53, −37.5), (53, −5), (47, −5) | `HUES["SE"]` |
| 4 | SW cross: (−53, −37.5), (−47, −37.5), (−47, −5), (−53, −5) | `HUES["SW"]` |
| 5 | W-E tunnel and its trenches: (−100, −5), (100, −5), (100, 5), (−100, 5) | `BROWN` |
| 6 | cavern: (12, 0) and (−12, 0), `arc_deg` [180, 180] (a circle of r 12 about the origin) | `BROWN` |

The cross rectangles match each cross tunnel's footprint (|x ∓ 50| ≤ 3) from the main tunnel's edge (|y| = 5) to the trench end, and rectangle 5 matches the main tunnel and both trenches. Per layer this is 6 paints and 4·5 + 2 = 22 edges, within the caps 8 and 96.

Under the hill, layers 0 and 1 outside the tunnels are buried at 0 and drawn by neither, so painting them changes nothing visible. Layer 1 inside a trench is removed by the trench's void region. The trench walls keep their existing region styles, which are already the same hues.

### Generator additions beyond the probe patch

- `manifest()` writes `"terrain_paints"` from a new `paints()` function holding the table above. Its docstring states the table's rule (footprints of the tunnels, layers 0 and 1, hue fill, darker grid).
- The module docstring "Map contract" is rewritten for v2:
  - every number in the geometry table;
  - the new layer-rule table;
  - "Exactly 12 regions: the six trenches, the shaft, the four skate pits (void z_span, base_layer 0), then ROOF last";
  - "62 structures (4 × 14 of the skate squares, 2 walls, 4 spheres); only the spheres carry colour keys";
  - "6 terrain paints".
- `pit_report()` stays as a printed line. A new guard refuses to write when any pit vertex lies in ROOF or nearer than 2 m to its border, and the refusal message names the pit guard.
- A new guard refuses to write when a sphere's centre ± radius leaves the play bounds.
- `--check` stays working.

### Files

- `maps/rabbit_hole_source/gen_rabbit_hole.py`, `rabbit_hole.json`, `rabbit_hole_layer0..2.png`. The outputs come only from running the generator.
- `src/unbound/world/rabbit_hole_map_test.cc`, `src/unbound/physics/rabbit_hole_map_test.cc`, `src/unbound/render/first_person_eye_rabbit_hole_test.cc`: updated by the coder to the new contract, keeping each test's intent (coder contract: "Tests I rewrote or deleted").
  - `TheHillBesideATunnelIsOneRunToLayerTwo` changes meaning: beside a tunnel inside ROOF, layer 2 is the surface and layers 0 and 1 meet below it.
  - The first-person pose test needs a pose that is inside the volume on the new map.
- `tools/scene_viewer/scenes/map_c_rabbit_hole.sh`: shots moved to the v2 geometry (below), header text updated (sunk bowls, painted tunnel floors).
- `maps/tools/README.md`: the rabbit_hole sentence becomes "`rabbit_hole`'s layers 0 and 1 lie at the apron height under its hill outside the tunnels; outside the roof all three coincide".

### Blast radius

No C++ header changes. `//maps:rabbit_hole_fpsmap` is a data dep of about 10 test targets and of the binaries' runfiles. Size: about 11 files (generator, 4 outputs, 3 tests, scene script, README); module: maps plus tests; about 90 coder turns, most of them in the test updates.

### Derived data

- `rabbit_hole.fpsmap` grows from 14.7 MB (14 682 658 bytes today) to 39.7 MB (probe 3), because it is a build product with 4× the samples. `dist` packages it, so packaged size grows by about 25 MB. Accepted: 1 m cells are needed for 3 m tunnels.
- Local replays of rabbit_hole (gitignored `replays/`) no longer replay faithfully: replays do not check map identity.
- Kernel hash and snapshot version: untouched (`kernel_identity_test` builds its own maps; no serialized field changes).
- `terrain_hidden_faces_test.cc` line 184 names "rabbit_hole's trench mouth" in a comment over a synthetic case. Its numbers are its own, so it is unchanged.

## Acceptance criteria

1. `python3 maps/rabbit_hole_source/gen_rabbit_hole.py --check` exits 0 on the committed outputs, and a fresh run prints guard counts of 0, `min_slab_m >= 1.0`, and four PIT lines with `in_roof=0`.
2. The generator's numbers equal the geometry table and the paint table, and its docstring states them.
3. A new world test (tester) holds on the shipped map. In |x| ≤ 120, |y| ≤ 60, the drawn top surface's normal (layer 0's where layers 0, 1 and 2 coincide within 1 mm, else layer 2's) is within 10° of the central-difference normal of layer 2's heights. The exception is samples within 1 m of a trench rectangle, which stay within 15°. This follows from probe 3's 16 samples at most 13.33°.
4. On the shipped map, every skate pit region's polygon contains its square's shell. The pit floor lies at or below each square's lowest structure z. The terrain at each pit's rim is within one quantisation step of the lip height (`LIFT_M` m).
5. Every sphere lies inside the play bounds with its radius; one wall box stands over each pad, at y = +88 m and y = −88 m.
6a. Every suit skiing from its pad straight at a skate square's side, at x = c_x and from 20 m outside the pit centre, crosses the pit's rim: its feet pass 1 m inside the pit polygon within 3 s. It is not held at the rim.
6. Every suit walks the main tunnel end to end and both cross tunnels end to end in both directions. Every suit dropped down the shaft comes to rest at the flag stand. These are today's physics tests at v2 coordinates.
7. `bazel build //...` and `tools/run_tests.sh` pass. `tools/scene_viewer/scenes/map_c_rabbit_hole.sh` exists with the shots below.
8. ISSUE 26-11-10-08: if the art critic sees no shapes on the hill in `overview/500.png`, the coder deletes the issue file (it has no code links). Otherwise it stays, with a one-line note in the hand-off for the orchestrator.

Scene shots (`--map rabbit_hole --suit medium --spawn-xy 280000,-280000,0 --camera free --camera-frame world --size 1280x720 --at 500`; name, camera-at, look-at in mm):

| name | camera-at | look-at |
|---|---|---|
| overview | 0,-380000,182000 | 0,0,11000 |
| hill_north | 0,70000,25000 | 0,0,20000 |
| east_mouth | 130000,0,5000 | 80000,0,1000 |
| cavern | -9000,0,-4000 | 0,0,-8000 |
| tunnel_floor | 40000,0,-1000 | 70000,0,-2000 |
| ne_cross_trench | 50000,70000,5000 | 50000,25000,1000 |
| skate_ne | 115000,62000,14000 | 95000,41000,-1000 |
| wall_north | 0,50000,13000 | 0,88000,31000 |
| ne_orb | 200000,200000,80000 | 255000,255000,90000 |

The camera heights are about 10-20 m over the terrain they look at. The hill-north camera stands on the north apron (the hill ends at y = 37.5; the ellipse at 48.5), 25 m up.

## Test contract

- New relation test for the shipped map: criterion 3 exactly, with the thresholds named in the test. Also check that the window holds at least one sample of each kind (drawn layer 0 and drawn layer 2), so the test cannot pass vacuously.
- The updated world tests state the v2 contract by relations to the generator's documented numbers:
  - bounds ±300 m; spawn strips the outer 20 %;
  - 12 regions in the documented order with ROOF last; 62 structures; 6 paints on layers 0 and 1 only;
  - every tunnel sample inside ROOF at least 1 m from its border;
  - slab ≥ 1 m over every covered tunnel sample;
  - the layer-rule table in each class;
  - symmetry in x and y within one quantisation step.
- Paint relations:
  - each paint's centre point lies over a column with a void between layer 0 and layer 1 (a tunnel), except where a trench removes the slab;
  - a point 1 m outside a cross rectangle's long side is outside every paint.
- Skate pits: criterion 4 per pit; criterion 6a per suit for one pit (the pits are mirror images), through `course_dims::runScripted` or the physics walk helper the Rabbit Hole physics test already uses.
- Physics walks: criterion 6 at the v2 tunnel ends (main tunnel ±100 m, cross tunnels at x = ±50 m to |y| = 37.5 m).
- First-person pose test: choose a pose on the v2 map that satisfies the test's premise (eye inside the volume), and keep its assertion.
- Do not test: exact heights of the rolling terrain, the hues' values, the `.fpsmap` byte size, `Z_STEP_MM`.

## Playtest steps

`P-MAP-54` Rabbit Hole v2.
- **Settings:** `./play --host`, server preset `rabbit`, 1920×1080 and 1280×720, 3D, medium suit (repeat the bowl part with light and heavy).
- **Steps:**
  1. Stand on the north apron and look south over the hill.
  2. Ski into each skate bowl from the ground at speed and out again.
  3. Run the W-E tunnel from the east trench through the cavern to the west trench; enter one cross tunnel.
  4. Grapple the nearest sphere and swing before the boundary.
  5. Fly over the north and south walls.
- **Correct:**
  - no dark stepped lines anywhere on the hill;
  - the bowls are sunk, with lips and table flush with the ground and no visible crack between bowl and pit wall from normal play positions;
  - brown floors and ceilings in the main tunnel and the cavern, each cross tunnel in its trench colour;
  - spheres reachable inside the bounds;
  - the arena reads about twice as large, with the same number of rolling hills.
- **Wrong:** dark bands along the tunnel lines; a bowl standing above the ground or a pit wall showing; paint on the hilltop; a sphere outside the bounds.

## Sequencing

1. Generator: apply the probe-3 generator hunks, then add `paints()`, the pit and sphere guards, and the docstring. Run the generator. Commit the generator and its outputs together, so that `--check` holds at the commit. The tree is red in the Rabbit Hole tests until step 2; the orchestrator merges only after step 3.
2. Update the three Rabbit Hole test files to the new contract; list them as rewritten.
3. Scene script and README line.

This plan cannot start before both paint plans and `PLAN-carve-normals` merge. The bake rejects the `terrain_paints` key without part 1, and criterion 6a needs the pinch fix. It is disjoint from `PLAN-carve-normals` (being replanned) except for normals near carves: the pits are void z_span regions on flat pads, so those normals are flat either way.

## Open questions

None.

## Ready checklist (planner)

- [x] No new public C++ API (tests and data only); the generator's docstring is the contract.
- [x] Every number has a source (draft rule, or probe 3) and was recomputed against it (spheres 263 < 300; pads e = 1.806; apron 1000 mm exact in 3 mm steps; paint caps 6/8, 22/96).
- [x] Current-state claims cited from code read at `005009f`.
- [x] Geometric premises carry probe results (rabbit-dark-1/2/3, BASE `005009f`, sanity line passed); derived data listed.
- [x] Playtest ID free (P-MAP-54; P-MAP-53 belongs to PLAN-carve-normals); issue IDs exist (26-11-10-08, 26-11-09-05, 26-11-10-13, high-26-10-28-00); scene shot time 500 ms is a 10 ms multiple; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
