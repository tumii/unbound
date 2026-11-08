#include "src/unbound/session/session_agent.hpp"

#include <algorithm>

#include "unbound/common/color.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/round_roster.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

namespace {

/// \brief An opaque identity colour from 0-255 int channels (each cast to a byte).
Color identityColor(int red, int green, int blue) {
    return Color{static_cast<std::uint8_t>(red), static_cast<std::uint8_t>(green),
                 static_cast<std::uint8_t>(blue), 255};
}

}  // namespace

bool worldHasAgent(WorldState const& world, std::uint64_t agent_id) {
    return std::any_of(world.agents.begin(), world.agents.end(),
                       [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
}

ui::DuelSpawnState duelSpawnState(MatchStateData const& state, std::uint8_t local_team,
                                  bool has_body, bool has_confirmed_spawn) {
    return ui::DuelSpawnState{rulesFor(state.mode).life == LifeKind::k_round_based,
                              local_team,
                              has_body,
                              state.phase,
                              state.round_index,
                              has_confirmed_spawn,
                              shootoutRoundRunning(state.mode, state.phase)};
}

AgentIdentity toAgentIdentity(PlayerIdentity const& identity, std::uint64_t agent_id) {
    return AgentIdentity{agent_id, identity.name,
                         identityColor(identity.color_r, identity.color_g, identity.color_b),
                         identityColor(identity.effect_r, identity.effect_g, identity.effect_b),
                         identity.uid};
}

}  // namespace unbound
