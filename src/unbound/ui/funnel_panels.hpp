/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "src/unbound/ui/scoreboard_layout.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/suit_cap.hpp"

// The spawn screen's three-panel funnel as pure rules: which panel is active, what is dimmed,
// when the screen closes, what a loadout row reads and where each panel sits. Data and rules only,
// no drawing, so the behaviour is unit-tested without a window.
namespace unbound::ui {

/// \brief How one of the spawn screen's three panels draws and whether it takes clicks.
enum class PanelState : std::uint8_t {
    k_active,  ///< expanded, full brightness, its buttons take clicks
    k_locked,  ///< its title only, k_locked_panel_alpha, takes no clicks (not reachable yet)
    k_done,    ///< its title only, k_done_panel_alpha, a click reopens it (SELECT TEAM only)
};

inline constexpr float k_active_panel_alpha = 1.0F;
inline constexpr float k_locked_panel_alpha = 0.2F;
inline constexpr float k_done_panel_alpha = 0.6F;
/// \brief The veil alpha over an inactive map (FrameScene::spawn_zone_veil): low enough that the
///   lit overview keeps its relief and landmarks readable through it, so the map reads dimmed,
///   not hidden.
inline constexpr float k_map_inactive_veil_alpha = 0.3F;

/// \brief The titles a collapsed panel shows.
inline constexpr char const* k_team_panel_title = "SELECT TEAM";
inline constexpr char const* k_loadout_panel_title = "SELECT LOADOUT";
inline constexpr char const* k_spawn_panel_title = "SELECT SPAWN";

/// \brief The alpha `state` draws at: k_active_panel_alpha, k_locked_panel_alpha or
///   k_done_panel_alpha. Pure.
[[nodiscard]] constexpr float panelAlpha(PanelState state) {
    switch (state) {
        case PanelState::k_active:
            return k_active_panel_alpha;
        case PanelState::k_locked:
            return k_locked_panel_alpha;
        case PanelState::k_done:
            return k_done_panel_alpha;
    }
    return k_locked_panel_alpha;
}

/// \brief What the panel model is decided from.
struct FunnelPanelInputs {
    JoinFunnel funnel;             ///< the shell's join funnel
    bool team_panel_open = false;  ///< the player reopened SELECT TEAM
    bool team_choice = true;       ///< false in a tutorial session: the team is the director's
};

/// \brief The three panels, the map and the scoreboard overlay for one frame.
struct FunnelPanels {
    PanelState team = PanelState::k_active;
    PanelState loadout = PanelState::k_locked;
    PanelState spawn = PanelState::k_locked;
    bool map_active = false;             ///< map presses pick spawns; no inactive veil
    bool scoreboard_over_lower = false;  ///< the compact scoreboard covers loadout and spawn
    bool role_step = false;  ///< the active team panel shows the role buttons, not the team ones
};

/// \brief The panel states of the spawn screen.
/// \detail "Team owed" is: team_choice and (no team picked, or watching, or auto_pending, or
///   team_panel_open). Team owed -> team k_active, loadout and spawn k_locked, map inactive,
///   scoreboard_over_lower true, role_step false. Otherwise "role owed" is: team_choice,
///   funnel.roles, a team picked and no funnel.role -> team k_active, role_step true, loadout and
///   spawn k_locked, map inactive, scoreboard_over_lower true. Otherwise team is k_done when
///   team_choice, k_locked when not; loadout is k_active iff a team is picked and not watching,
///   else k_locked; spawn is k_active iff loadout is k_active and funnel.loadout_confirmed, else
///   k_locked; map_active == (spawn == k_active); scoreboard_over_lower false. has_body does not
///   change the result. Pure.
[[nodiscard]] constexpr FunnelPanels funnelPanels(FunnelPanelInputs const& in) {
    JoinFunnel const& funnel = in.funnel;
    bool const team_owed = in.team_choice && (!funnel.team.has_value() || funnel.watching ||
                                              funnel.auto_pending || in.team_panel_open);
    FunnelPanels panels;
    if (team_owed) {
        panels.team = PanelState::k_active;
        panels.scoreboard_over_lower = true;
        return panels;
    }
    if (in.team_choice && funnel.roles && funnel.team.has_value() && !funnel.role.has_value()) {
        panels.team = PanelState::k_active;
        panels.role_step = true;
        panels.scoreboard_over_lower = true;
        return panels;
    }
    panels.team = in.team_choice ? PanelState::k_done : PanelState::k_locked;
    bool const loadout_active = funnel.team.has_value() && !funnel.watching;
    panels.loadout = loadout_active ? PanelState::k_active : PanelState::k_locked;
    bool const spawn_active = loadout_active && funnel.loadout_confirmed;
    panels.spawn = spawn_active ? PanelState::k_active : PanelState::k_locked;
    panels.map_active = spawn_active;
    return panels;
}

/// \brief The panels a refused M/Escape can nag about.
enum class FunnelPanelId : std::uint8_t { k_team, k_loadout, k_spawn };

/// \brief The panel a refused M/Escape nags about (its frame blinks): k_team when panels.team is
///   k_active; else k_loadout when !funnel.loadout_confirmed; else k_spawn. Pure.
[[nodiscard]] constexpr FunnelPanelId owedPanel(FunnelPanels const& panels,
                                                JoinFunnel const& funnel) {
    if (panels.team == PanelState::k_active) return FunnelPanelId::k_team;
    if (!funnel.loadout_confirmed) return FunnelPanelId::k_loadout;
    return FunnelPanelId::k_spawn;
}

/// \brief Whether opening the spawn screen now makes it a "reopen with a spot", the only screen
///   the auto-close setting governs: canRequestSpawn(funnel) and !funnel.watching and has_spot.
///   Pure.
[[nodiscard]] constexpr bool reopenWithSpot(JoinFunnel const& funnel, bool has_spot) {
    return canRequestSpawn(funnel) && !funnel.watching && has_spot;
}

/// \brief A selection on the spawn screen.
enum class FunnelPick : std::uint8_t { k_loadout, k_spawn };

/// \brief Whether `pick` closes the spawn screen.
/// \detail In a tutorial session (`tutorial`) or on a screen that is not a reopen with a spot:
///   true for k_spawn, false for k_loadout. On a reopen with a spot outside a tutorial:
///   `auto_close` for both. Pure.
[[nodiscard]] constexpr bool spawnScreenClosesOnPick(FunnelPick pick, bool reopen_with_spot,
                                                     bool auto_close, bool tutorial) {
    if (tutorial || !reopen_with_spot) return pick == FunnelPick::k_spawn;
    return auto_close;
}

/// \brief The team size the suit cap is measured against for the local player on `team`:
///   match.team_population[team], plus 1 unless the local player is already counted in it.
/// \pre team <= k_max_teams; `local_body_team` as suitAllowedForTeam's.
/// \detail "Counted" is exactly suitAllowedForTeam's rule: the local body is on `team`
///   (local_body_team == team), or there is no local body, match.local_agent_id is in match.queue
///   and match.local_team == team. Pure.
[[nodiscard]] inline std::size_t suitCapTeamSize(MatchViewState const& match,
                                                 std::optional<std::uint8_t> local_body_team,
                                                 std::uint8_t team) {
    bool const counted =
        local_body_team.has_value()
            ? *local_body_team == team
            : match.local_team == team &&
                  std::ranges::find(match.queue, match.local_agent_id) != match.queue.end();
    return match.team_population[team] + (counted ? 0 : 1);
}

/// \brief A loadout row's suit readout: how many of the team wear the suit and its cap.
struct SuitCount {
    std::size_t in_suit = 0;
    std::optional<std::size_t> cap;  ///< nullopt: unlimited
};

/// \brief The readout for `suit` on `team`.
/// \pre `suit` is a valid SuitType; `team` may be any value, an unplayable team (not
///   teamPlayable(team, match.team_count), e.g. k_spectator_team) has an unlimited cap.
/// \detail in_suit = others_in_suit + 1 when local_body_suit is set, local_body_team == team and
///   *local_body_suit == suit, else others_in_suit. cap is nullopt when the suit's
///   match.suit_cap_thirds entry is >= k_suit_cap_unlimited or !teamPlayable(team,
///   match.team_count); else suitCap(thirds, suitCapTeamSize(match, local_body_team, team)).
///   `others_in_suit` is bodiesInSuit over the other agents, as for suitAllowedForTeam. Pure.
[[nodiscard]] inline SuitCount suitCountFor(MatchViewState const& match,
                                            std::optional<std::uint8_t> local_body_team,
                                            std::optional<suit::SuitType> local_body_suit,
                                            std::uint8_t team, suit::SuitType suit,
                                            std::size_t others_in_suit) {
    SuitCount count;
    bool const own_body_in_suit =
        local_body_suit.has_value() && local_body_team == team && *local_body_suit == suit;
    count.in_suit = others_in_suit + (own_body_in_suit ? 1 : 0);
    std::uint8_t const thirds = match.suit_cap_thirds[static_cast<std::size_t>(suit)];
    if (thirds >= k_suit_cap_unlimited || !teamPlayable(team, match.team_count)) return count;
    count.cap = suitCap(thirds, suitCapTeamSize(match, local_body_team, team));
    return count;
}

/// \brief "<in_suit> / <cap>", or "<in_suit> / -" for an unlimited cap (decimal, one space each
///   side of the slash). Pure.
[[nodiscard]] inline std::string suitCountText(SuitCount const& count) {
    std::string const cap = count.cap.has_value() ? std::to_string(*count.cap) : "-";
    return std::to_string(count.in_suit) + " / " + cap;
}

/// \brief 'L', 'M' or 'H' for k_light, k_medium, k_heavy.
/// \pre `suit` is one of those three.
[[nodiscard]] constexpr char suitLetter(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return 'L';
        case suit::SuitType::k_medium:
            return 'M';
        case suit::SuitType::k_heavy:
            return 'H';
        case suit::SuitType::k_count:
            break;
    }
    return '?';
}

/// \brief The hint the active spawn panel shows when nothing else is owed.
inline constexpr char const* k_spawn_panel_hint = "click for position, drag for facing";
/// \brief The line the spawn panel shows while the funnel's team is out of lives.
inline constexpr char const* k_no_lives_text = "No lives left: watching until the match ends";

/// \brief The one line the active spawn panel shows: k_no_lives_text when `out_of_lives`; else
///   for a refusal k_spawn_zone_refusal_text (k_outside_zone), k_spawn_reserved_refusal_text
///   (k_reserved_nearby), k_spawn_bounds_refusal_text (k_outside_bounds); else
///   k_spawn_panel_hint. Pure.
[[nodiscard]] constexpr char const* spawnPanelText(bool out_of_lives, SpawnPickRefusal refusal) {
    if (out_of_lives) return k_no_lives_text;
    switch (refusal) {
        case SpawnPickRefusal::k_outside_zone:
            return k_spawn_zone_refusal_text;
        case SpawnPickRefusal::k_reserved_nearby:
            return k_spawn_reserved_refusal_text;
        case SpawnPickRefusal::k_outside_bounds:
            return k_spawn_bounds_refusal_text;
        case SpawnPickRefusal::k_none:
            break;
    }
    return k_spawn_panel_hint;
}

/// \brief The compact scoreboard's columns: the entries of visibleScoreboardColumns(mode) whose
///   id is k_line, k_kills, k_deaths or k_score, in that table's order (SCORE stays last). Pure.
[[nodiscard]] inline std::vector<ScoreboardColumn> compactScoreboardColumns(ModeKind mode) {
    std::vector<ScoreboardColumn> compact;
    for (ScoreboardColumn const& column : visibleScoreboardColumns(mode)) {
        if (column.id == ScoreboardColumnId::k_line || column.id == ScoreboardColumnId::k_kills ||
            column.id == ScoreboardColumnId::k_deaths || column.id == ScoreboardColumnId::k_score) {
            compact.push_back(column);
        }
    }
    return compact;
}

/// \brief A rectangle in logical UI px, top-left origin.
struct PanelRect {
    float x = 0.0F;
    float y = 0.0F;
    float w = 0.0F;
    float h = 0.0F;
};

/// \brief Where the column sits: its right edge, top, width and the gap between its parts.
struct ColumnFrame {
    float right_px = 0.0F;
    float top_px = 0.0F;
    float width_px = 0.0F;
    float gap_px = 0.0F;
};

/// \brief The column's fixed rectangles.
struct FunnelColumnLayout {
    PanelRect team;
    PanelRect loadout;
    PanelRect spawn;
    PanelRect scoreboard;  ///< loadout.y to spawn.y + spawn.h, the column's width
    PanelRect settings;    ///< the Settings button under the spawn panel
};

inline constexpr float k_funnel_panel_padding_px = 8.0F;
inline constexpr float k_funnel_row_gap_px = 4.0F;
inline constexpr float k_funnel_team_button_height_px = 36.0F;
inline constexpr float k_funnel_auto_spectate_height_px = 28.0F;
inline constexpr float k_funnel_loadout_row_height_px = 26.0F;
inline constexpr float k_funnel_edit_loadouts_height_px = 28.0F;
inline constexpr float k_funnel_spawn_panel_height_px = 56.0F;
inline constexpr float k_funnel_settings_height_px = 28.0F;
inline constexpr float k_funnel_loadout_rows = 9.0F;

/// \brief A loadout row's suit letter column width, px.
inline constexpr float k_funnel_suit_letter_column_px = 16.0F;
/// \brief A loadout row's readout column width, px.
inline constexpr float k_funnel_suit_count_column_px = 56.0F;

/// \brief One loadout row's columns, x from the panel's inner left, px.
struct LoadoutRowColumns {
    float key_x = 0.0F;     ///< the key cap's left edge
    float key_w = 0.0F;     ///< the cap's width, k_funnel_loadout_row_height_px
    float button_x = 0.0F;  ///< the loadout button's left edge
    float button_w = 0.0F;  ///< the button's width, at least 0
    float letter_x = 0.0F;  ///< the suit letter column's left edge
    float count_x = 0.0F;   ///< the readout column's left edge
};

/// \brief The columns of a loadout row in a panel `inner_w` wide with `spacing` between columns.
/// \pre `inner_w >= 0`, `spacing >= 0`.
/// \detail `key_x = 0`, `key_w = k_funnel_loadout_row_height_px`, `button_x = key_w + spacing`,
///   `letter_x = button_x + button_w + spacing`, `count_x = letter_x +
///   k_funnel_suit_letter_column_px + spacing`, and `button_w` takes what is left so that `count_x
///   + k_funnel_suit_count_column_px == inner_w`, floored at 0. So the columns keep their order
///   and do not overlap; below the width the fixed columns need, `button_w` is 0 and the row
///   overruns `inner_w`. Pure.
[[nodiscard]] constexpr LoadoutRowColumns loadoutRowColumns(float inner_w, float spacing) {
    LoadoutRowColumns columns;
    columns.key_x = 0.0F;
    columns.key_w = k_funnel_loadout_row_height_px;
    columns.button_x = columns.key_w + spacing;
    float const fixed_w = columns.button_x + 2.0F * spacing + k_funnel_suit_letter_column_px +
                          k_funnel_suit_count_column_px;
    columns.button_w = std::max(0.0F, inner_w - fixed_w);
    columns.letter_x = columns.button_x + columns.button_w + spacing;
    columns.count_x = columns.letter_x + k_funnel_suit_letter_column_px + spacing;
    return columns;
}

/// \brief The column for a mode with `team_count` teams (0 = teamless); `roles` is whether the
///   mode has a role step (its role buttons fill the team panel).
/// \pre frame.width_px > 0; team_count <= 4.
/// \detail Every rect has x = frame.right_px - frame.width_px and w = frame.width_px. team.y =
///   frame.top_px, team.h = 2*8 + rows*36 + rows*4 + 28 with rows = max(team_count, roles ? 2 : 1);
///   loadout.y = team.y + team.h + gap, loadout.h = 2*8 + 9*26 + 9*4 + 28; spawn.y = loadout.y +
///   loadout.h + gap, spawn.h = 56; settings.y = spawn.y + spawn.h + gap, settings.h = 28;
///   scoreboard = {x, loadout.y, w, spawn.y + spawn.h - loadout.y}. The rects never overlap and
///   keep their order. The geometry does not depend on panel states. Pure.
[[nodiscard]] constexpr FunnelColumnLayout funnelColumnLayout(ColumnFrame const& frame,
                                                              std::uint8_t team_count, bool roles) {
    float const x = frame.right_px - frame.width_px;
    float const w = frame.width_px;
    std::uint8_t const min_rows = roles ? 2 : 1;
    float const team_rows = static_cast<float>(std::max<std::uint8_t>(team_count, min_rows));
    FunnelColumnLayout layout;
    layout.team = {x, frame.top_px, w,
                   2.0F * k_funnel_panel_padding_px + team_rows * k_funnel_team_button_height_px +
                       team_rows * k_funnel_row_gap_px + k_funnel_auto_spectate_height_px};
    layout.loadout = {
        x, layout.team.y + layout.team.h + frame.gap_px, w,
        2.0F * k_funnel_panel_padding_px + k_funnel_loadout_rows * k_funnel_loadout_row_height_px +
            k_funnel_loadout_rows * k_funnel_row_gap_px + k_funnel_edit_loadouts_height_px};
    layout.spawn = {x, layout.loadout.y + layout.loadout.h + frame.gap_px, w,
                    k_funnel_spawn_panel_height_px};
    layout.settings = {x, layout.spawn.y + layout.spawn.h + frame.gap_px, w,
                       k_funnel_settings_height_px};
    layout.scoreboard = {x, layout.loadout.y, w,
                         layout.spawn.y + layout.spawn.h - layout.loadout.y};
    return layout;
}

/// \brief The rect around the whole column: the column's x and width, from team.y down to
///   settings.y + settings.h. Pure.
[[nodiscard]] constexpr PanelRect funnelColumnBounds(FunnelColumnLayout const& layout) {
    return {layout.team.x, layout.team.y, layout.team.w,
            layout.settings.y + layout.settings.h - layout.team.y};
}

/// \brief Whether (`x`, `y`) lies inside `rect`, edges included. Pure.
[[nodiscard]] constexpr bool panelContains(PanelRect const& rect, float x, float y) {
    return x >= rect.x && x <= rect.x + rect.w && y >= rect.y && y <= rect.y + rect.h;
}

}  // namespace unbound::ui
