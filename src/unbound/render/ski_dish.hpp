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
///     sample's height is within k_ski_dish_ground_tolerance_mm of the feet z (absolute distance,
///     above or below, inclusive) and the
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
///     (0, 0, 1) fallback), the dish surface is checked at 17 sample points: its lowest point
///     (bottom_mm) and, for each ring fraction f in {0.5, 1.0}, the 8 points at angles
///     a = k · 45° (k = 0..7) measured from long_axis toward up × long_axis:
///     bottom_mm + long_axis · (f · long_radius · cos a) + (up × long_axis) · (f · short_radius ·
///     sin a) + up · h(f), with the cap profile h(f) = (R − sqrt(R² − f²)) · height_mm /
///     k_ski_dish_mesh_height, R = (1 + m²) / (2m), m = k_ski_dish_mesh_height (the unit cap the
///     mesh draws; h(1) = height_mm). With d the largest amount by which sampleGround's height at
///     a sample's (x, y) exceeds that sample's z, bottom_mm.z is raised by
///     min(d + k_ski_dish_ground_clearance_mm, height_mm + k_ski_dish_ground_clearance_mm) when
///     d + k_ski_dish_ground_clearance_mm is positive; otherwise it stays at the feet. Guarantee:
///     when the lift is below its cap, every sample point lies at least
///     k_ski_dish_ground_clearance_mm above sampleGround at its (x, y); between samples, and when
///     the cap is hit (a trough or slope break steeper than the dish), the terrain may cut the
///     dish -- the cap keeps the dish from floating more than its own height plus the clearance
///     above the feet.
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
