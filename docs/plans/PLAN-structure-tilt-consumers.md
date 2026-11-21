# PLAN-structure-tilt-consumers: spawn tops, 3D mesh and 2D slice follow a tilted box or wedge (structure tilt, part 3a)

Status: ready
Pair: normal
Backlog source: the structure tilt series (PLAN-structure-tilt.md), developer decision "authoring last": every consumer handles tilt before a map can hold one.
Concept sources: none (engine capability)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Box and wedge carry pitch and roll in data, world geometry and collision (parts 1 and 2). Three consumers still do their own yaw-only maths:
- the spawn surface (the server's spawn height, `rules/spawn_state.cpp`);
- the 3D structure mesh;
- the 2D slice view.

This plan makes all three follow a tilted shape. Part 3b can then open authoring (manifest keys, a showcase map, the editor), and every place that reads a structure will already agree.

## Scope

- In:
  - New `//src/unbound/world:structure_section`: `structureColumnSpan` (a vertical line through a box or wedge) and `structureSlicePoints` (a vertical plane through it).
  - `spawnSurfaceHeight` uses the column span for a tilted box or wedge.
  - `buildStructureMesh` places a tilted box's or wedge's faces through its full frame.
  - `drawStructureSlices` (2D) draws a tilted box's or wedge's exact cross-section.
- Out (part 3b or later; do not add):
  - Manifest keys `pitch_deg`/`roll_deg`, bake rules, export, `maps/tools/README.md`.
  - A showcase map and playtest steps; the map editor.
  - Any change to untilted paths, collision, containment, footprint, bounds, the shaders.
  - Sharing the box/wedge face table between `physics/collision.cpp` (`convexFaces`) and this plan's `structure_section.cpp` (follow-up below).

## Current state

- **Already tilt-aware, no change:** `structureContainsPoint`, `structureFootprint`, `structureBounds`, `flipLocalY`/`reflectStructure*` (part 1), and collision with every sim query built on it (part 2). Through them, so are `camera_arm.cpp` (`structureBounds`, `boomPointSolid`), `spawn_zone_renderer.cpp` (`structureFootprint(s).top_z_mm`), `overview_structures.cpp` (footprint) and `jet_clearance`. `world/top_surface` and `world/floor_under` do not read structures.
- **`spawnSurfaceHeight`** (`world/spawn_surface.{hpp,cpp}`, target `:spawn_surface`, 82 dependents, used by `rules/spawn_state.cpp`, `render/spawn_zone_mesh.cpp`, `renderer3d_impl.cpp`, `app/model_shot.cpp`):
  - The file-local `structureTopMm(s, x, y)` turns (x, y) by yaw only (`cos_yaw = std::cos(s.yaw_rad)`). It then reads a box top, a tapered box top (`taperedBoxTopMm`), or a wedge slope.
  - Its Doxygen lists each kind's contribution and has a `\pre` for tapered boxes.
- **`buildStructureMesh`** (`render/structure_mesh.{hpp,cpp}`, target `render:structure_mesh`, 25 dependents):
  - Every box and wedge face goes through the file-local `LocalToWorld` (`point`, `normal`: yaw about +z after the arc shear). It is built in `buildStructureMesh` as `LocalToWorld const x{std::cos(s.yaw_rad), std::sin(s.yaw_rad), {centre}, grid_offset, slope}`.
  - `local_position` is the local corner plus `grid_offset_*`, so the grid already follows the faces.
  - The Doxygen says `local_position` is "the corner's yaw-local (x, y, z) plus (grid_offset_x_mm, ...)".
  - `structure.frag` grids on `v_local_pos` and derives the local normal from its screen derivatives, so it needs no change.
- **`drawStructureSlices`** (`render/renderer.cpp`, `render:backend_2d`):
  - Box: `sliceRectSpan(..., sp.yaw_rad, ...)`, or for a tapered box `fillSlicePolygon(..., taperedBoxSlicePoints(slice, sp), ...)`. The latter cuts the 12 world edges with the vertical slice plane, `side_of(q) = (q.x - origin.x) * dir.y - (q.y - origin.y) * dir.x`.
  - Wedge: a trapezoid from `sliceRectSpan` and the yaw-local slope.
  - `fillSlicePolygon` sorts unordered points by angle about their mean.
  - `sliceCoordinate(slice, x, y) = dot((x - origin.x, y - origin.y, 0), direction)` (`renderer.cpp:601`).
- **Types.** `Slice` (`unbound/common/types.hpp`): `Vec3d origin`, `Vec3d direction`. `Vec3d` there is the untyped render vector with `+`, `-`, `* double`, `dot`.
- **Dependency rules** (`scripts/dependency_rules.txt`): `render:structure_mesh -> world`, `render:backend_2d -> world`, `world -> structure`, `* -> common` exist. A new world target needs no new rule.

## Design

### Probe results this design rests on

- **`generated/probe/structure-tilt-2/`** (part 2): the box/wedge face table (`{0,3,2,1},{4,5,6,7},{0,1,5,4},{1,2,6,5},{2,3,7,6},{3,0,4,7}` and `{0,3,2,1},{1,2,5,4},{0,4,5,3},{0,1,4,-1},{2,3,5,-1}` over `structureCorners`) gives outward normals and agrees with a brute-force hull oracle on 100 000 tilted cases.
- **`generated/probe/structure-tilt-3/`** and **`-r2/`** (BASE c4f34b8678bd3bbcbb97ab43a0a8dad150d2f71f). The two functions below were applied verbatim, with 20 000 random tilted box, tapered box and wedge shapes each (the generator of part 2).
  - Sanity: a 1 m half-extent untilted box's column at its centre is `[-1000, 1000]`.
  - `structureColumnSpan`: 4 000 000 points (200 heights in each of 20 000 columns, 2775 of which hit the solid, kept at least 1e-3 mm from a span end). Inside the span ⇔ `structureContainsPoint`, 0 mismatches.
  - `structureSlicePoints`: 41 111 returned points (10 572 slices with a polygon).
    - Every point lies on the solid's surface: largest |excess| over the hull planes, found by brute force from the corners, is 2.4e-11 mm; 0 off the surface.
    - 3 999 997 plane samples at least 1e-2 mm from the polygon's boundary: inside the angle-sorted polygon ⇔ `structureContainsPoint`, 0 mismatches.
  - Round 1's on-surface check (grow and shrink the half extents) was not a valid surface test for wedges and overhanging tapers; round 2 replaced only that check.

### Modules and files

| File | Change |
|---|---|
| `src/unbound/world/structure_section.hpp`, `.cpp` | new: `ColumnSpan`, `structureColumnSpan`, `structureSlicePoints` |
| `src/unbound/world/BUILD.bazel` | new `:structure_section`; `:spawn_surface` gains `:structure_frame` and `:structure_section` |
| `src/unbound/world/spawn_surface.{hpp,cpp}` | tilted branch in `structureTopMm`; Doxygen |
| `src/unbound/render/structure_mesh.{hpp,cpp}` | `LocalToWorld` tilted axes; Doxygen |
| `src/unbound/render/renderer.cpp` | tilted branch in `drawStructureSlices` |
| `src/unbound/render/BUILD.bazel` | `:structure_mesh` gains `//src/unbound/world:structure_frame`; `:backend_2d` gains `//src/unbound/world:structure_frame` and `//src/unbound/world:structure_section` |

New BUILD block (beside `:structure_frame`):

```python
# Sections of a box or wedge in any orientation: the z span of a vertical line through it (spawn
# tops) and the corners of its cut by a vertical plane (the 2D slice view).
cc_library(
    name = "structure_section",
    srcs = ["structure_section.cpp"],
    hdrs = ["structure_section.hpp"],
    visibility = ["//visibility:public"],
    deps = [
        ":structure_frame",
        "//unbound/common:types",
        "//unbound/common:vec3",
        "//unbound/structure:structure_primitive",
    ],
)
```

### Untilted structures keep today's code

Each of the three consumers branches on `structureTilted(s)` and runs today's code otherwise. So shipped maps (none tilted) give identical spawn heights, meshes and slices.

### Implementation

**`structure_section.cpp`** (verbatim from the probe; it includes `<algorithm>`, `<array>`, `<cmath>`, `<limits>`, `<optional>`, `<utility>`, `<vector>` and `structure_frame.hpp`):

```cpp
std::optional<ColumnSpan> structureColumnSpan(StructurePrimitive const& s, double x_mm,
                                              double y_mm) {
    static constexpr std::array<std::array<int, 4>, 6> k_box_faces{
        {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}}};
    static constexpr std::array<std::array<int, 4>, 5> k_wedge_faces{
        {{0, 3, 2, 1}, {1, 2, 5, 4}, {0, 4, 5, 3}, {0, 1, 4, -1}, {2, 3, 5, -1}}};
    if (s.kind != StructureKind::k_box && s.kind != StructureKind::k_wedge) return std::nullopt;
    bool const box = s.kind == StructureKind::k_box;
    StructureCorners const c = structureCorners(s);
    StructureAxes const axes = structureAxes(s);
    Vec3<double> const base = structureLocalPoint(s, Vec3<double>{x_mm, y_mm, 0.0});
    Vec3<double> const up{axes.x.z, axes.y.z, axes.z.z};
    double bottom = -std::numeric_limits<double>::infinity();
    double top = std::numeric_limits<double>::infinity();
    std::size_t const n = box ? k_box_faces.size() : k_wedge_faces.size();
    for (std::size_t f = 0; f < n; ++f) {
        std::array<int, 4> const& idx = box ? k_box_faces[f] : k_wedge_faces[f];
        Vec3<double> const& p0 = c.points[static_cast<std::size_t>(idx[0])];
        Vec3<double> const& p1 = c.points[static_cast<std::size_t>(idx[1])];
        Vec3<double> const& p2 = c.points[static_cast<std::size_t>(idx[2])];
        Vec3<double> const raw = cross(p1 - p0, p2 - p0);
        Vec3<double> const normal = raw / std::sqrt(dot(raw, raw));
        double const room = dot(normal, p0) - dot(normal, base);
        double const rate = dot(normal, up);
        if (std::abs(rate) < 1e-12) {
            if (room < 0.0) return std::nullopt;
            continue;
        }
        double const z = room / rate;
        if (rate > 0.0) {
            top = std::min(top, z);
        } else {
            bottom = std::max(bottom, z);
        }
    }
    if (top < bottom) return std::nullopt;
    return ColumnSpan{bottom, top};
}

std::vector<std::pair<double, double>> structureSlicePoints(Slice const& slice,
                                                            StructurePrimitive const& s) {
    static constexpr std::array<std::array<int, 2>, 12> k_box_edges{{{0, 1},
                                                                      {1, 2},
                                                                      {2, 3},
                                                                      {3, 0},
                                                                      {4, 5},
                                                                      {5, 6},
                                                                      {6, 7},
                                                                      {7, 4},
                                                                      {0, 4},
                                                                      {1, 5},
                                                                      {2, 6},
                                                                      {3, 7}}};
    static constexpr std::array<std::array<int, 2>, 9> k_wedge_edges{
        {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {1, 4}, {2, 5}, {4, 5}, {0, 4}, {3, 5}}};
    std::vector<std::pair<double, double>> points;
    if (s.kind != StructureKind::k_box && s.kind != StructureKind::k_wedge) return points;
    StructureCorners const c = structureCorners(s);
    std::array<Vec3<double>, 8> world{};
    for (std::size_t k = 0; k < c.count; ++k) world[k] = structureWorldPoint(s, c.points[k]);
    auto const side_of = [&](Vec3<double> const& q) {
        return (q.x - slice.origin.x) * slice.direction.y -
               (q.y - slice.origin.y) * slice.direction.x;
    };
    auto const coordinate = [&](Vec3<double> const& q) {
        return (q.x - slice.origin.x) * slice.direction.x +
               (q.y - slice.origin.y) * slice.direction.y;
    };
    auto const cut = [&](std::array<int, 2> const& edge) {
        Vec3<double> const& a = world[static_cast<std::size_t>(edge[0])];
        Vec3<double> const& b = world[static_cast<std::size_t>(edge[1])];
        double const fa = side_of(a);
        double const fb = side_of(b);
        if ((fa > 0.0 && fb > 0.0) || (fa < 0.0 && fb < 0.0)) return;
        if (fa == fb) {
            points.emplace_back(coordinate(a), a.z);
            points.emplace_back(coordinate(b), b.z);
            return;
        }
        Vec3<double> const q = a + (b - a) * (fa / (fa - fb));
        points.emplace_back(coordinate(q), q.z);
    };
    if (s.kind == StructureKind::k_box) {
        for (auto const& edge : k_box_edges) cut(edge);
    } else {
        for (auto const& edge : k_wedge_edges) cut(edge);
    }
    return points;
}
```

**`spawn_surface.cpp`**: make this the first statement of `structureTopMm`:

```cpp
    if (structureTilted(s)) {
        std::optional<ColumnSpan> const span = structureColumnSpan(s, x_mm, y_mm);
        if (!span) return std::nullopt;
        return span->top_mm;
    }
```

**`structure_mesh.cpp`**: `LocalToWorld` gains, after `slope`, the members `bool tilted = false; Vec3d axis_x{1.0, 0.0, 0.0}; Vec3d axis_y{0.0, 1.0, 0.0}; Vec3d axis_z{0.0, 0.0, 1.0};`. `point` starts with `if (tilted) return center + axis_x * l.x + axis_y * l.y + axis_z * l.z;` and `normal` with `if (tilted) return axis_x * n.x + axis_y * n.y + axis_z * n.z;`. The struct's comment adds "or, for a tilted box or wedge (structureTilted), its full frame (structureAxes)". In `buildStructureMesh`, `x` loses its `const`, and right after its construction:

```cpp
        if (structureTilted(s)) {
            StructureAxes const a = structureAxes(s);
            x.tilted = true;
            x.axis_x = Vec3d{a.x.x, a.x.y, a.x.z};
            x.axis_y = Vec3d{a.y.x, a.y.y, a.y.z};
            x.axis_z = Vec3d{a.z.x, a.z.y, a.z.z};
        }
```

**`renderer.cpp`**: make this the first statement in the loop body of `drawStructureSlices`, before the `switch`:

```cpp
        if (structureTilted(sp)) {
            fillSlicePolygon(renderer, camera, structureSlicePoints(slice, sp), fill_color,
                             outline_color, outline_thickness_px);
            continue;
        }
```

### Public API sketch

`src/unbound/world/structure_section.hpp` (new):

```cpp
/// \brief A z interval in world millimetres, bottom <= top.
struct ColumnSpan {
    double bottom_mm = 0.0;
    double top_mm = 0.0;
};

/// \brief The world z interval where the vertical line through world (x_mm, y_mm) lies inside
///   `s`, a box or wedge in any orientation; std::nullopt when the line misses it or `s` is
///   another kind.
/// \pre A box or wedge has half_x_mm, half_y_mm, half_z_mm > 0, and a box boxShapeValid.
/// \detail The solid is the convex hull of structureCorners(s) placed by structureAxes, the
///   solid structureContainsPoint tests. Every z strictly inside [bottom_mm, top_mm] at (x, y) is
///   contained, and every z outside it is not (to rounding: 1e-3 mm). A line that only touches an
///   edge or a vertical face may return a span with bottom_mm == top_mm or nothing. Pure.
[[nodiscard]] std::optional<ColumnSpan> structureColumnSpan(StructurePrimitive const& s,
                                                            double x_mm, double y_mm);

/// \brief The corners of the cut of `s` (a box or wedge in any orientation) by the vertical
///   plane through `slice`'s line, as (slice coordinate, world z) pairs; unordered, possibly
///   repeated; empty when the plane misses the solid or `s` is another kind.
/// \pre As structureColumnSpan; `slice.direction` is a unit vector with z == 0.
/// \detail The slice coordinate of a world point q is (q.x - origin.x) * direction.x + (q.y -
///   origin.y) * direction.y (renderer.hpp's sliceCoordinate). Each point is where one edge of
///   the solid (box: 12, wedge: 9, between structureCorners placed by structureWorldPoint)
///   crosses the plane, or both ends of an edge lying in it. So every point lies on the solid's
///   surface and in the plane, and the convex hull of the points is the solid's cross-section:
///   a plane point lies inside the hull exactly when structureContainsPoint holds there (to 1e-2
///   mm). Pure.
[[nodiscard]] std::vector<std::pair<double, double>> structureSlicePoints(
    Slice const& slice, StructurePrimitive const& s);
```

`spawn_surface.hpp`, `spawnSurfaceHeight` `\detail`: after "Box/wedge tops are exact.", add "A tilted box or wedge (structureTilted) contributes the top of its column span at (x, y) (structureColumnSpan's top_mm), nothing where the column misses it." Extend the `\pre`: "a tilted box or wedge has half extents > 0, and a tilted box boxShapeValid (structureColumnSpan's precondition)".

`structure_mesh.hpp`, `buildStructureMesh` `\detail`:
- "`local_position` is the corner's yaw-local (x, y, z) plus ..." becomes "the corner's local (x, y, z) (structureLocalPoint's frame: the yaw-local frame for an untilted structure) plus ...".
- Append after the box sentence: "A tilted box or wedge (structureTilted) emits the same faces with the same local corners and `local_position`, placed in world by structureWorldPoint, each face normal its local outward normal turned by structureAxes."

### Blast radius

| Changed | Target | Dependents |
|---|---|---|
| `structure_section.{hpp,cpp}` (new) | `//src/unbound/world:structure_section` | 0 |
| `spawn_surface.hpp` | `//src/unbound/world:spawn_surface` | 82 |
| `structure_mesh.hpp` | `//src/unbound/render:structure_mesh` | 25 |
| `renderer.cpp` | `//src/unbound/render:backend_2d` | `.cpp` only, relink |

9 files, 2 modules (world, render), about 40 to 60 coder turns.

### Derived data

None. No shipped map holds a tilt, and every untilted path is unchanged, so spawn heights, meshes, slices, the kernel identity hashes, the snapshot version and `.fpsmap` are unchanged.

## Acceptance criteria

- `//src/unbound/world:structure_section` exists with exactly the declarations and Doxygen of the sketch and the implementation given; deps as in the BUILD block.
- `structureTopMm` (spawn_surface.cpp), `buildStructureMesh` and `drawStructureSlices` take the tilted branch exactly when `structureTilted(s)`, and their untilted code is unchanged.
- `spawn_surface.hpp` and `structure_mesh.hpp` carry the Doxygen additions of the sketch.
- The existing `spawn_surface` tests (`map_data_test` SpawnSurface cases, `tapered_box_test`), `structure_mesh_test` (every shipped map) and `refined_maps_test` pass without edits.
- The diff touches only the 9 files listed and new test files.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Shapes: tilted box, tapered box (positive and negative insets) and wedge at any yaw, pitch in [-π/2, π/2] (boundaries included) and roll in [-π, π]. Points stay at least 1e-3 mm (column) or 1e-2 mm (slice) away from a boundary.

- **`structureColumnSpan`.**
  - Agreement: at sampled (x, y, z), `z` strictly inside the span ⇔ `structureContainsPoint`.
  - Sanity relation: an untilted box's span at any (x, y) inside its footprint is `[center_z - half_z, center_z + half_z]`.
  - A box pitched by 10°: at the x, y of its top face centre `p = structureWorldPoint(s, (0, 0, half_z))`, `top_mm` equals p.z.
  - Misses: (x, y) beyond `structureFootprint(s)`'s quad gives nullopt.
  - Other kinds give nullopt.
- **`structureSlicePoints`.**
  - Every point lies in the plane, and on the surface: `structureContainsPoint` at the point grown 1e-3 mm away from the points' mean is false, and at the point moved 1e-3 mm toward the mean is true.
  - A plane sample is inside the angle-sorted hull ⇔ contained.
  - A plane beyond `structureBounds` gives an empty result.
  - An untilted box sliced along its local x axis through its centre gives the four corners (±half_x, center_z ± half_z).
  - Other kinds give an empty result.
- **`spawnSurfaceHeight`.** On a flat fixture map with one tilted box (pitched by 10°) whose top lies above the terrain at (x, y): the result equals `structureColumnSpan(s, x, y)->top_mm`. Beside the box it is the terrain height. Under a box rolled by π whose top lies above the terrain: its top.
- **`buildStructureMesh`.** For a map holding one tilted box (and one tapered box, and one wedge) and a map holding its untilted twin (pitch = roll = yaw = 0, centre at the origin, same extents, insets and grid offsets):
  - Same vertex count and order.
  - Each tilted vertex position equals `structureWorldPoint(s, twin position)` (1e-3 mm, the float vertex precision).
  - Normals equal the twin's normal turned by `structureAxes(s)` (1e-5).
  - `local_position` and `edge_mm` are equal.
  - Every face normal points out of the solid: `structureContainsPoint` is false 1 mm along it from the face centre.
- **Smoke.** A fixture map with a box pitched by 10° and a tilted wedge above flat terrain, through `buildStructureMesh` and `spawnSurfaceHeight`. At the x, y of the box's top face centre, take the mesh triangle of the box's batch whose plan projection covers that point and whose normal has the greatest z. Its plane's z there equals `spawnSurfaceHeight` within 1e-2 mm.
- **Must not be tested:** the face and edge table order, the order or repetition of slice points, `LocalToWorld`, SDL drawing (`drawStructureSlices` itself), exact float values beyond the tolerances.

## Playtest steps

None in this part: no map can author a tilt until part 3b, which carries the showcase map and the visual checks (3D faces and grid, 2D slice, spawning on a tilted top).

## Sequencing

1. `structure_section.{hpp,cpp}` and its BUILD block (new target, no user).
2. `spawn_surface.{hpp,cpp}` and its BUILD deps.
3. `structure_mesh.{hpp,cpp}` and the `:structure_mesh` dep.
4. `renderer.cpp` and the `:backend_2d` deps.

Each step builds and passes `tools/run_tests.sh`. Steps 2 to 4 are independent of each other. File-disjoint from every open plan except those editing these files.

## Out of scope / follow-ups

- Part 3b (PLAN-structure-tilt.md): authoring, the showcase map, playtest, editor.
- Debt for the developer: the box/wedge face table now lives in `physics/collision.cpp` (`convexFaces`) and `world/structure_section.cpp`. A later cleanup can expose one `structureFaces` from `world/structure_frame.hpp` (452 dependents, so a step of its own) and use it in both.

## Open questions

None.
