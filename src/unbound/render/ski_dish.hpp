#pragma once

#include <optional>

#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/ski_dish_tuning.hpp"
#include "src/unbound/world/map_data.hpp"

// The ski dish (PLAN-ego-view-polish): the translucent spherical-cap dish drawn under a skiing
// agent, round while skiing omnidirectionally and a long ellipse along the steer axis while
// skiing directionally. Pure pose math shared by the 3D and 2D backends; no SDL, no GPU.
namespace unbound::render {

/// \brief A ski dish in world mm: the cap's lowest point, its axis, and its ellipse.
struct SkiDishPose {
    Vec3d bottom_mm;  ///< the feet (body.position)
    Vec3d up;         ///< unit, the dish axis
    Vec3d long_axis;  ///< unit, perpendicular to `up`
    double long_radius_mm = 0.0;
    double short_radius_mm = 0.0;
    double height_mm = 0.0;
};

/// \brief The dish drawn under a skiing agent, or nullopt when `state.body.skiing` is false.
/// \detail r = suit::describe(state.suit_type).radius in mm. `bottom_mm` is body.position,
///   lifted along world z out of the terrain (see the last bullet).
///   - `up`: normalize(attach_normal) when structure_supported or wall_supported and attach_normal
///     is non-zero. Otherwise the normalized sampleGround(map, x, y).normal at the feet, when that
///     sample's height is within k_ski_dish_ground_tolerance_mm of the feet z (inclusive) and the
///     normal is non-zero. Otherwise (0, 0, 1).
///   - Directional (ski_axis minus its component along `up` has length > 1e-6): long_axis = that
///     projection normalized, long_radius = k_ski_dish_long_radius_scale · r, short_radius =
///     k_ski_dish_short_radius_scale · r.
///   - Omnidirectional (otherwise, including a zero ski_axis or one parallel to `up`): long =
///     short = k_ski_dish_omni_radius_scale · r, and long_axis is world +x projected into the plane
///     perpendicular to `up` and normalized (world +y projected the same way if that is
///     degenerate).
///   - height_mm = k_ski_dish_height_mm.
///   - Terrain lift: when `up` came from the ground sample (not from attach_normal, and not the
///     (0, 0, 1) fallback), the dish surface is checked at its lowest point and at 8 points on
///     each of the half-radius and rim ellipses (the unit cap's profile, scaled like the drawn
///     mesh). With d the largest amount by which sampleGround's height at such a point's (x, y)
///     exceeds that point's z, bottom_mm.z is raised by d + k_ski_dish_ground_clearance_mm when
///     that is positive; otherwise it stays at the feet. So the whole dish stays above the drawn
///     layer-0 terrain (which follows the same triangles as sampleGround) while the agent skis
///     on it: the feet may sit slightly in the surface, and a dish wider than the body spans
///     uneven ground.
///   Pure.
[[nodiscard]] std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map);

/// \brief The dish's cut through a 2D slice: half-width along the slice, height, and axis.
struct SkiDishProfile {
    double half_width_mm = 0.0;
    double height_mm = 0.0;
    double up_along = 0.0;  ///< the axis in the slice plane: component along slice_dir
    double up_z = 1.0;      ///< and along world z; (up_along, up_z) is unit
};

/// \brief The profile of `pose` in the vertical plane through the feet along `slice_dir`.
/// \pre `slice_dir` is a unit vector with z = 0; `pose` is a skiDishPose result (unit, mutually
///   perpendicular `up` and `long_axis`, positive radii).
/// \detail d = slice_dir minus its component along pose.up, normalized. With θ the angle of d
///   from long_axis in the dish plane (cos θ = d · long_axis, sin θ = d · (up × long_axis)),
///   half_width = 1 / sqrt(cos²θ / long² + sin²θ / short²), so it is long_radius along the long
///   axis and short_radius across it. If d is degenerate (slice_dir parallel to `up`), it is
///   short_radius. (up_along, up_z) = (dot(up, slice_dir), up.z) normalized, or (0, 1) if that is
///   degenerate. height_mm = pose.height_mm. Pure.
[[nodiscard]] SkiDishProfile skiDishSliceProfile(SkiDishPose const& pose, Vec3d const& slice_dir);

}  // namespace unbound::render
