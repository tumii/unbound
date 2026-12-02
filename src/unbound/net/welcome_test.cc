/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/welcome.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    return p;
}

std::vector<std::uint64_t> agentIds(WorldState const& w) {
    std::vector<std::uint64_t> ids;
    for (PlayerState const& a : w.agents) {
        ids.push_back(a.spawn.agent_id);
    }
    return ids;
}

WorldState makeWelcome() {
    WorldState w;
    w.tick = tickFromNanos(500'000'000);
    w.next_deployable_id = 77;
    w.agents = {agentAt(5, 5555)};
    FlagState f;
    f.spawn.team_id = 2;
    f.live.launches = 9;
    w.flags = {f, FlagState{}};
    return w;
}

WorldState makePrevious() {
    WorldState w;
    w.tick = tickFromNanos(400'000'000);
    w.agents = {agentAt(3, 3000), agentAt(5, 1), agentAt(9, 9000)};
    DeployableState d1;
    d1.spawn.id = 11;
    DeployableState d2;
    d2.spawn.id = 12;
    w.deployables = {d1, d2};
    RubberPatch r;
    r.spawn_tick = tickFromNanos(300'000'000);
    w.rubber_patches = {r};
    ProjectileState pr;
    pr.spawn.id = 1;
    w.projectiles = {pr};
    w.explosions = {Explosion{}};
    FlagState f;
    f.spawn.team_id = 1;
    w.flags = {f};
    return w;
}

TEST(MergeWelcomeWorldTest, WelcomeAgentsFirstThenPreviousOnesItLacksInOrder) {
    WorldState const got = mergeWelcomeWorld(makeWelcome(), makePrevious());
    EXPECT_EQ(agentIds(got), (std::vector<std::uint64_t>{5, 3, 9}));
    // Agent 5 is the welcome's copy, not previous's.
    EXPECT_EQ(toMillimeters(got.agents[0].live.body.position.x), 5555);
    EXPECT_EQ(toMillimeters(got.agents[1].live.body.position.x), 3000);
    EXPECT_EQ(toMillimeters(got.agents[2].live.body.position.x), 9000);
}

TEST(MergeWelcomeWorldTest, KeepsPreviousDeployablesAndRubberPatches) {
    WorldState const previous = makePrevious();
    WorldState const got = mergeWelcomeWorld(makeWelcome(), previous);
    ASSERT_EQ(got.deployables.size(), 2U);
    EXPECT_EQ(got.deployables[0].spawn.id, 11U);
    EXPECT_EQ(got.deployables[1].spawn.id, 12U);
    ASSERT_EQ(got.rubber_patches.size(), 1U);
    EXPECT_EQ(toNanos(got.rubber_patches[0].spawn_tick),
              toNanos(previous.rubber_patches[0].spawn_tick));
}

TEST(MergeWelcomeWorldTest, TakesWelcomeTickHeadFieldsAndFlags) {
    WorldState const welcome = makeWelcome();
    WorldState const got = mergeWelcomeWorld(welcome, makePrevious());
    EXPECT_EQ(toNanos(got.tick), toNanos(welcome.tick));
    EXPECT_EQ(got.next_deployable_id, welcome.next_deployable_id);
    ASSERT_EQ(got.flags.size(), 2U);
    EXPECT_EQ(got.flags[0].spawn.team_id, 2U);
    EXPECT_EQ(got.flags[0].live.launches, 9U);
}

TEST(MergeWelcomeWorldTest, DropsProjectilesAndExplosions) {
    WorldState welcome = makeWelcome();
    ProjectileState pr;
    pr.spawn.id = 2;
    welcome.projectiles = {pr};
    welcome.explosions = {Explosion{}};
    WorldState const got = mergeWelcomeWorld(welcome, makePrevious());
    EXPECT_TRUE(got.projectiles.empty());
    EXPECT_TRUE(got.explosions.empty());
}

// An empty previous gives the welcome's agents, head fields and flags, and none of the welcome's
// own projectiles, explosions, deployables or rubber patches.
TEST(MergeWelcomeWorldTest, EmptyPreviousGivesTheWelcomeAgentsHeadAndFlagsOnly) {
    WorldState welcome = makeWelcome();
    welcome.projectiles = {ProjectileState{}};
    welcome.explosions = {Explosion{}};
    DeployableState d;
    d.spawn.id = 4;
    welcome.deployables = {d};
    welcome.rubber_patches = {RubberPatch{}};
    WorldState const got = mergeWelcomeWorld(welcome, WorldState{});
    EXPECT_EQ(agentIds(got), agentIds(welcome));
    EXPECT_EQ(toMillimeters(got.agents[0].live.body.position.x), 5555);
    EXPECT_EQ(toNanos(got.tick), toNanos(welcome.tick));
    EXPECT_EQ(got.next_deployable_id, welcome.next_deployable_id);
    EXPECT_EQ(got.flags.size(), welcome.flags.size());
    EXPECT_TRUE(got.projectiles.empty());
    EXPECT_TRUE(got.explosions.empty());
    EXPECT_TRUE(got.deployables.empty());
    EXPECT_TRUE(got.rubber_patches.empty());
}

}  // namespace
}  // namespace unbound
