/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/vec3.hpp"
#include "unbound/state/projectile.hpp"

// The drawn disc's world pose: pure, a function of the projectile's own state alone (like
// kinematics/weapon_pose.hpp's poses), so both the sim (radius) and the 3D renderer (radius, axis,
// thickness) agree from the identical input.
namespace unbound::render {

/// \brief A drawn disc: centre (the projectile's current position -- the caller substitutes its
///   sub-tick head), unit `axis` (the disc normal), drawn radius and half thickness in mm.
struct DiscPose {
    unbound::Vec3<double> center_mm;
    unbound::Vec3<double> axis;
    double radius_mm = 0.0;
    double half_thickness_mm = 0.0;
};

/// \brief The disc for `p` (Design "Disc axis"): axis = world up when `|velocity| < 1 mm/s`,
///   world +x when `|v_hat.z| > k_weapon_pose_near_vertical_dot`, else `normalize(up - v_hat
///   (up . v_hat))`; `radius_mm = discDrawRadius(p.spawn.weapon)`, `half_thickness_mm =
///   k_disc_half_thickness_percent / 100 * radius_mm` (real division). Pure; defined for every `p`
///   (kind is not checked -- the caller only asks for `isDiscLikeProjectile` kinds: `k_disc`).
/// \todo ISSUE 26-09-07-08 Fix disc bead streak and trail art
[[nodiscard]] DiscPose discPose(unbound::ProjectileState const& p);

/// The halo plate's radius, in drawn disc radii. Engineering.
inline constexpr double k_disc_halo_radius_scale = 1.6;
/// The halo plate's half thickness, as a fraction of the disc's half thickness. Engineering.
inline constexpr double k_disc_halo_half_thickness_fraction = 0.25;
/// The halo plate's alpha (before the round's own fade). Engineering.
inline constexpr float k_disc_halo_alpha = 0.4f;
/// The flying disc body's RGB scale against its round colour, so the centre reads darker than
///   the bright halo rim even for a white shuriken. Engineering.
inline constexpr float k_disc_body_shade = 0.55f;
/// The alpha scale of a disc's tracer streak, so the trail stays subordinate to the plate.
///   Engineering.
inline constexpr float k_disc_tracer_alpha_scale = 0.3f;

/// \brief The glowing plate drawn around a flying disc: `disc`'s centre and axis, radius
///   k_disc_halo_radius_scale * disc.radius_mm, half thickness
///   k_disc_halo_half_thickness_fraction * disc.half_thickness_mm. Pure; defined for every
///   `disc` (zero or negative sizes scale the same way).
[[nodiscard]] DiscPose discHaloPose(DiscPose const& disc);

}  // namespace unbound::render
