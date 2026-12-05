/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spawn_gate.hpp"

#include <cstdint>
#include <optional>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/suit_cap.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"

// spawnRefusal over a hand-built k_lives match: the refusing case, then each condition of its
// \detail toggled alone.
namespace unbound {
namespace {

constexpr std::uint64_t k_agent = 5;

MatchState outOfLives() {
    MatchState m;
    m.rules.kind = ModeKind::k_tdm;
    m.rules.team_count = 2;
    m.rules.scoring = ScoringKind::k_lives;
    m.rules.life = LifeKind::k_continuous;
    m.rules.score_limit = 3;
    m.phase = MatchPhase::k_live;
    m.team_scores[1] = 3;
    m.team_scores[2] = 0;
    return m;
}

WorldState withBodyOf(std::uint64_t id, std::uint8_t team) {
    WorldState w;
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    w.agents.push_back(p);
    return w;
}

TEST(SpawnGateTest, ABodilessAgentOfALiveKLivesTeamAtZeroIsRefused) {
    std::optional<SpawnRefusal> const r =
        spawnRefusal(outOfLives(), WorldState{}, k_agent, 2, suit::SuitType::k_light);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->kind, SpawnRefusalKind::k_no_lives);
    EXPECT_EQ(r->team_id, 2);
}

TEST(SpawnGateTest, AnotherScoringKindIsNeverRefused) {
    for (ScoringKind const kind : {ScoringKind::k_none, ScoringKind::k_kills, ScoringKind::k_rounds,
                                   ScoringKind::k_captures}) {
        MatchState m = outOfLives();
        m.rules.scoring = kind;
        EXPECT_FALSE(spawnRefusal(m, WorldState{}, k_agent, 2, suit::SuitType::k_light).has_value())
            << static_cast<int>(kind);
    }
}

TEST(SpawnGateTest, WarmupAndIntermissionAreNeverRefused) {
    for (MatchPhase const phase : {MatchPhase::k_warmup, MatchPhase::k_intermission}) {
        MatchState m = outOfLives();
        m.phase = phase;
        EXPECT_FALSE(
            spawnRefusal(m, WorldState{}, k_agent, 2, suit::SuitType::k_light).has_value());
    }
}

TEST(SpawnGateTest, ATeamOutsideTheNumberedTeamsIsNeverRefused) {
    MatchState m = outOfLives();
    m.team_scores[0] = 0;
    m.team_scores[3] = 0;
    EXPECT_FALSE(spawnRefusal(m, WorldState{}, k_agent, 0, suit::SuitType::k_light).has_value());
    EXPECT_FALSE(spawnRefusal(m, WorldState{}, k_agent, 3, suit::SuitType::k_light).has_value());
    EXPECT_FALSE(spawnRefusal(m, WorldState{}, k_agent, k_spectator_team, suit::SuitType::k_light)
                     .has_value());
}

TEST(SpawnGateTest, ATeamWithLivesLeftIsNotRefused) {
    MatchState m = outOfLives();
    m.team_scores[2] = 1;
    EXPECT_FALSE(spawnRefusal(m, WorldState{}, k_agent, 2, suit::SuitType::k_light).has_value());
}

TEST(SpawnGateTest, ALivingAgentsRespawnInPlaceIsNotRefused) {
    EXPECT_FALSE(
        spawnRefusal(outOfLives(), withBodyOf(k_agent, 2), k_agent, 2, suit::SuitType::k_light)
            .has_value());
    EXPECT_TRUE(
        spawnRefusal(outOfLives(), withBodyOf(k_agent + 1, 2), k_agent, 2, suit::SuitType::k_light)
            .has_value())
        << "someone else's body does not count";
}

TEST(SpawnGateTest, TheLineNamesTheTeam) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_EQ(spawnRefusalLine(SpawnRefusal{SpawnRefusalKind::k_no_lives, team}),
                  "no lives left for " + std::string(k_team_names[team]));
    }
}

TEST(SpawnGateTest, TheLineNamesATeamPastTheNamedOnesByItsDisplayName) {
    std::uint8_t const team = k_spectator_team;
    EXPECT_EQ(spawnRefusalLine(SpawnRefusal{SpawnRefusalKind::k_no_lives, team}),
              "no lives left for " + teamDisplayName(team));
}

// k_suit_full over a live k_lives match with lives left, so only the cap can refuse. Team 2's
// thirds are light 3, medium 2, heavy 1.
using suit::SuitType;

MatchState capped() {
    MatchState m = outOfLives();
    m.team_scores[2] = 3;
    m.rules.suit_cap_thirds = {3, 2, 1};
    return m;
}

void addBody(WorldState& w, std::uint64_t id, std::uint8_t team, SuitType s) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    p.spawn.suit_type = s;
    w.agents.push_back(p);
}

TEST(SpawnGateSuitTest, NoLivesTakesPrecedenceOverAFullSuit) {
    MatchState m = outOfLives();
    m.rules.suit_cap_thirds = {0, 0, 0};
    std::optional<SpawnRefusal> const r =
        spawnRefusal(m, WorldState{}, k_agent, 2, SuitType::k_heavy);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->kind, SpawnRefusalKind::k_no_lives);
}

TEST(SpawnGateSuitTest, AZeroThirdsSuitIsRefusedWithItsSuitTeamAndCap) {
    MatchState m = capped();
    m.rules.suit_cap_thirds = {0, 3, 0};
    std::optional<SpawnRefusal> const r =
        spawnRefusal(m, WorldState{}, std::nullopt, 2, SuitType::k_light);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->kind, SpawnRefusalKind::k_suit_full);
    EXPECT_EQ(r->team_id, 2);
    EXPECT_EQ(r->suit, SuitType::k_light);
    EXPECT_EQ(r->cap, suitCap(0, 1));
    EXPECT_FALSE(spawnRefusal(m, WorldState{}, std::nullopt, 2, SuitType::k_medium).has_value());
}

TEST(SpawnGateSuitTest, AnIdlessRequesterAddsOneToTheTeam) {
    // Three bodies, one heavy: n = 4 -> heavy cap 2, one taken -> allowed. Counting only the
    // three bodies would cap heavy at 1 and refuse.
    WorldState w;
    addBody(w, 1, 2, SuitType::k_heavy);
    addBody(w, 2, 2, SuitType::k_light);
    addBody(w, 3, 2, SuitType::k_light);
    EXPECT_FALSE(spawnRefusal(capped(), w, std::nullopt, 2, SuitType::k_heavy).has_value());
}

TEST(SpawnGateSuitTest, ARequesterWithABodyOnTheTeamIsNotCountedTwice) {
    // Body 3 re-asks heavy: n = 3 -> heavy cap 1, body 1 holds it -> refused.
    WorldState w;
    addBody(w, 1, 2, SuitType::k_heavy);
    addBody(w, 2, 2, SuitType::k_light);
    addBody(w, 3, 2, SuitType::k_light);
    std::optional<SpawnRefusal> const r = spawnRefusal(capped(), w, 3, 2, SuitType::k_heavy);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->kind, SpawnRefusalKind::k_suit_full);
    EXPECT_EQ(r->cap, suitCap(1, 3));
}

TEST(SpawnGateSuitTest, ABodilessLadderEntrantOnTheTeamIsNotCountedTwice) {
    MatchState m = capped();
    m.queue.push_back(k_agent);
    m.teams[k_agent] = 2;
    WorldState w;
    addBody(w, 1, 2, SuitType::k_heavy);
    addBody(w, 2, 2, SuitType::k_light);
    // population 3 (two bodies + the entrant) -> heavy cap 1, taken.
    std::optional<SpawnRefusal> const r = spawnRefusal(m, w, k_agent, 2, SuitType::k_heavy);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->kind, SpawnRefusalKind::k_suit_full);
    EXPECT_EQ(r->cap, suitCap(1, 3));
}

TEST(SpawnGateSuitTest, AnIdOnAnotherTeamIsCountedAsNewAndItsBodyIsNot) {
    WorldState w;
    addBody(w, 1, 2, SuitType::k_heavy);
    addBody(w, 2, 2, SuitType::k_light);
    addBody(w, 3, 2, SuitType::k_light);
    addBody(w, k_agent, 1, SuitType::k_heavy);
    addBody(w, 6, 1, SuitType::k_heavy);
    // team 2: n = 3 + 1 -> heavy cap 2, one heavy on team 2 -> allowed.
    EXPECT_FALSE(spawnRefusal(capped(), w, k_agent, 2, SuitType::k_heavy).has_value());
}

TEST(SpawnGateSuitTest, TheRequestersOwnBodyIsNotAnOther) {
    WorldState w;
    addBody(w, k_agent, 2, SuitType::k_heavy);
    addBody(w, 2, 2, SuitType::k_light);
    addBody(w, 3, 2, SuitType::k_light);
    EXPECT_FALSE(spawnRefusal(capped(), w, k_agent, 2, SuitType::k_heavy).has_value());
}

TEST(SpawnGateSuitTest, ATeammateInAnotherSuitIsNotAnOther) {
    WorldState w;
    addBody(w, 1, 2, SuitType::k_medium);
    addBody(w, 2, 2, SuitType::k_light);
    EXPECT_FALSE(spawnRefusal(capped(), w, std::nullopt, 2, SuitType::k_heavy).has_value());
}

TEST(SpawnGateSuitTest, ThreeThirdsNeverRefuses) {
    MatchState m = capped();
    m.rules.suit_cap_thirds = {3, 3, 3};
    WorldState w;
    for (std::uint64_t id = 1; id <= 4; ++id) {
        addBody(w, id, 2, SuitType::k_heavy);
    }
    EXPECT_FALSE(spawnRefusal(m, w, std::nullopt, 2, SuitType::k_heavy).has_value());
    EXPECT_FALSE(spawnRefusal(m, w, k_agent, 2, SuitType::k_heavy).has_value());
}

TEST(SpawnGateSuitTest, TheFullLineNamesSuitTeamAndCap) {
    for (SuitType const s : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        SpawnRefusal const r{SpawnRefusalKind::k_suit_full, 1, s, 2};
        EXPECT_EQ(spawnRefusalLine(r), std::string(suit::displayName(s)) + " is full on " +
                                           std::string(k_team_names[1]) + " (2 of 2)");
    }
    EXPECT_EQ(
        spawnRefusalLine(SpawnRefusal{SpawnRefusalKind::k_suit_full, 1, SuitType::k_heavy, 2}),
        "Heavy is full on CORE (2 of 2)");
}

TEST(SpawnGateSuitTest, TheSpectatorTeamAndTeamZeroInATeamModeAreNeverSuitFull) {
    MatchState m = capped();
    m.rules.suit_cap_thirds = {0, 0, 0};
    for (std::uint8_t const team : {std::uint8_t{0}, k_spectator_team}) {
        EXPECT_FALSE(
            spawnRefusal(m, WorldState{}, std::nullopt, team, SuitType::k_heavy).has_value())
            << int{team};
    }
}

TEST(SpawnGateSuitTest, TeamZeroIsCappedWhenTheModeHasNoTeams) {
    MatchState m;
    m.rules.team_count = 0;
    m.rules.suit_cap_thirds = {3, 0, 3};
    std::optional<SpawnRefusal> const r =
        spawnRefusal(m, WorldState{}, std::nullopt, 0, SuitType::k_medium);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->kind, SpawnRefusalKind::k_suit_full);
    EXPECT_FALSE(spawnRefusal(m, WorldState{}, std::nullopt, 0, SuitType::k_light).has_value());
}

// k_no_lives for a requester without an id (a first spawn).
MatchState team1AtLives(std::int64_t lives) {
    MatchState m = outOfLives();
    m.team_scores[1] = lives;
    m.team_scores[2] = 3;
    return m;
}

TEST(SpawnGateFirstSpawnTest, AnIdlessRequesterOfATeamAtZeroLivesIsRefused) {
    std::optional<SpawnRefusal> const r =
        spawnRefusal(team1AtLives(0), WorldState{}, std::nullopt, 1, suit::SuitType::k_light);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->kind, SpawnRefusalKind::k_no_lives);
    EXPECT_EQ(r->team_id, 1);
}

TEST(SpawnGateFirstSpawnTest, AnIdWithoutABodyIsRefusedAndOneWithABodyIsNot) {
    std::optional<SpawnRefusal> const bodiless =
        spawnRefusal(team1AtLives(0), WorldState{}, k_agent, 1, suit::SuitType::k_light);
    ASSERT_TRUE(bodiless.has_value());
    EXPECT_EQ(bodiless->kind, SpawnRefusalKind::k_no_lives);
    std::optional<SpawnRefusal> const living =
        spawnRefusal(team1AtLives(0), withBodyOf(k_agent, 1), k_agent, 1, suit::SuitType::k_light);
    EXPECT_FALSE(living.has_value() && living->kind == SpawnRefusalKind::k_no_lives);
}

TEST(SpawnGateFirstSpawnTest, AnIdlessRequesterOfATeamWithOneLifeIsNotRefusedForLives) {
    std::optional<SpawnRefusal> const r =
        spawnRefusal(team1AtLives(1), WorldState{}, std::nullopt, 1, suit::SuitType::k_light);
    EXPECT_FALSE(r.has_value() && r->kind == SpawnRefusalKind::k_no_lives);
}

TEST(SpawnGateFirstSpawnTest, AnIdlessRequesterOutsideALiveLivesMatchIsNotRefusedForLives) {
    for (MatchPhase const phase : {MatchPhase::k_warmup, MatchPhase::k_intermission}) {
        MatchState m = team1AtLives(0);
        m.phase = phase;
        std::optional<SpawnRefusal> const r =
            spawnRefusal(m, WorldState{}, std::nullopt, 1, suit::SuitType::k_light);
        EXPECT_FALSE(r.has_value() && r->kind == SpawnRefusalKind::k_no_lives);
    }
    for (ScoringKind const kind : {ScoringKind::k_none, ScoringKind::k_kills, ScoringKind::k_rounds,
                                   ScoringKind::k_captures}) {
        MatchState m = team1AtLives(0);
        m.rules.scoring = kind;
        std::optional<SpawnRefusal> const r =
            spawnRefusal(m, WorldState{}, std::nullopt, 1, suit::SuitType::k_light);
        EXPECT_FALSE(r.has_value() && r->kind == SpawnRefusalKind::k_no_lives)
            << static_cast<int>(kind);
    }
}

TEST(SpawnGateFirstSpawnTest, AnIdlessRequesterOfAnUnplayedTeamIsNotRefusedForLives) {
    MatchState m = team1AtLives(0);
    m.team_scores[0] = 0;
    m.team_scores[3] = 0;
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{3}}) {
        std::optional<SpawnRefusal> const r =
            spawnRefusal(m, WorldState{}, std::nullopt, team, suit::SuitType::k_light);
        EXPECT_FALSE(r.has_value() && r->kind == SpawnRefusalKind::k_no_lives) << int(team);
    }
}

TEST(SpawnGateFirstSpawnTest, NoLivesWinsOverAFullSuitForAnIdlessRequester) {
    MatchState m = team1AtLives(0);
    m.rules.suit_cap_thirds = {0, 0, 0};
    std::optional<SpawnRefusal> const r =
        spawnRefusal(m, WorldState{}, std::nullopt, 1, suit::SuitType::k_heavy);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->kind, SpawnRefusalKind::k_no_lives);
}

}  // namespace
}  // namespace unbound
