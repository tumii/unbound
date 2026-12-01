# PLAN-mapfixes-stalactite-gates-floor: rounded gate stones, half-size mediums, steep ramp and chute flanks over the bowl floor

Status: ready
Pair: normal
Backlog source: docs/backlog/map-fixes-one-more.md ("stalactite:" items, screenshots 20261201_161612, _161557, _161541, _161525)
Concept sources: none (generated map; no guidance row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`ubd_stalactite` gets four fixes:
- The trilithon gates stop reading as grey boxes.
- The un-lit medium stalactites shrink to half size, so the sizes read as giant, authored, medium and small.
- The SW and NE quadrants lose their broad uniform hill slopes and show the same bowl floor as NW and SE.
- The bay inside the ramp's U becomes round bowls instead of a V crease.

All four are generator changes in one file. Every guard of the generator's contract still holds (probe `stal-3`).

Draft, verbatim:
- "screenshot_20261201_161612: build gates from rounded stones (if available, squares with rounded corners, like mortar primitive)"
- "screenshot_20261201_161557: new "medium" stalactites (un-lit additions) shall be half the size of the authored/lit ones (so we have the giant, the large authored ones, medium ones (these) plus all the small ones)"
- "screenshot_20261201_161541 that hill side shall be steeper and the ground shall have similar bowls like the NW/SE ground floor (overall, the chute-hill can be narrower/steeper)"
- "screenshot_20261201_161525: the valley here shall be rounded out (no cut, but a large bowl)"

Developer decisions in planning:
- Gates are rounded-corner boxes (two crossed boxes plus four round edges, corner radius by the mortar rule).
- Mediums: halve both radius and length.
- Terrain: steeper ramp and chute flanks, so the bowl field shows; this one rule fixes both terrain items.

## Scope

- In: `maps/ubd_stalactite_source/gen_stalactite.py` (code and module docstring) and its regenerated outputs `ubd_stalactite.json`, `ubd_stalactite_layer0.png`, `ubd_stalactite_layer1.png` (layer2 is unchanged).
  1. Gates as rounded-corner stones.
  2. End-stone post clamp and post gap against the rounded upright.
  3. `image_feature` for frustum and capsule blocks.
  4. Mediums at half size.
  5. Ramp flank 75°, chute flank 80°.
- Out:
  - Gangway walls (66..72°, spurs). The 161541 slope at (−397, −53) is the east gangway image's wall. Its foot now meets the bowl floor at about y −112 instead of the ramp flank, but its own angle stays.
  - Ring stones' shape.
  - Crystals, the giant, arms, clusters, minors, sight-line bounds, and a new structure kind (a true rounded box): see follow-ups.

## Current state

Read for this plan: `gen_stalactite.py` lines 1..230 (contract), 486..535 (`paths`), 545..680 (`raster_path`), 680..880 (floor), 896..968 (`arms`, `clusters`, `mediums`, `minors`), 1255..1470 (ring and gates), 1543..1556 (`image_feature`).
- Gates: `gates()` writes per gate three boxes. Uprights are at G ± (O/2 + 2) t, z 111.5, half (2, 1.75, 7.5) m, yaw θ + 90°. The lintel is at G, z 120.5, half (O/2 + 4, 1.75, 1.5) m. `UPRIGHT_HALF_M = (2.0, 1.75)`.
- `gate_post` clamps the end point E's offset along the gate axis to ±UPRIGHT_HALF_M[1]. `post_gap` measures the plan distance from a stone's axis to the upright's rectangle, less the stone radius. The ring guard requires 0.05..0.4 m.
- No structure kind is a rounded box (`unbound/structure/structure_primitive.hpp`: box, wedge, arc, frustum, sphere, bend, capsule).
- A feature's blocks may be box, frustum or capsule (`maps/tools/README.md` "features"). Feature meshes round box edges by only `k_feature_edge_round_mm` = 150 mm (`render/feature_mesh.hpp`), which is why the gates read as boxes (screenshot 161612).
- The mortar's rounded box uses corner radius min(half sides)/3, rounded down to 5 mm (`unbound/modelling/weapon/weapon_geometry.hpp` `roundedCornerRadius`).
- `image_feature` sets `yaw_deg + 180` on every block, so a frustum block (no yaw) raises KeyError and a capsule block's `tilt_toward_deg` is not turned.
- Mediums: `rad = 8.0 + 16.0 * h(i, j, 23) ** 1.5` (8..24 m), `length = (0.45 + 0.55 * h(i, j, 24)) * room`. The authored arms have radius 30 − 3.5k (30..12.5 m) and the clusters 14..24 m.
- Flanks: in `paths()` the chute is w 7.5 with `math.tan(math.radians(60.0))` and the ramp is w 12.5 with `math.tan(math.radians(50.0))`.
- Floor attribution (probe `stal-1`, `C_attr.txt`): the floor is set by the ramp flank `R` over the whole SW quadrant below y −100, by the chute image `c` and the east gangway image `e` above it; the bowl field wins on 0.3 % of the SW box. The 161525 bay at (−218, −245) is the crease of two ramp-flank legs at about 74 m.
- `world/stalactite_map_test.cc` pins:
  - gates as "a rock feature of three boxes" (`isGate`, line ~1002);
  - openings, tops and the ceiling over gate blocks;
  - end-stone gaps to "the upright's box";
  - ring-stone midpoints within [R − 3.5, R − 2.5];
  - the joint and notch walks.
- `docs/status/maps.md` (`ubd_stalactite` entry) describes the gates as trilithons of boxes. The orchestrator updates it.
- Issues in the area:
  - `low-26-11-29-08-stalactite-minimap-gangways.md`: unrelated.
  - `low-26-11-30-18-stalactite-bowl-crest-sawtooth.md`: bowl crests diagonal to the grid show a stair-step outline. More bowl area makes it more visible; it stays open and is not in scope.

## Design

All in `gen_stalactite.py`. After the edits, `python3 maps/ubd_stalactite_source/gen_stalactite.py` must exit 0 (all guards) and the outputs are committed. `//maps:stalactite_gen_check_test` then passes.

1. Constants next to `UPRIGHT_HALF_M`:
   - `UPRIGHT_R_M = 0.58`: the mortar rule, min(2.0, 1.75) / 3 = 0.583, rounded down to 5 mm.
   - `LINTEL_R_M = 0.5`: min(1.75, 1.5) / 3 = 0.5.
2. `gates()` builds each gate as one rock feature of 18 blocks in this order.
   - Blocks 0..5, upright at side −1, the same for side +1 at 6..11:
     - box A, half (2.0, 1.75 − r_u, 7.5);
     - box B, half (2.0 − r_u, 1.75, 7.5) (both at the upright centre, z 111.5, yaw θ + 90°);
     - four frustums of radius r_u (bottom = top radius), half height 7.5, at local (±(2.0 − r_u), ±(1.75 − r_u)) in the upright's yaw frame, order (−,−), (−,+), (+,−), (+,+).
   - Blocks 12..17, lintel:
     - box A, half (L, 1.75, 1.5 − r_l);
     - box B, half (L, 1.75 − r_l, 1.5) (at G, z 120.5, yaw θ + 90°, L = O/2 + 4);
     - four capsules of radius r_l, half_length L − r_l, `tilt_deg` 90, `tilt_toward_deg` = the yaw, centred at local y ±(1.75 − r_l) and z 120.5 ± (1.5 − r_l), order (y−, z−), (y−, z+), (y+, z−), (y+, z+).
   - Each upright's footprint is thus a 4 × 3.5 m rectangle with corners rounded at r_u. The lintel is 3 m tall with its four long edges rounded at r_l.
   - Extents, openings (inner faces' flat part), tops at 119 m and the lintel's 119..122 m are unchanged.
   - The probe's exact code is `rounded_upright` / `rounded_lintel` in `generated/probe/stal-1/B_gen.diff`.
3. `gate_post`: clamp E's axis offset to ±(1.75 − r_u), so an end stone faces the upright's flat outer face, never a rounded corner.
4. `post_gap`: the plan distance to the rounded upright footprint, `hypot(max(0, |a| − (2.0 − r_u)), max(0, |b| − (1.75 − r_u))) − r_u`, minimised over the 33 axis points, less the stone radius. The ring guard's 0.05..0.4 m bound is unchanged.
5. `image_feature`: for each block turn `yaw_deg` by 180° when present and `tilt_toward_deg` by 180° when present; frustum blocks keep only their centre image.
6. `mediums`: `rad = 4.0 + 8.0 * h(i, j, 23) ** 1.5` (4..12 m, half of 8..24) and `length = (0.225 + 0.275 * h(i, j, 24)) * room` (half of 0.45..1.0). Placement rules are unchanged; more fit, so the count grows, and minors follow their rule.
7. `paths()`: chute flank `math.tan(math.radians(80.0))`, ramp flank `math.tan(math.radians(75.0))`.
   - Bands, banks and walked lines are unchanged, so the walked-line, walkability and steepest-way relations are untouched.
   - The bowl field now wins on 39 % of the SW box x [−420, −100], y [−380, −20] (base 0.3 %).
   - The bay at (−218, −245) has its lowest floor near 26.5 m, inside a bowl.
   - The floor at (−397, −120) is bowl floor near 25.5 m (base: ramp flank about 84 m).
8. Module docstring (the contract the test pins), updated sentences:
   - Ring: "axis midpoints within [R(theta) − 3.5, R(theta) − 2.0] m". The end stones turned toward a chute upright reach R − 2.36 (`stal-3`).
   - Ring: "the first and the last stone of an arc lie 0.05 to 0.4 m in plan from the rounded footprint of the gate upright they end at".
   - Gates: "6 rock features of 18 blocks: per upright two crossed boxes and four corner frustums (a 4 × 3.5 m footprint with corners rounded at 0.58 m), then the lintel as two crossed boxes and four edge capsules (3 m tall, long edges rounded at 0.5 m)"; opening, 119/122 m and the ceiling clause unchanged.
   - Construction: "chute w 7.5, 80 deg; ramp w 12.5, 75 deg".
   - Ceiling: "Mediums: ... radius 4 to 12 m ... length 0.225 to 0.5 of the room".
   - Gates construction paragraph: the rounded blocks and the clamp ±(1.75 − 0.58) m.

### Public API sketch

No C++ API. The generator contract, as the docstring states it and the tester pins it from the baked map:

```text
Gate feature: look rock, structure_count 18; blocks 0-1 and 6-7 boxes, 2-5 and 8-11 frustums
  (top radius = bottom radius = 0.58 m), 12-13 boxes, 14-17 capsules (radius 0.5 m, pitch 90 deg).
Upright i (i = 0, 1): box A = block 6i (half 2.0 x 1.17 x 7.5 m), box B = block 6i + 1
  (half 1.42 x 1.75 x 7.5 m); footprint = 4 x 3.5 m rectangle with corners rounded at 0.58 m.
Lintel: box A = block 12 (half L x 1.75 x 1.0), box B = block 13 (half L x 1.25 x 1.5),
  L = opening / 2 + 4.
Opening between the uprights' inner faces: 29 ramp / 20 spur / 19 chute m; upright tops 119 m;
  lintel 119 .. 122 m.
Ring end stone: gap to the rounded upright footprint in [0.05, 0.4] m.
Ring stone axis midpoints: radius in [R(theta) - 3.5, R(theta) - 2.0] m.
```

### Blast radius

- `//maps:ubd_stalactite_ubdmap`: 7 dependents. No header changes.
- Size: 4 coder files (generator plus 3 outputs), 1 test file for the tester, one module. About 40 coder turns; the generator run is about 45 s.

### Derived data

- `ubd_stalactite.json`, `ubd_stalactite_layer0.png` and `ubd_stalactite_layer1.png`: regenerated, in scope.
- The summary line becomes `stalactite: minors 1022, mediums 144, crystals 66, min_clearance_path_m 25.00, los_bastion_pct 0.00, los_spawn_pct 0.08, bowl_slope_max_deg 54.3, ring_stones 102, lip_tau_mean 0.798` (`stal-3`; base: minors 830, mediums 118, los_spawn 0.04).
- Relation margins after the change (`stal-3`):
  - sight lines: bastion 0.00 % (bound 1 %), spawn 0.08 % (bound 25 %);
  - path clearance 25.00 m (bound 25);
  - bowl slope 54.3° (bound 60);
  - ring midpoint at most R − 2.36 against the new R − 2.0 bound.
- `docs/status/maps.md` stalactite entry: the orchestrator updates it.

## Acceptance criteria

- `python3 maps/ubd_stalactite_source/gen_stalactite.py --check` exits 0 and `//maps:stalactite_gen_check_test` passes.
- The baked map has 6 gate features of 18 blocks in the documented kinds and order, and each is point-symmetric with its image.
- Openings are 29 / 20 / 19 m within 0.01 m, upright tops 119 m, lintel 119..122 m, and every gate block's top is at least 5 m under the ceiling.
- Every arc's end stone lies 0.05..0.4 m from its upright's rounded footprint. Ring midpoints lie in [R − 3.5, R − 2.0]. Consecutive stones are 0.05..0.5 m apart, except across a gate.
- The lowest floor sample within 20 m of (−218, −245) is below 35 m, and so is its point image (base about 74 m).
- The floor at (−397, −120) is below 35 m (base about 84 m).
- All existing walk tests pass: ramp, chute, serpentine, the ring walks, the joint and notch walks, and the ramp-gate walk.

## Test contract

The tester restates in `world/stalactite_map_test.cc`:
- `isGate`: a rock feature with `structure_count == 18` and the block kinds in the order of the API sketch.
- `gateAngle`: from block 12's centre.
- The opening, from blocks 0 and 6 (box A, its half extent along the tangent 2.0 m).
- Tops: blocks 0, 1, 6 and 7 at 119 m; blocks 12 and 13 at 119 and 122 m.
- Ceiling over every one of the 18 blocks (frustums by their centre ± radius, capsules by their centre ± half length + radius along the tilt).
- End-stone gap: distance from the stone axis to the rounded footprint (box A ∪ box B ∪ the four frustum discs), less its radius, in [0.049, 0.4].
- Midpoint band upper bound R − 2.0.

New:
- The bay test and the (−397, −120) test from the acceptance criteria, with their images.

Do not test:
- Medium radii or counts (not in the baked data).
- The exact 0.58 / 0.5 m radii beyond what the kind/order and footprint test reads.
- Summary-line numbers.

Smoke: the existing `SmokeEverySuitWalksOutThroughTheRampGate` and the ring walks, unchanged.

## Playtest steps

P-MAP-119. Bake and copy the maps (`bazel build //maps:all && cp -f bazel-bin/maps/*.ubdmap maps/`). Run `./play --host`, then `/force map ubd_stalactite`, CTF, `bots 0`; 3D, 1280x720 then 1920x1080; light suit, then heavy. Stills are in `generated/probe/stal-3/`.
- (a) Walk to the ramp gate and the spur gate.
  - Correct: each gate reads as three rounded stones (corners visibly round, edges soft) and the ring stones still close up to the posts.
  - Wrong: box corners, a slit a suit fits through beside a post, a stone floating.
  - Over-corrected: blobs that no longer read as posts and lintel.
- (b) From the plateau look up toward the base.
  - Correct: the un-lit mediums clearly smaller than the lit arm and cluster stalactites and clearly larger than the small ones.
  - Wrong: mediums as large as the authored ones, or indistinguishable from the small ones.
- (c) From team 1's west gangway end look down into the SW quadrant, then from the spawn map.
  - Correct: the ramp a narrow ridge with steep sides, round bowls on the floor between its legs and beside the chute hill, as in NW/SE; inside the ramp's U a bowl floor, no V crease.
  - Wrong: the old broad slopes; a V cut in the bay.
  - Over-corrected: the ramp's sides so sheer that the band looks like a wall-top walkway with nothing to land on.
- (d) Walk the ramp and the chute from level I to the plateau with each suit; both are still walkable.

## Sequencing

1. Coder: Design 1-8 in `gen_stalactite.py`; run the generator (exit 0); commit the generator and its outputs as one commit ("stalactite: rounded gate stones, half-size mediums, ramp 75 and chute 80 degree flanks over the bowl floor"). `//maps:stalactite_gen_check_test` is green; the gate tests are red until step 2.
2. Tester: the restated gate and ring tests and the two new floor tests.

Disjoint from the arx and tutorial plans of the same backlog file.

## Out of scope / follow-ups

- A real rounded-box structure kind, which would replace 18 blocks per gate by 3. It touches `unbound/structure` (most of the tree) and needs a plan of its own.
- The gangway wall at the 161541 point stays at the contract's 66..72° with its spurs. If playtest still finds it too gentle, a gangway-wall change is a separate item.
- ISSUE 26-11-30-18 (bowl crest sawtooth) is more visible with more bowl floor.

## Open questions

None.

Probe evidence (all BASE 0a2fd06b):
- `generated/probe/stal-1/`: mediums and gates pass every guard (summary line, B_gen.diff), and attribution of the SW floor (C_attr.txt).
- `generated/probe/stal-2/`: flank variants, with BOWL_SW of 0.211 for 65/75, 0.296 for 70/75 and 0.393 for 75/80. All pass every guard; the rule picked 75/80.
- `generated/probe/stal-3/`: the combined change exits 0. In `stalactite_map_test` 41 of 50 tests pass. The 9 failures are 7 that read the gate list (now empty, since gates are no longer three boxes), the consecutive-stone gap test (gates not excluded for the same reason) and the midpoint band (0.14 m over R − 2.5). `stalactite_gen_check_test` passes on the regenerated outputs. Renders `s1_ramp_gate.png` (rounded gate), `s4_mediums_up.png`, `s5_sw_overview.png`, `s6_bay.png` (bowls).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++ API; the generator contract is stated.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line (`--check` summary line reproduced in stal-2 and stal-3); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
