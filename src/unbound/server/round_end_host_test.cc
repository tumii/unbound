/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameHost's slice-wars round-end respawn: every human duelist the round end left bodiless gets a
// held spawn-factory body at its last request in the round end's own tick; over a LoopbackLink.
namespace unbound {
namespace {

constexpr std::int64_t k_long_hold_ns = 20'000'000'000;
constexpr double k_ego_x_mm = -5000.0;
constexpr double k_joiner_x_mm = 5000.0;

struct Joiner {
    Channel* channel = nullptr;
    ReliableStream stream;
    std::int64_t now = 0;
    SpawnRequestData request{defaultLoadout(suit::SuitType::k_medium), 0, 0};
    std::uint64_t id = k_unspawned_agent_id;
    bool requested = false;
    int real_welcomes = 0;
    std::vector<RespawnRefusalReason> refusals;

    void sendReliable(std::vector<std::byte> payload) {
        stream.send(std::move(payload));
        for (std::vector<std::byte>& dg : stream.drainOutgoing(++now)) channel->send(std::move(dg));
    }
};

PlayerState bodyAt(double x_mm, double y_mm, std::uint64_t id = 0,
                   suit::SuitType suit = suit::SuitType::k_medium) {
    PlayerState p = makeAgent(x_mm, 0.0, id, suit);
    p.live.body.position.y = exactLengthFromMm(std::llround(y_mm));
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// The host's own ego (team 1, ladder front) and one joiner (team 2) duel in slice wars on the
// 3-slice fixture.
struct Rig {
    GameMap map = sliceWarsValidMap();
    LoopbackLink link;
    GameHost host;
    Joiner joiner;

    Rig()
        : host(
              map,
              [] {
                  WorldState initial;
                  initial.rules.constraint = freeHeading();
                  initial.agents = {bodyAt(k_ego_x_mm, 0.0, k_ego_agent_id)};
                  return initial;
              }(),
              &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  PlayerState p = bodyAt(x, y, 0, loadout.suit);
                  p.live.vitals.spawn_hold_remaining_ns = k_long_hold_ns * ns;
                  return p;
              },
              256, 5) {
        host.setSpawnReservationDistance(0.0);
        ModeRules rules = rulesFor(ModeKind::k_slice_wars);
        rules.warmup_s = 0;
        rules.intermission_s = 1;
        host.setModeRules(rules);
    }

    void receive() {
        if (joiner.channel == nullptr) return;
        for (auto& [from, dg] : joiner.channel->receive()) {
            try {
                std::vector<std::vector<std::byte>> inner;
                joiner.stream.unwrap(std::move(dg), &inner);
                for (std::vector<std::byte> const& m : inner) {
                    MessageType const type = messageType(m);
                    if (type == MessageType::k_respawn_refused) {
                        joiner.refusals.push_back(decodeRespawnRefused(m));
                    }
                    if (type != MessageType::k_welcome) continue;
                    std::uint64_t const id = decodeWelcomeAgentId(m);
                    if (id == k_unspawned_agent_id) {
                        if (joiner.id == k_unspawned_agent_id && !joiner.requested) {
                            joiner.requested = true;
                            joiner.channel->send(encodeSpawnRequest(joiner.request));
                        }
                    } else {
                        joiner.id = id;
                        ++joiner.real_welcomes;
                    }
                }
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte>& out : joiner.stream.drainOutgoing(++joiner.now)) {
            joiner.channel->send(std::move(out));
        }
    }

    void step() {
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        receive();
    }

    void egoPicks() {
        host.respawnLocal(bodyAt(k_ego_x_mm, 0.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    }

    void join() {
        joiner.channel = &link.client(0);
        joiner.request = SpawnRequestData{defaultLoadout(suit::SuitType::k_medium),
                                          static_cast<std::int64_t>(k_joiner_x_mm), 0};
        joiner.channel->send(encodeHello());
        joiner.sendReliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
        for (int t = 0; t < 200 && joiner.id == k_unspawned_agent_id; ++t) step();
    }

    [[nodiscard]] PlayerState const* body(std::uint64_t id) const {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    }

    // Steps (forcing ready) until live; true when live within the budget.
    bool goLive() {
        for (int t = 0; t < 2000; ++t) {
            if (host.match().phase == MatchPhase::k_live) return true;
            if (host.match().phase == MatchPhase::k_warmup) host.forceReady(k_ego_agent_id);
            step();
        }
        return host.match().phase == MatchPhase::k_live;
    }

    // The joiner suicides; steps until the round ends. The last tick stepped is the round end's.
    bool joinerDiesAndTheRoundEnds() {
        joiner.sendReliable(encodeSuicideRequest());
        for (int t = 0; t < 60; ++t) {
            step();
            if (host.match().phase == MatchPhase::k_intermission) return true;
        }
        return false;
    }

    // selectSpawn's answer for a request of `team` at (x_mm, 0) under the live owners, with no
    // reservations (the rig's reservation distance is 0).
    [[nodiscard]] SpawnPoint expectedSpawn(std::uint8_t team, double x_mm) const {
        return selectSpawn(map, team, std::span<std::uint8_t const>(host.match().zone_owners), x_mm,
                           0.0, std::span<SpawnPoint const>{}, 0.0, std::nullopt);
    }
};

void expectAt(PlayerState const& body, SpawnPoint const& where) {
    EXPECT_QUANTITY_EQ(body.live.body.position.x, exactLengthFromMm(std::llround(where.x_mm)));
    EXPECT_QUANTITY_EQ(body.live.body.position.y, exactLengthFromMm(std::llround(where.y_mm)));
}

TEST(RoundEndHostTest, BothDuelistsHaveHeldBodiesAtSelectSpawnAfterTheRoundEndTick) {
    Rig rig;
    rig.egoPicks();
    rig.join();
    ASSERT_NE(rig.joiner.id, k_unspawned_agent_id);
    ASSERT_TRUE(rig.goLive());
    ASSERT_NE(rig.body(k_ego_agent_id), nullptr);
    int const welcomes = rig.joiner.real_welcomes;
    std::uint32_t const ego_refusals = rig.host.localRespawnRefusals();

    ASSERT_TRUE(rig.joinerDiesAndTheRoundEnds());
    PlayerState const* ego = rig.body(k_ego_agent_id);
    PlayerState const* joiner = rig.body(rig.joiner.id);
    ASSERT_NE(ego, nullptr) << "the winner gets a held body in the round end's tick";
    ASSERT_NE(joiner, nullptr) << "the loser gets a held body in the round end's tick";
    EXPECT_TRUE(ego->spawn.hold_until_release);
    EXPECT_TRUE(joiner->spawn.hold_until_release);
    expectAt(*ego, rig.expectedSpawn(1, k_ego_x_mm));
    expectAt(*joiner, rig.expectedSpawn(2, k_joiner_x_mm));

    rig.step();
    rig.step();
    EXPECT_EQ(rig.joiner.real_welcomes, welcomes + 1)
        << "the death respawn and the round-end respawn answer the joiner once together";
    EXPECT_TRUE(rig.joiner.refusals.empty());
    EXPECT_EQ(rig.host.localRespawnRefusals(), ego_refusals);
}

TEST(RoundEndHostTest, TheIntermissionEndsInTheNextRoundsStart) {
    Rig rig;
    rig.egoPicks();
    rig.join();
    ASSERT_NE(rig.joiner.id, k_unspawned_agent_id);
    ASSERT_TRUE(rig.goLive());
    ASSERT_TRUE(rig.joinerDiesAndTheRoundEnds());
    bool live_again = false;
    for (int t = 0; t < 2000 && !live_again; ++t) {
        rig.step();
        live_again = rig.host.match().phase == MatchPhase::k_live;
    }
    EXPECT_TRUE(live_again) << "the held bodies pass the next round's body gate";
    EXPECT_NE(rig.body(k_ego_agent_id), nullptr);
    EXPECT_NE(rig.body(rig.joiner.id), nullptr);
}

TEST(RoundEndHostTest, AnEgoThatNeverPickedStaysBodilessAndCountsNothing) {
    Rig rig;
    rig.join();
    ASSERT_NE(rig.joiner.id, k_unspawned_agent_id);
    ASSERT_TRUE(rig.goLive());
    ASSERT_NE(rig.body(k_ego_agent_id), nullptr) << "test setup: the pre-composed ego body";
    std::uint32_t const refusals = rig.host.localRespawnRefusals();
    ASSERT_TRUE(rig.joinerDiesAndTheRoundEnds());
    EXPECT_EQ(rig.body(k_ego_agent_id), nullptr);
    EXPECT_EQ(rig.host.localRespawnRefusals(), refusals);
}

// A mode change forgets every joiner's request; the promotion then bodies the joiner without one.
TEST(RoundEndHostTest, AJoinerWithoutARequestStaysBodilessAndIsSentNoRefusal) {
    Rig rig;
    ModeRules ffa = rulesFor(ModeKind::k_ffa);
    ffa.time_limit_s = 0;
    rig.host.setModeRules(ffa);
    rig.egoPicks();
    rig.join();
    ASSERT_NE(rig.joiner.id, k_unspawned_agent_id);
    ModeRules rules = rulesFor(ModeKind::k_slice_wars);
    rules.warmup_s = 0;
    rules.intermission_s = 1;
    rig.host.setModeRules(rules);
    rig.host.resetTeamsForNewMode();
    rig.egoPicks();
    ASSERT_TRUE(rig.goLive());
    ASSERT_NE(rig.body(rig.joiner.id), nullptr) << "test setup: the promotion bodies the joiner";
    ASSERT_NE(rig.body(k_ego_agent_id), nullptr) << "test setup: the ego has a body";
    int const welcomes = rig.joiner.real_welcomes;

    ASSERT_TRUE(rig.host.killLocal());
    bool ended = false;
    for (int t = 0; t < 60 && !ended; ++t) {
        rig.step();
        ended = rig.host.match().phase == MatchPhase::k_intermission;
    }
    ASSERT_TRUE(ended) << "test setup: the ego's death never ended the round";
    EXPECT_EQ(rig.body(rig.joiner.id), nullptr);
    rig.step();
    rig.step();
    EXPECT_TRUE(rig.joiner.refusals.empty());
    EXPECT_EQ(rig.joiner.real_welcomes, welcomes);
}

}  // namespace
}  // namespace unbound
