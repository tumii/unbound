#include "src/unbound/preview/trajectory.hpp"

#include <cstddef>
#include <cstdint>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {
namespace {

/// \brief The capsule centre of `state`: its feet plus `suit::describe(suit).height / 2` up.
Vec3<Length> capsuleCenter(PlayerState const& state) {
    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    Length const half_height = suit::describe(state.suit_type).height * 0.5;
    return feet + Vec3<Length>{0.0 * mm, 0.0 * mm, half_height};
}

}  // namespace

TrajectoryPreview predictTrajectory(PlayerState const& start, PlayerControls const& held,
                                    TickPoint start_tick, GameMap const& map,
                                    MovementConstraint const& constraint,
                                    std::span<StructurePrimitive const> solids, int ticks,
                                    int sample_every) {
    TrajectoryPreview preview{.centers = {}, .radius = suitCapsule(start.suit_type).radius_mm};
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

PlayerControls inferHeldControls(PlayerState const& state) {
    PlayerControls controls;
    controls.jet_held = state.body.jetting;
    controls.ski_held = state.body.skiing;
    controls.attach_held = state.body.structure_supported || state.body.wall_supported;
    controls.view_yaw = state.look.view_yaw;
    controls.view_pitch = state.look.view_pitch;
    return controls;
}

}  // namespace unbound
