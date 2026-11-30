# PLAN-kata-t2-base: katabatic_t2 gets its own generated source: main base, vehicle pad and side-tower balconies re-imagined

Status: ready
Pair: normal (one stdlib Python generator plus build wiring and the generated data; the geometry below is fully decided; the art critic judges the screenshots)
Backlog source: docs/backlog/map-improvements-kata-t2.md. Part 1 of 2: this plan covers bullets 140828, 140832, 141223, 141241, 141249, 141726 and 141751. The central-village bullets (141006, 141009, 141035, 141053, 141100, 141124, 141146) are part 2, see "Out of scope / follow-ups".
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, verbatim (the bullets this plan covers):
- "screenshot_20261130_140828 base outlines are voxelated rather than using diagonals, simplify. If there is a base plate, use the bevelled down version as on the other maps."
- "screenshot_20261130_140832 side base: use half circles as balconies"
- "screenshot_20261130_141223 vehicle pad shall get one one-piece ramp; outer ridge can stay with some small details (like the three teeth), but not all voxelization."
- "screenshot_20261130_141241 main base fence shall have uniform thickness"
- "screenshot_20261130_141249 inner base modelling shall be minimized/re-imagined: one room on the lower floor with one tunnel below the flag stand (ramp down, straight across, ramp up to other room, ramp hole is in the center of the room)"
- "screenshot_20261130_141726 upper base has an entry on the more sloped part; one room inside with square hole to drop down to lower room central near the wall furthest away from the flag"
- "screenshot_20261130_141751 across the entry, there is a "window", height shall be such that l/m/h suits can shoot straight out, even back-mounted weapons (heavy weapon slot, utility arm as weapon slot). but not be tall enough to fly in/out."
- "here is a reference screenshot: screenshots/kata_t2.png (... this is a re-imagination, not a faithful rebuild)"

Developer decisions taken in planning:
- Two plans: this one (own source, generator, main base, vehicle pad, side-tower balconies); the central villages next.
- Authoring: a committed generator `maps/katabatic_t2_source/gen_katabatic_t2.py` that reads the classic `t2_katabatic` source and writes the default's source, with a `--check` gen test (as `ubd_stalactite`).
- Both base buildings alike (the base is point-symmetric about the flag): each has a lower room at plate level and an upper room in its roof. The upper room has an entry in the 45° roof face, a window in the opposite wall and a square drop hole. One tunnel under the flag joins the two lower rooms.
- Each lower room keeps today's ground entrance: in the wall on the building's outward ±u side, under the porch roof.
- Fence: closed all round the plate's flat top, 1 m tall, 0.5 m thick.
- "Side base" = the `stowr6` tower (platform at +52 m, today's stepped voxel balconies on both sides). `smisc3` is a single 8 × 9 m box and stays.

## Goal

`katabatic_t2` is the classic Tribes 2 map baked at 1 m. Its bases, vehicle pads and towers are voxel shells from the converter: stair-stepped outlines, ragged fences, rooms full of fragments, a basement in terrain holes. This plan gives the default its own source, generated from the classic one so a reconversion still flows in. The two main bases become clean authored pieces:
- a bevelled, diagonal-cut plate with a uniform fence;
- two plain buildings with symmetric roofs;
- a readable interior: entrance, lower room, tunnel under the flag, upper room with an entry, a window and a drop hole.

The vehicle pads get one ramp. The side towers get half-disc balconies. Same direction as the other hand-edited defaults (`katabatic_ta`, `raindance_t2`, ...).

## Scope

- In:
  1. `maps/katabatic_t2_source/gen_katabatic_t2.py` (stdlib only) writing `katabatic_t2.json`, `katabatic_t2_layer0.png` and `skybox/katabatic_sky.png` into its own folder (Design 1).
  2. Main base, both teams: plate, fence, two buildings, rooms, tunnel, ramps, porches (Design 2).
  3. Vehicle pad, both teams (Design 3).
  4. Side tower (`stowr6`) top deck and balconies, both teams (Design 4).
  5. `maps/BUILD.bazel`: the default bakes the new source; the gen check test; the spawn-manifest filegroup; comments (Design 5).
  6. `maps/tools/README.md`: `katabatic_t2` listed as hand-edited content; the pack line that says it bakes `t2_katabatic` with `--refine 8` (Design 6).
- Out:
  - The central villages (`stowr4`), rocks, spires, `smisc3`, flag stands, spawn zones, terrain heights, skybox, colours: carried over unchanged.
  - The classic `t2_katabatic` source and the converter `t2_to_source.py`: unchanged.
  - New structure kinds or engine features. Everything uses box (with `top_inset_mm` and `cuts`), wedge, frustum and `carve_terrain` as they exist.

## Current state

Cited from `maps/t2_katabatic_source/t2_katabatic.json`, `maps/BUILD.bazel`, the mission `generated/probe/classic-t2-1/src/Katabatic.mis` and probes `kata-t2-1` (BASE 8ae992e), `kata-t2-2` and `kata-t2-3` (BASE 36da4e3; no map or world change between the two bases).

- Build: `//maps:katabatic_t2_ubdmap_gen` bakes `t2_katabatic_source/t2_katabatic.json` with `map_compile --refine 8` (`maps/BUILD.bazel` lines 51–57). `katabatic_t2` has no source of its own. `classic_maps_test` `ClassicPair{"katabatic_t2", "t2_katabatic", 8}` asserts the same structures (`src/unbound/world/classic_maps_test.cc` line ~428; the 4th field `same_structures` defaults true).
- Manifest: `cell_size_mm` 8000, one layer `t2_katabatic_layer0.png`, `rotate_quarter_turns` 3, so world (x, y) = manifest (y, −x). There are 1320 baked structures: 1314 boxes, 6 frustums, 2 flag stands. There are 30 regions, all void `z_span` 8 m squares: the converter's `emptySquares` holes, every one under one of the two main bases (T1 manifest x 436..500, y −196..−156; T2 x −460..−428, y 348..420). They are the base basements' terrain holes. Skybox `skybox/katabatic_sky.png`.
- Converter yaw = −(mission angle) for axis (0, 0, 1) and +angle for (0, 0, −1) (`maps/tools/t2_to_source.py` `t2_yaw`). Manifest = mission position + (140, −4) m (probe `kata-t2-1` SANITY: both flags at sbunk2-local (3.016, −24.168), dz 3.000). Interior frames (manifest mm, converter yaw °; frame z = instance z):

| interior | team 1 centre, z, yaw | team 2 centre, z, yaw |
|---|---|---|
| `sbunk2` (main base) | (487539, −174518), 93036, −89.9544 | (−435345, 356355), 86545.5, −179.909 |
| `svpad` (vehicle pad) | (391987, −246184), 78101.3, 30.3667 | (−465436, 534968), 77354, −115.92 |
| `stowr6` (side tower) | (296976, −274011), 97879.3, −68.7549 | (−354498, 581022), 106448, −33.2315 |
| flag stand (objective, unchanged) | (463373, −177553), 96036 | (−438399.1476877343, 380518.58754203335), 89545.5 |

- Copies are identical in local frames: probe `kata-t2-1` DIFF (2 m height maps, cells off by more than one 2 m code): sbunk2 3 of 4900, svpad 44 of 1600, stowr6 10 of 1600. Structure counts in the local window |u|, |v| ≤ 70 m (sbunk2) or 40 m (others), z −20..120: sbunk2 285 / 285, svpad 45 / 43, stowr6 43 / 43, smisc3 1 / 1.
- `sbunk2` (team 1 local, z relative to the instance):
  - plate top +3.0 (the flag stands on it);
  - two buildings point-symmetric about the flag, each a wall block +3..+10 under a roof tapered box +10..+20. The north roof is centred (3.5, −0.1) with half (14.5, 16.6, 5) and `top_inset_mm` [10000, 0, 4610, 5000]: 45° on −u, vertical on +u, the two y sides unequal. The south roof (2.5, −48) is its image;
  - a porch deck +10..+11 at u 18..26, v −10..10 on posts;
  - the lower floor open toward +u under the porch (probe `kata-t2-2` slice z +4.5: the west wall is continuous, the east side only thin posts at u 24–25, with the widest gap at v −2..+3);
  - a basement down to −13/−18 in the terrain holes;
  - the plate outline stair-stepped in 2 m voxels (probe `kata-t2-1` MAP TOP sbunk2).
- `svpad` (team 1 local):
  - deck boxes (0, −14) half (21150, 27000, 2000) and (0, 19) half (21150, 6000, 2000), both z −2..+2 with `top_inset_mm` [400, 400, 0, 0];
  - the front ramp as 8 stepped boxes, v 25..39.75, down to −1.25;
  - feet under the deck corners;
  - side rails at u ±20 with three teeth each (posts at v 5.88, −2, −10, top +5);
  - a back wall at v −40;
  - assorted voxel corner pieces.
- `stowr6` (team 1 local):
  - a column to +51;
  - platform box (0, −0.25, 51.5) half (7000, 10750, 500);
  - over it, at +52..+55: a disc frustum at u −5.58 (radius 9.96, +52..+54) and stepped boxes on +u (u 7.5 / 11.5 / 13.75), with railing stubs at ±11 and ±13.75;
  - a walled room +54..+62 and a roof tapered box +62..+71.5.
  The 17 pieces whose centre z lies in [51.4, 54.6] are listed in the probe/source listing: the platform, the disc, the 3 stepped boxes, 6 railing stubs, 6 inner stubs.
- Raw terrain around the planned plate outline, relative to the plate top (probe `kata-t2-3`, every edge, offsets 0..10 m outward):
  - the lowest values at offset 6 m are −8.65 (T2 south edge e4) and −8.11 (T1 east edge e5); the lowest at 8 m is −10.43;
  - on the south and east edges the ground falls 0.5–0.8 m per metre, so a 45° bevel alone never meets it within 8 m;
  - on the north-east edges the terrain rises above the plate top: T2 edge e8 +5.9..+12.1 at offset 0, edge e9 up to +11.4;
  - inside the outline the terrain stands above the plate top on 151 (T1) / 582 (T2) of 4788 1 m cells;
  - along the tunnel line the maximum is −2.46 (T1) / +2.91 (T2).
- Vehicle-pad ramp ground (probe `kata-t2-3`, relative to the pad instance z): at v 41 over u −10..10, −1.51..−1.07 (T1) and −1.10..−0.34 (T2). Along u 0 from v 25 to 45: T1 +0.77 falling to −1.57, T2 −0.62 to −1.09.
- Suit window numbers (probe `kata-t2-1` part B, every suit, every weapon fitting k_weapon_1..4 and the arm slot as a weapon, level aim, heights above the feet):
  - the lowest muzzle or launch-check point is 1.414 m (light, pistol), the highest 2.256 m (heavy, chaingun S on the arm slot; mortar 2.255);
  - the light capsule is 1.8 m tall (`unbound/common/suit/suits.hpp` lines 35–36);
  - the launch check runs from `launchSafePoint` (`src/unbound/physics/launch_clearance.hpp` line 27), which is clamped into [r, h − r] on the axis, and is included in those extremes.
- Tests that load `maps/katabatic_t2.ubdmap` today (`bazel query 'rdeps(//..., //maps:katabatic_t2_ubdmap)'`, 12 tests):
  - `//src/unbound/app:structure_grid_overlays_test`, `//src/unbound/client:remote_projectile_reconstructor_grid_test`;
  - `//src/unbound/physics:grapple_step_test`, `:structure_grid_clearance_smoke_test`, `:structure_grid_smoke_test`, `:surface_contact_test`;
  - `//src/unbound/preview:structure_grid_preview_test`;
  - `//src/unbound/render:terrain_mesh_test`, `:terrain_shipped_faces_test`;
  - `//src/unbound/world:classic_maps_test`, `:map_flag_modes_test`, `:refined_maps_test`.
  The grid tests pick `testing::highestPlainBox` (`src/unbound/testing/structure_fixtures.hpp` line 25) or the highest broad plain box. Those boxes sit in the central villages (stowr4 tops reach +39 m over instances at 158.6 / 169.7 m, above every base, pad or tower piece), which this plan does not touch.

## Design

### Frames (used everywhere below)

- **Base frame B**: origin at the team's flag stand (manifest x, y in the table above; z = flag z = plate top). Axes are sbunk2's local axes (yaw −89.9544° T1, −179.909° T2). A B point (x, y, z) m maps to manifest `F + Rz(yaw)·(x, y)` (mm) and `z_flag + z`. A piece's `yaw_deg` is `yaw + piece yaw`. B coordinates relate to sbunk2-local by (u, v, z_inst) = (x + 3.016, y − 24.168, z + 3.0).
- **Point symmetry**: the base is symmetric under P(x, y) = (−x, −y), piece yaw + 180°, insets and cuts unchanged in the piece frame. The tables give the north half (y > 0); the generator emits each north piece and its P image. Plate edges and fence come in P pairs as listed.
- **Pad frame**: the `svpad` instance (table), z relative to the instance z. **Tower frame**: the `stowr6` instance, likewise.
- The generator places each authored piece by these frames for both teams. Nothing is authored per team.

### 1. Generator `maps/katabatic_t2_source/gen_katabatic_t2.py`

Inputs, located relative to the script (`os.path.dirname(os.path.abspath(__file__))/../t2_katabatic_source/`): `t2_katabatic.json`, `t2_katabatic_layer0.png`, `skybox/katabatic_sky.png`. Outputs into the script's own folder:
- `katabatic_t2.json` = `json.dumps(manifest, indent=2) + "\n"`;
- `katabatic_t2_layer0.png` (the input PNG's bytes unchanged);
- `skybox/katabatic_sky.png` (bytes unchanged).

`--check` regenerates in memory and exits 1 naming the first output that differs, as `maps/ubd_stalactite_source/gen_stalactite.py` `main` does. Without `--check` it writes and exits 0. It prints one summary line: `katabatic_t2: removed base B1/B2, pad P1/P2, tower W1/W2, regions R; added N`.

Manifest:
- a copy of the input with `"name": "katabatic_t2"` and `"refine": 8` as the first two keys, in that order;
- `layers[0].heightmap` = `"katabatic_t2_layer0.png"`;
- `regions` = `[]`;
- `structures` edited as below. Every other key and value is carried unchanged, in its order.

Structure edit:
- **Remove** (every rule on the input list, by centre, transformed into the named frame; local yaw = piece `yaw_deg` − frame yaw, wrapped to (−180, 180]):
  - base: within sbunk2's frame, |u| ≤ 70 m, |v| ≤ 70 m, z_inst ∈ [−20, 120] m, local yaw within 0.01° of 0. Assert 285 per team;
  - pad: within svpad's frame, |u| ≤ 40, |v| ≤ 40, z ∈ [−20, 120]. Assert 45 (T1) and 43 (T2);
  - tower: within stowr6's frame, |u| ≤ 40, |v| ≤ 40 and centre z ∈ [51.4, 54.6] m. Assert 17 (T1). Print T2's count; it must be ≥ 10, else exit 1;
  - all 30 regions. Assert 30, and that each region's first point lies within 70 m (plan distance) of a base frame origin.
- Kept structures stay in input order. Authored pieces are appended after them: team 1 base, team 2 base, team 1 pad, team 2 pad, team 1 tower, team 2 tower. Within a group, each north piece is immediately followed by its P image.
- Every authored piece carries `"ground_relative": false`. Centres and half extents are rounded to 0.001 mm; yaws to 1e-6°.
- Pieces with `"carve_terrain": true` are named below. No other piece carves.

### 2. Main base (frame B; north half listed, the generator adds each P image)

**Plate outline** (counter-clockwise; the flat top at z 0):
A (−21, 48) → E′ (−21, −2) → D′ (−31, −12) → C′ (−31, −40) → B′ (−23, −48) → A′ (21, −48) → E (21, 2) → D (31, 12) → C (31, 40) → B (23, 48) → A.

The ten edges:
- e0 A–E′ and its image e5 A′–E;
- e1 E′–D′ and e6 E–D;
- e2 D′–C′ and e7 D–C;
- e3 C′–B′ and e8 C–B;
- e4 B′–A′ and e9 B–A.

E and E′ are reflex (inner) corners; the other 8 are convex. Each edge is a 45° diagonal or straight on the axes, replacing the 2 m staircase.

**Plate core** (solid from z −14 to 0 over the whole outline; every core piece `carve_terrain: true`, `carve_bottom_mm` 0, so the terrain inside the outline goes from −14 up):

| piece | footprint (B, m) | z | notes |
|---|---|---|---|
| C0 | x −21..21, y −48..48 | −14..0 | one box, symmetric itself (emit once); cuts below |
| W1 | x 21..31, y 12..40 | −14..0 | east wing; image is the west wing |
| W2 | x 21..23, y 40..48 | −14..0 | image x −23..−21, y −48..−40 |
| W3 | box yawed 45°: one long side on E–D (length 14.142), 7.071 deep inward | −14..0 | covers triangle E, D, (21, 12) |
| W4 | box yawed −45°: one long side on C–B (length 11.314), 5.657 deep inward | −14..0 | covers triangle C, B, (23, 40) |

C0 `cuts` (box-local = B here, C0 centred (0, 0, −7)):
- tunnel x −2..2, y −28..28, z −4.5..−1.0;
- north ramp hole x −2..2, y 20..28, z −4.5..+0.5;
- south ramp hole x −2..2, y −28..−20, z −4.5..+0.5.

**Bevel and skirt** (every edge, as yawed boxes; local +x along the edge, outward offset o measured from the edge):
- bevel strip: o −1..6 at its bottom z −6, top z 0, `top_inset_mm` 6000 on the outward side and 0 on the other three, so the top covers o −1..0. This gives a 45° bevel from the edge down to z −6 at o 6;
- skirt strip: o −1..6, z −14..−6, no inset;
- at each of the 8 convex corners: a frustum at the corner, z −6..0, `radius_mm` 6000, `top_radius_mm` 0 (a 45° cone), and a frustum z −14..−6, radius 6000 = top radius. The bevel and skirt turn round each convex corner on a quarter-round. The two reflex corners need nothing (the strips overlap there).
- Each strip spans its edge from vertex to vertex.

Bevel, skirt and corner pieces do not carve. On the north and north-east edges the hill stands above the plate (Current state). The core's carve cuts the hill back to the outline, so the bevel there is buried and a terrain face rises behind the fence; that is accepted.

**Fence**: per edge one box with local +x along the edge, o −0.5..0 (outer face on the edge), z 0..1, from vertex to vertex. That is ten boxes (five north, their images), all the same section: 0.5 m thick, 1 m tall, closed all round.

**North building** (B; all pieces plain axis boxes unless stated; image = south building):

| piece | definition |
|---|---|
| body | box x −14..15, y 7.5..40.5, z 0..7; `cuts` (box-local converted from these B ranges): lower room x −12.5..13.5, y 9..39, z 0..6; drop hole x −1.5..2.5, y 32.5..36.5, z 6..7; door x 13..16, y 21..27, z 0..3.5 |
| roof | box x −14..15, y 7.5..40.5, z 7..17, `top_inset_mm` [10000, 0, 4610, 4610] ([neg_x, pos_x, neg_y, pos_y]); top face x −4..15, y 12.11..35.89; `cuts`: upper room x −8..13.5, y 11..37, z 7..12; entry x −17..−7, y 22..26, z 7..10.5; window x 12..17, y 20..28, z 8.25..9.42 |
| ramp | wedge footprint x −2..2, y 20..28, z −4.5..0, rising toward +y (wedge local +x = B +y, i.e. piece yaw 90°) |
| porch roof | box x 15..23, y 14..34, z 7..8 |
| porch posts | boxes x 22..23, y 14..15 and x 22..23, y 33..34, both z 0..7 |

What this makes:
- **Lower room**: 26 × 30 × 6 m on the plate. Entered through the door, 6 m wide and 3.5 m tall, in the +x wall under the porch (today's entrance side; the south building's is on −x by symmetry).
- **Ramp hole**: in the lower room's centre (room centre (0.5, 24), hole centre (0, 24)). The ramp falls 4.5 m over 8 m (29.4°, walkable: `k_walk_support_cos` 0.5 allows 60°, `unbound/kinematics/tuning.hpp` line 48) toward the flag into the tunnel. The tunnel runs straight under the flag at floor −4.5 with ceiling −1.0 (clear 3.5 × 4 m). It rises by the image ramp into the south lower room. The flag stand keeps 1 m of plate under it.
- **Upper room**: 21.5 × 26 × 5 m inside the roof (floor z 7 = body top). Every cut plane lies strictly inside the roof's sloped sides over its band: room x −8 vs the 45° side at −9 at z 12; y 11 / 37 vs 9.81 / 38.19 at z 12; entry y 22 / 26 vs 9.11 / 38.89 at z 10.5. That is the `expandBoxCuts` rule (`src/unbound/world/map_compile_lib.hpp` lines 766–795).
- **Entry**: 4 m wide and 3.5 m tall, cut through the 45° roof face on −x (the "more sloped part"). Its sill is the roof's foot edge at z 7.
- **Drop hole**: 4 × 4 m in the upper floor, centred in x, 0.5 m from the upper room's far wall (y 37, the wall furthest from the flag). It lands in the lower room at y 32.5..36.5, clear of the ramp hole (y 20..28).
- **Window**: in the vertical +x wall across from the entry, 8 m wide, z 8.25..9.42, i.e. 1.25..2.42 m above the upper floor. It is 1.17 m tall, 0.63 m less than the light capsule (1.8 m), so no suit fits through. It spans every suit's muzzle and launch-check height, 1.414..2.256 m, with 0.164 m to spare at both ends. Rounds leaving at the lowest muzzle (z 8.414) pass 0.41 m over the porch roof (top z 8).
- **Roof**: symmetric in y (4610 both sides, today 4610 / 5000), 45° on −x, vertical on +x. No chimney or roof details.

### 3. Vehicle pad (pad frame, z relative to the instance)

| piece | definition |
|---|---|
| deck | box u −21.15..21.15, v −41..25, z −2..2, `top_inset_mm` [400, 400, 0, 0] (top u ±20.75) |
| feet | four boxes 4 × 4 m centred (±9, 11) and (±9, −27), z −8..−2 |
| ramp | one wedge u −10..10, v 25..41, z −2.5..2, rising toward −v (wedge local +x = pad −v: piece yaw −90°) |
| side rails | boxes u 19.25..20.75 and −20.75..−19.25, v −39..9, z 2..4 |
| back wall | box u −20.75..20.75, v −41..−39, z 2..4 |
| teeth | three per rail: boxes 1.5 (u, centred on the rail) × 2 (v) × 1 m, z 4..5, centred v 5.88, −2, −10 |

Ramp: 4.5 m over 16 m (15.7°). Its low end at v 41, z −2.5, lies under the ground there (−1.51..−0.34). At v 25..29 the ground (≤ +0.77) lies under the ramp surface (≥ +0.875 at v 29, so the ramp is not buried mid-way).

### 4. Side tower (tower frame)

| piece | definition |
|---|---|
| top deck | box u −7..7, v −11..10.5, z 51..54 |
| balcony +u | frustum centre (7.0, −0.25), z 52..54, radius 10750 = top radius |
| balcony −u | frustum centre (−7.0, −0.25), z 52..54, radius 10750 = top radius |

Each balcony is a half disc as wide as the deck (radius = the deck's half width 10.75 m), its inner half inside the deck, flush with the deck top at 54. The room walls above (kept, from z 54) stand on the deck. The column below (kept) ends at 51.

### 5. `maps/BUILD.bazel`

- `katabatic_t2_ubdmap_gen`: `srcs = glob(["katabatic_t2_source/**"])`, `cmd = "$(location //src/unbound/world:map_compile) $(location katabatic_t2_source/katabatic_t2.json) $@"` (no `--refine`; the manifest carries `"refine": 8`).
- New `py_test` `katabatic_t2_gen_check_test`, shaped like `stalactite_gen_check_test` (lines 547–554):
  - `srcs` and `main` the generator, `args = ["--check"]`, `legacy_create_init = False`;
  - `data` = `glob(["katabatic_t2_source/katabatic_t2*", "katabatic_t2_source/skybox/**"])` plus `t2_katabatic_source/t2_katabatic.json`, `t2_katabatic_source/t2_katabatic_layer0.png`, `t2_katabatic_source/skybox/katabatic_sky.png`.
- `widened_spawn_manifests`: add `katabatic_t2_source/katabatic_t2.json` and `katabatic_t2_source/katabatic_t2_layer0.png`. The comment "The 24 two-team manifests" becomes 25. The spawn zones are copied unchanged, so `--check` passes.
- Add `katabatic_t2` / `katabatic_t2_source/` to the comment lists of defaults with their own source (lines ~38–42, ~110–114, ~787–790). The comment above `katabatic_t2_ubdmap_gen` says it is generated by `katabatic_t2_source/gen_katabatic_t2.py` from the classic source.

### 6. `maps/tools/README.md`

- In the pack text (lines ~101–102), `katabatic_t2` no longer bakes its `t2_` source with `--refine 8`. It has its own generated source.
- New bullet under "Hand-edited content", after `dangerous_crossing_t2`: "`katabatic_t2` has its own source, `maps/katabatic_t2_source/`, generated from `t2_katabatic` by `gen_katabatic_t2.py` (`--check` in `//maps:katabatic_t2_gen_check_test`; rerun it after a reconversion of `t2_katabatic`). It contains:
  - each main base as a diagonal-cut plate bevelled 45° on a straight skirt, with a uniform 1 m fence;
  - two point-symmetric buildings, each with a lower room entered under its porch and an upper room in a symmetric roof, reached by an entry in the roof's 45° face, with a window that every suit can shoot through but not pass and a drop hole into the lower room;
  - one tunnel under the flag from ramp hole to ramp hole;
  - the vehicle pads with one ramp, plain rails with three teeth and a back wall;
  - the side towers with a top deck and two half-disc balconies.
  The terrain holes under the bases are gone. A reconversion of `t2_katabatic` reaches it only through the generator."

### Public API sketch

No C++ API change. The contract is the baked `maps/katabatic_t2.ubdmap`, read through `loadMap`, `structureContainsPoint`, `sampleGround` (`src/unbound/world/map_data.hpp`, `structure_contains.hpp`) and `flagStandObjectives`. Points are given in the frames of "Frames": B per team (origin and yaw from the table, z relative to the flag z), the pad frame, the tower frame; world = (manifest y, −manifest x). Relations the tester pins, each for both teams, and for the base also for the P image (−x, −y) of every point:
- **Plate top**: solid at z −0.1 and open at z +0.1 at (0, ±10), (±25, 30) (wing), (±18, ±45) and (0, 0) (flag spot).
- **Bevel**: at the midpoint of each of the ten edges, and at the quarter points of e0, e2, e4, e5, e7, e9, the point at outward offset e ∈ {1.5, 3, 4.5} is solid at z −e − 0.1 and open at z −e + 0.1, except where the terrain there is above −e + 0.1 (skip such a sample).
- **Skirt**: at each edge midpoint, solid at offset 5.9 for every z in [−13.9, −6.1] (step 1 m).
- **Corner**: open at offset 6.1 straight out from each convex corner (along the corner's bisector) at z −5.9; solid at offset 2.9, z −3.1.
- **Fence**: at each edge midpoint, solid at offset −0.25, z 0.5; open at offset −0.75, z 0.5 (just inside); open at offset −0.25, z 1.1.
- **Lower room** (north; images south): open at (0.5, 15, 1), (−12, 10, 5.9), (13, 38, 5.9); solid at (0.5, 15, 6.5) (slab); solid at (14, 15, 2) and open at (14, 24, 2) (door); open at (14, 24, 3.4), solid at (14, 24, 3.6); open from (13, 24, 1) to (17, 24, 1) (straight out through the door).
- **Ramp and tunnel**: the ramp surface z_r(y) = −4.5 + 4.5 (y − 20) / 8 for y ∈ [20, 28]. At (0, y) for y ∈ {21, 24, 27}: solid at z_r(y) − 0.1, open at z_r(y) + 0.1 … + 2.3. Tunnel: open at (0, y, −4.4 … −1.1) for y ∈ {−19, 0, 19}; solid at (0, y, −0.9) and (0, y, −4.6); solid at (±2.1, 0, −2.5). Flag support: solid at (0, 0, −0.5).
- **Drop hole and upper room**: open at (0.5, 34.5, 6.5) (through the slab); solid at (0.5, 31.5, 6.5). Open at (0.5, 24, 7.5 … 11.9); solid at (0.5, 24, 12.1).
- **Entry**: open at (−12, 24, 8), (−9, 24, 10.4); solid at (−12, 21.5, 8) and (−11, 24, 10.6) (roof face above the entry).
- **Roof face**: off the entry (y 15) the −x face lies at x = −14 + (z − 7) for z ∈ [7, 17]: solid 0.1 inside, open 0.1 outside, at z 9, 13, 16.
- **Window**: open at (14, y, z) for y ∈ {20.5, 24, 27.5}, z ∈ {8.35, 9.32}; solid at (14, 24, 8.15) and (14, 24, 9.52); solid at (14, 19.5, 9) and (14, 28.5, 9). For every suit, `suitCapsule(t)` total height > window height (9.42 − 8.25).
- **Window shot**: the window's vertical span [8.25, 9.42] contains floor (7) + [lo, hi] with 0.1 m to spare, where lo and hi are the minimum and maximum, over every suit and every weapon that fits slot k_weapon_1..4 (non-melee) or the arm slot as a weapon (`armItemForWeapon(w) == ArmItem::k_weapon`), of the `muzzlePoint` height and its `launchSafePoint`-clamped height above the feet at level aim, through `muzzlePoint` (`unbound/kinematics/weapon_pose.hpp` line 688) on a state built as in `src/unbound/physics/weapon_pose_test.cc` `makeState`.
- **Porch**: solid at (19, 24, 7.5), open at (19, 24, 8.1) and (19, 24, 6.9).
- **Pad**: deck top flat: solid at z 1.9 and open at z 2.1 at (0, 0), (−18, −35), (18, 20). Ramp surface z_p(v) = 2 − 4.5 (v − 25) / 16 for v ∈ [25, 41]; at u ∈ {−9, 0, 9}, v ∈ {27, 33, 39}: solid at z_p − 0.1, open at z_p + 0.1. `sampleGround` at (u, 41) for u ∈ [−10, 10] step 1 is above −2.5. Rails: solid at (±20, −20, 3.9), open at (±20, −20, 4.1) and (±20, −10, 5.1); teeth solid at (±20, v, 4.9) for v ∈ {5.88, −2, −10}, open at (±20, −6, 4.5); back wall solid at (0, −40, 3.9).
- **Tower**: solid at (0, 0, 52) (deck); balconies solid at (±16, −0.25, 53.9) and open at (±16, −0.25, 54.1); open at (±17.9, −0.25, 53) (past the radius); open at (±14, ±8, 53) (distance 10.9 m from the disc centre, outside both disc and deck).
- **Removed**:
  - no structure at the old basement: sbunk2-local (−24, 0, −13.25) and (4, −53, −13.25), each converted to B by (x, y, z) = (u − 3.016, v + 24.168, z_inst − 3.0), both teams;
  - none at the old porch post (B (21.5, 32.2, 1.5) is open);
  - none above the new pad ramp surface where the old steps stood (pad (0, 37.4, −0.5) is open, z_p(37.4) = −1.49);
  - none at the old −u railing stub (tower (−13.75, 3, 54.5) is open).
- **Map-level**: `regions` empty in the baked map; two flag stands at the classic's positions; spawn zones vertex-equal to `t2_katabatic`'s.

### Blast radius

- No header or C++ change by the coder. `//maps:katabatic_t2_ubdmap` has 12 dependent tests (Current state) plus the new `katabatic_t2_test` and the gen check.
- Files (coder):
  - `maps/katabatic_t2_source/gen_katabatic_t2.py` (new);
  - `maps/katabatic_t2_source/katabatic_t2.json`, `katabatic_t2_layer0.png`, `skybox/katabatic_sky.png` (generated, new);
  - `maps/BUILD.bazel`;
  - `maps/tools/README.md`.
- Files (tester):
  - `src/unbound/world/katabatic_t2_test.cc` (new) and its `cc_test` in `src/unbound/world/BUILD.bazel` (data `//maps:katabatic_t2_ubdmap`; deps as `katabatic_ta_test` plus, for the window-shot relation, the deps of `//src/unbound/physics:weapon_pose_test`). If the physics deps break `scripts/dependency_rules.txt` for `world`, the window-shot relation goes into a separate `cc_test` under `src/unbound/physics/`;
  - `src/unbound/world/classic_maps_test.cc`: `ClassicPair{"katabatic_t2", "t2_katabatic", 8, false}` and the comment listing the hand-edited defaults.
- About 6 coder files, 1 module (maps), roughly 90–110 coder turns.

### Derived data

- `maps/katabatic_t2.ubdmap` (build product; `cp -f bazel-bin/maps/*.ubdmap maps/` for `./play`).
- The 12 dependent tests must pass unchanged. The grid tests' chosen boxes lie in the untouched villages; structure indices shift, and the tests look them up by rule, not by index.
- `ClassicPairTest/katabatic_t2`: `same_structures` false (tester). Terrain, objectives and spawn zones still match.
- `widen_spawn_zones.py --check` now covers the new manifest (unchanged zones).
- `docs/status/maps.md` (the defaults list and the hand-edited exceptions) and `docs/STATUS.md`: the orchestrator updates them when the plan lands.
- No kernel hash, snapshot version, hold table or layout touched. No regions remain on `katabatic_t2`.

## Acceptance criteria

- `python3 maps/katabatic_t2_source/gen_katabatic_t2.py --check` exits 0 on the committed outputs. `bazel test //maps:katabatic_t2_gen_check_test` passes.
- The generator's summary line reports base 285/285, pad 45/43, tower 17/T2-count, regions 30. The commit message quotes the line.
- The generated JSON's first keys are `"name": "katabatic_t2"`, `"refine": 8`. `layers[0].heightmap` is `katabatic_t2_layer0.png`. `regions` is empty. The two PNGs are byte-identical to their `t2_katabatic_source` originals.
- Every piece of Design 2–4 exists for both teams at the frames given (the tester's relations hold for team 1, team 2 and every P image).
- `maps/BUILD.bazel` and `maps/tools/README.md` carry Design 5 and 6.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

From the API sketch, each relation for both teams and, in the base, for the P image of every point:
- `katabatic_t2_test`: plate top, bevel (samples whose terrain lies above the bevel surface are skipped, and the test counts the samples taken: at least 20 per team), skirt, corner, fence, lower room and door, ramp, tunnel and flag support, drop hole, upper room, entry, roof face, window, porch, pad, tower, removed, map-level.
- **Window shot**: computes lo and hi over the suits and weapons as stated (do not hard-code 1.414 / 2.256). Asserts window bottom ≤ floor + lo − 0.1, window top ≥ floor + hi + 0.1, and window height < `suitCapsule(t)` height for each suit. The window bottom and top come from solid/open probes at 0.05 m steps in the wall (x 14, y 24), not from constants.
- **Boundaries**: every solid/open pair sits 0.1 m on either side of the face it pins. The bevel e lies strictly inside (0, 6).
- `classic_maps_test`: the katabatic_t2 pair with `same_structures` false. `ClassicMapsTest/katabatic_t2` (outlines, objectives, spawn zones, structures inside the map) and `ClassicFlagReachTest/katabatic_t2` pass.
- **Not to test**: structure counts or indices in the baked map, JSON key order beyond the first two keys, exact inset values beyond the relations, the generator's printed counts (the reviewer reads them in the commit), colours.
- **Smoke**: the 12 existing dependents load the new map and pass (`tools/run_tests.sh`).

## Playtest steps

- P-MAP-112 Katabatic T2 base, pad and tower (`bazel build //...`, `cp -f bazel-bin/maps/*.ubdmap maps/`, `./play --host`, `/force map katabatic_t2`, CTF, `bots 0`, 3D, 1280x720; light suit, then heavy):
  - **Base from above**, both teams: a plate with straight and 45° edges, bevelled into the snow, a skirt showing on the downhill south and east sides, a thin even fence all round, two equal buildings with clean roofs. Wrong: a stair-stepped edge, a floating plate edge, fence pieces of different thickness, a roof with chimneys or steps. Over-corrected: a skirt more than about 3 m tall anywhere, or a terrain face behind the north fence that hides the buildings from the field.
  - **Lower room**: walk in under the porch through the door. The room is empty except the ramp hole in its centre. Walk down the ramp, along the tunnel under the flag, and up into the other building. Wrong: snagging on the ramp, a heavy scraping the tunnel ceiling, light from terrain gaps in the tunnel.
  - **Upper room**: jet to the entry in the 45° roof face and walk in. At the far wall the drop hole lets you fall into the lower room. Jet back up through it with the heavy. Wrong: an entry you cannot walk into from its sill, a hole a heavy cannot jet up through.
  - **Window**, each suit: stand at the window and fire straight out with every slot, the heavy's large weapon and the arm-slot weapon included. Every shot leaves. Try to jet or jump through: impossible. Wrong: a shot exploding on the sill or the lintel. Over-corrected: a window tall enough that a light slips through.
  - **Vehicle pad**: one smooth ramp from the snow onto the deck, rails with three teeth each side, a back wall, no voxel steps.
  - **Side tower**: a half-round balcony on each side of the top deck, flush with it. Wrong: a step between deck and balcony, leftover stubs.

## Sequencing

1. Generator skeleton: frames, the remove rules with their asserts, outputs and `--check`; manifest copy with name, refine, heightmap and regions `[]`, and the structure removal only. Run it and commit the outputs and the BUILD changes of Design 5. The tree is green: the bases are missing, but `ClassicFlagReachTest` needs a structure under each flag, so step 1 already emits the plate core C0 (no cuts) and its carve.
2. Plate: wings, bevel and skirt strips, corner frustums, fence; regenerate.
3. Buildings: body, roof, cuts, ramps, C0's tunnel and ramp-hole cuts, porch; regenerate.
4. Pad (Design 3) and tower (Design 4); regenerate.
5. README (Design 6).

Each step regenerates the outputs and commits them with the generator, so `--check` holds at every commit. This plan edits only `maps/`, so it runs in parallel with any plan outside `maps/BUILD.bazel` and `maps/tools/README.md`. Part 2 (villages) extends the same generator and runs after this one.

## Out of scope / follow-ups

- **Part 2, `PLAN-kata-t2-villages`** (next): the central villages (`stowr4`, both teams), bullets 141006, 141009, 141035, 141053, 141100, 141124 and 141146:
  - plain block houses with plain deck bridges;
  - a cross deck plus triangular connectors without artefact holes;
  - one simple pillar per support (a wedge from the upper deck to a plain base box);
  - roofs as one symmetric frustum with the three inside-corner boxes;
  - the asymmetric outer detail removed.
  It extends `gen_katabatic_t2.py` with a remove rule and authored pieces in the stowr4 frame (team 1 (−100494, −74229), z 158626, yaw −132.536; team 2 (186597.2, 300809), z 169664, yaw 44.6907). The grid tests' highest plain box lives there, so part 2 rechecks them.
- `smisc3` (one box) and the rocks and spires stay as converted.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++ API; relations given.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results (`kata-t2-1`, `kata-t2-2`, `kata-t2-3`) with passed sanity lines; derived data is listed.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared header touched; the plan fits the size limit.
- [x] Simulation invariants untouched (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
