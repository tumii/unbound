/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/watcher_sounds.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "src/unbound/app/preview_overlays.hpp"
#include "src/unbound/audio/sound_knowledge.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/visibility/round_knowledge.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"

namespace unbound::app {
namespace {

constexpr std::uint64_t k_self = 9;
constexpr std::uint64_t k_mate = 3;
constexpr std::uint64_t k_enemy = 4;
constexpr NanosecondI64 k_step = std::int64_t{10'000'000} * ns;
constexpr NanosecondI64 k_retention = visibility::k_round_knowledge_retention;
TickPoint const k_t0 = tickFromNanos(10'000'000'000);

PlayerState agentOf(std::uint64_t id, std::uint8_t team) {
    PlayerState agent = makeAgent(1'000.0 * static_cast<double>(id), 0.0, id);
    agent.spawn.team_id = team;
    return agent;
}

ObjectKnowledge entry(std::uint64_t id, bool known) {
    ObjectKnowledge e;
    e.id = id;
    e.owner = k_enemy;
    e.team_id = 2;
    e.subject = true;
    e.known = known;
    return e;
}

using Ids = std::vector<std::uint64_t>;

// The bodiless player k_self of team 1 with its published view, its side's knowledge and the state
// carried from frame to frame.
struct Watching {
    WatcherSoundState state;
    SessionView view;
    TeamKnowledge agents;
    RoundKnowledge rounds;

    Watching() {
        view.world_tick = k_t0;
        setSide({1, k_self});
    }
    void setSide(KnowledgeSide side) {
        agents.side = side;
        rounds.side = side;
    }
    void others(std::vector<PlayerState> list) {
        view.others = std::make_shared<std::vector<PlayerState> const>(std::move(list));
    }
    // What the side has gathered on k_enemy.
    void gathered(NanosecondI64 time) {
        agents.agents = {AgentKnowledge{.agent_id = k_enemy, .gathered = time}};
    }
    SoundKnowledge frame() { return watcherSounds(&state, view, agents, rounds); }
    SoundKnowledge frameAfter(NanosecondI64 time) {
        view.world_tick = view.world_tick + time;
        return frame();
    }
    // The enemy shown in a frame at k_t0, then gone from the view.
    void showThenRemoveTheEnemy() {
        others({agentOf(k_enemy, 2)});
        gathered(k_info_quarter_duration);
        EXPECT_EQ(frame().agents, (Ids{k_enemy, k_self})) << "test setup: shown";
        others({});
        agents.agents.clear();
    }
};

// ---- agents -----------------------------------------------------------------------------

TEST(WatcherSoundsTest, TheListIsActiveAndHoldsTheWatcherWithoutABody) {
    Watching w;
    SoundKnowledge const k = w.frame();
    EXPECT_TRUE(k.active);
    EXPECT_EQ(k.agents, (Ids{k_self}));
    EXPECT_TRUE(k.objects.empty());
    EXPECT_TRUE(k.spheres.empty());
}

TEST(WatcherSoundsTest, ATeamMateIsListedAndAnUnknownEnemyIsNot) {
    Watching w;
    w.others({agentOf(k_enemy, 2), agentOf(k_mate, 1)});
    EXPECT_EQ(w.frame().agents, (Ids{k_mate, k_self}));
}

TEST(WatcherSoundsTest, AnEnemyIsListedFromOneQuarterOn) {
    Watching w;
    w.others({agentOf(k_enemy, 2)});
    w.gathered(0 * ns);
    EXPECT_EQ(w.frame().agents, (Ids{k_self}));
    w.gathered(k_info_quarter_duration - 1 * ns);
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self}));
    w.gathered(k_info_quarter_duration);
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_enemy, k_self}));
}

TEST(WatcherSoundsTest, TheAgentsAreSortedWithoutRepeats) {
    Watching w;
    // The watcher's own body among the others, in an order that is not the ids'.
    w.others({agentOf(12, 1), agentOf(k_self, 1), agentOf(k_mate, 1), agentOf(k_enemy, 2)});
    w.gathered(k_info_gathered_max);
    EXPECT_EQ(w.frame().agents, (Ids{k_mate, k_enemy, k_self, 12}));
}

TEST(WatcherSoundsTest, AShownEnemyThatLeavesTheViewStaysListedForTheRetention) {
    Watching w;
    w.showThenRemoveTheEnemy();
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_enemy, k_self}));
    EXPECT_EQ(w.frameAfter(k_retention - k_step - 1 * ns).agents, (Ids{k_enemy, k_self}));
    EXPECT_EQ(w.frameAfter(1 * ns).agents, (Ids{k_self}));
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self}));
}

TEST(WatcherSoundsTest, TheRetentionCountsFromTheLastViewThatHeldTheEnemy) {
    Watching w;
    w.others({agentOf(k_enemy, 2)});
    w.gathered(k_info_quarter_duration);
    (void)w.frame();
    (void)w.frameAfter(k_retention * 2);  // still in the view
    w.others({});
    EXPECT_EQ(w.frameAfter(k_retention - 1 * ns).agents, (Ids{k_enemy, k_self}));
    EXPECT_EQ(w.frameAfter(1 * ns).agents, (Ids{k_self}));
}

TEST(WatcherSoundsTest, AHiddenEnemyThatLeavesTheViewIsNotListed) {
    Watching w;
    w.others({agentOf(k_enemy, 2)});
    (void)w.frame();
    w.others({});
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self}));
}

TEST(WatcherSoundsTest, AnEnemyShownOnceButHiddenWhenItLeftIsNotListed) {
    Watching w;
    w.others({agentOf(k_enemy, 2)});
    w.gathered(k_info_quarter_duration);
    EXPECT_EQ(w.frame().agents, (Ids{k_enemy, k_self}));
    w.gathered(0 * ns);
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self}));
    w.others({});
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self}));
}

TEST(WatcherSoundsTest, AShownEnemyThatComesBackHiddenIsNotListed) {
    Watching w;
    w.showThenRemoveTheEnemy();
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_enemy, k_self}));
    w.others({agentOf(k_enemy, 2)});  // within the retention, and with no knowledge of it
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self}));
    w.others({});
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self}));
}

TEST(WatcherSoundsTest, ATeamMateThatDiesStaysListedForTheRetention) {
    Watching w;
    w.others({agentOf(k_mate, 1)});
    (void)w.frame();
    w.others({});
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_mate, k_self}));
    EXPECT_EQ(w.frameAfter(k_retention).agents, (Ids{k_self}));
}

TEST(WatcherSoundsTest, AnotherSideStartsOver) {
    Watching w;
    w.showThenRemoveTheEnemy();
    w.setSide({3, k_self});
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self}));
    w.setSide({1, k_self});
    EXPECT_EQ(w.frameAfter(k_step).agents, (Ids{k_self})) << "forgotten, not set aside";
}

TEST(WatcherSoundsTest, AnEarlierTickStartsOverAndTheSameTickDoesNot) {
    Watching same;
    same.showThenRemoveTheEnemy();
    EXPECT_EQ(same.frame().agents, (Ids{k_enemy, k_self}));

    Watching earlier;
    earlier.showThenRemoveTheEnemy();
    EXPECT_EQ(earlier.frameAfter(-k_step).agents, (Ids{k_self}));
}

TEST(WatcherSoundsTest, ATeamlessSideListsItselfAndWhatItKnowsWhateverTheTeams) {
    Watching w;
    w.setSide({0, k_self});
    w.others({agentOf(k_self, 0), agentOf(k_mate, 0), agentOf(k_enemy, 0)});
    w.gathered(k_info_quarter_duration);
    EXPECT_EQ(w.frame().agents, (Ids{k_enemy, k_self}))
        << "agent 3 is an enemy it knows nothing of";
}

// ---- objects ----------------------------------------------------------------------------

TEST(WatcherSoundsTest, KnownRoundsBlastsAndDeployablesAreListedUnknownOnesAreNot) {
    Watching w;
    w.rounds.rounds = {entry(100, true), entry(101, false)};
    w.rounds.explosions = {entry(50, true), entry(51, false)};
    w.rounds.deployables = {entry(6, true), entry(7, false)};
    EXPECT_EQ(w.frame().objects, (Ids{50, 100, deployableProjectileId(6, 0)}));
}

TEST(WatcherSoundsTest, ARoundAndItsBlastAreOneObject) {
    Watching w;
    std::uint64_t const mine_blast = deployableProjectileId(6, 0);
    w.rounds.rounds = {entry(100, true), entry(110, false)};
    w.rounds.explosions = {entry(90, true), entry(100, true), entry(110, true),
                           entry(mine_blast, true)};
    w.rounds.deployables = {entry(6, true)};
    EXPECT_EQ(w.frame().objects, (Ids{90, 100, 110, mine_blast}));
}

TEST(WatcherSoundsTest, TheObjectsAreThisFramesOnly) {
    Watching w;
    w.rounds.rounds = {entry(100, true)};
    EXPECT_EQ(w.frame().objects, (Ids{100}));
    w.rounds.rounds.clear();
    EXPECT_TRUE(w.frameAfter(k_step).objects.empty());
}

// ---- spheres ----------------------------------------------------------------------------

void expectTheSidesSpheres(Watching& w, std::size_t count) {
    std::vector<visibility::PlacedSphere> const expected = visibility::detectionSpheres(
        previewWorld(PreviewFrame{.tick = w.view.world_tick,
                                  .ego_has_body = w.view.local.has_body,
                                  .ego = w.view.local.state,
                                  .others = w.view.others.get(),
                                  .deployables = w.view.deployables.get(),
                                  .flags = w.view.flags.get()}),
        w.agents.side);
    ASSERT_EQ(expected.size(), count) << "test setup";
    std::vector<SoundSphere> const spheres = w.frame().spheres;
    ASSERT_EQ(spheres.size(), count);
    for (std::size_t i = 0; i < count; ++i) {
        SCOPED_TRACE(i);
        EXPECT_TRUE(std::ranges::any_of(spheres, [&](SoundSphere const& s) {
            return s.centre.x == expected[i].centre_mm.x && s.centre.y == expected[i].centre_mm.y &&
                   s.centre.z == expected[i].centre_mm.z &&
                   s.radius_mm == expected[i].sphere.sparse_range.numerical_value_in(mm);
        }));
    }
}

TEST(WatcherSoundsTest, TheSpheresAreTheOwnStandsAndTheOwnAgents) {
    Watching w;
    FlagState own;
    own.spawn.team_id = 1;
    own.spawn.stand.x = 70'000 * mm;
    FlagState enemys;
    enemys.spawn.team_id = 2;
    w.view.flags =
        std::make_shared<std::vector<FlagState> const>(std::vector<FlagState>{own, enemys});
    w.others({agentOf(k_mate, 1), agentOf(k_enemy, 2)});
    expectTheSidesSpheres(w, 2);
}

TEST(WatcherSoundsTest, TheWatchersOwnBodyHasASphereWhileTheViewHoldsIt) {
    Watching w;
    w.view.local.has_body = true;
    w.view.local.state = agentOf(k_self, 1);
    w.others({agentOf(k_mate, 1), agentOf(k_enemy, 2)});
    expectTheSidesSpheres(w, 2);
    w.view.local.has_body = false;
    expectTheSidesSpheres(w, 1);
}

TEST(WatcherSoundsTest, ATeamlessSideWithoutABodyHasNoSphere) {
    Watching w;
    w.setSide({0, k_self});
    w.others({agentOf(k_mate, 0), agentOf(k_enemy, 0)});
    expectTheSidesSpheres(w, 0);
}

}  // namespace
}  // namespace unbound::app
