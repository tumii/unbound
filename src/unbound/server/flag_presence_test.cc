// flagScoringOn and seededFlags, from flag_presence.hpp's Doxygen: the predicate over every scoring
// kind and the flag numbers' boundaries, the presets read through k_mode_presets, and the team-0
// filter over a map's stands.
#include "src/unbound/server/flag_presence.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/flag.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::array<ScoringKind, 5> k_all_scorings{ScoringKind::k_none, ScoringKind::k_kills,
                                                    ScoringKind::k_rounds, ScoringKind::k_captures,
                                                    ScoringKind::k_lives};

ModeRules rulesWith(ScoringKind scoring, std::uint32_t holder, std::uint32_t others,
                    std::uint32_t hold, std::uint8_t teams) {
    ModeRules r;
    r.scoring = scoring;
    r.flag_kill_holder = holder;
    r.flag_kill_others = others;
    r.flag_hold_score = hold;
    r.team_count = teams;
    return r;
}

TEST(FlagScoringOnTest, UnequalMultipliersTurnItOnUnderKillsAndLives) {
    for (ScoringKind const s : {ScoringKind::k_kills, ScoringKind::k_lives}) {
        for (std::uint8_t const teams : {std::uint8_t{0}, std::uint8_t{2}}) {
            EXPECT_TRUE(flagScoringOn(rulesWith(s, 2, 1, 0, teams)));
            EXPECT_TRUE(flagScoringOn(rulesWith(s, 1, 2, 0, teams)));
            EXPECT_TRUE(flagScoringOn(rulesWith(s, 10, 0, 0, teams)));
        }
    }
}

TEST(FlagScoringOnTest, MultiplierBoundaryIsEquality) {
    for (ScoringKind const s : {ScoringKind::k_kills, ScoringKind::k_lives}) {
        EXPECT_FALSE(flagScoringOn(rulesWith(s, 5, 5, 0, 2)));
        EXPECT_TRUE(flagScoringOn(rulesWith(s, 6, 5, 0, 2)));
        EXPECT_TRUE(flagScoringOn(rulesWith(s, 4, 5, 0, 2)));
    }
}

TEST(FlagScoringOnTest, TeamlessKillsWithHoldScoreTurnsItOn) {
    EXPECT_FALSE(flagScoringOn(rulesWith(ScoringKind::k_kills, 1, 1, 0, 0)));
    EXPECT_TRUE(flagScoringOn(rulesWith(ScoringKind::k_kills, 1, 1, 1, 0)));
}

TEST(FlagScoringOnTest, HoldScoreAloneCountsOnlyForTeamlessKills) {
    EXPECT_FALSE(flagScoringOn(rulesWith(ScoringKind::k_kills, 1, 1, 1, 2)));
    EXPECT_FALSE(flagScoringOn(rulesWith(ScoringKind::k_lives, 1, 1, 1, 2)));
    EXPECT_FALSE(flagScoringOn(rulesWith(ScoringKind::k_lives, 1, 1, 1, 0)));
}

TEST(FlagScoringOnTest, OtherScoringKindsAreOffWhateverTheFlagNumbers) {
    for (ScoringKind const s :
         {ScoringKind::k_none, ScoringKind::k_rounds, ScoringKind::k_captures}) {
        EXPECT_FALSE(flagScoringOn(rulesWith(s, 10, 0, 0, 2)));
        EXPECT_FALSE(flagScoringOn(rulesWith(s, 10, 0, 1, 0)));
        EXPECT_FALSE(flagScoringOn(rulesWith(s, 1, 1, 1, 0)));
    }
}

// The full cross product of the plan's classes, against the Doxygen's two clauses.
TEST(FlagScoringOnTest, EveryClassCombinationFollowsTheDocumentedRule) {
    for (ScoringKind const s : k_all_scorings) {
        for (std::uint32_t const others : {1u, 2u}) {
            for (std::uint32_t const hold : {0u, 1u}) {
                for (std::uint8_t const teams : {std::uint8_t{0}, std::uint8_t{2}}) {
                    ModeRules const r = rulesWith(s, 1, others, hold, teams);
                    bool const multiplier =
                        (s == ScoringKind::k_kills || s == ScoringKind::k_lives) && others != 1;
                    bool const hold_score = s == ScoringKind::k_kills && teams == 0 && hold > 0;
                    EXPECT_EQ(flagScoringOn(r), multiplier || hold_score)
                        << static_cast<int>(s) << " others " << others << " hold " << hold
                        << " teams " << static_cast<int>(teams);
                }
            }
        }
    }
}

TEST(FlagScoringOnTest, BothPresetsAreOn) {
    for (ModePreset const& preset : k_mode_presets) {
        EXPECT_TRUE(flagScoringOn(withModePreset(rulesFor(preset.kind), preset))) << preset.name;
    }
}

TEST(FlagScoringOnTest, EveryPlainModeAndDefaultRulesAreOff) {
    for (ModeKind const kind : k_all_mode_kinds) {
        EXPECT_FALSE(flagScoringOn(rulesFor(kind))) << modeName(kind);
    }
    EXPECT_FALSE(flagScoringOn(ModeRules{}));
}

MapObjective standOf(std::uint8_t team, double x_mm) {
    MapObjective o;
    o.kind = ObjectiveKind::k_flag_stand;
    o.team_id = team;
    o.x_mm = x_mm;
    return o;
}

void expectSameHomeFlag(FlagState const& got, FlagState const& want) {
    EXPECT_EQ(got.spawn.team_id, want.spawn.team_id);
    EXPECT_QUANTITY_EQ(got.spawn.stand.x, want.spawn.stand.x);
    EXPECT_QUANTITY_EQ(got.spawn.stand.y, want.spawn.stand.y);
    EXPECT_QUANTITY_EQ(got.spawn.stand.z, want.spawn.stand.z);
    EXPECT_EQ(got.live.phase, FlagPhase::k_home);
}

ModeRules onRules() { return rulesWith(ScoringKind::k_kills, 2, 1, 0, 0); }
ModeRules offRules() { return ModeRules{}; }

TEST(SeededFlagsTest, ScoringOnKeepsEveryFlagInInitialFlagsOrder) {
    GameMap map;
    map.objectives = {standOf(1, -3000.0), standOf(0, 0.0), standOf(2, 3000.0)};
    std::vector<FlagState> const all = initialFlags(map);
    ASSERT_EQ(all.size(), 3u);

    std::vector<FlagState> const seeded = seededFlags(map, onRules());
    ASSERT_EQ(seeded.size(), all.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        SCOPED_TRACE(i);
        expectSameHomeFlag(seeded[i], all[i]);
    }
}

TEST(SeededFlagsTest, ScoringOffDropsOnlyTheTeamZeroFlag) {
    GameMap map;
    map.objectives = {standOf(1, -3000.0), standOf(0, 0.0), standOf(2, 3000.0)};
    std::vector<FlagState> const all = initialFlags(map);

    std::vector<FlagState> const seeded = seededFlags(map, offRules());
    ASSERT_EQ(seeded.size(), 2u);
    expectSameHomeFlag(seeded[0], all[0]);
    expectSameHomeFlag(seeded[1], all[2]);
    EXPECT_EQ(seeded[0].spawn.team_id, 1);
    EXPECT_EQ(seeded[1].spawn.team_id, 2);
}

TEST(SeededFlagsTest, OnlyTeamZeroStandsUnderOffRulesGiveNoFlags) {
    GameMap map;
    map.objectives = {standOf(0, -1000.0), standOf(0, 1000.0)};
    EXPECT_TRUE(seededFlags(map, offRules()).empty());
    EXPECT_EQ(seededFlags(map, onRules()).size(), 2u);
}

TEST(SeededFlagsTest, AMapWithoutStandsGivesNoFlags) {
    GameMap const map;
    EXPECT_TRUE(seededFlags(map, onRules()).empty());
    EXPECT_TRUE(seededFlags(map, offRules()).empty());
}

}  // namespace
}  // namespace unbound
