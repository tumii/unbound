/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_agent.hpp"

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/duel_spawn.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/round_roster.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

PlayerState agentWithId(std::uint64_t id) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    return agent;
}

TEST(WorldHasAgentTest, IsTrueForAPresentId) {
    WorldState world;
    world.agents.push_back(agentWithId(2));
    world.agents.push_back(agentWithId(9));
    EXPECT_TRUE(worldHasAgent(world, 9));
    EXPECT_TRUE(worldHasAgent(world, 2));
}

TEST(WorldHasAgentTest, IsFalseForAnAbsentId) {
    WorldState world;
    world.agents.push_back(agentWithId(2));
    EXPECT_FALSE(worldHasAgent(world, 9));
}

TEST(WorldHasAgentTest, IsFalseForAnEmptyWorld) { EXPECT_FALSE(worldHasAgent(WorldState{}, 0)); }

// The first mode whose life kind is (or is not) round-based, chosen by rulesFor, not by name.
std::optional<ModeKind> firstModeWhere(bool round_based) {
    for (ModeKind const kind : k_all_mode_kinds) {
        if ((rulesFor(kind).life == LifeKind::k_round_based) == round_based) return kind;
    }
    return std::nullopt;
}

void expectFieldsCarryOver(ModeKind mode, bool round_based) {
    MatchStateData state;
    state.mode = mode;
    state.phase = MatchPhase::k_warmup;
    state.round_index = 7;
    ui::DuelSpawnState const a = duelSpawnState(state, 2, /*has_body=*/true,
                                                /*has_confirmed_spawn=*/false);
    EXPECT_EQ(a.round_based, round_based);
    EXPECT_EQ(a.team_id, 2);
    EXPECT_TRUE(a.has_body);
    EXPECT_EQ(a.phase, MatchPhase::k_warmup);
    EXPECT_EQ(a.round_index, 7u);
    EXPECT_FALSE(a.has_confirmed_spawn);

    state.phase = MatchPhase::k_live;
    state.round_index = 0;
    ui::DuelSpawnState const b = duelSpawnState(state, 0, /*has_body=*/false,
                                                /*has_confirmed_spawn=*/true);
    EXPECT_EQ(b.round_based, round_based);
    EXPECT_EQ(b.team_id, 0);
    EXPECT_FALSE(b.has_body);
    EXPECT_EQ(b.phase, MatchPhase::k_live);
    EXPECT_EQ(b.round_index, 0u);
    EXPECT_TRUE(b.has_confirmed_spawn);
}

TEST(DuelSpawnStateTest, ARoundBasedModeCarriesEveryFieldAndIsRoundBased) {
    std::optional<ModeKind> const mode = firstModeWhere(true);
    ASSERT_TRUE(mode.has_value()) << "test setup: some mode must be round-based";
    expectFieldsCarryOver(*mode, true);
}

TEST(DuelSpawnStateTest, ANonRoundBasedModeCarriesEveryFieldAndIsNotRoundBased) {
    std::optional<ModeKind> const mode = firstModeWhere(false);
    ASSERT_TRUE(mode.has_value()) << "test setup: some mode must not be round-based";
    expectFieldsCarryOver(*mode, false);
}

bool flagFor(ModeKind mode, MatchPhase phase) {
    MatchStateData state;
    state.mode = mode;
    state.phase = phase;
    return duelSpawnState(state, 1, /*has_body=*/false, /*has_confirmed_spawn=*/true)
        .shootout_round_running;
}

TEST(DuelSpawnStateTest, AShootoutRoundRunsInLiveAndIntermissionButNotWarmup) {
    EXPECT_TRUE(flagFor(ModeKind::k_shootout, MatchPhase::k_live));
    EXPECT_TRUE(flagFor(ModeKind::k_shootout, MatchPhase::k_intermission));
    EXPECT_FALSE(flagFor(ModeKind::k_shootout, MatchPhase::k_warmup));
    EXPECT_FALSE(flagFor(ModeKind::k_duel, MatchPhase::k_intermission));
}

TEST(DuelSpawnStateTest, TheFlagIsTheSharedPredicateForEveryModeAndPhase) {
    for (ModeKind const kind : k_all_mode_kinds) {
        for (MatchPhase const phase :
             {MatchPhase::k_warmup, MatchPhase::k_live, MatchPhase::k_intermission}) {
            EXPECT_EQ(flagFor(kind, phase), shootoutRoundRunning(kind, phase))
                << int(kind) << "/" << int(phase);
        }
    }
}

// --- pickStillUsable ----------------------------------------------------------

struct Pick {
    double x_mm = 0.0;
    double y_mm = 0.0;
};
constexpr Pick k_home{-20'000.0, 0.0};
constexpr Pick k_side_base{0.0, 0.0};
constexpr Pick k_no_zone{0.0, 50'000.0};

// Team 1's home zone and the spawn zone of one flag zone, which nobody owns as authored.
GameMap sideBaseMap() {
    auto const area = [](Pick at, std::uint8_t team, std::int32_t zone_index) {
        SpawnZone z;
        z.footprint.shape = RegionShape::k_circle;
        z.footprint.center_x_mm = at.x_mm;
        z.footprint.center_y_mm = at.y_mm;
        z.footprint.radius_mm = 3000.0;
        z.team_id = team;
        z.zone_index = zone_index;
        return z;
    };
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapZone side;
    side.kind = MapZoneKind::k_flag;
    side.footprint = area(k_side_base, 0, 0).footprint;
    map.zones = {side};
    map.spawn_zones = {area(k_home, 1, k_spawn_zone_unlinked), area(k_side_base, 0, 0)};
    return map;
}

bool usable(std::vector<std::uint8_t> owners, std::uint8_t team, Pick at) {
    MatchStateData state;
    state.zone_owners = std::move(owners);
    return pickStillUsable(sideBaseMap(), state, team, at.x_mm, at.y_mm);
}

TEST(PickStillUsableTest, ASideBasePickIsUsableForItsOwnerOnly) {
    EXPECT_TRUE(usable({1}, 1, k_side_base));
    EXPECT_FALSE(usable({2}, 1, k_side_base)) << "the enemy has it";
    EXPECT_FALSE(usable({0}, 1, k_side_base)) << "nobody has it";
    EXPECT_FALSE(usable({k_zone_closed}, 1, k_side_base));
}

TEST(PickStillUsableTest, APickAtHomeOrInNoZoneIsUsableWhoeverOwnsTheSideBase) {
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_TRUE(usable({owner}, 1, k_home)) << int{owner};
        EXPECT_TRUE(usable({owner}, 1, k_no_zone)) << int{owner};
    }
}

TEST(PickStillUsableTest, AnOwnerListOfAnotherMapsSizeCountsAsTheAuthoredOwners) {
    EXPECT_FALSE(usable({}, 1, k_side_base));
    EXPECT_FALSE(usable({1, 1}, 1, k_side_base));
    EXPECT_TRUE(usable({}, 1, k_home));
    EXPECT_TRUE(usable({2, 2}, 1, k_home));
}

TEST(PickStillUsableTest, TeamZeroLosesOnlyAClosedSideBase) {
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_TRUE(usable({owner}, 0, k_side_base)) << int{owner};
    }
    EXPECT_TRUE(usable({}, 0, k_side_base));
    EXPECT_FALSE(usable({k_zone_closed}, 0, k_side_base));
}

// --- sessionBodilessKind ------------------------------------------------------

MatchStateData matchOf(ModeKind mode, MatchPhase phase) {
    MatchStateData state;
    state.mode = mode;
    state.phase = phase;
    return state;
}

// The \detail rule written out independently, to check the full grid against.
ui::BodilessKind expectedKind(MatchStateData const& state, std::uint8_t team, bool has_id,
                              bool has_body, bool by_choice) {
    if (team == k_spectator_team && by_choice) return ui::BodilessKind::k_watching;
    if (has_id && !has_body && (team == 1 || team == 2) &&
        shootoutRoundRunning(state.mode, state.phase)) {
        return ui::BodilessKind::k_waiting_turn;
    }
    return ui::BodilessKind::k_owed;
}

TEST(SessionBodilessKindTest, AJoinerWithoutAnIdOnTeamOneInShootoutLiveIsOwed) {
    EXPECT_EQ(sessionBodilessKind(matchOf(ModeKind::k_shootout, MatchPhase::k_live), 1,
                                  /*has_id=*/false, /*has_body=*/false,
                                  /*watching_by_choice=*/false),
              ui::BodilessKind::k_owed);
}

TEST(SessionBodilessKindTest, ABodilessTeamTwoPlayerInShootoutIntermissionWaitsForItsTurn) {
    EXPECT_EQ(sessionBodilessKind(matchOf(ModeKind::k_shootout, MatchPhase::k_intermission), 2,
                                  /*has_id=*/true, /*has_body=*/false,
                                  /*watching_by_choice=*/false),
              ui::BodilessKind::k_waiting_turn);
}

TEST(SessionBodilessKindTest, TheSamePlayerInShootoutWarmupIsOwed) {
    EXPECT_EQ(sessionBodilessKind(matchOf(ModeKind::k_shootout, MatchPhase::k_warmup), 2,
                                  /*has_id=*/true, /*has_body=*/false,
                                  /*watching_by_choice=*/false),
              ui::BodilessKind::k_owed);
}

TEST(SessionBodilessKindTest, ASpectatorWatchingByChoiceInShootoutLiveIsWatching) {
    EXPECT_EQ(sessionBodilessKind(matchOf(ModeKind::k_shootout, MatchPhase::k_live),
                                  k_spectator_team, /*has_id=*/true, /*has_body=*/false,
                                  /*watching_by_choice=*/true),
              ui::BodilessKind::k_watching);
}

TEST(SessionBodilessKindTest, ABodyIsNeverWaitingForItsTurn) {
    EXPECT_EQ(sessionBodilessKind(matchOf(ModeKind::k_shootout, MatchPhase::k_live), 1,
                                  /*has_id=*/true, /*has_body=*/true,
                                  /*watching_by_choice=*/false),
              ui::BodilessKind::k_owed);
}

TEST(SessionBodilessKindTest, FollowsItsDetailOverTheWholeGrid) {
    MatchStateData const states[] = {
        matchOf(ModeKind::k_shootout, MatchPhase::k_live),
        matchOf(ModeKind::k_shootout, MatchPhase::k_intermission),
        matchOf(ModeKind::k_shootout, MatchPhase::k_warmup),
        matchOf(ModeKind::k_duel, MatchPhase::k_intermission),
        matchOf(ModeKind::k_tdm, MatchPhase::k_live),
    };
    for (MatchStateData const& state : states) {
        for (std::uint8_t const team : {k_spectator_team, std::uint8_t{1}, std::uint8_t{0}}) {
            for (bool const by_choice : {false, true}) {
                for (bool const has_id : {false, true}) {
                    for (bool const has_body : {false, true}) {
                        EXPECT_EQ(sessionBodilessKind(state, team, has_id, has_body, by_choice),
                                  expectedKind(state, team, has_id, has_body, by_choice))
                            << "mode " << int(state.mode) << " phase " << int(state.phase)
                            << " team " << int(team) << " by_choice " << by_choice << " has_id "
                            << has_id << " has_body " << has_body;
                    }
                }
            }
        }
    }
}

TEST(ToAgentIdentityTest, CarriesNameUidAndAgentId) {
    PlayerIdentity identity;
    identity.name = "pilot";
    identity.uid = 0x1234'5678'9abc'def0ULL;
    AgentIdentity const got = toAgentIdentity(identity, 42);
    EXPECT_EQ(got.name, "pilot");
    EXPECT_EQ(got.uid, identity.uid);
    EXPECT_EQ(got.agent_id, 42u);
}

TEST(ToAgentIdentityTest, EachColourChannelIsTheByteCastWithOpaqueAlpha) {
    PlayerIdentity identity;
    identity.color_r = 0;
    identity.color_g = 128;
    identity.color_b = 255;
    identity.effect_r = 255;
    identity.effect_g = 7;
    identity.effect_b = 0;
    AgentIdentity const got = toAgentIdentity(identity, 1);
    EXPECT_EQ(got.body_color.r, 0);
    EXPECT_EQ(got.body_color.g, 128);
    EXPECT_EQ(got.body_color.b, 255);
    EXPECT_EQ(got.body_color.a, 255);
    EXPECT_EQ(got.effect_color.r, 255);
    EXPECT_EQ(got.effect_color.g, 7);
    EXPECT_EQ(got.effect_color.b, 0);
    EXPECT_EQ(got.effect_color.a, 255);
}

TEST(ToAgentIdentityTest, CopiesEachGender) {
    for (Gender const gender : {Gender::k_female, Gender::k_male}) {
        PlayerIdentity identity;
        identity.name = "pilot";
        identity.color_r = 10;
        identity.effect_b = 200;
        identity.uid = 99;
        identity.gender = gender;
        AgentIdentity const got = toAgentIdentity(identity, 5);
        EXPECT_EQ(got.gender, gender) << int(gender);
        EXPECT_EQ(got.name, "pilot");
        EXPECT_EQ(got.body_color.r, 10);
        EXPECT_EQ(got.body_color.a, 255);
        EXPECT_EQ(got.effect_color.b, 200);
        EXPECT_EQ(got.effect_color.a, 255);
        EXPECT_EQ(got.uid, 99u);
        EXPECT_EQ(got.agent_id, 5u);
    }
}

// The config -> identity -> player-info path the app takes for the local player.
TEST(GenderSettingSmokeTest, AFemaleConfigReachesThePlayerInfoWire) {
    DomainParseResult const parsed =
        parseGameConfigDomain(ConfigSection::k_game, "player_gender = female\n");
    ASSERT_TRUE(parsed.warnings.empty());
    PlayerIdentity identity;
    identity.name = parsed.config.player_name;
    identity.gender = genderFromName(parsed.config.player_gender).value_or(Gender::k_male);
    AgentIdentity const decoded = decodePlayerInfo(encodePlayerInfo(toAgentIdentity(identity, 7)));
    EXPECT_EQ(decoded.gender, Gender::k_female);
}

}  // namespace
}  // namespace unbound
