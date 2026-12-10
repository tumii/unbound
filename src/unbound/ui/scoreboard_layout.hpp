/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/render/view_state.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"

// Pure layout for the Tab scoreboard: how `ScoreRow`s (render/view_state.hpp)
// group into per-team blocks and what rows each block draws, in order --
// renderer-free so the grouping/derivation is unit-tested here instead of only
// visible on screen. hud_overlays_common.cpp's drawScoreboard draws exactly
// this model inside ONE shared ImGui table (so every block's columns share one
// set of widths), framing only each block's own row span.
namespace unbound::ui {

/// \brief A block row's role, in the fixed per-block order: the team name
///   (spanning the row -- omitted entirely for the single teamless block), a
///   category header, one row per player, a "+N more" row when fitScoreboardBlocks hid players,
///   then the derived total.
enum class ScoreboardRowKind : std::uint8_t {
    k_team_name,
    k_header,
    k_player,
    k_more,
    k_total,
};

/// \brief How a k_total row derives one column from the block's player rows.
/// \detail A property of the COLUMN, not of any one row: `k_sum` is right for a
///   count that keeps meaning added up (kills, deaths, damage), `k_max` for a
///   quantity where the block's figure is its best single row (top speed --
///   summing every player's top speed is meaningless), `k_none` for a column
///   layoutScoreboard leaves untouched (the line column, which has no
///   sensible block-level figure).
enum class ScoreboardAggregate : std::uint8_t { k_sum, k_max, k_none };

/// \brief A k_total row's column figures.
/// \detail GUIDELINES "data, one source of truth": every field is derived from
///   the same column across the block's OWN player rows by that column's
///   `ScoreboardAggregate` (see k_scoreboard_columns below), computed once by
///   layoutScoreboard -- never a second tally kept beside the rows it totals.
struct ScoreboardTotals {
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int64_t top_speed_mm_s = 0;
    std::int64_t captures = 0;
    std::int64_t returns = 0;
    std::int64_t score = 0;
    /// \brief Never filled: k_line aggregates as k_none, so this stays 0 in every block.
    std::int64_t line_position = 0;
};

/// \brief Which stat a column shows, in the fixed table order (k_score always last).
enum class ScoreboardColumnId : std::uint8_t {
    k_line,
    k_kills,
    k_deaths,
    k_damage_dealt,
    k_damage_taken,
    k_top_speed,
    k_captures,
    k_returns,
    k_score,
};

/// \brief One column's plain-old-data description: which stat it shows, where to read it from a
///   player row, where to write it in a block's totals, how those values aggregate into that
///   total, and whether the column is ctf-only or shootout-only.
/// \detail `ctf_only` columns (captures/returns) are the ones a non-ctf mode's board omits,
///   `shootout_only` columns (the line) the ones every other mode's board omits -- see
///   visibleScoreboardColumns.
struct ScoreboardColumn {
    ScoreboardColumnId id;
    std::int64_t unbound::ScoreRow::* field;
    std::int64_t ScoreboardTotals::* total_field;
    ScoreboardAggregate aggregate;
    bool ctf_only = false;
    bool shootout_only = false;
};

/// \brief Every scoreboard column's aggregation rule, in one place: the
///   totals pass below walks this table instead of hand-summing each field,
///   so a column's aggregation is data attached to the column, not a rule
///   the algorithm special-cases per field.
inline constexpr std::array<ScoreboardColumn, 9> k_scoreboard_columns{{
    {ScoreboardColumnId::k_line, &unbound::ScoreRow::line_position,
     &ScoreboardTotals::line_position, ScoreboardAggregate::k_none, false, true},
    {ScoreboardColumnId::k_kills, &unbound::ScoreRow::kills, &ScoreboardTotals::kills,
     ScoreboardAggregate::k_sum, false, false},
    {ScoreboardColumnId::k_deaths, &unbound::ScoreRow::deaths, &ScoreboardTotals::deaths,
     ScoreboardAggregate::k_sum, false, false},
    {ScoreboardColumnId::k_damage_dealt, &unbound::ScoreRow::damage_dealt,
     &ScoreboardTotals::damage_dealt, ScoreboardAggregate::k_sum, false, false},
    {ScoreboardColumnId::k_damage_taken, &unbound::ScoreRow::damage_taken,
     &ScoreboardTotals::damage_taken, ScoreboardAggregate::k_sum, false, false},
    {ScoreboardColumnId::k_top_speed, &unbound::ScoreRow::top_speed_mm_s,
     &ScoreboardTotals::top_speed_mm_s, ScoreboardAggregate::k_max, false, false},
    {ScoreboardColumnId::k_captures, &unbound::ScoreRow::captures, &ScoreboardTotals::captures,
     ScoreboardAggregate::k_sum, true, false},
    {ScoreboardColumnId::k_returns, &unbound::ScoreRow::returns, &ScoreboardTotals::returns,
     ScoreboardAggregate::k_sum, true, false},
    {ScoreboardColumnId::k_score, &unbound::ScoreRow::score, &ScoreboardTotals::score,
     ScoreboardAggregate::k_sum, false, false},
}};

/// \brief The columns to draw for `mode`, in table order: a column is kept when it is not
///   ctf_only or mode is k_ctf, and it is not shootout_only or mode is k_shootout (so k_line only
///   in shootout, captures/returns only in ctf, k_score always last). Pure.
[[nodiscard]] inline std::vector<ScoreboardColumn> visibleScoreboardColumns(ModeKind mode) {
    std::vector<ScoreboardColumn> visible;
    visible.reserve(k_scoreboard_columns.size());
    for (ScoreboardColumn const& column : k_scoreboard_columns) {
        if ((!column.ctf_only || mode == ModeKind::k_ctf) &&
            (!column.shootout_only || mode == ModeKind::k_shootout)) {
            visible.push_back(column);
        }
    }
    return visible;
}

/// \brief The scoreboard's row order: present rows before absent ones; within each, score desc,
///   kills desc, damage_dealt desc, name ascending -- the last tiebreak so equal-everything rows
///   still sort deterministically.
[[nodiscard]] inline bool scoreRowBefore(unbound::ScoreRow const& a, unbound::ScoreRow const& b) {
    if (a.present != b.present) return a.present;
    if (a.score != b.score) return a.score > b.score;
    if (a.kills != b.kills) return a.kills > b.kills;
    if (a.damage_dealt != b.damage_dealt) return a.damage_dealt > b.damage_dealt;
    return a.name < b.name;
}

/// \brief One row of a block.
/// \detail `player_index` (valid iff kind == k_player) indexes the caller's
///   original `rows` vector -- the draw call reads name/stats from there rather
///   than a second copy. `totals` is valid iff kind == k_total. `hidden_players` is
///   valid iff kind == k_more: how many of the block's players that row stands for.
struct ScoreboardRow {
    ScoreboardRowKind kind = ScoreboardRowKind::k_header;
    std::size_t player_index = 0;
    ScoreboardTotals totals;
    std::size_t hidden_players = 0;
};

/// \brief One team's (or the sole teamless board's) standalone block.
/// \detail `has_team` false means "no numbered team" -- either a genuinely
///   teamless board (no row anywhere carries a nonzero team_id) or, inside an
///   otherwise-teamed board, the group of rows that still carry team_id == 0.
///   `rows` holds the block's k_team_name (present iff the board is teamed) /
///   k_header / k_player* / k_more (fitScoreboardBlocks only) / k_total rows, in that exact draw
///   order.
struct ScoreboardBlock {
    bool has_team = false;
    std::uint8_t team_id = 0;
    std::vector<ScoreboardRow> rows;
};

/// \brief Groups `rows` into per-team blocks, preserving each team's
///   first-appearance order -- tolerates any input order (the render loop
///   happens to pre-sort team-contiguous, but this does not depend on it).
/// \detail A fully teamless input (every row's team_id == 0) collapses to ONE
///   block with no k_team_name row: "one block, not a degenerate empty frame per
///   team". Rows keep their input order inside a block, so with input sorted by
///   `scoreRowBefore` (present rows first) every block lists its present rows, then its absent
///   rows, then its total; the total aggregates both.
[[nodiscard]] inline std::vector<ScoreboardBlock> layoutScoreboard(
    std::vector<unbound::ScoreRow> const& rows) {
    bool const teamed = std::any_of(rows.begin(), rows.end(),
                                    [](unbound::ScoreRow const& r) { return r.team_id != 0; });

    std::vector<ScoreboardBlock> blocks;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        std::uint8_t const team_id = teamed ? rows[i].team_id : std::uint8_t{0};
        auto block_it =
            std::find_if(blocks.begin(), blocks.end(),
                         [team_id](ScoreboardBlock const& b) { return b.team_id == team_id; });
        if (block_it == blocks.end()) {
            blocks.push_back(ScoreboardBlock{team_id != 0, team_id, {}});
            block_it = std::prev(blocks.end());
            if (teamed) {
                block_it->rows.push_back(ScoreboardRow{ScoreboardRowKind::k_team_name, 0, {}});
            }
            block_it->rows.push_back(ScoreboardRow{ScoreboardRowKind::k_header, 0, {}});
        }
        ScoreboardRow player_row;
        player_row.kind = ScoreboardRowKind::k_player;
        player_row.player_index = i;
        block_it->rows.push_back(player_row);
    }

    // Totals are a second pass over each block's own rows, never accumulated
    // alongside a caller-owned running tally. Each column aggregates per its
    // own ScoreboardAggregate (k_scoreboard_columns): k_sum adds, k_max keeps
    // the block's best row, k_none is left at the field's default.
    for (ScoreboardBlock& block : blocks) {
        ScoreboardTotals totals;
        for (ScoreboardColumn const& column : k_scoreboard_columns) {
            if (column.aggregate == ScoreboardAggregate::k_none) continue;
            std::int64_t accumulated = column.aggregate == ScoreboardAggregate::k_max
                                           ? std::numeric_limits<std::int64_t>::min()
                                           : 0;
            bool any_player = false;
            for (ScoreboardRow const& row : block.rows) {
                if (row.kind != ScoreboardRowKind::k_player) continue;
                std::int64_t const value = rows[row.player_index].*column.field;
                any_player = true;
                accumulated = column.aggregate == ScoreboardAggregate::k_max
                                  ? std::max(accumulated, value)
                                  : accumulated + value;
            }
            totals.*column.total_field = any_player ? accumulated : 0;
        }
        ScoreboardRow total_row;
        total_row.kind = ScoreboardRowKind::k_total;
        total_row.totals = totals;
        block.rows.push_back(total_row);
    }
    return blocks;
}

/// \brief How many whole table rows fit in `height_px` for `block_count` blocks: `block_count - 1`
///   gaps of `gap_px` come off the height first, then floor(rest / row_height_px); 0 when nothing
///   fits. block_count 0 counts no gap. Pure.
/// \pre row_height_px > 0.
[[nodiscard]] inline std::size_t scoreboardRowCapacity(float height_px, float row_height_px,
                                                       float gap_px, std::size_t block_count) {
    float const gaps = block_count > 1 ? gap_px * static_cast<float>(block_count - 1) : 0.0F;
    float const rest = std::max(height_px - gaps, 0.0F);
    return static_cast<std::size_t>(rest / row_height_px);
}

/// \brief `blocks` cut down to at most `row_capacity` rows in all, every block keeping its fixed
///   rows (k_team_name, k_header, k_total, with the totals of all its players).
/// \pre `blocks` is layoutScoreboard(rows).
/// \detail When every row fits, the result equals `blocks`. Otherwise no absent row
///   (`!ScoreRow::present`) stays, on any block. The rows left after the fixed rows are dealt one
///   at a time, in block order round and round, to the blocks still wanting one; a block wants one
///   row per present player plus one when it has absent rows, so a short team cedes what it does
///   not need and shares differ by at most one among blocks that want more. A block dealt all it
///   wants without absent rows shows all its players. Any other block shows its top present
///   players by scoreRowBefore, whatever the input order, and one k_more row, its last
///   player-area row, whose hidden_players counts every player not shown (absent ones included);
///   those two together take its dealt rows. Shown players are listed best first on any fitted
///   block. ScoreRow does not identify the local player, so the local row gets no special place.
///   A block dealt no row shows neither players nor a k_more row. The fixed rows are always
///   returned, so a `row_capacity` below their count yields more rows than `row_capacity`. Pure.
/// \todo ISSUE 26-12-10-01 The Tab scoreboard can fold the local player's own row into "+N more"
[[nodiscard]] inline std::vector<ScoreboardBlock> fitScoreboardBlocks(
    std::vector<ScoreboardBlock> const& blocks, std::vector<unbound::ScoreRow> const& rows,
    std::size_t row_capacity) {
    std::size_t total_rows = 0;
    std::size_t player_rows = 0;
    for (ScoreboardBlock const& block : blocks) {
        total_rows += block.rows.size();
        player_rows += static_cast<std::size_t>(std::count_if(
            block.rows.begin(), block.rows.end(),
            [](ScoreboardRow const& row) { return row.kind == ScoreboardRowKind::k_player; }));
    }
    if (total_rows <= row_capacity) return blocks;

    std::vector<std::size_t> wanted(blocks.size(), 0);
    std::vector<std::size_t> dealt(blocks.size(), 0);
    std::vector<bool> has_absent(blocks.size(), false);
    for (std::size_t b = 0; b < blocks.size(); ++b) {
        for (ScoreboardRow const& row : blocks[b].rows) {
            if (row.kind != ScoreboardRowKind::k_player) continue;
            if (rows[row.player_index].present) {
                ++wanted[b];
            } else {
                has_absent[b] = true;
            }
        }
        if (has_absent[b]) ++wanted[b];
    }
    std::size_t const fixed_rows = total_rows - player_rows;
    std::size_t to_deal = row_capacity > fixed_rows ? row_capacity - fixed_rows : 0;
    bool any_dealt = true;
    while (to_deal > 0 && any_dealt) {
        any_dealt = false;
        for (std::size_t b = 0; b < blocks.size() && to_deal > 0; ++b) {
            if (dealt[b] >= wanted[b]) continue;
            ++dealt[b];
            --to_deal;
            any_dealt = true;
        }
    }

    std::vector<ScoreboardBlock> fitted;
    fitted.reserve(blocks.size());
    for (std::size_t b = 0; b < blocks.size(); ++b) {
        ScoreboardBlock block{blocks[b].has_team, blocks[b].team_id, {}};
        bool const shows_all = !has_absent[b] && dealt[b] == wanted[b];
        std::size_t const shown_budget =
            shows_all ? dealt[b] : dealt[b] - std::min(dealt[b], std::size_t{1});
        std::vector<ScoreboardRow> present_rows;
        std::size_t players = 0;
        for (ScoreboardRow const& row : blocks[b].rows) {
            if (row.kind != ScoreboardRowKind::k_player) continue;
            ++players;
            if (rows[row.player_index].present) present_rows.push_back(row);
        }
        std::ranges::stable_sort(present_rows, [&](ScoreboardRow const& x, ScoreboardRow const& y) {
            return scoreRowBefore(rows[x.player_index], rows[y.player_index]);
        });
        std::size_t const shown = std::min(shown_budget, present_rows.size());
        for (ScoreboardRow const& row : blocks[b].rows) {
            if (row.kind == ScoreboardRowKind::k_player) continue;
            if (row.kind == ScoreboardRowKind::k_total) {
                block.rows.insert(block.rows.end(), present_rows.begin(),
                                  present_rows.begin() + static_cast<std::ptrdiff_t>(shown));
                if (players > shown && dealt[b] > 0) {
                    ScoreboardRow more;
                    more.kind = ScoreboardRowKind::k_more;
                    more.hidden_players = players - shown;
                    block.rows.push_back(more);
                }
            }
            block.rows.push_back(row);
        }
        fitted.push_back(std::move(block));
    }
    return fitted;
}

/// \brief The player cell's text of `row`: playerRoleAbbreviation(*row.role) followed by two
///   spaces and row.name when row.role is set ("DEF  Benjamin"), row.name alone otherwise
///   (also when the name is empty: the tag and the two spaces alone). Pure.
[[nodiscard]] inline std::string scoreboardPlayerText(ScoreRow const& row) {
    if (!row.role) return row.name;
    std::string text{playerRoleAbbreviation(*row.role)};
    text += "  ";
    text += row.name;
    return text;
}

}  // namespace unbound::ui
