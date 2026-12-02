/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"

// The spawn screen's digit keys as pure rules: which funnel step the top-row digits 0-9 address,
// what each digit does there, and the digit each team and role button shows. The router and the
// panels both read these, so a key and its label never disagree. No ImGui, no SDL.
namespace unbound::ui {

/// \brief The funnel step the top-row digits address.
enum class FunnelKeyStep : std::uint8_t {
    k_team,     ///< SELECT TEAM is active: teams, Auto, Spectate
    k_role,     ///< the role step: roles
    k_loadout,  ///< everything else: loadouts (also when no panel takes digits)
};

/// \brief The step the digits address: k_role when `role_step`, else k_team when
///   `team_active`, else k_loadout. Pure.
/// \detail The shell passes FunnelPanels::team == PanelState::k_active and FunnelPanels::role_step
///   of the same funnelPanels result. role_step wins whatever team_active says.
[[nodiscard]] constexpr FunnelKeyStep funnelKeyStep(bool team_active, bool role_step) {
    if (role_step) return FunnelKeyStep::k_role;
    return team_active ? FunnelKeyStep::k_team : FunnelKeyStep::k_loadout;
}

/// \brief The digit of the Auto (auto-join) button on the team step: 0.
inline constexpr int k_auto_team_digit = 0;
/// \brief The digit of the Spectate/Forfeit button on the team step: 8 (above every team's digit).
inline constexpr int k_spectate_digit = 8;
/// \brief The digit of the AUTO/FLEX role button on the role step: 0.
inline constexpr int k_flex_role_digit = 0;
static_assert(k_spectate_digit > k_max_teams, "spectate must not share a digit with a team");

/// \brief The digit a team button shows and answers to: 1 for k_merc_team in a teamless mode
///   (team_count == 0), else `team` itself. Pure.
/// \pre team_count <= k_max_teams; team_count == 0 implies team == k_merc_team; team_count > 0
///   implies 1 <= team <= team_count. Other inputs are undefined.
[[nodiscard]] constexpr int teamDigit(std::uint8_t team, std::uint8_t team_count) {
    return team_count == 0 ? 1 : static_cast<int>(team);
}

/// \brief The digit a role button shows and answers to: k_capper 1, k_offense 2, k_defense 3,
///   k_on_flag 4, k_flex k_flex_role_digit (0). Distinct per role. Pure.
/// \pre role < k_player_role_count.
[[nodiscard]] constexpr int roleDigit(PlayerRole role) {
    switch (role) {
        case PlayerRole::k_capper:
            return 1;
        case PlayerRole::k_offense:
            return 2;
        case PlayerRole::k_defense:
            return 3;
        case PlayerRole::k_on_flag:
            return 4;
        case PlayerRole::k_flex:
            break;
    }
    return k_flex_role_digit;
}

/// \brief What a digit press asks for.
enum class FunnelDigitKind : std::uint8_t {
    k_none,       ///< the digit means nothing on this step
    k_team,       ///< pick FunnelDigitAction::team
    k_auto_team,  ///< ask the server to pick the team
    k_spectate,   ///< spectate (a duelist: forfeit)
    k_role,       ///< pick FunnelDigitAction::role
    k_loadout,    ///< choose saved loadout FunnelDigitAction::loadout
};

/// \brief One digit press's meaning. Fields the kind does not name keep their defaults
///   (team 0, role k_flex, loadout 0).
struct FunnelDigitAction {
    FunnelDigitKind kind = FunnelDigitKind::k_none;
    std::uint8_t team = 0;
    PlayerRole role = PlayerRole::k_flex;
    int loadout = 0;
};

/// \brief The meaning of top-row digit `digit` on `step` with `team_count` teams. Pure.
/// \pre 0 <= digit <= 9; team_count <= k_max_teams. Other inputs are undefined.
/// \detail
///   - k_team, team_count == 0: digit 1 -> k_team with team k_merc_team; k_spectate_digit ->
///     k_spectate; every other digit (0 included: a teamless mode has no Auto) -> k_none.
///   - k_team, team_count > 0: 1 <= digit <= team_count -> k_team with team == digit;
///     k_auto_team_digit -> k_auto_team; k_spectate_digit -> k_spectate; every other digit ->
///     k_none.
///   - k_role: the digit roleDigit(r) of some role r -> k_role with role r; 5-9 -> k_none.
///   - k_loadout: 1-9 -> k_loadout with loadout == digit; 0 -> k_none.
///   So for every team t valid under teamDigit's precondition, funnelDigitAction(k_team,
///   team_count, teamDigit(t, team_count)) is {k_team, t}, and for every role r,
///   funnelDigitAction(k_role, n, roleDigit(r)) is {k_role, r} for any valid n.
[[nodiscard]] constexpr FunnelDigitAction funnelDigitAction(FunnelKeyStep step,
                                                            std::uint8_t team_count, int digit) {
    FunnelDigitAction action;
    switch (step) {
        case FunnelKeyStep::k_team:
            if (digit == k_spectate_digit) {
                action.kind = FunnelDigitKind::k_spectate;
            } else if (team_count == 0) {
                if (digit == teamDigit(k_merc_team, 0)) {
                    action.kind = FunnelDigitKind::k_team;
                    action.team = k_merc_team;
                }
            } else if (digit == k_auto_team_digit) {
                action.kind = FunnelDigitKind::k_auto_team;
            } else if (digit >= 1 && digit <= team_count) {
                action.kind = FunnelDigitKind::k_team;
                action.team = static_cast<std::uint8_t>(digit);
            }
            break;
        case FunnelKeyStep::k_role:
            for (std::size_t index = 0; index < k_player_role_count; ++index) {
                auto const role = static_cast<PlayerRole>(index);
                if (roleDigit(role) == digit) {
                    action.kind = FunnelDigitKind::k_role;
                    action.role = role;
                }
            }
            break;
        case FunnelKeyStep::k_loadout:
            if (digit >= 1 && digit <= 9) {
                action.kind = FunnelDigitKind::k_loadout;
                action.loadout = digit;
            }
            break;
    }
    return action;
}

}  // namespace unbound::ui
