/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

// Slice wars: duel's ladder with a moving front. Pure functions over map data plus WorldState --
// nothing here ticks or mutates anything; rules/match.hpp is the only caller that carries this
// across ticks, as ordinary between-tick state (MatchState::zone_owners), exactly like
// spawn placement (rules/spawn_select.hpp) never touches stepWorld.
//
// `map.zones` in map order ARE the slices: zones[0] sits at team 1's end, zones[n-1] at team 2's
// end. The contested slice is the "front" (a zone index); a live zone-owner vector closes every
// slice but the front (game/game_mode.hpp's k_zone_closed), so a linked spawn zone only serves
// its team while its slice is the front.

/// \brief How far in front of the defender's flag stand the protector turret is placed, mm --
///   outside the 1.5 m stand disc plus the turret's 0.5 m half extent, a metre to spare.
inline constexpr double k_slice_wars_turret_offset_mm = 3000.0;

/// \brief Why `map` cannot host slice wars, or std::nullopt when it can.
/// \detail Checked in order: (1) `map.zones.size()` is odd and >= 3; (1b) every zone is
///   `MapZoneKind::k_capture` (a course zone is for the tutorial only); (2) exactly one
///   `k_flag_stand` objective with team 1 and one with team 2; (3) team 1's stand lies inside
///   `zones[0]` and team 2's inside `zones[n-1]` (`pointInPlanShape`); (4) every zone has a linked
///   spawn zone (`SpawnZone::zone_index`) with `team_id == 1` and one with `team_id == 2`. The
///   first failure is reported; wording is not part of the contract. Zones are slices in map
///   order, zones[0] at team 1's end.
[[nodiscard]] std::optional<std::string> sliceWarsLayoutError(GameMap const& map);

/// \brief The middle slice, `(zone_count - 1) / 2`.
/// \pre `zone_count` odd and >= 3.
[[nodiscard]] constexpr std::uint8_t sliceWarsInitialFront(std::size_t zone_count) {
    return static_cast<std::uint8_t>((zone_count - 1) / 2);
}

/// \brief The front after a round: `winner_team == 1` moves it +1 (toward zones[n-1], team 2's
///   end), `winner_team == 2` moves it -1, any other value (a draw) leaves it; clamped to
///   `[0, zone_count - 1]`.
/// \pre `front < zone_count`.
[[nodiscard]] constexpr std::uint8_t sliceWarsFrontAfterRound(std::uint8_t front,
                                                              std::size_t zone_count,
                                                              std::uint8_t winner_team) {
    int const step = winner_team == 1 ? 1 : (winner_team == 2 ? -1 : 0);
    int const next = static_cast<int>(front) + step;
    int const max_index = static_cast<int>(zone_count) - 1;
    if (next < 0) return 0;
    if (next > max_index) return static_cast<std::uint8_t>(max_index);
    return static_cast<std::uint8_t>(next);
}

/// \brief The team defending at `front`: 1 when `front == 0`, 2 when `front == zone_count - 1`,
///   std::nullopt in between.
/// \pre `front < zone_count`.
[[nodiscard]] constexpr std::optional<std::uint8_t> sliceWarsDefendingTeam(std::uint8_t front,
                                                                           std::size_t zone_count) {
    if (front == 0) return std::uint8_t{1};
    if (zone_count > 0 && front == zone_count - 1) return std::uint8_t{2};
    return std::nullopt;
}

/// \brief The live zone owners for `front`: `zone_count` entries, every one `k_zone_closed`
///   except `owners[front] == 0` (open to both teams' own linked spawn zones).
/// \pre `front < zone_count`.
[[nodiscard]] std::vector<std::uint8_t> sliceWarsZoneOwners(std::size_t zone_count,
                                                            std::uint8_t front);

/// \brief The front encoded in an owners vector: the index of the first entry that is not
///   `k_zone_closed`, or std::nullopt when every entry is closed or the vector is empty.
[[nodiscard]] std::optional<std::uint8_t> sliceWarsFrontOf(
    std::span<std::uint8_t const> zone_owners);

/// \brief The agent that has just captured: the holder of a `k_carried` flag of `world.flags`
///   whose body is in `world.agents`, whose `team_id != flag.spawn.team_id`, and whose (x, y) lies
///   inside some `map.spawn_zones[s]` with `effectiveSpawnZoneTeam(map, zone_owners, s) ==
///   holder.spawn.team_id` (`pointInPlanShape`). First match in flag order, then spawn-zone order;
///   std::nullopt when nobody qualifies (no flags, flag not carried, holder bodiless, holder on
///   the flag's own team, or no open zone of the holder's team contains it).
/// \pre `zone_owners.empty() || zone_owners.size() == map.zones.size()`.
[[nodiscard]] std::optional<std::uint64_t> sliceWarsCapturer(
    GameMap const& map, std::span<std::uint8_t const> zone_owners, WorldState const& world);

/// \brief The defender's protector turret for a round at `front`: `k_protector_turret`,
///   `owner 0`, `team_id` = `sliceWarsDefendingTeam`, hitpoints/shield at the protector's
///   constants, `id 0` (the caller mints it), yaw 0; centre = the defender's stand moved
///   `k_slice_wars_turret_offset_mm` horizontally toward the anchor (`planShapeAnchorMm`) of the
///   first spawn zone linked to `zones[front]` with the ATTACKING team's `team_id`, z = stand z +
///   the turret's half height. All coordinates rounded to whole mm.
/// \pre `sliceWarsLayoutError(map) == std::nullopt`; `sliceWarsDefendingTeam(front,
///   map.zones.size())` has a value.
[[nodiscard]] DeployableState sliceWarsProtector(GameMap const& map, std::uint8_t front);

}  // namespace unbound
