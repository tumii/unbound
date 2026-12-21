/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/structure/structure_primitive.hpp"

// Camera placement against the map's solid volume. resolveCameraBoom places
// the third-person and chase cameras: a boom from inside the framed body over
// a pivot out to the dolly-controlled position, keeping a clearance on every
// side from terrain, region walls and structures. resolveSpringArm serves the
// first-person eye only.
//
// VOLUME-AWARE, not layer-0-only (unlike heightfield_pick.hpp's
// intersectRayWithHeightfield): both functions test the same solid-volume
// model the movement sim resolves contacts against, so a cave ceiling or a
// region wall blocks the camera as it blocks a body. resolveCameraBoom tests
// a 15-point stencil with pointInSolidColumn and structureContainsPoint, so
// its clearance holds on every side and structures stop it too.
// resolveSpringArm walks solidIntervals per column, so its clearance pads only
// the floors and ceilings and structures are not tested.
//
// Pure math over the GameMap volume model; no SDL, no GPU, no mp-units --
// exercised entirely by gtest, same house pattern as heightfield_pick.hpp.

namespace unbound {
struct GameMap;
}  // namespace unbound

namespace unbound::render3d {

/// \brief Bisection refinement steps once the marching step brackets the first blocked sample;
///   mirrors heightfield_pick.hpp's k_heightfield_refine_iterations so the arm's stopping point is
///   smooth (sub-millimetre along the arm) rather than snapping in step_mm increments, which would
///   read as jitter as the camera moves.
inline constexpr int k_camera_arm_refine_iterations = 20;

/// \brief Result of resolving a spring arm. `position` is always well-defined (it degrades to
///   `min_distance_mm` from the pivot rather than ever failing).
struct SpringArmResult {
    Vec3 position;         // world millimetres, the eye placement to use
    bool clamped = false;  // true if the arm was shortened by an obstruction
};

/// \brief First-person eye only: walks the segment from `pivot` (the point near the ego the arm
///   swings around, e.g. ego position + eye height) toward `desired_position` (the fully-extended
///   placement the un-collided dolly distance would give) and returns the furthest point along it
///   that keeps at least `clearance_mm` of daylight from any solid volume at `(map, x, y, z)`.
/// \detail Both a hill between the two points and the desired position itself sitting inside/under
///   terrain are caught by the same walk, since both are just "this point is too close to solid
///   volume." `clearance_mm` pads a column's z-interval bounds (floor, ceiling, slab underside), so
///   it softens vertical stops; a region's vertical/lateral boundary (a shaft rim, a wall) is a
///   hard stop with no added lateral margin. Never returns a point closer than `min_distance_mm` to
///   `pivot`, even if that point is still inside solid volume (a body wedged into a tight
///   corner/tunnel can still clip at the floor) -- a hard floor exists so the arm cannot collapse
///   to zero or invert through the pivot. `step_mm` is the coarse marching step
///   (bisection-refined once a blocked sample is found, see k_camera_arm_refine_iterations); pick
///   it well under the smallest solid feature the arm should never tunnel through.
/// \todo ISSUE 26-07-31-02 Measure and bound collision and volume-query cost
[[nodiscard]] SpringArmResult resolveSpringArm(GameMap const& map, Vec3 const& pivot,
                                               Vec3 const& desired_position, double min_distance_mm,
                                               double clearance_mm, double step_mm);

/// \brief Whether a camera at `p` (world mm) keeps `clearance_mm` from the map's solid volume and
///   its structures, tested at 15 points: `p`, `p ± clearance_mm` along x, y and z, and the eight
///   points `p + (±1, ±1, ±1) * clearance_mm / sqrt(3)`.
/// \pre clearance_mm >= 0; `map` passes `validateLayerOrder` (as pointInSolidColumn needs).
/// \detail False iff any of the 15 points lies inside the map volume (`pointInSolidColumn`,
///   bounds inclusive) or inside any of `map.structures` (`structureContainsPoint`, surface
///   inclusive). With clearance_mm == 0 the 15 points coincide and this is "p is not solid".
///   Deployables are not tested. Pure.
[[nodiscard]] bool cameraPointClear(GameMap const& map, Vec3 const& p, double clearance_mm);

/// \brief Whether the camera stencil at `p` (the 15 points render3d::cameraPointClear tests) is
///   clear of the map volume alone; structures are not tested.
/// \detail Each point is tested with pointInSolidColumn, exactly as cameraPointClear tests the
///   map volume, so cameraPointClear(map, p, c) implies cameraTerrainClear(map, p, c). Pure.
/// \pre clearance_mm >= 0; `map` passes validateLayerOrder.
[[nodiscard]] bool cameraTerrainClear(GameMap const& map, Vec3 const& p, double clearance_mm);

/// \brief A structure of the map a camera test may meet, with its `structureBounds`.
/// \detail `tilted_box` is true iff `structure->kind == StructureKind::k_box`,
///   `structureTilted(*structure)` and `!boxIsTapered(*structure)`; then `axes` equals
///   `structureAxes(*structure)` exactly (each component), and a camera point test against this
///   obstacle uses those axes instead of recomputing them, with the arithmetic of
///   `structureLocalPoint` and the untapered branch of the box test, so it answers exactly as
///   `structureContainsPoint` does. When `tilted_box` is false, `axes` is unspecified.
struct CameraObstacle {
    StructurePrimitive const* structure = nullptr;
    StructureBounds bounds;
    StructureAxes axes{};
    bool tilted_box = false;
};

/// \brief Every structure a `cameraPointClear` test with `clearance_mm` or less can meet for a
///   point inside the box [lo, hi] (closed), in `map.structures` order: the structures whose
///   `structureBounds`, padded by `clearance_mm`, overlap the box, less those the map's structure
///   grid shows cannot reach it.
/// \pre `map.structure_grid` was built over `map.structures` as they are now, or does not cover
///   their count (then every structure is visited); `lo <= hi` on each axis.
/// \detail Gathering once lets a caller test many points of one box without visiting the map's
///   structures per point. Every obstacle's `tilted_box` and `axes` follow CameraObstacle. Pure.
[[nodiscard]] std::vector<CameraObstacle> cameraObstacles(GameMap const& map, Vec3 const& lo,
                                                          Vec3 const& hi, double clearance_mm);

/// \brief `cameraPointClear(map, p, clearance_mm)`, testing structures from `obstacles` only.
/// \pre `obstacles` is `cameraObstacles(map, lo, hi, c)` for a box [lo, hi] holding `p` and
///   `c >= clearance_mm`; then the result equals `cameraPointClear(map, p, clearance_mm)`.
[[nodiscard]] bool cameraPointClear(GameMap const& map,
                                    std::vector<CameraObstacle> const& obstacles, Vec3 const& p,
                                    double clearance_mm);

/// \brief Where a third-person or chase camera stands: the boom from `base` (a point inside the
///   framed body) up to `pivot`, then out along `desired - pivot`, stopped before the first point
///   that is not `cameraPointClear(map, ·, clearance_mm)`.
/// \pre clearance_mm >= 0; step_mm > 0 (values below 1 are treated as 1); `map` as
///   cameraPointClear.
/// \detail Leg 1 runs from `base` to `pivot` and gives `p1`. Leg 2 runs from `p1` to `desired`
///   when `p1 == pivot`, else from `p1` to `p1 + (desired - pivot)`. A leg from `a` to `b`:
///   if `a` is not clear the leg returns `a`; otherwise it tests the samples
///   `a + dir * t` (k = 1, 2, …, while shorter than |b - a|) and then `b`, with
///   `dir = (b - a) * (1.0 / |b - a|)` and `t` the distance along the leg: the samples use
///   `t = step_mm`, then `t` increased by `step_mm` once per sample (repeated addition in double,
///   not `k * step_mm`), the last sample being `b` itself. At the first sample that is not clear
///   it bisects `k_camera_arm_refine_iterations` times between the last clear distance and that
///   sample's distance (`|b - a|` for the last sample), testing `a + dir * t` at
///   `t = 0.5 * (lo + hi)`, and returns `a + dir * lo` for the last clear distance `lo`; if all
///   are clear it returns `b` exactly. A leg of length below 1e-6 mm returns `a`. So:
///   (1) when every tested point is clear, the result equals `desired` bit for bit;
///   (2) the result is `cameraPointClear` unless `base` is not clear, in which case it is `base`;
///   (3) the result lies on leg 1 or on leg 2;
///   (4) there is no minimum distance: the result may be `base` itself.
///   Pure.
/// \todo ISSUE 26-07-31-02 Measure and bound collision and volume-query cost
/// \todo ISSUE 26-09-13-00 Fix chase camera upslope collapse and weapon occlusion
[[nodiscard]] Vec3 resolveCameraBoom(GameMap const& map, Vec3 const& base, Vec3 const& pivot,
                                     Vec3 const& desired, double clearance_mm, double step_mm);

}  // namespace unbound::render3d
