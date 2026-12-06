/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/flag_line.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound {

bool flagLineClear(GameMap const& map, PlayerState const& agent,
                   Vec3Point<ExactLength> const& flag_base) {
    Capsule const capsule = suitCapsule(agent.spawn.suit_type);
    double const radius = capsule.radius_mm.numerical_value_in(mm);
    double const segment = capsule.segment_length_mm.numerical_value_in(mm);
    auto const& feet = agent.live.body.position;
    double const core_x = static_cast<double>(feet.x.numerical_value_in(mm));
    double const core_y = static_cast<double>(feet.y.numerical_value_in(mm));
    double const core_bottom = static_cast<double>(feet.z.numerical_value_in(mm)) + radius;
    double const core_top = core_bottom + segment;
    double const pole_x = static_cast<double>(flag_base.x.numerical_value_in(mm));
    double const pole_y = static_cast<double>(flag_base.y.numerical_value_in(mm));
    double const base_z = static_cast<double>(flag_base.z.numerical_value_in(mm));
    double const pole_bottom = base_z + k_flag_line_base_lift_mm;
    double const pole_top = base_z + k_flag_pole_height_mm.numerical_value_in(mm);

    double origin_z = 0.0;
    double target_z = 0.0;
    if (core_top < pole_bottom) {
        origin_z = core_top;
        target_z = pole_bottom;
    } else if (core_bottom > pole_top) {
        origin_z = core_bottom;
        target_z = pole_top;
    } else {
        double const middle =
            0.5 * (std::max(core_bottom, pole_bottom) + std::min(core_top, pole_top));
        origin_z = middle;
        target_z = middle;
    }
    Vec3<double> const origin{core_x, core_y, origin_z};
    Vec3<double> const delta{pole_x - core_x, pole_y - core_y, target_z - origin_z};
    double const distance = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    if (distance < 1.0) return true;
    Vec3<double> const direction{delta.x / distance, delta.y / distance, delta.z / distance};
    return !clearanceAlong(map, origin, direction, distance, k_flag_line_step_mm, 0.0).hit;
}

}  // namespace unbound
