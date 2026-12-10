/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/match_summary_layout.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/accuracy.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/match_stats.hpp"

namespace unbound::ui {

namespace {

/// \brief The row of `summary` with `agent_id`, or null. Pure.
SummaryRow const* findRow(MatchSummary const& summary, std::uint64_t agent_id) {
    for (auto const& row : summary.rows) {
        if (row.agent_id == agent_id) return &row;
    }
    return nullptr;
}

/// \brief The name of `agent_id`'s row in `summary`, "?" when no row has it. Pure.
std::string playerName(MatchSummary const& summary, std::uint64_t agent_id) {
    SummaryRow const* row = findRow(summary, agent_id);
    return row != nullptr ? row->name : std::string("?");
}

/// \brief Whether `a` sorts before `b` inside a block (layoutMatchSummary's row order). Pure.
bool rowBefore(SummaryRow const& a, SummaryRow const& b, bool ctf, bool ffa) {
    if (a.present != b.present) return a.present;
    if (ffa && a.score != b.score) return a.score > b.score;
    if (ctf && a.base.captures != b.base.captures) return a.base.captures > b.base.captures;
    if (a.base.kills != b.base.kills) return a.base.kills > b.base.kills;
    if (!ctf && a.base.deaths != b.base.deaths) return a.base.deaths < b.base.deaths;
    if (a.base.damage_dealt != b.base.damage_dealt)
        return a.base.damage_dealt > b.base.damage_dealt;
    return a.name < b.name;
}

/// \brief The block sort key of `team_id`: numbered teams ascending, then 0, then the spectator
///   team. Pure.
int blockRank(std::uint8_t team_id) {
    if (team_id == k_spectator_team) return 1000;
    if (team_id == 0) return 999;
    return team_id;
}

/// \brief One drawn player of `row` under `columns`. Pure.
SummaryPlayer playerOf(SummaryRow const& row, std::vector<SummaryColumnId> const& columns,
                       MatchSummary const& summary, bool with_accuracy) {
    SummaryPlayer player;
    player.agent_id = row.agent_id;
    player.name = row.name;
    player.team_id = row.team_id;
    player.present = row.present;
    player.winner = summary.winner_agent.has_value() && row.agent_id == *summary.winner_agent;
    for (SummaryColumnId column : columns) player.cells.push_back(summaryCell(column, row));
    if (with_accuracy) {
        auto ranking = accuracyRanking(row.stats);
        player.top = std::move(ranking.first);
        player.flop = std::move(ranking.second);
    }
    return player;
}

/// \brief `value` rounded to nearest, halves away from zero, as decimal text. Pure.
std::string roundedText(double value) { return std::to_string(std::llround(value)); }

/// \brief `ns` as "m:ss.t", every part truncated. Pure.
/// \pre `ns >= 0`.
std::string conversionText(std::int64_t ns) {
    std::int64_t const tenths = ns / 100'000'000;
    std::int64_t const minutes = tenths / 600;
    std::int64_t const seconds = (tenths / 10) % 60;
    std::string text = std::to_string(minutes) + ":";
    if (seconds < 10) text += "0";
    text += std::to_string(seconds) + "." + std::to_string(tenths % 10);
    return text;
}

}  // namespace

std::vector<SummaryColumnId> summaryColumns(ModeKind mode) {
    using C = SummaryColumnId;
    if (mode == ModeKind::k_ctf) {
        return {C::k_role,
                C::k_kills,
                C::k_assists,
                C::k_captures,
                C::k_capture_assists,
                C::k_grabs,
                C::k_carrier_kills,
                C::k_carrier_assists,
                C::k_returns,
                C::k_spotted,
                C::k_score};
    }
    if (mode == ModeKind::k_duel) {
        return {C::k_kills,   C::k_deaths,          C::k_damage_dealt,    C::k_damage_taken,
                C::k_midairs, C::k_damage_per_kill, C::k_taken_per_death, C::k_score};
    }
    return {C::k_kills,           C::k_deaths,          C::k_assists,
            C::k_damage_dealt,    C::k_damage_taken,    C::k_midairs,
            C::k_damage_per_kill, C::k_taken_per_death, C::k_score};
}

std::string_view summaryHeader(SummaryColumnId column) {
    switch (column) {
        case SummaryColumnId::k_role:
            return "Role";
        case SummaryColumnId::k_kills:
            return "Kills";
        case SummaryColumnId::k_deaths:
            return "Deaths";
        case SummaryColumnId::k_assists:
            return "Assists";
        case SummaryColumnId::k_damage_dealt:
            return "Damage";
        case SummaryColumnId::k_damage_taken:
            return "Taken";
        case SummaryColumnId::k_midairs:
            return "Midairs";
        case SummaryColumnId::k_damage_per_kill:
            return "Dmg/kill";
        case SummaryColumnId::k_taken_per_death:
            return "Taken/death";
        case SummaryColumnId::k_captures:
            return "Caps";
        case SummaryColumnId::k_capture_assists:
            return "Cap assists";
        case SummaryColumnId::k_grabs:
            return "Grabs";
        case SummaryColumnId::k_carrier_kills:
            return "Carrier kills";
        case SummaryColumnId::k_carrier_assists:
            return "Carrier assists";
        case SummaryColumnId::k_returns:
            return "Returns";
        case SummaryColumnId::k_spotted:
            return "Spotted";
        case SummaryColumnId::k_score:
            return "Score";
    }
    return "";
}

std::string summaryCell(SummaryColumnId column, SummaryRow const& row) {
    switch (column) {
        case SummaryColumnId::k_role:
            return std::string(playerRoleAbbreviation(row.role));
        case SummaryColumnId::k_kills:
            return std::to_string(row.base.kills);
        case SummaryColumnId::k_deaths:
            return std::to_string(row.base.deaths);
        case SummaryColumnId::k_assists:
            return std::to_string(row.stats.assists);
        case SummaryColumnId::k_damage_dealt:
            return std::to_string(row.base.damage_dealt);
        case SummaryColumnId::k_damage_taken:
            return std::to_string(row.base.damage_taken);
        case SummaryColumnId::k_midairs:
            return std::to_string(row.base.midairs);
        case SummaryColumnId::k_damage_per_kill:
            if (row.base.kills == 0) return "-";
            return std::to_string(row.base.damage_dealt / row.base.kills);
        case SummaryColumnId::k_taken_per_death:
            return std::to_string(row.base.damage_taken /
                                  std::max<std::int64_t>(row.base.deaths, 1));
        case SummaryColumnId::k_captures:
            return std::to_string(row.base.captures);
        case SummaryColumnId::k_capture_assists:
            return std::to_string(row.stats.capture_assists);
        case SummaryColumnId::k_grabs:
            return std::to_string(row.stats.grabs);
        case SummaryColumnId::k_carrier_kills:
            return std::to_string(row.stats.carrier_kills);
        case SummaryColumnId::k_carrier_assists:
            return std::to_string(row.stats.carrier_assists);
        case SummaryColumnId::k_returns:
            return std::to_string(row.base.returns);
        case SummaryColumnId::k_spotted:
            return std::to_string(row.stats.spotted_carriers);
        case SummaryColumnId::k_score:
            return std::to_string(row.score);
    }
    return "";
}

std::pair<std::vector<AccuracyLine>, std::vector<AccuracyLine>> accuracyRanking(
    MatchStatsRow const& row) {
    struct Ranked {
        weapon::WeaponType weapon;
        std::int64_t per_mille;
        std::int64_t fired;
    };
    std::vector<Ranked> ranked;
    for (auto const& [weapon_type, accuracy] : row.accuracy) {
        if (accuracy.fired < k_accuracy_min_rounds) continue;
        ranked.push_back({weapon_type, accuracy.hit * 1000 / accuracy.fired, accuracy.fired});
    }
    std::ranges::sort(ranked, [](Ranked const& a, Ranked const& b) {
        if (a.per_mille != b.per_mille) return a.per_mille > b.per_mille;
        if (a.fired != b.fired) return a.fired > b.fired;
        return a.weapon < b.weapon;
    });
    auto line_of = [](Ranked const& r) {
        return AccuracyLine{r.weapon, r.per_mille,
                            std::string(weapon::displayName(r.weapon)) + " " +
                                std::to_string((r.per_mille + 5) / 10) + "%"};
    };
    std::size_t const n = ranked.size();
    std::size_t const top_count = std::min<std::size_t>(3, n);
    std::size_t const flop_count = std::min<std::size_t>(3, n - top_count);
    std::vector<AccuracyLine> top;
    std::vector<AccuracyLine> flop;
    for (std::size_t i = 0; i < top_count; ++i) top.push_back(line_of(ranked[i]));
    for (std::size_t i = 0; i < flop_count; ++i) flop.push_back(line_of(ranked[n - 1 - i]));
    return {std::move(top), std::move(flop)};
}

std::string_view awardLabel(AwardKind kind) {
    switch (kind) {
        case AwardKind::k_fastest_grab:
            return "Fastest grab";
        case AwardKind::k_slowest_grab:
            return "Slowest grab";
        case AwardKind::k_quickest_conversion:
            return "Quickest conversion";
        case AwardKind::k_longest_conversion:
            return "Longest conversion";
        case AwardKind::k_longest_pass:
            return "Longest pass";
        case AwardKind::k_closest_flag_denial:
            return "Closest flag denial";
        case AwardKind::k_closest_clutch_return:
            return "Closest clutch return";
        case AwardKind::k_longest_midair_kill:
            return "Longest midair kill";
        case AwardKind::k_longest_midair_hit:
            return "Longest midair hit";
        case AwardKind::k_most_midairs:
            return "Most midairs";
        case AwardKind::k_best_damage_window:
            return "Best burst";
        case AwardKind::k_best_accuracy:
            return "Best accuracy";
        case AwardKind::k_most_efficient:
            return "Most efficient";
        case AwardKind::k_hardest_to_kill:
            return "Hardest to kill";
    }
    return "";
}

std::string awardValueText(Award const& award, render::SpeedUnit unit) {
    std::int64_t const v = award.value;
    switch (award.kind) {
        case AwardKind::k_fastest_grab:
        case AwardKind::k_slowest_grab:
            return roundedText(render::speedInUnit(static_cast<double>(v), unit)) + " " +
                   std::string(render::speedUnitCaption(unit));
        case AwardKind::k_quickest_conversion:
        case AwardKind::k_longest_conversion:
            return conversionText(v);
        case AwardKind::k_longest_pass: {
            std::int64_t const tenths = v / 100'000'000;
            return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " s";
        }
        case AwardKind::k_closest_flag_denial:
        case AwardKind::k_closest_clutch_return:
            return std::to_string(v / 1'000'000) + " ms";
        case AwardKind::k_longest_midair_kill:
        case AwardKind::k_longest_midair_hit:
            return roundedText(static_cast<double>(v) / 1000.0) + " m";
        case AwardKind::k_most_midairs:
            return std::to_string(v) + " midairs";
        case AwardKind::k_best_damage_window:
            return std::to_string(v) + " dmg";
        case AwardKind::k_best_accuracy:
            return std::to_string(v / 10) + "." + std::to_string(v % 10) + "%";
        case AwardKind::k_most_efficient:
            return std::to_string(v) + " dmg/kill";
        case AwardKind::k_hardest_to_kill:
            return std::to_string(v) + " dmg/death";
    }
    return std::to_string(v);
}

MatchSummaryLayout layoutMatchSummary(MatchSummary const& summary, render::SpeedUnit unit) {
    MatchSummaryLayout layout;
    bool const duel = summary.mode == ModeKind::k_duel;
    bool const ctf = summary.mode == ModeKind::k_ctf;
    bool const ffa = summary.mode == ModeKind::k_ffa;
    bool const with_accuracy = !ctf;
    layout.kind = duel && summary.kind == MatchSummaryKind::k_match
                      ? SummaryLayoutKind::k_duel_cards
                      : SummaryLayoutKind::k_table;
    if (duel && summary.kind == MatchSummaryKind::k_match) {
        layout.title = "SET " + std::to_string(summary.round_index + 1);
    } else if (duel) {
        layout.title = "MAP OVER";
    } else {
        layout.title = "MATCH OVER";
    }
    if (summary.winner_team != 0) {
        layout.verdict = teamDisplayName(summary.winner_team) + " WINS";
    } else if (summary.winner_agent.has_value()) {
        layout.verdict = playerName(summary, *summary.winner_agent) + " WINS";
    } else {
        layout.verdict = "DRAW";
    }
    layout.columns = summaryColumns(summary.mode);
    for (SummaryColumnId column : layout.columns) {
        layout.headers.emplace_back(summaryHeader(column));
    }

    auto block_of = [&](std::uint8_t team_id, std::vector<SummaryRow const*> rows) {
        std::ranges::stable_sort(rows, [ctf, ffa](SummaryRow const* a, SummaryRow const* b) {
            return rowBefore(*a, *b, ctf, ffa);
        });
        SummaryBlock block;
        block.team_id = team_id;
        block.team_score = isNumberedTeam(team_id) ? summary.team_scores[team_id] : 0;
        block.winner = summary.winner_team != 0 && team_id == summary.winner_team;
        for (SummaryRow const* row : rows) {
            block.players.push_back(playerOf(*row, layout.columns, summary, with_accuracy));
        }
        return block;
    };

    if (layout.kind == SummaryLayoutKind::k_duel_cards) {
        for (std::uint8_t team_id : {std::uint8_t{1}, std::uint8_t{2}}) {
            std::vector<SummaryRow const*> rows;
            for (auto const& row : summary.rows) {
                if (row.team_id == team_id) rows.push_back(&row);
            }
            if (!rows.empty()) layout.blocks.push_back(block_of(team_id, std::move(rows)));
        }
    } else if (duel) {
        std::vector<SummaryRow const*> rows;
        for (auto const& row : summary.rows) rows.push_back(&row);
        layout.blocks.push_back(block_of(0, std::move(rows)));
    } else {
        std::vector<std::uint8_t> teams;
        for (auto const& row : summary.rows) {
            if (std::ranges::find(teams, row.team_id) == teams.end()) teams.push_back(row.team_id);
        }
        std::ranges::sort(
            teams, [](std::uint8_t a, std::uint8_t b) { return blockRank(a) < blockRank(b); });
        for (std::uint8_t team_id : teams) {
            std::vector<SummaryRow const*> rows;
            for (auto const& row : summary.rows) {
                if (row.team_id == team_id) rows.push_back(&row);
            }
            layout.blocks.push_back(block_of(team_id, std::move(rows)));
        }
    }

    for (Award const& award : summary.awards) {
        SummaryAwardLine line;
        line.kind = award.kind;
        line.label = std::string(awardLabel(award.kind));
        line.agent_id = award.agent_id;
        line.player = playerName(summary, award.agent_id);
        line.value = awardValueText(award, unit);
        if (award.moment.set) line.moment_tick = award.moment.tick;
        layout.awards.push_back(std::move(line));
    }
    return layout;
}

bool awardReplayable(SummaryAwardLine const& line, std::optional<TickPoint> rewind_first_tick,
                     bool highlights_allowed) {
    return highlights_allowed && line.moment_tick.has_value() && rewind_first_tick.has_value() &&
           *rewind_first_tick <= *line.moment_tick;
}

MatchSummaryLayout const& MatchSummaryLayoutCache::layoutFor(
    std::shared_ptr<MatchSummary const> const& summary, render::SpeedUnit unit) {
    if (summary != m_summary || unit != m_unit) {
        m_layout = layoutMatchSummary(*summary, unit);
        m_summary = summary;
        m_unit = unit;
    }
    return m_layout;
}

void MatchSummaryLayoutCache::clear() {
    m_summary.reset();
    m_layout = MatchSummaryLayout{};
}

}  // namespace unbound::ui
