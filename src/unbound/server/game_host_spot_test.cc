/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameHost's delivery of GameServer::spotLines() over the loopback link (game_host.hpp class
// Doxygen): in TDM the host's ego (team 1) holds its wrist laser on joiner B (team 2); joiner A
// (team 1) hears the spot line, B never does, and the ego's own queue has it. Positions are setup
// only: B stands in the ego's line of sight, A off to the side. The spot point shows in the ego's
// GameHost::scores() row.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr double k_ego_x_mm = 20'000.0;
constexpr double k_target_x_mm = 26'000.0;
constexpr double k_mate_y_mm = 8'000.0;
constexpr int k_tick_budget = 1'000;

struct Peer {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    bool wants_body = true;
    std::vector<ChatLine> chat;
};

// The joiners' spawns in join order: the teammate off the line of sight, then the target on it.
PlayerState joinerSpawn(int index) {
    PlayerState p = makeAgent(index == 0 ? k_ego_x_mm : k_target_x_mm, 0.0);
    if (index == 0) {
        p.live.body.position.y = exactLengthFromMm(static_cast<std::int64_t>(k_mate_y_mm));
        p.live.body.prev_position = p.live.body.position;
    }
    return p;
}

struct Rig {
    LoopbackLink link;
    std::shared_ptr<int> spawned = std::make_shared<int>(0);
    GameHost host;
    std::vector<ChatLine> ego_chat;

    Rig()
        : host(
              makeFlatMap(), WorldState{}, &link.server(),
              [n = spawned](Loadout const&, double, double) { return joinerSpawn((*n)++); }, 256,
              5) {}

    void receive(Peer& peer) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : peer.link->receive()) {
            try {
                peer.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_chat_line) {
                peer.chat.push_back(decodeChatLine(dg));
            } else if (messageType(dg) == MessageType::k_welcome) {
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id != k_unspawned_agent_id) {
                    peer.agent_id = id;
                } else if (peer.wants_body) {
                    peer.link->send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                }
            }
        }
    }

    void pump(std::vector<Peer*> const& peers) {
        for (Peer* peer : peers) {
            for (std::vector<std::byte>& out : peer->stream.drainOutgoing(++peer->now_ticks)) {
                peer->link->send(std::move(out));
            }
        }
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        for (Peer* peer : peers) receive(*peer);
        std::vector<ChatLine> local = host.takeLocalChat();
        ego_chat.insert(ego_chat.end(), local.begin(), local.end());
    }

    void join(Peer& peer, std::vector<Peer*> const& everyone, std::uint8_t team) {
        peer.link->send(encodeHello());
        peer.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, team}));
        for (int t = 0; t < 200 && peer.agent_id == k_unspawned_agent_id; ++t) pump(everyone);
        peer.wants_body = false;
        for (int t = 0; t < 6; ++t) pump(everyone);
    }
};

PlayerState const* bodyOf(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& p : world.agents) {
        if (p.spawn.agent_id == id) return &p;
    }
    return nullptr;
}

// Holds the laser key with the view from `from`'s eye to the middle of `to`'s capsule.
PlayerInputState laserOn(PlayerState from, PlayerState const& to) {
    Vec3<Length> target{to.live.body.position.x, to.live.body.position.y, to.live.body.position.z};
    target.z = target.z + suitCapsule(to.spawn.suit_type).heightMm() / 2.0;
    for (int i = 0; i < 4; ++i) {
        Vec3<Length> const d = target - eyePoint(from);
        double const dx = d.x.numerical_value_in(mm);
        double const dy = d.y.numerical_value_in(mm);
        double const dz = d.z.numerical_value_in(mm);
        from.live.look.view_yaw = yawToQuantum(std::atan2(dy, dx));
        from.live.look.view_pitch = pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)));
    }
    PlayerInputState in;
    in.controls.view_yaw = from.live.look.view_yaw;
    in.controls.view_pitch = from.live.look.view_pitch;
    in.controls.laser_held = true;
    return in;
}

bool isSpotFrom(ChatLine const& l, std::uint64_t from) {
    return l.from_agent == from && l.text.starts_with("Spotted ");
}

// The ego (team 1) lasers joiner `b` (team 2) until marked, with joiner `a` on team 1, then
// pumps a few more ticks so the line is delivered. TDM keeps its score_limit (the lives each team
// starts with): at 0 lives the match would leave live on its first tick and fold no stats.
void spotFromEgo(Rig& rig, Peer& a, Peer& b) {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    rig.host.setModeRules(rules);
    EXPECT_TRUE(rig.host.requestLocalTeam(1));
    rig.host.respawnLocal(makeAgent(k_ego_x_mm, 0.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0},
                          /*reserve_only=*/false);

    rig.join(a, {&a, &b}, 1);
    rig.join(b, {&a, &b}, 2);
    EXPECT_NE(a.agent_id, k_unspawned_agent_id);
    EXPECT_NE(b.agent_id, k_unspawned_agent_id);

    bool marked = false;
    for (int t = 0; t < k_tick_budget && !marked; ++t) {
        PlayerState const* ego = bodyOf(rig.host.state(), k_ego_agent_id);
        PlayerState const* target = bodyOf(rig.host.state(), b.agent_id);
        if (ego == nullptr || target == nullptr) return;
        rig.host.setLocalInput(laserOn(*ego, *target));
        rig.pump({&a, &b});
        marked = bodyOf(rig.host.state(), k_ego_agent_id)->live.look.laser_mark ==
                 std::optional<std::uint64_t>{b.agent_id};
    }
    EXPECT_TRUE(marked) << "test setup: stepWorld must write the laser mark";
    for (int t = 0; t < 6; ++t) rig.pump({&a, &b});
}

TEST(GameHostSpotTest, ASpotLineReachesTheSpottersTeamAndNotTheTarget) {
    Rig rig;
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    spotFromEgo(rig, a, b);
    ASSERT_FALSE(::testing::Test::HasFailure());

    auto const spotted = [](std::vector<ChatLine> const& chat) {
        return std::count_if(chat.begin(), chat.end(),
                             [](ChatLine const& l) { return isSpotFrom(l, k_ego_agent_id); });
    };
    EXPECT_EQ(spotted(a.chat), 1) << "the spotter's teammate hears the line once";
    EXPECT_EQ(spotted(b.chat), 0) << "the spotted enemy never hears it";
    EXPECT_EQ(spotted(rig.ego_chat), 1) << "the spotter's own queue has it";
    for (ChatLine const& l : a.chat) {
        if (isSpotFrom(l, k_ego_agent_id)) EXPECT_EQ(l.scope, ChatScope::k_team);
    }
}

TEST(GameHostSpotTest, TheJoinerAndTheEgoLinesNameTheTarget) {
    Rig rig;
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    spotFromEgo(rig, a, b);
    ASSERT_FALSE(::testing::Test::HasFailure());
    int seen = 0;
    for (ChatLine const& l : a.chat) {
        if (!isSpotFrom(l, k_ego_agent_id)) continue;
        ++seen;
        EXPECT_EQ(l.spotted_agent, std::optional<std::uint64_t>{b.agent_id}) << l.text;
    }
    EXPECT_EQ(seen, 1) << "the teammate's decoded line";
    seen = 0;
    for (ChatLine const& l : rig.ego_chat) {
        if (!isSpotFrom(l, k_ego_agent_id)) continue;
        ++seen;
        EXPECT_EQ(l.spotted_agent, std::optional<std::uint64_t>{b.agent_id}) << l.text;
    }
    EXPECT_EQ(seen, 1) << "the listen-host ego's local line";
}

TEST(GameHostSpotTest, TypedLinesInTheSameMatchNameNoTarget) {
    Rig rig;
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    spotFromEgo(rig, a, b);
    ASSERT_FALSE(::testing::Test::HasFailure());
    rig.host.postLocalChat(ChatScope::k_team, "ego team line");
    rig.host.postLocalChat(ChatScope::k_all, "ego all line");
    a.stream.send(encodeChat(ChatMessage{ChatScope::k_team, "mate team line"}));
    a.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "mate all line"}));
    for (int t = 0; t < 6; ++t) rig.pump({&a, &b});

    for (std::vector<ChatLine> const* chat : {&a.chat, &rig.ego_chat}) {
        int typed = 0;
        for (ChatLine const& l : *chat) {
            if (!l.text.ends_with(" line")) continue;
            ++typed;
            EXPECT_EQ(l.spotted_agent, std::nullopt) << l.text;
        }
        EXPECT_GT(typed, 0) << "test setup: a typed line must reach each team-1 listener";
    }
}

ScoreEntryData const* rowOf(std::vector<ScoreEntryData> const& rows, std::uint64_t id) {
    for (ScoreEntryData const& row : rows) {
        if (row.agent_id == id) return &row;
    }
    return nullptr;
}

TEST(GameHostSpotTest, TheSpotPointShowsInTheSpottersScoreRow) {
    Rig rig;
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    spotFromEgo(rig, a, b);
    ASSERT_FALSE(::testing::Test::HasFailure());
    ASSERT_EQ(rig.host.match().phase, MatchPhase::k_live) << "test setup: stats fold in live only";
    std::vector<ScoreEntryData> const rows = rig.host.scores();
    ScoreEntryData const* ego = rowOf(rows, k_ego_agent_id);
    ScoreEntryData const* mate = rowOf(rows, a.agent_id);
    ASSERT_NE(ego, nullptr);
    ASSERT_NE(mate, nullptr);
    ASSERT_EQ(ego->kills, mate->kills) << "test setup: neither team-1 player scores otherwise";
    ASSERT_EQ(ego->damage_dealt, mate->damage_dealt);
    ASSERT_EQ(ego->captures, mate->captures);
    ASSERT_EQ(ego->returns, mate->returns);
    std::int64_t const spot_points =
        k_base_actions[static_cast<std::size_t>(BaseAction::k_spot_other)] / 1000;
    EXPECT_EQ(ego->score - mate->score, spot_points) << "the spotter's row carries the spot point";
}

}  // namespace
}  // namespace unbound
