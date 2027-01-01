/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/flag.hpp"

// The spectator HUD's player-list rows and the weapon text badge, pure.
namespace unbound::ui {

using render::SpectatorRow;
using render::SpectatorStatus;

/// \brief The spectator player-list rows, one per player, grouped by team.
/// \detail The candidates are every `stats` row with `present == true` plus every agent of
///   `agents` whose id has no `stats` row at all (union by agent id). An agent whose `stats` row
///   is not present is not listed, and neither is a non-present stats row without an agent.
///   Candidates whose resolved team is `k_spectator_team` are dropped. The result is sorted by
///   `team` ascending, then `agent_id` ascending.
///   Per row:
///   - `team`: the stats row's `team_id`, else the agent's `team_id`.
///   - `suit`: the agent's `suit_type`; for a row without an agent, the `suit` of the row with the
///     same `agent_id` in `previous`, else `k_light`.
///   - with an agent (living): `health` = `vitals.armor / suit::describe(suit).armor`, `shield` =
///     `vitals.shield / k_shield_max_hitpoints` (unbound/game/shield.hpp), `energy` =
///     `vitals.energy / suit::describe(suit).energy`, each clamped to [0, 1] (0 when a maximum is
///     not positive); `weapon` = `currentWeapon(agent)`; `speed_mm_s` = the magnitude of the full
///     3D body velocity in mm/s; `status` = `k_flag` with `flag_team` = `flagTeam` of that flag
///     when some entry of `flags` has `phase == FlagPhase::k_carried` and `holder == agent_id` (the
///     first such flag in `flags` order), else `k_none`.
///   - without an agent (a present stats row whose body is gone): `status` = `k_dead`, the three
///     fractions 0, `weapon` = `k_none`, `speed_mm_s` = 0.
///   - `name`: the `roster` entry's name for the id, else the stats row's `name` when non-empty,
///     else `botDisplayName(suit)` (unbound/game/bot_name.hpp) of the resolved `suit`.
///   - `weapon_badge`: `weaponBadge(weapon)` ("" for a dead row).
///   - `followed`: `followed.has_value() && *followed == agent_id`.
///   Pure.
/// \todo ISSUE 26-09-30-06 Spectator HUD lists, config menu errors and hit-test size
[[nodiscard]] std::vector<SpectatorRow> buildSpectatorRows(
    std::vector<PlayerState> const& agents, std::vector<AgentIdentity> const& roster,
    std::vector<PlayerScore> const& stats, std::vector<FlagState> const& flags,
    std::optional<std::uint64_t> followed, std::vector<SpectatorRow> const& previous);

/// \brief The weapon's text badge: the first three characters of `weapon::describe(w).family` in
///   upper case (all of them when the family is shorter), then a space and "S", "M" or "L" when
///   the weapon has a size class; "" for `k_none`.
/// \detail A weapon has a size class when its `weapon::describe(w).name` is its family followed by
///   "_s", "_m" or "_l" (e.g. `disc_launcher_m` -> "DIS M", `pistol` -> "PIS"). The result is at
///   most `render::k_weapon_badge_cells` (5) characters. Pure.
[[nodiscard]] std::string weaponBadge(weapon::WeaponType w);

}  // namespace unbound::ui
