/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameClient::applySnapshot rebuilds the projectile of a flag a remote threw when the snapshot
// does not carry it (an incomplete snapshot after a join), so the client's replay and prediction
// fly the flag instead of holding it in the air.
namespace unbound {
namespace {

constexpr std::uint64_t k_local = 1;
constexpr std::uint64_t k_thrower = 2;
constexpr std::int64_t k_launch_tick = 10;

std::size_t flagProjectileCount(WorldState const& world) {
    std::size_t n = 0;
    for (ProjectileState const& p : world.projectiles) {
        if (p.spawn.weapon == weapon::WeaponType::k_flag_throw) ++n;
    }
    return n;
}

ProjectileState const* flagProjectileOf(WorldState const& world, std::size_t flag_index) {
    std::uint64_t const id = flagProjectileId(flag_index, world.flags[flag_index].live.launches);
    for (ProjectileState const& p : world.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

/// \brief Tick 0 of the shared world: the local agent and the thrower on the floor, one flag at
///   home far above them (so nobody touches it), its return timer long enough for the test.
WorldState initialWorld() {
    WorldState world;
    world.rules.flag_return_ns = 60'000'000'000 * ns;
    world.agents = {makeAgent(0.0, 0.0, k_local), makeAgent(1500.0, 0.0, k_thrower)};
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand = Vec3Point<ExactLength>{1000 * mm, 1000 * mm, 9000 * mm};
    flag.live.position = flag.spawn.stand;
    flag.live.phase = FlagPhase::k_home;
    world.flags = {flag};
    return world;
}

/// \brief The server's world stepped from tick 0 to `to_tick`; at k_launch_tick the thrower
///   launches the flag upward from where it stands.
WorldState serverWorldAt(GameMap const& map, std::int64_t to_tick) {
    WorldState world = initialWorld();
    for (std::int64_t t = 0; t < to_tick; ++t) {
        if (t == k_launch_tick) {
            launchFlagProjectile(&world, 0, world.flags[0].live.position,
                                 Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 3000 * mm / s},
                                 k_thrower);
        }
        world = stepWorld(world, WorldInput{}, map);
    }
    return world;
}

WorldState withoutProjectiles(WorldState world) {
    world.projectiles.clear();
    return world;
}

/// \brief A client of the local agent that has predicted `ticks` idle ticks from tick 0 (it saw
///   no throw: its flag is still at home).
GameClient clientPredicted(GameMap const& map, int ticks) {
    GameClient client(map, k_local, initialWorld(), 512);
    for (int t = 0; t < ticks; ++t) client.predict(PlayerInputState{});
    return client;
}

// An incomplete snapshot of a flying flag without its projectile leaves the client holding that
// flag's projectile, and the client's prediction then flies the flag: it moves every tick and stays
// on the server's flight given the same start state.
TEST(RemoteThrownFlagTest, IncompleteSnapshotWithoutTheProjectileLeavesTheFlagFlyingOnTheClient) {
    GameMap const map = makeFlatMap();
    constexpr std::int64_t k_snapshot_tick = k_launch_tick + 5;
    WorldState const server = serverWorldAt(map, k_snapshot_tick);
    ASSERT_EQ(server.flags[0].live.phase, FlagPhase::k_flying) << "test setup";

    GameClient client = clientPredicted(map, k_snapshot_tick + 3);
    ASSERT_EQ(flagProjectileCount(client.state()), 0u) << "test setup: the client saw no throw";
    client.applySnapshot(withoutProjectiles(server), /*complete=*/false);

    ASSERT_NE(flagProjectileOf(client.state(), 0), nullptr)
        << "the flying flag's projectile must be rebuilt";
    EXPECT_EQ(flagProjectileCount(client.state()), 1u);
    EXPECT_EQ(client.state().flags[0].live.phase, FlagPhase::k_flying);

    for (int t = 0; t < 10; ++t) {
        Vec3Point<ExactLength> const before = client.state().flags[0].live.position;
        client.predict(PlayerInputState{});
        WorldState const truth =
            serverWorldAt(map, k_snapshot_tick + 3 + static_cast<std::int64_t>(t) + 1);
        ASSERT_EQ(client.state().tick, truth.tick) << "test setup: ticks aligned";
        FlagState const& flag = client.state().flags[0];
        ASSERT_EQ(flag.live.phase, FlagPhase::k_flying);
        EXPECT_FALSE(flag.live.position.z == before.z) << "the flag must move, tick " << t;
        EXPECT_QUANTITY_NEAR(flag.live.position.x, truth.flags[0].live.position.x, 2 * mm);
        EXPECT_QUANTITY_NEAR(flag.live.position.y, truth.flags[0].live.position.y, 2 * mm);
        EXPECT_QUANTITY_NEAR(flag.live.position.z, truth.flags[0].live.position.z, 2 * mm);
    }
}

// A flag round rebuilt mid-flight takes a mid-flight position of the flag as its origin, not the
// throw point: on the flag's straight-up flight, at or above where the snapshot saw it and at or
// below where the client's flag is after the rebuild. It keeps that origin through prediction.
TEST(RemoteThrownFlagTest, ARebuiltFlagRoundsOriginIsAMidFlightPositionNotTheThrowPoint) {
    GameMap const map = makeFlatMap();
    constexpr std::int64_t k_snapshot_tick = k_launch_tick + 5;
    WorldState const server = serverWorldAt(map, k_snapshot_tick);
    ASSERT_EQ(server.flags[0].live.phase, FlagPhase::k_flying) << "test setup";
    Vec3Point<ExactLength> const seen = server.flags[0].live.position;
    Vec3Point<ExactLength> const thrown_from = initialWorld().flags[0].live.position;
    ASSERT_GT(seen.z, thrown_from.z) << "test setup: the flag has risen";

    GameClient client = clientPredicted(map, k_snapshot_tick + 3);
    client.applySnapshot(withoutProjectiles(server), /*complete=*/false);
    ProjectileState const* rebuilt = flagProjectileOf(client.state(), 0);
    ASSERT_NE(rebuilt, nullptr);
    Vec3Point<ExactLength> const origin = rebuilt->spawn.origin;
    ASSERT_GE(client.state().flags[0].live.position.z, seen.z) << "test setup: still rising";
    EXPECT_QUANTITY_EQ(origin.x, seen.x);
    EXPECT_QUANTITY_EQ(origin.y, seen.y);
    EXPECT_GE(origin.z, seen.z);
    EXPECT_LE(origin.z, client.state().flags[0].live.position.z);
    EXPECT_FALSE(origin.z == thrown_from.z) << "not the throw point";
    for (int t = 0; t < 3; ++t) {
        client.predict(PlayerInputState{});
        ProjectileState const* p = flagProjectileOf(client.state(), 0);
        ASSERT_NE(p, nullptr) << "tick " << t;
        EXPECT_QUANTITY_EQ(p->spawn.origin.x, origin.x) << "tick " << t;
        EXPECT_QUANTITY_EQ(p->spawn.origin.y, origin.y) << "tick " << t;
        EXPECT_QUANTITY_EQ(p->spawn.origin.z, origin.z) << "tick " << t;
    }
}

// The next incomplete snapshot, again without the projectile, keeps exactly one projectile for the
// flag.
TEST(RemoteThrownFlagTest, TheNextIncompleteSnapshotKeepsExactlyOneFlagProjectile) {
    GameMap const map = makeFlatMap();
    GameClient client = clientPredicted(map, k_launch_tick + 8);
    client.applySnapshot(withoutProjectiles(serverWorldAt(map, k_launch_tick + 5)), false);
    ASSERT_EQ(flagProjectileCount(client.state()), 1u);

    for (int t = 0; t < 4; ++t) client.predict(PlayerInputState{});
    client.applySnapshot(withoutProjectiles(serverWorldAt(map, k_launch_tick + 9)), false);

    EXPECT_EQ(flagProjectileCount(client.state()), 1u);
    EXPECT_NE(flagProjectileOf(client.state(), 0), nullptr);
    EXPECT_EQ(client.state().flags[0].live.phase, FlagPhase::k_flying);
}

// A complete snapshot that carries the projectile leaves exactly the server's: the one the thrower
// launched, not a rebuilt copy.
TEST(RemoteThrownFlagTest, ACompleteSnapshotCarryingTheProjectileLeavesExactlyTheServers) {
    GameMap const map = makeFlatMap();
    constexpr std::int64_t k_complete_tick = k_launch_tick + 12;
    GameClient client = clientPredicted(map, static_cast<int>(k_complete_tick));
    client.applySnapshot(withoutProjectiles(serverWorldAt(map, k_launch_tick + 5)), false);
    ASSERT_EQ(flagProjectileCount(client.state()), 1u);

    WorldState const server = serverWorldAt(map, k_complete_tick);
    ProjectileState const* truth = flagProjectileOf(server, 0);
    ASSERT_NE(truth, nullptr) << "test setup";
    ASSERT_EQ(client.state().tick, server.tick) << "test setup: no tick to replay";
    client.applySnapshot(server);

    ASSERT_EQ(flagProjectileCount(client.state()), 1u);
    ProjectileState const* kept = flagProjectileOf(client.state(), 0);
    ASSERT_NE(kept, nullptr);
    EXPECT_EQ(kept->spawn.owner, k_thrower);
    EXPECT_EQ(kept->spawn.spawn_timestamp, truth->spawn.spawn_timestamp);
    EXPECT_QUANTITY_EQ(kept->live.position.z, truth->live.position.z);
    EXPECT_QUANTITY_EQ(kept->live.prev_position.z, truth->live.prev_position.z);
    EXPECT_QUANTITY_EQ(kept->live.velocity.z, truth->live.velocity.z);
}

// A flag that is not flying gets no projectile from an incomplete snapshot.
TEST(RemoteThrownFlagTest, AFlagThatIsNotFlyingGetsNoProjectile) {
    GameMap const map = makeFlatMap();
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_dropped}) {
        GameClient client = clientPredicted(map, 8);
        WorldState snapshot = serverWorldAt(map, 5);
        snapshot.flags[0].live.phase = phase;
        client.applySnapshot(snapshot, /*complete=*/false);
        EXPECT_EQ(flagProjectileCount(client.state()), 0u) << "phase " << static_cast<int>(phase);
    }
}

}  // namespace
}  // namespace unbound
