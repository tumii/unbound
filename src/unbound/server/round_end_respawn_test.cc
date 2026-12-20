/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/round_end_respawn.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

// roundEndRespawnIds: the bodiless current duelists after a slice-wars round-end tick.
namespace unbound {
namespace {

bool hasBody(GameServer const& server, std::uint64_t id) {
    return std::ranges::any_of(server.state().agents,
                               [&](PlayerState const& a) { return a.spawn.agent_id == id; });
}

bool roundEndedLastTick(GameServer const& server) {
    return std::ranges::any_of(server.matchEvents(), [](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_round_end;
    });
}

PlayerState duelistAt(double x_mm, double y_mm) {
    PlayerState p = makeAgent(x_mm, 0.0, 0, suit::SuitType::k_medium);
    p.live.body.position.y = exactLengthFromMm(std::llround(y_mm));
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// A ladder match on `map` with two duelists a and b, live. `third` also queues a third entrant.
struct Duel {
    GameServer server;
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    std::uint64_t c = 0;

    Duel(GameMap map, ModeRules rules, bool third = false, bool free_heading = true)
        : server([&] {
              if (!free_heading) return GameServer(std::move(map), Slice{}, 2048);
              WorldState initial;
              initial.rules.constraint = freeHeading();
              return GameServer(std::move(map), initial, 2048);
          }()) {
        rules.warmup_s = 0;
        rules.intermission_s = 0;
        server.setModeRules(rules);
        a = server.addAgent(duelistAt(-5000.0, 0.0));
        b = server.addAgent(duelistAt(5000.0, 0.0));
        server.joinQueue(a);
        server.joinQueue(b);
        if (third) {
            c = server.addAgent(duelistAt(0.0, 7000.0));
            server.joinQueue(c);
        }
        server.tick();
        server.resetAgent(a, duelistAt(-5000.0, 0.0));
        server.resetAgent(b, duelistAt(5000.0, 0.0));
    }

    bool goLive() {
        for (int t = 0; t < 2000; ++t) {
            if (server.match().phase == MatchPhase::k_live) return true;
            if (server.match().phase == MatchPhase::k_warmup) (void)server.forceReady();
            server.tick();
        }
        return server.match().phase == MatchPhase::k_live;
    }

    // Ticks until a tick emits k_round_end (that tick is the last one stepped).
    bool tickUntilRoundEnd(int limit) {
        for (int t = 0; t < limit; ++t) {
            server.tick();
            if (roundEndedLastTick(server)) return true;
        }
        return false;
    }

    // The current duelists in ladder order.
    [[nodiscard]] std::vector<std::uint64_t> duelistsInLadderOrder() const {
        std::vector<std::uint64_t> out;
        for (std::uint64_t id : server.match().queue) {
            if (server.isDuelist(id)) out.push_back(id);
        }
        return out;
    }
};

ModeRules sliceWars() { return rulesFor(ModeKind::k_slice_wars); }

TEST(RoundEndRespawnIdsTest, AKillEndingTheRoundNamesBothDuelistsInLadderOrder) {
    Duel d(sliceWarsValidMap(), sliceWars());
    ASSERT_TRUE(d.server.sliceWarsFront().has_value());
    ASSERT_TRUE(d.goLive());
    ASSERT_TRUE(d.server.killAgent(d.b));
    ASSERT_TRUE(d.tickUntilRoundEnd(20));
    std::vector<std::uint64_t> const ids = roundEndRespawnIds(d.server);
    ASSERT_EQ(ids.size(), 2U);
    EXPECT_NE(std::ranges::find(ids, d.a), ids.end());
    EXPECT_NE(std::ranges::find(ids, d.b), ids.end());
    EXPECT_EQ(ids, d.duelistsInLadderOrder());
}

TEST(RoundEndRespawnIdsTest, ARoundClockDrawNamesBothDuelistsInLadderOrder) {
    ModeRules rules = sliceWars();
    rules.time_limit_s = 1;
    Duel d(sliceWarsValidMap(), rules);
    ASSERT_TRUE(d.goLive());
    ASSERT_TRUE(d.tickUntilRoundEnd(2000)) << "test setup: the round clock never ended the round";
    std::vector<std::uint64_t> const ids = roundEndRespawnIds(d.server);
    ASSERT_EQ(ids.size(), 2U);
    EXPECT_NE(std::ranges::find(ids, d.a), ids.end());
    EXPECT_NE(std::ranges::find(ids, d.b), ids.end());
    EXPECT_EQ(ids, d.duelistsInLadderOrder());
}

TEST(RoundEndRespawnIdsTest, ATickWithoutARoundEndGivesEmpty) {
    Duel d(sliceWarsValidMap(), sliceWars());
    ASSERT_TRUE(d.goLive());
    d.server.tick();
    ASSERT_FALSE(roundEndedLastTick(d.server));
    EXPECT_TRUE(roundEndRespawnIds(d.server).empty());

    // A duelist killed without a round end (the tick after the round end) is not named either.
    ASSERT_TRUE(d.server.killAgent(d.b));
    ASSERT_TRUE(d.tickUntilRoundEnd(20));
    d.server.tick();
    ASSERT_FALSE(roundEndedLastTick(d.server));
    EXPECT_TRUE(roundEndRespawnIds(d.server).empty());
}

TEST(RoundEndRespawnIdsTest, DuelRulesGiveEmptyAtARoundEnd) {
    Duel d(flatFloor(), rulesFor(ModeKind::k_duel), false, false);
    ASSERT_TRUE(d.goLive());
    ASSERT_TRUE(d.server.killAgent(d.b));
    ASSERT_TRUE(d.tickUntilRoundEnd(20));
    EXPECT_TRUE(roundEndRespawnIds(d.server).empty());
}

TEST(RoundEndRespawnIdsTest, SliceWarsOnAnInvalidLayoutGivesEmptyAtARoundEnd) {
    Duel d(flatFloor(), sliceWars());
    ASSERT_FALSE(d.server.sliceWarsFront().has_value());
    ASSERT_TRUE(d.goLive());
    ASSERT_TRUE(d.server.killAgent(d.b));
    ASSERT_TRUE(d.tickUntilRoundEnd(20));
    EXPECT_TRUE(roundEndRespawnIds(d.server).empty());
}

TEST(RoundEndRespawnIdsTest, AQueuedThirdEntrantIsNeverNamed) {
    Duel d(sliceWarsValidMap(), sliceWars(), true);
    ASSERT_FALSE(d.server.isDuelist(d.c)) << "test setup: the third entrant waits";
    ASSERT_TRUE(d.goLive());
    ASSERT_TRUE(d.server.killAgent(d.b));
    ASSERT_TRUE(d.tickUntilRoundEnd(20));
    std::vector<std::uint64_t> const ids = roundEndRespawnIds(d.server);
    EXPECT_EQ(std::ranges::find(ids, d.c), ids.end());
    for (std::uint64_t id : ids) EXPECT_TRUE(d.server.isDuelist(id));
}

TEST(RoundEndRespawnIdsTest, ADuelistThatAlreadyHasABodyIsNotNamed) {
    Duel d(sliceWarsValidMap(), sliceWars());
    ASSERT_TRUE(d.goLive());
    ASSERT_TRUE(d.server.killAgent(d.b));
    ASSERT_TRUE(d.tickUntilRoundEnd(20));
    ASSERT_FALSE(hasBody(d.server, d.a));
    ASSERT_TRUE(d.server.resetAgent(d.a, duelistAt(-5000.0, 6000.0)));
    std::vector<std::uint64_t> const ids = roundEndRespawnIds(d.server);
    EXPECT_EQ(std::ranges::find(ids, d.a), ids.end());
    EXPECT_NE(std::ranges::find(ids, d.b), ids.end());
}

}  // namespace
}  // namespace unbound
