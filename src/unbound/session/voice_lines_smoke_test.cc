/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/voice_feed.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/world.hpp"

// Smoke: a role line routed through a CTF GameHost reaches a teammate as the filled chat text,
// and the same call from a role that may not say it reaches nobody.
namespace unbound {
namespace {

// One loopback joiner: its endpoint, reliable stream, agent id and the voice lines it received.
struct Joiner {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    std::vector<VoiceDelivery> voice;
};

struct CtfVoiceSession {
    LoopbackLink link;
    GameHost host;
    Joiner capper;
    Joiner offense;
    Joiner enemy;

    CtfVoiceSession()
        : host(
              mapWithStands(), WorldState{}, &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {
        host.configureServerInfo("voice", "maps/ubdev_testbed.map.ubd", 8, false);
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        rules.kind = ModeKind::k_ctf;
        rules.team_count = 2;
        host.setModeRules(rules);
        capper.link = &link.client();
        offense.link = &link.addClient();
        enemy.link = &link.addClient();
        join(capper, PlayerRole::k_capper);
        join(offense, PlayerRole::k_offense);
        join(enemy, PlayerRole::k_offense, 2);
        pump(4);
        capper.voice.clear();
        offense.voice.clear();
        enemy.voice.clear();
    }

    static GameMap mapWithStands() {
        GameMap map = makeFlatMap();
        map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -15000.0, 0.0, 0.0});
        map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 15000.0, 0.0, 0.0});
        return map;
    }

    // Hello, a `team` pick with `role`, then spawn requests until the Welcome names an id.
    void join(Joiner& j, PlayerRole role, std::uint8_t team = 1) {
        j.link->send(encodeHello());
        j.stream.send(encodeTeamRequest({TeamRequestKind::k_join_team, team, role}));
        for (int t = 0; t < 200 && j.agent_id == k_unspawned_agent_id; ++t) {
            for (std::vector<std::byte>& out : j.stream.drainOutgoing(++j.now_ticks)) {
                j.link->send(std::move(out));
            }
            link.advance();
            host.poll();
            host.tick();
            link.advance();
            for (std::vector<std::byte> const& dg : receive(j)) {
                if (messageType(dg) != MessageType::k_welcome) continue;
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id == k_unspawned_agent_id) {
                    j.link->send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                } else {
                    j.agent_id = id;
                }
            }
        }
    }

    static std::vector<std::vector<std::byte>> receive(Joiner& j) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : j.link->receive()) {
            try {
                j.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_voice_line)
                j.voice.push_back(decodeVoiceLine(dg));
        }
        return inner;
    }

    // The role of `id`'s scores() row, nullopt without a row.
    [[nodiscard]] std::optional<PlayerRole> rowRole(std::uint64_t id) const {
        for (ScoreEntryData const& e : host.scores()) {
            if (e.agent_id == id) return e.role;
        }
        return std::nullopt;
    }

    void pump(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            for (Joiner* j : {&capper, &offense, &enemy}) {
                for (std::vector<std::byte>& out : j->stream.drainOutgoing(++j->now_ticks)) {
                    j->link->send(std::move(out));
                }
            }
            link.advance();
            host.poll();
            host.tick();
            link.advance();
            (void)receive(capper);
            (void)receive(offense);
            (void)receive(enemy);
        }
    }
};

constexpr VoiceCall k_grab_exit_west{VoiceLineId::k_grab_exit, VoiceAudience::k_team,
                                     VoicePlacement::k_radio,  VoiceDirection::k_west,
                                     VoiceDirection::k_none,   2};

TEST(VoiceLinesSmokeTest, ACappersExitCallReachesTheTeammateAsFilledChatText) {
    CtfVoiceSession s;
    ASSERT_NE(s.capper.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.offense.agent_id, k_unspawned_agent_id);
    ASSERT_EQ(s.rowRole(s.capper.agent_id), PlayerRole::k_capper) << "test setup";
    ASSERT_EQ(s.rowRole(s.offense.agent_id), PlayerRole::k_offense) << "test setup";

    s.host.routeVoiceCall(s.capper.agent_id, k_grab_exit_west);
    s.pump(8);

    VoiceDelivery const expected{s.capper.agent_id, k_grab_exit_west};
    ASSERT_EQ(s.offense.voice, std::vector<VoiceDelivery>{expected});
    ChatLine const line = voiceChatLine(s.offense.voice.front());
    EXPECT_EQ(line.text, "[VRQ2] Grabbing, exit west, in 10s");
    EXPECT_EQ(line.from_agent, s.capper.agent_id);
}

TEST(VoiceLinesSmokeTest, TheOffensesIdenticalCallReachesNobody) {
    CtfVoiceSession s;
    ASSERT_NE(s.capper.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.offense.agent_id, k_unspawned_agent_id);

    s.host.routeVoiceCall(s.offense.agent_id, k_grab_exit_west);
    s.pump(8);

    EXPECT_TRUE(s.capper.voice.empty());
    EXPECT_TRUE(s.offense.voice.empty());
}

constexpr VoiceCall k_grab_in_20s{VoiceLineId::k_grab_time, VoiceAudience::k_team,
                                  VoicePlacement::k_radio,  VoiceDirection::k_none,
                                  VoiceDirection::k_none,   4};

TEST(VoiceLinesSmokeTest, ACappersGrabTimeReachesTheTeammateAndNotTheEnemy) {
    CtfVoiceSession s;
    ASSERT_NE(s.capper.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.offense.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.enemy.agent_id, k_unspawned_agent_id);
    ASSERT_EQ(s.rowRole(s.capper.agent_id), PlayerRole::k_capper) << "test setup";

    s.host.routeVoiceCall(s.capper.agent_id, k_grab_in_20s);
    s.pump(8);

    EXPECT_EQ(s.offense.voice,
              std::vector<VoiceDelivery>{(VoiceDelivery{s.capper.agent_id, k_grab_in_20s})});
    EXPECT_TRUE(s.enemy.voice.empty());

    // The enemy is connected: a call to everyone reaches it.
    VoiceCall const shazbot{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio};
    s.host.routeVoiceCall(s.capper.agent_id, shazbot);
    s.pump(8);
    EXPECT_EQ(s.enemy.voice,
              std::vector<VoiceDelivery>{(VoiceDelivery{s.capper.agent_id, shazbot})});
}

TEST(VoiceLinesSmokeTest, TheOffensesGrabTimeReachesNobody) {
    CtfVoiceSession s;
    ASSERT_NE(s.offense.agent_id, k_unspawned_agent_id);
    ASSERT_EQ(s.rowRole(s.offense.agent_id), PlayerRole::k_offense) << "test setup";

    s.host.routeVoiceCall(s.offense.agent_id, k_grab_in_20s);
    s.pump(8);

    EXPECT_TRUE(s.capper.voice.empty());
    EXPECT_TRUE(s.offense.voice.empty());
    EXPECT_TRUE(s.enemy.voice.empty());
}

}  // namespace
}  // namespace unbound
