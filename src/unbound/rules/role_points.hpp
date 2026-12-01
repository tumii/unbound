/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/rules/speed_class.hpp"
#include "unbound/game/player_role.hpp"

// The CTF role points table: which role owns which action, what it is worth, and the share another
// role earns of it.
namespace unbound {

/// \brief An action that earns role points, each owned by one role.
enum class RoleAction : std::uint8_t {
    k_stand_grab,              ///< CAPPER, per grab, times grabSpeedMultiplier
    k_capture_assist,          ///< CAPPER, per capture assist (on top of the base points)
    k_kill_near_enemy_flag,    ///< OFFENSE
    k_damage_near_enemy_flag,  ///< OFFENSE, per hitpoint
    k_kill_around_own_grab,    ///< OFFENSE
    k_kill_enemy_defense,      ///< OFFENSE
    k_kill_around_enemy_grab,  ///< DEFENSE
    k_kill_enemy_capper,       ///< DEFENSE
    k_assist_enemy_capper,     ///< DEFENSE
    k_kill_enemy_offense,      ///< DEFENSE
    k_kill_near_own_flag,      ///< ON FLAG
    k_damage_near_own_flag,    ///< ON FLAG, per hitpoint
    k_count
};

/// \brief One RoleAction's owner and its points per unit in thousandths of a point.
struct RoleActionRow {
    PlayerRole owner = PlayerRole::k_flex;
    std::int64_t milli_per_unit = 0;
};

/// \brief The role table by RoleAction (the developer's numbers): capper 300000, 100000;
///   offense 20000, 10, 50000, 10000; defense 50000, 100000, 50000, 10000; on flag 20000, 10.
inline constexpr std::array<RoleActionRow, static_cast<std::size_t>(RoleAction::k_count)>
    k_role_actions{{
        {PlayerRole::k_capper, 300'000},
        {PlayerRole::k_capper, 100'000},
        {PlayerRole::k_offense, 20'000},
        {PlayerRole::k_offense, 10},
        {PlayerRole::k_offense, 50'000},
        {PlayerRole::k_offense, 10'000},
        {PlayerRole::k_defense, 50'000},
        {PlayerRole::k_defense, 100'000},
        {PlayerRole::k_defense, 50'000},
        {PlayerRole::k_defense, 10'000},
        {PlayerRole::k_on_flag, 20'000},
        {PlayerRole::k_on_flag, 10},
    }};

/// \brief An action every role earns in full, FLEX included.
enum class BaseAction : std::uint8_t {
    k_capture_assist,
    k_carrier_kill,
    k_carrier_assist,
    k_spot_capper,
    k_spot_other,
    k_count
};

/// \brief The base table by BaseAction, thousandths of a point: 100000, 100000, 50000, 10000,
///   1000.
inline constexpr std::array<std::int64_t, static_cast<std::size_t>(BaseAction::k_count)>
    k_base_actions{100'000, 100'000, 50'000, 10'000, 1'000};

/// \brief The percent of an `owner` row that a `holder` earns: 100 when holder == owner; 60 for
///   the pairs (k_capper, k_offense) and (k_defense, k_on_flag) in either order; 30 when holder
///   is k_flex and owner is not; 0 otherwise. Pure.
/// \pre both < k_player_role_count.
[[nodiscard]] constexpr std::int64_t roleSharePercent(PlayerRole holder, PlayerRole owner) {
    if (holder == owner) return 100;
    if (holder == PlayerRole::k_flex) return 30;
    auto const is_pair = [holder, owner](PlayerRole a, PlayerRole b) {
        return (holder == a && owner == b) || (holder == b && owner == a);
    };
    if (is_pair(PlayerRole::k_capper, PlayerRole::k_offense)) return 60;
    if (is_pair(PlayerRole::k_defense, PlayerRole::k_on_flag)) return 60;
    return 0;
}

/// \brief The stand-grab multiplier: 1 for k_still and k_slow, 2 for k_fast, 3 for
///   k_very_fast, 4 for k_ludicrous. Pure.
[[nodiscard]] constexpr std::int64_t grabSpeedMultiplier(SpeedClass speed) {
    switch (speed) {
        case SpeedClass::k_fast:
            return 2;
        case SpeedClass::k_very_fast:
            return 3;
        case SpeedClass::k_ludicrous:
            return 4;
        case SpeedClass::k_still:
        case SpeedClass::k_slow:
            return 1;
    }
    return 1;
}

/// \brief The thousandths of a point `units` of `action` earn a `holder`:
///   k_role_actions[action].milli_per_unit * units * roleSharePercent(holder, that row's owner)
///   / 100, exact for every row. Pure.
/// \pre action < k_count; units >= 0.
[[nodiscard]] constexpr std::int64_t rolePointsMilli(RoleAction action, std::int64_t units,
                                                     PlayerRole holder) {
    RoleActionRow const& row = k_role_actions[static_cast<std::size_t>(action)];
    return row.milli_per_unit * units * roleSharePercent(holder, row.owner) / 100;
}

}  // namespace unbound
