#include "src/unbound/render/bolt_pose.hpp"

#include <cmath>

namespace unbound::render {

BoltPose boltPose(unbound::ProjectileState const& p) {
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

    return BoltPose{center_mm, axis, 15.0, 200.0};
}

}  // namespace unbound::render
