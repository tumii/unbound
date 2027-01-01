/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// flagScoringOn and seededFlags, from flag_presence.hpp's Doxygen: the predicate over every scoring
// kind and the flag numbers' boundaries, the presets read through k_mode_presets, and the team-0
// filter over a map's stands, and the ftdm preset on the baked ubd_cave (one home flag at its
// stand).
#include "src/unbound/server/flag_presence.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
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

TEST(SeededFlagsTest, ScoringOnKeepsOnlyTheTeamZeroFlag) {
    GameMap map;
    map.objectives = {standOf(1, -3000.0), standOf(0, 0.0), standOf(2, 3000.0)};
    std::vector<FlagState> const all = initialFlags(map);
    ASSERT_EQ(all.size(), 3u);

    std::vector<FlagState> const seeded = seededFlags(map, onRules());
    ASSERT_EQ(seeded.size(), 1u);
    expectSameHomeFlag(seeded[0], all[1]);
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

// --- flagModeNeed -------------------------------------------------------------------------

TEST(FlagModeNeedTest, PlainModesNeedTwoFlagsForCtfAndSliceWarsAndNoneOtherwise) {
    for (ModeKind const kind : k_all_mode_kinds) {
        FlagModeNeed const want = (kind == ModeKind::k_ctf || kind == ModeKind::k_slice_wars)
                                      ? FlagModeNeed::k_two_flag
                                      : FlagModeNeed::k_none;
        EXPECT_EQ(flagModeNeed(rulesFor(kind)), want) << modeName(kind);
    }
}

TEST(FlagModeNeedTest, EveryPresetNeedsOneFlag) {
    for (ModePreset const& preset : k_mode_presets) {
        EXPECT_EQ(flagModeNeed(withModePreset(rulesFor(preset.kind), preset)),
                  FlagModeNeed::k_one_flag)
            << preset.name;
    }
}

TEST(FlagModeNeedTest, TheKindWinsOverFlagScoring) {
    for (ModeKind const kind : {ModeKind::k_ctf, ModeKind::k_slice_wars}) {
        ModeRules r = rulesFor(kind);
        r.scoring = ScoringKind::k_kills;
        r.flag_kill_holder = 3;
        r.flag_kill_others = 1;
        ASSERT_TRUE(flagScoringOn(r));
        EXPECT_EQ(flagModeNeed(r), FlagModeNeed::k_two_flag) << modeName(kind);
    }
}

TEST(FlagModeNeedTest, TdmWithEqualMultipliersNeedsNone) {
    ModeRules r = rulesFor(ModeKind::k_tdm);
    r.flag_kill_holder = 4;
    r.flag_kill_others = 4;
    EXPECT_EQ(flagModeNeed(r), FlagModeNeed::k_none);
}

TEST(FlagModeNeedTest, FlagScoringOnANonFlagKindNeedsOneFlag) {
    ModeRules r = rulesFor(ModeKind::k_tdm);
    r.scoring = ScoringKind::k_kills;
    r.flag_kill_holder = 2;
    r.flag_kill_others = 1;
    ASSERT_TRUE(flagScoringOn(r));
    EXPECT_EQ(flagModeNeed(r), FlagModeNeed::k_one_flag);
}

// --- flagSeedFor --------------------------------------------------------------------------

TEST(FlagSeedForTest, RoamKeepsTheNumberedFlagsWithAndWithoutTeams) {
    for (std::uint8_t const teams : {std::uint8_t{0}, std::uint8_t{2}}) {
        ModeRules r = rulesFor(ModeKind::k_roam);
        r.team_count = teams;
        ASSERT_EQ(flagModeNeed(r), FlagModeNeed::k_none);
        EXPECT_EQ(flagSeedFor(r), FlagSeed::k_numbered) << static_cast<int>(teams);
    }
}

TEST(FlagSeedForTest, FlaglessPlainModesSeedNone) {
    for (ModeKind const kind :
         {ModeKind::k_duel, ModeKind::k_shootout, ModeKind::k_ffa, ModeKind::k_tdm}) {
        EXPECT_EQ(flagSeedFor(rulesFor(kind)), FlagSeed::k_none) << modeName(kind);
    }
}

TEST(FlagSeedForTest, TwoFlagModesSeedNumbered) {
    for (ModeKind const kind : {ModeKind::k_ctf, ModeKind::k_slice_wars}) {
        EXPECT_EQ(flagSeedFor(rulesFor(kind)), FlagSeed::k_numbered) << modeName(kind);
    }
}

TEST(FlagSeedForTest, PresetsSeedTheMercFlag) {
    for (ModePreset const& preset : k_mode_presets) {
        EXPECT_EQ(flagSeedFor(withModePreset(rulesFor(preset.kind), preset)), FlagSeed::k_merc)
            << preset.name;
    }
}

TEST(FlagSeedForTest, EveryRuleSeedFollowsItsNeed) {
    for (ModeKind const kind : k_all_mode_kinds) {
        ModeRules const r = rulesFor(kind);
        FlagSeed const want = flagModeNeed(r) == FlagModeNeed::k_two_flag   ? FlagSeed::k_numbered
                              : flagModeNeed(r) == FlagModeNeed::k_one_flag ? FlagSeed::k_merc
                              : kind == ModeKind::k_roam                    ? FlagSeed::k_numbered
                                                                            : FlagSeed::k_none;
        EXPECT_EQ(flagSeedFor(r), want) << modeName(kind);
    }
}

// --- seededFlags per mode -----------------------------------------------------------------

// Stands for teams 2, 0 and 1, in that (unsorted) objective order.
GameMap threeStandMap() {
    GameMap map;
    map.objectives = {standOf(2, 3000.0), standOf(0, 0.0), standOf(1, -3000.0)};
    return map;
}

ModeRules rabbitRules() {
    ModePreset const* preset = findModePreset("rabbit");
    EXPECT_NE(preset, nullptr);
    return preset == nullptr ? ModeRules{} : withModePreset(rulesFor(preset->kind), *preset);
}

std::vector<std::uint8_t> teamsOf(std::vector<FlagState> const& flags) {
    std::vector<std::uint8_t> teams;
    for (FlagState const& f : flags) teams.push_back(f.spawn.team_id);
    return teams;
}

TEST(SeededFlagsTest, CtfSeedsTheNumberedFlagsInObjectiveOrder) {
    GameMap const map = threeStandMap();
    std::vector<FlagState> const all = initialFlags(map);
    ASSERT_EQ(teamsOf(all), (std::vector<std::uint8_t>{2, 0, 1}));
    std::vector<FlagState> const seeded = seededFlags(map, rulesFor(ModeKind::k_ctf));
    ASSERT_EQ(teamsOf(seeded), (std::vector<std::uint8_t>{2, 1}));
    expectSameHomeFlag(seeded[0], all[0]);
    expectSameHomeFlag(seeded[1], all[2]);
}

TEST(SeededFlagsTest, RabbitSeedsOnlyTheTeamZeroFlag) {
    GameMap const map = threeStandMap();
    std::vector<FlagState> const seeded = seededFlags(map, rabbitRules());
    ASSERT_EQ(teamsOf(seeded), (std::vector<std::uint8_t>{0}));
    expectSameHomeFlag(seeded[0], initialFlags(map)[1]);
}

TEST(SeededFlagsTest, RoamSeedsTheNumberedFlags) {
    GameMap const map = threeStandMap();
    EXPECT_EQ(teamsOf(seededFlags(map, rulesFor(ModeKind::k_roam))),
              (std::vector<std::uint8_t>{2, 1}));
}

TEST(SeededFlagsTest, DuelSeedsNoFlags) {
    EXPECT_TRUE(seededFlags(threeStandMap(), rulesFor(ModeKind::k_duel)).empty());
}

TEST(SeededFlagsTest, AMapWithoutStandsGivesNoFlagsForEveryMode) {
    GameMap const map;
    for (ModeKind const kind : k_all_mode_kinds) {
        EXPECT_TRUE(seededFlags(map, rulesFor(kind)).empty()) << modeName(kind);
    }
    EXPECT_TRUE(seededFlags(map, rabbitRules()).empty());
}

TEST(SeededFlagsTest, TheMapsFlagModesAreNotConsulted) {
    GameMap map = threeStandMap();
    map.flag_modes = MapFlagModes{.one_flag = false, .two_flag = false};
    EXPECT_EQ(teamsOf(seededFlags(map, rulesFor(ModeKind::k_ctf))),
              (std::vector<std::uint8_t>{2, 1}));
    EXPECT_EQ(teamsOf(seededFlags(map, rabbitRules())), (std::vector<std::uint8_t>{0}));
}

// --- zone flags ---------------------------------------------------------------------------

// Every mode of k_all_mode_kinds and every preset, by name.
std::vector<std::pair<std::string, ModeRules>> everyMode() {
    std::vector<std::pair<std::string, ModeRules>> modes;
    for (ModeKind const kind : k_all_mode_kinds) {
        modes.emplace_back(std::string(modeName(kind)), rulesFor(kind));
    }
    for (ModePreset const& preset : k_mode_presets) {
        modes.emplace_back(std::string(preset.name), withModePreset(rulesFor(preset.kind), preset));
    }
    return modes;
}

// threeStandMap plus a team-0 stand linked to zone 0, second among the objectives.
GameMap linkedStandMap() {
    GameMap map = threeStandMap();
    map.zones.resize(1);
    map.zones[0].kind = MapZoneKind::k_flag;
    MapObjective linked = standOf(0, 9000.0);
    linked.zone_index = 0;
    map.objectives.insert(map.objectives.begin() + 1, linked);
    return map;
}

// Team and zone of each flag, in order.
std::vector<std::pair<int, std::int32_t>> teamsAndZones(std::vector<FlagState> const& flags) {
    std::vector<std::pair<int, std::int32_t>> out;
    for (FlagState const& f : flags) out.emplace_back(f.spawn.team_id, f.spawn.zone_index);
    return out;
}

TEST(SeedsZoneFlagsTest, OnlyCtfPutsTheZonesFlagsInPlay) {
    for (auto const& [name, rules] : everyMode()) {
        EXPECT_EQ(seedsZoneFlags(rules), name == modeName(ModeKind::k_ctf)) << name;
    }
}

TEST(SeededFlagsTest, EachModeKeepsItsOwnFlagsOfAMapWithALinkedStandInObjectiveOrder) {
    using Flags = std::vector<std::pair<int, std::int32_t>>;
    GameMap const map = linkedStandMap();
    for (auto const& [name, rules] : everyMode()) {
        SCOPED_TRACE(name);
        Flags want;
        if (name == "ctf") {
            want = {{2, k_flag_no_zone}, {0, 0}, {1, k_flag_no_zone}};
        } else if (name == "slice_wars" || name == "roam") {
            want = {{2, k_flag_no_zone}, {1, k_flag_no_zone}};
        } else if (name == "rabbit" || name == "ftdm") {
            want = {{0, k_flag_no_zone}};
        }
        std::vector<FlagState> const seeded = seededFlags(map, rules);
        EXPECT_EQ(teamsAndZones(seeded), want);
        for (FlagState const& f : seeded) {
            EXPECT_EQ(f.live.phase, FlagPhase::k_home);
            EXPECT_EQ(f.live.owner_team, 0);
        }
    }
}

TEST(FlagSeedChangesTest, RoamAndCtfDifferOnlyOnAMapWithALinkedStand) {
    ModeRules const roam = rulesFor(ModeKind::k_roam);
    ModeRules const ctf = rulesFor(ModeKind::k_ctf);
    EXPECT_TRUE(flagSeedChanges(linkedStandMap(), roam, ctf));
    EXPECT_FALSE(flagSeedChanges(threeStandMap(), roam, ctf));
}

TEST(FlagSeedChangesTest, TheSameModeNeverChangesAndCtfToRabbitAlwaysDoes) {
    ModeRules const ctf = rulesFor(ModeKind::k_ctf);
    for (GameMap const& map : {linkedStandMap(), threeStandMap(), GameMap{}}) {
        EXPECT_FALSE(flagSeedChanges(map, ctf, ctf));
        EXPECT_TRUE(flagSeedChanges(map, ctf, rabbitRules()));
        EXPECT_FALSE(flagSeedChanges(map, rulesFor(ModeKind::k_tdm), rulesFor(ModeKind::k_duel)));
    }
}

TEST(FlagSeedChangesTest, EveryPairIsSymmetricAndTellsWhetherOtherStandsAreKept) {
    GameMap const linked = linkedStandMap();
    GameMap const unlinked = threeStandMap();
    for (auto const& [from_name, from] : everyMode()) {
        for (auto const& [to_name, to] : everyMode()) {
            SCOPED_TRACE(::testing::Message() << from_name << " -> " << to_name);
            EXPECT_EQ(flagSeedChanges(linked, from, to), flagSeedChanges(linked, to, from));
            EXPECT_EQ(
                flagSeedChanges(linked, from, to),
                teamsAndZones(seededFlags(linked, from)) != teamsAndZones(seededFlags(linked, to)));
            EXPECT_EQ(flagSeedChanges(unlinked, from, to), flagSeedFor(from) != flagSeedFor(to));
        }
    }
}

// --- smoke: the ftdm preset on ubd_cave ---------------------------------------------------

TEST(FlagPresenceSmoke, FtdmPlaysOnUbdCaveWithOneHomeFlagAtTheTeamZeroStand) {
    ModePreset const* preset = findModePreset("ftdm");
    ASSERT_NE(preset, nullptr);
    ModeRules const rules = withModePreset(rulesFor(preset->kind), *preset);
    GameMap const map = loadMap("maps/ubd_cave.map.ubd");
    EXPECT_EQ(flagModeRefusal(rules, "tdm", map.flag_modes, "ubd_cave"), std::nullopt);
    std::vector<FlagState> const all = initialFlags(map);
    auto const stand =
        std::ranges::find_if(all, [](FlagState const& f) { return f.spawn.team_id == 0; });
    ASSERT_NE(stand, all.end());
    std::vector<FlagState> const seeded = seededFlags(map, rules);
    ASSERT_EQ(seeded.size(), 1u);
    EXPECT_EQ(seeded[0].spawn.team_id, 0);
    expectSameHomeFlag(seeded[0], *stand);
}

}  // namespace
}  // namespace unbound
