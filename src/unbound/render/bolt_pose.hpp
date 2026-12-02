/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/state/projectile.hpp"

// The drawn bolt's world pose: pure, a function of the projectile's own state alone, like
// kinematics/weapon_pose.hpp's poses and render/disc_pose.hpp's DiscPose -- both the sim and the 3D
// renderer agree on the same body from the same input.
namespace unbound::render {

/// \brief A drawn bolt: centre (the projectile's current position -- the caller substitutes its
///   sub-tick head), unit `axis` along the velocity, drawn radius and half length in mm.
struct BoltPose {
    unbound::Vec3<double> center_mm;
    unbound::Vec3<double> axis;
    double radius_mm = 0.0;
    double half_length_mm = 0.0;
};

/// \brief The bolt for `p`: `axis = normalize(velocity)`, falling back to world `+x` when
///   `|velocity| < 1 mm/s`; `radius_mm = 15`, `half_length_mm = 200`. Pure; defined for every `p`
///   (kind is not checked -- the caller only asks for `isBoltProjectile` kinds: `k_bolt` or
///   the imploder's bolt).
/// \todo ISSUE 26-09-16-00 Fix impaler bolt, trail, viewmodel and blast visuals
/// \todo ISSUE 26-09-25-00 Fix visuals of attached bolts, grenades and blasts
[[nodiscard]] BoltPose boltPose(unbound::ProjectileState const& p);

/// \brief The drawn launcher shell for `p`: centre the projectile's position, `axis =
///   normalize(velocity)`, falling back to world `+x` when `|velocity| < 1 mm/s` (as `boltPose`);
///   `radius_mm = drawnRoundRadius` of a launcher firing `k_launcher_grenade`
///   (`weapon::WeaponType::k_grenade_launcher_m`, 40 mm), `half_length_mm =
///   k_launcher_grenade_half_length` (105 mm). Pure; defined for every `p` (kind is not checked --
///   the caller only asks for `k_launcher_grenade` rounds).
[[nodiscard]] BoltPose launcherGrenadePose(unbound::ProjectileState const& p);

/// \brief Whether `kind` is drawn with `boltPose`: `k_bolt` or the imploder's bolt.
/// \todo ISSUE 26-10-19-15 Launcher shell and weapon model leftovers
[[nodiscard]] constexpr bool isBoltProjectile(unbound::weapon::ProjectileType kind) {
    return kind == unbound::weapon::ProjectileType::k_bolt ||
           kind == unbound::weapon::ProjectileType::k_bolt;
}

}  // namespace unbound::render
