#include "src/unbound/physics/tutorial_course.hpp"

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

namespace unbound::tutorial {

namespace {
DeployableState block(double x_mm, std::int32_t hitpoints, std::int32_t shield_max) {
    DeployableState state;
    state.center = Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x_mm)),
                                          exactLengthFromMm(0), exactLengthFromMm(8000)};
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

namespace {

/// \brief A `CourseCheckpoint` centred at (`x_mm`, `y_mm`, `z_mm`) with the parcours stations' own
///   16 m cube `half_extents` (8000, 8000, 8000) and the given `min_speed_mm_s` (0 by default).
CourseCheckpoint checkpointBox(double x_mm, double y_mm, double z_mm, double min_speed_mm_s = 0.0) {
    CourseCheckpoint checkpoint;
    checkpoint.center = CoursePoint{x_mm, y_mm, z_mm};
    checkpoint.half_extents = CoursePoint{8000.0, 8000.0, 8000.0};
    checkpoint.min_speed_mm_s = min_speed_mm_s;
    return checkpoint;
}

}  // namespace

std::optional<CourseCheckpoint> checkpointForPhase(Phase phase) {
    // `terrain` (maps/tutorial_source/gen_tutorial.py's terrain_z_m, sampled at each station's own
    // (x, y) and rounded to the baked heightmap's own grid) baked in verbatim, pinned within 1 mm
    // by world/tutorial_map_test.cc -- see checkpointForPhase's own \detail for the source values.
    switch (phase) {
        case Phase::k_p_leave:
            return checkpointBox(246000.0, 46000.0, 7000.0 + 8000.0);
        case Phase::k_p_ski:
            return checkpointBox(216000.0, 116000.0, 2978.0 + 8000.0);
        case Phase::k_p_dash:
            return checkpointBox(156000.0, 180000.0, -2001.0 + 8000.0);
        case Phase::k_p_grind:
            return checkpointBox(53000.0, 220000.0, -5871.0 + 8000.0);
        case Phase::k_p_pipe:
            return checkpointBox(-59000.0, 201000.0, -12543.0 + 8000.0);
        case Phase::k_p_speed:
            return checkpointBox(-126000.0, 156000.0, -38755.0 + 8000.0, k_speed_gate_min_mm_s);
        case Phase::k_p_height:
            return checkpointBox(-180000.0, 68000.0, 4051.0 + 14000.0);
        case Phase::k_p_exit:
            return checkpointBox(-190000.0, 8000.0, 18581.0 + 8000.0);
        default:
            return std::nullopt;
    }
}

}  // namespace unbound::tutorial
