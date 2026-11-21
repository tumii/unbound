# PLAN-structure-tilt-collision: tilted box and wedge collide as tilted (structure tilt, part 2 of 3)

Status: ready
Pair: normal
Backlog source: the structure tilt series (PLAN-structure-tilt.md "Part 2"), developer decisions there: authoring last, walk support unchanged on tilted faces.
Concept sources: none (engine capability)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Box and wedge carry `pitch_rad` and `roll_rad` (part 1), and containment, footprint and bounds honour them. Collision still solves every structure in a yaw-only frame. This plan makes `capsuleBoxOverlap` and `capsuleWedgeOverlap` exact against a tilted box, tapered box or wedge. Every sim query (support, step-up and ledges, ski field, grapple rope, projectiles, nearest surface) goes through these two functions, so they then all agree with the shape. Part 3 can then let maps author tilt.

## Scope

- In:
  - A tilted branch in `capsuleBoxOverlap` and `capsuleWedgeOverlap` (`src/unbound/physics/collision.cpp`), taken only when `structureTilted(s)`: an exact capsule-vs-convex-polyhedron solve in the solid's local frame.
  - The Doxygen of both functions and the "Structure primitives" frame comment in `collision.hpp`.
  - The `:sim` dependency on `//src/unbound/world:structure_frame`.
- Out (do not add):
  - Any change to the untilted paths, to the other kinds (arc, bend, frustum, sphere), or to `surface_contact`, `step_up`, `volume_contact`, `ski_field`.
  - Manifest keys, bake rules, render, editor (part 3).
  - An early-out or broad phase for tilted solids (cost below).

## Current state

- **Entry points.** `capsuleStructureOverlap` (`physics/collision.cpp`) dispatches by kind to `capsuleBoxOverlap` and `capsuleWedgeOverlap`.
  - `queryStructureContacts`, `classifyStructureSupport`, `nearestStructureSurface` and `sweptStructureContacts` (`physics/surface_contact.cpp`) call only `capsuleStructureOverlap`.
  - `step_up.hpp` (`classifyLedgeContact`, `ledgeAwareNormal`, `stepLift`, `wallSeparation`), `ski_field.cpp`, `grapple.cpp`, `grapple_step.cpp`, `projectile.cpp`, `explosion.cpp` and `body_contacts.cpp` reach structures only through those queries and `structureContainsPoint` (already tilt-aware).
- **Box and wedge today.** Both start with `toLocalAxis` (yaw only: `a.cos_yaw = std::cos(s.yaw_rad)`), which assumes an upright axis (bottom and top share x and y).
  - Plain box and wedge: `capsulePrismLocal`, an x-z polygon extruded along local y.
  - Tapered box: `capsuleTaperedBoxLocal`, against six face planes (`taperedBoxFaces`, `insideFaceQuad`, `closestSegmentPair`), clipping a vertical axis.
  - `finishStructureHit` turns the normal and contact back by yaw.
- **Doxygen.** The "Structure primitives" comment in `collision.hpp` says each primitive has "a single yaw rotation about world +z" and that the axis "must share x and y (upright)". `capsuleBoxOverlap` documents the outside, inside and tapered rules. `capsuleWedgeOverlap` has only its frame reference.
- **Already tilt-invariant.** `boundingSphere` (`surface_contact.cpp`) is centred on the structure centre with the farthest-corner reach, which a rotation about the centre keeps. The `classifyStructureSupport` reject (just landed) uses it, so tilted solids are pruned exactly like upright ones.
- **Part 1 API used** (`world/structure_frame.hpp`, target `//src/unbound/world:structure_frame`): `structureTilted`, `structureAxes`, `structureLocalPoint`, `structureWorldPoint`, `structureCorners` (box: bottom 0..3 = (-,-), (+,-), (+,+), (-,+) at z = -hz, top 4..7 in the same order at +hz; wedge: bottom 0..3, then (hx, -hy, hz), (hx, hy, hz)).
- **Status.** `docs/status/simulation.md`: "collision, the bake and the renderer still treat every structure as yaw-only, and nothing can author a tilt yet."

## Design

### Probe result this design rests on

`generated/probe/structure-tilt-2/` (BASE 292cb24f86cf5363a051dc14ade990d793a0330b; `physics/collision.cpp` there equals `main`'s). The solver below was applied verbatim and built with no fixes.

- **Shapes and capsules.** Random box, tapered box (insets from -0.4 to 0.9 of the half extent) and wedge; half extents 0.3 to 8 m; any yaw; pitch in [-π/2, π/2], roll in [-π, π]; centres up to 100 m. Upright capsules of radius 0.2 to 1.2 m and axis 0 (a sphere, 10 %) to 2 m, placed within 1.4 × (half extent + radius) of the centre on each local axis.
- **Sanity.** `capsuleBoxOverlap` on a 1 m cube with a radius-400 axis from z 1300 to 2800 gives hit, penetration 100, normal (0, 0, 1), contact (0, 0, 1000), today and through the new solver. A brute-force oracle (hull planes found from `structureCorners` by trying every corner triple, triangulated facets, exact point-triangle distance outside, greatest plane excess inside, ternary search along the axis) agrees with today's production code on all 100 000 zero-tilt cases (0 mismatches in hit, penetration, normal, contact).
- **A, zero tilt, new solver vs today's code.** 100 000 cases: 0 hit mismatches, penetration within 2.7e-12 mm, normal within 8.4e-13, every contact valid.
- **B, tilted, production dispatch vs oracle.** 0 mismatches in hit, penetration (within 1e-3 mm; worst 9.7e-12), normal (within 1e-4; worst 3.0e-7) or contact (within 1e-2 mm; worst 1.4e-10):

  | Kind | Tested | Axis inside | Hit outside | Miss |
  |---|---|---|---|---|
  | box | 33 248 | 8358 | 5718 | 19 172 |
  | tapered box | 33 397 | 6492 | 5192 | 21 713 |
  | wedge | 33 355 | 4589 | 4683 | 24 083 |

- **D, cost.** Over the same 1024 shapes and capsule placements, a tilted call takes 491 ns and an upright one 166.5 ns: ratio 2.95 (rule: ≤ 4, so no early-out). The test only runs for solids that pass the bounding-sphere reject.
- `collision_test`, `pipe_collision_test` and `kernel_identity_test` pass with the dispatch in place.

### Behaviour (the contract the Doxygen states)

The solid is the convex hull of `structureCorners(s)` in its local frame, placed in world by `structureAxes`/`structureWorldPoint`. In that frame the upright capsule's axis is a general segment from `structureLocalPoint(bottom)` to `structureLocalPoint(top)`.

- **Axis partly inside the solid:** clip the segment against every face plane. If a stretch remains, its midpoint is pushed out through the face of least depth. Penetration = radius + depth, the normal is that face's outward normal (in world), and the contact is the exit point (midpoint + normal × depth).
- **Otherwise:** the nearest pair between the segment and the solid's surface. A hit when its distance is below `radius`: penetration = radius − distance, the normal points from the solid point toward the axis point, and the contact is the solid point. When the distance is below 1e-9 mm the normal is world +z.
- **A sphere** (bottom == top) is a zero-length axis: inside means the point is inside the solid.

This is the untilted rules' wording, so tilted and untilted results agree at pitch = roll = 0 (probe A). Walk support, ledges and steps need no change: they judge the returned normal and the containment test (developer decision: `k_walk_support_cos` unchanged on tilted faces).

### Implementation (verbatim from the probe)

`src/unbound/physics/collision.cpp`:

1. Add `#include "src/unbound/world/structure_frame.hpp"` after the `pipe_bend.hpp` include.
2. Insert this block in the anonymous namespace right after `capsuleTaperedBoxLocal`. It reuses that file's `closestSegmentPair`.

```cpp
// One planar face of a tilted box or wedge in its local frame: outward unit normal, plane offset (a
// point q is on the solid side when dot(normal, q) <= offset) and its `count` (3 or 4) corners,
// counter-clockwise seen from outside.
struct ConvexFace {
    Vec3<double> normal;
    double offset = 0.0;
    std::array<Vec3<double>, 4> corners;
    std::size_t count = 0;
};

// The faces of a box (6: bottom, top, -y, +x, +y, -x) or wedge (5: bottom, +x back, slope, -y,
// +y) in its local frame, from structureCorners.
struct ConvexFaces {
    std::array<ConvexFace, 6> faces;
    std::size_t count = 0;
};

ConvexFaces convexFaces(StructurePrimitive const& s) {
    static constexpr std::array<std::array<int, 4>, 6> k_box_faces{
        {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}}};
    static constexpr std::array<std::array<int, 4>, 5> k_wedge_faces{
        {{0, 3, 2, 1}, {1, 2, 5, 4}, {0, 4, 5, 3}, {0, 1, 4, -1}, {2, 3, 5, -1}}};
    StructureCorners const c = structureCorners(s);
    bool const box = s.kind == StructureKind::k_box;
    std::size_t const n = box ? k_box_faces.size() : k_wedge_faces.size();
    ConvexFaces out;
    out.count = n;
    for (std::size_t f = 0; f < n; ++f) {
        std::array<int, 4> const& idx = box ? k_box_faces[f] : k_wedge_faces[f];
        ConvexFace& face = out.faces[f];
        face.count = idx[3] < 0 ? 3 : 4;
        for (std::size_t k = 0; k < face.count; ++k) {
            face.corners[k] = c.points[static_cast<std::size_t>(idx[k])];
        }
        Vec3<double> const raw =
            cross(face.corners[1] - face.corners[0], face.corners[2] - face.corners[0]);
        face.normal = raw / std::sqrt(dot(raw, raw));
        face.offset = dot(face.normal, face.corners[0]);
    }
    return out;
}

// Whether `q`, already in `face`'s plane, lies inside its convex polygon (boundary inclusive).
bool insideConvexFace(ConvexFace const& face, Vec3<double> const& q) {
    for (std::size_t i = 0; i < face.count; ++i) {
        Vec3<double> const& a = face.corners[i];
        Vec3<double> const& b = face.corners[(i + 1) % face.count];
        if (dot(cross(b - a, q - a), face.normal) < -1e-9) return false;
    }
    return true;
}

// Exact test of the capsule whose axis runs from s0 to s1 (any direction; s0 == s1 is a sphere),
// both in the solid's local frame, against the convex solid `f`. Inside: the axis's stretch inside
// every face plane is clipped parametrically and its midpoint pushed out through the face of least
// depth. Outside: the nearest pair between the axis and the faces (endpoint projections inside a
// face, edge-axis closest pairs). `up_local` is world +z in the local frame, the normal when the
// axis touches the surface exactly.
bool capsuleConvexLocal(Vec3<double> const& s0, Vec3<double> const& s1, double radius_mm,
                        ConvexFaces const& f, Vec3<double> const& up_local, Vec3<double>* n_local,
                        double* pen_mm, Vec3<double>* contact_local) {
    Vec3<double> const d = s1 - s0;
    double t_lo = 0.0;
    double t_hi = 1.0;
    bool blocked = false;
    for (std::size_t i = 0; i < f.count; ++i) {
        ConvexFace const& face = f.faces[i];
        double const room = face.offset - dot(face.normal, s0);
        double const rate = dot(face.normal, d);
        if (std::abs(rate) < 1e-12) {
            blocked = blocked || room < 0.0;
            continue;
        }
        double const t = room / rate;
        if (rate > 0.0) {
            t_hi = std::min(t_hi, t);
        } else {
            t_lo = std::max(t_lo, t);
        }
    }
    if (!blocked && t_hi >= t_lo) {
        Vec3<double> const mid = s0 + d * (0.5 * (t_lo + t_hi));
        double best_depth = std::numeric_limits<double>::max();
        std::size_t exit_face = 0;
        for (std::size_t i = 0; i < f.count; ++i) {
            double const depth = f.faces[i].offset - dot(f.faces[i].normal, mid);
            if (depth < best_depth) {
                best_depth = depth;
                exit_face = i;
            }
        }
        *n_local = f.faces[exit_face].normal;
        *pen_mm = radius_mm + best_depth;
        *contact_local = mid + f.faces[exit_face].normal * best_depth;
        return true;
    }
    double best_sq = std::numeric_limits<double>::max();
    Vec3<double> axis_pt = s0;
    Vec3<double> solid_pt = s0;
    auto const consider = [&](Vec3<double> const& on_axis, Vec3<double> const& on_solid) {
        Vec3<double> const delta = on_axis - on_solid;
        double const d_sq = dot(delta, delta);
        if (d_sq < best_sq) {
            best_sq = d_sq;
            axis_pt = on_axis;
            solid_pt = on_solid;
        }
    };
    for (std::size_t i = 0; i < f.count; ++i) {
        ConvexFace const& face = f.faces[i];
        for (Vec3<double> const& end : {s0, s1}) {
            Vec3<double> const projected =
                end - face.normal * (dot(face.normal, end) - face.offset);
            if (insideConvexFace(face, projected)) consider(end, projected);
        }
        for (std::size_t k = 0; k < face.count; ++k) {
            auto const [on_axis, on_edge] = closestSegmentPair(
                s0, s1, face.corners[k], face.corners[(k + 1) % face.count]);
            consider(on_axis, on_edge);
        }
    }
    double const dist = std::sqrt(best_sq);
    if (dist >= radius_mm) return false;
    *n_local = dist > 1e-9 ? (axis_pt - solid_pt) / dist : up_local;
    *pen_mm = radius_mm - dist;
    *contact_local = solid_pt;
    return true;
}

// The tilted box or wedge test: the capsule axis taken into the solid's local frame
// (structureLocalPoint), solved by capsuleConvexLocal, the result taken back to world.
bool capsuleTiltedOverlap(Vec3<Length> const& capsule_bottom, Vec3<Length> const& capsule_top,
                          Length radius, StructurePrimitive const& s, Vec3<double>* normal,
                          Length* penetration, Vec3<Length>* contact_point) {
    auto const to_mm = [](Vec3<Length> const& p) {
        return Vec3<double>{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                            p.z.numerical_value_in(mm)};
    };
    StructureAxes const axes = structureAxes(s);
    Vec3<double> const up_local{axes.x.z, axes.y.z, axes.z.z};
    Vec3<double> n_local;
    double pen_mm = 0.0;
    Vec3<double> contact_local;
    if (!capsuleConvexLocal(structureLocalPoint(s, to_mm(capsule_bottom)),
                            structureLocalPoint(s, to_mm(capsule_top)),
                            radius.numerical_value_in(mm), convexFaces(s), up_local, &n_local,
                            &pen_mm, &contact_local)) {
        return false;
    }
    *normal = axes.x * n_local.x + axes.y * n_local.y + axes.z * n_local.z;
    *penetration = pen_mm * mm;
    if (contact_point != nullptr) {
        Vec3<double> const w = structureWorldPoint(s, contact_local);
        *contact_point = {w.x * mm, w.y * mm, w.z * mm};
    }
    return true;
}
```

3. Make this the first statement of `capsuleBoxOverlap` (and the same with `wedge` in `capsuleWedgeOverlap`), before `toLocalAxis`:

```cpp
    if (structureTilted(box)) {
        return capsuleTiltedOverlap(capsule_bottom, capsule_top, radius, box, normal, penetration,
                                    contact_point);
    }
```

`src/unbound/physics/BUILD.bazel`: add `"//src/unbound/world:structure_frame",` to `cc_library(name = "sim")` deps, next to `"//src/unbound/world:structure_contains",`. No new package edge (`physics -> world` exists in `scripts/dependency_rules.txt`).

### Public API sketch

No declaration changes. Doxygen changes in `src/unbound/physics/collision.hpp`:

The "Structure primitives" section comment: replace the "Frame convention" paragraph with:

```cpp
// Frame convention: each primitive is centred at its `center_*_mm`. An untilted one turns only
// about world +z (yaw), which leaves the upright capsule axis upright, so its test transforms the
// axis into the yaw-local frame (translate by -center, rotate by -yaw), solves against the now
// axis-aligned primitive, and rotates the outward normal / contact point back to world. A tilted
// box or wedge (structureTilted, world/structure_frame.hpp) is also turned by pitch and roll; its
// test takes the axis into the full local frame (structureLocalPoint), where it is a general
// segment, and solves exactly against the convex solid. `capsule_bottom`/`capsule_top` are the
// axis endpoints (as capsuleAxisEndpoints produces); they must share x and y (upright). `normal`
// (unit, pointing out of the surface toward the capsule), `penetration`, and `*contact_point`
// (nullable) are filled only on a true return.
```

`capsuleBoxOverlap` `\detail`: append

```cpp
///   Tilted (structureTilted: pitch_rad or roll_rad non-zero): the solid is the convex hull of
///   structureCorners(box), placed by structureAxes, and the test is exact against it for the axis
///   in its tilted local direction. Axis partly inside the solid: the axis's stretch inside every
///   face plane is found, its midpoint pushed out through the face of least depth; penetration =
///   radius + depth, the normal is that face's outward world normal, the contact the exit point.
///   Otherwise true when the axis comes closer than `radius` to the solid: penetration = radius -
///   distance, the normal points from the nearest solid point toward the axis (world +z when the
///   two coincide), the contact is that point. These are the untilted rules, so at pitch = roll =
///   0 they give the untilted results.
/// \pre A tilted box has half_x_mm, half_y_mm, half_z_mm > 0 and boxShapeValid (its faces are
///   then planar polygons of positive area).
```

`capsuleWedgeOverlap` `\detail`: append

```cpp
///   Untilted: the ramp's triangular x-z cross-section (z = -half_z at local -x rising to +half_z
///   at +x, vertical back face at +x) extruded along local y over [-half_y, half_y], with the
///   box's outside and inside rules. Tilted (structureTilted): the convex hull of
///   structureCorners(wedge), placed by structureAxes, with the tilted box's rules
///   (capsuleBoxOverlap).
/// \pre A tilted wedge has half_x_mm, half_y_mm, half_z_mm > 0.
```

### Blast radius

| Changed | Target | Dependents |
|---|---|---|
| `collision.hpp` (Doxygen only) | `//src/unbound/physics:types` | 293 |
| `collision.cpp` | `//src/unbound/physics:sim` | 285 (the `.cpp` change recompiles one file and relinks) |
| `physics/BUILD.bazel` | `:sim` deps | — |

3 files, 1 module (physics), about 30 to 50 coder turns.

### Derived data

None. No shipped map holds a tilt, and the tilted branch is gated by `structureTilted`, so the kernel identity hashes, snapshot version and replay version stay unchanged (probe: `kernel_identity_test` passes with the dispatch). No `.fpsmap` change.

## Acceptance criteria

- `capsuleBoxOverlap` and `capsuleWedgeOverlap` start with the `structureTilted` dispatch to `capsuleTiltedOverlap`; the solver block is in `collision.cpp`'s anonymous namespace as given; untilted code paths are byte-for-byte unchanged.
- `:sim` depends on `//src/unbound/world:structure_frame`.
- `collision.hpp` carries the frame comment and the two Doxygen additions of the sketch; no declaration changes.
- The existing `collision_test`, `pipe_collision_test`, `step_up_test`, `step_up_run_test`, `surface_contact_test` and `kernel_identity_test` pass without edits; the identity hashes are unchanged.
- The diff touches only `src/unbound/physics/collision.{hpp,cpp}`, `src/unbound/physics/BUILD.bazel` and new or changed test files.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Through the public functions only (`capsuleBoxOverlap`, `capsuleWedgeOverlap`, `capsuleStructureOverlap`, the `surface_contact.hpp` queries, `step()`), on structures built in code with non-zero pitch or roll. Points and capsules sit at least 1 mm away from any hit/miss or inside/outside boundary. Penetrations compare within 1e-3 mm, normals within 1e-6 per component.

- **Rigidity (main relation).** For a tilted box, tapered box and wedge at random yaw, pitch in [-π/2, π/2] (±π/2 included), roll in [-π, π]: a sphere (bottom == top) at `structureWorldPoint(s, l)` gives the same hit and penetration as the same sphere at `structureWorldPoint(twin, l)` against the untilted twin (pitch = roll = 0). The tilted normal equals the twin's normal re-expressed through the axes, i.e. `structureAxes(s)` applied to the twin's local normal. The contact is `structureWorldPoint(s, twin's local contact)`. (A sphere has no axis direction, so the two problems are the same rigid problem.)
- **Upright capsule on a tilted top.** Box pitched by 10°, half extents at least 10 × the capsule radius, capsule axis above the top face's centre:
  - The normal equals `structureAxes(s).z` (the top face's outward normal).
  - Penetration = radius − (distance from the axis's lowest point to the face plane) when that distance is positive and below the radius.
  - No hit when the capsule is lifted by radius + 1 mm beyond contact.
- **Axis crossing the solid.** An upright axis through the middle of a box rolled by 45°: hit with penetration > radius, the normal equal to one face's outward normal (one of ±`structureAxes(s).x/y/z`), and the contact on that face (`structureContainsPoint` true at the contact, false 1 mm along the normal).
- **Overhang.** A wedge with roll π (slope face pointing down) above a capsule rising into it from below: the normal has negative z and equals the slope face's world normal.
- **Miss.** A capsule beside a tilted box whose untilted twin it would touch, and vice versa: hit flags follow the tilted shape.
- **Dispatch.** `capsuleStructureOverlap` returns exactly what `capsuleBoxOverlap`/`capsuleWedgeOverlap` return for tilted shapes. An arc, frustum, sphere or bend with non-zero pitch and roll gives the same result as with both 0.
- **Queries.**
  - `classifyStructureSupport` supports an upright capsule resting on the middle of the top face of a box pitched by 10° (normal z = cos 10°). It does not support one touching the middle of the top face of a box pitched by 70° (cos 70° < `k_walk_support_cos`).
  - `nearestStructureSurface` from a point above a tilted face returns the face's normal and the plane distance.
- **Smoke (through `step()`, every suit, as in `step_up_run_test.cc`).**
  - A body dropped onto the middle of a large box pitched by 10° is grounded on it after 2 s. At that tick, `capsuleBoxOverlap` with the body's radius inflated by `k_ground_epsilon_mm` reports a contact whose normal is the box's top face normal (`structureAxes(s).z`).
  - A body dropped onto a box pitched by 70° is never grounded on that face.
  - A body jetting up under a wedge with roll π stops below it.
- **Must not be tested:** the face table order, `capsuleConvexLocal` and the other file-local helpers, the cost, exact floating values beyond the tolerances, and any particular tie-break between faces of equal depth.

## Playtest steps

None. No map can author a tilt until part 3, and the untilted paths are unchanged.

## Sequencing

1. `physics/BUILD.bazel` dep; `collision.cpp` include, solver block and the two dispatches. This builds and passes `tools/run_tests.sh` (no header change, so only `:sim` recompiles).
2. `collision.hpp` frame comment and Doxygen (rebuilds the 293 dependents of `:types`).

File-disjoint from every open plan except those editing `physics/collision.*`.

## Out of scope / follow-ups

- Part 3 (PLAN-structure-tilt.md "Part 3"): manifest keys, bake rules (which also enforce this plan's positive half extents for a tilted wedge: the bake checks them today only for boxes), render mesh, 2D view, editor, world consumers.

## Open questions

None.
