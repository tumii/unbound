/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/live_scoreboard.hpp"

#include <array>
#include <cstdint>
#include <span>

#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/match_stats.hpp"

namespace unbound::ui {

namespace {

/// \brief The summary row with `row`'s name, team, presence, role and every number that
///   summaryCell reads. Pure.
SummaryRow summaryRowOf(ScoreRow const& row) {
    SummaryRow out;
    out.name = row.name;
    out.team_id = row.team_id;
    out.present = row.present;
    out.base.kills = row.kills;
    out.base.deaths = row.deaths;
    out.base.damage_dealt = row.damage_dealt;
    out.base.damage_taken = row.damage_taken;
    out.base.captures = row.captures;
    out.base.returns = row.returns;
    out.base.midairs = row.counts.midairs;
    out.stats.assists = row.counts.assists;
    out.stats.capture_assists = row.counts.capture_assists;
    out.stats.grabs = row.counts.grabs;
    out.stats.carrier_kills = row.counts.carrier_kills;
    out.stats.carrier_assists = row.counts.carrier_assists;
    out.stats.spotted_carriers = row.counts.spotted_carriers;
    out.role = row.role.value_or(PlayerRole::k_flex);
    out.score = row.score;
    return out;
}

}  // namespace

MatchSummaryLayout layoutLiveScoreboard(
    std::span<ScoreRow const> rows, ModeKind mode,
    std::array<std::int64_t, k_max_teams + 1> const& team_scores) {
    MatchSummary summary;
    summary.kind = MatchSummaryKind::k_map;
    summary.mode = mode;
    summary.team_scores = team_scores;
    for (ScoreRow const& row : rows) {
        if (row.team_id != k_spectator_team) summary.rows.push_back(summaryRowOf(row));
    }
    MatchSummaryLayout layout = layoutMatchSummary(summary, render::SpeedUnit::k_kmh);
    layout.title = "SCOREBOARD";
    layout.verdict.clear();
    return layout;
}

}  // namespace unbound::ui
