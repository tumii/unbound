/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/disc_pose.hpp"

#include <cmath>

#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/round_size.hpp"

namespace unbound::render {

DiscPose discPose(unbound::ProjectileState const& p) {
    unbound::Vec3<double> const world_up{0.0, 0.0, 1.0};
    unbound::Vec3<double> const center_mm{
        static_cast<double>(p.live.position.x.numerical_value_in(unbound::mm)),
        static_cast<double>(p.live.position.y.numerical_value_in(unbound::mm)),
        static_cast<double>(p.live.position.z.numerical_value_in(unbound::mm))};
    unbound::Vec3<double> const velocity_mm_per_s{
        static_cast<double>(p.live.velocity.x.numerical_value_in(unbound::mm / unbound::s)),
        static_cast<double>(p.live.velocity.y.numerical_value_in(unbound::mm / unbound::s)),
        static_cast<double>(p.live.velocity.z.numerical_value_in(unbound::mm / unbound::s))};

    unbound::Vec3<double> axis = world_up;
    double const speed_sq = unbound::dot(velocity_mm_per_s, velocity_mm_per_s);
    if (speed_sq >= 1.0) {
        unbound::Vec3<double> const v_hat = velocity_mm_per_s * (1.0 / std::sqrt(speed_sq));
        if (std::abs(v_hat.z) > unbound::k_weapon_pose_near_vertical_dot) {
            axis = unbound::Vec3<double>{1.0, 0.0, 0.0};
        } else {
            axis = unbound::normalized(world_up - v_hat * unbound::dot(world_up, v_hat));
        }
    }

    auto const radius_mm = static_cast<double>(
        unbound::discDrawRadius(p.spawn.weapon).numerical_value_in(unbound::mm));
    double const half_thickness_mm =
        (static_cast<double>(unbound::k_disc_half_thickness_percent) / 100.0) * radius_mm;
    return DiscPose{center_mm, axis, radius_mm, half_thickness_mm};
}

DiscPose discHaloPose(DiscPose const& disc) {
    DiscPose halo = disc;
    halo.radius_mm = k_disc_halo_radius_scale * disc.radius_mm;
    halo.half_thickness_mm = k_disc_halo_half_thickness_fraction * disc.half_thickness_mm;
    return halo;
}

}  // namespace unbound::render
