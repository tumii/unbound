#include "src/unbound/rules/spawn_gate.hpp"

#include <cstdint>
#include <optional>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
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

}  // namespace
}  // namespace unbound
