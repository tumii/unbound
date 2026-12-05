/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
    ego.skiing = local.state.live.body.skiing;
    ego.weapons = local.state.spawn.loadout.weapons;
    ego.current_slot = local.state.live.slots.current;
    ego.arm_item = local.state.live.arm.item;
    ego.melee_deployed = local.state.live.melee.deployed;
    ego.suit_type = local.state.spawn.suit_type;
    ego.facing_face_normal = nearest_face_normal;
    return ego;
}

}  // namespace unbound::app
