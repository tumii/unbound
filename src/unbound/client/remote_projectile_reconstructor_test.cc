#include "src/unbound/client/remote_projectile_reconstructor.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/net/reliable_events.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/testing/net_test_util.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_local_id = 0;
constexpr std::uint64_t k_remote_id = 1;

// A horizontal fire event from a remote owner at the given tick.
NetGameEvent makeFireEvent(TickPoint tick, std::uint64_t owner, std::uint64_t projectile_id,
                           ProjectileKind kind = ProjectileKind::k_chaingun_round) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tick;
    e.owner = owner;
    e.projectile_id = projectile_id;
    e.projectile_kind = kind;
    e.position = Vec3Point<ExactLength>{500'000 * mm, 500 * mm, 500'000 * mm};
    e.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    return e;
}

NetGameEvent makeDespawnEvent(TickPoint tick, std::uint64_t projectile_id) {
    NetGameEvent e;
    e.kind = NetEventKind::k_despawn;
    e.tick = tick;
    e.owner = k_remote_id;
    e.projectile_id = projectile_id;
    return e;
}

NetGameEvent makeExplosionEvent(TickPoint tick, std::uint64_t projectile_id) {
    NetGameEvent e;
    e.kind = NetEventKind::k_explosion;
    e.tick = tick;
    e.owner = k_remote_id;
    e.projectile_id = projectile_id;
    return e;
}

// Determinism/parity: reconstructed projectile position equals an
// independently stepProjectile-stepped reference round with the same inputs.
TEST(RemoteProjectileReconstructor, TrajectoryParityWithStepProjectile) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    constexpr int k_steps = 20;

    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    NetGameEvent const fire = makeFireEvent(fire_tick, k_remote_id, 42);

    // Reference: step a ProjectileState independently.
    ProjectileState ref;
    ref.id = fire.projectile_id;
    ref.owner = fire.owner;
    ref.kind = fire.projectile_kind;
    ref.position = fire.position;
    ref.prev_position = fire.position;
    ref.velocity = fire.velocity;
    ref.spawn_timestamp = fire.tick;
    ref.should_despawn = false;

    for (int i = 0; i < k_steps; ++i) {
        TickPoint const next = tickFromNanos(toNanos(fire_tick) + (i + 1) * k_physics_tick_ns);
        ref = stepProjectile(ref, map, next, constraint);
    }

    // Reconstructor path.
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    TickPoint const now = tickFromNanos(toNanos(fire_tick) + k_steps * k_physics_tick_ns);
    reconstructor.step(now, map, constraint, {});

    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ProjectileState const& recon = reconstructor.projectiles()[0];

    EXPECT_EQ(toMillimeters(recon.position.x), toMillimeters(ref.position.x));
    EXPECT_EQ(toMillimeters(recon.position.y), toMillimeters(ref.position.y));
    EXPECT_EQ(toMillimeters(recon.position.z), toMillimeters(ref.position.z));
    EXPECT_EQ(recon.velocity.x.numerical_value_in(mm / s),
              ref.velocity.x.numerical_value_in(mm / s));
    EXPECT_EQ(recon.velocity.y.numerical_value_in(mm / s),
              ref.velocity.y.numerical_value_in(mm / s));
    EXPECT_EQ(recon.velocity.z.numerical_value_in(mm / s),
              ref.velocity.z.numerical_value_in(mm / s));
}

// Catch-up: a fire ingested "late" fast-forwards to the correct now-position.
TEST(RemoteProjectileReconstructor, CatchUpLateFireEvent) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    constexpr int k_late_ticks = 15;

    TickPoint const fire_tick = tickFromNanos(50 * k_physics_tick_ns);
    TickPoint const now = tickFromNanos(toNanos(fire_tick) + k_late_ticks * k_physics_tick_ns);
    NetGameEvent const fire = makeFireEvent(fire_tick, k_remote_id, 99);

    // Reference.
    ProjectileState ref;
    ref.id = fire.projectile_id;
    ref.owner = fire.owner;
    ref.kind = fire.projectile_kind;
    ref.position = fire.position;
    ref.prev_position = fire.position;
    ref.velocity = fire.velocity;
    ref.spawn_timestamp = fire.tick;
    for (int i = 0; i < k_late_ticks; ++i) {
        ref = stepProjectile(
            ref, map, tickFromNanos(toNanos(fire_tick) + (i + 1) * k_physics_tick_ns), constraint);
    }

    RemoteProjectileReconstructor reconstructor(k_local_id);
    // Ingested at "now" — the fire event was delayed.
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(now, map, constraint, {});

    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(toMillimeters(reconstructor.projectiles()[0].position.x),
              toMillimeters(ref.position.x));
    EXPECT_EQ(toMillimeters(reconstructor.projectiles()[0].position.z),
              toMillimeters(ref.position.z));
}

// k_despawn event removes a tracked projectile.
TEST(RemoteProjectileReconstructor, DespawnEventRemovesProjectile) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_remote_id, 7)}, constraint);

    // Step a bit so it's alive.
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 3 * k_physics_tick_ns), map, constraint,
                       {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    // Despawn event.
    reconstructor.ingest(
        {makeDespawnEvent(tickFromNanos(toNanos(fire_tick) + 4 * k_physics_tick_ns), 7)},
        constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 5 * k_physics_tick_ns), map, constraint,
                       {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// k_explosion event removes a tracked projectile.
TEST(RemoteProjectileReconstructor, ExplosionEventRemovesProjectile) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_remote_id, 8)}, constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 2 * k_physics_tick_ns), map, constraint,
                       {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    reconstructor.ingest(
        {makeExplosionEvent(tickFromNanos(toNanos(fire_tick) + 3 * k_physics_tick_ns), 8)},
        constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 4 * k_physics_tick_ns), map, constraint,
                       {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// Terrain impact self-removes without a server event.
TEST(RemoteProjectileReconstructor, TerrainImpactSelfRemoves) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    // Fire downward (Z is vertical) — should hit the flat ground at z=0.
    NetGameEvent fire;
    fire.kind = NetEventKind::k_fire;
    fire.tick = fire_tick;
    fire.owner = k_remote_id;
    fire.projectile_id = 55;
    fire.projectile_kind = ProjectileKind::k_chaingun_round;
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    // Step many ticks — eventually the round hits the ground.
    for (int i = 1; i <= 50; ++i) {
        reconstructor.step(tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns), map,
                           constraint, {});
    }
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// Lifetime expiry removes a projectile.
TEST(RemoteProjectileReconstructor, LifetimeExpiryRemoves) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    // Fire horizontally — stays airborne but eventually expires.
    NetGameEvent fire = makeFireEvent(fire_tick, k_remote_id, 77);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    // Step well past any reasonable lifetime (chaingun round lifetime ~5s = 500 ticks).
    TickPoint const far_future = tickFromNanos(toNanos(fire_tick) + 600 * k_physics_tick_ns);
    reconstructor.step(far_future, map, constraint, {});
    // Capped at k_max_catchup_ticks (500), and lifetime should fire within that.
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// Own-shot skip: a k_fire with owner == local_agent_id is ignored.
TEST(RemoteProjectileReconstructor, OwnShotSkipped) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_local_id, 100)}, constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 5 * k_physics_tick_ns), map, constraint,
                       {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// A deployable in the reconstructed round's path stops it, exactly like
// terrain -- see step()'s own doc comment: "a reconstructed round collides
// with whatever the client currently knows".
TEST(RemoteProjectileReconstructor, KnownDeployableInThePathStopsAReconstructedRound) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    // Fire horizontally along +x, well clear of the ground, straight at a
    // deployable a short distance downrange.
    NetGameEvent fire;
    fire.kind = NetEventKind::k_fire;
    fire.tick = fire_tick;
    fire.owner = k_remote_id;
    fire.projectile_id = 66;
    fire.projectile_kind = ProjectileKind::k_chaingun_round;
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    DeployableState blocker;
    blocker.id = 1;
    blocker.center = Vec3Point<ExactLength>{2'000 * mm, 0 * mm, 2'000 * mm};
    blocker.half_extents = Vec3<ExactLength>{500 * mm, 500 * mm, 500 * mm};
    blocker.hitpoints = 100;
    blocker.hitpoints_max = 100;
    std::vector<DeployableState> const deployables = {blocker};

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    for (int i = 1; i <= 20; ++i) {
        reconstructor.step(tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns), map,
                           constraint, deployables);
    }
    EXPECT_EQ(reconstructor.projectiles().size(), 0u)
        << "the round should have despawned on the known deployable";
}

// The same shot with NO deployables known to the client flies straight
// through where the blocker would have been -- unchanged behavior.
TEST(RemoteProjectileReconstructor, NoDeployablesLeavesTheRoundUnaffected) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    NetGameEvent fire;
    fire.kind = NetEventKind::k_fire;
    fire.tick = fire_tick;
    fire.owner = k_remote_id;
    fire.projectile_id = 67;
    fire.projectile_kind = ProjectileKind::k_chaingun_round;
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    for (int i = 1; i <= 20; ++i) {
        reconstructor.step(tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns), map,
                           constraint, {});
    }
    EXPECT_EQ(reconstructor.projectiles().size(), 1u)
        << "with no deployables known, nothing should have stopped the round";
}

// Reset clears everything.
TEST(RemoteProjectileReconstructor, ResetClearsAll) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_remote_id, 200)}, constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 3 * k_physics_tick_ns), map, constraint,
                       {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    reconstructor.reset();
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

}  // namespace
}  // namespace unbound
