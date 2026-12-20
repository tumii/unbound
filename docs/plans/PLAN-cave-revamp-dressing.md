# PLAN-cave-revamp-dressing: quadrant-coloured house outlines, obsidian highway and bowl, ceiling crystals, plaza rocks

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: docs/backlog/improve-cave-feedback-round1.md (in `main`'s checkout), the developer's feedback round 1 on the cave: "houses shall get the outline color of their quadrant", "the ceiling shall get a few glowing crystal clusters in the quadrant colors", "the highway becomes obsidian black with white outline", "the bowl is also obsidian black and may be double as deep at the lowest point" (the depth is CR-10's), "between the highway and the bowl add a dozen randomized rocks in each quadrant". Piece CR-13 of docs/plans/PLAN-RUNWAY-cave-revamp.md (decisions F3, F5, F6).
Concept sources: guidance/unbound - gametypes.csv row "maps: are always symmetrical, ..." (every addition is mirrored about both axes; colours follow the quadrant, like the holes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The cave gets the developer's dressing:
- each house outlined in its quadrant's colour, so a player knows from the house which quadrant they are in;
- the ring highway and the central bowl in obsidian black, the highway with a white outline that traces the ride's lips;
- three glowing crystal clusters per quadrant hanging from the ceiling in the quadrant's colour;
- a dozen seeded rocks per quadrant on the plaza between the bowl and the highway.

The outlines are also the developer's answer to ISSUE 26-12-20-06 (doors, windows and hatches do not read as openings). This plan turns them on for the houses; the art critic judges the openings on the issue's scenes.

## Scope

- In: `maps/ubd_cave_source/gen_cave.py`:
  - `Layout` fields;
  - quadrant helpers;
  - house outline colours;
  - highway bend colours;
  - `crystals`, `rocks` and `bowl_paint`;
  - `build()` additions;
  - the docstring Contract.
- In: the regenerated `ubd_cave.json`. The layer PNGs and the sky image stay byte-identical.
- In (tester): `src/unbound/world/ubd_cave_map_test.cc` dressing checks.
- Out:
  - The bowl's depth (CR-10) and the hole wedges (CR-11).
  - The orb (CR-12).
  - Any renderer change. Structure shading stays as it is (F6).
  - Closing ISSUE 26-12-20-06: the orchestrator decides after the art critic's verdict on this plan. If the openings read, it closes the issue in CR-8, deleting the file and the `\todo` in `src/unbound/render/structure_renderer.hpp` line 42. A render header is not edited in this plan.
  - Colour keys on the rocks (they keep the map's default structure style).
  - Outlines on the walls, tunnel linings or arches.

## Current state

Depends on CR-10 (`PLAN-cave-revamp-feedback-shape.md`) being merged. Its `Layout` ends with the `sky_*` fields (`sky_face_size: int = 128` is the anchor below). Its middle hole is 24 m, so the ceiling exists at r 40 m where a crystal cluster hangs. Before CR-10, the 48 m crater is open there and the clusters would hang in the sky.

- `gen_cave.py` (branch head plus CR-10):
  - `Layout.hole_angles_deg` = (45, 135, 225, 315) and `hole_colors` = yellow, blue, green, red, in that order. These are the quadrant colours NE, NW, SW, SE; the holes carry them as `outline_color` (`regions()`).
  - `floor_height(lay, x, y)` and `ceiling_height(lay, x, y)` give the authored floor (layer 2) and ceiling (layer 3) in metres; both are radial, so they are mirror symmetric.
  - `local_xy(k, u, v)` maps wall-local coordinates; it is followed by `houses(lay)`.
  - `houses(lay)` loops `for k in range(4):` / `a = 90.0 * k` / `for sg in (1, -1):`, appending seven records per house: front wall, two gable ends, two slabs, two roof wedges.
  - `walls_and_highway(lay)` ends with the highway as one `"kind": "bend"` record.
  - `build(lay)` assigns `failure = guard_failure(lay, grids, pocks)` once and writes the manifest dict ending in `"modes": ["one_flag"],`.
  - The manifest has no `"mirror"` key, so `MirrorMode::k_none`: the bake makes no mirror copies, and the generator writes all four quadrants itself.
- Map format (`src/unbound/world/map_compile_lib.hpp`):
  - Structure `fill_color`, `grid_color` and `outline_color` are [r, g, b, a] in [0, 1]; a missing key inherits `StructureStyle{}` (no outline).
  - Box cuts are expanded at bake (`expandBoxCuts`), so a house's 7 records bake to many more primitives, all carrying the record's style.
  - `"features"`: look `rock`, `cliff` or `crystal`, optional `seed`, colour keys, and either `blocks` (structure objects; arc and bend refused) or, for rock and crystal, the capsule keys `center_mm`, `radius_mm`, `half_length_mm`, `tilt_deg` (in [0, 90]) and `tilt_toward_deg` on the entry (the top end leans toward that bearing).
  - Feature blocks are appended after every structure, one run per feature (`GameMap::features`, `src/unbound/world/map_feature.hpp`).
  - `"terrain_paints"` (`src/unbound/world/terrain_paint.hpp`): `layers`, `points_mm`, optional `arc_deg` (positive is counter-clockwise; the arc lies right of the directed chord), `fill_color`, `grid_color`; at most 8 paints and 96 edges per layer. A paint replaces the layer's fill and grid colour inside its outline; render only.
- Render (`src/unbound/render/feature_mesh.hpp`):
  - A crystal capsule draws as a faceted emissive prism.
  - `featureLights` gives one static light per crystal feature (radius `k_crystal_light_radius_mm` 14 m, the hue of the first block's fill), capped by `k_max_local_lights` = 128 (`local_light.hpp`).
  - Feature batches draw without grid or outline.
  - The structure outline is screen-space at silhouettes and creases of structures with `outline_color.a > 0` (`structure_renderer.hpp`).
- ISSUE 26-12-20-06 (high): openings in structures do not read. Its scenes are the door view and the upper-hatch view listed in the issue file.

## Design

Module: `maps` (data); the tests are in `world`. No C++ outside tests and no new dependency edge.
The functions below are the ones probe `cave-revamp-8` ran (BASE f6913c58f plus CR-10's patch from `cave-revamp-6`; `probes/cave-revamp-8/probe.patch`). Copy them as written.

1. `Layout`, directly after `sky_face_size: int = 128`:
```python
    obsidian_fill_color: tuple = (0.03, 0.03, 0.04, 1.0)
    obsidian_grid_color: tuple = (0.10, 0.10, 0.12, 1.0)
    highway_outline_color: tuple = (1.0, 1.0, 1.0, 1.0)
    crystal_spots: tuple = ((40.0, 45.0), (80.0, 22.0), (80.0, 68.0))
    crystal_per_cluster: int = 5
    crystal_seed: int = 11
    crystal_spread_m: tuple = (0.3, 1.2)
    crystal_radius_m: tuple = (0.4, 0.6)
    crystal_half_length_m: tuple = (1.3, 2.2)
    crystal_tilt_deg: tuple = (20.0, 30.0)
    rock_per_quadrant: int = 12
    rock_seed: int = 13
    rock_ring_m: tuple = (55.0, 90.0)
    rock_wall_margin_deg: float = 10.0
    rock_radius_m: tuple = (0.8, 2.0)
    rock_half_length_m: tuple = (0.0, 1.5)
    rock_tilt_deg: tuple = (60.0, 90.0)
    rock_sink: float = 0.5
    rock_spacing: float = 1.6
    rock_max_tries: int = 100000
```
   Sources:
   - Obsidian is the developer's "obsidian black"; the grid sits a step above the fill so the surface still shows its shape.
   - The white outline is the developer's.
   - Crystal spots: one cluster over the bowl's rim on the bisector, and two at r 80 m, 22-23 degrees off each wall. All are under the ceiling slab, clear of the middle hole (24 m), the coloured holes (84-140 m on the bisector) and the walls.
   - Crystal sizes and lean, and rock sizes: engineering choices for a cluster of 4-5 m long crystals and rocks up to about 3.3 m high.
   - Rock ring: inside the plaza (bowl rim 48 m, inner lip 98.9 m) with each rock's reach (radius plus half length, at most 3.5 m) clear of both.
   - Rock margin: the runway's P4 wall keep-out (10 degrees).
   - Rock spacing: the pock marks' rule (1.6 times the summed reach).

2. After `local_xy`, before `houses`:
```python
QUADRANT_SIGNS = ((1, 1), (-1, 1), (-1, -1), (1, -1))


def quadrant_rgba(lay, q):
    """Quadrant q's colour, the colour of the hole on its bisector (hole_angles_deg[q]), opaque."""
    rgb = lay.hole_colors[q]
    return [rgb[0], rgb[1], rgb[2], 1.0]


def mirrored_capsule(x, y, z, radius, half, tilt, toward, sx, sy):
    """A capsule record at (sx x, sy y, z), its lean reflected the same way."""
    t = math.radians(toward)
    return {"kind": "capsule", "center_mm": [mm(sx * x), mm(sy * y), mm(z)], "radius_mm": mm(radius),
            "half_length_mm": mm(half), "tilt_deg": round(tilt, 6),
            "tilt_toward_deg": round(math.degrees(math.atan2(sy * math.sin(t), sx * math.cos(t))), 6)}
```
   `QUADRANT_SIGNS[q]` is the sign of x and y in quadrant q, in `hole_angles_deg` order.

3. `houses(lay)`. The first statements inside `for sg in (1, -1):`, before `def put`:
```python
            start = len(out)
            outline = quadrant_rgba(lay, round(((90.0 * k + 45.0 * sg) % 360.0 - 45.0) / 90.0))
```
   The last statement inside that loop, after the roof-wedge loop:
```python
            for rec in out[start:]:
                rec["outline_color"] = outline
```
   The house on side sg of wall k lies toward bearing 90 k + 45 sg, which is its quadrant's bisector. For example, wall 0 at side −1 gives 315 degrees, quadrant 3, red.

4. `walls_and_highway(lay)`: the `bend` record gains, after `"sweep_deg"`:
```python
                "fill_color": list(lay.obsidian_fill_color), "grid_color": list(lay.obsidian_grid_color),
                "outline_color": list(lay.highway_outline_color)
```

5. Before `def sky_png(lay):`, the three generators:
```python
def crystals(lay):
    """Per quadrant one crystal feature per crystal spot (r, degrees in the first quadrant, mirrored):
    seeded capsules hanging from the ceiling, the upper end in the rock, each leaning its upper end
    toward the cluster's centre so the lower tips splay outward, in the quadrant's colour."""
    rng = random.Random(lay.crystal_seed)
    quad = []
    for r, deg in lay.crystal_spots:
        cx, cy = r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))
        caps = []
        for i in range(lay.crystal_per_cluster):
            phi = 360.0 * i / lay.crystal_per_cluster + rng.uniform(-20.0, 20.0)
            d = rng.uniform(*lay.crystal_spread_m)
            x = cx + d * math.cos(math.radians(phi))
            y = cy + d * math.sin(math.radians(phi))
            radius = rng.uniform(*lay.crystal_radius_m)
            half = rng.uniform(*lay.crystal_half_length_m)
            tilt = rng.uniform(*lay.crystal_tilt_deg)
            z = ceiling_height(lay, x, y) - 0.5 * half * math.cos(math.radians(tilt))
            caps.append((x, y, z, radius, half, tilt, phi + 180.0))
        quad.append(caps)
    out = []
    for q, (sx, sy) in enumerate(QUADRANT_SIGNS):
        for j, caps in enumerate(quad):
            out.append({"look": "crystal", "seed": lay.crystal_seed * 100 + q * len(quad) + j,
                        "fill_color": quadrant_rgba(lay, q),
                        "blocks": [mirrored_capsule(*c, sx, sy) for c in caps]})
    return out


def rocks(lay):
    """`rock_per_quadrant` seeded rock capsules on the plaza between `rock_ring_m`, at least
    `rock_wall_margin_deg` off the walls, mirrored into all four quadrants; each sunk `rock_sink` of
    its radius into the floor, any two at least `rock_spacing` times their summed reach apart."""
    rng = random.Random(lay.rock_seed)
    quad = []
    tries = 0
    while len(quad) < lay.rock_per_quadrant and tries < lay.rock_max_tries:
        tries += 1
        r = rng.uniform(*lay.rock_ring_m)
        deg = rng.uniform(lay.rock_wall_margin_deg, 90.0 - lay.rock_wall_margin_deg)
        radius = rng.uniform(*lay.rock_radius_m)
        half = rng.uniform(*lay.rock_half_length_m)
        tilt = rng.uniform(*lay.rock_tilt_deg)
        toward = rng.uniform(0.0, 360.0)
        x, y = r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))
        if any(math.hypot(x - c[0], y - c[1]) < lay.rock_spacing * (radius + half + c[3] + c[4]) for c in quad):
            continue
        quad.append((x, y, floor_height(lay, x, y) + lay.rock_sink * radius, radius, half, tilt, toward))
    out = []
    for q, (sx, sy) in enumerate(QUADRANT_SIGNS):
        for i, c in enumerate(quad):
            cap = mirrored_capsule(*c, sx, sy)
            del cap["kind"]
            out.append(dict({"look": "rock", "seed": lay.rock_seed * 100 + q * len(quad) + i}, **cap))
    return out


def bowl_paint(lay):
    """The bowl painted obsidian on the floor layer: the circle of `crater_radius_m` as two half arcs."""
    r = mm(lay.crater_radius_m)
    return {"layers": [2], "points_mm": [[r, 0.0], [-r, 0.0]], "arc_deg": [180.0, 180.0],
            "fill_color": list(lay.obsidian_fill_color), "grid_color": list(lay.obsidian_grid_color)}
```

6. `build(lay)`: directly after `failure = guard_failure(lay, grids, pocks)`:
```python
    rock_features = rocks(lay)
    if failure is None and len(rock_features) != 4 * lay.rock_per_quadrant:
        failure = "rocks: placed %d of %d" % (len(rock_features), 4 * lay.rock_per_quadrant)
```
   In the manifest, after `"modes": ["one_flag"],`:
```python
        "features": crystals(lay) + rock_features,
        "terrain_paints": [bowl_paint(lay)],
```

7. Docstring Contract gains these bullets:
   - "Houses: every record of a house carries its quadrant's hole colour as `outline_color`."
   - "Highway: the bend is `obsidian_fill_color` with `highway_outline_color` (white)."
   - "Bowl: one terrain paint on layer 2, the circle of `crater_radius_m`, in the obsidian colours."
   - "Crystals: per quadrant one crystal feature per `crystal_spots` entry (mirrored), capsules hanging from the ceiling with the upper end in the rock, in the quadrant's colour; one light each (12 of `k_max_local_lights`)."
   - "Rocks: `rock_per_quadrant` rock features per quadrant (mirrored), reach inside `rock_ring_m`, `rock_wall_margin_deg` off the walls, sunk into the floor; the generator refuses to write fewer."

Measured by probe `cave-revamp-8` (sanity: layer 2 at the origin −6000 mm and the first feature structure index 430, both matching `cave-revamp-6`):
- Bake: 538 structures (430 plus 60 crystal and 48 rock blocks), 60 features, 1 paint. `--check` exits 0.
- Crystals (60 capsules):
  - upper tip 1.13-1.57 m inside the ceiling;
  - lower tip at least 2.37 m below the ceiling and at least 24.3 m above the floor;
  - at least 6.0 m of rock above each upper tip, under the top surface.
- Rocks (48): lowest point at least 0.64 m under the floor; highest at most 3.26 m above it; reach between 53.1 m and 91.4 m from the centre; at least 8.3 m from either axis (wall half thickness 2 m).
- Lights: 12, one per cluster, at about 41.6 m (r 40 m clusters) and 36.9 m (r 80 m clusters), each in its quadrant's hue.
- The bend has the obsidian fill and grid and the white outline.
- Outlined non-feature structures: 78 per quadrant, the 14 house records after the bake's cut expansion, each in its own quadrant.
- Bowl paint: layer mask 4, two edges, no outline error; the origin and four points at 47 m are inside, four points at 49 m outside.
- Every test that depends on `//maps:ubd_cave` (43 targets) passes, apart from CR-10's three known `ubd_cave_map_test` cases, which CR-10 rewrites. `render:feature_mesh_smoke_test` passes (55.7 s).

### Public API sketch

None (map data).

### Blast radius

- No header changes. `//maps:ubd_cave`'s dependents rerun (43 test targets in the probe's query).
- Size: coder edits `gen_cave.py` and regenerates `ubd_cave.json`; tester edits `ubd_cave_map_test.cc`. About 30 coder turns.

### Derived data

- `ubd_cave.map.ubd` (build product). PNGs and sky image unchanged.
- Kernel hash, snapshot and wire format unchanged. Features and paints are map data; the paint is render only, and the rocks and crystals collide like any structure.
- GPU perf gate: the orchestrator runs it after this merge (it changes `maps/`). 108 feature blocks and 12 static lights are added on one map. A rise on the cave scenes is a deliberate cost; re-record if the gate flags it.
- `docs/status/maps.md`'s `ubd_cave` bullet (orchestrator, at merge).

## Acceptance criteria

- `bazel test //maps:cave_gen_check_test` passes, and rerunning the generator leaves `git status` clean.
- The plan's commits change no `.png`.
- `ubd_cave.json` has:
  - 60 `features` entries: 12 crystal, 48 rock;
  - one `terrain_paints` entry on layers [2];
  - the bend record with the three colour keys of Design 4;
  - every house record carrying an `outline_color` equal to one hole region's `outline_color`.
- Setting `rock_ring_m` to (55.0, 56.0) in a local edit makes `python3 maps/ubd_cave_source/gen_cave.py` print a "rocks: placed" failure and write nothing. The reviewer checks this by reading `build()`; it is not committed.
- The tester's tests below pass; `tools/merge_gate.sh --config=quiet` passes.

## Test contract

In `src/unbound/world/ubd_cave_map_test.cc`, a new section "dressing", on the baked map. The quadrant colour is always read from the hole region on that quadrant's bisector (`FourHolesOnTheBisectorsCarryTheirQuadrantColours` finds them), never a literal.

- `EachHouseIsOutlinedInItsQuadrantsColour`:
  - Every non-feature structure whose outline alpha is above 0.5 and whose rgb is not white has rgb equal (1e-6) to the outline of the hole in the quadrant of its centre (sign of x and y).
  - Each quadrant has at least 14 such structures (a house's 7 records, two houses; cut pieces add more).
  - Every non-feature structure whose centre lies in a house's box carries its quadrant's outline. The box is taken along wall k, in wall-local u (along the wall) and v (across it):
    - u within house centre ± (house half length + 0.5 m);
    - |v| between the wall half thickness and the wall half thickness + house depth + 0.5 m;
    - z at least the outer floor − 1 m.

    These are the Contract's house numbers. This catches a house record left without an outline; the wall's own pieces have |v| = 0 and lie outside the box.
- `TheHighwayIsObsidianWithAWhiteOutline`: the one `k_bend` structure's fill has every rgb component ≤ 0.05 and alpha 1; its outline is (1, 1, 1, 1).
- `TheBowlIsPaintedLikeTheHighway`: exactly one terrain paint; `layer_mask` == 1 << 2 (the floor layer); its fill equals the bend's fill. `pointInPaintOutline` (dep `:paint_outline`) holds at the origin and at r = crater radius − 1 m on 8 bearings, and fails at r = crater radius + 1 m on the same bearings.
- `ThreeCrystalClustersPerQuadrantHangFromTheCeilingInItsColour`. `map.features` holds exactly 12 entries with look `k_crystal`, 3 per quadrant by the sign of their first block's centre. For each crystal feature:
  - every block is a `k_capsule`, and the first block's fill rgb equals the quadrant hole's outline rgb;
  - per block, with the upper end U = centre + half_z · axis and the lower end L = centre − half_z · axis, where axis = (sin pitch cos yaw, sin pitch sin yaw, cos pitch):
    - U.z + radius lies above layer 3 at U's (x, y) by at least 0.5 m and below layer 4 there by at least 1 m;
    - L.z − radius lies below layer 3 at L's (x, y) by at least 1.5 m and above layer 2 there by at least 20 m.
- `TwelveRocksPerQuadrantSitSunkOnThePlaza`. Exactly 48 features with look `k_rock`, 12 per quadrant. Per rock, with reach = radius + half_z:
  - its centre bearing is at least 10 degrees off both axes;
  - r − reach is greater than the crater radius, and r + reach is less than the inner lip radius;
  - the lowest point (L.z − radius) lies below layer 2 at L's (x, y);
  - the highest point (U.z + radius) lies at most 4 m above layer 2 at the centre.
- `RocksAndCrystalsAreMirrorSymmetricAboutBothAxes`: for each feature's first-block centre (x, y, z), features of the same look exist with first-block centres (−x, y, z), (x, −y, z) and (−x, −y, z), each within 1 mm.
- Smoke: the map loads with these features (the existing `caveMap()` loader), and `TheOrbIsOneFloatingRunAtTheOriginWhoseTopCarriesTheStand` and `HighwayEndsAtItsLipsNothingStandsOverTheFloorJustOutsideThem` still pass. No feature stands at the origin or at the lips.
- Do not test: seeds, block counts per cluster, sizes, tilts, the exact obsidian or grid values, light colours, or `featureLights` (render; the count follows from the 12 crystal features by its contract).

## Playtest steps

The art critic, after the reviewer (F5), judges these scenes at 1280x720. They hold no playtest step.
- The issue's door scene: `scene_viewer --map ubd_cave --suit medium --spawn-xy 80000,-20000,10100 --camera free --camera-frame world --camera-at 124000,22000,16000 --look-at 124000,4000,14000`.
- The issue's upper-hatch scene: the same, with `--camera-at 121500,6500,16800 --look-at 121000,3500,14500`.
- Crystals: `--camera-at 60000,10000,14000 --look-at 28000,28000,40000`.
- Plaza with rocks and the obsidian highway and bowl: `--camera-at 35000,-80000,24000 --look-at 80000,-35000,10000`.
- Bowl edge: `--camera-at 0,-30000,13000 --look-at 40000,-60000,9000`.

The orchestrator closes or keeps ISSUE 26-12-20-06 by the critic's verdict on the two issue scenes; closing it goes to CR-8 (Scope).

Held step for the branch end (area MAP), what a camera cannot show:
- `./play --host`, `/force map ubd_cave`, 3D, 1280x720, light suit. Ski across the plaza between the bowl and the highway at full speed, through each quadrant's rocks.
  - Correct: a rock stops or deflects you like any solid; you never pass into one, stick in one, or get stuck on its top.
  - Wrong: passing through a rock, a jolt with no visible contact, or being held on a rock's top.

No existing step is superseded.

## Sequencing

1. Design 1-4 (fields, helpers, house outlines, bend colours) and the docstring bullets for houses and highway. Regenerate with `python3 maps/ubd_cave_source/gen_cave.py`, then run `bazel test //maps:cave_gen_check_test`.
2. Design 5-6 (crystals, rocks, bowl paint, `build()`) and the remaining docstring bullets. Regenerate, then run `bazel test //maps:cave_gen_check_test //src/unbound/world:ubd_cave_map_test`.
3. `tools/merge_gate.sh --config=quiet`.

Runs after CR-10. It touches `gen_cave.py` and `ubd_cave.json`, so it does not run in parallel with CR-11, CR-12 or CR-14. It is independent of CR-11's wedges: rocks reach at most 91.4 m and crystals hang at r ≤ 81.2 m, while the wedges start at 133 m.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Rock reach 55 − 3.5 = 51.5 > 48 and 90 + 3.5 = 93.5 < 98.9; measured 53.1 and 91.4. Test bounds sit inside the measured margins: 0.5 < 1.13, 1.5 < 2.37, 20 < 24.3, 1 < 6.0, 4 > 3.26.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Probe before ready: `probes/cave-revamp-8/` (BASE f6913c58f, on CR-10's patch), sanity lines matched, no prober fixes.
- [x] Playtest steps hold only what a human must feel; looks go to the art critic; no step superseded.
- [x] No new dependency edge; no shared header; size fits.
- [x] Simulation invariants hold (map data; features collide as structures, already supported).
- [x] Open questions empty.
