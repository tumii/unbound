/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameServer's grab-call record (admitVoiceCall on a timed grab call, grabCallZero) from
// game_server.hpp's Doxygen, and the smoke: a capper who calls "grabbing in 5s" and grabs the
// enemy stand on time earns three times the stand-grab points of an uncalled grab. Agent A
// (team 1) is the capper, B (team 2) the enemy; positions are setup only.
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rate.hpp"
#include "unbound/game/voice_rules.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Kind = GameServer::VoiceAdmissionKind;

constexpr double k_enemy_stand_x_mm = 700'000.0;
constexpr std::int64_t k_ns_per_s = 1'000'000'000;

constexpr VoiceCall grabTime(std::uint8_t step) {
    return VoiceCall{VoiceLineId::k_grab_time, VoiceAudience::k_team,  VoicePlacement::k_radio,
                     VoiceDirection::k_none,   VoiceDirection::k_none, step};
}
constexpr VoiceCall k_grab_exit_west_1{VoiceLineId::k_grab_exit, VoiceAudience::k_team,
                                       VoicePlacement::k_radio,  VoiceDirection::k_west,
                                       VoiceDirection::k_none,   1};
constexpr VoiceCall k_shazbot{VoiceLineId::k_shazbot, VoiceAudience::k_all,
                              VoicePlacement::k_radio};

// The zero a call admitted now announces: the tick plus voiceGrabCallSeconds(call).
TickPoint zeroOf(GameServer const& server, VoiceCall const& call) {
    std::optional<std::int64_t> const seconds = voiceGrabCallSeconds(call);
    EXPECT_TRUE(seconds.has_value());
    return server.state().tick + fromNanos(seconds.value_or(0) * k_ns_per_s);
}

GameMap ctfMap() {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -600'000.0, 0.0, 0.0});
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 2, k_enemy_stand_x_mm, 0.0, 0.0});
    return map;
}

// A CTF server with capper A (team 1) and enemy B (team 2), before its first tick.
struct CtfRig {
    GameServer server{ctfMap(), Slice{}, 1024};
    std::uint64_t a = 0;
    std::uint64_t b = 0;

    explicit CtfRig(std::uint32_t warmup_s = 0, PlayerRole a_role = PlayerRole::k_capper) {
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        rules.warmup_s = warmup_s;
        rules.time_limit_s = 0;
        rules.score_limit = 0;
        server.setModeRules(rules);
        a = server.addAgent(makeAgent(20'000.0, 0.0, 0));
        b = server.addAgent(makeAgent(23'000.0, 0.0, 0));
        EXPECT_TRUE(server.assignTeam(a, 1));
        EXPECT_TRUE(server.assignTeam(b, 2));
        EXPECT_TRUE(server.setAgentRole(a, a_role));
        EXPECT_TRUE(server.setAgentRole(b, PlayerRole::k_defense));
    }

    bool goLive() {
        for (int t = 0; t < 4'000 && server.match().phase != MatchPhase::k_live; ++t) {
            server.tick();
        }
        return server.match().phase == MatchPhase::k_live;
    }

    void ticks(int n) {
        for (int i = 0; i < n; ++i) server.tick();
    }
};

TEST(GameServerGrabCallTest, NoCallMeansNoZero) {
    CtfRig rig;
    ASSERT_TRUE(rig.goLive());
    EXPECT_FALSE(rig.server.grabCallZero(rig.a).has_value());
}

TEST(GameServerGrabCallTest, ATimedGrabCallRecordsTheTickPlusItsSeconds) {
    CtfRig rig;
    ASSERT_TRUE(rig.goLive());
    TickPoint const want = zeroOf(rig.server, grabTime(2));
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(2)).kind, Kind::k_said);
    EXPECT_EQ(rig.server.grabCallZero(rig.a), want);
    EXPECT_EQ(*rig.server.grabCallZero(rig.a) - rig.server.state().tick, fromNanos(10 * k_ns_per_s))
        << "step 2 is ten seconds";
    EXPECT_FALSE(rig.server.grabCallZero(rig.b).has_value()) << "only the speaker's own";
}

TEST(GameServerGrabCallTest, ALaterTimedGrabCallReplacesTheEarlierOne) {
    CtfRig rig;
    ASSERT_TRUE(rig.goLive());
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(2)).kind, Kind::k_said);
    rig.ticks(3);
    TickPoint const want = zeroOf(rig.server, k_grab_exit_west_1);
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, k_grab_exit_west_1).kind, Kind::k_said);
    EXPECT_EQ(rig.server.grabCallZero(rig.a), want);
}

TEST(GameServerGrabCallTest, UntimedAndNonGrabCallsLeaveTheZero) {
    CtfRig rig;
    ASSERT_TRUE(rig.goLive());
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(2)).kind, Kind::k_said);
    std::optional<TickPoint> const zero = rig.server.grabCallZero(rig.a);
    ASSERT_TRUE(zero.has_value());
    rig.ticks(3);
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(0)).kind, Kind::k_said);
    EXPECT_EQ(rig.server.grabCallZero(rig.a), zero) << "time_step 0";
    VoiceCall incoming = grabTime(1);
    incoming.line = VoiceLineId::k_capper_incoming;
    (void)rig.server.admitVoiceCall(rig.a, incoming);
    EXPECT_EQ(rig.server.grabCallZero(rig.a), zero) << "k_capper_incoming";
}

TEST(GameServerGrabCallTest, ARateLimitedTimedGrabCallRecordsNothing) {
    CtfRig rig;
    ASSERT_TRUE(rig.goLive());
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(2)).kind, Kind::k_said);
    std::optional<TickPoint> const zero = rig.server.grabCallZero(rig.a);
    rig.ticks(3);
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        (void)rig.server.admitVoiceCall(rig.a, k_shazbot);
    }
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(1)).kind, Kind::k_rate_limited);
    EXPECT_EQ(rig.server.grabCallZero(rig.a), zero);
}

TEST(GameServerGrabCallTest, ARefusedTimedGrabCallRecordsNothing) {
    CtfRig rig(0, PlayerRole::k_offense);
    ASSERT_TRUE(rig.goLive());
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(2)).kind, Kind::k_refused);
    EXPECT_FALSE(rig.server.grabCallZero(rig.a).has_value());
}

TEST(GameServerGrabCallTest, ResetWorldEmptiesTheRecord) {
    CtfRig rig;
    ASSERT_TRUE(rig.goLive());
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(2)).kind, Kind::k_said);
    ASSERT_TRUE(rig.server.grabCallZero(rig.a).has_value());
    WorldState fresh;
    fresh.agents = {makeAgent(20'000.0, 0.0, rig.a)};
    rig.server.resetWorld(ctfMap(), fresh);
    EXPECT_FALSE(rig.server.grabCallZero(rig.a).has_value());
}

TEST(GameServerGrabCallTest, GoingLiveEmptiesAWarmupCall) {
    CtfRig rig(5);
    rig.server.tick();
    ASSERT_NE(rig.server.match().phase, MatchPhase::k_live) << "test setup: still in warmup";
    ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(1)).kind, Kind::k_said);
    ASSERT_TRUE(rig.server.grabCallZero(rig.a).has_value());
    (void)rig.server.forceReady();
    ASSERT_TRUE(rig.goLive());
    EXPECT_FALSE(rig.server.grabCallZero(rig.a).has_value());
}

// ctfMap with a flag zone and the stand of its flag.
GameMap zonedCtfMap() {
    GameMap map = ctfMap();
    map.zones.resize(1);
    map.zones[0].kind = MapZoneKind::k_flag;
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 0, 0.0, 0.0, 0.0, 0});
    return map;
}

TEST(GameServerGrabCallTest, GrabbingAZoneFlagKeepsTheZeroAndGrabbingTheEnemyFlagErasesIt) {
    for (bool const zone : {true, false}) {
        SCOPED_TRACE(zone);
        CtfRig rig;
        PlayerState a = makeAgent(20'000.0, 0.0, rig.a);
        a.spawn.team_id = 1;
        PlayerState b = makeAgent(23'000.0, 0.0, rig.b);
        b.spawn.team_id = 2;
        WorldState fresh;
        fresh.agents = {a, b};
        rig.server.resetWorld(zonedCtfMap(), fresh);
        ASSERT_TRUE(rig.goLive());
        ASSERT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(2)).kind, Kind::k_said);
        std::optional<TickPoint> const zero = rig.server.grabCallZero(rig.a);
        ASSERT_TRUE(zero.has_value());

        ASSERT_TRUE(
            rig.server.resetAgent(rig.a, makeAgent(zone ? 0.0 : k_enemy_stand_x_mm, 0.0, rig.a)));
        bool grabbed = false;
        for (int t = 0; t < 10 && !grabbed; ++t) {
            rig.server.tick();
            for (FlagEvent const& e : rig.server.events().flags) {
                grabbed |= e.kind == FlagEventKind::k_grabbed && e.agent == rig.a &&
                           e.flag_team == (zone ? 0 : 2);
            }
        }
        ASSERT_TRUE(grabbed) << "test setup: A must grab the flag";
        EXPECT_EQ(rig.server.grabCallZero(rig.a), zone ? zero : std::nullopt);
    }
}

// Smoke: A optionally calls "grabbing in 5s", the world steps 5 s, A is placed on the enemy
// stand and grabs. Returns the growth of A's match-table extra points over the grab.
std::int64_t grabPointsAfterCall(bool call, bool& zero_gone) {
    CtfRig rig;
    EXPECT_TRUE(rig.goLive());
    if (call) {
        EXPECT_EQ(rig.server.admitVoiceCall(rig.a, grabTime(1)).kind, Kind::k_said);
    }
    std::int64_t const wait_until = toNanos(rig.server.state().tick) + 5 * k_ns_per_s;
    while (toNanos(rig.server.state().tick) < wait_until) rig.server.tick();
    auto const extra = [&] {
        auto const& rows = rig.server.matchStats().match.rows;
        auto const it = rows.find(rig.a);
        return it == rows.end() ? std::int64_t{0} : it->second.extra_points_milli;
    };
    std::int64_t const before = extra();
    EXPECT_TRUE(rig.server.resetAgent(rig.a, makeAgent(k_enemy_stand_x_mm, 0.0, rig.a)));
    bool grabbed = false;
    for (int t = 0; t < 10 && !grabbed; ++t) {
        rig.server.tick();
        for (FlagState const& f : rig.server.state().flags) {
            grabbed |= f.spawn.team_id == 2 && f.live.holder == rig.a;
        }
    }
    EXPECT_TRUE(grabbed) << "test setup: A must grab the enemy flag";
    zero_gone = !rig.server.grabCallZero(rig.a).has_value();
    return extra() - before;
}

TEST(GameServerGrabCallTest, SmokeACalledOnTimeStandGrabPaysThreeTimes) {
    bool zero_gone = false;
    std::int64_t const plain = grabPointsAfterCall(false, zero_gone);
    bool one_of_the_rows = false;
    for (std::int64_t m = 1; m <= 4; ++m) {
        one_of_the_rows |=
            plain == rolePointsMilli(RoleAction::k_stand_grab, m, PlayerRole::k_capper);
    }
    EXPECT_TRUE(one_of_the_rows) << "an uncalled grab pays the capper's stand-grab row: " << plain;
    std::int64_t const timed = grabPointsAfterCall(true, zero_gone);
    EXPECT_EQ(timed, 3 * plain);
    EXPECT_TRUE(zero_gone) << "the grab uses up the call";
}

}  // namespace
}  // namespace unbound
