#include "src/unbound/app/ego_context.hpp"

namespace unbound::app {

EgoContext egoContextFrom(LocalPlayerView const& view, std::optional<Vec3d> nearest_face_normal) {
    if (!view.has_body) return EgoContext{};
    EgoContext ego;
    ego.has_body = true;
    ego.grounded = view.state.grounded;
    ego.attached = view.state.structure_supported || view.state.wall_supported;
    ego.jetting = view.state.jetting;
    ego.weapons = view.state.weapons;
    ego.current_slot = view.state.current_slot;
    ego.arm_item = view.state.arm_item;
    ego.suit_type = view.state.suit_type;
    ego.facing_face_normal = nearest_face_normal;
    return ego;
}

}  // namespace unbound::app
