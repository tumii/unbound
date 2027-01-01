/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameServer::withdrawHeldBody: a body in its spawn hold leaves the world without a death, and
// nothing else of its player changes; any other body stays.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_long_hold_ns = 20'000'000'000;
constexpr std::uint64_t k_player = 1;    // team 1, in its hold
constexpr std::uint64_t k_teammate = 2;  // team 1, no hold
constexpr std::uint64_t k_enemy = 3;     // team 2, no hold

PlayerState bodyOf(std::uint64_t id, std::uint8_t team, std::int64_t hold_ns) {
    PlayerState p = makeAgent(static_cast<double>(id) * 5000.0, 0.0, id);
    p.spawn.team_id = team;
    p.live.vitals.spawn_hold_remaining_ns = hold_ns * ns;
    return p;
}

// A live tdm match, scored in lives, of the three bodies above.
GameServer liveServer(std::int64_t player_hold_ns = k_long_hold_ns) {
    WorldState w;
    w.agents = {bodyOf(k_player, 1, player_hold_ns), bodyOf(k_teammate, 1, 0),
                bodyOf(k_enemy, 2, 0)};
    GameServer server(makeFlatMap(), w, 64);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    server.setModeRules(rules);
    for (int t = 0; t < 200 && server.match().phase != MatchPhase::k_live; ++t) server.tick();
    server.tick();
    EXPECT_EQ(server.match().phase, MatchPhase::k_live) << "test setup";
    return server;
}

std::optional<PlayerState> bodyIn(GameServer const& server, std::uint64_t id) {
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) return a;
    }
    return std::nullopt;
}

TEST(WithdrawHeldBodyTest, AHeldBodyIsGoneWithoutADeathAStatOrALife) {
    GameServer server = liveServer();
    ASSERT_TRUE(bodyIn(server, k_player));
    std::array<std::int64_t, k_max_teams + 1> const lives = server.teamScores();
    ASSERT_GT(lives[1], 0) << "test setup: the match counts lives";

    EXPECT_TRUE(server.withdrawHeldBody(k_player));

    EXPECT_FALSE(bodyIn(server, k_player));
    EXPECT_TRUE(bodyIn(server, k_teammate));
    EXPECT_TRUE(bodyIn(server, k_enemy));
    for (int t = 0; t < 3; ++t) {
        server.tick();
        EXPECT_TRUE(server.events().deaths.empty()) << "tick " << t;
    }
    EXPECT_EQ(server.stats().at(k_player).deaths, 0);
    EXPECT_EQ(server.teamScores(), lives);
    EXPECT_FALSE(bodyIn(server, k_player));
}

TEST(WithdrawHeldBodyTest, RowNameTeamAndLadderPlaceStay) {
    GameServer server = liveServer();
    server.setAgentName(k_player, "held");
    server.joinQueue(k_enemy);
    server.joinQueue(k_player);
    std::vector<std::uint64_t> const ladder = server.queue();
    ASSERT_TRUE(server.stats().contains(k_player));

    ASSERT_TRUE(server.withdrawHeldBody(k_player));
    server.tick();

    EXPECT_TRUE(server.stats().contains(k_player));
    EXPECT_TRUE(server.isPresent(k_player));
    EXPECT_EQ(server.nameOf(k_player), "held");
    EXPECT_EQ(server.teamOf(k_player), 1);
    EXPECT_EQ(server.queue(), ladder);
}

// The uid shows in what a reconnect under it does: it takes over the departed player's row.
TEST(WithdrawHeldBodyTest, TheUidStays) {
    constexpr std::uint64_t k_uid = 555;
    GameServer server = liveServer();
    server.setAgentUid(k_player, k_uid);

    ASSERT_TRUE(server.withdrawHeldBody(k_player));
    server.tick();

    server.removeAgent(k_player);
    ASSERT_TRUE(server.stats().contains(k_player)) << "test setup: a departed row waits";
    std::uint64_t const back = server.addAgent(bodyOf(k_player, 1, 0));
    server.setAgentUid(back, k_uid);
    EXPECT_FALSE(server.stats().contains(k_player)) << "the uid no longer named the player";
}

TEST(WithdrawHeldBodyTest, TheNextBodyHasThePouchTheWithdrawnOneHad) {
    GameServer server = liveServer();
    PlayerState used = *bodyIn(server, k_player);
    std::uint8_t const full = armCapacity(used.spawn.suit_type, used.live.arm.item);
    ASSERT_GE(full, 2) << "test setup: a pouch that can be partly used";
    // A new id has no pouch record, so its body keeps the pouch it is added with.
    used.live.arm.items_ready = 1;
    std::uint64_t const id = server.addAgent(used);
    server.tick();
    ASSERT_TRUE(bodyIn(server, id));
    ASSERT_EQ(bodyIn(server, id)->live.arm.items_ready, 1) << "test setup";

    ASSERT_TRUE(server.withdrawHeldBody(id));
    used.live.arm.items_ready = full;
    ASSERT_TRUE(server.resetAgent(id, used));

    EXPECT_EQ(bodyIn(server, id)->live.arm.items_ready, 1);
}

TEST(WithdrawHeldBodyTest, ABodyPastItsHoldStays) {
    constexpr int k_hold_ticks = 300;
    GameServer server = liveServer(k_hold_ticks * k_physics_tick_ns);
    ASSERT_GT(bodyIn(server, k_player)->live.vitals.spawn_hold_remaining_ns, 0 * ns);
    for (int t = 0; t < k_hold_ticks; ++t) server.tick();
    ASSERT_EQ(bodyIn(server, k_player)->live.vitals.spawn_hold_remaining_ns, 0 * ns);
    std::vector<std::int64_t> const before = worldSignature(server.state());

    EXPECT_FALSE(server.withdrawHeldBody(k_player));

    EXPECT_EQ(worldSignature(server.state()), before);
}

TEST(WithdrawHeldBodyTest, WithoutABodyOrForAnUnknownIdNothingChanges) {
    GameServer server = liveServer();
    ASSERT_TRUE(server.withdrawHeldBody(k_player));
    std::vector<std::int64_t> const before = worldSignature(server.state());

    EXPECT_FALSE(server.withdrawHeldBody(k_player)) << "already withdrawn";
    EXPECT_FALSE(server.withdrawHeldBody(999));

    EXPECT_EQ(worldSignature(server.state()), before);
    EXPECT_EQ(server.teamOf(k_player), 1);
}

}  // namespace
}  // namespace unbound
