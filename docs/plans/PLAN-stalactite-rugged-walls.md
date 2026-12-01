# PLAN-stalactite-rugged-walls: ubd_stalactite rugged gangway lips, spurred walls, cliff bands, plateau stone ring and gates

Status: ready
Pair: art-ultra (recommended: the result is judged by how the walls, ring and gates look; every geometric rule is written down, so `normal` also works if the developer prefers)
Backlog source: docs/backlog/map-improvements-stalactite-pt2.md
Concept sources: none (map art; no guidance row covers ubd_stalactite; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The draft:

> * the gangways all around are too straight, make the outline a bit more rugged/natural looking.
> * the slopes down from the gangways are too uniform, look at how the classic maps model very steep hills and apply similar shapes; we may also apply some cliffs (unstructured terrain)
> * central plateau gets a ring of lying rocks (maybe 1m above ground) around its edge (except where the entries are, there use appropriately sized (large) stone-henge like gates)

The cave's perimeter today reads as a machined trench: a 10 m flat band with a ruler-straight lip and one planar 72° face, about 250 m tall, all round. This plan gives the lip a wandering outline and the face the spur-and-gully texture of classic steep hills, measured off the classic heightmaps. It adds two cliff bands per half, a low ring of lying stones round the plateau, and trilithon gates at its six entries. The plateau then reads as a place, entered through gates.

Decisions taken with the developer (planning session):
- Only the gangway's inner lip becomes rugged. The cave wall behind the gangway, the gangway centrelines (275 m) and the spawn zones stay.
- The slopes take the classic texture (spur and gully spacing, how far the downhill direction swings along a contour). They keep about today's steepness, because the cave has no room for 45° hills. Cliff features add rock bands.
- Ring stones are closed on foot: the gaps between stones are narrower than the light suit, so only the gates are walk-through.
- Each gate is sized to its way: opening = the way's band + 4 m.

## Scope

- In:
  1. Gangway lip: each gangway's flat band reaches a varying distance into the cave (rugged inner outline), faded out where another way runs close below.
  2. Gangway wall: the face below each gangway falls at a varying angle with spurs that grow downward (classic spacing and depth), faded out the same way. Floor only rises against today, never falls.
  3. Cliff bands: 2 cliff features per half on the gangway walls.
  4. Plateau ring: lying capsule stones round the plateau rim, closed on foot, between the gates.
  5. Gates: 6 trilithons (three boxes each), one at each plateau entry (ramp, spur and chute ends and their images).
  6. A new generator guard (the other ways' walked lines are untouched), the extended contract in the generator's docstring, and regenerated outputs.
- Out (non-goals):
  - The cave outline, the bastions, the serpentine block, the ramp, chute and spur geometry, the bowls (ISSUE 26-11-30-18 stays open), the ceiling rules, stalactites and crystals: unchanged rules. Their outputs may shift only through the floor they read.
  - The minimap (ISSUE 26-11-29-08 stays open).
  - Any C++ change outside the stalactite map test. No feature-mesh or renderer work.

## Current state

All in `maps/ubd_stalactite_source/gen_stalactite.py` (stdlib Python, 1258 lines). The contract lives in its module docstring, `--check` runs in `//maps:stalactite_gen_check_test` (about 30 s today) and the map is pinned by `src/unbound/world/stalactite_map_test.cc`. Status: `docs/status/maps.md`, the `ubd_stalactite` bullet.

- `paths()` returns the south half's paths as `(name, verts [(x, y, z, bank)], w, tan_a)`. The gangways are `west_gangway`, two vertices (-56, -425) -> (-380, -425), and `east_gangway`: (150, -425) -> (380, -425), a 36-step arc of radius 45 about (380, -380), (425, -45), an arc about (380, -45), then (289, 0). Both are at 275 m with bank 0, w 5 and tan 72°. The others are `chute` (w 7.5, 60°), `ramp` (w 12.5, 50°) and `spur` (w 8, 55°). `image_path` maps the vertices to (-x, -y) in the same order.
- `raster_path(path, floor, way_mask)` rasters one path over the computed half (rows y <= 0):
  - top band: the nearest centreline point within w, at its height plus `b (d / w)^2`;
  - flank: the maximum over every segment's band rectangle and the two round end discs, falling at `tan_a` with distance (`za + dz tc + ba + db tc - rd tan_a`). Inside the top band only sources more than `PATH_FAR_M` (50 m) of arclength away count;
  - result: `floor = max(floor, value)`, and `way_mask` = 1 within w + 2 m.

  Arclength along the path is `s_at[k] + tc (s_at[k+1] - s_at[k])`.
- `floor_pre()`: bowls, then plateau and pool (`floor_plateau_and_pool`: 105 m inside `plateau_r(theta) = 125 + 4 cos(2 theta + 0.5) + 2.5 cos(4 theta + 1.1)`, a smoothstep cliff 85 m down over 30 m outside), then every path and its image (`raster_path`), then the serpentine and bastion blocks, then the 279 m patch, then `mirror` (point image of the computed half).
- `ceiling_base` dilates `floor + clearance` (5 m pool; 25 m over the way mask, bastion, serpentine and plateau; 15 m elsewhere) into vaults. It takes the maximum with the shape (310 m at the walls). `clamp_length` shortens every stalactite but the giant so the ceiling keeps the clearance. So the ceiling over the plateau (r <= `plateau_r`) and over the ways is at least 25 m above the floor.
- `manifest(features)` writes 2 overhang boxes, `features` (66 crystal features: 33 south, then their images), terrain paint, 6 spawn zones and 3 flag stands. There is no top-level `mirror` key.
- `build()` runs the guards: layer order, quantisation, ramp grade, crystal hosts, bowl, and sight lines (bastion pairs at most 1 %, spawn pairs at most 25 %, terrain only).
- Feature grammar (`src/unbound/world/map_compile_lib.hpp`, the `features` paragraph of `parseManifest`'s Doxygen):
  - a rock is either the capsule form (`center_mm`, `radius_mm`, `half_length_mm`, `tilt_deg`, `tilt_toward_deg`) or the `blocks` form (boxes with `yaw_deg`);
  - a cliff is `points_mm` (2 to 64 points), `half_width_mm` and `z_mm` [bottom, top], expanded to 2n - 1 blocks (a frustum per point, a box per segment);
  - features are drawn as surface-nets solids at 150 mm cells (`render/feature_mesh.hpp`, `k_feature_cell_mm`). Seated box bottoms are drawn flat 80 mm under the collision bottom.
- Example of trilithon features: `maps/ubdev_rock_garden_source/gen_rock_garden.py` `trilithon(k)`.
- Suit capsules (`unbound/common/suit/suits.hpp`): light radius 300 mm, height 1800; medium 500, 2000; heavy 700, 2200. Step-up is 150 mm (`src/unbound/physics/step_up.hpp` `k_step_height_mm`). Yaw: `uint16`, 0 faces +x, 16384 faces +y (`unbound/kinematics/steer.hpp` `steerViewForward`).
- `stalactite_map_test.cc`:
  - `StructuresObjectivesAndSpawnZonesPairUpAsPointImages` (line 323) also runs a dense solid-image grid around every `k_box` structure, with `structureRock` over all non-crystal structures. With the new gate and cliff boxes that loop grows about 15-fold in boxes and in structures scanned (see Test contract).
  - Crystal tests filter on `FeatureLook::k_crystal` and are unaffected by rock and cliff features.
  - `SmokeEverySuitWalksUpTheChuteToLevelOneWithin4500Ticks` (line 932) walks east from (125, 0) through the chute's plateau entry.
- Other tests that load the map read layers and flags only (`cutaway_smoke_test.cc`, `overview_terrain_test.cc`, `overview_surface_test.cc`, `top_surface_test.cc`, `spawn_zone_mesh_test.cc`, `terrain_shipped_faces_test.cc`). The cutaway smoke expects some features hidden (the ceiling crystals still are) and the flag supports kept (unchanged).
- Issues touched: none closed. ISSUE 26-11-29-08 (minimap) and 26-11-30-18 (bowl crests) stay.

## Design

Only `maps/ubd_stalactite_source/gen_stalactite.py` (code and docstring) and its four regenerated outputs change, plus a one-line `maps/BUILD.bazel` timeout. No new dependency edge. Frame, units and `ss`, `h`, `Noise` are the generator's own. All lengths are in m, angles in degrees.

### Measured classic hillsides (premise for items 1 and 2)

Probe `generated/probe/stalactite-slopes-2/` (BASE e51d346, cumulative with `-1`). It took steep cells (slope >= 35°) on t1_scarabrae, t1_rollercoaster, t2_katabatic, t2_scarabrae and ta_katabatic. Sanity lines passed: the stalactite east wall measured 72.0° and a 0.00° aspect swing.

| map | slope p50 / p90 | bottom / mid / top third | spur half-wavelength | aspect swing rms p50 | implied horizontal wiggle |
|---|---|---|---|---|---|
| t1_scarabrae | 43.1 / 54.3 | 42.5 / 44.9 / 44.3 | 59.1 m | 22.3° | 11.5 m |
| t1_rollercoaster | 41.3 / 49.4 | 41.0 / 42.7 / 41.3 | 43.9 m | 20.7° | 7.8 m |
| t2_katabatic | 50.2 / 64.3 | 48.0 / 52.5 / 52.7 | 35.7 m | 29.2° | 10.0 m |
| t2_scarabrae | 43.8 / 55.4 | 43.6 / 45.5 / 45.0 | 69.5 m | 16.7° | 9.7 m |
| ta_katabatic | 40.2 / 50.9 | 42.0 / 41.9 / 43.0 | 70.2 m | 18.4° | 10.9 m |

Read as decisions:
- No concave or convex profile: the thirds differ by under 5°, so the wall keeps a straight profile, varied per arclength.
- Spurs and gullies: wavelength 2 x median half-wavelength = 118 m. The wavelength-to-relief ratio varies 3-fold across the maps, so it is used unscaled. Spurs swing about +-10 m horizontally (median implied wiggle 10.0 m), so the spur offset spans 0 to 20 m.
- Steepness: classic hills are 40 to 50° (median). A 250 m drop at 45° would need 250 m of floor, which the cave does not have. The wall stays between 66° and 72°, so the floor only rises against today (see "Sight lines" below).
- Cliffs: 8 to 51 % of classic steep cells are at 50° or more (median 21 %), so steep terrain is classic. Cliff bands come as cliff features on the walls.

### Item 1 and 2: the gangway lip and wall (new `gangway_path` handling)

Notation for gangway k (0 = west, 1 = east; an image path uses its source's k and the same arclength s, since `image_path` keeps vertex order):
- s: arclength from the path's first vertex;
- q(s): the centreline point;
- n(s): the unit horizontal normal pointing into the cave (away from the outline);
- rd: a sample's distance outside the lip, as in `raster_path`'s flank (distance from the band rectangle, or from the end disc).

Noise:
- `N1(u, salt)`: 1D value noise in [0, 1], `i = floor(u)`, `h(i, 0, salt) + (h(i + 1, 0, salt) - h(i, 0, salt)) ss(u - i)`.
- `SPUR_k = Noise(81 + k, 12)`: the existing 2D class.

Rules:
- Clearance taper `tau_k(s)` in [0, 1]. Let K be the walked-line samples (1 m apart) of ramp, chute, spur and the serpentine strips, south and images. Each sample P carries:
  - z_P: its profile height (ramp: the ramp vertices' z; chute: `chute_z`; spur: its vertices; serpentine strip i: `serp_z` at y = -369 + 8 i, x in [40, 150]);
  - w_P: its half-width (12.5, 7.5, 8 and 4 m).
  - `cap_k(s) = min over P in K of [ |q(s) - P| - w_P - (275.5 - z_P) / tan 66° ] - 5`
  - `tau_k(s) = clamp(cap_k(s) / 30, 0, 1)`

  Computed at every metre of s and linearly interpolated between. Since `cap` is 1-Lipschitz in s, tau fades over at least 30 m.
- Lip half-width: `w_k(s) = 5 + tau_k(s) e_k(s)`, `e_k(s) = 10 (0.5 N1(s / 60, 41 + k) + 0.3 N1(s / 22, 51 + k) + 0.2 N1(s / 8, 61 + k))`, so e is in [0, 10] m. The top band (flat, 275 m, bank 0) is every sample whose nearest centreline point at s has d <= w_k(s). In the flank pass a segment's band rectangle uses `w_k` at the segment's own `tc` point, and an end disc uses `w_k` at that end.
- Wall angle: `alpha_k(s) = 72 - 6 tau_k(s) N1(s / 236, 71 + k)`, in [66, 72] degrees.
- Spur offset: `W_k(s, rd) = 20 tau_k(s) SPUR_k(s / 118, rd / 90) ss(rd / 80)`, in [0, 20] m and 0 at the lip.
- Flank value from a source at (s, rd): `275 - tan(alpha_k(s)) max(0, rd - W_k(s, rd))`. It replaces `za + dz tc + ... - rd tan_a` for the two gangway paths and their images only. The maximum over sources, the `PATH_FAR_M` rule and `floor = max(floor, value)` are unchanged.
  - `reach` for gangway segments: `w + 10 + 20 + 255 / tan 66°` (about 148 m).
  - Monotone: `d/d rd (rd - W) >= 1 - 20 (1.5 / 90 + 1.5 / 80) > 0.29`. Value noise with `ss` interpolation changes by at most 1.5 per lattice unit. So each source's value falls strictly with rd: no ledges, no counter-slopes.
- Way mask for gangways: within `w_k(s) + 2`.

Implementation shape (decided): extend `raster_path` with an optional per-path `shape` object exposing `w(s)`, `tan_a(s)` and `warp(s, rd)`. The four non-gangway paths keep constant behaviour (`shape = None`, today's code path). `paths()` attaches the gangway shapes; `image_path` copies the shape.

Why it is safe:
- Other ways: at tau = 0 the gangway is today's. With e <= 10, W <= 20 and alpha >= 66°, the gangway surface at horizontal distance x from the centreline is at most `275 - tan 66° (x - 5 - 30 tau)`. At every other way's band that is at most z_P - 0.5 when `30 tau <= cap`. A new generator guard checks it (below).
- Sight lines: the floor only rises against today (e, W >= 0; alpha <= 72°). The ceiling near the walls is the 310 m shape, above any new floor + 25 m (lip 275 + 25 = 300). The existing terrain-only sight-line guard stays the backstop.
- Spawn zones (y in [-428, -422] and images) lie within 3 m of the centreline, inside w >= 5: unchanged.

### Item 3: cliff bands (4 cliff features)

- Positions (south; images by point symmetry): west gangway s0 = 30 (q = (-86, -425), n = (0, 1)) and east gangway s0 = 460.7 (q = (425, -220), n = (-1, 0); s = 230 + 45 pi / 2 + 160). At both, tau = 1 (nearest other-way sample: the ramp start (-160, -412), cap about 58 m; east: the chute is over 200 m away).
- For s in {s0 - 20, s0, s0 + 20}: u0(s) is the smallest u >= 5 (step 0.25 m) with `surface_at(fq, q(s) + u n(s)) <= 190 m` on the quantised floor. The point is P = q(s) + (u0(s) + 1) n(s).
- Feature: `{"look": "cliff", "fill_color": [0.42, 0.33, 0.24, 1.0], "points_mm": [P0, P1, P2], "half_width_mm": 4500, "z_mm": [170000, 205000]}`. The colour is the floor layer's fill.
- Placed after the floor is final (they are features, not terrain): the floor, ceiling and sight-line guards do not see them.

### Item 4: plateau stone ring

- Ring curve: `C(theta) = (plateau_r(theta) - 3) (cos theta, sin theta)`. Arclength sigma along it is tabulated at 0.05° steps.
- Gates sit at theta_j = -135° (ramp), -90° (spur), 0° (chute) and their images 45°, 90°, 180°. The ways' last segments are radial there: ramp A7 -> A8 (-104, -104) -> (-85, -85), spur (0, -135) -> (0, -110), chute along y = 0.
- Gate j occupies the ring where `|C(theta) . t_j| <= O_j / 2 + 4 + g_end`, with t_j = (-sin theta_j, cos theta_j), O_j the opening (item 5) and g_end = 0.3 m.
- The south half fills three arcs between gate edges, in increasing theta: chute image (180° = -180°) -> ramp (-135°), ramp -> spur (-90°), spur -> chute (0°). Images fill the north.
- Per stone i (counting from 0 within its arc a = 0, 1, 2):
  - radius `r_i = 0.75 + 0.30 h(i, a, 91)`;
  - nominal axis length `L_i = 2.0 + 3.0 h(i, a, 93)`;
  - gap after it `g_i = 0.10 + 0.30 h(i, a, 94)`, and the first stone of an arc starts g_end after the gate edge;
  - n is the largest count whose nominal total `g_end + sum(2 r_i + L_i + g_i)` is at most the arc length A (the last g_i replaced by g_end). Then every L_i is scaled by `f = (A - g_end - sum(2 r_i) - sum(g_i)) / sum(L_i)` (f >= 1).
  - Stone i spans arclength [sigma_i, sigma_i + 2 r_i + f L_i]. Its axis runs from C(sigma_i + r_i) to C(sigma_i + r_i + f L_i).
  - Feature: `{"look": "rock", "fill_color": [0.47, 0.46, 0.44, 1.0]}` with the capsule keys: centre = the axis midpoint at z = 105.3 m, `radius_mm` = r_i, `half_length_mm` = half the axis chord, `tilt_deg` 90, `tilt_toward_deg` = the chord's heading. Image: (-x, -y, z), heading + 180 normalised to (-180, 180] like `norm_deg`.
- Why closed on foot: the axis is at 105.3 m, i.e. at the light suit's lowest axis point (radius 0.3). A light suit fits between two stones only if the plan gap is at least 0.6 m. Medium and heavy need more: their axes start higher, but the stone radius is at least 0.75, which closes 0.96 m and 1.39 m. All gaps are below 0.5 m (chord shortening on a ring of radius 115 m or more is under 1 mm). The step-up is 0.15 m and stone tops are 1.05 to 1.35 m above the 105 m plateau.
- Every stone stands on the flat plateau: its outer surface is at r <= plateau_r - 1.95. The floor inside plateau_r is 105 m everywhere the ring runs (ways end at 105 m there).

### Item 5: gates (6 rock features, 3 blocks each)

For gate j at theta_j, with centre point G = C(theta_j) and yaw theta_j + 90:
- Opening `O_j = 2 w_way + 4`: ramp 29 m, spur 20 m, chute 19 m.
- Uprights (2 boxes): centres G +- (O_j / 2 + 2) t_j at z 111.5, `half_mm` [2000, 1750, 7500]. So each upright is 4 m along t, 3.5 m deep radially, from 104.0 (1 m sunk) to 119.0.
- Lintel (box): centre G at z 120.5, `half_mm` [(O_j / 2 + 4) * 1000, 1750, 1500], from 119.0 to 122.0. It spans both uprights' outer faces.
- Feature: `{"look": "rock", "fill_color": [0.47, 0.46, 0.44, 1.0], "blocks": [upright -, upright +, lintel]}`. Images: centre (-x, -y), yaw + 180.
- Headroom: the ceiling over the plateau and the ways is at least 130 m (105 + 25 by the clearance clamp; the giant's radius of 95 m ends inside the ring). So the lintel top (122) is at least 8 m under the ceiling.
- The chute smoke walk (from (125, 0) east) passes through the chute gate's 19 m opening on y = 0.

### Manifest order and seeds

`features` = the 66 crystals as today, then the south rock and cliff features in the order stones (arc 0, 1, 2, each in sigma order), gates (ramp, spur, chute), cliffs (west, east), then their images in the same order. Every feature gets an explicit `"seed"` = its index in the list.

### Guards and summary

- New walked-line guard: at every walked-line sample of ramp, chute, spur and serpentine strips (south; the north are images), `|floor - z_P| <= 0.05 m` on the float floor before quantisation. On failure: `stalactite: refusing to write: walked-line guard failed (<n> samples)`, exit 1.
- Ring guard: n >= 1 on every arc, f >= 1, and every consecutive gap in [0.05, 0.5] m measured as the plan-view distance of the two axis chords minus both radii. On failure: `... ring guard failed (...)`, exit 1.
- Summary line appends `, ring_stones R, lip_tau_mean T` (R counts both halves; T is the mean of tau over both gangways' 1 m samples).
- Runtime: the gangway flank reach grows from about 88 m to 148 m (about 3x the flank work on those paths). If `--check` takes over 120 s in `bazel test`, that is still within the timeout set in step 1.

### Docstring contract additions (copied into the module docstring)

- Gangway lip: along each gangway's centreline the floor is 275 m +- 0.05 m (unchanged). The flat band reaches 5 + tau e m into the cave, with e in [0, 10] m and tau in [0, 1] the clearance taper (as defined above).
- Gangway wall: falls at alpha in [66°, 72°] with a spur offset W in [0, 20] m. Floor only rises against a plain 72° face from a 5 m band.
- Cliffs: 4 cliff features (2 per half), `z_mm` [170, 205] m, each point on the gangway wall 1 m into the cave from its 190 m contour.
- Ring: lying capsule stones, axes horizontal at 105.3 m, radius 0.75 to 1.05 m, axis midpoints within [plateau_r(theta) - 3.5, plateau_r(theta) - 2.5] m of the centre. Consecutive stones on an arc are 0.05 to 0.5 m apart in plan (surface to surface). No stone axis midpoint lies within O_j / 2 + 4 m of a gate's axis line on the gate's side of the centre.
- Gates: 6 rock features of 3 boxes (two uprights, then a lintel) at theta -135°, -90°, 0° and images. The opening between the uprights' inner faces is 29 / 20 / 19 m. Clear height is 14 m above the 105 m plateau, the lintel top is at 122 m and the ceiling is at least 5 m above every gate block's top.

### Public API sketch

No C++ API changes. The generator's command line, outputs and summary-line keys are the contract above. The tester reads the docstring contract (which the coder writes from the sections above) and `world/map_feature.hpp`, `world/map_data.hpp`.

### Blast radius

- No header changes.
- `//maps:ubd_stalactite_ubdmap_gen`: 45 reverse deps (`bazel query 'rdeps(//..., //maps:ubd_stalactite_ubdmap_gen)' | wc -l`): binaries, map bundles and the all-maps tests. They rebuild or retest data only, with no recompiles.
- `//maps:stalactite_gen_check_test`: 1.
- Files:
  - coder: `gen_stalactite.py`, its 4 outputs and `maps/BUILD.bazel` (one attribute);
  - tester: `src/unbound/world/stalactite_map_test.cc`.
- Modules: maps (and the world test). About 60 to 90 coder turns.

### Derived data

- In scope: `ubd_stalactite.json`, `_layer0.png` (floor), `_layer1.png` (ceiling: vaults and stalactite clamps read the floor), `_layer2.png` (roof, expected byte-identical), all regenerated by the script. The `.ubdmap` is rebuilt by Bazel.
- Medium and minor counts and crystal positions may shift. The generator places them from the floor, and the test pins only crystal counts and colours.
- `docs/status/maps.md` `ubd_stalactite` bullet, P-MAP-110/113 wording: the orchestrator, after landing.
- Not affected: kernel hash, snapshot version, wire format, `.ubdmap` format, other maps.
- Relation margins this plan relies on (not tested by today's suite; added below):
  - lintel top 122 m vs ceiling at least 130 m: 8 m;
  - stone gap 0.5 m max vs light suit fit 0.6 m: 0.1 m;
  - cliff bottom 170 m vs floor under its outer face, at least about 177 m (alpha 66, no spur) and up to 186 m at the gentlest local slope: 7 m or more.

## Acceptance criteria

1. `python3 maps/ubd_stalactite_source/gen_stalactite.py` exits 0, and every guard passes: the existing ones plus the walked-line and ring guards. Its summary line shows `los_bastion_pct` <= 1 and `los_spawn_pct` <= 25.
2. `bazel test //maps:stalactite_gen_check_test //src/unbound/world:stalactite_map_test` passes, together with `tools/run_tests.sh`.
3. The module docstring carries the contract additions above, word for word in substance. The Construction section describes the gangway shape, cliffs, ring and gates with the formulas of this plan.
4. In `ubd_stalactite.json` the `features` array holds the 66 crystal features first, then rock and cliff features. Rock and cliff features number 2 x (ring stones per half + 3 gates + 2 cliffs).
5. Gangway centrelines are 275 m +- 0.05 m at every metre (existing test, still green).
6. The ways' walked lines are exactly their profiles (walked-line guard in the gen check test).
7. Scene-viewer shots (Playtest steps, the shot list) exist in the coder's hand-off folder for the art critic.

## Test contract

Tester owns `src/unbound/world/stalactite_map_test.cc`; contract from the generator docstring and `map_feature.hpp`. Feature classes:
- ring stones: look rock, one capsule block, tilted 90°;
- gates: look rock, 3 box blocks;
- cliffs: look cliff.

Change:
- `StructuresObjectivesAndSpawnZonesPairUpAsPointImages`: restrict the solid-image grid to the two overhang boxes (non-feature boxes). Feature blocks are not in that loop: a structure index inside any feature's run is skipped. The centre-pairing loop over all structures stays.

Add:
- Feature census: exactly 6 gate features and 4 cliff features (by the class rules above). The ring stone count is even and at least 60. Every rock or cliff feature has a point image: same look, block count and kind sequence, block centres at (-x, -y, z) +- 1 mm.
- Ring stones:
  - each axis is horizontal, at 105.3 m +- 1 mm;
  - radius in [0.75, 1.05] m;
  - the axis midpoint's distance from (0, 0) is within [plateau_r(theta) - 3.5, plateau_r(theta) - 2.5] m (`plateau_r` from the docstring);
  - stones sorted by axis-midpoint angle: consecutive stones not separated by a gate are 0.05 to 0.5 m apart. That is the plan-view segment-to-segment distance of their axes minus both radii; test 0.049 and 0.501 as the boundaries.
- Gates:
  - per gate, the uprights' inner faces are 29 / 20 / 19 m +- 1 cm apart (ramp at -135°, spur at -90°, chute at 0°, and their images);
  - each upright's top is 119 m and the lintel's bottom 119 m and top 122 m, all +- 1 mm;
  - the ceiling (layer 1) at each block's four plan corners and centre is at least the block's top + 5 m.
- Cliffs: `z_mm` [170, 205] m; floor at each cliff point (the frustum centres) in [170, 205] m.
- Smoke, closed ring: for each suit (light, medium, heavy) and each of the three south mid-arc angles theta in {-157.5°, -112.5°, -45°}, a `course_dims::runScripted` walk:
  - start: feet at r = 100 m on theta, z = floor + 0.5 m;
  - input: yaw = theta in uint16 turn units (65536 per turn, 0 = +x, counter-clockwise), `move_forward` held, 600 ticks;
  - expect: no sample reaches r >= plateau_r(theta) - 1.5.
- Smoke, through a gate: the existing chute walk stays as is (it now passes the chute gate). Add the same walk shape through the ramp gate: start at r = 100 on theta -135°, yaw -135°, 600 ticks, each suit; expect some sample at r >= plateau_r(-135°) + 2 (past the gate onto the ramp).
- Do not test: the noise values, the exact tau, e, alpha or W at a point, the number of ring stones beyond "even and at least 60", stone lengths, the cliff s positions, the mesh look.

## Playtest steps

P-MAP-116 Stalactite rugged walls, ring and gates (`bazel build //maps:all && cp -f bazel-bin/maps/*.ubdmap maps/`, `./play --host`, `/force map ubd_stalactite`, CTF, `bots 0`, 3D, 1280x720 then 1920x1080, light suit then heavy):
- (a) Gangways. Walk team 1's east gangway from the bastion to the chute. Correct: the drop-off edge wanders (bays and promontories, band 10 to 20 m wide); the edge is straight only where the ramp or chute runs close below. Wrong: a straight lip all round, or a promontory that juts over a way.
- (b) Walls. From the plateau and from a bowl, look at the south and east walls. Correct: spurs and gullies down the face at roughly 100 to 130 m spacing, the face's steepness varying a little, two rock bands (cliffs) standing out of the wall per half. Wrong: a uniform plane, or regular corrugation. Over-corrected: the wall reads as rolling hills (it should still be a steep cave wall).
- (c) Ring. Walk to the plateau rim between two gates. Correct: a continuous ring of low lying stones about knee to hip height, small dark slits between stones; you cannot walk through, a jump or jet clears it. Wrong: a gap a suit walks through, or a stone floating or sunk out of sight.
- (d) Gates. Walk the ramp, the spur and the chute onto the plateau. Correct: each way enters through a large trilithon (two uprights, a lintel, 14 m clear) sized to the way. Wrong: a gate that blocks the way's edge or hits the ceiling.
- (e) Load. Time `/force map ubd_stalactite` from the command to the first drawn frame, against `/force map ubd_drop`. The feature meshes (ring, gates, cliffs) are built at load. Report the difference. Correct: about a few seconds at most. Wrong: a long freeze. A long freeze is a follow-up to file, not a revert.

Scene-viewer shot list for the art critic (world frame, mm, `--map ubd_stalactite --spawn-xy -380000,-425000 --camera free --camera-frame world --at 100 --size 1280x720`; run outside the sandbox, one plain command per shot):

| slug | `--camera-at` | `--look-at` |
|---|---|---|
| `lip/east_south` | `300000,-330000,290000` | `300000,-425000,272000` |
| `lip/east_wall` | `340000,-150000,290000` | `425000,-260000,272000` |
| `wall/east` | `250000,-200000,150000` | `425000,-200000,180000` |
| `wall/south` | `-120000,-250000,160000` | `-120000,-425000,200000` |
| `cliff/west` | `-86000,-330000,200000` | `-86000,-405000,190000` |
| `cliff/east` | `330000,-220000,195000` | `400000,-220000,190000` |
| `gate/chute` | `60000,-30000,112000` | `128000,0,110000` |
| `gate/ramp` | `-50000,-50000,112000` | `-88000,-88000,110000` |
| `ring/south` | `0,-60000,140000` | `0,-122000,105000` |

## Sequencing

1. `maps/BUILD.bazel`: add `timeout = "long"` to `stalactite_gen_check_test`. It builds green alone.
2. `gen_stalactite.py`: noise helper `N1`, gangway shape object, `raster_path` taking an optional shape, `paths()` and `image_path` carrying it. Compute tau from K. Add the walked-line guard and the summary key `lip_tau_mean`. Regenerate outputs. The tree is green: existing tests pass, since gangway centrelines, spawns, ways and sight lines hold.
3. Ring and gates: the ring curve, arcs, stone fill, gate blocks and the ring guard, written as features after the crystals. Regenerate. Green: the existing pairing test passes (centres are point images). The solid-image loop is slow, not wrong, until the tester restricts it.
4. Cliffs (needs the quantised floor, so after `quantise` in `build()`). Regenerate.
5. Docstring: contract and construction text. `--check` passes.
6. Scene-viewer shots for the hand-off (shot list above).

Disjoint from every other open plan (`PLAN-kata-t2-villages`, `PLAN-respawn-zoom-funnel`, ...): only the stalactite source folder and one `maps/BUILD.bazel` attribute. A concurrent edit of `maps/BUILD.bazel` by another plan merges trivially.

## Out of scope / follow-ups

- Feature-mesh load cost: not measured (the developer chose to proceed without the timing probe). Estimate from `rock_garden` (about 0.7 s for roughly 3000 m² of feature surface): ring about 3400 m², gates about 5900 m², 4 cliffs about 17000 m². That is about 6 s of mesh building at load, and a triangle count in the low millions. P-MAP-116 (e) checks it. If it is too slow, the follow-up is a cached or lower-resolution feature mesh (render), or fewer or smaller cliffs (map).
- Minimap legibility of the rugged lip: ISSUE 26-11-29-08.
- Bowl crests: ISSUE 26-11-30-18.
- Making the cave wall behind the gangways rugged (alcoves), declined for now.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++ API; the generator contract is given.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [ ] Geometric premises carry a probe result: classic hillside numbers yes (`stalactite-slopes-2`, BASE e51d346, sanity passed). The gangway, ring and gate geometry rests on derivations plus generator guards, not on a probe run of the new generator. Feature-mesh load time is unmeasured (developer's choice).
- [x] Playtest and issue IDs are free or exist (P-MAP-116 free, P-MAP-115 taken by PLAN-kata-t2-villages; ISSUE 26-11-29-08, 26-11-30-18 exist); shot time 100 ms; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edits; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
