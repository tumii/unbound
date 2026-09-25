#pragma once

#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/projectile.hpp"

// The drawn disc's world pose: pure, a function of the projectile's own state alone (like
// physics/weapon_pose.hpp's poses), so both the sim (radius) and the 3D renderer (radius, axis,
// thickness) agree from the identical input. See
// docs/plans/PLAN-visual-fidelity-weapons-arm.md's Design section ("Disc axis").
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
///   (up . v_hat))`; `radius_mm = discRenderRadiusMm(p.weapon)`, `half_thickness_mm =
///   k_disc_half_thickness_fraction * radius_mm`. Pure; defined for every `p` (kind is not
///   checked -- the caller only asks for `isDiscLikeProjectile` kinds: `k_disc` or, since
///   PLAN-shuriken-launcher, the shuriken (a kinetic disc)).
[[nodiscard]] DiscPose discPose(unbound::ProjectileState const& p);

}  // namespace unbound::render
