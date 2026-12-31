/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "unbound/game/game_mode.hpp"

// Pure layout of the large scoreboard: the running match in the shape of the match-end table.
namespace unbound::ui {

/// \brief The running match as the match-end table: layoutMatchSummary's columns, headers, blocks
///   and row order for `mode`, from live rows. Pure.
/// \detail Always k_table, a duel too (one block, team 0). Title "SCOREBOARD", empty verdict, no
///   awards, no accuracy lines, no winner on any block or player, agent_id 0 on every player (a
///   ScoreRow has no id). A block's team_score is team_scores[team_id] for a numbered team, else 0.
///   Each cell is summaryCell of the row's own numbers; a row without a role reads k_flex. Rows on
///   k_spectator_team are left out. Any number of rows; no rows gives no blocks, except a duel,
///   which gives one block without players.
[[nodiscard]] MatchSummaryLayout layoutLiveScoreboard(
    std::span<ScoreRow const> rows, ModeKind mode,
    std::array<std::int64_t, k_max_teams + 1> const& team_scores);

}  // namespace unbound::ui
