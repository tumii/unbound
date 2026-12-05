/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/bolt_pose.hpp"

#include <cmath>
#include <utility>

#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/weapon/round_size.hpp"

namespace unbound::render {

namespace {

/// \brief The projectile's position and its unit flight direction, world `+x` below 1 mm/s.
std::pair<unbound::Vec3<double>, unbound::Vec3<double>> centerAndAxis(
    unbound::ProjectileState const& p) {
    unbound::Vec3<double> const center_mm{
        static_cast<double>(p.live.position.x.numerical_value_in(unbound::mm)),
        static_cast<double>(p.live.position.y.numerical_value_in(unbound::mm)),
        static_cast<double>(p.live.position.z.numerical_value_in(unbound::mm))};
    unbound::Vec3<double> const velocity_mm_per_s{
        static_cast<double>(p.live.velocity.x.numerical_value_in(unbound::mm / unbound::s)),
        static_cast<double>(p.live.velocity.y.numerical_value_in(unbound::mm / unbound::s)),
        static_cast<double>(p.live.velocity.z.numerical_value_in(unbound::mm / unbound::s))};

    unbound::Vec3<double> axis{1.0, 0.0, 0.0};
    double const speed_sq = unbound::dot(velocity_mm_per_s, velocity_mm_per_s);
    if (speed_sq >= 1.0) {
        axis = velocity_mm_per_s * (1.0 / std::sqrt(speed_sq));
    }

    return {center_mm, axis};
}

}  // namespace

BoltPose boltPose(unbound::ProjectileState const& p) {
    auto const [center_mm, axis] = centerAndAxis(p);
    return BoltPose{center_mm, axis, 15.0, 200.0};
}

BoltPose launcherGrenadePose(unbound::ProjectileState const& p) {
    auto const [center_mm, axis] = centerAndAxis(p);
    double const radius_mm = static_cast<double>(
        unbound::modelling::drawnRoundRadius(unbound::weapon::WeaponType::k_grenade_launcher_m)
            .numerical_value_in(unbound::mm));
    double const half_length_mm = static_cast<double>(
        unbound::weapon::k_launcher_grenade_half_length.numerical_value_in(unbound::mm));
    return BoltPose{center_mm, axis, radius_mm, half_length_mm};
}

}  // namespace unbound::render
