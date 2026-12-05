/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/welcome.hpp"

#include <algorithm>
#include <cstddef>

namespace unbound {

WorldState mergeWelcomeWorld(WorldState welcome, WorldState const& previous) {
    auto const welcome_agents = static_cast<std::ptrdiff_t>(welcome.agents.size());
    for (PlayerState const& agent : previous.agents) {
        auto const begin = welcome.agents.begin();
        if (std::none_of(begin, begin + welcome_agents, [&](PlayerState const& own) {
                return own.spawn.agent_id == agent.spawn.agent_id;
            })) {
            welcome.agents.push_back(agent);
        }
    }
    welcome.deployables = previous.deployables;
    welcome.rubber_patches = previous.rubber_patches;
    welcome.projectiles.clear();
    welcome.explosions.clear();
    return welcome;
}

}  // namespace unbound
