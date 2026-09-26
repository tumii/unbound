#include "src/unbound/app/ego_context.hpp"

namespace unbound::app {

EgoContext egoContextFrom(SessionView const& view, std::optional<Vec3d> nearest_face_normal) {
    LocalPlayerView const& local = view.local;
    if (!local.has_body) return EgoContext{};
    EgoContext ego;
    ego.has_body = true;
    ego.grounded = local.state.body.grounded;
    ego.attached = local.state.body.structure_supported || local.state.body.wall_supported;
    ego.jetting = local.state.body.jetting;
    ego.weapons = local.state.loadout.weapons;
    ego.current_slot = local.state.slots.current;
    ego.arm_item = local.state.arm.item;
    ego.suit_type = local.state.suit_type;
    ego.facing_face_normal = nearest_face_normal;
    return ego;
}

}  // namespace unbound::app
