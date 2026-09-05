#include "src/unbound/physics/tutorial_course.hpp"

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

namespace unbound::tutorial {

namespace {
DeployableState block(double x_mm, std::int32_t hitpoints, std::int32_t shield_max) {
    DeployableState state;
    state.center = Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                          exactLengthFromMm(0), exactLengthFromMm(15000)};
    state.half_extents = Vec3<ExactLength>{exactLengthFromMm(1000), exactLengthFromMm(40000),
                                           exactLengthFromMm(1000)};
    state.yaw = 0;
    state.team_id = 0;
    state.owner = 0;
    state.hitpoints = hitpoints;
    state.hitpoints_max = hitpoints;
    state.shield = shield_max;
    state.shield_max = shield_max;
    return state;
}
}  // namespace

std::array<DeployableState, 5> courseDeployables() {
    return {
        block(k_block_x_mm[0], 1, 0),
        block(k_block_x_mm[1], 1, 0),
        block(k_block_x_mm[2], 1, 0),
        block(k_shielded_block_x_mm[0], k_shielded_block_hitpoints, 500),
        block(k_shielded_block_x_mm[1], k_shielded_block_hitpoints, 500),
    };
}

}  // namespace unbound::tutorial
