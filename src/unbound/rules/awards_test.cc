/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/awards.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/accuracy.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/match_stats.hpp"

// pickAwards over hand-built summary rows, from the header's rules.
namespace unbound {
namespace {

using weapon::WeaponType;

SummaryRow rowOf(std::uint64_t id) {
    SummaryRow r;
    r.agent_id = id;
    return r;
}

StatHighlight highlight(std::int64_t value, std::int64_t tick_ns = 0) {
    return StatHighlight{value, tickFromNanos(tick_ns), 0, true};
}

std::optional<Award> awardOf(std::vector<Award> const& awards, AwardKind kind) {
    auto const it = std::find_if(awards.begin(), awards.end(),
                                 [kind](Award const& a) { return a.kind == kind; });
    if (it == awards.end()) return std::nullopt;
    return *it;
}

// --- pickAwards -----------------------------------------------------------------------

TEST(PickAwardsTest, TheBestRowWinsAHighlightKind) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
    rows[0].stats.fastest_grab = highlight(3000);
    rows[1].stats.fastest_grab = highlight(5000);
    rows[0].stats.slowest_grab = highlight(3000);
    rows[1].stats.slowest_grab = highlight(5000);
    auto const awards = pickAwards(ModeKind::k_ctf, rows);
    auto const fastest = awardOf(awards, AwardKind::k_fastest_grab);
    auto const slowest = awardOf(awards, AwardKind::k_slowest_grab);
    ASSERT_TRUE(fastest && slowest);
    EXPECT_EQ(fastest->agent_id, 2u);
    EXPECT_EQ(fastest->value, 5000);
    EXPECT_EQ(fastest->moment, rows[1].stats.fastest_grab);
    EXPECT_EQ(slowest->agent_id, 1u);
}

TEST(PickAwardsTest, ATieGoesToTheEarlierMomentThenTheLowerId) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2), rowOf(3)};
    rows[0].stats.longest_conversion = highlight(100, 50);
    rows[1].stats.longest_conversion = highlight(100, 20);
    rows[2].stats.longest_conversion = highlight(100, 20);
    auto const award = awardOf(pickAwards(ModeKind::k_ctf, rows), AwardKind::k_longest_conversion);
    ASSERT_TRUE(award);
    EXPECT_EQ(award->agent_id, 2u);

    std::vector<SummaryRow> counts{rowOf(4), rowOf(7)};
    counts[0].base.midairs = 3;
    counts[1].base.midairs = 3;
    auto const midairs = awardOf(pickAwards(ModeKind::k_ctf, counts), AwardKind::k_most_midairs);
    ASSERT_TRUE(midairs);
    EXPECT_EQ(midairs->agent_id, 4u);
    EXPECT_FALSE(midairs->moment.set);
}

TEST(PickAwardsTest, AKindNobodyQualifiesForIsAbsent) {
    std::vector<SummaryRow> rows{rowOf(1)};
    rows[0].stats.fastest_grab = highlight(3000);
    auto const awards = pickAwards(ModeKind::k_ctf, rows);
    EXPECT_FALSE(awardOf(awards, AwardKind::k_quickest_conversion));
    EXPECT_FALSE(awardOf(awards, AwardKind::k_most_midairs));
    EXPECT_TRUE(pickAwards(ModeKind::k_ctf, std::vector<SummaryRow>{}).empty());
}

TEST(PickAwardsTest, TheLongestMidairHitIsKeptOnlyWhenLongerThanTheKill) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
    rows[0].stats.longest_midair_kill = highlight(5000);
    rows[1].stats.longest_midair_hit = highlight(5000);
    EXPECT_FALSE(awardOf(pickAwards(ModeKind::k_ctf, rows), AwardKind::k_longest_midair_hit));
    rows[1].stats.longest_midair_hit = highlight(5001);
    EXPECT_TRUE(awardOf(pickAwards(ModeKind::k_ctf, rows), AwardKind::k_longest_midair_hit));
    rows[0].stats.longest_midair_kill = StatHighlight{};
    rows[1].stats.longest_midair_hit = highlight(10);
    EXPECT_TRUE(awardOf(pickAwards(ModeKind::k_ctf, rows), AwardKind::k_longest_midair_hit));
}

SummaryRow rowQualifyingForEverything() {
    SummaryRow r = rowOf(1);
    r.stats.fastest_grab = highlight(1);
    r.stats.slowest_grab = highlight(1);
    r.stats.quickest_conversion = highlight(1);
    r.stats.longest_conversion = highlight(1);
    r.stats.longest_pass = highlight(1);
    r.stats.closest_flag_denial = highlight(1);
    r.stats.closest_clutch_return = highlight(1);
    r.stats.longest_midair_kill = highlight(1);
    r.stats.longest_midair_hit = highlight(2);
    r.stats.best_damage_window = highlight(1);
    r.stats.accuracy[WeaponType::k_chaingun_m] = {k_accuracy_min_rounds, 1};
    r.base.midairs = 1;
    r.base.kills = 1;
    r.base.damage_dealt = 10;
    r.base.damage_taken = 10;
    return r;
}

std::vector<AwardKind> kindsOf(std::vector<Award> const& awards) {
    std::vector<AwardKind> out;
    for (Award const& a : awards) out.push_back(a.kind);
    return out;
}

TEST(PickAwardsTest, CtfAndOtherModesHaveTheirOwnKindSetsInAwardOrder) {
    std::vector<SummaryRow> const rows{rowQualifyingForEverything()};
    EXPECT_EQ(
        kindsOf(pickAwards(ModeKind::k_ctf, rows)),
        (std::vector<AwardKind>{AwardKind::k_fastest_grab, AwardKind::k_slowest_grab,
                                AwardKind::k_quickest_conversion, AwardKind::k_longest_conversion,
                                AwardKind::k_longest_pass, AwardKind::k_closest_flag_denial,
                                AwardKind::k_closest_clutch_return,
                                AwardKind::k_longest_midair_kill, AwardKind::k_longest_midair_hit,
                                AwardKind::k_most_midairs, AwardKind::k_best_damage_window}));
    for (ModeKind const mode : k_all_mode_kinds) {
        if (mode == ModeKind::k_ctf) continue;
        EXPECT_EQ(kindsOf(pickAwards(mode, rows)),
                  (std::vector<AwardKind>{
                      AwardKind::k_closest_flag_denial, AwardKind::k_closest_clutch_return,
                      AwardKind::k_longest_midair_kill, AwardKind::k_longest_midair_hit,
                      AwardKind::k_most_midairs, AwardKind::k_best_accuracy,
                      AwardKind::k_most_efficient, AwardKind::k_hardest_to_kill}))
            << static_cast<int>(mode);
    }
}

TEST(PickAwardsTest, AccuracyNeedsTheMinimumRoundsAndIsPerMille) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
    rows[0].stats.accuracy[WeaponType::k_chaingun_m] = {k_accuracy_min_rounds - 1,
                                                        k_accuracy_min_rounds - 1};
    rows[1].stats.accuracy[WeaponType::k_chaingun_m] = {k_accuracy_min_rounds - 1, 1};
    rows[1].stats.accuracy[WeaponType::k_disc_launcher_m] = {1, 0};
    auto const award = awardOf(pickAwards(ModeKind::k_tdm, rows), AwardKind::k_best_accuracy);
    ASSERT_TRUE(award);
    EXPECT_EQ(award->agent_id, 2u);
    EXPECT_EQ(award->value, 1000 / k_accuracy_min_rounds);
}

TEST(PickAwardsTest, EfficiencyExcludesZeroKillsAndPrefersTheSmallerRatio) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2), rowOf(3)};
    rows[0].base.damage_dealt = 10;  // no kills
    rows[1].base.damage_dealt = 300;
    rows[1].base.kills = 2;
    rows[2].base.damage_dealt = 500;
    rows[2].base.kills = 2;
    auto const award = awardOf(pickAwards(ModeKind::k_tdm, rows), AwardKind::k_most_efficient);
    ASSERT_TRUE(award);
    EXPECT_EQ(award->agent_id, 2u);
    EXPECT_EQ(award->value, 150);
}

TEST(PickAwardsTest, HardestToKillDividesByOneWithoutDeaths) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
    rows[0].base.damage_taken = 90;  // deathless
    rows[1].base.damage_taken = 400;
    rows[1].base.deaths = 4;
    auto const award = awardOf(pickAwards(ModeKind::k_tdm, rows), AwardKind::k_hardest_to_kill);
    ASSERT_TRUE(award);
    EXPECT_EQ(award->agent_id, 2u);
    EXPECT_EQ(award->value, 100);
    rows[1].base.deaths = 5;
    EXPECT_EQ(awardOf(pickAwards(ModeKind::k_tdm, rows), AwardKind::k_hardest_to_kill)->agent_id,
              1u);
}

// --- k_longest_pass -------------------------------------------------------------------

TEST(PickAwardsLongestPassTest, NoRowWithAPassGivesNoAward) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
    rows[0].stats.fastest_grab = highlight(3000);
    EXPECT_FALSE(awardOf(pickAwards(ModeKind::k_ctf, rows), AwardKind::k_longest_pass));
}

TEST(PickAwardsLongestPassTest, TheOnlyRowWithAPassWinsWithItsHighlightAsTheMoment) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
    rows[1].stats.longest_pass = StatHighlight{1'450'000'000, tickFromNanos(70), 1, true};
    auto const award = awardOf(pickAwards(ModeKind::k_ctf, rows), AwardKind::k_longest_pass);
    ASSERT_TRUE(award);
    EXPECT_EQ(award->agent_id, 2u);
    EXPECT_EQ(award->value, rows[1].stats.longest_pass.value);
    EXPECT_EQ(award->moment, rows[1].stats.longest_pass);
}

TEST(PickAwardsLongestPassTest, TheLongerOfTwoPassesWins) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
    rows[0].stats.longest_pass = highlight(2'000'000'000, 10);
    rows[1].stats.longest_pass = highlight(900'000'000, 5);
    auto const award = awardOf(pickAwards(ModeKind::k_ctf, rows), AwardKind::k_longest_pass);
    ASSERT_TRUE(award);
    EXPECT_EQ(award->agent_id, 1u);
    EXPECT_EQ(award->value, 2'000'000'000);
}

TEST(PickAwardsLongestPassTest, EqualPassesGoToTheEarlierMoment) {
    std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
    rows[0].stats.longest_pass = highlight(1'000'000'000, 80);
    rows[1].stats.longest_pass = highlight(1'000'000'000, 30);
    auto const award = awardOf(pickAwards(ModeKind::k_ctf, rows), AwardKind::k_longest_pass);
    ASSERT_TRUE(award);
    EXPECT_EQ(award->agent_id, 2u);
}

TEST(PickAwardsLongestPassTest, NoOtherModeGivesIt) {
    std::vector<SummaryRow> rows{rowOf(1)};
    rows[0].stats.longest_pass = highlight(1'000'000'000);
    for (ModeKind const mode : k_all_mode_kinds) {
        if (mode == ModeKind::k_ctf) continue;
        EXPECT_FALSE(awardOf(pickAwards(mode, rows), AwardKind::k_longest_pass))
            << static_cast<int>(mode);
    }
}

// --- denial kinds ---------------------------------------------------------------------

constexpr std::array<std::pair<StatHighlight MatchStatsRow::*, AwardKind>, 2> k_denial_kinds = {{
    {&MatchStatsRow::closest_flag_denial, AwardKind::k_closest_flag_denial},
    {&MatchStatsRow::closest_clutch_return, AwardKind::k_closest_clutch_return},
}};

TEST(PickAwardsDenialTest, EveryModeGivesBothKindsAndTheSmallestMarginWins) {
    for (ModeKind const mode : k_all_mode_kinds) {
        for (auto const& [field, kind] : k_denial_kinds) {
            std::vector<SummaryRow> rows{rowOf(1), rowOf(2), rowOf(3)};
            rows[0].stats.*field = highlight(200'000'000);
            rows[1].stats.*field = highlight(50'000'000);
            auto const award = awardOf(pickAwards(mode, rows), kind);
            ASSERT_TRUE(award) << static_cast<int>(mode);
            EXPECT_EQ(award->agent_id, 2u) << static_cast<int>(mode);
            EXPECT_EQ(award->value, 50'000'000);
            EXPECT_EQ(award->moment, rows[1].stats.*field);
        }
    }
}

TEST(PickAwardsDenialTest, AZeroMarginQualifiesAndBeatsAnyPositiveOne) {
    for (auto const& [field, kind] : k_denial_kinds) {
        std::vector<SummaryRow> rows{rowOf(1), rowOf(2)};
        rows[0].stats.*field = highlight(10'000'000);
        rows[1].stats.*field = highlight(0);
        auto const award = awardOf(pickAwards(ModeKind::k_ctf, rows), kind);
        ASSERT_TRUE(award);
        EXPECT_EQ(award->agent_id, 2u);
        EXPECT_EQ(award->value, 0);
    }
}

TEST(PickAwardsDenialTest, ATieGoesToTheEarlierMomentThenTheLowerId) {
    for (auto const& [field, kind] : k_denial_kinds) {
        std::vector<SummaryRow> rows{rowOf(1), rowOf(2), rowOf(3)};
        rows[0].stats.*field = highlight(100, 50);
        rows[1].stats.*field = highlight(100, 20);
        rows[2].stats.*field = highlight(100, 20);
        auto const award = awardOf(pickAwards(ModeKind::k_ffa, rows), kind);
        ASSERT_TRUE(award);
        EXPECT_EQ(award->agent_id, 2u);
    }
}

TEST(PickAwardsDenialTest, NoRowWithTheHighlightGivesNoAwardOfThatKind) {
    std::vector<SummaryRow> rows{rowOf(1)};
    rows[0].stats.closest_flag_denial = highlight(0);
    for (ModeKind const mode : k_all_mode_kinds) {
        auto const awards = pickAwards(mode, rows);
        EXPECT_TRUE(awardOf(awards, AwardKind::k_closest_flag_denial));
        EXPECT_FALSE(awardOf(awards, AwardKind::k_closest_clutch_return));
    }
}

}  // namespace
}  // namespace unbound
