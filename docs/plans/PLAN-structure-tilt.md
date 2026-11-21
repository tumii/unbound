# PLAN-structure-tilt: pitch and roll for box and wedge, part 1 of 3: data and world geometry

Status: ready
Pair: normal
Backlog source: developer decision in the planning session that produced PLAN-classic-interior-shapes: "Tilt first". The classic interiors' sloped-down surfaces (arch undersides, overhangs, floating ramps) become tilted wedges and boxes, and the interior import waits for this series. Series decisions (developer, this planning session): plain right-handed z-y-x angles, pitch within ±90°, roll within ±180°, authoring last, editor number fields.
Concept sources: none (engine capability). ISSUE 26-07-20-01 (a) asks for 3-axis orientation; the series addresses it for box and wedge, and the issue stays open until part 3 (pipes keep their part of it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Structures turn only about +z today (`StructurePrimitive::yaw_rad`, "The only orientation freedom"). The classic interiors have 16.3 % of their visible surface sloping down (`generated/probe/classic-interiors-5/`, BASE 857bd051), and an underside needs pitch or roll to be one shape. This part gives box and wedge (tapered boxes included) a pitch and a roll in the data, the `.fpsmap` and the world geometry functions (containment, footprint, bounds, mirroring). Collision (part 2) and authoring, render and consumers (part 3) follow. Until part 3 nothing can author a tilt, so no map changes, and no structure ever renders tilted while colliding upright.

## Scope

- In:
  - `StructurePrimitive::pitch_rad` and `roll_rad` (box and wedge read them; every other kind ignores them).
  - `.fpsmap` I/O of both fields.
  - New `//src/unbound/world:structure_frame`: `structureTilted`, `structureAxes`, `structureLocalPoint`, `structureWorldPoint`, `structureCorners`.
  - `structureContainsPoint`, `structureFootprint`, `structureBounds` for tilted box and wedge.
  - `flipLocalY`, `reflectStructureX`, `reflectStructureY` with tilt.
- Out (follow-ups, do not add; see "Out of scope / follow-ups"):
  - Any change under `src/unbound/physics/` (collision is part 2), `src/unbound/render/`, `tools/`, `maps/`, and `world/map_compile_lib.*`, `spawn_surface.*`, `jet_clearance.*`, `top_surface.*`, `floor_under.*`.
  - Manifest keys, bake validation of tilt, the map editor.
  - Tilt for arc, bend, frustum, sphere; tilted deployables.

## Current state

- **`unbound/structure/structure_primitive.hpp`** (`//unbound/structure:structure_primitive`, 761 dependents): `double yaw_rad = 0.0;` with the comment "Rotation about world +z, radians. The only orientation freedom." The struct's `\detail` says "orientation is yaw-only (rotation about world +z, radians)". `StructureKind` comments: `k_box` "Oriented block, yawed about +z", `k_frustum` and `k_sphere` "Ignores yaw_rad". No positional aggregate initialisation of `StructurePrimitive` exists (`grep 'StructurePrimitive{'` finds only a comment), so new fields are source-compatible.
- **`.fpsmap` I/O** (`src/unbound/world/map_data.cpp`): `saveMap` writes each structure field raw in a fixed order (`writeRaw(out, s.yaw_rad);` at line 230, right after `center_z_mm`), and `loadMap` reads in the same order (line 529). `map_data.hpp`'s `saveMap` Doxygen already says "Every StructurePrimitive field ... round-trips through saveMap/loadMap", so the header needs no edit. The format is unversioned (GUIDELINES "On-disk formats are unversioned in dev"). No Python or JS reader of `.fpsmap` exists; no `.fpsmap` is tracked in git; nothing hashes map bytes.
- **`structureContainsPoint`** (`world/structure_contains.{hpp,cpp}`, target `:structure_contains`, 338 dependents): the file-local `toLocal` turns by `-yaw_rad` only: `{cos_yaw * dx + sin_yaw * dy, -sin_yaw * dx + cos_yaw * dy, point_mm.z - s.center_z_mm}`. Then `boxContains` (via `boxSectionAt` for a tapered box) or `wedgeContains` decide. An untapered box first takes the trig-free early-out `boxClearlyOutside`, which assumes an upright box.
- **`structureFootprint`** (`world/structure_footprint.{hpp,cpp}`, `:structure_footprint`, 434 dependents): box = `rotatedRect(centre, boxPlanExtent(s), yaw)`, wedge = `rotatedRect(centre, half_x, half_y, yaw)`, both with `top_z_mm = center_z_mm + half_z_mm`. Corners in the order local (+x,+y), (-x,+y), (-x,-y), (+x,-y), turned by yaw.
- **`structureBounds`** (`world/structure_bounds.{hpp,cpp}`, `:structure_bounds`, 319 dependents): x and y from the footprint corners, z = `center_z_mm ± halfHeightMm(s)` (box and wedge: `half_z_mm`), then `k_structure_bounds_slack_mm` on every face.
- **Mirroring** (`world/structure_reflect.{hpp,cpp}`, `:structure_reflect`, 203 dependents): `flipLocalY` swaps a box's y insets and negates `grid_offset_y_mm`; `reflectStructureX` = centre x negated, `yaw -> pi - yaw`, then `flipLocalY`; `reflectStructureY` = centre y negated, `yaw -> -yaw`, then `flipLocalY`. `transformMapOrientation` (`map_compile_lib.cpp`) flips through `reflectStructureX` and turns with `rotateStructureOnce` (centre turned, `yaw += pi/2`). Its Doxygen promises that `structureContainsPoint` agrees across the transform.
- **Who reads these functions.** Sim: `physics/step_up.cpp` (`classifyLedgeContact` uses `structureContainsPoint`). World: `jet_clearance` (`structureBounds` broad phase plus `structureContainsPoint`), `overview_structures` (footprint), the carve bake. Render: `camera_arm`, `spawn_zone_renderer`, `structure_mesh`. All of them get tilt-correct answers from this plan without edits where they go through these functions. The ones with their own yaw maths (`spawn_surface.cpp:56`, `renderer.cpp` 2D slices, `structure_mesh.cpp:1018`, `map_compile_lib.cpp` cuts and carve) are part 3.
- **Collision** (`physics/collision.cpp`) builds its own yaw-only frame (`toLocalAxis`, `a.cos_yaw = std::cos(s.yaw_rad)`) and ignores the new fields until part 2. `boundingSphere` (`physics/surface_contact.cpp`) is centred on the structure centre with the farthest-corner reach, which a rotation about the centre leaves unchanged; it needs no change in any part.

## Design

### Probe result this design rests on

`generated/probe/structure-tilt-1/` (BASE 857bd051ab6ffc14d00b43613fd1f6b6b87f3e79, stdlib Python, 8 s). Over random yaw in [-4, 4], pitch in [-π/2, π/2], roll in [-π, π], centres up to 200 m, half extents 0.5 to 20 m, tapered boxes with insets from -0.4 to 0.9 of the half extent:

- The `structureAxes` column formulas below equal Rz(yaw)·Ry(pitch)·Rx(roll) to 2.2e-16.
- Pitch +0.3 gives local +x a z of -sin 0.3; roll +0.3 gives local +y a z of +sin 0.3.
- Sanity: at zero tilt the axes reproduce today's `toLocal` exactly (max error 0.0), and today's yaw-only `reflectStructureX` rule holds with 0 mismatches of 160 000 points.
- Local→world→local round trip: 4.7e-11 mm.
- Containment through `reflectStructureX`, `reflectStructureY` (both with roll negated, pitch kept) and a quarter turn: 0 mismatches of 160 000 points each. Control: the same reflection without negating roll gives 22 852 mismatches of 160 000.
- The footprint and bounds rule below contains every one of 31 229 interior points. Every corner from `structureCorners` lies on the solid's surface (0 failures in 2000 shapes).

### Convention (decided)

The local-to-world rotation of a box or wedge is R = Rz(yaw_rad)·Ry(pitch_rad)·Rx(roll_rad), right-handed about the local axes. Roll turns local +y toward local +z. Pitch turns local +z toward local +x, so a positive pitch lowers the local +x end. Yaw then turns about world +z. Pitch 0 and roll 0 reproduce today's frame. Authored ranges (enforced by the bake in part 3, not here): pitch in [-π/2, π/2], roll in [-π, π]. The functions in this plan accept any finite angle.

Every other kind (arc, bend, frustum, sphere) ignores `pitch_rad` and `roll_rad`. `structureTilted` is the one predicate for "this structure takes the tilted path", and parts 2 and 3 use it too.

### Untilted structures keep today's code

Every function this plan touches branches on `structureTilted(s)`. For a structure that is not tilted it runs exactly today's code (same expressions, same order), so every current map and test gives bit-identical results and the kernel hash cannot move. Only the tilted branch is new.

### Modules and files

| File | Change |
|---|---|
| `unbound/structure/structure_primitive.hpp` | `pitch_rad`, `roll_rad` after `yaw_rad`; comments (below) |
| `src/unbound/world/map_data.cpp` | `writeRaw(out, s.pitch_rad); writeRaw(out, s.roll_rad);` right after `yaw_rad` in `saveMap`, the matching `readRaw` right after `yaw_rad` in `loadMap` |
| `src/unbound/world/structure_frame.hpp`, `.cpp` | new (API below) |
| `src/unbound/world/BUILD.bazel` | new `:structure_frame`; add `":structure_frame"` to the deps of `:structure_contains`, `:structure_footprint`, `:structure_bounds` |
| `src/unbound/world/structure_contains.{hpp,cpp}` | tilted branch |
| `src/unbound/world/structure_footprint.{hpp,cpp}` | tilted branch |
| `src/unbound/world/structure_bounds.{hpp,cpp}` | tilted branch |
| `src/unbound/world/structure_reflect.{hpp,cpp}` | roll negated in both reflections; Doxygen |

New BUILD block (beside `:structure_contains`):

```python
# A structure's local frame (yaw, and pitch and roll for box and wedge) and a box's or wedge's
# corners: the one orientation rule every structure geometry function shares.
cc_library(
    name = "structure_frame",
    srcs = ["structure_frame.cpp"],
    hdrs = ["structure_frame.hpp"],
    visibility = ["//visibility:public"],
    deps = [
        "//unbound/common:vec3",
        "//unbound/structure:structure_primitive",
    ],
)
```

No new package edge: `world -> structure` and `world -> common` already exist (`scripts/dependency_rules.txt`). `//unbound/structure` stays pure data (assertion 12): the rotation maths goes in `world`, not in `structure`.

### Implementation notes (tilted branches)

- **Contains.** If `structureTilted(s)`: `Vec3<double> const l = structureLocalPoint(s, point_mm)`, then `boxContains(s, {l.x, l.y, l.z})` or `wedgeContains(...)`. `boxClearlyOutside` is skipped for a tilted box, because it assumes an upright one. Otherwise today's path, unchanged.
- **Footprint.** If `structureTilted(s)`: for each corner c of `structureCorners(s)`, take w = `structureWorldPoint(s, c)` and d = w − centre. Its yaw-frame plan coordinates are u = d.x·cos(yaw) + d.y·sin(yaw) and v = −d.x·sin(yaw) + d.y·cos(yaw). The result is `rotatedRect(center_x, center_y, BoxSectionMm{min u, max u, min v, max v}, yaw_rad)`, with `top_z_mm` = max w.z.
- **Bounds.** x and y from the footprint corners as today. If `structureTilted(s)`: z min and max = the least and greatest w.z over the world corners (not symmetric about the centre for a wedge or tapered box), then the slack. Otherwise today's `center_z_mm ± halfHeightMm(s)`.
- **Reflect.** `reflectStructureX` and `reflectStructureY` add `s.roll_rad = -s.roll_rad;` for every kind (the others ignore it) before `flipLocalY`. Pitch is untouched, and so is `flipLocalY`. `transformMapOrientation` needs no change: it reaches tilt through `reflectStructureX`, and Rz(π/2)·R(yaw, pitch, roll) = R(yaw + π/2, pitch, roll) (probe, quarter turn row).

### Public API sketch

`unbound/structure/structure_primitive.hpp`, the field comments (struct style, not Doxygen):

```cpp
    // Rotation about world +z, radians. Every kind reads it (frustum and sphere excepted, see
    // StructureKind); for a box or wedge it is applied after pitch_rad and roll_rad.
    double yaw_rad = 0.0;

    // Box and wedge only (every other kind ignores both): the tilt, radians. The local-to-world
    // rotation is R = Rz(yaw_rad) * Ry(pitch_rad) * Rx(roll_rad), right-handed about the local axes:
    // roll turns local +y toward local +z, pitch turns local +z toward local +x (a positive pitch
    // lowers the local +x end), then yaw turns about world +z. Both 0 = upright. Authored ranges:
    // pitch in [-pi/2, pi/2], roll in [-pi, pi]. structureAxes (world/structure_frame.hpp) is the
    // one implementation.
    double pitch_rad = 0.0;
    double roll_rad = 0.0;
```

In the same header: the struct `\detail` reads "orientation is a yaw about world +z for every kind, plus pitch and roll for a box or wedge (see pitch_rad)" instead of "orientation is yaw-only (rotation about world +z, radians)". `k_box` reads "Oriented block, yawed about +z and tilted by pitch_rad and roll_rad"; `k_wedge` adds "yawed and tilted like the box". `k_frustum` and `k_sphere` read "Ignores yaw_rad, pitch_rad and roll_rad". The `\todo ISSUE 26-07-20-01` line stays.

`src/unbound/world/structure_frame.hpp` (new):

```cpp
/// \brief Whether `s` takes the tilted path: `s.kind` is k_box or k_wedge and `pitch_rad != 0` or
///   `roll_rad != 0`.
/// \detail An arc, bend, frustum or sphere is never tilted, whatever its pitch_rad and roll_rad
///   hold (those kinds ignore both). -0.0 counts as 0. Pure.
[[nodiscard]] bool structureTilted(StructurePrimitive const& s);

/// \brief A structure's local x, y and z axes as world unit vectors: the columns of its
///   local-to-world rotation.
struct StructureAxes {
    Vec3<double> x;
    Vec3<double> y;
    Vec3<double> z;
};

/// \brief The local axes of `s` in world coordinates.
/// \detail Box and wedge: R = Rz(yaw_rad) * Ry(pitch_rad) * Rx(roll_rad). With cy, sy = cos, sin
///   of yaw_rad, cp, sp of pitch_rad and cr, sr of roll_rad:
///   x = (cy*cp, sy*cp, -sp),
///   y = (cy*sp*sr - sy*cr, sy*sp*sr + cy*cr, cp*sr),
///   z = (cy*sp*cr + sy*sr, sy*sp*cr - cy*sr, cp*cr).
///   So a positive pitch gives x a negative z (the local +x end lowers), a positive roll gives y a
///   positive z. Every other kind: the same with pitch = roll = 0, that is x = (cy, sy, 0),
///   y = (-sy, cy, 0), z = (0, 0, 1), whatever its pitch_rad and roll_rad hold. The axes are
///   orthonormal and right-handed (cross(x, y) = z) for any finite angles. Pure.
[[nodiscard]] StructureAxes structureAxes(StructurePrimitive const& s);

/// \brief `world_mm` in the local frame of `s`: (dot(d, x), dot(d, y), dot(d, z)) with
///   d = world_mm - (center_x_mm, center_y_mm, center_z_mm) and x, y, z = structureAxes(s). The
///   centre maps to (0, 0, 0). Pure.
[[nodiscard]] Vec3<double> structureLocalPoint(StructurePrimitive const& s,
                                               Vec3<double> const& world_mm);

/// \brief `local_mm` (in the local frame of `s`) in world: centre + x * local.x + y * local.y +
///   z * local.z with x, y, z = structureAxes(s). The inverse of structureLocalPoint: a round
///   trip returns its input to rounding. Pure.
[[nodiscard]] Vec3<double> structureWorldPoint(StructurePrimitive const& s,
                                               Vec3<double> const& local_mm);

/// \brief The corners of a box or wedge in its local frame (mm); the first `count` of `points`
///   are valid.
struct StructureCorners {
    std::array<Vec3<double>, 8> points{};
    std::size_t count = 0;
};

/// \brief The vertices of `s`'s convex solid in its local frame.
/// \detail With hx, hy, hz the half extents. Box (count 8): the bottom face at z = -hz:
///   (-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy); then the top face at z = +hz:
///   (-hx + top_inset_neg_x_mm, -hy + top_inset_neg_y_mm), (hx - top_inset_pos_x_mm,
///   -hy + top_inset_neg_y_mm), (hx - top_inset_pos_x_mm, hy - top_inset_pos_y_mm),
///   (-hx + top_inset_neg_x_mm, hy - top_inset_pos_y_mm) (a plain box: insets 0). Wedge
///   (count 6): the same four bottom corners, then (hx, -hy, hz), (hx, hy, hz). The solid is the
///   convex hull of these points, and every one lies on its surface. Arc, bend, frustum, sphere:
///   count 0. Ignores pitch, roll and yaw (local frame). Pure.
[[nodiscard]] StructureCorners structureCorners(StructurePrimitive const& s);
```

`structure_contains.hpp`, `structureContainsPoint` `\detail`: its first sentence becomes "Worked in the structure's local frame (structureLocalPoint, world/structure_frame.hpp: world − centre, rotated by the inverse of structureAxes). For an untilted structure that is the yaw-local frame (rotated by −yaw_rad)." Add after the wedge sentence: "A tilted box or wedge (structureTilted) is the same solid rigidly turned: for every local point l, structureContainsPoint(s, structureWorldPoint(s, l)) equals the result for s with pitch_rad = roll_rad = 0 at structureWorldPoint of that untilted s and l." The rest is unchanged.

`structure_footprint.hpp`, `structureFootprint` `\detail`, appended after the box/wedge sentences: "A tilted box or wedge (structureTilted): the corners of structureCorners taken to world (structureWorldPoint) and expressed in the yaw frame about the centre; the quad is the yaw-rotated rectangle from their least to their greatest yaw-frame x and y (same corner order), and `top_z_mm` is their greatest world z. The quad then contains the plan projection of every point of the solid, and no point of the solid lies above `top_z_mm`." The `StructureFootprint` comment "local (+x,+y), (-x,+y), (-x,-y), (+x,-y) rotated by yaw" stays true (yaw-frame rectangle corners).

`structure_bounds.hpp`, `structureBounds` `\detail`: the z sentence becomes "box and wedge `center_z_mm ± half_z_mm`, a tilted one (structureTilted) from the least to the greatest world z of its corners (structureWorldPoint of structureCorners)". The rest is unchanged. The `\brief`'s guarantee (every contained point lies inside, faces inclusive) now holds for tilted shapes too.

`structure_reflect.hpp`:
- `flipLocalY` `\detail`: append "pitch_rad and roll_rad are unchanged (mirroring a box or wedge across its own local x-z plane keeps its frame)".
- `reflectStructureX` `\detail`: "centre_x negated, yaw -> pi - yaw, roll_rad negated (every kind; pitch_rad unchanged), then flipLocalY". The containment relation sentence stays and now covers tilted shapes.
- `reflectStructureY`: "centre_y negated, yaw -> -yaw, roll_rad negated (pitch_rad unchanged), then flipLocalY; the same containment relation with (p.x, -p.y, p.z)".

### Blast radius

| Header changed | Target | Dependents |
|---|---|---|
| `structure_primitive.hpp` | `//unbound/structure:structure_primitive` | 761 |
| `structure_footprint.hpp` | `//src/unbound/world:structure_footprint` | 434 |
| `structure_contains.hpp` | `//src/unbound/world:structure_contains` | 338 |
| `structure_bounds.hpp` | `//src/unbound/world:structure_bounds` | 319 |
| `structure_reflect.hpp` | `//src/unbound/world:structure_reflect` | 203 |
| `structure_frame.hpp` (new) | `//src/unbound/world:structure_frame` | 0 |

`map_data.hpp` (736) is not edited; `map_data.cpp` only recompiles itself and relinks. The 761-target header is step 1 on its own, with only the two fields and comments. Size: 13 files (2 new), 2 modules (`structure`, `world`), about 60 to 90 coder turns.

### Derived data

- **`.fpsmap` layout** (two doubles per structure): every map rebakes. The build does this (`//maps:all_fpsmaps`). `./play`'s copies in `maps/` must be refreshed (`cp -f bazel-bin/maps/*.fpsmap maps/`); a stale copy fails to load (ISSUE 26-09-06-00). Classic pack zips are rebuilt from the build; nothing is released. In scope (automatic).
- **Kernel identity hash, snapshot version, replay version:** unchanged. Maps are not on the wire, no map holds a tilt, and every untilted path is today's code. `kernel_identity_test` passing unchanged is an acceptance criterion.
- **STATUS version block:** the `.fpsmap` line ("unversioned dev format; rebake all on change") stays true; no number changes.
- **Hold tables, layouts, baked maps' content, relation tests:** none touched.

## Acceptance criteria

- `StructurePrimitive` declares `double pitch_rad = 0.0;` and `double roll_rad = 0.0;` directly after `yaw_rad`, with the comment from the sketch; the struct and `StructureKind` comments are updated as listed.
- `saveMap` writes `pitch_rad` then `roll_rad` right after `yaw_rad`; `loadMap` reads them in the same place.
- `//src/unbound/world:structure_frame` exists with exactly the declarations and Doxygen of the sketch and deps `//unbound/common:vec3`, `//unbound/structure:structure_primitive`; `:structure_contains`, `:structure_footprint` and `:structure_bounds` depend on it.
- `structureContainsPoint`, `structureFootprint`, `structureBounds`, `flipLocalY`, `reflectStructureX`, `reflectStructureY` carry the Doxygen of the sketch and behave as it states for tilted box and wedge (plain and tapered box), at any yaw, pitch in [-π/2, π/2] and roll in [-π, π].
- For every untilted structure the six functions run today's code: the existing `structure_contains_test`, `structure_footprint_test`, `structure_bounds_test`, `tapered_box_test`, `box_cuts_test`, `map_data_test`, `jet_clearance_test` and `map_compile_test` pass without edits to their existing cases.
- `physics/kernel_identity_test` passes with `k_kernel_identity_hash` and `k_ski_lock_identity_hash` unchanged.
- The diff touches no file under `src/unbound/physics/`, `src/unbound/render/`, `tools/`, `maps/`, and not `world/map_compile_lib.*` or `world/map_data.hpp`.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tolerances: points used for inside/outside checks sit at least 1 mm inside or outside the surface (never on it); vector comparisons allow 1e-9 per unit-vector component and 1e-6 mm per coordinate at coordinates up to 1e6 mm. Random cases use fixed seeds.

- **`structureTilted`.**
  - False: box or wedge with pitch = roll = 0 (also -0.0).
  - True: box or wedge with only pitch ≠ 0; with only roll ≠ 0.
  - False: arc, bend, frustum and sphere with non-zero pitch and roll.
- **`structureAxes`.**
  - For random angles (yaw any, pitch in [-π/2, π/2], roll in [-π, π], boundaries ±π/2 and ±π included): unit length, pairwise orthogonal, cross(x, y) = z.
  - Pitch = roll = 0: x = (cos yaw, sin yaw, 0), y = (−sin yaw, cos yaw, 0), z = (0, 0, 1).
  - Signs: yaw 0, pitch > 0, roll 0 gives x.z < 0; yaw 0, pitch 0, roll > 0 gives y.z > 0.
  - Composition: the axes equal the product Rz·Ry·Rx built in the test from the three elementary rotations.
  - An arc, bend, frustum or sphere with non-zero pitch and roll gives the same axes as with both 0.
- **`structureLocalPoint` / `structureWorldPoint`.** The centre maps to (0, 0, 0) and back. A round trip in either order returns its input. `structureLocalPoint(s, centre + axes.x * k)` = (k, 0, 0).
- **`structureCorners`.**
  - count is 8 for a box (plain and tapered), 6 for a wedge, 0 for arc, bend, frustum and sphere.
  - Each corner, taken to world for a tilted s, is contained (`structureContainsPoint`, surface inclusive).
  - A point 1 mm farther from the corners' centroid than the corner, along the centroid-to-corner direction, is not contained.
  - Corners do not depend on yaw, pitch or roll.
- **`structureContainsPoint` (tilted).**
  - Rigidity relation, for plain box, tapered box (negative and positive insets) and wedge, random angles, local points sampled in and around the solid: the result at `structureWorldPoint(s, l)` equals the untilted twin's result at `structureWorldPoint(twin, l)`.
  - Faces: local (0, 0, hz − 1) inside and (0, 0, hz + 1) outside for a box. A wedge's slope face at local x with |x| ≤ hx/2 (y = 0): z = x·hz/hx − 1 inside, + 1 outside.
  - A point inside the untilted twin but outside the tilted shape (for example the local +x top corner region of a box pitched by π/4, in world) is not contained.
- **`structureFootprint` (tilted).**
  - Every contained sample point projects into the quad, and its z ≤ `top_z_mm`.
  - Every corner's world point projects onto or inside the quad.
  - `top_z_mm` = the greatest world z of the corners.
  - Corner order is counter-clockwise seen from +z.
  - A box pitched by π/2 at yaw 0: the quad's x extent is the box's z extent, and `top_z_mm` = centre z + half_x.
- **`structureBounds` (tilted).** Every contained sample point lies inside, faces inclusive; z range = corner world z extremes widened by `k_structure_bounds_slack_mm`; min ≤ max on each axis.
- **Mirroring.**
  - `reflectStructureX` and `reflectStructureY` of tilted box, tapered box and wedge at random angles keep the documented containment relation at sampled points.
  - Both negate `roll_rad` and keep `pitch_rad`; `flipLocalY` keeps both.
  - `transformMapOrientation` with `flip_x` true and each `quarter_turns` 0..3 keeps the containment relation its Doxygen states for a map holding a tilted wedge and a tilted tapered box.
- **`saveMap` / `loadMap`.** `pitch_rad` and `roll_rad` round-trip bit for bit for a tilted box, wedge, and an arc carrying non-zero values (fields are kept whatever the kind), next to untilted structures.
- **Smoke (end to end through the app's entry points).** Build a fixture map with one box pitched by π/4 hovering above the terrain, `saveMap`, `loadMap`. A `clearanceAlong` cast horizontally through local points the tilted box covers and the untilted twin does not reports a hit. A cast through points the untilted twin covers and the tilted box does not reports none. Each hit distance equals the first march sample that `structureContainsPoint` reports inside.
- **Must not be tested:** exact floating values beyond the documented formulas, the order of operations inside the tilted branch, file-local helpers (`boxContains`, `rotatedRect`, `halfHeightMm`), `.fpsmap` byte offsets, and any shipped map's content.

## Playtest steps

None. Nothing can author a tilt until part 3, and every untilted path is today's code. Shipped maps play exactly as before (covered by `kernel_identity_test` and `//:smoke`).

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `structure_primitive.hpp`: the two fields and the comment changes. `map_data.cpp`: write and read them after `yaw_rad`. Nothing reads them yet. (Full rebuild, 761 targets.)
2. `structure_frame.hpp`, `structure_frame.cpp`, and the `:structure_frame` BUILD block. No user yet.
3. `structure_contains.{hpp,cpp}` tilted branch; `:structure_contains` gains the `:structure_frame` dep.
4. `structure_footprint.{hpp,cpp}`, then `structure_bounds.{hpp,cpp}`, tilted branches and deps.
5. `structure_reflect.{hpp,cpp}`: roll negation and Doxygen.

Parallel with other plans: file-disjoint from PLAN-structure-support-reject (`physics/surface_contact.cpp`). Step 1 rebuilds most of the tree, so run it when no other coder is mid-build. Not parallel with any plan editing `world/structure_*` or `structure_primitive.hpp`.

## Out of scope / follow-ups

The series, each part its own plan, each leaving `main` green:

- **Part 2, PLAN-structure-tilt-collision** (physics only, Pair high).
  - One segment-capsule vs convex-polyhedron test for tilted box and wedge (penetration, outward normal, contact point), called from `capsuleBoxOverlap`/`capsuleWedgeOverlap` only when `structureTilted`. Upright shapes keep today's path.
  - Starting point: `capsuleTaperedBoxLocal` (`physics/collision.cpp`) already solves against face planes (`taperedBoxFaces`, `insideFaceQuad`, `closestSegmentPair`). Its outside branch already works with general segments. Its inside branch clips a vertical axis against the planes and needs a parametric clip of the tilted axis. A wedge needs a 5-face set with two triangular sides.
  - The collision frame comment in `collision.hpp` ("single yaw rotation") is rewritten there.
  - A probe compares the new test against today's at zero tilt (identical results) and measures the cost on a tilted-wedge bench map (today about 1180 Ir per `capsuleBoxOverlap`, `generated/probe/broadphase-2/`).
  - `boundingSphere`, `classifyLedgeContact`, `ledgeAwareNormal`, `wallSeparation` and `faceSupportsBody` need no change. They go through containment, nearest surface and the face normal. Decided: walk support on tilted faces keeps the `k_walk_support_cos` rule unchanged.
- **Part 3, authoring, render and consumers** (to be split when planned; likely 3a bake and render mesh, 3b 2D view and editor).
  - Manifest keys `pitch_deg`, `roll_deg` (`map_compile_lib.cpp` `parseStructure`, `structureToJson` export). The bake rejects pitch outside [-90, 90] and roll outside [-180, 180]; tilt on arc, bend, frustum and sphere; tilt on a `carve_terrain` host; and `cuts` on a tilted host (`pieceToBox` is yaw-only).
  - The `transformMapOrientation` Doxygen's "centre + yaw" wording.
  - Render: `structure_mesh.cpp` local-to-world (line 1018), and the 2D slices in `renderer.cpp` (`sliceRectSpan` with yaw).
  - World consumers with their own yaw maths: `spawn_surface.cpp`, `top_surface`, `floor_under`. Plus `camera_arm` and `spawn_zone_renderer` checks.
  - The map editor: `pitch_deg`/`roll_deg` number fields like `yaw_deg` (`maps/tools/editor/editor.js`), and a tilt-aware AABB in `geometry.js`.
  - ISSUE 26-07-20-01 (a) is reworded there to the pipe items that remain.
- **Then PLAN-classic-interior-shapes:** voxel boxes, upright wedges on sloped-up planes, tilted wedges and boxes on sloped-down planes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input is defined, `structureCorners` returns count 0 for other kinds).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Orientation and mirror rules carry a probe result (`generated/probe/structure-tilt-1/`, BASE 857bd051) with passed sanity lines; derived data is listed.
- [x] No playtest or issue IDs are new; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle (`structure_frame` depends only on `structure` and `common`).
- [x] Blast radius filled in; the 761-target header is step 1 alone; 13 files, 2 modules.
- [x] Simulation invariants hold: untilted paths unchanged, kernel hash unchanged, no map holds a tilt.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
