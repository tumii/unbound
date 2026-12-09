/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through the entry points a server start uses: the shipped `rabbit` server preset is
// loaded as a named set, turned into match rules, handed to a GameServer on the real
// maps/ubd_rabbit_hole.map.ubd and ticked into the live phase. The running match must be the
// teamless kill-scoring mode the preset documents, with its score limit and flag score values.
#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_tick_budget = 5'000;
// Generous: ticks of carrying the flag the preset's score limit can take, many times over.
constexpr int k_score_limit_tick_budget = 200'000;

TEST(RabbitPresetSmokeTest, TheRabbitPresetRunsAsTeamlessKillScoringOnRabbitHole) {
    std::vector<std::string> warnings;
    GameConfig const config = loadGameConfigNamedSet("configs", "rabbit", &warnings);
    ASSERT_EQ(mapStemOfPath(config.map_path), "ubd_rabbit_hole");
    ModeRules const rules = modeRulesFromConfig(config);

    GameServer server{loadMap(mapFilePath(config.map_path)), Slice{}, 1024};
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

// Puts `id`'s body on the stand of the first flag, so its next tick grabs the flag.
void standOnTheFlag(GameServer& server, std::uint64_t id) {
    for (PlayerState p : server.state().agents) {
        if (p.spawn.agent_id != id) continue;
        p.live.body.position = server.state().flags.front().spawn.stand;
        p.live.body.prev_position = p.live.body.position;
        ASSERT_TRUE(server.resetAgent(id, p));
    }
}

// The rabbit preset played to its score limit by a flag carrier: the match-end summary goes
// through the wire codec and the summary layout, and the winner's row leads the table with its
// banked points as the last cell.
TEST(RabbitPresetSmokeTest, TheCarriersBankedPointsLeadTheDecodedSummaryTable) {
    std::vector<std::string> warnings;
    GameConfig const config = loadGameConfigNamedSet("configs", "rabbit", &warnings);
    GameServer server{loadMap(mapFilePath(config.map_path)), Slice{}, 1024};
    server.setModeRules(modeRulesFromConfig(config));
    std::uint64_t const carrier = server.addAgent(makeAgent(0.0, 0.0));
    std::uint64_t const other = server.addAgent(makeAgent(3000.0, 0.0));
    server.joinQueue(carrier);
    server.joinQueue(other);
    bool live = false;
    for (int t = 0; t < k_tick_budget && !live; ++t) {
        if (server.match().phase == MatchPhase::k_warmup && !server.match().ready_forced) {
            ASSERT_TRUE(server.forceReady());
        }
        server.tick();
        live = server.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live);
    ASSERT_FALSE(server.state().flags.empty()) << "rabbit hole has a flag";

    std::vector<MatchSummary> summaries;
    std::int64_t banked = 0;
    bool held = false;
    for (int t = 0; t < k_score_limit_tick_budget && summaries.empty(); ++t) {
        bool const holding = flagIndexHeldBy(server.state().flags, carrier).has_value();
        held = held || holding;
        if (!holding && server.state().flags.front().live.phase == FlagPhase::k_home) {
            standOnTheFlag(server, carrier);
        }
        server.tick();
        summaries = server.matchSummaries();
        auto const it = server.match().agent_kills.find(carrier);
        banked = it == server.match().agent_kills.end() ? 0 : it->second;
    }
    ASSERT_TRUE(held) << "the carrier grabbed the flag";
    ASSERT_FALSE(summaries.empty()) << "the carrier reached the score limit";
    ASSERT_GT(banked, 0);

    MatchSummary const& sent = summaries.front();
    EXPECT_EQ(sent.winner_agent, carrier);
    MatchSummary const received = decodeMatchSummary(encodeMatchSummary(sent));
    EXPECT_EQ(received, sent);

    ui::MatchSummaryLayout const layout =
        ui::layoutMatchSummary(received, render::SpeedUnit::k_kmh);
    ASSERT_FALSE(layout.blocks.empty());
    ASSERT_FALSE(layout.blocks.front().players.empty());
    ui::SummaryPlayer const& first = layout.blocks.front().players.front();
    EXPECT_EQ(first.agent_id, carrier);
    EXPECT_TRUE(first.winner);
    ASSERT_EQ(layout.columns.back(), ui::SummaryColumnId::k_score);
    ASSERT_EQ(first.cells.size(), layout.columns.size());
    EXPECT_EQ(first.cells.back(), std::to_string(banked));
}

// The rabbit preset with a short clock: the ego (agent 0) banks a higher tally than a second
// agent below the score limit, the clock ends the match, and the ego is the winner on the
// decoded summary and on its own match-end banner.
TEST(RabbitPresetSmokeTest, TheEgoLeadingTheTallyAtTheTimeLimitWinsTheMatch) {
    std::vector<std::string> warnings;
    GameConfig const config = loadGameConfigNamedSet("configs", "rabbit", &warnings);
    ModeRules rules = modeRulesFromConfig(config);
    rules.time_limit_s = 3;
    WorldState initial;
    initial.rules.slice = Slice{};
    initial.agents = {makeAgent(0.0, 0.0)};
    initial.agents[0].spawn.agent_id = k_ego_agent_id;
    GameServer server{loadMap(mapFilePath(config.map_path)), initial, 1024};
    server.setModeRules(rules);
    std::uint64_t const other = server.addAgent(makeAgent(3000.0, 0.0));
    ASSERT_NE(other, k_ego_agent_id);
    server.joinQueue(k_ego_agent_id);
    server.joinQueue(other);
    bool live = false;
    for (int t = 0; t < k_tick_budget && !live; ++t) {
        if (server.match().phase == MatchPhase::k_warmup && !server.match().ready_forced) {
            ASSERT_TRUE(server.forceReady());
        }
        server.tick();
        live = server.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live);
    ASSERT_FALSE(server.state().flags.empty()) << "rabbit hole has a flag";

    std::vector<MatchSummary> summaries;
    std::optional<MatchEventData> end;
    std::map<std::uint64_t, std::int64_t> tally;
    for (int t = 0; t < k_tick_budget && summaries.empty(); ++t) {
        bool const holding = flagIndexHeldBy(server.state().flags, k_ego_agent_id).has_value();
        if (!holding && server.state().flags.front().live.phase == FlagPhase::k_home) {
            standOnTheFlag(server, k_ego_agent_id);
        }
        server.tick();
        summaries = server.matchSummaries();
        tally = server.match().agent_kills;
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_match_end) end = e;
        }
    }
    ASSERT_FALSE(summaries.empty()) << "the clock ends the match";
    ASSERT_TRUE(end.has_value());
    std::int64_t const ego_banked = tally.contains(k_ego_agent_id) ? tally.at(k_ego_agent_id) : 0;
    std::int64_t const other_banked = tally.contains(other) ? tally.at(other) : 0;
    ASSERT_GT(ego_banked, other_banked) << "setup: the ego leads the tally";
    ASSERT_LT(ego_banked, static_cast<std::int64_t>(rules.score_limit))
        << "setup: the clock, not the score limit, ends the match";

    MatchSummary const received = decodeMatchSummary(encodeMatchSummary(summaries.front()));
    EXPECT_EQ(received, summaries.front());
    EXPECT_EQ(received.winner_agent, std::optional<std::uint64_t>{k_ego_agent_id});
    ui::MatchSummaryLayout const layout =
        ui::layoutMatchSummary(received, render::SpeedUnit::k_kmh);
    EXPECT_EQ(layout.verdict, server.nameOf(k_ego_agent_id) + " WINS");

    MatchBanner const banner = matchBannerFor(*end, MatchBannerViewer{k_ego_agent_id, 0});
    EXPECT_EQ(banner.kind, MatchBannerKind::k_match_won);
    EXPECT_STREQ(banner.text, "MATCH WON");
}

}  // namespace
}  // namespace unbound
