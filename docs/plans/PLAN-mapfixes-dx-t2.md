# PLAN-mapfixes-dx-t2: dangerous_crossing_t2 gets its own hand-edited source (roof tunnel, straight bridges, flying-roof pagodas)

Status: ready
Pair: low (one new map source folder, one genrule, one README bullet; every structure is given verbatim below; no C++, no sim, wire or threading change)
Backlog source: docs/backlog/mapfixes-dx-t2+ta.md (the T2 half; the TA half is PLAN-mapfixes-dx-ta)
Concept sources: none (map content; no guidance CSV row covers classic map interiors)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The default `dangerous_crossing_t2` gets the same treatment `dangerous_crossing_t1` got: a roof tunnel that leads down to the flag, straight bridge decks without box clutter, and T1-style flying-roof pagodas. The classic `t2_dangerous_crossing` stays pure converter output. That is the developer's decision, as for T1; the hand edits are training data for a later converter simplification.

## Scope

- In:
  - New source folder `maps/dangerous_crossing_t2_source/`. Its manifest is a copy of `t2_dangerous_crossing.json` with three edits:
    - each base's roof frustum gets one cut, a roof tunnel;
    - each pagoda's body is removed and its slab replaced by a 45° bevelled base of the roof's size;
    - each bridge's head clutter and span pieces are replaced by one straight deck and two straight railings, with the round head discs kept below the deck.
  - `//maps:dangerous_crossing_t2_fpsmap_gen` bakes the new source.
  - A `maps/tools/README.md` "Hand-edited content" bullet.
- Out:
  - `maps/t2_dangerous_crossing_source/` is not touched.
  - No converter change.
  - The bases below the roof are unchanged; the draft asks only for the top tunnel.
  - The small boxes 17, 18, 36 and 37 (posts far from the bases) are unchanged.
  - Colours.
  - The TA map (PLAN-mapfixes-dx-ta).

## Current state

- PLAN-mapfixes-dx-t1 has landed (af18742) and set the pattern this plan copies:
  - `maps/dangerous_crossing_t1_source/` with `"refine": 8`;
  - its genrule;
  - the README "Hand-edited content" bullet (maps/tools/README.md line 198);
  - `ClassicPair::same_structures` in `src/unbound/world/classic_maps_test.cc` (lines 318–324, 374), false for the T1 pair;
  - the geometry test `src/unbound/world/dangerous_crossing_t1_test.cc`.
- `dangerous_crossing_t2_fpsmap_gen` (maps/BUILD.bazel, around line 69) runs `map_compile --refine 8` on `t2_dangerous_crossing_source/t2_dangerous_crossing.json`. The map is in `//maps:default_fpsmaps`.
- `t2_dangerous_crossing.json` facts:
  - 128 structures; `mirror: none`; `rotate_quarter_turns: 1` (one CCW turn, manifest (x, y) → world (-y, x), `map_compile_lib.hpp` line 420; probe dx-t2-1 confirmed it on the objectives).
  - Heightmap `t2_dangerous_crossing_layer0.png`; sky `skybox/kloofendal_overcast_puresky.jpg`.
  - Indices are 0-based in file order.
  - Team 1 base: 0–16, yaw -30.
    - Box 0 is the roof frustum. Centre (-281909.0, 201460.94919243112, 128706.0), half (9999.999618053273, 6000, 6500), z 122206–135206, `top_inset_mm` [4875.0, 4875.0, 0, 0], so the top half x is 5125.
    - Under the roof, a chamber |u| < 4000, |v| < 4000 (base-local) is open from the flag floor (z 104206) to the roof's underside (122206). It joins the flag tunnel along v at z 104206–112206.
    - Boxes 6, 8 (|u| ≤ 4000, 4000 ≤ |v| ≤ 14000) and 1, 10 (4000 ≤ |u| ≤ 9792) have their tops at 122206. That is the flat top beside the roof.
    - The roof is solid: there is no exit on top. These are the backlog's "missing top tunnel".
  - Team 2 base: 19–35, the same geometry with z +6566. Box 19 is the roof, centre (217192.0, -129175.05080756888, 135272.0).
  - Flags: team 1 at (-281940.0, 201419.1, 104206.0) and team 2 at (217161.0, -129216.9, 110772.0), base-local (u -6, v -52).
  - Bridge A, along the line from frustum 38 to frustum 65: length 160979.6, yaw -32.287399° (probe dx-t2-1).
    - Head 1: frustums 38 (r 6717.98, z 75945–76945), 39 and 40 (z 74945–75945). The clutter is 41–52: head deck pieces, a wedge ramp and small boxes.
    - Span: 53–64, four segments, each a deck box (z 76453–76953) plus two railing boxes (z 76953–77453, asymmetric, one hanging off the deck edge).
    - Head 2: frustums 65–67 and clutter 68–79.
    - The head decks sit 8 mm below the span deck, and frustums 38 and 65 reach to 4–8 mm of the deck top.
  - Bridge B, from frustum 80 to frustum 95: length 160980.0, yaw 147.139729°.
    - Head 1: frustums 80–82, clutter 83–94.
    - Head 2: frustums 95–97, clutter 98–109.
    - Span: 110–121, deck z 78097–78597, railings to 79097.
  - Pagoda A: 122–124, centre (343635.0801968008, -86395.00653851763), yaw -179.909.
    - 122: roof, half 10950, z 147898–152398, top inset 4950.
    - 123: body, half 9000, z 141898–147898.
    - 124: slab, half 11000, z 140898–141898.
  - Pagoda B: 125–127, centre (-387673.12701892224, 269153.56813566457), yaw -60. Roof underside 161814, slab top 155814.
- Box cuts and crease suppression: as stated in PLAN-mapfixes-dx-t1 (`expandBoxCuts`, `map_compile_lib.hpp` lines 664–697; `creaseContinues`).
- Tests that use the map by name: `classic_maps_test.cc` (`ClassicMapsTest`, `ClassicFlagReachTest`, `ClassicPairTest` pair `{dangerous_crossing_t2, t2_dangerous_crossing, 8}`), `refined_maps_test.cc` and `top_surface_test.cc`.

## Design

### Files

- `maps/dangerous_crossing_t2_source/dangerous_crossing_t2_layer0.png`: byte copy of `maps/t2_dangerous_crossing_source/t2_dangerous_crossing_layer0.png`.
- `maps/dangerous_crossing_t2_source/skybox/kloofendal_overcast_puresky.jpg`: byte copy of the classic's sky. It keeps its name, because the image is shared stock, not map-specific.
- `maps/dangerous_crossing_t2_source/dangerous_crossing_t2.json`: copy of `t2_dangerous_crossing.json` with these changes:
  - `"name": "dangerous_crossing_t2"`;
  - `"heightmap": "dangerous_crossing_t2_layer0.png"`;
  - a new top-level `"refine": 8`;
  - the structure edits below.
  - Spawn zones, objectives, layer style, sun, sky path and `rotate_quarter_turns` are unchanged.
- `maps/BUILD.bazel`:
  - `dangerous_crossing_t2_fpsmap_gen` gets `srcs = glob(["dangerous_crossing_t2_source/**"])` and `cmd = "$(location //src/unbound/world:map_compile) $(location dangerous_crossing_t2_source/dangerous_crossing_t2.json) $@"`, with no `--refine`.
  - The comments that name `dangerous_crossing_t1` as the default with its own source now name both.
- `maps/tools/README.md` "Hand-edited content", new bullet after the `dangerous_crossing_t1` one: "`dangerous_crossing_t2` has its own source, `maps/dangerous_crossing_t2_source/`: the `t2_dangerous_crossing` conversion with a roof tunnel cut through each base's roof, each bridge as one straight deck with two railings over its round head discs, and the pagodas as a roof over a 45° bevelled base. A re-conversion of `t2_dangerous_crossing` does not reach it."

### Structure edits (manifest frame)

Indices refer to `t2_dangerous_crossing.json`. Keep the remaining structures in their order. Put each replacement where the first structure it replaces stood.

**Roof tunnels.** Boxes 0 and 19 each get `"cuts": [{"center_mm": [0.0, 0.0, -3500.0], "half_mm": [4000.0, 7000.0, 3000.0]}]`.

- In base-local terms the cut is |u| ≤ 4000, all v, z 122206–128206 (team 1; team 2 +6566). That is an 8 m wide, 6 m high tunnel between the roof's two sloped x faces, open at both v faces (|v| = 6000).
- Its floor is the chamber opening (|v| < 4000, the tunnel's full width) and the tops of boxes 6 and 8 beyond it.
- It is as wide as the chamber below, so the drop from the roof tunnel to the flag (18 m) has no lip.
- The ridge above it is 7 m.
- Cut-rule check:
  - The planes u = ±4000 lie strictly inside the host at both ends of both bands: host half x is 7750 at local z -500 and 5125 at the top.
  - The planes v = ±7000 lie outside the host's 6000, so they are unused.
  - The bottom plane equals the host bottom, so it is unused.
- Flag reach is unchanged: the headroom column is inside the open chamber.

**Pagodas.**

- Delete bodies 123 and 126.
- Keep roofs 122 and 125 unchanged. The clearance from base top to roof underside is 6000.
- Replace slab 124 with:

```json
{ "kind": "box", "center_mm": [343635.0801968008, -86395.00653851763, 141398.0],
  "half_mm": [11950.0, 11950.0, 500.0], "ground_relative": false, "yaw_deg": -179.909,
  "top_inset_mm": [1000.0, 1000.0, 1000.0, 1000.0] }
```

- Replace slab 127 with:

```json
{ "kind": "box", "center_mm": [-387673.12701892224, 269153.56813566457, 154814.0],
  "half_mm": [12950.0, 12950.0, 1000.0], "ground_relative": false, "yaw_deg": -60.0,
  "top_inset_mm": [2000.0, 2000.0, 2000.0, 2000.0] }
```

- The base top equals the roof's bottom footprint, half 10950, at the old slab top (141898 / 155814). The sides fall at 45°.
- Depths from probe dx-t2-1, rule "smallest whole metre with terrain ≥ bevel bottom + 250 on the whole bottom outline", on `dangerous_crossing_t2`:
  - Pagoda A: k = 1, margin 487 (k = 0: -456).
  - Pagoda B: k = 2, margin 498 (k = 1: -72).
- On the uphill side the terrain rises above the top edge by up to 1058 (A) and 885 (B). That side is buried, as today's slab is.

**Bridges.**

- Bridge A: delete 41–64 and 68–79.
- Bridge B: delete 83–94 and 98–121.
- Keep the frustums 38–40, 65–67, 80–82 and 95–97. Lower 38 and 65 to `center_mm` z 75953.0, and 80 and 95 to 77597.0. Their tops then meet the deck bottom, as the draft asks: "round parts as design elements below the deck".
- The other frustums already end below the deck bottom: tops 75945 / 75957 on A, 77601 / 77590 on B.
- Each bridge gets three boxes: deck, rail at v = -4250 and rail at v = +4250. They sit on the head-to-head line at deck s range [s0, s1].

| bridge | yaw_deg | deck center_mm (half [h, 4500, 250]) | rail center_mm (half [h, 250, 250]) | h |
|---|---|---|---|---|
| A (s -10000 to 176000) | -32.287399 | [-147991.072, 104446.905, 76703.0] | [-150261.279, 100854.043, 77203.0], [-145720.864, 108039.767, 77203.0] | 93000 |
| B (s -8000 to 170000) | 147.139729 | [90603.119, -48717.790, 78347.0] | [92909.136, -45147.806, 78847.0], [88297.103, -52287.774, 78847.0] | 89000 |

- Each deck keeps the span deck's z: A 76453–76953, B 78097–78597.
- The railings sit on the deck edges (|v| 4000–4500), 0.5 m high, as in the source, and run the deck's full length.
- The deck ends come from probe dx-t2-1 (`PROFILE` rows), rule "the deck spans every s where the terrain is below the deck bottom, extended to the first sample at each end where it is not":
  - A: -206 at s = -8000, +1237 at -10000; -468 at 174000, +348 at 176000.
  - B: +31 at -8000; -1010 at 168000, +753 at 170000.
  - So each deck runs into the ground at both ends.
- Structure count: 128 - 72 (bridge pieces) + 6 (decks and rails) - 2 (bodies) = 60 authored structures.

### Public API sketch

There is no code API change. The tester's contract is the baked `maps/dangerous_crossing_t2.fpsmap` (`loadMap`, `structureContainsPoint` over `map.structures`), with these frames:

- World = manifest turned by `rotate_quarter_turns` 1: manifest (x, y) → world (-y, x), z unchanged.
- Local (u, v) → manifest: x = cx + cos(yaw) u - sin(yaw) v, y = cy + sin(yaw) u + cos(yaw) v.
- Base frames (cx, cy, yaw, flag floor z_f):
  - team 1: (-281909.0, 201460.94919243112, -30°, 104206.0);
  - team 2: (217192.0, -129175.05080756888, -30°, 110772.0).
  - The roof tunnel spans z_f + 18000 to z_f + 24000. The roof spans z_f + 18000 to z_f + 31000, half x 10000 → 5125, half y 6000.
- Pagoda frames (cx, cy, yaw, base top z_b, roof underside z_r, bevel depth d):
  - A: (343635.0801968008, -86395.00653851763, -179.909°, 141898, 147898, 1000);
  - B: (-387673.12701892224, 269153.56813566457, -60°, 155814, 161814, 2000).
  - Base top half 10950.
- Bridge frames (origin cx, cy, yaw, deck top z_d, deck s range):
  - A: (-218157.5563769099, 148782.71928024778, -32.287399°, 76953, [-10000, 176000]);
  - B: (158642.81956731208, -92667.75225841635, 147.139729°, 78597, [-8000, 170000]).
  - The deck runs along local +u (s). The frustums 38/65 and 80/95 are centred at s = 0 and s = L (A: L = 160979.6, B: L = 160980.0), radius 6717.98.

### Blast radius

- No header changes.
- `//maps:dangerous_crossing_t2.fpsmap` is data for the same 14 tests as the T1 map (all through `//maps:all_fpsmaps` or the map's filegroup).
- Files:
  - 3 new: JSON, PNG copy, sky copy;
  - 2 edited by the coder: `maps/BUILD.bazel`, `maps/tools/README.md`;
  - 2 for the tester.
- One subtree. About 30 coder turns.

### Derived data

- `maps/dangerous_crossing_t2.fpsmap` is a build product (playtest step copies it).
- `t2_dangerous_crossing.fpsmap` is unchanged.
- In `ClassicPairTest`, terrain, objectives and spawns stay equal; structures do not (test contract).
- The orchestrator updates `docs/status/maps.md` on landing (the defaults with their own hand-edited source: `dangerous_crossing_t1`, `dangerous_crossing_t2`).
- No snapshot, kernel or layout data.

## Acceptance criteria

- `maps/dangerous_crossing_t2_source/` holds `dangerous_crossing_t2.json`, `dangerous_crossing_t2_layer0.png` and `skybox/kloofendal_overcast_puresky.jpg`. Both image files are byte-identical to the classic's.
- `maps/t2_dangerous_crossing_source/` is unchanged in the diff.
- The new manifest has `"refine": 8`, `"name": "dangerous_crossing_t2"` and 60 structures.
  - Its spawn zones, objectives, layers (except the heightmap file name), skybox and `rotate_quarter_turns` equal the classic's.
- Boxes 0 and 19 equal the classic's plus exactly the one cut given above.
- No structure from the classic's indices 41–64, 68–79, 83–94, 98–121, 123 or 126 remains.
  - Roofs 122 and 125 and frustums 39, 40, 66, 67, 81, 82, 96 and 97 are byte-equal to the classic's.
  - Frustums 38, 65, 80 and 95 differ only in `center_mm` z.
- The genrule reads only `dangerous_crossing_t2_source/**` and passes no `--refine`.
- `maps/tools/README.md` carries the `dangerous_crossing_t2` bullet.
- `bazel build //maps:all` succeeds. `tools/run_tests.sh` passes, including `ClassicFlagReachTest/dangerous_crossing_t2`, the adjusted `ClassicPairTest` and the new geometry test.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

The tester adjusts `src/unbound/world/classic_maps_test.cc` and adds `src/unbound/world/dangerous_crossing_t2_test.cc`. Model the new file and its `cc_test` on `dangerous_crossing_t1_test`, with data `//maps:dangerous_crossing_t2_fpsmap`. "Open" means no structure contains the point; "solid" means one does. Points are given in the API sketch frames and turned to world.

1. `ClassicPairTest`: the `dangerous_crossing_t2` pair gets `same_structures` false. Update the suite comment to name both defaults.
2. Roof tunnel, for each base:
   - Open for u ∈ {-3.5, 0, +3.5} m, v from -8 m to +8 m in 0.5 m steps, z ∈ {z_f + 18.5 m, z_f + 23.5 m}.
   - Open at (0, 0, z) for z from z_f + 0.5 m to z_f + 23.5 m in 0.5 m steps, the drop to the flag.
   - Solid at (0, ±5 m, z_f + 17.9 m), the tunnel floor beside the chamber opening.
   - Solid at (0, 0, z_f + 24.5 m), the ridge.
   - Solid at (±5 m, 0, z_f + 21 m), the roof planes beside the tunnel.
3. Pagodas, for each pagoda:
   - Open at (u, v, z) for u, v ∈ {-8, 0, +8} m, z from z_b + 0.25 m to z_r - 0.25 m in 0.5 m steps (no body).
   - Solid at (0, 0, z_r + 0.5 m).
   - Solid at (±10.5 m, 0, z_b - 0.1 m) and (0, ±10.5 m, z_b - 0.1 m).
   - For s ∈ {0.25 m, d - 0.25 m} at the four side midpoints (local (±(10.95 m + s), 0) and (0, ±(10.95 m + s))): solid at z_b - s - 0.1 m and open at z_b - s + 0.1 m.
4. Bridges, for each bridge, with s from s0 + 0.25 m to s1 - 0.25 m in 0.5 m steps:
   - Open at v ∈ {-3.9, 0, +3.9} m, z ∈ {z_d + 0.25 m, z_d + 2.5 m} (no clutter, no ramp, no head box on the deck).
   - Solid at (s, 0, z_d - 0.1 m) (the deck is continuous).
   - Solid at (s, ±4.25 m, z_d + 0.25 m) (the railings).
   - Solid at (0, ±6 m, z_d - 0.6 m) and (L, ±6 m, z_d - 0.6 m) (the round head discs under the deck, outside its width).
   - Open at (0, ±6 m, z_d + 0.1 m) and (L, ±6 m, z_d + 0.1 m) (the discs stay below the deck top).
5. Smoke: `ClassicFlagReachTest/dangerous_crossing_t2` still passes.

Do not test the literal half extents, the inset values, the structure count after the bake, or colours.

## Playtest steps

P-MAP-85 Dangerous Crossing T2 roof tunnel, bridges and pagodas. First `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map dangerous_crossing_t2`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Fly onto each base's flat top beside the roof:
   - Correct: a tunnel mouth centred in each narrow face of the roof frustum.
   - Wrong: the roof still solid, or the mouth off-centre.
2. Fly into the roof tunnel, drop through the opening onto the flag, grab it, jet back up and out through the tunnel, light and heavy.
   - Correct: no scraping.
3. Ski across both bridges end to end and back:
   - Correct: one flat straight deck from ground to ground with a low railing on both sides, no boxes, ramps or steps, and the round discs visible under the deck at both heads.
   - Wrong: a step or gap at the heads, or a deck end floating above the ground.
4. Visit both pagodas:
   - Correct: a floating roof over an open bevelled platform the roof's size, its 45° edges running into the ground all round, partly buried uphill.

## Sequencing

1. Create `maps/dangerous_crossing_t2_source/` (images and edited JSON). Switch the genrule and its comments. Run `bazel build //maps:all`.
   - After this step `ClassicPairTest.StructuresMatchInPlanAndSize/dangerous_crossing_t2` fails until the tester's change. It is the only red case.
2. Add the README bullet.
3. Tester: `classic_maps_test.cc` and `dangerous_crossing_t2_test.cc`.

It shares `maps/BUILD.bazel`, `maps/tools/README.md` and `classic_maps_test.cc` with PLAN-mapfixes-dx-ta. Run the two one after the other, T2 first.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract (frames, relations) is stated.
- [x] Every number has a source: the classic manifest, probe dx-t2-1 (BASE af1b76a2, sanity passed: objectives turned by `rotate_quarter_turns` 1, bridge A length).
  - Recomputed: cut planes against the roof's sides, frustum tops against the deck bottoms, deck centres from s range and frame, structure count 60.
- [x] Current-state claims cite the manifest, BUILD, README and `classic_maps_test.cc` read for this plan.
- [x] Terrain premises (bevel depths, deck ends) carry probe dx-t2-1.
- [x] P-MAP-85 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. No shared header. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
