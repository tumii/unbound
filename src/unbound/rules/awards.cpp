#include "src/unbound/rules/awards.hpp"

#include <algorithm>
#include <optional>

namespace unbound {

namespace {

/// \brief One row's standing for one award kind.
struct Candidate {
    std::int64_t value = 0;
    StatHighlight moment;
};

/// \brief The highlight a highlight kind reads, or empty for a count or ratio kind.
std::optional<StatHighlight> highlightOf(AwardKind kind, MatchStatsRow const& stats) {
    switch (kind) {
        case AwardKind::k_fastest_grab:
            return stats.fastest_grab;
        case AwardKind::k_slowest_grab:
            return stats.slowest_grab;
        case AwardKind::k_quickest_conversion:
            return stats.quickest_conversion;
        case AwardKind::k_longest_conversion:
            return stats.longest_conversion;
        case AwardKind::k_longest_pass:
            return stats.longest_pass;
        case AwardKind::k_longest_midair_kill:
            return stats.longest_midair_kill;
        case AwardKind::k_longest_midair_hit:
            return stats.longest_midair_hit;
        case AwardKind::k_best_damage_window:
            return stats.best_damage_window;
        default:
            return std::nullopt;
    }
}

/// \brief Whether the smallest value wins `kind`.
bool smallestWins(AwardKind kind) {
    return kind == AwardKind::k_slowest_grab || kind == AwardKind::k_quickest_conversion ||
           kind == AwardKind::k_most_efficient;
}

/// \brief `row`'s standing for `kind`, empty when it does not qualify (pickAwards's rules).
std::optional<Candidate> candidateOf(AwardKind kind, SummaryRow const& row) {
    if (std::optional<StatHighlight> const highlight = highlightOf(kind, row.stats)) {
        if (!highlight->set) return std::nullopt;
        return Candidate{highlight->value, *highlight};
    }
    switch (kind) {
        case AwardKind::k_most_midairs:
            if (row.base.midairs <= 0) return std::nullopt;
            return Candidate{row.base.midairs, {}};
        case AwardKind::k_best_accuracy: {
            std::int64_t fired = 0;
            std::int64_t hit = 0;
            for (auto const& [weapon, accuracy] : row.stats.accuracy) {
                fired += accuracy.fired;
                hit += accuracy.hit;
            }
            if (fired < k_accuracy_min_rounds) return std::nullopt;
            return Candidate{hit * 1000 / fired, {}};
        }
        case AwardKind::k_most_efficient:
            if (row.base.kills <= 0) return std::nullopt;
            return Candidate{row.base.damage_dealt / row.base.kills, {}};
        case AwardKind::k_hardest_to_kill:
            if (row.base.damage_taken <= 0) return std::nullopt;
            return Candidate{row.base.damage_taken / std::max<std::int64_t>(row.base.deaths, 1),
                             {}};
        default:
            return std::nullopt;
    }
}

/// \brief The award of `kind` among `rows`, empty when no row qualifies.
std::optional<Award> bestOf(AwardKind kind, std::span<SummaryRow const> rows) {
    std::optional<Award> best;
    bool const smallest = smallestWins(kind);
    for (SummaryRow const& row : rows) {
        std::optional<Candidate> const candidate = candidateOf(kind, row);
        if (!candidate.has_value()) continue;
        Award const award{kind, row.agent_id, candidate->value, candidate->moment};
        if (!best.has_value()) {
            best = award;
            continue;
        }
        if (award.value != best->value) {
            if (smallest ? award.value < best->value : award.value > best->value) best = award;
            continue;
        }
        if (award.moment.set && award.moment.tick != best->moment.tick) {
            if (award.moment.tick < best->moment.tick) best = award;
            continue;
        }
        if (award.agent_id < best->agent_id) best = award;
    }
    return best;
}

}  // namespace

PlayerRole roleOf(MatchStatsRow const& row) {
    int offense = 0;
    int defense = 0;
    auto const pair = [&](std::int64_t first, std::int64_t second) {
        if (first > second) ++offense;
        if (second > first) ++defense;
    };
    pair(row.damage_on_defense, row.damage_on_offense);
    pair(row.kills_near_enemy_flag, row.kills_near_own_flag);
    pair(row.kills_after_own_grab, row.kills_after_enemy_grab);
    if (offense > defense) return PlayerRole::k_offense;
    if (defense > offense) return PlayerRole::k_defense;
    return PlayerRole::k_flex;
}

std::vector<Award> pickAwards(ModeKind mode, std::span<SummaryRow const> rows) {
    std::vector<AwardKind> kinds;
    if (mode == ModeKind::k_ctf) {
        kinds = {AwardKind::k_fastest_grab,        AwardKind::k_slowest_grab,
                 AwardKind::k_quickest_conversion, AwardKind::k_longest_conversion,
                 AwardKind::k_longest_pass,        AwardKind::k_longest_midair_kill,
                 AwardKind::k_longest_midair_hit,  AwardKind::k_most_midairs,
                 AwardKind::k_best_damage_window};
    } else {
        kinds = {AwardKind::k_longest_midair_kill, AwardKind::k_longest_midair_hit,
                 AwardKind::k_most_midairs,        AwardKind::k_best_accuracy,
                 AwardKind::k_most_efficient,      AwardKind::k_hardest_to_kill};
    }
    std::vector<Award> awards;
    for (AwardKind const kind : kinds) {
        std::optional<Award> award = bestOf(kind, rows);
        if (award.has_value()) awards.push_back(*award);
    }
    auto const kill = std::ranges::find(awards, AwardKind::k_longest_midair_kill, &Award::kind);
    if (kill != awards.end()) {
        std::int64_t const kill_value = kill->value;
        std::erase_if(awards, [kill_value](Award const& award) {
            return award.kind == AwardKind::k_longest_midair_hit && award.value <= kill_value;
        });
    }
    return awards;
}

}  // namespace unbound
