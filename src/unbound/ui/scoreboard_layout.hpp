#ifndef UNBOUND_UI_SCOREBOARD_LAYOUT_HPP
#define UNBOUND_UI_SCOREBOARD_LAYOUT_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/render/view_state.hpp"

// Pure layout for the Tab scoreboard: how `ScoreRow`s (render/view_state.hpp)
// group into per-team blocks and what rows each block draws, in order --
// renderer-free so the grouping/derivation is unit-tested here instead of only
// visible on screen. hud_overlays_common.cpp's drawScoreboard draws exactly
// this model inside ONE shared ImGui table (so every block's columns share one
// set of widths), framing only each block's own row span.
namespace unbound::ui {

/// \brief A block row's role, in the fixed per-block order: the team name
///   (spanning the row -- omitted entirely for the single teamless block), a
///   category header, one row per player, then the derived total.
enum class ScoreboardRowKind : std::uint8_t {
    k_team_name,
    k_header,
    k_player,
    k_total,
};

/// \brief A k_total row's column sums.
/// \detail GUIDELINES "data, one source of truth": every field is a plain sum of
///   the same column across the block's OWN player rows, computed once by
///   layoutScoreboard below -- never a second tally kept beside the rows it
///   totals.
struct ScoreboardTotals {
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int64_t top_speed_mm_s = 0;
};

/// \brief One row of a block.
/// \detail `player_index` (valid iff kind == k_player) indexes the caller's
///   original `rows` vector -- the draw call reads name/stats from there rather
///   than a second copy. `totals` is valid iff kind == k_total.
struct ScoreboardRow {
    ScoreboardRowKind kind = ScoreboardRowKind::k_header;
    std::size_t player_index = 0;
    ScoreboardTotals totals;
};

/// \brief One team's (or the sole teamless board's) standalone block.
/// \detail `has_team` false means "no numbered team" -- either a genuinely
///   teamless board (no row anywhere carries a nonzero team_id) or, inside an
///   otherwise-teamed board, the group of rows that still carry team_id == 0.
///   `rows` holds the block's k_team_name (present iff the board is teamed) /
///   k_header / k_player* / k_total rows, in that exact draw order.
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
///   team".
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
    // alongside a caller-owned running tally.
    for (ScoreboardBlock& block : blocks) {
        ScoreboardTotals totals;
        for (ScoreboardRow const& row : block.rows) {
            if (row.kind != ScoreboardRowKind::k_player) continue;
            unbound::ScoreRow const& r = rows[row.player_index];
            totals.kills += r.kills;
            totals.deaths += r.deaths;
            totals.damage_dealt += r.damage_dealt;
            totals.damage_taken += r.damage_taken;
            totals.top_speed_mm_s += r.top_speed_mm_s;
        }
        ScoreboardRow total_row;
        total_row.kind = ScoreboardRowKind::k_total;
        total_row.totals = totals;
        block.rows.push_back(total_row);
    }
    return blocks;
}

}  // namespace unbound::ui

#endif  // UNBOUND_UI_SCOREBOARD_LAYOUT_HPP
