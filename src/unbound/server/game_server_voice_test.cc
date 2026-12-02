/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rate.hpp"

// GameServer's voice-line admission (acceptsVoiceCall, admitVoiceCall and its rate limit) and
// recipient rule (voiceReaches).
namespace unbound {
namespace {

using Kind = GameServer::VoiceAdmissionKind;

constexpr VoiceCall k_radio_all{VoiceLineId::k_shazbot, VoiceAudience::k_all,
                                VoicePlacement::k_radio};
constexpr VoiceCall k_radio_team{VoiceLineId::k_shazbot, VoiceAudience::k_team,
                                 VoicePlacement::k_radio};
constexpr VoiceCall k_nearby_positional{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                                        VoicePlacement::k_positional};

std::vector<VoiceCall> everyCall() {
    std::vector<VoiceCall> calls;
    for (int a = 0; a < static_cast<int>(VoiceAudience::k_count); ++a) {
        for (int p = 0; p < static_cast<int>(VoicePlacement::k_count); ++p) {
            calls.push_back(VoiceCall{VoiceLineId::k_shazbot, static_cast<VoiceAudience>(a),
                                      static_cast<VoicePlacement>(p)});
        }
    }
    return calls;
}

PlayerState agentAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    PlayerState p = makeAgent(0.0, 0.0);
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(x_mm), exactLengthFromMm(y_mm),
                                                  exactLengthFromMm(z_mm)};
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// Removes `id`'s body (a lethal drain resolved on the next tick); the agent stays present.
void makeBodiless(GameServer& server, std::uint64_t id) {
    ASSERT_TRUE(server.killAgent(id));
    server.tick();
    ASSERT_FALSE(hasAgent(server.state(), id));
}

TEST(GameServerVoiceTest, ASpectatorMayNotSayAnything) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const watcher = server.addAgent(makeAgent(0.0, 1000.0));
    server.assignSpectator(watcher);
    for (VoiceCall const& call : everyCall()) EXPECT_FALSE(server.acceptsVoiceCall(watcher, call));
}

TEST(GameServerVoiceTest, ABodilessSpeakerMaySayOnlyRadioTeamOrAll) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    makeBodiless(server, id);
    for (VoiceCall const& call : everyCall()) {
        bool const allowed =
            call.placement == VoicePlacement::k_radio && call.audience != VoiceAudience::k_nearby;
        EXPECT_EQ(server.acceptsVoiceCall(id, call), allowed)
            << static_cast<int>(call.audience) << "/" << static_cast<int>(call.placement);
    }
}

TEST(GameServerVoiceTest, ASpeakerWithABodyMaySayEverything) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    for (VoiceCall const& call : everyCall()) EXPECT_TRUE(server.acceptsVoiceCall(id, call));
}

TEST(GameServerVoiceTest, ARefusedCallDoesNotCountAgainstTheLimit) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    makeBodiless(server, id);
    for (std::size_t i = 0; i < 3 * k_voice_rate_max_lines; ++i) {
        EXPECT_EQ(server.admitVoiceCall(id, k_nearby_positional).kind, Kind::k_refused);
    }
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        EXPECT_EQ(server.admitVoiceCall(id, k_radio_all).kind, Kind::k_said) << i;
    }
}

TEST(GameServerVoiceTest, TheLineAfterMaxLinesIsRateLimitedUntilTheWaitHasPassed) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        GameServer::VoiceAdmission const said = server.admitVoiceCall(id, k_radio_all);
        EXPECT_EQ(said.kind, Kind::k_said) << i;
        EXPECT_EQ(said.wait_ns, 0) << i;
    }
    GameServer::VoiceAdmission const blocked = server.admitVoiceCall(id, k_radio_all);
    ASSERT_EQ(blocked.kind, Kind::k_rate_limited);
    ASSERT_GT(blocked.wait_ns, 0);
    EXPECT_LE(blocked.wait_ns, k_voice_rate_window_ns);
    // A blocked line is not recorded: blocked again at once, with the same wait.
    EXPECT_EQ(server.admitVoiceCall(id, k_radio_all).wait_ns, blocked.wait_ns);

    std::int64_t const until = toNanos(server.state().tick) + blocked.wait_ns;
    while (toNanos(server.state().tick) < until) server.tick();
    EXPECT_EQ(server.admitVoiceCall(id, k_radio_all).kind, Kind::k_said);
}

TEST(GameServerVoiceTest, TwoSpeakersDoNotShareALimit) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const a = server.addAgent(makeAgent(0.0, 1000.0));
    std::uint64_t const b = server.addAgent(makeAgent(0.0, 2000.0));
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        ASSERT_EQ(server.admitVoiceCall(a, k_radio_all).kind, Kind::k_said);
    }
    ASSERT_EQ(server.admitVoiceCall(a, k_radio_all).kind, Kind::k_rate_limited);
    EXPECT_EQ(server.admitVoiceCall(b, k_radio_all).kind, Kind::k_said);
}

TEST(GameServerVoiceTest, ResetWorldClearsTheLimit) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        ASSERT_EQ(server.admitVoiceCall(id, k_radio_all).kind, Kind::k_said);
    }
    ASSERT_EQ(server.admitVoiceCall(id, k_radio_all).kind, Kind::k_rate_limited);
    WorldState fresh;
    fresh.agents = {makeAgent(0.0, 1000.0, id)};
    server.resetWorld(makeFlatMap(), fresh);
    EXPECT_EQ(server.admitVoiceCall(id, k_radio_all).kind, Kind::k_said);
}

TEST(GameServerVoiceTest, TheBlockedLineNamesTheWholeSecondsToWait) {
    // "wait <n> s" with n = ceil(wait_ns / 1e9) is the documented text.
    EXPECT_NE(GameServer::voiceBlockedLine(1).find("wait 1 s"), std::string::npos);
    EXPECT_NE(GameServer::voiceBlockedLine(1'000'000'000).find("wait 1 s"), std::string::npos);
    EXPECT_NE(GameServer::voiceBlockedLine(1'000'000'001).find("wait 2 s"), std::string::npos);
}

struct Teams {
    GameServer server{makeFlatMap(), Slice{}, 16};
    std::uint64_t red = 0;
    std::uint64_t red_mate = 0;
    std::uint64_t blue = 0;
    std::uint64_t watcher = 0;
    std::uint64_t bodiless = 0;

    Teams() {
        red = server.addAgent(makeAgent(0.0, 1000.0));
        red_mate = server.addAgent(makeAgent(0.0, 2000.0));
        blue = server.addAgent(makeAgent(0.0, 3000.0));
        watcher = server.addAgent(makeAgent(0.0, 4000.0));
        bodiless = server.addAgent(makeAgent(0.0, 5000.0));
        server.setModeRules(rulesFor(ModeKind::k_duel));
        EXPECT_TRUE(server.assignTeam(red, 1));
        EXPECT_TRUE(server.assignTeam(red_mate, 1));
        EXPECT_TRUE(server.assignTeam(blue, 2));
        EXPECT_TRUE(server.assignTeam(bodiless, 2));
        server.assignSpectator(watcher);
    }
};

TEST(GameServerVoiceTest, AnAllLineReachesEveryViewer) {
    Teams t;
    makeBodiless(t.server, t.bodiless);
    VoiceDelivery const d{t.red, k_radio_all};
    for (std::uint64_t viewer : {t.red, t.red_mate, t.blue, t.watcher, t.bodiless}) {
        EXPECT_TRUE(t.server.voiceReaches(d, viewer)) << viewer;
    }
}

TEST(GameServerVoiceTest, ATeamLineReachesExactlyWhomTeamChatReaches) {
    Teams t;
    VoiceDelivery const d{t.red, k_radio_team};
    EXPECT_TRUE(t.server.voiceReaches(d, t.red));
    EXPECT_TRUE(t.server.voiceReaches(d, t.red_mate));
    EXPECT_TRUE(t.server.voiceReaches(d, t.watcher));
    EXPECT_FALSE(t.server.voiceReaches(d, t.blue));
    for (std::uint64_t speaker : {t.red, t.blue, t.watcher}) {
        for (std::uint64_t viewer : {t.red, t.red_mate, t.blue, t.watcher, t.bodiless}) {
            EXPECT_EQ(t.server.voiceReaches(VoiceDelivery{speaker, k_radio_team}, viewer),
                      t.server.chatVisibleTo(ChatLine{speaker, ChatScope::k_team, {}}, viewer))
                << speaker << "->" << viewer;
        }
    }
}

TEST(GameServerVoiceTest, ANearbyLineCarriesExactlyTheHearingRadiusIn3d) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::int64_t const r = k_voice_hearing_radius_mm;
    std::uint64_t const speaker = server.addAgent(agentAt(0, 0, 0));
    std::uint64_t const at_radius = server.addAgent(agentAt(r, 0, 0));
    std::uint64_t const past_radius = server.addAgent(agentAt(0, 0, r + 1));
    std::uint64_t const above = server.addAgent(agentAt(0, r, 0));
    std::uint64_t const above_past = server.addAgent(agentAt(0, -(r + 1), 0));
    VoiceDelivery const d{speaker, k_nearby_positional};
    EXPECT_TRUE(server.voiceReaches(d, speaker));
    EXPECT_TRUE(server.voiceReaches(d, at_radius));
    EXPECT_FALSE(server.voiceReaches(d, past_radius));
    EXPECT_TRUE(server.voiceReaches(d, above));
    EXPECT_FALSE(server.voiceReaches(d, above_past)) << "a vertical separation counts";
}

TEST(GameServerVoiceTest, ANearbyLineReachesSpectatorsAnywhereButNoBodilessViewer) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const speaker = server.addAgent(agentAt(0, 0, 0));
    std::uint64_t const watcher = server.addAgent(agentAt(0, 0, 10 * k_voice_hearing_radius_mm));
    std::uint64_t const ghost = server.addAgent(agentAt(0, 0, 1'000));
    server.assignSpectator(watcher);
    makeBodiless(server, ghost);
    VoiceDelivery const d{speaker, k_nearby_positional};
    EXPECT_TRUE(server.voiceReaches(d, watcher));
    EXPECT_FALSE(server.voiceReaches(d, ghost));
}

TEST(GameServerVoiceTest, ABodilessNearbySpeakerReachesOnlyItselfAndSpectators) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const speaker = server.addAgent(agentAt(0, 0, 0));
    std::uint64_t const near = server.addAgent(agentAt(1'000, 0, 0));
    std::uint64_t const watcher = server.addAgent(agentAt(2'000, 0, 0));
    server.assignSpectator(watcher);
    makeBodiless(server, speaker);
    VoiceDelivery const d{speaker, k_nearby_positional};
    EXPECT_TRUE(server.voiceReaches(d, speaker));
    EXPECT_TRUE(server.voiceReaches(d, watcher));
    EXPECT_FALSE(server.voiceReaches(d, near));
}

}  // namespace
}  // namespace unbound
