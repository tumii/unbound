/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief Why the server refuses to give an agent a body now.
enum class SpawnRefusalKind : std::uint8_t { k_no_lives, k_suit_full };

/// \brief One refusal: its kind, the team it was asked for and, for k_suit_full, the suit and
///   the team's cap for it.
struct SpawnRefusal {
    SpawnRefusalKind kind = SpawnRefusalKind::k_no_lives;
    std::uint8_t team_id = 0;
    suit::SuitType suit = suit::SuitType::k_light;  ///< k_suit_full only
    std::size_t cap = 0;                            ///< k_suit_full only: suitCap for the team
    [[nodiscard]] bool operator==(SpawnRefusal const&) const = default;
};

/// \brief Whether the requester may not get a body of `suit` on `team_id` now.
/// \pre `suit` is a valid SuitType (not k_count).
/// \detail `agent_id` empty = a requester the server has not minted an id for yet. In order:
///   - k_no_lives (team_id = `team_id`) when all hold: match.rules.scoring ==
///     ScoringKind::k_lives, match.phase == MatchPhase::k_live, team_id in [1,
///     match.rules.team_count], match.team_scores[team_id] == 0, and the requester has no body
///     in `world`: `agent_id` empty (a first spawn, which has no body by definition) or set
///     without a body. A living agent's re-spawn in place is never refused for lives.
///   - k_suit_full (team_id, suit, cap = suitCap(thirds, n)), only for a team the mode plays
///     (team_id in [1, match.rules.team_count], or team_id == 0 while team_count == 0; never
///     k_spectator_team, never team 0 in a team mode), when `!suitCapAllows(thirds, n, others)`
///     with thirds = match.rules.suit_cap_thirds[suit], n = teamPopulation(match, world, team_id) +
///     1 unless the requester has a body on `team_id` or is a ladder entrant (in match.queue)
///     recorded on `team_id` without a body, and others = bodies in `world` with spawn.team_id ==
///     team_id and spawn.suit_type == suit, the requester's own body excluded. thirds 3 never
///     refuses.
///   Otherwise nullopt. Pure.
[[nodiscard]] std::optional<SpawnRefusal> spawnRefusal(MatchState const& match,
                                                       WorldState const& world,
                                                       std::optional<std::uint64_t> agent_id,
                                                       std::uint8_t team_id, suit::SuitType suit);

/// \brief The private line for a refusal: k_no_lives -> "no lives left for <TEAM>" with <TEAM>
///   = k_team_names[team_id] (world/team_palette.hpp; teamDisplayName past k_max_teams);
///   k_suit_full -> "<Suit> is full on <TEAM> (<cap> of <cap>)" with <Suit> =
///   suit::displayName(suit), e.g. "Heavy is full on CORE (2 of 2)"; without `show_cap` the
///   parenthesis and the space before it are left out, since the cap tells the team's living
///   count. Pure.
[[nodiscard]] std::string spawnRefusalLine(SpawnRefusal const& refusal, bool show_cap = true);

/// \brief The server line a player gets when a spawn request or a death respawn is refused
///   because it is out of the current round.
inline constexpr std::string_view k_respawn_round_line = "you are out until the next round";

}  // namespace unbound
