/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through GameServer as the app drives it: a duel between two humans on the ladder,
// with short warmup and intermission clocks. Both duelists spawn whenever they may, the second
// one is killed (killAgent) in every live round, and the match runs to score_limit. Relations
// only: no tick count or preset value is pinned.
#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_score_limit = 2;
constexpr int k_tick_budget = 5'000;

PlayerState duelistBody(double x_mm) {
    PlayerState p = makeAgent(x_mm, 0.0, 0, suit::SuitType::k_medium);
    p.live.vitals.armor = 1;
    p.live.vitals.shield = 0;
    return p;
}

ModeRules smallDuelRules() {
    ModeRules rules = rulesFor(ModeKind::k_duel);
    rules.warmup_s = 1;
    rules.intermission_s = 1;
    rules.time_limit_s = 0;
    rules.score_limit = k_score_limit;
    return rules;
}

bool isRoundTaxonomy(MatchEventKind kind) {
    return kind == MatchEventKind::k_round_start || kind == MatchEventKind::k_kill ||
           kind == MatchEventKind::k_elimination || kind == MatchEventKind::k_round_end ||
           kind == MatchEventKind::k_match_end;
}

struct Duel {
    GameServer server{makeFlatMap(), Slice{}, 1024};
    std::uint64_t winner = 0;
    std::uint64_t beaten = 0;
    std::vector<MatchEventKind> seen;

    Duel() {
        server.setModeRules(smallDuelRules());
        winner = server.addAgent(duelistBody(0.0));
        beaten = server.addAgent(duelistBody(3000.0));
        server.joinQueue(winner);
        server.joinQueue(beaten);
    }

    void respawnDuelists() {
        if (!hasAgent(server.state(), winner)) server.resetAgent(winner, duelistBody(0.0));
        if (!hasAgent(server.state(), beaten)) server.resetAgent(beaten, duelistBody(3000.0));
    }

    void tick() {
        server.tick();
        for (MatchEventData const& event : server.matchEvents()) {
            if (isRoundTaxonomy(event.kind)) seen.push_back(event.kind);
        }
    }
};

TEST(MatchSmokeTest, ADuelRunsRoundsToTheScoreLimitAndRotatesTheLadder) {
    Duel duel;
    bool match_ended = false;
    bool killed_this_round = false;
    for (int t = 0; t < k_tick_budget && !match_ended; ++t) {
        duel.respawnDuelists();
        if (duel.server.match().phase == MatchPhase::k_warmup &&
            !duel.server.match().ready_forced) {
            ASSERT_TRUE(duel.server.forceReady());
        }
        if (duel.server.match().phase == MatchPhase::k_live && !killed_this_round &&
            hasAgent(duel.server.state(), duel.beaten)) {
            ASSERT_TRUE(duel.server.killAgent(duel.beaten));
            killed_this_round = true;
        }
        duel.tick();
        if (duel.server.match().phase != MatchPhase::k_live) killed_this_round = false;
        match_ended = !duel.seen.empty() && duel.seen.back() == MatchEventKind::k_match_end;
    }
    ASSERT_TRUE(match_ended);

    std::vector<MatchEventKind> expected;
    for (std::uint32_t round = 0; round < k_score_limit; ++round) {
        expected.insert(expected.end(),
                        {MatchEventKind::k_round_start, MatchEventKind::k_kill,
                         MatchEventKind::k_elimination, MatchEventKind::k_round_end});
    }
    expected.push_back(MatchEventKind::k_match_end);
    EXPECT_EQ(duel.seen, expected);

    EXPECT_EQ(duel.server.teamScores()[duel.server.teamOf(duel.winner)],
              static_cast<std::int64_t>(k_score_limit));
    EXPECT_EQ(duel.server.match().phase, MatchPhase::k_intermission);

    bool warmup = false;
    for (int t = 0; t < k_tick_budget && !warmup; ++t) {
        duel.respawnDuelists();
        duel.tick();
        warmup = duel.server.match().phase == MatchPhase::k_warmup;
    }
    ASSERT_TRUE(warmup);
    ASSERT_FALSE(duel.server.queue().empty());
    EXPECT_EQ(duel.server.queue().front(), duel.winner);
    EXPECT_EQ(duel.server.queue().back(), duel.beaten);
}

// The host's ego (agent 0) on the ladder against one other entrant: when the other duelist dies
// the round goes to the ego's team, both in the announced k_round_end and in the replicated score.
TEST(MatchSmokeTest, TheEgoWinsARoundWhenTheOtherDuelistDies) {
    WorldState initial;
    initial.agents = {duelistBody(0.0)};
    initial.agents.front().spawn.agent_id = k_ego_agent_id;
    GameServer server{makeFlatMap(), initial, 1024};
    server.setModeRules(smallDuelRules());
    std::uint64_t const other = server.addAgent(duelistBody(3000.0));
    ASSERT_NE(other, k_ego_agent_id);
    server.joinQueue(k_ego_agent_id);
    server.joinQueue(other);

    bool killed = false;
    bool round_ended = false;
    std::uint8_t winner_team = 0;
    for (int t = 0; t < k_tick_budget && !round_ended; ++t) {
        if (!hasAgent(server.state(), k_ego_agent_id)) {
            server.resetAgent(k_ego_agent_id, duelistBody(0.0));
        }
        if (!killed && !hasAgent(server.state(), other)) {
            server.resetAgent(other, duelistBody(3000.0));
        }
        if (server.match().phase == MatchPhase::k_warmup && !server.match().ready_forced) {
            ASSERT_TRUE(server.forceReady());
        }
        if (server.match().phase == MatchPhase::k_live && !killed) {
            ASSERT_TRUE(hasAgent(server.state(), other));
            ASSERT_TRUE(server.killAgent(other));
            killed = true;
        }
        server.tick();
        for (MatchEventData const& event : server.matchEvents()) {
            if (event.kind == MatchEventKind::k_round_end) {
                round_ended = true;
                winner_team = event.winner_team;
            }
        }
    }
    ASSERT_TRUE(round_ended);
    std::uint8_t const ego_team = server.teamOf(k_ego_agent_id);
    ASSERT_NE(ego_team, 0);
    EXPECT_EQ(winner_team, ego_team);
    MatchStateData const data = server.matchStateData();
    EXPECT_EQ(data.team_scores[ego_team], 1);
    EXPECT_EQ(data.team_scores[server.teamOf(other)], 0);
}

}  // namespace
}  // namespace unbound
