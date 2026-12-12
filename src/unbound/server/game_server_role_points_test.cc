/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameServer::scoreboardScore, matchStats and matchSummaries with role points, from
// game_server.hpp: a defense-role agent A (team 1) kills a capper-role enemy B (team 2) through
// the server, far from both flags, in CTF; the same kill in TDM. Positions are setup only.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/stats.hpp"

namespace unbound {
namespace {

constexpr double k_a_mm = 20'000.0;
constexpr double k_b_mm = 23'000.0;
constexpr int k_tick_budget = 2'000;

// One point of armor, so a single burst decides it.
PlayerState duelist(double x_mm, std::uint64_t id) {
    PlayerState p = makeAgent(x_mm, 0.0, id, suit::SuitType::k_medium);
    p.live.vitals.armor = 1;
    p.live.vitals.shield = 0;
    return p;
}

// Flag stands far beyond the near-flag radius of both agents.
GameMap mapFor(ModeKind kind) {
    GameMap map = makeFlatMap();
    if (kind == ModeKind::k_ctf) {
        map.objectives.push_back(
            MapObjective{ObjectiveKind::k_flag_stand, 1, -600'000.0, 0.0, 0.0});
        map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 700'000.0, 0.0, 0.0});
    }
    return map;
}

struct Rig {
    GameServer server;
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    bool live = false;

    explicit Rig(ModeKind kind, std::uint32_t time_limit_s = 0, void (*tweak)(ModeRules&) = nullptr)
        : server(mapFor(kind), Slice{}, 1024) {
        ModeRules rules = rulesFor(kind);
        rules.warmup_s = 0;
        rules.time_limit_s = time_limit_s;
        rules.score_limit = 0;
        rules.overtime_min = 0;  // a tied clock ends the map
        if (tweak != nullptr) tweak(rules);
        server.setModeRules(rules);
        a = server.addAgent(duelist(k_a_mm, 0));
        b = server.addAgent(duelist(k_b_mm, 0));
        EXPECT_TRUE(server.assignTeam(a, 1));
        EXPECT_TRUE(server.assignTeam(b, 2));
        for (int t = 0; t < k_tick_budget && server.match().phase != MatchPhase::k_live; ++t) {
            server.tick();
        }
        live = server.match().phase == MatchPhase::k_live;
        server.resetAgent(a, duelist(k_a_mm, a));
        server.resetAgent(b, duelist(k_b_mm, b));
    }

    // Fires A's chaingun at B until B's body is gone; false when the budget runs out.
    bool killB() {
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.fire_held = true;
        in.controls.aim_target = Vec3Point<ExactLength>{23'000 * mm, 0 * mm, 1'500 * mm};
        for (int t = 0; t < 400; ++t) {
            in.controls.tick = server.state().tick;
            server.setInput(a, in);
            server.tick();
            if (!hasAgent(server.state(), b)) {
                server.setInput(a, PlayerInputState{});
                return true;
            }
        }
        server.setInput(a, PlayerInputState{});
        return false;
    }

    std::int64_t statsScore(std::uint64_t id) const {
        auto const it = server.stats().find(id);
        if (it == server.stats().end()) return 0;
        PlayerStats const& st = it->second;
        return scoreFor(st.kills, st.damage_dealt, st.captures, st.returns,
                        scoreWeightsFor(server.modeRules().scoring));
    }

    std::int64_t extraMilli(std::uint64_t id) const {
        auto const it = server.matchStats().map.rows.find(id);
        return it == server.matchStats().map.rows.end() ? 0 : it->second.extra_points_milli;
    }
};

TEST(GameServerRolePointsTest, ACtfScoreboardScoreAddsTheMapTablesExtraPoints) {
    Rig rig(ModeKind::k_ctf);
    ASSERT_TRUE(rig.live);
    ASSERT_TRUE(rig.server.setAgentRole(rig.a, PlayerRole::k_defense));
    ASSERT_TRUE(rig.server.setAgentRole(rig.b, PlayerRole::k_capper));
    ASSERT_TRUE(rig.killB());
    ASSERT_GT(rig.extraMilli(rig.a), 0) << "the capper kill credits the defense killer";
    EXPECT_EQ(rig.server.scoreboardScore(rig.a),
              rig.statsScore(rig.a) + rig.extraMilli(rig.a) / 1000);
    EXPECT_EQ(rig.server.scoreboardScore(rig.b),
              rig.statsScore(rig.b) + rig.extraMilli(rig.b) / 1000);
}

TEST(GameServerRolePointsTest, TheCapperKillIsCreditedToBothTables) {
    Rig rig(ModeKind::k_ctf);
    ASSERT_TRUE(rig.live);
    ASSERT_TRUE(rig.server.setAgentRole(rig.a, PlayerRole::k_defense));
    ASSERT_TRUE(rig.server.setAgentRole(rig.b, PlayerRole::k_capper));
    ASSERT_TRUE(rig.killB());
    ASSERT_TRUE(rig.server.matchStats().match.rows.contains(rig.a));
    EXPECT_EQ(rig.server.matchStats().match.rows.at(rig.a).extra_points_milli,
              rig.extraMilli(rig.a));
}

TEST(GameServerRolePointsTest, ACtfSummaryRowScoreAddsItsExtraPoints) {
    Rig rig(ModeKind::k_ctf, /*time_limit_s=*/8);
    ASSERT_TRUE(rig.live);
    ASSERT_TRUE(rig.server.setAgentRole(rig.a, PlayerRole::k_defense));
    ASSERT_TRUE(rig.server.setAgentRole(rig.b, PlayerRole::k_capper));
    ASSERT_TRUE(rig.killB());
    std::vector<MatchSummary> summaries;
    for (int t = 0; t < k_tick_budget && summaries.empty(); ++t) {
        rig.server.tick();
        summaries = rig.server.matchSummaries();
    }
    ASSERT_FALSE(summaries.empty()) << "the time limit ends the map";
    ScoringKind const scoring = rig.server.modeRules().scoring;
    for (MatchSummary const& s : summaries) {
        auto const row = std::find_if(s.rows.begin(), s.rows.end(),
                                      [&](SummaryRow const& r) { return r.agent_id == rig.a; });
        ASSERT_NE(row, s.rows.end());
        EXPECT_GT(row->stats.extra_points_milli, 0);
        for (SummaryRow const& r : s.rows) {
            EXPECT_EQ(r.score, scoreFor(r.base.kills, r.base.damage_dealt, r.base.captures,
                                        r.base.returns, scoreWeightsFor(scoring)) +
                                   r.stats.extra_points_milli / 1000)
                << r.agent_id;
        }
    }
}

TEST(GameServerRolePointsTest, TdmHasNoRolesNoExtraPointsAndTheScoreIsUnchanged) {
    Rig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.live);
    EXPECT_FALSE(rig.server.setAgentRole(rig.a, PlayerRole::k_defense));
    ASSERT_TRUE(rig.killB());
    EXPECT_EQ(rig.extraMilli(rig.a), 0);
    ASSERT_GT(rig.statsScore(rig.a), 0);
    EXPECT_EQ(rig.server.scoreboardScore(rig.a), rig.statsScore(rig.a));
}

TEST(GameServerRolePointsTest, RolePointsStayOnTheScoreboardUntilTheNextGoLive) {
    Rig rig(ModeKind::k_ctf, /*time_limit_s=*/8, [](ModeRules& r) {
        r.warmup_s = 2;
        r.intermission_s = 2;
    });
    ASSERT_TRUE(rig.live);
    ASSERT_TRUE(rig.server.setAgentRole(rig.a, PlayerRole::k_defense));
    ASSERT_TRUE(rig.server.setAgentRole(rig.b, PlayerRole::k_capper));
    ASSERT_TRUE(rig.killB());
    std::int64_t const earned = rig.server.scoreboardScore(rig.a);
    ASSERT_GT(rig.extraMilli(rig.a), 0) << "test setup: the capper kill pays role points";
    ASSERT_GT(earned, rig.statsScore(rig.a)) << "test setup: the role points show on the score";
    int intermission_ticks = 0;
    int warmup_ticks = 0;
    for (int t = 0; t < 4 * k_tick_budget; ++t) {
        rig.server.tick();
        MatchPhase const phase = rig.server.match().phase;
        if (phase == MatchPhase::k_intermission) {
            ++intermission_ticks;
            EXPECT_EQ(rig.server.scoreboardScore(rig.a), earned) << "intermission tick " << t;
        } else if (phase == MatchPhase::k_warmup && intermission_ticks > 0) {
            ++warmup_ticks;
            EXPECT_EQ(rig.server.scoreboardScore(rig.a), earned) << "warmup tick " << t;
        } else if (phase == MatchPhase::k_live && warmup_ticks > 0) {
            break;
        }
    }
    ASSERT_GT(intermission_ticks, 0) << "test setup: the time limit must end the match";
    ASSERT_GT(warmup_ticks, 0) << "test setup: the intermission must lead to a warmup";
    ASSERT_EQ(rig.server.match().phase, MatchPhase::k_live)
        << "test setup: the warmup must go live";
    EXPECT_EQ(rig.extraMilli(rig.a), 0);
    EXPECT_EQ(rig.server.scoreboardScore(rig.a), 0);
}

}  // namespace
}  // namespace unbound
