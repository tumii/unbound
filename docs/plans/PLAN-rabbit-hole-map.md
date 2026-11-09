# PLAN-rabbit-hole-map: the Rabbit Hole map

Status: ready
Pair: normal
Backlog source: docs/backlog/new-map-rabbit-hole.md
Concept sources: guidance/unbound - gametypes.csv rows "maps,are always symmetrical, ..." (terrain is symmetric in x and y; the two gimmick structures differ N/S by developer decision, each itself W/E symmetric; the map is for ffa/tdm/shootout, not CTF) and "spawn zones,usually approx 25% of the map close to your base; ..." (the draft asks for 20%). No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A new listed map, `rabbit_hole`: a 300 m square playable bowl of rolling hills around a central hill, under which a W-E tunnel runs through a round cavern holding a MERC flag stand, with a 3 m shaft up to the hilltop and two N-S cross tunnels. It is the first map whose tunnels open onto hillsides through sloped trenches, which needs PLAN-pinch-coincident-layers. This is part 3 of three; part 1 is PLAN-merc-spawn-zones (FFA uses both spawn strips), part 2 is PLAN-pinch-coincident-layers.

## Scope

- In: the generator `maps/rabbit_hole_source/gen_rabbit_hole.py` and its checked-in outputs, the skybox entry in `maps/tools/gen_sky.py`, the bake rules in `maps/BUILD.bazel`, one line in `maps/tools/README.md`, and the screenshot script `tools/scene_viewer/scenes/map_c_rabbit_hole.sh`.
- Colours as decided with the developer: every terrain layer green with bright green grid lines and brown height lines (tunnel floors and ceilings included, until terrain paint lands). Main trench walls are brown, each cross trench's walls carry that arm's hue, and the shaft wall is yellow (region styles). The orbs carry the arm hues. Structures use the default grey with no outline.
- Out: terrain paint (per-arm interior colours), a CTF layout (there are no team flags), stars over the day sky, any engine change. The MERC flag stand is only placed: roughball (ISSUE 26-08-04-10 (a)) is what will use it.

## Current state

- Maps are `maps/<name>_source/` (JSON manifest plus 16-bit PNG layers), baked by `//src/unbound/world:map_compile` through one genrule per map in `maps/BUILD.bazel`. A `<name>_fpsmap` filegroup exposes it to tests, and the `:all` filegroup lists every baked map for `app:main` and `:server_main`. Names not in `maps/internal_maps.txt` are listed in `/map`. Grammar: `maps/tools/README.md` "Map source format" and `src/unbound/world/map_compile_lib.cpp`.
- Layer solidity is parity (`volume_sample.hpp` `solidIntervals`): rock up to layer 0, void to layer 1, slab to layer 2, sky above. Coincident layers merge into one rock. A `k_void`, `k_layer_gap` region with `base_layer` 1 removes the slab inside its footprint and draws its boundary as vertical walls, in its own style when it has colour keys (`region.hpp` `Region::style`).
- Structure keys (map_compile_lib.cpp ~643-760): `kind` box | wedge | arc | bend | frustum | sphere, `center_mm`, `yaw_deg`, `ground_relative` (the compiler's default is **false**, although the README says true; this plan uses absolute z everywhere), `half_mm`, `radius_mm`, `length_mm`, `sweep_deg`, `sweep_start_deg`, `concave`, `thickness_mm`, `edge`, `bend_radius_mm`, `bend_deg`, `bottom_radius_mm`, `top_radius_mm`, `half_height_mm`, colour keys. Arc convention (`maps/pipe_park_source/gen_pipe_park.py`): `yaw_deg = heading - 90`; half-pipe = `sweep_start_deg -90`, `sweep_deg 180`.
- `maps/tools/gen_sky.py` writes `maps/<name>_source/skybox/<name>_sky.png` for every entry of its `SKIES` table; `gradient_pixel(zenith, horizon)`.
- Precedent generators with `--check`: `maps/tutorial_source/gen_tutorial.py`.

## Design

### Reference implementation (probe)

The geometry is the generator of probe rabbit-hole-1 (`generated/probe/rabbit-hole-1/`, BASE `d9ba48a4`). Extract it with:
`git apply --include='maps/rabbit_hole_source/gen_rabbit_hole.py' /ai/unbound/generated/probe/rabbit-hole-1/probe.patch`.
Apply nothing else from that patch: its physics part is PLAN-pinch-coincident-layers, and its test file is a probe. The probe's generator is the contract for every formula below. The coder makes exactly the changes listed under "Changes to the probe generator".

### Geometry (metres, x east, y north, origin at the centre; every number below is in the reference generator)

| Item | Rule |
|---|---|
| Grid | 401 x 401 samples, 1 m cells, map 400 x 400 m; heights `z = -20000 mm + q * 2 mm` (16-bit q) |
| Play bounds | rectangle x, y in [-150, 150] m, colour `[1.0, 0.88, 0.10, 1.0]`, grid 5000 mm |
| Bowl | rho = (x^4 + y^4)^(1/4) / 150. Median 35 * ss((rho - 0.4) / 0.6) inside (35 + 60 (rho - 1) outside). Amplitude 3 + 22 * ss((rho - 0.3) / 0.7). Rolling = three cos(x)cos(y) products (wavelengths 90/70, 47/53, 31/37 m, weights 0.5/0.3/0.2), so symmetric in x and y. Zero inside the ellipse (x/62)^2 + (y/36)^2 <= 1, eased in by e = 1.4 |
| Pads | flat at the base height of their centre, (0, -65) and (0, 65), see changes below |
| Hill | 30 cos^2(pi/2 * r), r = sqrt((x/50)^2 + (y/25)^2) < 1: base 100 x 50 m, top 30 m |
| Main tunnel | \|y\| <= 5, axis floor -6 + 6(\|x\| - 12)/38 (0 at \|x\| = 50); section: floor = c - d*s, ceiling = c + 5 s + rag*(1 - u^2), c = axis floor + d, u = \|y\|/5, s = sqrt(1 - u^2); halfpipe depth d = 3.5 up to \|x\| = 32, tapering to 0 at 46 |
| Cavern | r <= 12 m: floor -10 + 4 (r/12)^2 (smooth bowl, flag at -10), ceiling -6 + 12 (1 - (r/12)^4)^(1/4) + rag (flat top, top about +6.4) |
| Cross tunnels | x = +-25, \|x - +-25\| <= 3, axis floor F(25) (1 - \|y\|/25) (V down to the main axis, up to 0 at \|y\| = 25), depth 2 to \|y\| = 13 tapering to 0 at 22, rise 3 |
| Union | floor = min, ceiling = max over cavern, main and cross sections; rag = 0.25 cos(2pi x/3.7) cos(2pi y/2.9) + 0.15 cos(2pi x/2.3) cos(2pi y/4.1) (ragged top only) |
| Trenches (void regions, `layer_gap`, `base_layer` 1, on grid lines) | main x in [32, 50] and [-50, -32], y in [-5, 5], brown `[0.45, 0.30, 0.16, 1]`; cross x in [22, 28] or [-28, -22], y in [13, 25] or [-25, -13]: NE blue `[0.18, 0.38, 0.96, 1]`, NW red `[0.86, 0.16, 0.16, 1]`, SE magenta `[0.86, 0.22, 0.84, 1]`, SW cyan `[0.10, 0.82, 0.92, 1]`; grid colour = fill * 0.8 |
| Shaft | circle r 3 m at the origin, void `layer_gap` `base_layer` 1, yellow `[0.95, 0.85, 0.10, 1]` |
| Layers per sample | no tunnel: L0 = L1 = L2 = surface. Covered tunnel or portal line: L0 floor, L1 ceiling, L2 surface. Trench side line: L0 = L1 = floor, L2 surface. Trench interior and mouth line: L0 floor, L1 = L2 = surface |
| Layer style (all three) | fill `[0.28, 0.52, 0.20, 0.65]`, grid `[0.45, 0.95, 0.40, 0.55]`, height lines `[0.50, 0.32, 0.15, 0.50]` |
| Halfpipe square | centre (0, -65), pad height P = 2.874 m: podium (two boxes 9 x 6 and 6 x 9 m plus four r 1.5 m frustums at (+-3, -65 +- 3), 3 m tall); four straight half-pipe arcs (r 3 m, length 6 m, axis 7.5 m out, axis z P + 3) and four bends (`bend_radius_mm` 4500, 90 deg, centres at the podium's corner circles); `edge` rounded |
| Floating wall | box centre (0, 65, P + 27.5), half (25, 0.25, 2.5) m: 50 x 0.5 x 5 m, bottom 25 m above the pad |
| Orbs | spheres r 8 m at (+-155.56, +-155.56) (220 m out on the diagonals, outside the play bounds), centre 35 m above the surface, quadrant hue |
| Spawn zones | team 1: y in [-150, -90]; team 2: y in [90, 150]; full width (each the 20% strip of the 300 m field) |
| Flag stand | `flag_stand`, team 0, `position_mm` [0, 0, -10000] (absolute), the cavern floor's lowest point |

### Changes to the probe generator

1. **Symmetric pads.** Replace `PADS` with two mirrored stadium pads: the distance to the segment from (-25, 65) to (25, 65), and to the segment from (-25, -65) to (25, -65), each with `r_in` 16 and `r_out` 28. Pad heights stay `raw_base_m` at (0, +-65). The terrain is then symmetric under x -> -x and y -> -y. The halfpipe square (21 x 21 m) and the wall (50 m) both lie inside `r_in`.
2. **Sky.** Add `"skybox": {"equirect": "skybox/rabbit_hole_sky.png", "face_size": 512}` to the manifest. Add `"rabbit_hole": gradient_pixel((40, 95, 200), (150, 195, 240)),` to `SKIES` in `maps/tools/gen_sky.py`, and run `python3 maps/tools/gen_sky.py rabbit_hole`.
3. **Guards.** The generator exits 1 with a message, without writing, when `order_violations > 0`, a quantisation clamps, or `min_slab_m < 1.0` (probe: 0, 0, 2.025 m).
4. **`--check`.** It regenerates in memory and exits 1 naming the first output that differs from the file on disk (the tutorial generator's contract). Drop the `PROBE` prints; keep one summary line.
5. **Docstring.** It states the map contract below and the layer rule table. No history, no plan name.

### Map contract (what the tester may pin; restate it in the generator's docstring)

- 3 layers, 400 x 400 m, 1 m cells; play bounds rectangle +-150 m.
- Every sample satisfies L0 <= L1 <= L2. Every layer is symmetric under x -> -x and y -> -y (within one quantisation step, 2 mm).
- Exactly 7 regions, all `k_void`, `k_layer_gap`, `base_layer` 1: a circle of radius 3000 mm at the origin and six axis-aligned rectangles (the trenches), all with a style.
- Two spawn zones, team 1 and team 2. Each covers the play-bounds width and lies wholly in `y <= -90000` (team 1) or `y >= 90000` (team 2) mm.
- One objective: `k_flag_stand`, team 0, at x = y = 0. Its z is layer 0's height there (the cavern floor) and lies below layer 2's height there by more than 30 m.
- Along y = 0 for 12 < |x| < 32 m, and along x = +-25 m for 5 < |y| < 13 m, the column holds a void (two solid intervals) whose slab above is at least 1 m thick. At the origin the column above the cavern floor is open to the sky (one solid interval).
- Outside the central ellipse and away from structures, layers 0, 1 and 2 coincide.
- Structures: 19 (2 podium boxes, 4 frustums, 4 arcs, 4 bends, 1 wall box, 4 spheres). Only the 4 spheres carry colour keys.

### Blast radius

- No header changes. `maps/BUILD.bazel` gains one genrule and one filegroup, and one entry in `:all`, so `app:main`, `:server_main` and anything taking `//maps:all_fpsmaps` re-stage runfiles. Nothing recompiles.
- Size: authored files `gen_rabbit_hole.py`, `gen_sky.py`, `maps/BUILD.bazel`, `maps/tools/README.md`, `map_c_rabbit_hole.sh`, plus the generated `rabbit_hole.json`, three layer PNGs and the sky PNG. One module subtree (maps) plus one tools script, about 40 coder turns.

### Derived data

- New baked map `rabbit_hole.fpsmap` (a build product). No snapshot, wire or replay change; no kernel geometry.
- The map catalog lists the new map automatically (it is not in `internal_maps.txt`).

## Acceptance criteria

- `python3 maps/rabbit_hole_source/gen_rabbit_hole.py --check` exits 0 on the checked-in outputs.
- `bazel build //maps:rabbit_hole_fpsmap_gen` bakes with no `map_compile` warning; `//maps:rabbit_hole_fpsmap` exists and `:all` lists `rabbit_hole.fpsmap`.
- Every item of "Map contract" holds on the baked map (tester's world test).
- With PLAN-pinch-coincident-layers landed, every suit walks the main tunnel end to end both ways, and each cross tunnel end to end both ways, without being buried, and a body dropped into the shaft lands at the flag stand (tester's physics test; probe rabbit-hole-1 measured all of this).
- `maps/tools/README.md` names `rabbit_hole` among the generated maps.
- `tools/scene_viewer/scenes/map_c_rabbit_hole.sh` exists and its shot times are multiples of 10 ms.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

World test `src/unbound/world/rabbit_hole_map_test.cc` (data `//maps:rabbit_hole_fpsmap`, the `cave_map_test` pattern, `loadMap("maps/rabbit_hole.fpsmap")`): every "Map contract" bullet as a relation. Layer order and symmetry over all samples. Region count, kinds and shapes. Spawn zone teams and y-extents against the play bounds (the 20% strip: |y| >= 150000 - 0.2 * 300000). The flag stand z against `layerSurfaceAt` layer 0 and 2. `solidIntervals` counts and slab thickness on the two tunnel lines and at the origin.

Physics test `src/unbound/physics/rabbit_hole_map_test.cc` (data `//maps:rabbit_hole_fpsmap`; `step()` with `move_forward`, as the probe did):
- For light, medium, heavy: from (62, 0) m heading -x to past x = -57 m, and the reverse; from (+-25, 35) m heading -y to past y = -30 m, and the reverse. Each reaches its goal within 80 s of ticks, never `insideSolid` at the capsule centre, and ends on the surface (within 100 mm of `layerSurfaceAt` layer 2).
- Each suit dropped from 33 m at the origin comes to rest at the flag stand's z (within 300 mm above), not buried.
- Smoke: one suit walks the main tunnel end to end; that is the path `stepWorld` runs.
- Generator check: a `py_test` `//maps:rabbit_hole_gen_check_test` running `gen_rabbit_hole.py --check` (the tester may add it beside the genrule).
- Do not test: the rolling-hill amplitudes, colours, the exact tunnel profile formulas, pad heights, orb positions.

## Playtest steps

P-MAP-35 (orchestrator copies on landing). `./play --host`, `/dev_test_map rabbit_hole` or `/force map rabbit_hole`, mode `ffa`, then `tdm`; try each suit.
- Correct: green bowl with bright green grid and brown height lines under a blue sky. Yellow play-bounds wall at +-150 m. Walking or skiing into and out of all six trench mouths never snags at the threshold. The cavern is round with a smooth bowl floor and a ragged top, the MERC flag stands at its bottom, and the shaft (yellow walls) shows sky. Each cross trench's wall hue matches the orb in that quadrant. The halfpipe square in the south rides like a skate bowl around a grey podium. The grey wall floats 25 m up in the north. In ffa both spawn strips are offered (needs PLAN-merc-spawn-zones). Frame rate is comparable to `rolling_hills_1600x1600`.
- Wrong: a stop or bump at any mouth, z-fighting flicker on open ground (all three layers coincide there), a gap where a trench wall meets the hill, structures floating or buried, stars that look wrong over the day sky (note it; out of scope).
- Over-corrected: tunnel side walls that let a suit climb out through the halfpipe rim into rock.

## Sequencing

Needs PLAN-pinch-coincident-layers merged first (the map bakes without it, but its mouths block every suit). Shares no file with PLAN-merc-spawn-zones.
1. `maps/tools/gen_sky.py` entry; run it for `rabbit_hole` (writes the sky PNG). Builds alone.
2. `maps/rabbit_hole_source/gen_rabbit_hole.py` (extracted plus the listed changes); run it; commit its JSON and PNGs. Add the genrule, `rabbit_hole_fpsmap` filegroup and `:all` entry to `maps/BUILD.bazel`. `bazel build //maps:rabbit_hole_fpsmap_gen` passes.
3. `maps/tools/README.md` (add `rabbit_hole` to "Generated maps", and say that its terrain layers coincide outside the tunnels); `tools/scene_viewer/scenes/map_c_rabbit_hole.sh` following `bend_a_facets.sh`: `--map rabbit_hole`, `--suit medium`, spawn out of frame at `--spawn-xy 0,-120000,0`, `--camera free --camera-frame world`, 1280x720, `--at 500`. Shots (mm), camera -> look:
   - overview: (0, -190000, 90000) -> (0, 0, 10000)
   - east mouth: (70000, 0, 4000) -> (40000, 0, 0)
   - cavern: (-9000, 0, -5000) -> (0, 0, -9000)
   - NE cross trench: (25000, 40000, 4000) -> (25000, 14000, 0)
   - halfpipe square: (22000, -44000, 12000) -> (0, -65000, 3000)
   - wall: (0, 30000, 12000) -> (0, 65000, 30000)
   - NW orb: (0, 0, 45000) -> (-155560, 155560, 60000)

## Out of scope / follow-ups

- Terrain paint volumes (render plus map format): brown tunnel interiors and per-arm hues inside the cross tunnels. Developer-decided follow-up; a backlog draft for the developer.
- `maps/tools/README.md` says structures default to `ground_relative: true`; the compiler's default is false. A one-line doc fix, worth a nit issue.
- Stars over a day sky (the star renderer draws on every loaded map).
- Roughball, which would give the MERC flag a purpose (ISSUE 26-08-04-10 (a)).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no C++ API; the "Map contract" is the tester's interface).
- [x] Every number has a source (the reference generator, the draft, or a developer decision) and every criterion was recomputed from them.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Probe rabbit-hole-1 (`generated/probe/rabbit-hole-1/`, BASE d9ba48a4, on top of pinch-mouth-1), no fixes. Sanity passed: apron ground 0 mm, flag z -10000 mm. Bake clean (3 layers, 19 structures), 0 order violations, 0 clamps, min slab 2.025 m over 1003 covered samples. All 18 walks complete with 0 buried. Shaft drops end at -10000 mm. Hill drops slide to y = 8.1 to 8.4 m and rest on layer 2 there: 22.913 m measured against 22.92 m from the generator's surface formula (light; medium and heavy likewise). Max play-area surface 53.0 m (draft: "up to 60 m"), max overall 75.5 m.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (physics and world tests already take `//maps:` data); no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
