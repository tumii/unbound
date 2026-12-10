/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/landing_approach.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound::render {

bool landingApproach(PlayerState const& state, GameMap const& map) {
    Vec3i const feet = toRenderVec3i(state.live.body.position);
    Vec3<double> const feet_mm{static_cast<double>(feet.x), static_cast<double>(feet.y),
                               static_cast<double>(feet.z)};
    if (clearanceAlong(map, feet_mm, Vec3<double>{0.0, 0.0, -1.0}, k_landing_below_range_mm,
                       k_landing_step_mm, 0.0)
            .hit) {
        return true;
    }
    auto const& v = state.live.body.velocity;
    Vec3<double> const velocity_mm_s{static_cast<double>(v.x.numerical_value_in(mm / s)),
                                     static_cast<double>(v.y.numerical_value_in(mm / s)),
                                     static_cast<double>(v.z.numerical_value_in(mm / s))};
    double const speed_mm_s = magnitude(velocity_mm_s);
    if (!(speed_mm_s > 0.0)) return false;
    double const range_mm = std::min(speed_mm_s * k_landing_horizon_s, k_landing_ahead_cap_mm);
    return clearanceAlong(map, feet_mm, velocity_mm_s * (1.0 / speed_mm_s), range_mm,
                          k_landing_step_mm, 0.0)
        .hit;
}

}  // namespace unbound::render
