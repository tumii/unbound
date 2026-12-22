/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/flag_holder.hpp"

namespace unbound::render {

PlayerState const* flagHolderOf(FrameScene const& scene, std::uint64_t agent_id) {
    if (scene.ego_has_body && scene.ego.spawn.agent_id == agent_id) return &scene.ego;
    for (RenderAgent const& other : scene.agents) {
        if (other.state.spawn.agent_id == agent_id) return &other.state;
    }
    for (PlayerState const& withheld : scene.withheld_agents) {
        if (withheld.spawn.agent_id == agent_id) return &withheld;
    }
    return nullptr;
}

}  // namespace unbound::render
