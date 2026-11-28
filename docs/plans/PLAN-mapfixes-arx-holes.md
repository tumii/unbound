# PLAN-mapfixes-arx-holes: arx_novena_ta terrain carves inside the aqueduct's footprint

Status: ready
Pair: low (one map source, regions only, edited by a throwaway script from two written rules; every number below; no code)
Backlog source: docs/backlog/map-fixes-continued.md (Arx bullets for screenshots 093422 and 094045). Part 5 of the map-fixes-continued series: part 1 PLAN-hud-stamp-map-line, part 2 PLAN-mapfixes-dc-pagodas, part 3 PLAN-mapfixes-arx-5, part 4 PLAN-mapfixes-arx-6.
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runs after PLAN-mapfixes-arx-6 has landed. All three Arx plans edit `maps/arx_novena_ta_source/arx_novena_ta.json`. This one touches only its `regions` array, and the other two touch no region.

Draft, verbatim:
- "screenshot_20261127_093422 render artifact: there seem to be holes in the mesh (you can see below the map)"
- "screenshot_20261127_094045 more artefacts in the terrain mesh at the aqueduct bends (near the side-cities)"

## Goal

Nowhere along the aqueduct can the player see through the terrain to below the map. Today, sky shows through small slits and spots just outside the ledge's outer edge at all four bends, at the bends' inner edge, and in a 1 cm strip along every line's outer faces. The screenshot shows the spots along a bend's outer rim.

## Scope

- In, all in the `regions` array of `maps/arx_novena_ta_source/arx_novena_ta.json`:
  - the 32 bend sector carves (8 per bend) rebuilt so they lie inside the bend's plan footprint;
  - every line trough carve rectangle narrowed so it lies inside the line's outer faces.
- In: one sentence in the `arx_novena_ta` bullet of `maps/tools/README.md` (line ~207).
- Out:
  - Structures (arx-5, arx-6), other regions (classic hole carves, base carves), region z ranges, the converter (`ta_ride.py`, whose "grown by 0.25 m" rule made these carves) and the classic `ta_arx_novena`.
  - Terrain that pokes into the inner corner of the plaza bend (see Current state): arx-5's bend plate buries it.

## Current state

- Each bend is one `k_bend` structure: ride radius 7500, thickness 3060, sweep -90..90 (a half pipe opening upward), bend_radius 20480, bend_deg 90. Its plan footprint is the annulus r ∈ [bend_radius - (radius + thickness), bend_radius + radius + thickness] = [9920, 31040] about its centre, over phi ∈ [0°, 90°]. phi is measured counter-clockwise from the bend's yaw.
- Each line's arcs have the same cross-section. So the footprint across a line is |offset| ≤ 10560 from its axis, where the ledge meets the straight outer wall.
- Probe `mapfixes-cont-3` (`generated/probe/mapfixes-cont-3/`, BASE 10ad882; the map is unchanged since 0cfb6cb; sanity lines reproduce round 2 exactly).
  - Bend structures (world; manifest = world (-x, -y), and a manifest `yaw_deg` is world yaw - 180):

| bend | world centre (x, y) | world yaw | manifest centre | sector regions (baked index) |
|---|---|---|---|---|
| b0 (team 2 plaza) | (-307199.808, 389119.913) | 90 | (307199.808, -389119.913) | 340–347 |
| b1 (C, east) | (307200.240, -20480.234) | 0.001 | (-307200.240, 20480.234) | 348–355 |
| b2 (C, west) | (-307199.872, 20479.945) | 180 | (307199.872, -20479.945) | 356–363 |
| b3 (team 1 plaza) | (307200.182, -389119.829) | -90 | (-307200.182, 389119.829) | 364–371 |

  - Bend sectors today: 4-vertex polygons. Inner vertices sit at r 9910 (10 mm outside the inner edge), so the inner chords reach in to r ≈ 9835. Outer vertices sit at r 31288 (31241.6 on the two end sectors), so the outer edges stick out up to 248 mm past r 31040.
  - Sector k (k = 0..7) spans phi [max(0, 11.25k - 1.445), min(90, 11.25(k+1) + 1.445)]: 0–12.695, 9.805–23.945, …, 77.305–90. Neighbours overlap by 2.89° (0.5 m at the inner rim). Every sector is void `z_span` from 0.5 m under the bend's ride floor (zlo 48171.6 at b0, 49451.6 at b1/b2, 48176.7 at b3) to 176500.
  - Line carves today: void `z_span` rectangles 8 m long whose across edges sit at axis ± 10570, so a 10 mm strip outside each outer face is carved. Manifest axes: C y 0.054, N y 409600.067, S y -409599.976, W x -327680.42, E x 327679.871. Vertex counts at HEAD put them at about 260 (C 77, N 45, S 45, W 48, E 47), including the gate rectangles (zlo 37945.6) and the 250 mm overlaps into each bend.
  - See-through test: no terrain triangle and no structure from 25 m under to 60 m over the surface seen from above.
    - Of round 2's 2782 "visible" samples, 142 are see-through. All of them lie at a bend's outer edge (r 31044–31275), at its inner edge (r 9845–9891), or in the W flank strip at manifest offset -10570 (gates by arcs 1014/1301, regions 270–274).
    - Fine rings: see-through at r 31060 and 31140 in periodic intervals at the sector vertices (99–198 samples of 7200 per bend), and at r 9900 at the inner chords' midpoints (39–91 per bend). At r 31020 and r 9940 there is one sample per bend, at phi 161.35, outside the bend.
    - Line cross-sections at offsets 7400–11200 (none inside the 10 mm strip, except W through lattice phase): no see-through.
    - Round 2's larger clusters about 25 m and 12 m from the bend centres are terrain hidden under the half-pipe shell, not holes.
  - Pokes (terrain with air above it and a structure below it, inside a bend's footprint): one cluster, at b0, of 4 samples (0.25 m²) at r 9737–9852, phi 35.7–41.9, terrain 53.86 m. The other pokes are 1–9 single samples per bend. The b0 cluster lies inside the arx-5 bend plate (r 12980, top 56.0 m at b0 and b3), which buries it.
- Tests: `src/unbound/world/arx_novena_ta_test.cc` `AqueductEndsRunIntoTheHill` checks "trough carve inside" at manifest x ±38000 on N/S (offset 0). That still holds. No test pins carve vertices.

## Design

Rule, fixed before probe round 3: a see-through sample inside a carve polygon and outside the shell footprint means the carve is trimmed to the footprint. The new carves sit 20 mm inside the footprint. The terrain they leave uncut (≤ 21 mm wide) lies under the ledge or behind the wall, and the cut edge never lands exactly on a structure face.

### 1. Bend sectors (32 regions)

For each bend, find the k_bend structure in the manifest (4 of them; centres as in the table) and its 8 sector regions. A region is a sector when it is a void `z_span` polygon with 4 vertices, two of them at distance 9910 ± 2 and two at 31241–31289 from that bend's centre. The script asserts exactly 8 per bend and replaces each in place: same index, `sign`, `extent`, `base_layer`, `z_min_mm` and `z_max_mm`; only `points_mm` changes.

Sector k gets a phi range [a, b], identified by matching its current vertices' phi:
- a = max(0, 11.25k - 1.445) and b = min(90, 11.25(k+1) + 1.445);
- n = ceil(b - a) steps (15 for k = 1..6, 13 for k = 0 and 7);
- phi_i = a + i (b - a) / n.

In the manifest frame, with θ0 the bend's manifest `yaw_deg` and centre (cx, cy), the points are:
- outer: (cx + 31020 cos(θ0 + phi_i), cy + 31020 sin(θ0 + phi_i)) for i = 0..n;
- then inner: (cx + 9940 cos(θ0 + phi_i), cy + 9940 sin(θ0 + phi_i)) for i = n..0.

This gives 2(n + 1) points (32, or 28 for the end sectors), rounded to 3 decimals, in the same turning sense as today's polygon (today: inner at a, outer at a, outer at b, inner at b). The script keeps whichever sense today's polygon has (signed area sign).

Check of the numbers:
- outer chords sag at most 31020 (1 - cos(0.4713°)) = 1.05 mm, so the outer edge stays in [31018.9, 31020];
- inner chords stay in [9939.6, 9940];
- so every sector lies in [9920, 31040];
- the inner overlap of neighbours stays 2.89°, which is 501 mm at r 9940.

### 2. Line rectangles

A region is a line rectangle when it is a void `z_span` polygon with 4 vertices whose across coordinate, for one line, is within 1 mm of axis + 10570 at two vertices and of axis - 10570 at the other two. Across means y for C/N/S and x for W/E, with the manifest axes from Current state.

Each across coordinate moves to axis ± 10540, keeping its side. Along coordinates, z range, order and every other field stay as they are. The script prints the count per line; the commit message names it (expected about 260).

At a bend join, the trimmed corners sit at offset ±10540, which is r 9940 and 31020 from the bend centre. That matches the new sectors, which they overlap by 250 mm.

### 3. README

Append to the `arx_novena_ta` bullet: "The terrain carves under the aqueduct stay 2 cm inside its outer faces and edges (the bend carves follow the curve in steps under 1°), so no slit opens beside the ledge."

### Public API sketch

No code API change. The contract is the baked `maps/arx_novena_ta.ubdmap`, read through `loadMap`, `GameMap::regions` and `region_points`, `topSurfaceHeight` and `sampleGround` (`world/top_surface.hpp`, `world/map_data.hpp`), in world coordinates. Footprint relations come from the map's own structures:
- For each `k_bend` structure B: r_in = B.bend_radius_mm - (B.radius_mm + B.thickness_mm) and r_out = B.bend_radius_mm + B.radius_mm + B.thickness_mm; phi is counter-clockwise from B.yaw_rad over [0, B.bend_rad].
- For a line: w = arc radius_mm + thickness_mm of the line's arcs (the same value as for the bends).
- No carve outside the footprint: every vertex of every void `z_span` polygon whose vertices all lie within r_out + 300 of a bend centre and inside phi [0, 90°] satisfies r_in + 20 - 1 ≤ r ≤ r_out - 20 + 1. Every line rectangle (as defined in Design 2, with w + 10 for 10570) has its across offsets at ±(w - 20) ± 1.
- Carve still there: every point at r ∈ {r_in + 25, (r_in + r_out)/2, r_out - 25}, phi ∈ [0°, 90°], lies inside at least one void `z_span` polygon of the map.
- Ground not cut beside the footprint: `topSurfaceHeight` equals `sampleGround(...).height_mm` (as in `AqueductEndsRunIntoTheHill`) at r = r_out + 30 and at r = r_in - 30 for phi ∈ [3°, 87°], on all four bends.

### Blast radius

- No header changes. `rdeps(//..., //maps:arx_novena_ta_ubdmap)`: 3 targets, all data or tests.
- Files:
  - coder: `arx_novena_ta.json` (regions only) and `maps/tools/README.md`;
  - tester: `src/unbound/world/arx_novena_ta_test.cc`.
- About 20 coder turns (one script, one bake, one README line).

### Derived data

- The baked `maps/arx_novena_ta.ubdmap` (build product). The region index is rebuilt by the bake.
- `ta_arx_novena` (classic) and `ClassicPairTest`: unaffected. The pair test compares layers, objectives, spawn zones and (skipped for hand-edited defaults) structures, never regions (`src/unbound/world/classic_maps_test.cc` lines 340–405). Region count and order stay the same.
- `docs/status/maps.md`: the orchestrator adds "the terrain carves under the aqueduct stay inside its faces" to the `arx_novena_ta` entry.

## Acceptance criteria

- In the manifest's `regions`, exactly 32 regions changed by Design 1 (8 per bend) and the line rectangles by Design 2. The diff shows nothing else in the file, and no `z_min_mm`, `z_max_mm`, `sign`, `extent` or region count changes.
- The commit message names the count of line rectangles per line.
- The tester's tests (Test contract) pass on the baked map, on all four bends and all five lines.
- `maps/tools/README.md` carries the sentence of Design 3.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

From the API sketch, for each of the four bends (found as the map's `k_bend` structures) and each of the five lines:
- Vertex bounds of the bend sectors (all vertices of each), and the line rectangles' across offsets at ±(w - 20) within 1 mm. Boundary: a vertex at r_out - 19 passes, one at r_out - 18 fails the rule (stated, not constructed).
- Coverage: the three radii × phi from 0° to 90° in 0.5° steps, each point inside some void `z_span` polygon. The tester writes its own point-in-polygon over `region_points`.
- Uncut ground beside the footprint: r_out + 30 and r_in - 30, phi 3°–87° in 0.25° steps, `topSurfaceHeight` == `sampleGround` height.
- Lines: at the stations of the existing trough test (C x ∈ {-150000, -60000, 70000, 150000}, N x ∈ {-290000, -150000, -50000, 10000}, S x ∈ {290000, 150000, 50000, -10000}, W y ∈ {60000, 150000, 260000, 350000}, E y ∈ {-60000, -150000, -260000, -350000}, manifest), at offset ±(w + 5): `topSurfaceHeight` == `sampleGround` height.
- Keep `AqueductEndsRunIntoTheHill` unchanged.
- Not to test: the step count n, exact vertex coordinates, the number of line rectangles, zlo values, or the render mesh.

Smoke: `classic_maps_test` and `arx_novena_ta_test` load the baked map; no new smoke.

## Playtest steps

- P-MAP-109 No see-through at the aqueduct:
  - Setup: `bazel build //...`, then `cp -f bazel-bin/maps/*.ubdmap maps/`, then `./play --host`, then `/force map arx_novena_ta`.
  - Ride or jet along the outer ledge of each of the four bends (both plaza corners, both ends of the centre line), looking down over the outer edge and the inner edge. Then walk along the W and E gates' outer walls.
  - Correct: ground meets the ledge edge and the outer wall without any sky-coloured spot or line, as in the spot of screenshot 093422.
  - Wrong: a light spot or hairline beside the ledge, or a grass sliver standing above the ledge's outer edge (terrain left uncut within 2 cm of the edge and higher than the ledge).

## Sequencing

1. Throwaway script (not committed) over `arx_novena_ta.json`: Design 1, with its count assertion, then Design 2, with its count print. Then bake: `bazel build //maps:arx_novena_ta_ubdmap`. This step builds alone.
2. README sentence.

## Out of scope / follow-ups

- `maps/tools/ta_ride.py` writes its carves 0.25 m wider than the shell (README rule 7, "grown by 0.25 m"), so every TA ride conversion gets these slits, including the classic `ta_arx_novena`. This is a backlog item for the developer, not part of this map fix.
- Single poke samples at b1–b3 (1–9 samples each, below cluster size): no fix. The playtest watches for them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no code API; contract stated as relations).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (chord sag, overlap, join radii).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan, or from probe `mapfixes-cont-3`.
- [x] Geometric premises carry a probe result (`generated/probe/mapfixes-cont-3/`, BASE 10ad882, sanity passed); derived data is listed.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared header; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
