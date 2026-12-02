/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameServer::spotLines() / spots() from game_server.hpp: agent A (team 1) holds its wrist laser
// on enemy B (team 2) until stepWorld writes B into A's laser_mark, per mode. Positions are setup
// only. Spot points: the spotter's scoreboardScore and k_map summary score grow by the spot's
// k_base_actions entry while the match is live.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/rules/role_points.hpp"
#include "src/unbound/rules/spotting.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/match_stats.hpp"

namespace unbound {
namespace {

constexpr double k_spotter_mm = 20'000.0;
constexpr double k_target_mm = 26'000.0;
constexpr int k_tick_budget = 1'000;

PlayerState const* bodyOf(GameServer const& server, std::uint64_t id) {
    for (PlayerState const& p : server.state().agents) {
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

struct Rig {
    GameServer server;
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    std::vector<ChatLine> lines;  // every tick's spotLines(), accumulated
    std::vector<Spot> spots;      // every tick's spots(), accumulated

    static GameMap mapFor(ModeKind kind) {
        GameMap map = makeFlatMap();
        if (kind == ModeKind::k_ctf) {
            map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
            map.objectives.push_back(
                MapObjective{ObjectiveKind::k_flag_stand, 2, 60'000.0, 0.0, 0.0});
        }
        return map;
    }

    explicit Rig(ModeKind kind, suit::SuitType target_suit = suit::SuitType::k_medium,
                 void (*tweak)(ModeRules&) = nullptr)
        : server(mapFor(kind), Slice{}, 1024) {
        ModeRules rules = rulesFor(kind);
        rules.warmup_s = 0;
        rules.time_limit_s = 0;
        rules.score_limit = 0;
        if (tweak != nullptr) tweak(rules);
        server.setModeRules(rules);
        a = server.addAgent(makeAgent(k_spotter_mm, 0.0));
        b = server.addAgent(makeAgent(k_target_mm, 0.0, 0, target_suit));
        if (rules.team_count > 0) {
            EXPECT_TRUE(server.assignTeam(a, 1));
            EXPECT_TRUE(server.assignTeam(b, 2));
        }
        for (int t = 0; t < k_tick_budget && server.match().phase != MatchPhase::k_live; ++t) {
            tick();
        }
        server.resetAgent(a, makeAgent(k_spotter_mm, 0.0, a));
        server.resetAgent(b, makeAgent(k_target_mm, 0.0, b, target_suit));
        lines.clear();
        spots.clear();
    }

    void tick() {
        server.tick();
        lines.insert(lines.end(), server.spotLines().begin(), server.spotLines().end());
        spots.insert(spots.end(), server.spots().begin(), server.spots().end());
    }

    bool marked() const {
        PlayerState const* body = bodyOf(server, a);
        return body != nullptr && body->live.look.laser_mark == std::optional<std::uint64_t>{b};
    }

    // Holds A's laser on B until the mark is written; false when it never is.
    bool laserUntilMarked() {
        for (int t = 0; t < k_tick_budget && !marked(); ++t) {
            holdLaser();
        }
        return marked();
    }

    void holdLaser() {
        if (bodyOf(server, a) == nullptr || bodyOf(server, b) == nullptr) return;
        server.setInput(a, laserOn(*bodyOf(server, a), *bodyOf(server, b)));
        tick();
    }
};

bool contains(std::string const& text, std::string_view word) {
    return text.find(word) != std::string::npos;
}

TEST(GameServerSpotTest, ACtfLaserMarkGivesOneTeamLineFromTheSpotterAboutTheTarget) {
    Rig rig(ModeKind::k_ctf);
    ASSERT_TRUE(rig.laserUntilMarked()) << "test setup: stepWorld must write the laser mark";
    ASSERT_EQ(rig.lines.size(), 1u);
    EXPECT_EQ(rig.lines[0].from_agent, rig.a);
    EXPECT_EQ(rig.lines[0].scope, ChatScope::k_team);
    EXPECT_TRUE(rig.lines[0].text.starts_with("Spotted ")) << rig.lines[0].text;
    EXPECT_TRUE(contains(rig.lines[0].text, suit::describe(suit::SuitType::k_medium).display_name))
        << rig.lines[0].text;
    EXPECT_TRUE(contains(rig.lines[0].text, playerRoleName(PlayerRole::k_flex)))
        << rig.lines[0].text;
}

TEST(GameServerSpotTest, SpotsMatchTheLinesOneForOne) {
    Rig rig(ModeKind::k_ctf);
    ASSERT_TRUE(rig.laserUntilMarked());
    ASSERT_EQ(rig.spots.size(), rig.lines.size());
    ASSERT_EQ(rig.spots.size(), 1u);
    EXPECT_EQ(rig.spots[0], (Spot{rig.a, rig.b}));
}

TEST(GameServerSpotTest, EveryLineNamesItsSpotsTarget) {
    for (ModeKind const kind : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        Rig rig(kind);
        ASSERT_TRUE(rig.laserUntilMarked()) << static_cast<int>(kind);
        ASSERT_EQ(rig.spots.size(), rig.lines.size());
        ASSERT_FALSE(rig.lines.empty());
        for (std::size_t i = 0; i < rig.lines.size(); ++i) {
            EXPECT_EQ(rig.lines[i].spotted_agent,
                      std::optional<std::uint64_t>{rig.spots[i].target});
            EXPECT_EQ(rig.lines[i].spotted_agent, std::optional<std::uint64_t>{rig.b});
        }
    }
}

TEST(GameServerSpotTest, TheCtfLineCarriesTheTargetsPickedRole) {
    Rig rig(ModeKind::k_ctf);
    ASSERT_TRUE(rig.server.setAgentRole(rig.b, PlayerRole::k_capper));
    ASSERT_TRUE(rig.laserUntilMarked());
    ASSERT_EQ(rig.lines.size(), 1u);
    EXPECT_TRUE(contains(rig.lines[0].text, playerRoleName(PlayerRole::k_capper)))
        << rig.lines[0].text;
}

TEST(GameServerSpotTest, TheTdmLineHasNoRoleWord) {
    Rig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.laserUntilMarked());
    ASSERT_EQ(rig.lines.size(), 1u);
    EXPECT_EQ(rig.lines[0].from_agent, rig.a);
    EXPECT_EQ(rig.lines[0].scope, ChatScope::k_team);
    for (PlayerRole const role : {PlayerRole::k_flex, PlayerRole::k_capper, PlayerRole::k_offense,
                                  PlayerRole::k_defense, PlayerRole::k_on_flag}) {
        EXPECT_FALSE(contains(rig.lines[0].text, playerRoleName(role))) << rig.lines[0].text;
    }
}

TEST(GameServerSpotTest, RoamAndFfaHaveNoSpotLines) {
    for (ModeKind const kind : {ModeKind::k_roam, ModeKind::k_ffa}) {
        Rig rig(kind);
        ASSERT_TRUE(rig.laserUntilMarked()) << static_cast<int>(kind);
        for (int t = 0; t < 10; ++t) rig.holdLaser();
        EXPECT_TRUE(rig.lines.empty()) << static_cast<int>(kind);
        EXPECT_TRUE(rig.spots.empty()) << static_cast<int>(kind);
    }
}

TEST(GameServerSpotTest, SpotLinesNeverEnterRecentChat) {
    Rig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.laserUntilMarked());
    ASSERT_EQ(rig.lines.size(), 1u);
    for (ChatLine const& l : rig.server.recentChat()) {
        EXPECT_NE(l.text, rig.lines[0].text);
    }
}

TEST(GameServerSpotTest, OnlyTheSpottersTeamAndNotTheTargetSeeTheLine) {
    Rig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.laserUntilMarked());
    ASSERT_EQ(rig.lines.size(), 1u);
    EXPECT_TRUE(rig.server.chatVisibleTo(rig.lines[0], rig.a));
    EXPECT_FALSE(rig.server.chatVisibleTo(rig.lines[0], rig.b));
}

TEST(GameServerSpotTest, SetModeRulesEmptiesTheSpotMemory) {
    Rig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.laserUntilMarked());
    ASSERT_EQ(rig.lines.size(), 1u);
    rig.holdLaser();
    ASSERT_EQ(rig.lines.size(), 1u) << "a held mark spots once";
    ModeRules rules = rig.server.modeRules();
    rig.server.setModeRules(rules);
    for (int t = 0; t < 5 && rig.lines.size() < 2; ++t) rig.holdLaser();
    ASSERT_TRUE(rig.marked());
    EXPECT_EQ(rig.lines.size(), 2u) << "the held mark is new again to an emptied memory";
}

TEST(GameServerSpotTest, ResetWorldEmptiesTheSpotMemory) {
    Rig rig(ModeKind::k_tdm);
    ASSERT_TRUE(rig.laserUntilMarked());
    ASSERT_EQ(rig.lines.size(), 1u);
    rig.server.resetWorld(rig.server.map(), rig.server.state());
    for (int t = 0; t < 5 && rig.lines.size() < 2; ++t) rig.holdLaser();
    ASSERT_TRUE(rig.marked());
    EXPECT_EQ(rig.lines.size(), 2u) << "the held mark is new again to an emptied memory";
}

// --- Spot points ---------------------------------------------------------------------------

std::int64_t spotPoints(BaseAction action) {
    return k_base_actions[static_cast<std::size_t>(action)] / 1000;
}

// A's scoreboardScore after its laser marks B minus before.
std::int64_t scoreGainOfOneMark(Rig& rig) {
    std::int64_t const before = rig.server.scoreboardScore(rig.a);
    EXPECT_TRUE(rig.laserUntilMarked()) << "test setup: stepWorld must write the laser mark";
    EXPECT_EQ(rig.spots.size(), 1u);
    return rig.server.scoreboardScore(rig.a) - before;
}

TEST(GameServerSpotPointsTest, ATdmSpotAddsTheOtherSpotToTheSpottersScore) {
    Rig rig(ModeKind::k_tdm);
    ASSERT_EQ(rig.server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(scoreGainOfOneMark(rig), spotPoints(BaseAction::k_spot_other));
    EXPECT_GE(spotPoints(BaseAction::k_spot_other), 1) << "a spot shows on the scoreboard";
}

TEST(GameServerSpotPointsTest, ACtfSpotOfAFlexAddsTheOtherSpot) {
    Rig rig(ModeKind::k_ctf);
    ASSERT_EQ(rig.server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(scoreGainOfOneMark(rig), spotPoints(BaseAction::k_spot_other));
}

TEST(GameServerSpotPointsTest, ACtfSpotOfACapperAddsTheCapperSpot) {
    Rig rig(ModeKind::k_ctf);
    ASSERT_EQ(rig.server.match().phase, MatchPhase::k_live);
    ASSERT_TRUE(rig.server.setAgentRole(rig.b, PlayerRole::k_capper));
    EXPECT_EQ(scoreGainOfOneMark(rig), spotPoints(BaseAction::k_spot_capper));
}

TEST(GameServerSpotPointsTest, ASpotInWarmupAddsNothing) {
    Rig rig(ModeKind::k_tdm, suit::SuitType::k_medium, [](ModeRules& r) { r.warmup_s = 3600; });
    ASSERT_EQ(rig.server.match().phase, MatchPhase::k_warmup);
    EXPECT_EQ(scoreGainOfOneMark(rig), 0);
    EXPECT_EQ(rig.server.match().phase, MatchPhase::k_warmup);
}

TEST(GameServerSpotPointsTest, ASecondRestOnTheSameTargetInsideItsCooldownPaysNothingMore) {
    Rig rig(ModeKind::k_tdm);
    ASSERT_EQ(rig.server.match().phase, MatchPhase::k_live);
    std::int64_t const before = rig.server.scoreboardScore(rig.a);
    ASSERT_TRUE(rig.laserUntilMarked());
    std::int64_t const after_first = rig.server.scoreboardScore(rig.a);
    ASSERT_EQ(after_first - before, spotPoints(BaseAction::k_spot_other));
    for (int t = 0; t < 50 && rig.marked(); ++t) {
        rig.server.setInput(rig.a, PlayerInputState{});
        rig.tick();
    }
    ASSERT_FALSE(rig.marked()) << "test setup: releasing the laser must clear the mark";
    ASSERT_TRUE(rig.laserUntilMarked());
    EXPECT_EQ(rig.spots.size(), 1u) << "the target cooldown lets no second spot through";
    EXPECT_EQ(rig.server.scoreboardScore(rig.a), after_first);
}

TEST(GameServerSpotPointsTest, ATdmMapSummaryRowScoreIsScoreForPlusTheSpotPoints) {
    Rig rig(ModeKind::k_tdm, suit::SuitType::k_medium, [](ModeRules& r) {
        r.time_limit_s = 3;
        r.overtime_min = 0;
    });
    ASSERT_EQ(rig.server.match().phase, MatchPhase::k_live);
    ASSERT_TRUE(rig.laserUntilMarked());
    ASSERT_EQ(rig.server.match().phase, MatchPhase::k_live) << "test setup: spot before the clock";
    std::optional<MatchSummary> summary;
    for (int t = 0; t < k_tick_budget && !summary; ++t) {
        rig.server.setInput(rig.a, PlayerInputState{});
        rig.tick();
        for (MatchSummary const& s : rig.server.matchSummaries()) {
            if (s.kind == MatchSummaryKind::k_map) summary = s;
        }
    }
    ASSERT_TRUE(summary.has_value()) << "test setup: the clock must end the map";
    auto const row = std::find_if(summary->rows.begin(), summary->rows.end(),
                                  [&](SummaryRow const& r) { return r.agent_id == rig.a; });
    ASSERT_NE(row, summary->rows.end());
    EXPECT_EQ(row->stats.extra_points_milli,
              k_base_actions[static_cast<std::size_t>(BaseAction::k_spot_other)]);
    EXPECT_EQ(row->score,
              scoreFor(row->base.kills, row->base.damage_dealt, row->base.captures,
                       row->base.returns, scoreWeightsFor(rig.server.modeRules().scoring)) +
                  spotPoints(BaseAction::k_spot_other));
}

}  // namespace
}  // namespace unbound
