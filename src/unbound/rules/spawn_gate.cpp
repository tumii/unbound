/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spawn_gate.hpp"

#include <algorithm>

#include "src/unbound/rules/match.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/suit_cap.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

namespace {

/// \brief k_no_lives for `agent_id` on `team_id` (spawnRefusal's first rule), else nullopt.
std::optional<SpawnRefusal> noLivesRefusal(MatchState const& match, WorldState const& world,
                                           std::optional<std::uint64_t> agent_id,
                                           std::uint8_t team_id) {
    if (match.rules.scoring != ScoringKind::k_lives) return std::nullopt;
    if (match.phase != MatchPhase::k_live) return std::nullopt;
    if (team_id == 0 || team_id > match.rules.team_count || team_id >= match.team_scores.size()) {
        return std::nullopt;
    }
    if (match.team_scores[team_id] != 0) return std::nullopt;
    bool const has_body =
        agent_id.has_value() && std::ranges::any_of(world.agents, [&](PlayerState const& a) {
            return a.spawn.agent_id == *agent_id;
        });
    if (has_body) return std::nullopt;
    return SpawnRefusal{.kind = SpawnRefusalKind::k_no_lives, .team_id = team_id};
}

/// \brief k_suit_full for `agent_id` asking `suit` on `team_id` (spawnRefusal's second rule),
///   else nullopt.
std::optional<SpawnRefusal> suitFullRefusal(MatchState const& match, WorldState const& world,
                                            std::optional<std::uint64_t> agent_id,
                                            std::uint8_t team_id, suit::SuitType suit) {
    std::uint8_t const thirds = match.rules.suit_cap_thirds[static_cast<std::size_t>(suit)];
    if (thirds >= k_suit_cap_unlimited) return std::nullopt;
    bool const played = match.rules.team_count == 0
                            ? team_id == 0
                            : team_id >= 1 && team_id <= match.rules.team_count;
    if (!played) return std::nullopt;
    auto const is_requester = [&](PlayerState const& a) {
        return agent_id.has_value() && a.spawn.agent_id == *agent_id;
    };
    bool const body_on_team = std::ranges::any_of(world.agents, [&](PlayerState const& a) {
        return is_requester(a) && a.spawn.team_id == team_id;
    });
    bool const has_body = std::ranges::any_of(world.agents, is_requester);
    bool const queued_on_team = agent_id.has_value() && !has_body &&
                                std::ranges::find(match.queue, *agent_id) != match.queue.end() &&
                                teamOf(match, *agent_id) == team_id;
    std::size_t const n =
        teamPopulation(match, world, team_id) + ((body_on_team || queued_on_team) ? 0 : 1);
    auto const others =
        static_cast<std::size_t>(std::ranges::count_if(world.agents, [&](PlayerState const& a) {
            return a.spawn.team_id == team_id && a.spawn.suit_type == suit && !is_requester(a);
        }));
    if (suitCapAllows(thirds, n, others)) return std::nullopt;
    return SpawnRefusal{.kind = SpawnRefusalKind::k_suit_full,
                        .team_id = team_id,
                        .suit = suit,
                        .cap = suitCap(thirds, n)};
}

}  // namespace

std::optional<SpawnRefusal> spawnRefusal(MatchState const& match, WorldState const& world,
                                         std::optional<std::uint64_t> agent_id,
                                         std::uint8_t team_id, suit::SuitType suit) {
    if (auto refusal = noLivesRefusal(match, world, agent_id, team_id)) return refusal;
    return suitFullRefusal(match, world, agent_id, team_id, suit);
}

std::string spawnRefusalLine(SpawnRefusal const& refusal, bool show_cap) {
    switch (refusal.kind) {
        case SpawnRefusalKind::k_no_lives:
            return "no lives left for " + teamDisplayName(refusal.team_id);
        case SpawnRefusalKind::k_suit_full: {
            std::string const line = std::string(suit::displayName(refusal.suit)) + " is full on " +
                                     teamDisplayName(refusal.team_id);
            std::string const cap = std::to_string(refusal.cap);
            return show_cap ? line + " (" + cap + " of " + cap + ")" : line;
        }
    }
    return {};
}

}  // namespace unbound
