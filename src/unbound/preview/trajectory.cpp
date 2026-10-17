#include "src/unbound/preview/trajectory.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {
namespace {

/// \brief The capsule centre of `state`: its feet plus `suit::describe(suit).height / 2` up.
Vec3<Length> capsuleCenter(PlayerState const& state) {
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    Length const half_height = suit::describe(state.spawn.suit_type).height * 0.5;
    return feet + Vec3<Length>{0.0 * mm, 0.0 * mm, half_height};
}

}  // namespace

TrajectoryPreview predictTrajectory(PlayerState const& start, PlayerControls const& held,
                                    TickPoint start_tick, GameMap const& map,
                                    MovementConstraint const& constraint,
                                    std::span<StructurePrimitive const> solids, int ticks,
                                    int sample_every) {
    TrajectoryPreview preview{.centers = {},
                              .radius = suitCapsule(start.spawn.suit_type).radius_mm};
    preview.centers.reserve(static_cast<std::size_t>((ticks + sample_every - 1) / sample_every) +
                            1);
    preview.centers.push_back(capsuleCenter(start));
    PlayerState state = start;
    for (int k = 1; k <= ticks; ++k) {
        TickPoint const now = start_tick + static_cast<std::int64_t>(k) * k_physics_tick_ns * ns;
        PlayerControls controls = held;
        controls.tick = now;
        state =
            step(state, PlayerInputState{controls, PlayerIntents{}}, now, map, constraint, solids)
                .state;
        if (k % sample_every == 0 || k == ticks) preview.centers.push_back(capsuleCenter(state));
    }
    return preview;
}

PlayerControls inferHeldControls(PlayerState const& state, MovementConstraint const& constraint) {
    PlayerControls controls;
    controls.jet_held = state.live.body.jetting;
    controls.ski_held = state.live.body.skiing;
    controls.attach_held = state.live.body.ski_locked;
    controls.view_yaw = state.live.look.view_yaw;
    controls.view_pitch = state.live.look.view_pitch;
    double const vx = static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s));
    double const speed = std::hypot(vx, vy);
    if (!state.live.body.grounded || state.live.body.skiing || speed < k_infer_run_min_speed_mm_s) {
        return controls;
    }
    if (constraint.clamped()) {
        Vec3d const& dir = constraint.slice().direction;
        double const along = vx * dir.x + vy * dir.y;
        controls.move_right = along > 0.0;
        controls.move_left = along < 0.0;
        return controls;
    }
    double const heading = yawFromQuantum(state.live.look.view_yaw);
    double const forward = vx * std::cos(heading) + vy * std::sin(heading);
    double const right = vx * std::sin(heading) - vy * std::cos(heading);
    double const edge = k_infer_sector_half_width * speed;
    controls.move_forward = forward > edge;
    controls.move_back = forward < -edge;
    controls.move_right = right > edge;
    controls.move_left = right < -edge;
    return controls;
}

}  // namespace unbound
