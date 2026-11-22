# PLAN-classic-ta-arx-ride: Arx Novena's aqueduct ride as one continuous trough with round corners

Status: ready
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (TA part), plus the developer's planning-session requirement of 2026-11-22: "the arx aqueducts may not have a fitting fitter arm, so you may extend it to achieve the smooth S ride over the whole map, including corners etc. This is a must."
Concept sources: none (map import tooling; no concept CSV row covers it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On `ta_arx_novena` (and its default `arx_novena_ta`), skiing the aqueduct should be one smooth S, as in Tribes: Ascend. The ride runs from the south-west end near (-51.2, -409.6) over the two east corners, the dip, the centre hump and the two west corners to the north-east end near (51.2, 409.6).
Today only the eight long `_HP` straights are troughs. The 10.24 m waterway half sections that extend them (`SM_ArxNovena_WW`, `SM_ArxNovena_WW_01`, ...) and the corner pieces are voxelized as buildings, which leaves 2 m stairs in the trough and blocked corners (screenshots 2026-11-22 14:36 and 14:42).

## Scope

- In:
  1. A ride network built from the bundle: the `_HP` straights plus the mirrored pairs of 10.24 m waterway half sections become trough arcs along shared axis lines, one arc per constant-slope run of the sampled floor. Each corner where two perpendicular lines end at the same floor height becomes one level concave bend (quarter turn).
  2. Ramps (`SM_ArxNovena_WW_Ramp`, 8 instances) stay single sloped trough arcs fitted as today's half pipes are.
  3. The other waterway meshes (the diagonal corner pieces, the one-sided `WW_02`/`WW_07` pieces, `WW_13_Grate`) are dropped, not voxelized.
  4. Water meshes (name contains `water`, any case) are skipped on every TA map. That is `SM_ArxNovena_WW_Water_01/02` on Arx and the puddle meshes on Raindance; no other TA map has any.
  5. One network-wide shell thickness, building boxes cut out of every network arc's and bend's open trough space, and terrain carved under them.
  6. `ta_arx_novena` and `ta_raindance` regenerated; `maps/tools/README.md` describes the rules.
- Out:
  - The building shape fit, flag stands without pedestals, near-flag open interiors and twin bases on TA: plan `PLAN-classic-ta-shape-fit` (the next TA plan; it builds on this one and keeps the ride as it is).
  - Engine changes (no sloped or tilted bend; corners stay level, see Design).
  - Issue 26-11-22-05 (arc band slivers on sloped troughs, oblique cylinders, corvette core bore) stays open.
  - The water channel `WW_Water_02` beyond the two ride ends (the original continues as a narrow water channel; we end the ride there).

## Current state

- `maps/tools/ta_to_source.py` (read for this plan; unchanged since 5be5273):
  - `instance_class` returns `skip | half_pipe | hull | building` (first match: hidden or force field, centre outside bounds, extent < `SMALL_M` 3 m, `FOLIAGE_RE`/`ROCK_RE`, `HALF_PIPE_RE`, `HULL_RE`, else building).
  - `_convert` fits each half pipe with `mesh_solid.fit_trough(triangles, TROUGH_RADIUS_M=11)` and writes one concave arc per instance:
    - `yaw_deg` = fit yaw - 90, `length_mm`, `radius_mm` 11000, `sweep_deg` from the chord, `sweep_start_deg` = -sweep/2, `concave` true;
    - `thickness_mm` from `_trough_thickness` (median depth to the building voxels below, 1 to 16 m), `slope`, `ground_relative` false.
    - Triangles wholly below `fit["cut_z"]` stay building triangles.
  - It cuts the open trough space out of the voxel boxes (`_arc_band(boxes, fit, frame, False)`) and writes 8 m void z-span carves per trough (`_trough_carves`).
  - Every other waterway mesh is a building today.
- The engine (`src/unbound/world/map_compile_lib.hpp`, `unbound/structure/structure_primitive.hpp`):
  - An arc's `slope` shears it: every cross-section stays vertical in its plane local y = const, lifted by slope * local y. So two collinear arcs whose floors agree at their shared end plane have identical end cross-sections.
  - Kind `bend` takes the arc's cross-section keys (`radius_mm`, `sweep_deg`, `sweep_start_deg`, `concave`, `thickness_mm`) plus `bend_radius_mm` and `bend_deg` in (0, 360]. Its centreline is a horizontal circle of radius `bend_radius_mm` about (center_x, center_y) at center_z. Revolution angle phi runs from 0 at the yaw direction, counter-clockwise seen from +z.
  - A concave corner needs `bend_radius_mm >= radius_mm + thickness_mm`.
  - A bend cannot slope or tilt.
  - `markJoinedPipeEnds` joins level arc ends and bend ends that meet within 1 mm with equal radius, thickness and concavity; a sloped arc never joins (its ends keep their end faces; collision is unaffected).
- Today's Arx trough arcs have `thickness_mm` 4952 to 5199 (`maps/ta_arx_novena_source/ta_arx_novena.json`).
- The level bundles are not committed. Extracted copies are at `/ai/unbound/generated/probe/ta-extract-5/data/TrCTF-*.{ta.json,heights.f32}`.

### Measured (probes, data `generated/probe/ta-extract-5/data`)

- ta-fit-2 (`generated/probe/ta-fit-2/`, BASE 5be5273):
  - The ride meshes on Arx: `WW_HP_01` x2, `WW_HP_02` x2, `WW_HP_03` x4 (fit chord 20.64, sweep 139.5), `WW_01` x70 and `WW` x22.
    - The 10.24 m half sections (fit chord 10.32) come in mirrored pairs: two instances at one origin, axes parallel, one mirrored.
    - Four `WW` meshes are not half sections: the diagonal corner pieces, two per corner.
  - Also present: `WW_Ramp` x8, `WW_02` x2, `WW_07` x2, `WW_13_Grate` x2, `WW_Water_01/02` x2 each.
  - Every corner lies in a 20.48 m square between the end of one straight and the start of the perpendicular one.
  - The `_WW` names occur only on Arx (grep of all extracted bundles).
- ta-fit-5 (`generated/probe/ta-fit-5/`, BASE 1ad423f; sanity passed):
  - Applying the rules of this plan (the network part) to Arx gives 5 axis lines, 13 constant-slope segments, 4 corners and Δ = 8.972 m.
    - Δ = 8.972 m is the median of (fit axis height − sampled floor) over 3244 samples on the `_HP` straights; p10 and p90 are both 8.972. It agrees with the value derived from probes ta-fit-2 and ta-fit-3.
    - Every corner has bend radius 20.480 m, d1 = d2 = 20.480 m, and yaw −90, −180, 0 and 90 degrees.
    - The corners' floors are 103.700 / 104.980 / 104.980 / 103.700 m, the axis 112.672 / 113.952 m.
    - Every segment and bend end matches another within 0.000 m, except the two network ends at (−51.2, −409.6, 119.7) and (51.2, 409.6, 119.7).
    - The network is point-symmetric about the origin. Line 2 (x = 327.68) runs: down 0.0623 from y −389.12 (floor 103.70) to y −204.87 (93.46), level to −184.37, up 0.0625 to −20.48 (104.98). Line 3 is its mirror.
  - The waterway sections are excluded: 8 of them span 20.48 or 30.80 m along their axis (the diagonal corner pieces); the 4 `WW_02`/`WW_07` are unpaired.

## Design

### Modules and files

All stdlib Python in `maps/tools/`; no C++, no new dependency edge:
- New `ta_ride.py`: the ride network, pure functions only. It imports `mesh_solid` (for `fit_trough`, `TROUGH_THICKNESS_M`, `TROUGH_CUT_MARGIN_M`).
- `ta_to_source.py`:
  - instance classes `ride_section`, `ride_ramp` and the water skip;
  - network arcs and bends in place of the per-half-pipe arcs;
  - thickness, band cuts and carves for them;
  - the summary line.
- `BUILD.bazel`: `ta_ride.py` added to the `ta_to_source_test` srcs; the tester adds `ta_ride_test` (srcs `ta_ride.py`, `mesh_solid.py`, `interior_solid.py`, `ta_ride_test.py`).
- `README.md` ("ta_to_source.py" rules 4 and 7).
- Regenerated: `maps/ta_arx_novena_source/ta_arx_novena.json`, `maps/ta_raindance_source/ta_raindance.json` (`_layer0.png` byte-identical).

### Rules (in `_convert` order)

1. Classes. Same order as today, with three changes:
   - after the foliage/rock test, a name matching `WATER_RE = re.compile(r"water", re.I)` is `skip`;
   - after `HALF_PIPE_RE` and `HULL_RE`, a name matching `RAMP_RE = re.compile(r"_WW_Ramp$", re.I)` is `ride_ramp`;
   - one matching `RIDE_FAMILY_RE = re.compile(r"_WW", re.I)` is `ride_section`.
   - Order: `_HP` names (half pipes) are tested before the ride family, so `SM_ArxNovena_WW_HP_01` stays a half pipe.
2. Sections:
   - Every `ride_section` instance becomes a `ta_ride.RideSection`: its axis yaw is the direction of the instance's local x axis in our frame. That is importer column 0 (m[0], m[4], m[8]) mapped to (m[0], −m[8], m[4]), reversed (yaw + 180 degrees) for a mirrored instance (determinant of the 3x3 part < 0). Its origin is the instance translation in our frame, (m[3], −m[11], m[7]). The axis is used only up to direction (pairs and lines compare yaw modulo 180).
   - `section_pairs` keeps the pairs.
   - Every other `ride_section` instance is dropped: unpaired, or longer than `SECTION_MAX_ALONG_M` along its axis.
3. Network: `ta_ride.ride_network(pairs, pipe_fits)`, with `pipe_fits` = (triangles, fit_trough fit) of every half pipe.
4. Building triangles from the ride:
   - from each half pipe, those wholly below its `fit["cut_z"]` (as today);
   - from each pair, those whose every vertex lies below `network.cut_z(x, y)`.
5. Arcs and bends: one arc per `RideArc` (`arc_structure`), one bend per `RideBend` (`bend_structure`), all with the network thickness T (rule 6). Each `ride_ramp` instance becomes one arc exactly as today's half pipe arc, with its own `_trough_thickness`. Manifest `structures` order: pedestals, boxes, cylinder arcs, network arcs (line order, then increasing a), bends (corner order), ramp arcs.
6. Thickness: T = the median of `_trough_thickness(arc_fit(arc), cells)` over the network arcs, clamped to at most min over bends of (bend_radius − 11 − 0.01) m, at least 1.0 m. With today's values (about 5 m) and bend radius 20.48 m the clamp does not bind.
7. Band cut:
   - `_arc_band(boxes, arc_fit(arc), frame, False)` per network arc.
   - `bend_band(boxes, bend, frame)` per bend:
     - boxes whose footprint meets the bend's quadrant square (from the centre C to C + (r + w + 0.25) (u(yaw) + u(yaw + 90)), with w = chord/2) are first split at the square's edges and on 4 m lines from its low corner;
     - each piece inside the square whose footprint distance range from C meets [r − w, r + w] loses its part between lo = axis − sqrt(11² − bmin²) and the rim height axis − sqrt(11² − w²), with bmin = the least |d − r| over the piece's footprint (0 when it straddles radius r).
   - Ramps cut nothing (they lie inside the network trough).
8. Carves:
   - `_trough_carves(arc_fit(arc), frame, z_max_mm)` per network arc.
   - Per bend, 8 polygons, one per 11.25 degree sector phi_k = k · 11.25 deg:
     - points C + (r − w − 0.25) u(yaw + phi_k), C + (r − w − 0.25) u(yaw + phi_k+1), then C + ((r + w + 0.25) / cos(5.625 deg)) u(yaw + phi_k+1), C + (... ) u(yaw + phi_k), counter-clockwise;
     - "sign" void, "extent" z_span, "base_layer" 0, z_min_mm = (axis − 11 − 0.5) m, z_max_mm as the other carves.
   - Ramps carve nothing.
   - The carved terrain for burial counts the bend carves as well. `_inside_polygon` needs convex counter-clockwise polygons; each sector polygon is one.
9. Everything else is unchanged:
   - `drop_buried`, `drop_low_patches`, `clear_flags`, pedestals and spawns;
   - the hole carves (they run before the trough carves, as today).

### Public API sketch (`maps/tools/ta_ride.py`)

```python
SECTION_MAX_ALONG_M = 10.5     # a 10.24 m half section; the diagonal corner pieces span 20.48 / 30.80
PAIR_EPS_M = 0.05              # pair origins coincide (measured: equal to 1e-4 m)
PARALLEL_SIN = 0.01            # axes parallel within 0.57 deg
LINE_OFFSET_M = 0.2            # members on one axis line
SPAN_GAP_M = 0.1               # spans closer than this form one interval
PROFILE_STEP_M = 0.5
PROFILE_OFFSET_M = 0.3         # floor samples 0.3 m either side of the axis (off the pair seam)
PROFILE_TOL_M = 0.05           # a segment's samples lie within this of its chord line
LEVEL_SNAP_M = 0.05            # a segment rising less than this end to end is made level
CORNER_MAX_M = 40.0
CORNER_MATCH_M = 0.5
CORNER_SLOPE_MAX = 0.07        # corners meet a level and a 0.0625 line on Arx
CORNER_FLOOR_M = 0.05
BEND_SECTORS = 8


@dataclass(frozen=True)
class RideSection:
    """\\brief One waterway half section instance: yaw_rad of its axis (our frame), origin
    (x, y, z) metres, mirrored (bool), triangles (our frame)."""


@dataclass(frozen=True)
class RideArc:
    """\\brief A constant-slope run of one axis line: start and end (x, y, floor) metres, the
    floor being the sampled ride floor; direction from start to end."""


@dataclass(frozen=True)
class RideBend:
    """\\brief A level quarter-turn corner: centre (x, y), bend_radius metres, yaw_deg (the
    direction of phi = 0, counter-clockwise to phi = 90), floor metres."""


@dataclass(frozen=True)
class RideNetwork:
    """\\brief arcs (list of RideArc), bends (list of RideBend), delta (axis height minus sampled
    floor, metres), chord (metres), lines (list of (d, p) axis lines), and cut_z(x, y)."""


def section_pairs(sections):
    """\\brief (pairs, dropped): the mirrored pairs of half sections and the indices of the rest.
    \\detail A section is a candidate when its triangles span at most SECTION_MAX_ALONG_M along
    its axis (projection on (cos yaw, sin yaw) through its origin). Candidates are paired greedily
    in input order: i with the first later unpaired j whose origin lies within PAIR_EPS_M (3D),
    whose axis is parallel (|sin(yaw_i - yaw_j)| <= PARALLEL_SIN) and whose mirrored flag differs.
    A pair is (yaw_i, origin_i, triangles_i + triangles_j). dropped: indices of non-candidates and
    unpaired candidates, ascending. Pure."""


def profile_segments(samples, s0, s1):
    """\\brief The constant-slope runs (a0, a1, f0, f1) of a floor profile over [s0, s1].
    \\pre samples: (a, floor) with strictly increasing a, at least 2, all within [s0, s1].
    \\detail Greedy from the first sample: a run grows sample by sample while every sample between
    its first and its current last lies within PROFILE_TOL_M of the straight line through those
    two; when sample j breaks it, the run ends at sample j - 1 and the next run starts there (runs
    share their break sample, so consecutive runs meet exactly). The first run is extended to s0
    and the last to s1 along their own slope. Then every run whose |f1 - f0| <= LEVEL_SNAP_M is
    made level at (f0 + f1) / 2 and its neighbours' shared ends move to that height. Pure."""


def corner_bend(end1, end2):
    """\\brief The RideBend joining two open line ends, or None.
    \\detail An end is (point (x, y), outward unit direction o along its line, floor, slope of its
    run). None unless |o1·o2| <= 0.01 (perpendicular), |slope| <= CORNER_SLOPE_MAX at both,
    |floor1 - floor2| <= CORNER_FLOOR_M, and the lines' intersection P lies ahead of both ends
    at distances d1, d2 > 0 with |d1 - d2| <= CORNER_MATCH_M and max(d1, d2) <= CORNER_MAX_M.
    Then r = (d1 + d2) / 2, centre C = P - r (o1 + o2), floor = (floor1 + floor2) / 2, and yaw_deg
    is the angle of (end - C) / r of the end from which the other lies counter-clockwise (the
    cross product of the two unit vectors > 0). Pure."""


def ride_network(pairs, pipe_fits):
    """\\brief The RideNetwork of the section pairs and the half pipes.
    \\detail Members: each pair (axis (cos yaw, sin yaw) through its origin) and each half pipe
    (its fit's yaw and centre). Lines: a member joins the first line whose direction is parallel
    (PARALLEL_SIN) and whose offset from the member's point is <= LINE_OFFSET_M; a line's
    direction is made to point +x (or +y when x is 0). Per line, members' spans (projection of
    their triangles) are merged into intervals (gap <= SPAN_GAP_M). Per interval, the floor
    profile is sampled every PROFILE_STEP_M from s0 + 0.25 to s1 - 0.25: the highest triangle of
    the line's members under each of the two points PROFILE_OFFSET_M either side of the axis,
    averaged over those that hit; profile_segments gives the arcs. delta = median over the half
    pipes' samples (their span less 1 m at each end) of (fit axis height there - sampled floor);
    chord = median of the half pipes' fit chords. Corners: open interval ends (both ends of every
    interval) are tried pairwise in order (line order, then start before end), each end used
    once, with corner_bend. cut_z(x, y) = the sampled floor at the nearest line's projection
    (linear between its arc ends) + delta - 11 - mesh_solid.TROUGH_THICKNESS_M -
    mesh_solid.TROUGH_CUT_MARGIN_M. Deterministic. Raises ValueError when pipe_fits is empty and
    pairs is not (delta has no reference)."""


def arc_fit(arc, delta, chord):
    """\\brief A fit_trough-shaped dict for _arc_band, _trough_carves and _trough_thickness:
    center = (midpoint x, y, mean floor + delta), yaw_rad = direction angle, length, slope =
    (f1 - f0) / length, chord. Pure."""


def arc_structure(arc, delta, chord, thickness_m, frame):
    """\\brief The manifest arc: {"kind": "arc", "center_mm": the axis at mid-length (frame =
    (cx, cy, z_off) maps our frame to manifest mm), "yaw_deg": direction - 90, "length_mm",
    "radius_mm": 11000.0, "sweep_deg": 2 asin(chord / 22) in degrees, "sweep_start_deg":
    -sweep / 2, "concave": True, "thickness_mm", "slope": rounded to 1e-6 (0.0 for a level arc),
    "ground_relative": False}, mm rounded to 1e-3. Pure."""


def bend_structure(bend, delta, chord, thickness_m, frame):
    """\\brief The manifest bend: {"kind": "bend", "center_mm": (C, floor + delta), "yaw_deg",
    "radius_mm": 11000.0, "sweep_deg", "sweep_start_deg": -sweep / 2, "concave": True,
    "thickness_mm", "bend_radius_mm", "bend_deg": 90.0, "ground_relative": False}. Its two ends
    (C + r u(yaw), C + r u(yaw + 90) at the axis height) coincide with the joined arcs' end axis
    points. Pure."""


def bend_carves(bend, delta, chord, frame, z_max_mm):
    """\\brief The BEND_SECTORS void z_span polygons of rule 8, in increasing phi. Pure."""
```

`ta_to_source.bend_band(boxes, bend_fit, frame)` (rule 7) lives next to `_arc_band`. It raises `ValueError` ("bend yaw ... is not a multiple of 90 degrees") for a bend whose yaw is not a multiple of 90 within 1e-6; on Arx all four are.

### Blast radius

- No C++. Python: `ta_ride.py` (new), `ta_to_source.py`, `BUILD.bazel`, `README.md`; rdeps of `ta_to_source.py`: only `//maps/tools:ta_to_source_test`.
- Data: `ta_arx_novena.json` and `ta_raindance.json`. Each TA source has 42 dependent targets (`bazel query 'rdeps(//..., //maps:ta_arx_novena_source/ta_arx_novena.json)' | wc -l`), 13 of them tests.
- Size: 4 code files plus 2 sources, one subtree (`maps/tools`, `maps/ta_*_source`); about 60 to 90 coder turns.

### Derived data

- In scope: the two regenerated sources. The defaults `arx_novena_ta` and `raindance_ta` and the `classic_ta` pack follow by genrule. `ClassicPairTest` keeps pinning classic and default to the same structures.
- `ta_dangerous_crossing`, `ta_katabatic` and `ta_drydock` must regenerate byte-identical: no water, no ride meshes.
- Tests the tester updates: `ta_to_source_test.py` (instance classes, the summary line, a synthetic bundle with two half pipes and a corner); new `ta_ride_test.py`.
- Not touched: the kernel hash, the snapshot version, the engine.

## Acceptance criteria

1. `maps/tools/ta_ride.py` exists with the API above; `ta_to_source.py` uses `ride_network`, `arc_structure`, `bend_structure`, `bend_carves` and `bend_band`; its summary line is `ta_to_source: grid CxR, bounds X x Y m, buildings B instances, boxes N, cylinders K, troughs T, bends E, carves H` (T = network arcs + ramp arcs + half pipe arcs not part of a network, which on these maps is none).
2. `ta_arx_novena.json` holds exactly 4 structures of kind `bend`, each with `bend_deg` 90, `bend_radius_mm` within 1 of 20480, `radius_mm` 11000, `concave` true.
3. On `ta_arx_novena.json`, the network arcs (concave arcs with `radius_mm` 11000 and the chord's sweep, 139.497 deg ± 0.01) and the 4 bends form one chain:
   - each end's axis point matches exactly one other end's within 1 mm horizontally and 0.05 m in height;
   - only two ends stay unmatched, within 1 m of (−51200, −409600) and (51200, 409600) mm.
   - End axis points are defined as: an arc's centre ± (length/2) along local +y, lifted by ± slope · length/2; a bend's centre + bend_radius · u(yaw) and u(yaw + 90).
4. Every arc joined to a bend at that joint is level (`slope` 0) or has |slope| <= 0.07, and every bend's two neighbours have the same thickness as the bend.
5. Ride clearance on `ta_arx_novena.json`: points 10 m from the axis at angles 0 and ±45 degrees from straight down, every 2 m along every network arc and bend, lie inside no `box` structure.
6. Point symmetry of the ride:
   - every bend has a partner with the same bend radius whose centre is the point reflection of its centre through (0, 0) within 0.15 m horizontally and 0.05 m in height;
   - every network arc has a partner on the reflected axis line (within 0.2 m) with |slope| equal within 0.002, length within 2.5 m and centre within 1.5 m of the reflected centre.
   - The greedy run split places breaks up to about 1 m from the piece boundaries, differently on the two halves: probe ta-fit-5's south break at x −29.95 against the north's 31.05, for a boundary at ±30.72.
7. `ta_arx_novena.json` and `ta_raindance.json` are exactly what the README's TA command writes from the extracted bundles; `ta_katabatic`, `ta_dangerous_crossing` and `ta_drydock` sources are unchanged byte for byte (the regeneration commit message names the bundle folder used).
8. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `section_pairs`:
  - two half sections at one origin, parallel, one mirrored → one pair;
  - the same both unmirrored → no pair;
  - origins 0.06 m apart → no pair;
  - axes 1 degree apart → no pair;
  - a section spanning 20 m along its axis → dropped even with a partner;
  - output order follows the input.
- `profile_segments`:
  - a straight profile → one run;
  - a level then rising profile (slope 0.0625, break at a known a) → two runs meeting at a shared point within 3 m of the break;
  - a run rising 0.04 m over its length → level at the mean, its neighbours' shared ends at that height;
  - a run rising 0.06 m → not snapped;
  - the first and last runs reach s0 and s1;
  - the precondition is "at least 2 samples, increasing a" (fewer is undefined; not tested).
- `corner_bend`:
  - two perpendicular ends 20.48 m before their intersection, equal floors → r 20.48, C = P − r(o1 + o2), the two bend ends equal the two line ends (1e-9), yaw such that phi = 90 reaches the second end counter-clockwise;
  - d1 − d2 = 0.6 → None;
  - floors 0.06 apart → None;
  - slope 0.08 at one end → None;
  - lines 89 degrees apart → None;
  - an intersection behind an end → None.
- `ride_network` on a synthetic L:
  - two straight troughs of the 11 m profile meeting at a 20 m corner (one a half pipe fit, one built from mirrored half sections) → its lines, its arcs and one bend;
  - delta equals the synthetic axis offset within 0.01 m;
  - `cut_z` below the floor by delta − 11 − 1.5 m;
  - empty pipe_fits with non-empty pairs → ValueError.
- `arc_structure`, `bend_structure`: the documented keys and values; a bend's two end axis points equal its neighbours' arc end axis points (1 mm) in the synthetic L.
- `bend_carves`: 8 convex counter-clockwise polygons covering the annulus r ± (w + 0.25) over the quarter, z_min as stated.
- `ta_to_source` end to end on the synthetic bundle:
  - water skipped;
  - ride family classes;
  - a corner gives one bend and the summary's `bends 1`;
  - no box intersects the trough clearance points of criterion 5.
- Map-level checks of criteria 2–6 on the committed `ta_arx_novena.json` (Python test over the manifest; the coder adds a `classic_ta_manifests` filegroup in `maps/BUILD.bazel` with the five TA source jsons, if the tester asks).
- Do not test:
  - the constants' values;
  - Δ's exact value on Arx;
  - the number of boxes;
  - exact segment break positions (only the 3 m bound above).

## Playtest steps

P-MAP-81 Arx Novena ride (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, map `ta_arx_novena` and then `arx_novena_ta`, 3D, 1280x720, light suit):
1. Start at the south-west end of the aqueduct (near the south flag's side). Ski the whole S to the north-east end without jetting: through both east corners, the dip, the centre hump, both west corners.
   - Correct: no stair, step, lip that stops you, or wall across the trough; corners are round.
   - Wrong: a stall or bounce at a corner or joint, or a box in the trough.
   - Over-corrected: a corner cut so wide that the trough leaves the aqueduct.
2. Look along the trough from a corner: the bend meets both straights without a visible gap; a thin line where a sloped arc meets a bend is acceptable (sloped arcs do not join in the renderer).
3. Both halves of the map: the north-west ride mirrors the south-east one.
4. `ta_raindance`: no grey puddle slabs where the original has water puddles.

## Sequencing

1. `ta_ride.py` (data classes, `section_pairs`, `profile_segments`, `corner_bend`, `ride_network`, `arc_fit`, `arc_structure`, `bend_structure`, `bend_carves`) and its BUILD srcs entry. Builds alone; nothing calls it.
2. `ta_to_source.py`:
   - the classes (water, ride ramp, ride section);
   - the network arcs, bends and ramp arcs;
   - thickness rule 6, `bend_band`, the bend carves, the summary line.
   The committed sources are still the old output, so the tree stays green.
3. Regenerate all five TA sources with the README's TA loop, `A=/ai/unbound/generated/probe/ta-extract-5/data` (about 6 to 15 minutes). Commit only `ta_arx_novena` and `ta_raindance`; the other three must be unchanged byte for byte (check with `git status`). The tester runs right after this step (the summary line and the class tests change).
4. `maps/tools/README.md`: TA rules 4 (classes: water, ride ramp, ride section) and 7 (half pipes become the ride network: lines, profile runs, level snap, corners, thickness, band cut, carves).
Not parallel with any plan that edits `ta_to_source.py`, `mesh_solid.py` or the TA sources; `PLAN-classic-ta-shape-fit` runs after this one.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes ta-fit-2 and ta-fit-5, the engine header, today's manifest), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan (`ta_to_source.py`, `mesh_solid.py`, `map_compile_lib.hpp`, `structure_primitive.hpp`, `pipe_bend.hpp`).
- [x] The geometry rests on probe ta-fit-5 (BASE 1ad423f; sanity: building instances 2628, Δ 8.972 against the derived 8.97, 4 bends, only the two network ends open). Derived data is listed.
- [x] Playtest ID P-MAP-81 is the next free one; issue 26-11-22-05 exists; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge (Python inside maps/tools).
- [x] Blast radius filled in; no shared-header edits; within the size limit.
- [x] Simulation invariants untouched (tooling and map data only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
