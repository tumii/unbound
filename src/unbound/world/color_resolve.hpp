/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/world/color_scheme.hpp"
#include "unbound/common/color.hpp"

namespace unbound {

/// \brief The canonical player colour's share of a player's own colour in `k_canonical`.
inline constexpr int k_canonical_own_player_percent = 25;

/// \brief `viewer`'s relation to agent `agent_id` on `agent_team`.
/// \detail In order: `viewer.agent_id == agent_id` -> own (a set id matches only that id, 0
///   included; a nullopt `viewer.agent_id` never matches); viewer on a numbered team ->
///   own for `agent_team == viewer.team_id`, else enemy; viewer on team 0 -> enemy for
///   `agent_team == 0`, neutral for any other `agent_team`; any other viewer team (spectator
///   sentinel, out of range) -> neutral.
[[nodiscard]] ColorRelation colorRelation(ColorViewer viewer, std::uint64_t agent_id,
                                          std::uint8_t agent_team);

/// \brief `viewer`'s relation to team `team_id` itself (flags, zones, HUD): viewer on a numbered
///   team -> own for the same team, enemy for any other value; every other viewer -> neutral.
[[nodiscard]] ColorRelation teamRelation(ColorViewer viewer, std::uint8_t team_id);

/// \brief `who`'s three roles as `viewer` sees them under `settings`.
/// \detail C = `canonicalTeamColors(who.team_id)` (MERC's triple for team 0 and for every id that
///   is not a numbered team).
///   k_default: team C.team; player `who.player` else C.player; effect `who.effect` else C.effect.
///   k_canonical, every team id: team C.team; player `mixPercent(C.player, *who.player,
///   k_canonical_own_player_percent)` (C.player when `who.player` is nullopt); effect C.effect.
///   k_override: the k_canonical result, then each role `mixPercent(role, o.color, o.percent)`
///   with `o` from `settings.own` (relation own) or `settings.enemy` (relation enemy) per
///   `colorRelation(viewer, who.agent_id, who.team_id)`; relation neutral applies none.
///   The overrides in `settings` are ignored under k_default and k_canonical.
[[nodiscard]] ResolvedColors resolveAgentColors(ColorSettings const& settings, ColorViewer viewer,
                                                ColorIdentity const& who);

/// \brief Team `team_id`'s own roles (flag, zone, HUD, team marks) as `viewer` sees them.
/// \detail C as in resolveAgentColors (MERC's triple for every id that is not numbered).
///   k_default and k_canonical: C. k_override: C with each role mixed by the side
///   `teamRelation(viewer, team_id)` picks (neutral: C).
[[nodiscard]] ResolvedColors resolveTeamColors(ColorSettings const& settings, ColorViewer viewer,
                                               std::uint8_t team_id);

/// \brief A round's draw colour: `weapon_color` under k_default and k_canonical; under
///   k_override `mixPercent(weapon_color, o.color, o.percent)` with `o` the `projectile`
///   override of the side `colorRelation(viewer, owner_agent, owner_team)` picks (neutral:
///   `weapon_color`). Alpha is `weapon_color`'s.
[[nodiscard]] Color resolveProjectileColor(ColorSettings const& settings, ColorViewer viewer,
                                           std::uint64_t owner_agent, std::uint8_t owner_team,
                                           Color weapon_color);

}  // namespace unbound
