/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke test, through GameServer as the app drives it: in a live ffa match with flag scoring (the
// MERC flag on its stand), agent A grabs the flag while agent B stands just outside the real touch
// radius but inside the denial radius. The tick records the denial, A's match-table row and the
// end-screen award; with B beyond the denial radius nothing is recorded. Positions are setup only.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

#include "src/unbound/rules/awards.hpp"
#include "src/unbound/rules/match_stats.hpp"
#include "src/unbound/server/flag_denials.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr double k_stand_mm = 0.0;
constexpr int k_tick_budget = 1'000;
constexpr std::size_t k_rows = 16;

struct Pair {
    std::uint64_t a = 0;
    std::uint64_t b = 0;
};

bool holds(GameServer const& server, std::uint64_t id) {
    return std::ranges::any_of(server.state().flags,
                               [id](FlagState const& f) { return f.live.holder == id; });
}

// A live ffa match with the MERC flag; B is placed `b_mm` from the stand, then A on it, then one
// tick runs.
Pair grabWithBAt(GameServer& server, double b_mm, std::uint32_t warmup_s = 0) {
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.warmup_s = warmup_s;
    rules.time_limit_s = 0;
    rules.score_limit = 0;
    rules.flag_kill_holder = rules.flag_kill_others + 1;
    server.setModeRules(rules);
    Pair r;
    r.a = server.addAgent(makeAgent(k_stand_mm + 30'000.0, 0.0));
    r.b = server.addAgent(makeAgent(k_stand_mm - 30'000.0, 0.0));
    for (int t = 0;
         warmup_s == 0 && t < k_tick_budget && server.match().phase != MatchPhase::k_live; ++t) {
        server.tick();
    }
    if (warmup_s == 0) EXPECT_EQ(server.match().phase, MatchPhase::k_live);
    EXPECT_FALSE(server.state().flags.empty()) << "test setup: the MERC flag is seeded";
    server.resetAgent(r.b, makeAgent(k_stand_mm + b_mm, 0.0, r.b));
    server.resetAgent(r.a, makeAgent(k_stand_mm, 0.0, r.a));
    server.tick();
    return r;
}

GameMap standMap() {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 0, k_stand_mm, 0.0, 0.0});
    return map;
}

TEST(FlagDenialSmokeTest, AGrabBesideAnEnemyInsideTheDenialRadiusRecordsTheDenialAndTheAward) {
    double const grab = k_flag_grab_radius_mm.numerical_value_in(mm);
    double const denial = k_flag_denial_radius_mm.numerical_value_in(mm);
    GameServer server(standMap(), Slice{}, 1024);
    Pair const r = grabWithBAt(server, std::round((grab + denial) / 2.0));
    ASSERT_TRUE(holds(server, r.a)) << "test setup: A must grab the flag";

    std::vector<FlagDenial> const& denials = server.flagDenials();
    ASSERT_EQ(denials.size(), 1u);
    EXPECT_EQ(denials[0].kind, FlagDenialKind::k_denial);
    EXPECT_EQ(denials[0].actor, r.a);
    EXPECT_EQ(denials[0].denied, r.b);
    EXPECT_QUANTITY_EQ(0 * ns, denials[0].margin);

    auto const row = server.matchStats().match.rows.find(r.a);
    ASSERT_NE(row, server.matchStats().match.rows.end());
    EXPECT_TRUE(row->second.closest_flag_denial.set);
    EXPECT_EQ(row->second.closest_flag_denial.other_agent, r.b);

    std::vector<Award> const awards =
        pickAwards(ModeKind::k_ffa, buildSummaryRows(server.matchStats().match, k_rows, {}));
    auto const award = std::ranges::find_if(
        awards, [](Award const& a) { return a.kind == AwardKind::k_closest_flag_denial; });
    ASSERT_NE(award, awards.end());
    EXPECT_EQ(award->agent_id, r.a);

    // The next tick has no grab: the list is that tick's, so empty.
    server.tick();
    EXPECT_TRUE(server.flagDenials().empty());
}

// The grab tick's match events carry A's k_flag_taken, then one k_flag_denial naming A as the
// denier, B as the denied, the flag's own team (0, the MERC flag) and the margin in whole ms.
TEST(FlagDenialSmokeTest, TheGrabTickEmitsTheFlagTakenThenAFlagDenialEvent) {
    double const grab = k_flag_grab_radius_mm.numerical_value_in(mm);
    double const denial = k_flag_denial_radius_mm.numerical_value_in(mm);
    GameServer server(standMap(), Slice{}, 1024);
    Pair const r = grabWithBAt(server, std::round((grab + denial) / 2.0));
    ASSERT_TRUE(holds(server, r.a)) << "test setup: A must grab the flag";
    ASSERT_EQ(server.flagDenials().size(), 1u);

    std::vector<MatchEventData> const& events = server.matchEvents();
    auto const taken = std::ranges::find_if(events, [&](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_flag_taken && e.subject_agent == r.a;
    });
    ASSERT_NE(taken, events.end()) << "A's grab is a k_flag_taken";
    auto const denial_count = std::ranges::count_if(
        events, [](MatchEventData const& e) { return e.kind == MatchEventKind::k_flag_denial; });
    EXPECT_EQ(denial_count, 1);
    auto const denied = std::ranges::find_if(
        events, [](MatchEventData const& e) { return e.kind == MatchEventKind::k_flag_denial; });
    ASSERT_NE(denied, events.end());
    EXPECT_GT(denied - events.begin(), taken - events.begin()) << "the denial follows the grab";
    EXPECT_EQ(denied->subject_agent, r.a);
    EXPECT_EQ(denied->other_agent, r.b);
    EXPECT_EQ(denied->winner_team, 0);
    EXPECT_EQ(denied->detail, 0);
    EXPECT_EQ(denied->distance_mm, 0);
    EXPECT_QUANTITY_EQ(server.flagDenials()[0].margin, denied->value * ms);

    // The next tick has no grab: no denial event.
    server.tick();
    EXPECT_TRUE(std::ranges::none_of(server.matchEvents(), [](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_flag_denial;
    }));
}

TEST(FlagDenialSmokeTest, AGrabWithTheEnemyBeyondTheDenialRadiusRecordsNothing) {
    double const denial = k_flag_denial_radius_mm.numerical_value_in(mm);
    GameServer server(standMap(), Slice{}, 1024);
    Pair const r = grabWithBAt(server, std::round(denial + 500.0));
    ASSERT_TRUE(holds(server, r.a)) << "test setup: A must grab the flag";
    EXPECT_TRUE(server.flagDenials().empty());
    auto const row = server.matchStats().match.rows.find(r.a);
    if (row != server.matchStats().match.rows.end()) {
        EXPECT_FALSE(row->second.closest_flag_denial.set);
    }
}

TEST(FlagDenialSmokeTest, AQualifyingGrabOutsideTheLivePhaseRecordsNoDenial) {
    double const grab = k_flag_grab_radius_mm.numerical_value_in(mm);
    double const denial = k_flag_denial_radius_mm.numerical_value_in(mm);
    GameServer server(standMap(), Slice{}, 1024);
    Pair const r = grabWithBAt(server, std::round((grab + denial) / 2.0), 600);
    ASSERT_NE(server.match().phase, MatchPhase::k_live) << "test setup: still in warmup";
    ASSERT_TRUE(holds(server, r.a)) << "test setup: A must grab the flag in warmup";
    EXPECT_TRUE(server.flagDenials().empty());
}

}  // namespace
}  // namespace unbound
