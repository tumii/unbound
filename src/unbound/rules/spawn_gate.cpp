#include "src/unbound/rules/spawn_gate.hpp"

#include <algorithm>

#include "src/unbound/world/team_palette.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

std::optional<SpawnRefusal> spawnRefusal(MatchState const& match, WorldState const& world,
                                         std::uint64_t agent_id, std::uint8_t team_id) {
    if (match.rules.scoring != ScoringKind::k_lives) return std::nullopt;
    if (match.phase != MatchPhase::k_live) return std::nullopt;
    if (team_id == 0 || team_id > match.rules.team_count || team_id >= match.team_scores.size()) {
        return std::nullopt;
    }
    if (match.team_scores[team_id] != 0) return std::nullopt;
    bool const has_body = std::ranges::any_of(
        world.agents, [&](PlayerState const& a) { return a.spawn.agent_id == agent_id; });
    if (has_body) return std::nullopt;
    return SpawnRefusal{SpawnRefusalKind::k_no_lives, team_id};
}

std::string spawnRefusalLine(SpawnRefusal const& refusal) {
    switch (refusal.kind) {
        case SpawnRefusalKind::k_no_lives:
            return "no lives left for " + teamDisplayName(refusal.team_id);
    }
    return {};
}

}  // namespace unbound
