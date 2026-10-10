#pragma once

#include "src/unbound/render/camera3d.hpp"

// Spring-arm resolution for the third-person/chase cameras: shortens the arm
// from a pivot near the ego toward the fully-extended (dolly-controlled)
// camera position so terrain never cuts the line of sight.
//
// VOLUME-AWARE, not layer-0-only (unlike heightfield_pick.hpp's
// intersectRayWithHeightfield): it walks world/volume_sample.hpp's
// solidIntervals, the same solid-interval model the movement sim resolves
// contacts against, so a cave ceiling or a region wall blocks the arm exactly
// as it blocks a body -- not just layer-0 terrain. A naive layer-0
// raycast was rejected here (a cave map would let the arm reach straight
// through the roof).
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

/// \brief Walks the segment from `pivot` (the point near the ego the arm swings around, e.g. ego
///   position + camera height) toward `desired_position` (the fully-extended placement the
///   un-collided dolly distance would give) and returns the furthest point along it that keeps at
///   least `clearance_mm` of daylight from any solid volume at `(map, x, y, z)`.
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
/// \todo ISSUE 26-09-13-00 Fix chase camera upslope collapse and weapon occlusion
[[nodiscard]] SpringArmResult resolveSpringArm(GameMap const& map, Vec3 const& pivot,
                                               Vec3 const& desired_position, double min_distance_mm,
                                               double clearance_mm, double step_mm);

}  // namespace unbound::render3d
