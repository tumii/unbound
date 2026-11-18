# PLAN-rabbit-hole-mouths: oval tunnel mouths and banked grooves on Rabbit Hole

Status: ready
Pair: normal (the geometry is fixed by the probes below; the art critic judges the shots)
Backlog source: docs/backlog/ZZZ-housekeeping.md ("rabbit hole: screenshot_20261116_083310.png should be round, has cuts to the sides; screenshot_20261116_083321.png has clipping issue on ground in front of the tunnel AND cuts straight down rather than having an oval entry => this must be possible")
Concept sources: none (map design). Issues: `low-26-11-14-05-rabbit-hole-main-tunnel-floor-below-cavern.md` (closed here); `low-26-11-09-12-loop-vertex-without-terrain-vertex.md` (its bound is cited); `nit-26-11-14-03`, `nit-26-11-14-04` (not touched).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every Rabbit Hole tunnel leaves the hill through a rectangular trench: a void `layer_gap` rectangle on layer 1 whose sides are vertical walls from the tunnel's edge up to the hill surface. Both screenshots show the SE cross trench (magenta):
- `screenshots/screenshot_20261116_083310.png`: from above, the mouth reads as a funnel with wing-like cuts to both sides.
- `screenshots/screenshot_20261116_083321.png`: the trench cuts straight down, and at its outer end the ground pokes through the painted floor in saw-toothed triangles.

Developer decisions:
- Each of the six mouths becomes an oval opening where the tunnel meets the hillside, with a lip about 1 m thick that follows the arch.
- In front of it, terrain banks run out at a 1:1 slope where the hill stands higher than the tunnel's edge. There are no vertical trench walls.
- The main tunnel's floor is clamped at -6 m inside |x| < 24 m (issue 26-11-14-05).

## Scope

- In: `maps/rabbit_hole_source/gen_rabbit_hole.py` (floor clamp, mouth polygons, groove, layer rule, slab guard, docstring contract), the regenerated `rabbit_hole.json` and three layer PNGs, the three tests named under "Test contract" that encode the old geometry, issue 26-11-14-05 closed.
- Out: the shaft, cavern, skate squares, walls, spheres, paints, spawn zones, the engine (bake, renderer, collision, `emitClippedCell`), other maps.

## Current state

- Tunnel shapes (`gen_rabbit_hole.py:172-247`):
  - `main_axis_floor_m(ax) = min(0, -6 + 6 (ax - 24) / 76)`.
  - `section()` gives a floor `c0 - depth * sqrt(1 - u^2)` and an arch `c0 + rise * sqrt(1 - u^2) + rag`, with `c0 = axis_floor + depth`.
  - The main band is |y| <= 5 for 8 <= |x| <= 100; the cross bands are |x -+ 50| <= 3 to |y| = 37.5.
- Trenches: `RECTS` (`:236-243`, main x 64..100, cross y 19.5..37.5, colours per mouth), emitted as styled void `layer_gap` polygons on base layer 1 by `regions()` (`:443-459`). `rect_of` and `on_portal` exempt trench samples from the slab guard in `grid()` (`:282-318`).
- Layer rule (`grid()`):
  - tunnel sample: `f, min(c, s), s`;
  - inside ROOF otherwise: `0, 0, s`;
  - outside ROOF: `s, s, s`.
- Guards: layer order, 16-bit range, slab >= 1 m, roof border and cover, pits, spheres. Base run: `min_slab_m=2.443 slab_samples=1699`, all faults 0.

## Measurements

Probes rabbit-mouth-1 and rabbit-mouth-2, BASE `7858cdc`, results in `generated/probe/rabbit-mouth-1/` and `generated/probe/rabbit-mouth-2/`.
- **Sanity:** the base generator `--check` exits 0, and the physics rabbit-hole test passes on the base.
- **Patch:** `generated/probe/rabbit-mouth-2/probe.patch` holds the generator code this plan describes, cumulative, generator diff only. Exception: the outer edge is half a cell past the band end there; this plan sets it a full cell past (see Design).
- **Round 1:** a polygon edge lying on the main band's last sample row (x = +-100 m, where the arch stands above the apron) left those samples outside the mouth, and the slab guard failed (-5.098 m). The polygon's outer edge must lie past the band end.
- **Round 2 guards:** min_slab_m 1.006 (1889 samples), order 0, clamps 0, roof border and cover faults 0, pits and spheres 0, mirror error 0.0 mm.
- **Mouths:**

  | Mouths | Lip at the axis (a) | Lip at the band edges (a) | Polygon vertices | Lip wall | Opening at the lip axis | Slab at the band edge outward of the lip | Groove-lowered samples |
  |---|---|---|---|---|---|---|---|
  | main (k 0, 1) | 69.2 m | 91.9 m | 43 | 1.000–1.022 m | 7.905 m high | < 0.997 m | 0 |
  | cross (k 2–5) | 21.3 m | 28.85 m | 27 | 1.000–1.053 m | 4.870 m | < 0.966 m | 41 |

- **Banks:** the largest step between neighbouring terrain samples near each mouth equals the hill's own (0.537 m main, 1.081 m cross), so the groove adds no step.
- **Tests on the regenerated map:**
  - Pass: `//maps:rabbit_hole_gen_check_test`; `//src/unbound/physics:rabbit_hole_map_test` (8 of 8, including both tunnel walks for every suit and both mouth-entry tests); `region_wall_rabbit_hole_test`; `terrain_hidden_faces_test`; `terrain_shipped_faces_test`; `rabbit_preset_smoke_test`.
  - Fail: the three cases under "Test contract".

## Design

Module: `maps/rabbit_hole_source` (data generator); the tests in `world` and `render` that pin the old geometry. No code dependency changes.

Generator (Python), as in the probe patch:
- `main_axis_floor_m(ax) = min(0, max(-6, -6 + 6 (ax - 24) / 76))`.
- Constants: `T_LIP_M = 1.0` (the lip, equal to the existing `MIN_SLAB_M`), `BANK_SLOPE = 1.0`, `LIP_STEP_M = 0.25`, `MOUTH_END_MARGIN_M = 1.0`.
- `MOUTHS`, in `RECTS` order: main +x, main -x, NE, NW, SE, SW. Each entry is `(axis, sign, centre, half_width w, a_end, a_min)`:
  - main: `("x", ±1, 0, 5, 100, 8)`;
  - cross: `("y", ±1, ±50, 3, 37.5, 5.5)`.
  Local coordinates: `a` along the tunnel outward, `d` across it (`local`, `world`).
- `lip_a(m, d)`: scanning inward from `a_end` in 0.05 m steps, the first `a` where `surface - arch >= T_LIP_M`. If none is found down to `a_min`, the generator exits with a message.
- Mouth polygon: the lip points `(lip_a(d), d)` for `d` from `-w` to `w` in `LIP_STEP_M` steps, then `(a_end + MOUTH_END_MARGIN_M, ±w)`, oriented counter-clockwise. It replaces each trench rectangle in `regions()` with the same style keys and colour.
- The outer edge lies a full cell past the band end. The probe used half a cell (round 2); a full cell takes the partly cut cell at the band's end inside the region, so layer 2 is not drawn over the thin last void there (the saw-tooth in the second screenshot). The guards do not change with it, because no tunnel sample lies between `a_end` and `a_end + 1`.
- Groove, for every non-tunnel sample:
  - `s' = min(s, G_k)` over the mouths, with `G = edge_floor(a) + BANK_SLOPE * (|d| - w) + BANK_SLOPE * max(0, a_lip_edge - a)` for `w < |d| <= w + 40` and `a_lip_edge - 40 <= a <= a_end + 40`, otherwise no lowering;
  - `edge_floor(a)` is the band's edge height `c0` at `a` clamped to `[a_min, a_end]`;
  - `a_lip_edge = max(lip_a(w), lip_a(-w))`.
  - Then layer 2 is `s'`, and layers 0 and 1 are `min(0, s')` inside ROOF, `s'` outside.
- Slab guard: over tunnel samples outside every mouth polygon (point-in-polygon), replacing the `rect_of`/`on_portal` exemption. `RECTS` keeps only the colours, so `rect_of`, `on_portal` and `trench_points_mm` are deleted.
- Docstring map contract:
  - the floor's inner span;
  - "Exactly 12 regions: the six mouths (styled void layer_gap polygons on base_layer 1 bounded inward by the 1 m slab contour)…";
  - the groove rule;
  - the slab guard's sample set.
- Paints: unchanged (the paint tests pass on the regenerated map).

### Public API sketch

No C++ API. The generator's contract lives in its module docstring, which the coder rewrites as listed above. Functions the tests rely on through the baked map: none new.

### Blast radius

Data only: `rabbit_hole.json`, three PNGs, the generator, three test files. The baked `.fpsmap` is a build product. Expected size: 7 files, 3 test modules touched lightly, about 30 to 50 coder turns.

### Derived data

- Rabbit Hole's `.fpsmap` (rebaked by the build).
- Kernel hash, snapshot and replay versions: unchanged (the kernel scenario does not use this map).
- STATUS "Maps" mentions the tutorial tunnel "as on rabbit_hole": still true.

## Acceptance criteria

- `python3 maps/rabbit_hole_source/gen_rabbit_hole.py --check` exits 0. Its stats line shows `min_slab_m >= 1.0` and every fault count 0, and the MOUTH figures equal the table above.
- `regions()` emits six mouth polygons, then the shaft, four pits and the footprint. Mirror pairs are equal under x -> -x and y -> -y within 1 mm.
- `docs/issues/low-26-11-14-05-rabbit-hole-main-tunnel-floor-below-cavern.md` is deleted and the `ISSUE 26-11-14-05` link in the generator is removed.
- `tools/run_tests.sh` passes. Every rabbit-hole target listed under "Measurements" passes.
- Scene-viewer shots from the two screenshot positions (outside the sandbox) and from above each kind of mouth:
  - the opening is a rounded oval in the hillside;
  - no vertical side walls run along the approach;
  - no saw-tooth shows at the band's end.
  The art critic judges them.

## Test contract

- `//src/unbound/world:rabbit_hole_map_test` `SixTrenchesThenTheShaftThenFourSkatePitsThenTheUnstyledFootprintLast` becomes "six mouths …". Regions 0 to 5 are styled void `layer_gap` polygons on base layer 1 in `RECTS` colour order, each a mirror image of its partner (main ±x; cross by x and by y), no longer axis-aligned rectangles. The shaft, pits and footprint checks stay.
- `//src/unbound/render:terrain_clip_test` `RabbitHoleLoopsMeetTheirSpanAndTheTerrainCut`: the curved mouths leave 19 of 1332 loop vertices without a mesh vertex, the T-junction residual of issue 26-11-09-12. Its bound becomes 2 in 100 as for skatepark, with the issue's link on that line. The issue's text gains rabbit_hole beside skatepark ("to go back to 1 when this closes").
- `//src/unbound/render:first_person_eye_rabbit_hole_test`: the three poses' feet heights were found on the old floor near the cavern rim. Re-derive them on the new map with the same sweep the comment describes (feet on the top of the column's lowest solid interval, eye inside the volume), at the same x and y if the premises hold there, else the nearest pose that holds them.
- The other rabbit-hole tests keep their contracts. Test names that say "trench" may stay.
- Must not test: exact lip positions or polygon vertex counts as constants (they follow from the terrain functions).

## Playtest steps

- P-MAP-58 Rabbit Hole mouths (`./play --host`, `/force map rabbit_hole`, `bots 0`, 3D, 1280x720; light then heavy):
  - Walk out of each tunnel (main east and west, the four cross tunnels), turn round, and look at the mouth from the approach and from above on the hill.
  - Correct: a rounded opening with a lip about 1 m thick follows the arch; the ground in front rises to the hill in slopes; the floor in front is clean.
  - Wrong: vertical walls along the approach, wing-shaped cuts beside the mouth, or green triangles flickering through the floor at the tunnel's end.
  - Also: walk from the main tunnel into the cavern: no step at the join.

## Sequencing

1. One commit: generator (floor clamp, mouth polygons, groove, layer rule, slab guard, docstring), regenerated outputs, the issue file and its link deleted, plus the three test rewrites above and the issue 26-11-09-12 text. The map change and the tests that pin the old map cannot be split without a red tree.
2. Shots for the art critic (scene viewer outside the sandbox, `--map rabbit_hole`, free cameras at the two screenshot positions and above a main and a cross mouth; shot time 0).

Disjoint from every other plan of this batch.

## Open questions

None.

## Ready checklist (planner)

- [x] No C++ API changes; the generator contract is stated.
- [x] Every number has a source (probe rows or decisions), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results (rabbit-mouth-1, -2, BASE `7858cdc`, sanity passed); the one change past the probe (outer edge +1 m) touches no sample the guards read.
- [x] Playtest and issue IDs are free or exist; shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
