# PLAN-stalactite-map: the cave CTF map `ubd_stalactite`

Status: ready
Pair: normal (geometry, colours and every placement rule are written down below; the result is judged by layout first, and the art-critic still sees the screenshots)
Backlog source: none; the developer's request in the planning session, with a hand-drawn sketch (four panels: plan overview, a y–z section, an x–z section, a legend "3 height levels: flags + gangway I, central lake plateau II, bottom III; 3 accesses to flag height: long ramp Δ, serpentine way ~, steep chute □"). The request, quoted:
> It is a ctf map in a cave with large stalactites. [...] Main features (I am describing the south side, the north is mirrored on the center point):
> - the flags is up rather high, maybe 30m below the ceiling on a slight overhang (may be modelled with structures if we else would need to model more levels)
> - behind the flag, there is a thin (roughly 10m broad) gangway from west to east, maybe 5m deeper; way to flag overhang slopes gently up
> - the gangway extends in the east map corner to the north where it curves around to the center and ends in a steep chute down to the middle plateau.
> - there are two more ways down to that plateau: Southwest of the flag, there is a broad curved ramp down, in the East southeast of the flag, there is a thin way that goes in Serpentinen down the steep cliff below the flag (the last part of that cliff is sheer straight up until the overhang, but then it starts to slope towards the plateau, and on that slope, the way is built. (Number of turns from the sketch is not to be taken literally, if you need more, put more in)
> - the middle plateau is almost round and has 6 ways going into it (3 from each flag); it's center is a small pool (a gentle round depression with a flat translucent red volume in it (can be postponed if we need extra feature development for the translucency)
> - in the center of the map, there is a gigantic stalactite hanging from the ceiling down to slightly over the pond
> - see the top left overview sketch for the spiral arm structure of major stalactites (see also the clusters in the SW and NE corners. In addition to those, the ceiling is full of minor stalactites.
> - the areas marked III are the lower cave floor which is modelled as rough ridges that form bowl shapes between them
> - the height difference between the gangway and the bottom layer is roughly the height difference of classic maps like Riverdance's highest peak to deepest river floor
> - the cliffs and stalactites have flowing crystals at their sides.
> - the crystals are in Core/Deep color on the respective base cliffs /the wall behind their gangways, the central spiral has merc-effct color (red) crystals
> - the colors of the map are stoney gray and earth brown

Concept sources: `guidance/unbound - gametypes.csv` row `,maps,"are always symmetrical, approximate dimensions by traveltime base2base: 30[s] (no-boost)"` (this map: 180° point symmetry; flags 712 m apart, inside the 350–2100 m band `world/classic_maps_test.cc` holds every shipped two-flag map to). Row `,spawn zones,usually approx 25% of the map close to your base; ...`: the spawn zones here are the team's whole flag level (gangways and terrace); the lower levels are contested ground. No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Decisions (developer, 2026-11-29)

- D1 Gangways: from the flag terrace one gangway runs **west** along the south wall and dead-ends in the SW. The broad ramp branches off it. A second gangway runs **east** along the south wall, turns north up the east wall to the centre line (y = 0), turns west toward the centre and ends in the chute.
- D2 Height: gangway to deepest bowl **250 m**, the whole range of Riverdance's heightmap (`maps/t2_riverdance_source/t2_riverdance_layer0.png`: samples 1223–9230 at `z_step_mm` 31.25, so 38.2–288.4 m; 39.5–233.8 m in the central 400 × 800 m).
- D3 Footprint: **900 m square**.
- D4 Pool: a red terrain paint in the depression now. The translucent volume needs a render feature that does not exist and is a follow-up.
- D5 Roof (amendment after step 1): `bakeMap` refuses an even layer count ("layers past 0 must come in ceiling/ground pairs"), so the map gets a third layer, a flat roof, instead of an engine change. Which layer the overview and spawns read becomes map metadata in a follow-up (issue file), not in this plan.
- D6 Chute start (amendment after step 1): the chute starts flat and unbanked where the east gangway ends, so the two join as one path (the plan's first geometry raised the gangway to 277.6 m and left a 72° step).

## Goal

An original two-flag cave map: flags high on overhangs under a stalactite ceiling, three ways down from each base to a round central plateau under one giant stalactite, and a rough bowl floor 250 m below the gangways.
It is the first shipped map with a closed cave whose only outer top is a flat roof layer over solid rock (floor, ceiling, roof). It exercises crystals as lighting and team colour on a full-size map.

## Scope

- In:
  - `maps/ubd_stalactite_source/gen_stalactite.py` (stdlib only, deterministic) and its checked-in outputs: `ubd_stalactite.json`, `ubd_stalactite_layer0.png` (floor), `ubd_stalactite_layer1.png` (ceiling), `ubd_stalactite_layer2.png` (roof).
  - `maps/BUILD.bazel`:
    - genrule `ubd_stalactite_ubdmap_gen`;
    - public filegroup `ubd_stalactite_ubdmap`;
    - `:ubd_stalactite.ubdmap` added to `default_ubdmaps` (alphabetical by stem, after `ubd_slice_valley`);
    - py_test `stalactite_gen_check_test` (`--check`, the `rock_garden_gen_check_test` pattern).
  - Tester: `src/unbound/world/stalactite_map_test.cc` with its `cc_test` in `src/unbound/world/BUILD.bazel`. Also `"ubd_stalactite"` added to the shipped-map lists of:
    - `src/unbound/world/top_surface_test.cc` (`IsTheHighestBoundedIntervalTopOnEveryShippedMap`);
    - `src/unbound/render/spawn_zone_mesh_test.cc` (`k_shipped_maps`);
    - `src/unbound/render/terrain_shipped_faces_test.cc` (`k_maps`).
- Out (each named again under follow-ups):
  - the translucent pool volume;
  - callouts;
  - bot navigation;
  - crystals that follow a user colour scheme (the fills are the canonical team effect colours, baked);
  - any engine, render or bake change. If a rule below cannot be expressed with today's manifest vocabulary, stop and report; do not extend the engine.
  - Not added to `playtest_ubdmaps` or to `internal_maps.txt`.

## Current state

- Generated originals follow one pattern: a stdlib Python script beside its outputs writes 16-bit PNGs with its own zlib/struct writer, plus the JSON. The outputs are checked in. The genrule bakes the JSON with `//src/unbound/world:map_compile`. Examples: `maps/ubd_cave_source/gen_cave.py`, `maps/ubd_skatepark_source/gen_skatepark.py`, `maps/ubd_rabbit_hole_source/gen_rabbit_hole.py`.
  - `--check` regenerates into memory and exits 1 naming the first differing output (`gen_rabbit_hole.py` lines 118–119).
  - `gen_rabbit_hole.py --check` (901 × 901, three layers) takes 11 s on the dev machine, measured for this plan.
- Layers by parity (`world/volume_sample.hpp` `solidIntervals`): layer 0 is ground, layer 1 ceiling. A trailing unpaired odd layer leaves [h(last), +inf) solid in the sampler (volume_sample.hpp lines 96–102), **but `bakeMap` refuses an even total layer count** (`map_compile_lib.cpp`, "layers past 0 must come in ceiling/ground pairs"). So the cave is closed by a third layer (roof) above the ceiling: [ceiling, roof] is solid rock.
  - Where floor equals ceiling the void pinches shut on parity alone (the `gen_cave.py` rim).
  - `bakeMap` requires every layer at or above the one below at every sample (within 1e-4 m).
  - `topSurfaceHeight` takes the highest interval that has an upper bound; with the roof layer that is the flat roof, so the minimap and overview show a flat roof over this map until the follow-up metadata (D5) lands. Accepted for this plan.
  - Ceilings are drawn only from below.
- `spawnSurfaceHeight` stands spawns on layer 0 in cave columns and honours a spawn zone's `z_span_mm` (`world/spawn_surface.hpp` lines 8–24).
- Manifest grammar is in `world/map_compile_lib.hpp` `parseManifest`. Used here:
  - `cell_size_mm`, `layers` (`heightmap`, `z_zero_mm`, `z_step_mm`, `fill_color`, `grid_color`, `height_line_color`, `fade_color` + `fade_heights_mm`);
  - `structure_fill_color/grid_color/outline_color`;
  - a box `structures` entry with `center_mm`, `half_mm`, `yaw_deg`, `top_inset_mm` [neg_x, pos_x, neg_y, pos_y] (a negative inset overhangs);
  - `features` (look `crystal`, `seed`, `fill_color`, `blocks` of kind `capsule` with `center_mm`, `radius_mm`, `half_length_mm`, `tilt_deg` in [0, 90], `tilt_toward_deg`);
  - `terrain_paints` (`layers`, `points_mm`, `fill_color`, `grid_color`; at most 96 edges per layer);
  - `spawn_zones` (`shape` polygon, `points_mm`, `team`, `z_span_mm`);
  - `objectives` (`kind` flag_stand, `team`, `position_mm`, `ground_relative`);
  - `modes`;
  - `skybox` (`stars`, `sun` with `diameter_deg` 0).
  - No `mirror` key: absent means `MirrorMode::k_none`. The generator writes both halves explicitly.
- Crystals (`render/feature_mesh.hpp`):
  - each capsule block of a `crystal` feature draws as a hexagonal prism lit by itself;
  - each crystal feature adds one static light at the mean of its block centres, radius 14 m, colour = hue of the first block's fill × 2.5;
  - lights are capped at `k_max_local_lights` = 128, and the nearest `k_local_lights_default` = 32 by importance are drawn (`render/local_light.hpp`, `render/local_lights.hpp`).
  - Known: a crystal's light shines through rock (ISSUE 26-11-25-03).
- A structure's fill alpha only blends its colour over the height palette (`render/shaders/structure.frag` line 446). No world volume is drawn see-through, hence D4.
- Sun shadows exist only for a sun with a disc (`docs/status/presentation.md`). `diameter_deg` 0 gives key light without shadows, as `ubd_cave` does.
- Distance fog is full for a camera less than 100 m above the map's highest terrain (`render/distance_fog.hpp`): always inside a cave. About 40 % at 400 m (`terrain.frag` line 99).
- Team colours (`world/team_palette.hpp`): team 1 CORE effect #35B6A4, team 2 DEEP effect #F2C14E, `k_merc_colors.effect` #B82132.
- Walking: faces up to 60° support (`unbound/kinematics/tuning.hpp` `k_walk_support_cos` 0.5). Flat running settles at 8.33 m/s, the equilibrium of the leg drive fading from `k_ski_min_speed` to `k_run_top_speed` against `groundFrictionCoeff` (`physics/movement.cpp`).
- Map tests: pattern `src/unbound/world/skatepark_map_test.cc` (relations against the documented layout, `loadMap("maps/<stem>.ubdmap")`, every suit spawned for both teams and stood 100 ticks). A map test may drive manoeuvres through `//tools/course_dims:maneuvers` `runScripted`, as `src/unbound/tutorial/map_test.cc` does.

## Design

Frame: x east, y north, metres in this text (the generator writes mm). Extent [−450, 450]², team 1 (CORE) south. `S(t) = 3t² − 2t³` with t clamped to [0, 1]. `P(x, y) = (−x, −y)` is the point image.
**Everything listed for the south half is written again as its image P**: points, polylines, structures (yaw + 180°), objectives, spawn zones, features (`tilt_toward_deg` + 180°). Every field is evaluated on the full grid with both the south features and their images. So the map is point-symmetric by construction and continuous at y = 0.

### Grid, layers, quantisation

- `cell_size_mm` 1000, grid 901 × 901, no `refine` (1). Stalactite tips need the 1 m samples; a refined cubic would blunt them.
- All three layers: `z_zero_mm` 0, `z_step_mm` 10. Pixel = round(height_mm / 10); max 655.35 m.
- Layer 0 = floor F, layer 1 = ceiling C, layer 2 = roof T: constant 400 m at every sample (above max C = 370 m; T ≥ C everywhere). Output `ubd_stalactite_layer2.png`. Layer 2 takes layer 1's colours. Spawns are unaffected: `spawnSurfaceHeight` stands them on layer 0 in cave columns.
- Cave outline: the rounded square |x| ≤ 430, |y| ≤ 430 with corner radius 50 (corner centres (±380, ±380)), boundary included. **Outside it F's pixel equals C's pixel** (closed rock).

### Levels (D2)

| Level | Height | Where |
|---|---|---|
| III bowls | 25 m base, ridges to 65 m | the lower floor |
| II plateau | 105 m | the round centre |
| I gangways | 275 m | both gangways |
| Flag terrace and overhang top | 280 m | 5 m above the gangway ("maybe 5m deeper") |
| Ceiling | 310 m at the walls, 370 m over the centre | `C_base` |

Gangway minus III base = 250 m (D2). Ceiling over the flag = 310.45 m, 30.45 m above it ("maybe 30m below the ceiling").

### Hash and noise (deterministic, no RNG module)

- `mix32(v)` = the murmur3 finaliser on `v & 0xffffffff`: `v ^= v >> 16; v *= 0x85ebca6b; v ^= v >> 13; v *= 0xc2b2ae35; v ^= v >> 16`, each product masked to 32 bits.
- `h(i, j, salt) = mix32((i * 0x8da6b343) ^ (j * 0xd8163841) ^ (salt * 0xcb1ab31f)) / 2**32`, in [0, 1). Negative i or j are masked like v.
- `V(u, v, salt)`: value noise: h at the four integer lattice corners around (u, v), blended bilinearly with weights S(frac(u)), S(frac(v)). In [0, 1).

### Floor F (layer 0), in this order

1. **III bowls.** Seeds: for i in 0..9 and j in 0..4, the seed is `((i + 0.15 + 0.7 h(i, j, 3)) · 90 − 450, (j + 0.15 + 0.7 h(i, j, 4)) · 90 − 450)` (south half), plus the images. d1 and d2 are the distances to the nearest and second-nearest seed.
   `rough(x, y) = (R(x, y) + R(−x, −y)) / 2` with `R = 2.5 V(x/23, y/23, 1) + 1.0 V(x/9, y/9, 2)`.
   `F = 25 + 40 (1 − S((d2 − d1) / 30)) + rough`. Ridges sit on the cell borders, bowl floors at 25 to 28.5.
2. **Plateau II.** `R(θ) = 125 + 4 cos(2θ + 0.5) + 2.5 cos(4θ + 1.1)`, θ = atan2(y, x), r = hypot(x, y); R lies in [118.5, 131.5].
   `F = max(F, 105)` for r ≤ R(θ); for R < r < R + 30, `F = max(F, 105 − 85 S((r − R) / 30))`. The rim is a cliff: steepest 76.8°, above 60° in its middle, so the plateau is entered by the six ways or by jet.
3. **Pool.** For r ≤ 30: `F = 105 − 3 (1 + cos(π r / 30)) / 2` (overrides; 3 m deep at the centre).
4. **Paths** (union: F = max(F, ridge)). Each path has a centreline sampled at ≤ 2 m, a height profile z(s), half-width w, side angle α and bank b (0 unless stated).
   For each centreline segment and grid point: d = distance to the segment, s* = arclength of the clamped projection.
   - Ridge = `z(s*) + b (d/w)²` for d ≤ w.
   - Ridge = `z(s*) + b − (d − w) tan α` beyond.
   - The union over segments gives round ends.

   | Path (south half) | Centreline | z(s) | w | α |
   |---|---|---|---|---|
   | a West gangway | (−56, −425) → (−380, −425) | 275 | 5 | 72° |
   | b East gangway | (150, −425) → (380, −425) → arc about (380, −380) r 45 to (425, −380) → (425, −45) → arc about (380, −45) r 45 to (380, 0) → (289, 0) | 275 | 5 | 72° |
   | c Chute | (289, 0) → (115, 0) | 275 from x = 289 to x = 284 (flat start that covers the gangway's round end), linear to 105 at x = 130, 105 on to 115 | 7.5; bank b = 0 for x ≥ 270, linear to 3 at x = 250, 3 down to x = 150, linear to 0 at x = 130, 0 below (the gangway junction and the plateau stay flat) | 60° |
   | d Ramp | uniform Catmull-Rom through A0 (−160, −412), A1 (−285, −392), A2 (−355, −330), A3 (−372, −245), A4 (−335, −185), A5 (−245, −165), A6 (−160, −145), A7 (−104, −104), A8 (−85, −85); end tangents A1 − A0 and A8 − A7 | linear in arclength from 275 at A0 to 105 at A7; 105 from A7 to A8 | 12.5 | 50° |
   | f Spur | (45, −313) → (0, −135) → (0, −110) | 125 at the start, linear to 105 at (0, −135), 105 on to the end | 8 | 55° |

   Gangway centrelines lie 5 m inside the wall, so each shelf runs from the rock face to 10 m out ("roughly 10m broad"). The east gangway's corner arc (r 45, outer edge 50) is concentric with the outline's corner.
   - Chute: 170 m over 154 m = 47.8°.
   - Ramp: about 640 m of arclength, so 170 / 640 ≈ 14.9°. The grade is constant along it, and every 2 m step must stay ≤ 16° (the generator asserts this).
   - The ramp ends at the plateau at azimuth 225°. The chute (b, c) enters at 0°, the spur at −90°. The north images enter at 45°, 180° and 90°: six ways (request "6 ways going into it").
5. **Serpentine** (e). Block x ∈ [40, 150], y ∈ [−373, −309], eight strips. Strip i (i = 0..7) covers y ∈ [−373 + 8i, −365 + 8i).
   - Leg progress: `u_i(x) = clamp((x − 50)/90, 0, 1)` for even i, `clamp((140 − x)/90, 0, 1)` for odd i.
   - Strip height: `z_i = 280 − i Δ − Δ u_i`, with Δ = 155/8 = 19.375.
   - Inside the block, F = max(F, z_i). Outside it: q = the point clamped into the block, `F = max(F, z_strip(q) − dist(p, q) tan 80°)`.
   - Consequences:
     - Neighbouring strips have equal heights over the end landings (x ∈ [40, 50] or [140, 150]), so the hairpins are flat 10 m × 16 m landings.
     - Elsewhere strips are separated by a near-vertical step.
     - Each leg falls 19.375 m over 90 m (12.1°).
     - Strip 0's west landing is at 280, flush with the terrace.
     - Strip 7 ends on its west landing at 125, where the spur starts.
   - The block's average face slope is 155 m over 64 m (67.6°): the "steep cliff" the request describes, unwalkable except along the path.
6. **Bastion** (flag terrace). Region B = {x ∈ [−56, 40], y ∈ [−430, −365]} ∪ {x ∈ (40, 150], y ∈ [−430, −373]}.
   - Height `H_b(y) = 275 + 5 S((y + 420) / 28)`: 275 at the gangway edge, 280 from y = −392 on ("way to flag overhang slopes gently up", 10°).
   - Outside B: q = clamp into B, `F = max(F, H_b(q) − dist tan 85°)`. B's north face at y = −365 is the sheer base cliff below the flag.
   - Then for x ∈ [−31, 31], y ∈ [−370, −365]: F = 279. That patch lies inside the overhang box; this avoids coplanar z-fighting with the box top.
7. **Walls.** Outside the outline: F = C (set after C is computed, same pixel).

### Ceiling C (layer 1)

- `C_base(ρ) = 310 + 60 S(1 − ρ/375)`, ρ = hypot(x, y).
- `C = C_base − max_k depth_k`, `depth_k = L_k (1 − (d/R_k)^(1/p_k))` for d < R_k (0 beyond). d is the horizontal distance to stalactite k's axis. The tip is at `C_base(axis) − L_k`. This form keeps C continuous at every rim.
- Stalactites (south half; images added):

  | Set | Axes | R | p | L_design |
  |---|---|---|---|---|
  | Giant | (0, 0), one, no image | 95 | 1.6 | 262 (tip at 108 = 3 m over the pool surface, "slightly over the pond") |
  | Spiral arm (k = 0..5) | ρ = 170 + 44k at θ = −10° − 9k° | 30 − 3.5k | 1.4 | 190 − 19k |
  | SW corner cluster | (−320, −320), (−282, −300), (−300, −272), (−348, −286), (−290, −345) | 24, 16, 18, 15, 14 | 1.3 | 320 (clearance-limited: near-columns) |
  | Minor | one candidate per 22 m cell over the south half, axis at cell origin + (0.2 + 0.6 h(i, j, 5), 0.2 + 0.6 h(i, j, 6)) · 22 | 2.5 + 3.5 h(i, j, 7) | 1.2 | 5 + 17 h(i, j, 8) |

  - A minor is skipped if:
    - its axis is outside the outline shrunk by 15 m (|x|, |y| ≤ 415, corner radius 35);
    - its axis is within R + 4 m of a giant, arm or cluster axis;
    - or its axis is within 20 m horizontally of a flag stand.
  - The arms of the south half and their images form the two-arm spiral of the sketch (SE arm and NW arm). The SW cluster and its NE image are the corner clusters.
- **Clearance clamp.** Each stalactite's `L_k = min(L_design, min over grid samples q with d(q) < R_k of (C_base(q) − F(q) − clear(q)) / (1 − (d(q)/R_k)^(1/p_k)))`. Here F excludes the walls step and is computed before C. Clearance `clear(q)`:
  - 5 m in the pool (r ≤ 30);
  - 25 m on the ways and levels I and II: within w + 2 of a path centreline, in B, in the serpentine block, or on the plateau (r ≤ R(θ), r > 30);
  - 15 m elsewhere.

  Because `C = min_k (C_base − depth_k)`, C − F ≥ clear everywhere inside the outline (before 10 mm quantisation). The giant does not clamp: the pool centre allows 370 − 102 − 5 = 263 ≥ 262.
- Evaluate each stalactite only over its footprint's bounding box (runtime: about 1300 minors × ~110 samples).

### Overhang and flags

- Structure (south): box, `center_mm` (0, −366000, 274000), `half_mm` (31000, 4000, 6000), `yaw_deg` 0, `top_inset_mm` [0, 0, 0, −10000].
  - Its base spans y ∈ [−370, −362] at z 268. Its top spans y ∈ [−370, −352] at z 280.
  - Its +y face leans out 10 m over the sheer face at y = −365 ("slight overhang").
  - North image: centre (0, 366000, 274000), `yaw_deg` 180, same insets.
- Flag stands: team 1 (0, −356000, 280000), team 2 (0, 356000, 280000), `ground_relative` false. Each stands on the box top 4 m inside its lip, 9 m out from the face. Flag to flag: 712 m.
- `"modes": ["two_flag"]`.

### Spawn zones (team 1; team 2 = images)

Three polygons, counter-clockwise, `z_span_mm` [270000, 285000]:
- west gangway x ∈ [−370, −56], y ∈ [−428, −422];
- bastion x ∈ [−54, 38], y ∈ [−428, −376];
- east gangway x ∈ [152, 370], y ∈ [−428, −422].

Each lies 2 m inside the shelf edges and clear of the overhang (y ≥ −370).

### Crystals (features, look `crystal`)

- **Vein shape.** Each feature is a vein of 4 capsule blocks, j = 0..3:
  - `radius_mm` = 900 − 150j; `half_length_mm` = 1600 − 300j;
  - block height `z_j = z_a − 2.2 j`;
  - lateral offset `o_j = 0.8 sin(1.3 j + 0.7 seed)` metres along the horizontal tangent t = (−n_y, n_x);
  - `tilt_deg` = 30 for even j, 40 for odd j; `tilt_toward_deg` = azimuth of n.
- **Placement.** Each block finds its host surface point at height z_j on a horizontal ray. It marches in 0.05 m steps and then bisects to 1 cm. The surface sampled is the engine's own: the **quantised** heights (pixel × 10 mm) of F or C, interpolated by the two-triangle rule of `world/terrain_square.cpp`:
  - per cell, Split45 when |h_bl − h_tr| < |h_br − h_tl|;
  - Split45: triangle (bl, br, tr) for xp > yp, else (bl, tl, tr);
  - Split135: (bl, br, tl) for xp + yp < 1, else (br, tr, tl);
  - barycentric weights exactly as `terrainSquareWeights`.

  So the 0.3 r offset holds against the baked surface, not an approximation of it.

  The march:
  - a floor wall: from the open-side start point along −n, the first point with F ≥ z_j;
  - a stalactite flank: from the axis outward along n, the first point with C ≥ z_j.

  Block centre = surface point + 0.3 r_j · n, so the centre is in air and 0.3 r_j horizontally from rock. `seed` = the feature's index in manifest order.
- Fill colours, alpha 1, from `world/team_palette.hpp`:
  - CORE `[0.2078, 0.7137, 0.6431, 1]`;
  - DEEP `[0.9490, 0.7569, 0.3059, 1]`;
  - MERC `[0.7216, 0.1294, 0.1961, 1]`.
- Order in the manifest: the 33 south features in the order below, then their 33 images in the same order. A south CORE feature's image is DEEP; MERC stays MERC.

| South feature | Count | Colour | Host, start, n | z_a |
|---|---|---|---|---|
| Wall behind the south gangways | 9, x ∈ {−360, −290, −220, −150, −80, 160, 230, 300, 370} | CORE | floor wall; start (x, −420); n = (0, 1) | 298 |
| Wall behind the east gangway | 4, y ∈ {−300, −220, −140, −60} | CORE | floor wall; start (415, y); n = (−1, 0) | 298 |
| Sheer base face | 3, (x, z_a) ∈ {(−40, 245), (−12, 205), (22, 170)} | CORE | floor wall; start (x, −340); n = (0, 1) | as given |
| SW corner cluster | 5, one per cluster stalactite m = 0..4 | CORE | flank; n at azimuth 45° + 72° m | tip + 0.45 L |
| Giant | 3, n azimuth ∈ {−30°, −90°, −150°}, z_a ∈ {300, 230, 165} respectively | MERC | flank of the giant | as given |
| Spiral arm | 6, one per arm stalactite k | MERC | flank; n azimuth θ_k + 180° (facing the centre) | tip + 0.45 L_k |
| Plateau cliff | 3, azimuth φ ∈ {−45°, 202.5°, 247.5°} | MERC | floor wall; start at r = R(φ) + 40 on azimuth φ; n = (cos φ, sin φ) | 92 |

The same rows describe the request's "cliffs and stalactites have flowing crystals at their sides":
- team colour on the base cliff and the walls behind the gangways;
- MERC red on the central spiral (giant, arms) and the plateau cliff;
- the corner clusters take their half's team colour (planner's call: they frame each base's ramp).

Totals: 66 features (21 CORE, 21 DEEP, 24 MERC), 264 blocks, 66 lights (under 128). Minor stalactites carry no crystals.

### Colours and light ("stoney gray and earth brown")

| Layer | `fill_color` | `grid_color` | `height_line_color` | `fade_color`, `fade_heights_mm` |
|---|---|---|---|---|
| 0 floor | (0.42, 0.33, 0.24, 1) earth | (0.30, 0.24, 0.17, 0.35) | (0.26, 0.20, 0.14, 0.45) | (0.50, 0.49, 0.47, 1) stone, [80000, 260000] |
| 1 ceiling | (0.36, 0.35, 0.33, 1) stone | (0.25, 0.24, 0.22, 0.30) | (0.22, 0.21, 0.19, 0.40) | (0.30, 0.25, 0.20, 1) dark earth, [280000, 360000] |

- Structure style: fill (0.47, 0.46, 0.44, 1), grid (0.30, 0.29, 0.27, 0.35), outline (0.20, 0.19, 0.18, 0.8).
- Pool paint: `terrain_paints` [{layers [0], points_mm = 32-gon of radius 30000 about (0, 0), counter-clockwise from angle 0, fill (0.60, 0.07, 0.10, 0.90), grid (0.85, 0.20, 0.20, 0.40)}].
- `skybox`: `stars` false; `sun` {azimuth_deg 40, elevation_deg 65, diameter_deg 0, color (0.95, 0.90, 0.82), intensity 0.8, ambient 0.75}. There is no disc, so no shadows; a closed ceiling would otherwise shadow everything. A little brighter than `ubd_cave` (0.6 / 0.65) because the cave is far larger.
- No `play_bounds` key: the extent, and the walls lie inside it.

### Generator

- `gen_stalactite.py`:
  - writes everything explicitly with no top-level `mirror`;
  - asserts its own guards before writing, and exits 1 naming the failed guard: layer order, the ramp's 16° bound, every crystal block's host found within 60 m of its start;
  - prints one summary line: `stalactite: minors N, crystals 66, min_clearance_path_m X`.
- Budget: ≤ 90 s for one run on the dev machine. Full-grid passes only for the bowls, plateau and walls; paths, blocks and stalactites over their bounding boxes.
- The generator is not a build step; the genrule bakes the checked-in JSON.

### Public API sketch

No new C++ API. The contract is the generator's module docstring; the tester writes the map test from it and the baked map. The docstring carries at least this block, verbatim:

```text
Contract (what the map test may pin):
- Extent 900 m x 900 m centred on (0, 0), 1 m cells, three layers: 0 floor, 1 ceiling, 2 roof
  (flat 400 m; ceiling to roof is solid rock).
  Team 1 south. The whole map is 180-degree point-symmetric about (0, 0): heights of all layers
  at (x, y) and (-x, -y) are equal; every structure, objective, spawn zone and crystal feature has
  its image (team 1 <-> team 2, CORE <-> DEEP crystal colour, MERC unchanged).
- Outside the cave outline (|x|, |y| <= 430 m, corner radius 50 m) floor equals ceiling; inside
  it the ceiling is at least 2 m above the floor everywhere.
- Flag stands: team 1 (0, -356 m, 280 m), team 2 (0, 356 m, 280 m), each on an overhang box whose
  top is at 280 m and reaches 4 m past the flag toward the centre; the floor directly below the
  box's lip is more than 100 m lower. The ceiling above each flag is 29.5 to 31 m above it.
- Gangway (level I) floor 275 m: along the gangway centrelines (west y = -425 m from x = -56 to
  -380 m; east y = -425 m from x = 150 to 380 m, x = 425 m from y = -380 to -45 m, y = 0 from
  x = 380 to 289 m; and images) the floor is 275 m +- 0.05 m at every metre.
- Level III: the lowest floor sample inside the outline lies in [25, 28.5] m (gangway minus it is
  about 250 m). Plateau (level II): floor 105 m +- 0.05 m at every sample with 30 m < r <= 118 m.
  Pool: the floor at (0, 0) is 102 m +- 0.05 m and rises monotonically to 105 m at r = 30 m.
- Giant stalactite: the ceiling at (0, 0) is 108 m +- 0.05 m (3 m over the pool surface) and
  rises monotonically along every ray from (0, 0) out to r = 95 m.
- Ways to the plateau (south; north are images): ramp = uniform Catmull-Rom through (-160, -412),
  (-285, -392), (-355, -330), (-372, -245), (-335, -185), (-245, -165), (-160, -145),
  (-104, -104), (-85, -85) with end tangents P1 - P0 and P8 - P7; chute (289, 0) -> (115, 0);
  serpentine block x in [40, 150], y in [-373, -309] whose 8 strips (strip i: y in
  [-373 + 8 i, -365 + 8 i)) descend from 280 m to 125 m, strip 0 eastward, then alternating, each
  joined to the next over an end landing (x in [140, 150] after an even strip, [40, 50] after an
  odd one); spur (45, -313) -> (0, -135) -> (0, -110). Along each way's walked line (path
  centrelines; serpentine strip centres y = -369 + 8 i over x in [40, 150] in walk order, then
  the spur) the slope
  between consecutive 1 m samples stays below 60 degrees (walkable, so the line has no step), the
  ceiling stays at least 25 m above the floor, and the line runs from level I (floor >= 274.95 m)
  to the plateau (105 m +- 0.05 m). The chute is the steepest way (about 48 degrees).
- Crystals: 66 crystal features, 4 capsule blocks each. Every block's centre lies outside rock
  and within 1.5 x its radius of rock. Fill colours: every feature's fill rgb is the effect
  colour of team 1, team 2 or MERC; 21 features each for team 1 and team 2, 24 MERC; team 1's
  lie in y < 0, team 2's in y > 0.
- Spawn zones: three per team with z span [270 m, 285 m], every zone inside its own half.
```

### Blast radius

- No header changes; no C++ outside tests.
- `maps/BUILD.bazel`: a new genrule and filegroup, plus one line in `default_ubdmaps`. Rdeps: `//maps:default_ubdmaps` 33 targets (dist packages and their tests); `//maps:all_ubdmaps` 24 (a subset). These rerun once with the new data. Existing maps are not rebaked (one genrule each).
- `src/unbound/world/BUILD.bazel`: one new `cc_test` (0 rdeps). Three existing test files gain one list entry each.
- Size: coder 5 files (generator, JSON, 2 PNGs, `maps/BUILD.bazel`); tester 5 files. Two modules (`maps`, world and render tests). About 100–140 coder turns, mostly the generator.

### Derived data

- New baked map `ubd_stalactite.ubdmap`; `//dist` packages ship one more map (`dist` zip tests read `default_ubdmaps`, no edit).
- Kernel hash, snapshot version, replay version, STATUS version block: unchanged (data only).
- No hold tables or layouts.
- After merge, `./play` needs `cp -f bazel-bin/maps/*.ubdmap maps/` (STATUS).

## Probe

`stalactite-grades-1` (`generated/probe/stalactite-grades-1/`, BASE 16de81bc). Climbing 170 m (plateau to gangway) on uniform inclines through `course_dims::runScripted`, every suit, heading uphill:

| Grade | Walk only | Walk + jet |
|---|---|---|
| 14.8° (ramp) | 8056 ticks (80.6 s), all three suits | light 6304, medium 7361, heavy 6950 ticks |
| 46.9° (chute) | 2859 ticks (28.6 s), all three suits | 2729–2863 ticks |

Flat running settles at 8333 mm/s for every suit. The brief's sanity expectation of 10000 mm/s was wrong. 8333 mm/s is the documented equilibrium of `walkDriveAccel` (full drive to 8 m/s, fading to 0 at 10 m/s) against `groundFrictionCoeff` (64·(5 − v/2) = 6.4·v gives 8.333 m/s). The probe needed no fixes.

Decision (rule fixed before the run): the ramp stays at 14.8°; the chute stays at 46.9° and counts as an access to flag height on foot. It is the fastest way up (about 29 s against about 81 s by ramp).

## Acceptance criteria

1. `bazel build //maps:all` bakes `ubd_stalactite.ubdmap` with no `map_compile: warning:` line. `//maps:default_ubdmaps` lists it (BUILD diff).
2. `bazel test //maps:stalactite_gen_check_test` passes: the checked-in JSON and PNGs are byte-identical to the generator's output.
3. The baked map meets every line of the Contract block (`stalactite_map_test`).
4. Every suit spawns for both teams through `selectSpawn` on a spawn surface within [270, 285] m and stands 100 ticks: no fall through, no push out of bounds.
5. A light, a medium and a heavy suit walking +x from (125, 0) up the chute (move_forward only) reach feet z ≥ 274 m within 4500 ticks. The probe's ideal-plane time is 2859 ticks at 46.9°; the amended chute is 47.8°, still well inside the 4500-tick bound.
6. `top_surface_test`, `spawn_zone_mesh_test` and `terrain_shipped_faces_test` pass with `ubd_stalactite` in their lists.
7. All merge gates green; kernel hash unchanged.

## Test contract

`src/unbound/world/stalactite_map_test.cc` (data `//maps:ubd_stalactite_ubdmap`; deps as `skatepark_map_test` plus `//tools/course_dims:maneuvers` for the chute walk). One TEST per Contract line, plus:

- **Rock.** Solidity at a point = any structure contains it (`structureContainsPoint`) or a `solidIntervals` interval holds its z. Floor and ceiling heights come from `layerSurfaceAt` (layers 0 and 1); layer 2 is the roof.
- **Symmetry.** Sample on a 7 m grid (it avoids the 1 m lattice and aligns with no feature).
  - Floor and ceiling at p and P(p) agree within 0.011 m (one quantisation step plus float).
  - Structures, objectives and spawn zones pair up as images.
  - Crystal feature i (i < 33) pairs with feature i + 33: block centres imaged within 1 mm, z equal, colours swapped CORE ↔ DEEP or both MERC.
- **Closure.** On a 5 m grid: outside the outline, ceiling − floor ≤ 0.011 m; inside, ≥ 2 m.
- **Ways.** Walk each way's line at 1 m (the Contract's lines; serpentine: each strip's centre line over x ∈ [40, 150] in its walk order, joined across the landings), and assert along it:
  - every step's slope below acos(`k_walk_support_cos`);
  - ceiling − floor ≥ 25 m − 0.011 m;
  - start on level I (≥ 274.95 m) and end on the plateau (105 ± 0.05 m).
- **Crystals.**
  - Count looks: 66 crystal features of 4 capsule blocks each.
  - Colour classes compare the first block's fill rgb to `canonicalTeamColors(1).effect`, `canonicalTeamColors(2).effect`, `k_merc_colors.effect` (each /255, within 0.002); team 1's centres have y < 0.
  - "Outside rock": the block centre is not solid. "Within 1.5 r of rock": at least one of the 26 points centre + 1.5 r · u (u over the unit cube's face, edge and corner directions, normalised) is solid.
- **Smoke.** Two parts:
  - The spawn test of Acceptance 4 (pattern `skatepark_map_test.cc`'s last test).
  - The chute walk of Acceptance 5: `runScripted`, start feet (125, 0) settled, yaw 0, input move_forward every tick, 4500 ticks, per suit. Assert max feet z ≥ 274 m.
- **Must not test:** PNG bytes (the gen check does that), layer colours, light and sun values, noise values, minor stalactite count or positions, bowl seed positions, exact stalactite lengths other than the giant's tip, structure count beyond the two overhang boxes.

Sweep lists: add `"ubd_stalactite"` (path `maps/ubd_stalactite.ubdmap` where the list holds paths) to the three lists named under Scope. No other edit to those files.

## Playtest steps

P-MAP-110. `map_path maps/ubd_stalactite.ubdmap`, `game_mode ctf`, `bots 0`, 3D. Light suit, then heavy. PrintScreen shots at 1280×720 and 1920×1080 for the art critic:
- from each flag looking at the giant;
- from the plateau looking up;
- from a III bowl;
- the map-select overview.

- **Flag.** Spawn on the gangway and walk up the gentle slope to the flag on its overhang. The ceiling hangs close above (~30 m) with minor stalactites. Looking down over the lip, the sheer face drops 150+ m with teal (CORE) crystals; from the north base, amber (DEEP).
  - Wrong: the lip reads as a separate block, or z-fighting shows where the box meets the terrace.
- **Serpentine.** Walk down from the terrace's east side: eight legs, flat hairpin landings, then the spur to the plateau. Walking up: about 100 s.
  - Wrong: a step on a landing, a leg you cannot walk up, a hairpin you fall off without trying.
  - Over-corrected: so wide it reads as a ramp.
- **Ramp.** Ski from the west gangway down the broad curve under the SW cluster onto the plateau. You arrive fast, without a bump at the plateau edge.
  - Wrong: cluster stalactites low enough to clip while skiing the ramp.
- **Chute.** Gangway east, north along the east wall, west at the centre line, and drop into the chute: a steep banked gully onto the plateau. Then walk back up (the probe says about 29 s on foot).
- **Plateau.** Six ways in, evenly readable. The pool is a shallow red disc. The giant's tip hangs about 3 m over the pool surface: you can walk under it but not jet past its middle. Red (MERC) crystals on the giant, the arm stalactites and the plateau cliff.
- **Bowls.** Drop into III: rough ridges with bowls between, 250 m below the gangways. Jetting back up needs a way, not one jet.
- **Look.** Stone grey above, earth brown in the depths, a dark vault. Crystals light their surroundings without washing out the scene.
  - Report: FPS on the plateau looking up and from a flag looking across, against `ubd_rabbit_hole`.
- **CTF.** With 2 humans, a cap from spawn and back.
  - Judge: is 30–60 s possible by chute up and ramp down?

## Sequencing

1. `gen_stalactite.py` with the docstring Contract, run once; its outputs; the genrule, filegroup, `default_ubdmaps` entry and `stalactite_gen_check_test`. Gate: `bazel build //maps:all` bakes without warnings and `bazel test //maps:stalactite_gen_check_test` passes. One commit; the tree is green.
2. Tester: `stalactite_map_test` target and file; the three sweep-list entries.
3. Coder: fix only what the map test finds in the generator (regenerate, commit outputs with the script).

Disjoint from every open plan's files except `maps/BUILD.bazel`. Its edits are additive lines, so a parallel map plan conflicts only textually.

## Out of scope / follow-ups

- **Translucent pool volume** (D4): a non-colliding, see-through world volume drawn after opaque geometry. It needs a render pass and a manifest kind; it is a backlog item for the developer. When it lands, the pool paint is replaced.
- Callouts (Gangway, Ramp, Serpentine, Chute, Plateau, Pool); nothing reads callouts in game yet.
- Crystal colours that follow a user colour scheme rather than the canonical team effect colours.
- Bot navigation of the ways.
- Map metadata naming the layer that spawns and the overview/minimap read (D5); until then the overview shows the flat roof. Filed as an issue.
- Architecture note: crystals and minor stalactites are placed by a map-specific script. A shared Python helper for "feature on a heightmap face" (used here and by future cave maps) is a candidate refactor once a second map needs it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no new C++ API; the Contract block is the tester's source).
- [x] Every number has a source (request line, D1–D4, a stated layout choice, or the palette) and every criterion was recomputed from them. Checks: ramp 170 m / ~640 m ≈ 14.9°; chute 170 / 159 = 46.9°; leg 19.375 / 90 = 12.1°; spur 20 / 184 = 6.2°; giant clamp 263 ≥ 262; flag ceiling 310.45 − 280 = 30.45; flags 712 m apart.
- [x] Every "Current state" claim is cited from code or data read for this plan.
- [x] Manoeuvre premise carries a probe result (`generated/probe/stalactite-grades-1/`, BASE 16de81bc); derived data listed.
- [x] P-MAP-110 is the next free ID; no issue IDs other than 26-11-25-03 (exists); no scene-viewer shots; no "with tests" in coder steps.
- [x] No new dependency edge (a world test on `//tools/course_dims:maneuvers` follows `tutorial/map_test`).
- [x] Blast radius filled in; no shared header touched; fits the size limit.
- [x] Simulation invariants hold (data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
