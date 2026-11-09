// Smoke test, through the entry points a server start uses: the shipped `rabbit` server preset is
// loaded as a named set, turned into match rules, handed to a GameServer on the real
// maps/rabbit_hole.fpsmap and ticked into the live phase. The running match must be the teamless
// kill-scoring mode the preset documents, with its score limit and flag score values.
#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/match.hpp"

namespace unbound {
namespace {

constexpr int k_tick_budget = 5'000;

TEST(RabbitPresetSmokeTest, TheRabbitPresetRunsAsTeamlessKillScoringOnRabbitHole) {
    std::vector<std::string> warnings;
    GameConfig const config = loadGameConfigNamedSet("configs", "rabbit", &warnings);
    ASSERT_EQ(config.map_path, "maps/rabbit_hole.fpsmap");
    ModeRules const rules = modeRulesFromConfig(config);

    GameServer server{loadMap(config.map_path), Slice{}, 1024};
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(makeAgent(0.0, 0.0));
    std::uint64_t const b = server.addAgent(makeAgent(3000.0, 0.0));
    server.joinQueue(a);
    server.joinQueue(b);

    bool live = false;
    for (int t = 0; t < k_tick_budget && !live; ++t) {
        if (server.match().phase == MatchPhase::k_warmup && !server.match().ready_forced) {
            ASSERT_TRUE(server.forceReady());
        }
        server.tick();
        live = server.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live);

    ModeRules const& running = server.modeRules();
    EXPECT_EQ(running, rules);
    EXPECT_EQ(running.kind, ModeKind::k_ffa);
    EXPECT_EQ(running.team_count, 0);
    EXPECT_EQ(running.scoring, ScoringKind::k_kills);
    EXPECT_EQ(running.score_limit, 300u);
    EXPECT_EQ(running.flag_kill_holder, 10u);
    EXPECT_EQ(running.flag_kill_others, 0u);
    EXPECT_EQ(running.flag_hold_score, 1u);

    MatchStateData const data = server.matchStateData();
    EXPECT_EQ(data.mode, ModeKind::k_ffa);
    EXPECT_EQ(data.team_count, 0);
    EXPECT_EQ(server.teamOf(a), k_merc_team);
    EXPECT_EQ(server.teamOf(b), k_merc_team);
}

}  // namespace
}  // namespace unbound
