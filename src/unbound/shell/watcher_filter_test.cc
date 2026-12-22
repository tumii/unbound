/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/watcher_filter.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"

namespace unbound::shell {
namespace {

using Ids = std::vector<std::uint64_t>;

constexpr KnowledgeSide k_side{1, 42};
constexpr KnowledgeSide k_teamless{0, 42};
constexpr std::uint64_t k_enemy = 9;
TickPoint const k_now = tickFromNanos(10'000'000'000);

PlayerState agentOf(std::uint64_t id, std::uint8_t team) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    return agent;
}

// What `side` knows of k_enemy: `gathered` time and no track.
TeamKnowledge knowledgeOf(KnowledgeSide side, NanosecondI64 gathered) {
    TeamKnowledge k;
    k.side = side;
    k.updated_at = k_now;
    k.agents = {AgentKnowledge{.agent_id = k_enemy, .gathered = gathered}};
    return k;
}

// --- agentShownToWatcher ---

TEST(AgentShownToWatcherTest, ATeammateIsShownWithoutAnEntry) {
    TeamKnowledge const k{.side = k_side, .updated_at = k_now};
    EXPECT_TRUE(agentShownToWatcher(k, agentOf(5, 1)));
}

TEST(AgentShownToWatcherTest, ATeamlessSideAlwaysSeesItselfAndNobodyElseUnknown) {
    TeamKnowledge const k{.side = k_teamless, .updated_at = k_now};
    EXPECT_TRUE(agentShownToWatcher(k, agentOf(k_teamless.agent_id, 0)));
    EXPECT_FALSE(agentShownToWatcher(k, agentOf(k_enemy, 0)));
}

TEST(AgentShownToWatcherTest, AnEnemyWithoutAnEntryIsHidden) {
    TeamKnowledge const k = knowledgeOf(k_side, k_info_gathered_max);
    EXPECT_FALSE(agentShownToWatcher(k, agentOf(k_enemy + 1, 2)));
}

TEST(AgentShownToWatcherTest, AnEnemyIsHiddenAtZeroQuartersAndShownFromOne) {
    PlayerState const enemy = agentOf(k_enemy, 2);
    EXPECT_FALSE(agentShownToWatcher(knowledgeOf(k_side, 0 * ns), enemy));
    EXPECT_FALSE(agentShownToWatcher(knowledgeOf(k_side, k_info_quarter_duration - 1 * ns), enemy))
        << "a quarter not yet full is no quarter";
    EXPECT_TRUE(agentShownToWatcher(knowledgeOf(k_side, k_info_quarter_duration), enemy));
    EXPECT_TRUE(agentShownToWatcher(knowledgeOf(k_side, k_info_gathered_max), enemy));
}

TEST(AgentShownToWatcherTest, ATrackedEnemyIsShownUntilTheTrackEnds) {
    PlayerState const enemy = agentOf(k_enemy, 2);
    TeamKnowledge k = knowledgeOf(k_side, 0 * ns);
    k.agents[0].tracked_until = k_now + std::int64_t{1} * ns;
    EXPECT_TRUE(agentShownToWatcher(k, enemy));
    k.agents[0].tracked_until = k_now;
    EXPECT_FALSE(agentShownToWatcher(k, enemy));
}

// --- filterSceneForWatcher ---

ObjectKnowledge entryOf(std::uint64_t id, bool known) {
    return ObjectKnowledge{
        .id = id, .owner = k_enemy, .team_id = 2, .subject = true, .known = known};
}

// A non-subject's entry: the side's own object, always known.
ObjectKnowledge ownEntryOf(std::uint64_t id) {
    return ObjectKnowledge{.id = id, .owner = 5, .team_id = 1, .subject = false, .known = true};
}

ProjectileState roundOf(std::uint64_t id, std::uint8_t team) {
    ProjectileState round;
    round.spawn.id = id;
    round.spawn.owner = team == 1 ? 5 : k_enemy;
    round.spawn.owner_team = team;
    return round;
}

EndedRound endedOf(std::uint64_t id, std::uint8_t team) {
    EndedRound round;
    round.id = id;
    round.owner = team == 1 ? 5 : k_enemy;
    round.owner_team = team;
    return round;
}

DeployableState deployableOf(std::uint64_t id, std::uint8_t team) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.owner = team == 1 ? 5 : k_enemy;
    d.spawn.team_id = team;
    return d;
}

Explosion blastOf(std::uint64_t projectile_id, std::uint64_t owner = k_enemy) {
    Explosion e;
    e.projectile_id = projectile_id;
    e.owner = owner;
    return e;
}

// The five lists, filtered in place for a side.
struct Lists {
    std::vector<PlayerState> bots;
    std::vector<ProjectileState> projectiles;
    std::vector<EndedRound> ended_rounds;
    std::vector<DeployableState> deployables;
    std::vector<Explosion> explosions;

    void filter(TeamKnowledge const& agents, RoundKnowledge const& rounds) {
        filterSceneForWatcher(agents, rounds, &bots, &projectiles, &ended_rounds, &deployables,
                              &explosions);
    }
    Ids botIds() const {
        Ids ids;
        for (PlayerState const& a : bots) ids.push_back(a.spawn.agent_id);
        return ids;
    }
    Ids roundIds() const {
        Ids ids;
        for (ProjectileState const& p : projectiles) ids.push_back(p.spawn.id);
        return ids;
    }
    Ids endedIds() const {
        Ids ids;
        for (EndedRound const& r : ended_rounds) ids.push_back(r.id);
        return ids;
    }
    Ids deployableIds() const {
        Ids ids;
        for (DeployableState const& d : deployables) ids.push_back(d.spawn.id);
        return ids;
    }
    Ids blastIds() const {
        Ids ids;
        for (Explosion const& e : explosions) ids.push_back(e.projectile_id);
        return ids;
    }
};

TEST(FilterSceneForWatcherTest, BotsKeepTeammatesAndKnownEnemiesInTheirOrder) {
    Lists lists;
    lists.bots = {agentOf(8, 2), agentOf(k_enemy, 2), agentOf(3, 2), agentOf(6, 1), agentOf(5, 1)};
    lists.filter(knowledgeOf(k_side, k_info_quarter_duration), RoundKnowledge{.side = k_side});
    EXPECT_EQ(lists.botIds(), (Ids{k_enemy, 6, 5}));
}

TEST(FilterSceneForWatcherTest, RoundsKeepOwnAndKnownOnesInTheirOrder) {
    RoundKnowledge rounds{.side = k_side};
    rounds.rounds = {entryOf(10, true), entryOf(11, false), entryOf(14, true)};
    Lists lists;
    lists.projectiles = {roundOf(14, 2), roundOf(11, 2), roundOf(12, 1), roundOf(13, 2),
                         roundOf(10, 2)};
    lists.filter(TeamKnowledge{.side = k_side}, rounds);
    EXPECT_EQ(lists.roundIds(), (Ids{14, 12, 10}));
}

TEST(FilterSceneForWatcherTest, EndedRoundsKeepOwnAndKnownOnesInTheirOrder) {
    RoundKnowledge rounds{.side = k_side};
    rounds.rounds = {entryOf(10, true), entryOf(11, false), entryOf(14, true)};
    Lists lists;
    lists.ended_rounds = {endedOf(13, 2), endedOf(14, 2), endedOf(12, 1), endedOf(11, 2),
                          endedOf(10, 2)};
    lists.filter(TeamKnowledge{.side = k_side}, rounds);
    EXPECT_EQ(lists.endedIds(), (Ids{14, 12, 10}));
}

TEST(FilterSceneForWatcherTest, DeployablesKeepOwnAndKnownOnesInTheirOrder) {
    RoundKnowledge rounds{.side = k_side};
    rounds.deployables = {entryOf(10, true), entryOf(11, false), entryOf(14, true)};
    Lists lists;
    lists.deployables = {deployableOf(14, 2), deployableOf(12, 1), deployableOf(11, 2),
                         deployableOf(10, 2), deployableOf(13, 2)};
    lists.filter(TeamKnowledge{.side = k_side}, rounds);
    EXPECT_EQ(lists.deployableIds(), (Ids{14, 12, 10}));
}

TEST(FilterSceneForWatcherTest, ExplosionsKeepOnlyThoseWithAKnownEntryInTheirOrder) {
    RoundKnowledge rounds{.side = k_side};
    rounds.explosions = {entryOf(10, true), entryOf(11, false), ownEntryOf(12), entryOf(14, true)};
    Lists lists;
    lists.explosions = {blastOf(14), blastOf(13), blastOf(12, 5), blastOf(11), blastOf(10)};
    lists.filter(TeamKnowledge{.side = k_side}, rounds);
    EXPECT_EQ(lists.blastIds(), (Ids{14, 12, 10})) << "13 has no entry";
}

TEST(FilterSceneForWatcherTest, AnOwnExplosionTheRoundKnowledgeNeverSawIsErased) {
    Lists lists;
    lists.explosions = {blastOf(12, 5), blastOf(13, k_side.agent_id)};
    lists.filter(TeamKnowledge{.side = k_side}, RoundKnowledge{.side = k_side});
    EXPECT_TRUE(lists.explosions.empty());
}

TEST(FilterSceneForWatcherTest, ExplosionsOfOneProjectileIdShareItsVerdict) {
    for (std::uint64_t const id : {std::uint64_t{0}, std::uint64_t{10}}) {
        for (bool const known : {true, false}) {
            RoundKnowledge rounds{.side = k_side};
            rounds.explosions = {entryOf(id, known)};
            Lists lists;
            lists.explosions = {blastOf(id), blastOf(id, 5), blastOf(id)};
            lists.filter(TeamKnowledge{.side = k_side}, rounds);
            EXPECT_EQ(lists.explosions.size(), known ? 3U : 0U) << id << " known " << known;
        }
    }
}

TEST(FilterSceneForWatcherTest, ATeamlessSideKeepsItsOwnObjectsAndHidesUnknownOnes) {
    Lists lists;
    lists.bots = {agentOf(k_teamless.agent_id, 0), agentOf(k_enemy, 0)};
    ProjectileState own = roundOf(10, 0);
    own.spawn.owner = k_teamless.agent_id;
    lists.projectiles = {roundOf(11, 0), own};
    lists.filter(TeamKnowledge{.side = k_teamless}, RoundKnowledge{.side = k_teamless});
    EXPECT_EQ(lists.botIds(), (Ids{k_teamless.agent_id}));
    EXPECT_EQ(lists.roundIds(), (Ids{10}));
}

TEST(FilterSceneForWatcherTest, EmptyListsStayEmpty) {
    RoundKnowledge rounds{.side = k_side};
    rounds.rounds = {entryOf(10, true)};
    rounds.explosions = {entryOf(10, true)};
    Lists lists;
    lists.filter(knowledgeOf(k_side, k_info_gathered_max), rounds);
    EXPECT_TRUE(lists.bots.empty());
    EXPECT_TRUE(lists.projectiles.empty());
    EXPECT_TRUE(lists.ended_rounds.empty());
    EXPECT_TRUE(lists.deployables.empty());
    EXPECT_TRUE(lists.explosions.empty());
}

// --- withheldFromWatcher ---

Ids agentIdsOf(std::vector<PlayerState> const& agents) {
    Ids ids;
    for (PlayerState const& a : agents) ids.push_back(a.spawn.agent_id);
    return ids;
}

// What the side holds of two enemies: a full quarter of k_enemy, an empty entry of 3.
TeamKnowledge mixedKnowledge() {
    TeamKnowledge k = knowledgeOf(k_side, k_info_quarter_duration);
    k.agents.push_back(AgentKnowledge{.agent_id = 3});
    return k;
}

TEST(WithheldFromWatcherTest, AgentsAreTheEnemiesBelowOneQuarterInTheirOrder) {
    std::vector<PlayerState> bots{agentOf(8, 2), agentOf(k_enemy, 2), agentOf(5, 1), agentOf(3, 2)};
    bots[3].live.vitals.energy = 123;
    WatcherWithheld const out =
        withheldFromWatcher(mixedKnowledge(), RoundKnowledge{.side = k_side}, bots, {});
    ASSERT_EQ(agentIdsOf(out.agents), (Ids{8, 3})) << "8 has no entry, 3 an empty one";
    EXPECT_EQ(out.agents[1].live.vitals.energy, 123) << "the whole state is kept";
    EXPECT_TRUE(out.deployables.empty());
}

TEST(WithheldFromWatcherTest, DeployablesAreTheIdsOfTheUnknownOnesInTheirOrder) {
    RoundKnowledge rounds{.side = k_side};
    rounds.deployables = {entryOf(10, true), entryOf(11, false)};
    std::vector<DeployableState> const deployables{deployableOf(13, 2), deployableOf(12, 1),
                                                   deployableOf(10, 2), deployableOf(11, 2)};
    WatcherWithheld const out =
        withheldFromWatcher(TeamKnowledge{.side = k_side}, rounds, {}, deployables);
    EXPECT_EQ(out.deployables, (Ids{13, 11})) << "13 has no entry, 11 is not known";
    EXPECT_TRUE(out.agents.empty());
}

TEST(WithheldFromWatcherTest, EmptyListsWithholdNothing) {
    RoundKnowledge rounds{.side = k_side};
    rounds.deployables = {entryOf(10, false)};
    WatcherWithheld const out = withheldFromWatcher(mixedKnowledge(), rounds, {}, {});
    EXPECT_TRUE(out.agents.empty());
    EXPECT_TRUE(out.deployables.empty());
}

// Walks `all` and takes each id from the front of `kept` or of `withheld`: both are used up exactly
// when they split `all` between them, each in its order.
void expectPartition(Ids const& all, Ids const& kept, Ids const& withheld) {
    std::size_t k = 0;
    std::size_t w = 0;
    for (std::uint64_t const id : all) {
        bool const is_kept = k < kept.size() && kept[k] == id;
        bool const is_withheld = w < withheld.size() && withheld[w] == id;
        EXPECT_NE(is_kept, is_withheld) << "id " << id;
        k += is_kept ? 1 : 0;
        w += is_withheld ? 1 : 0;
    }
    EXPECT_EQ(k, kept.size());
    EXPECT_EQ(w, withheld.size());
}

TEST(WithheldFromWatcherTest, WithTheFilterItSplitsEachListInTwo) {
    RoundKnowledge rounds{.side = k_side};
    rounds.deployables = {entryOf(10, true), entryOf(11, false)};
    Lists lists;
    lists.bots = {agentOf(8, 2), agentOf(k_enemy, 2), agentOf(5, 1), agentOf(3, 2)};
    lists.deployables = {deployableOf(13, 2), deployableOf(12, 1), deployableOf(10, 2),
                         deployableOf(11, 2)};
    Ids const all_bots = lists.botIds();
    Ids const all_deployables = lists.deployableIds();

    WatcherWithheld const out =
        withheldFromWatcher(mixedKnowledge(), rounds, lists.bots, lists.deployables);
    lists.filter(mixedKnowledge(), rounds);

    ASSERT_FALSE(lists.bots.empty());
    ASSERT_FALSE(out.agents.empty());
    expectPartition(all_bots, lists.botIds(), agentIdsOf(out.agents));
    ASSERT_FALSE(lists.deployables.empty());
    ASSERT_FALSE(out.deployables.empty());
    expectPartition(all_deployables, lists.deployableIds(), out.deployables);
}

}  // namespace
}  // namespace unbound::shell
