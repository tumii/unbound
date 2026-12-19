/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// ISSUE 26-12-19-09 ego_context: undeclared direct deps; keymap doc nits
#include "src/unbound/shell/ego_context.hpp"

namespace unbound::app {

EgoContext egoContextFrom(SessionView const& view, std::optional<Vec3d> nearest_face_normal) {
    LocalPlayerView const& local = view.local;
    if (!local.has_body) return EgoContext{};
    EgoContext ego;
    ego.has_body = true;
    ego.grounded = local.state.live.body.grounded;
    ego.attached = local.state.live.body.ski_locked;
    ego.jetting = local.state.live.body.jetting;
    ego.weapons = local.state.spawn.loadout.weapons;
    ego.current_slot = local.state.live.slots.current;
    ego.arm_item = local.state.live.arm.item;
    ego.melee_deployed = local.state.live.melee.deployed;
    ego.suit_type = local.state.spawn.suit_type;
    ego.facing_face_normal = nearest_face_normal;
    auto const& velocity = local.state.live.body.velocity;
    ego.velocity_mm_s = {static_cast<double>(velocity.x.numerical_value_in(mm / s)),
                         static_cast<double>(velocity.y.numerical_value_in(mm / s)),
                         static_cast<double>(velocity.z.numerical_value_in(mm / s))};
    auto const& normal = local.state.live.body.ski_normal;
    ego.ski_normal = {normal.x, normal.y, normal.z};
    ego.jump_cooldown_remaining = local.state.live.body.jump_cooldown_remaining;
    return ego;
}

}  // namespace unbound::app
