/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/remote_projectile_reconstructor.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/catch_up_clock.hpp"
#include "src/unbound/client/round_contact.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/impact_behavior.hpp"
#include "unbound/common/weapon/payload_type.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_local_id = 0;
constexpr std::uint64_t k_remote_id = 1;

// A horizontal fire event from a remote owner at the given tick.
NetGameEvent makeFireEvent(TickPoint tick, std::uint64_t owner, std::uint64_t projectile_id,
                           weapon::ProjectileType kind = weapon::ProjectileType::k_bullet_light) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tick;
    e.owner = owner;
    e.projectile_id = projectile_id;
    e.weapon = referenceWeapon(kind);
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
    MovementConstraint const constraint{std::nullopt};
    constexpr int k_steps = 20;

    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    NetGameEvent const fire = makeFireEvent(fire_tick, k_remote_id, 42);

    // Reference: step a ProjectileState independently.
    ProjectileState ref;
    ref.spawn.id = fire.projectile_id;
    ref.spawn.owner = fire.owner;
    ref.spawn.weapon = referenceWeapon(weapon::projectile(fire.weapon));
    ref.live.position = fire.position;
    ref.live.prev_position = fire.position;
    ref.live.velocity = fire.velocity;
    ref.spawn.spawn_timestamp = fire.tick;
    ref.live.should_despawn = false;

    // i == 0 is the round's own SPAWN-TICK step (physics/world_step.cpp's own sequencing, now
    // matched by RemoteProjectileReconstructor::ingest -- see its own doc), so this takes
    // k_steps + 1 total steps, same as the reconstructor below.
    for (int i = 0; i <= k_steps; ++i) {
        TickPoint const next = tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns);
        ref = stepProjectile(ref, map, next, constraint);
    }

    // Reconstructor path.
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    TickPoint const now = tickFromNanos(toNanos(fire_tick) + k_steps * k_physics_tick_ns);
    reconstructor.step(now, map, constraint, {}, {});

    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ProjectileState const& recon = reconstructor.projectiles()[0];

    EXPECT_EQ(toMillimeters(recon.live.position.x), toMillimeters(ref.live.position.x));
    EXPECT_EQ(toMillimeters(recon.live.position.y), toMillimeters(ref.live.position.y));
    EXPECT_EQ(toMillimeters(recon.live.position.z), toMillimeters(ref.live.position.z));
    EXPECT_EQ(recon.live.velocity.x.numerical_value_in(mm / s),
              ref.live.velocity.x.numerical_value_in(mm / s));
    EXPECT_EQ(recon.live.velocity.y.numerical_value_in(mm / s),
              ref.live.velocity.y.numerical_value_in(mm / s));
    EXPECT_EQ(recon.live.velocity.z.numerical_value_in(mm / s),
              ref.live.velocity.z.numerical_value_in(mm / s));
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
    ref.spawn.id = fire.projectile_id;
    ref.spawn.owner = fire.owner;
    ref.spawn.weapon = referenceWeapon(weapon::projectile(fire.weapon));
    ref.live.position = fire.position;
    ref.live.prev_position = fire.position;
    ref.live.velocity = fire.velocity;
    ref.spawn.spawn_timestamp = fire.tick;
    // i == 0 is the round's own SPAWN-TICK step (see TrajectoryParityWithStepProjectile's own
    // comment above) -- k_late_ticks + 1 total steps, same as the reconstructor below.
    for (int i = 0; i <= k_late_ticks; ++i) {
        ref = stepProjectile(ref, map, tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns),
                             constraint);
    }

    RemoteProjectileReconstructor reconstructor(k_local_id);
    // Ingested at "now" — the fire event was delayed.
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(now, map, constraint, {}, {});

    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(toMillimeters(reconstructor.projectiles()[0].live.position.x),
              toMillimeters(ref.live.position.x));
    EXPECT_EQ(toMillimeters(reconstructor.projectiles()[0].live.position.z),
              toMillimeters(ref.live.position.z));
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
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    // Despawn event.
    reconstructor.ingest(
        {makeDespawnEvent(tickFromNanos(toNanos(fire_tick) + 4 * k_physics_tick_ns), 7)},
        constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 5 * k_physics_tick_ns), map, constraint,
                       {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// A remote k_fire whose weapon fires no body (only a malformed peer sends one) is ignored, for
// every such weapon.
TEST(RemoteProjectileReconstructor, FireEventWhoseWeaponFiresNoBodyIsIgnored) {
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);
    std::uint64_t id = 1;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.projectile != weapon::ProjectileType::k_none) continue;
        NetGameEvent fire = makeFireEvent(fire_tick, k_remote_id, id++);
        fire.weapon = d.type;
        RemoteProjectileReconstructor reconstructor(k_local_id);
        reconstructor.ingest({fire}, constraint);
        EXPECT_TRUE(reconstructor.projectiles().empty()) << d.name;
    }
}

// k_explosion event removes a tracked projectile.
TEST(RemoteProjectileReconstructor, ExplosionEventRemovesProjectile) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_remote_id, 8)}, constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 2 * k_physics_tick_ns), map, constraint,
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    reconstructor.ingest(
        {makeExplosionEvent(tickFromNanos(toNanos(fire_tick) + 3 * k_physics_tick_ns), 8)},
        constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 4 * k_physics_tick_ns), map, constraint,
                       {}, {});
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
    fire.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    // Step many ticks — eventually the round hits the ground.
    for (int i = 1; i <= 50; ++i) {
        reconstructor.step(tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns), map,
                           constraint, {}, {});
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
    reconstructor.step(far_future, map, constraint, {}, {});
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
                       {}, {});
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
    fire.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    DeployableState blocker;
    blocker.spawn.id = 1;
    blocker.live.center = Vec3Point<ExactLength>{2'000 * mm, 0 * mm, 2'000 * mm};
    blocker.spawn.half_extents = Vec3<ExactLength>{500 * mm, 500 * mm, 500 * mm};
    blocker.live.hitpoints = 100;
    blocker.spawn.hitpoints_max = 100;
    std::vector<DeployableState> const deployables = {blocker};

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    for (int i = 1; i <= 20; ++i) {
        reconstructor.step(tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns), map,
                           constraint, deployables, {});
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
    fire.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    for (int i = 1; i <= 20; ++i) {
        reconstructor.step(tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns), map,
                           constraint, {}, {});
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
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    reconstructor.reset();
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// --- A finished beam-kind (k_rail_slug) round lingers in projectiles()
// instead of vanishing the instant it despawns/expires, so a renderer that only samples the latest
// reconstructed frame always sights a remote shot at least once. k_rail_slug's own lifetime is
// 100ms (10 ticks at k_physics_tick_ns); every scenario below leaves comfortable margin either
// side of the linger boundary (a separate test nails the exact boundary via a physics oracle) so
// none of these depend on precisely which tick stepProjectile/isProjectileExpired call the end. ---

// A k_fire ingested well after the round's own lifetime has already elapsed
// still surfaces it once, frozen and moved from its fire position, then removes it once the linger
// has clearly elapsed.
TEST(RemoteProjectileReconstructor, RailSlugLateFireIsPresentOnceThenGoneAfterTheLinger) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(20 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_remote_id, 300, weapon::ProjectileType::k_rail_slug);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    // 150ms late: the round's own 100ms lifetime has already elapsed, with 50ms of margin before
    // the 200ms linger boundary.
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 15 * k_physics_tick_ns), map, constraint,
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(reconstructor.projectiles()[0].spawn.id, fire.projectile_id);
    EXPECT_NE(toMillimeters(reconstructor.projectiles()[0].live.position.x),
              toMillimeters(fire.position.x))
        << "it must have flown before freezing, not sat at its own fire position";

    // Comfortably past the linger regardless of exactly which tick it actually finished on.
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 55 * k_physics_tick_ns), map, constraint,
                       {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// A k_despawn delivered in the SAME ingest() batch as its own k_fire (an
// agent-hit despawn the reconstructor never itself collides for) must not erase the round early --
// it still lingers past its own natural end.
TEST(RemoteProjectileReconstructor, RailSlugFireAndDespawnInTheSameBatchStillLingers) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(20 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_remote_id, 301, weapon::ProjectileType::k_rail_slug);
    NetGameEvent const despawn = makeDespawnEvent(
        tickFromNanos(toNanos(fire_tick) + 2 * k_physics_tick_ns), fire.projectile_id);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire, despawn}, constraint);

    // Past the round's own 10-tick natural end, well inside the 20-tick linger.
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 15 * k_physics_tick_ns), map, constraint,
                       {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 1u)
        << "a despawn batched with its own fire must not erase a beam-kind round early";
}

// Acceptance/test-contract: an on-time fire is present and still advancing while flying, then
// present but frozen once its own flight ends (within the linger), then gone.
TEST(RemoteProjectileReconstructor, RailSlugOnTimeFireFliesThenLingersFrozenThenGoes) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(20 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_remote_id, 302, weapon::ProjectileType::k_rail_slug);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    // Mid-flight (well inside the 10-tick lifetime).
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 3 * k_physics_tick_ns), map, constraint,
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    std::int64_t const early_x = toMillimeters(reconstructor.projectiles()[0].live.position.x);

    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 6 * k_physics_tick_ns), map, constraint,
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_NE(toMillimeters(reconstructor.projectiles()[0].live.position.x), early_x)
        << "still flying -- its position must keep advancing";

    // Past its own natural end, well inside the linger: present, frozen, and should_despawn reads
    // false (a renderer must never treat a lingering round as a fresh despawn event).
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 15 * k_physics_tick_ns), map, constraint,
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_FALSE(reconstructor.projectiles()[0].live.should_despawn);
    std::int64_t const frozen_x = toMillimeters(reconstructor.projectiles()[0].live.position.x);

    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 19 * k_physics_tick_ns), map, constraint,
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(toMillimeters(reconstructor.projectiles()[0].live.position.x), frozen_x)
        << "frozen -- must not keep advancing once its own flight has ended";

    // Comfortably past the linger from its natural end.
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 50 * k_physics_tick_ns), map, constraint,
                       {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// Test contract: own-owner fire is never tracked, unchanged for a beam kind too.
TEST(RemoteProjectileReconstructor, RailSlugOwnShotIsNeverTracked) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest(
        {makeFireEvent(fire_tick, k_local_id, 303, weapon::ProjectileType::k_rail_slug)},
        constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 50 * k_physics_tick_ns), map, constraint,
                       {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// Test contract: a non-beam kind ingested long past its own lifetime never appears at all --
// unlike a beam kind (RailSlugLateFireIsPresentOnceThenGoneAfterTheLinger above), there is no
// linger to surface it even once.
TEST(RemoteProjectileReconstructor, NonBeamLateFireNeverAppearsUnlikeABeamKind) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);
    // Default kind (k_bullet_light), whose own lifetime is 1.5s (150 ticks).
    NetGameEvent const fire = makeFireEvent(fire_tick, k_remote_id, 304);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    // Already well past its own lifetime by the time it is first stepped.
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 200 * k_physics_tick_ns), map, constraint,
                       {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// Test contract: reset() clears a lingering (already-finished, not-yet-removed) beam round too.
TEST(RemoteProjectileReconstructor, ResetClearsALingeringRailSlugRound) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_remote_id, 305, weapon::ProjectileType::k_rail_slug);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + 15 * k_physics_tick_ns), map, constraint,
                       {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    reconstructor.reset();
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// Test contract boundary: exactly at now_tick - finished_at == k_remote_beam_linger, the round is
// removed (the header's own "or more" wording) -- the end tick is found independently via the
// same physics primitives (stepProjectile, isProjectileExpired) the reconstructor itself steps
// with, rather than assumed from the lifetime constant.
TEST(RemoteProjectileReconstructor, RailSlugRemovedExactlyAtTheLingerBoundary) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(20 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_remote_id, 306, weapon::ProjectileType::k_rail_slug);

    ProjectileState ref;
    ref.spawn.id = fire.projectile_id;
    ref.spawn.owner = fire.owner;
    ref.spawn.weapon = referenceWeapon(weapon::projectile(fire.weapon));
    ref.live.position = fire.position;
    ref.live.prev_position = fire.position;
    ref.live.velocity = fire.velocity;
    ref.spawn.spawn_timestamp = fire.tick;

    TickPoint finished_at = fire_tick;
    bool found_end = false;
    for (int i = 1; i <= 30; ++i) {
        TickPoint const next = tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns);
        ref = stepProjectile(ref, map, next, constraint);
        if (ref.live.should_despawn || isProjectileExpired(ref, next)) {
            finished_at = next;
            found_end = true;
            break;
        }
    }
    ASSERT_TRUE(found_end) << "the oracle never found the round's own end tick";

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(finished_at, map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u) << "lingering right at its own end tick";

    TickPoint const just_under_boundary =
        tickFromNanos(toNanos(finished_at) + toNanos(k_remote_beam_linger) - k_physics_tick_ns);
    reconstructor.step(just_under_boundary, map, constraint, {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 1u) << "one tick short of the linger boundary";

    TickPoint const at_boundary =
        tickFromNanos(toNanos(finished_at) + toNanos(k_remote_beam_linger));
    reconstructor.step(at_boundary, map, constraint, {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u)
        << "now_tick - finished_at == k_remote_beam_linger must remove it";
}

// A k_attach for a tracked sticky round makes it ride the named
// agent from the client's own agent list across later step calls.
NetGameEvent makeAttachEvent(TickPoint tick, std::uint64_t projectile_id, std::uint64_t agent_id,
                             Vec3<ExactLength> offset) {
    NetGameEvent e;
    e.kind = NetEventKind::k_attach;
    e.tick = tick;
    e.owner = k_remote_id;
    e.projectile_id = projectile_id;
    e.attached_agent = agent_id;
    e.attach_offset = offset;
    return e;
}

PlayerState agentAt(std::uint64_t id, Vec3Point<ExactLength> position) {
    PlayerState a;
    a.spawn.agent_id = id;
    a.live.vitals.armor = 100;
    a.live.body.position = position;
    a.live.body.prev_position = position;
    a.live.body.velocity = Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 0 * mm / s};
    return a;
}

TEST(RemoteProjectileReconstructor, AttachEventMakesAStickyRoundFollowTheSuppliedAgent) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent fire = makeFireEvent(fire_tick, k_remote_id, 77);
    fire.weapon = weapon::WeaponType::k_imploder_s;
    ASSERT_EQ(weapon::behavior(fire.weapon), weapon::ImpactBehavior::k_sticky);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    TickPoint const attach_tick = tickFromNanos(toNanos(fire_tick) + 3 * k_physics_tick_ns);
    reconstructor.step(attach_tick, map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    constexpr std::uint64_t k_agent = 5;
    Vec3<ExactLength> const offset{100 * mm, 0 * mm, 900 * mm};
    reconstructor.ingest({makeAttachEvent(attach_tick, 77, k_agent, offset)}, constraint);

    Vec3Point<ExactLength> const first{480'000 * mm, 0 * mm, 0 * mm};
    Vec3Point<ExactLength> const second{481'000 * mm, 200 * mm, 50 * mm};
    std::vector<PlayerState> const others = {agentAt(9, second)};

    reconstructor.step(tickFromNanos(toNanos(attach_tick) + k_physics_tick_ns), map, constraint, {},
                       {agentAt(k_agent, first), others[0]});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ProjectileState const& on_first = reconstructor.projectiles()[0];
    EXPECT_EQ(on_first.live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(on_first.live.attached_agent, k_agent);
    Vec3Point<ExactLength> const expect_first = first + offset;
    EXPECT_QUANTITY_EQ(expect_first.x, on_first.live.position.x);
    EXPECT_QUANTITY_EQ(expect_first.z, on_first.live.position.z);

    reconstructor.step(tickFromNanos(toNanos(attach_tick) + 2 * k_physics_tick_ns), map, constraint,
                       {}, {agentAt(k_agent, second)});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ProjectileState const& on_second = reconstructor.projectiles()[0];
    EXPECT_EQ(on_second.live.motion, ProjectileMotion::k_attached);
    Vec3Point<ExactLength> const expect_second = second + offset;
    EXPECT_QUANTITY_EQ(expect_second.x, on_second.live.position.x);
    EXPECT_QUANTITY_EQ(expect_second.y, on_second.live.position.y);
    EXPECT_QUANTITY_EQ(expect_second.z, on_second.live.position.z);
    EXPECT_QUANTITY_EQ(3000 * mm / s, on_second.live.velocity.x);
}

TEST(RemoteProjectileReconstructor, FireAndAttachInOneBatchCarryTheRoundOntoTheAgentAtOnce) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent fire = makeFireEvent(fire_tick, k_remote_id, 80);
    fire.weapon = weapon::WeaponType::k_imploder_s;
    Vec3<ExactLength> const offset{0 * mm, 50 * mm, 700 * mm};
    Vec3Point<ExactLength> const where{20'000 * mm, 0 * mm, 0 * mm};

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire, makeAttachEvent(fire_tick, 80, 5, offset)}, constraint);
    reconstructor.step(fire_tick, map, constraint, {}, {agentAt(5, where)});

    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ProjectileState const& p = reconstructor.projectiles()[0];
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_attached);
    Vec3Point<ExactLength> const expected = where + offset;
    EXPECT_QUANTITY_EQ(expected.x, p.live.position.x);
    EXPECT_QUANTITY_EQ(expected.y, p.live.position.y);
    EXPECT_QUANTITY_EQ(expected.z, p.live.position.z);
}

TEST(RemoteProjectileReconstructor, LateAttachSeedsTheFullFuseWithoutRewinding) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent fire = makeFireEvent(fire_tick, k_remote_id, 81);
    fire.weapon = weapon::WeaponType::k_imploder_s;
    NanosecondI64 const fuse = extension<weapon::Fuse>(fire.weapon)->fuse_after_impact;

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    TickPoint const now = tickFromNanos(toNanos(fire_tick) + 10 * k_physics_tick_ns);
    reconstructor.step(now, map, constraint, {}, {});
    TickPoint const stale = tickFromNanos(toNanos(fire_tick) + 2 * k_physics_tick_ns);
    reconstructor.ingest({makeAttachEvent(stale, 81, 5, Vec3<ExactLength>{})}, constraint);

    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    reconstructor.step(tickFromNanos(toNanos(now) + k_physics_tick_ns), map, constraint, {},
                       {agentAt(5, Vec3Point<ExactLength>{20'000 * mm, 0 * mm, 0 * mm})});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ProjectileState const& p = reconstructor.projectiles()[0];
    EXPECT_EQ(p.live.motion, ProjectileMotion::k_attached);
    // Seeded with the whole fuse at ingest, then one catch-up tick counted down -- not the eight
    // ticks between the event's own tick and the round's stepped-to tick.
    EXPECT_QUANTITY_EQ(fuse - k_physics_tick_ns * ns, p.live.armed_remaining_ns);
}

TEST(RemoteProjectileReconstructor, AttachEventForANonStickyRoundIsIgnored) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent const fire = makeFireEvent(fire_tick, k_remote_id, 78);
    ASSERT_NE(weapon::behavior(fire.weapon), weapon::ImpactBehavior::k_sticky);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(fire_tick, map, constraint, {}, {});
    reconstructor.ingest(
        {makeAttachEvent(fire_tick, 78, 5, Vec3<ExactLength>{0 * mm, 0 * mm, 900 * mm})},
        constraint);
    reconstructor.step(tickFromNanos(toNanos(fire_tick) + k_physics_tick_ns), map, constraint, {},
                       {agentAt(5, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm})});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(reconstructor.projectiles()[0].live.motion, ProjectileMotion::k_free);
}

// ---- bounces() ------------------------------------------

NetGameEvent makeDroppedGrenade(TickPoint tick, std::uint64_t projectile_id) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tick;
    e.owner = k_remote_id;
    e.projectile_id = projectile_id;
    e.weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
    e.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1500 * mm};
    e.velocity = Vec3<ExactSpeed>{1500 * mm / s, 0 * mm / s, -6000 * mm / s};
    return e;
}

TickPoint ticksAfter(TickPoint t, int n) {
    return tickFromNanos(toNanos(t) + n * k_physics_tick_ns);
}

// The server's view of the same round: stepWorld over a world holding only it, starting the tick
// before its spawn tick, with every BounceEvent collected.
std::vector<BounceEvent> serverBounces(NetGameEvent const& fire, GameMap const& map, int ticks) {
    WorldState world;
    world.tick = ticksAfter(fire.tick, -1);
    ProjectileState p;
    p.spawn.id = fire.projectile_id;
    p.spawn.owner = fire.owner;
    p.spawn.weapon = fire.weapon;
    p.live.position = fire.position;
    p.live.prev_position = fire.position;
    p.live.velocity = fire.velocity;
    p.spawn.spawn_timestamp = fire.tick;
    world.projectiles.push_back(p);
    std::vector<BounceEvent> out;
    for (int i = 0; i < ticks && !world.projectiles.empty(); ++i) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        out.insert(out.end(), events.bounces.begin(), events.bounces.end());
    }
    return out;
}

void expectSameBounce(BounceEvent const& a, BounceEvent const& b) {
    EXPECT_EQ(a.tick, b.tick);
    EXPECT_EQ(a.owner, b.owner);
    EXPECT_EQ(a.projectile_id, b.projectile_id);
    EXPECT_EQ(a.weapon, b.weapon);
    EXPECT_QUANTITY_EQ(a.position.x, b.position.x);
    EXPECT_QUANTITY_EQ(a.position.y, b.position.y);
    EXPECT_QUANTITY_EQ(a.position.z, b.position.z);
    EXPECT_QUANTITY_EQ(a.velocity.x, b.velocity.x);
    EXPECT_QUANTITY_EQ(a.velocity.y, b.velocity.y);
    EXPECT_QUANTITY_EQ(a.velocity.z, b.velocity.z);
}

TEST(RemoteProjectileReconstructorBounces, EmptyBeforeAnyStep) {
    RemoteProjectileReconstructor reconstructor(k_local_id);
    EXPECT_TRUE(reconstructor.bounces().empty());
    reconstructor.ingest({makeDroppedGrenade(tickFromNanos(10 * k_physics_tick_ns), 5)},
                         MovementConstraint{});
    EXPECT_TRUE(reconstructor.bounces().empty());
}

TEST(RemoteProjectileReconstructorBounces, ALateCatchUpReportsTheServersBounceOnce) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeDroppedGrenade(tickFromNanos(50 * k_physics_tick_ns), 7);
    std::vector<BounceEvent> const server = serverBounces(fire, map, 40);
    ASSERT_FALSE(server.empty()) << "the dropped grenade must bounce within 40 ticks";
    BounceEvent const& first = server.front();
    ASSERT_GT(first.tick, fire.tick);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    TickPoint const now = ticksAfter(first.tick, 2);
    reconstructor.step(now, map, constraint, {}, {});
    ASSERT_EQ(reconstructor.bounces().size(), 1U);
    expectSameBounce(reconstructor.bounces()[0], first);

    reconstructor.step(ticksAfter(now, 1), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.bounces().empty());
}

TEST(RemoteProjectileReconstructorBounces, ResetClearsThem) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeDroppedGrenade(tickFromNanos(50 * k_physics_tick_ns), 7);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(ticksAfter(fire.tick, 40), map, constraint, {}, {});
    ASSERT_FALSE(reconstructor.bounces().empty());
    reconstructor.reset();
    EXPECT_TRUE(reconstructor.bounces().empty());
}

TEST(RemoteProjectileReconstructorBounces, IngestingABounceEventChangesNothing) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeDroppedGrenade(tickFromNanos(50 * k_physics_tick_ns), 7);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(ticksAfter(fire.tick, 40), map, constraint, {}, {});
    std::vector<BounceEvent> const before_bounces = reconstructor.bounces();
    std::vector<ProjectileState> const before = reconstructor.projectiles();
    ASSERT_FALSE(before_bounces.empty());

    NetGameEvent bounce = makeDroppedGrenade(ticksAfter(fire.tick, 41), 7);
    bounce.kind = NetEventKind::k_bounce;
    reconstructor.ingest({bounce}, constraint);
    ASSERT_EQ(reconstructor.bounces().size(), before_bounces.size());
    for (std::size_t i = 0; i < before_bounces.size(); ++i) {
        expectSameBounce(reconstructor.bounces()[i], before_bounces[i]);
    }
    ASSERT_EQ(reconstructor.projectiles().size(), before.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
        EXPECT_QUANTITY_EQ(reconstructor.projectiles()[i].live.position.z,
                           before[i].live.position.z);
    }

    RemoteProjectileReconstructor fresh(k_local_id);
    NetGameEvent stray = bounce;
    stray.projectile_id = 99;
    fresh.ingest({stray}, constraint);
    fresh.step(ticksAfter(fire.tick, 45), map, constraint, {}, {});
    EXPECT_TRUE(fresh.projectiles().empty());
    EXPECT_TRUE(fresh.bounces().empty());
}

// ---- detonations() ------------------------------------------

constexpr weapon::WeaponType k_explosive = weapon::WeaponType::k_disc_launcher_m;

// A remote round of `w` fired straight down at the flat ground from 2 m.
NetGameEvent makeDownwardShot(TickPoint tick, std::uint64_t projectile_id, weapon::WeaponType w) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tick;
    e.owner = k_remote_id;
    e.projectile_id = projectile_id;
    e.weapon = w;
    e.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000 * mm};
    e.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    return e;
}

TEST(RemoteProjectileReconstructorDetonations, AnExplosiveRoundIntoTerrainGivesOneAtItsEnd) {
    ASSERT_TRUE(yieldPropertiesForWeapon(k_explosive).has_explosion);
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire =
        makeDownwardShot(tickFromNanos(10 * k_physics_tick_ns), 31, k_explosive);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    EXPECT_TRUE(reconstructor.detonations().empty());
    int detonations = 0;
    bool ended = false;
    for (int i = 0; i <= 60; ++i) {
        reconstructor.step(ticksAfter(fire.tick, i), map, constraint, {}, {});
        bool const tracked = !reconstructor.projectiles().empty();
        std::vector<ExplosionEvent> const& d = reconstructor.detonations();
        if (!ended && !tracked) {
            ended = true;
            ASSERT_EQ(d.size(), 1U) << "at the step the round ends, tick " << i;
            EXPECT_EQ(d[0].tick, ticksAfter(fire.tick, i));
            EXPECT_EQ(d[0].owner, k_remote_id);
            EXPECT_EQ(d[0].projectile_id, 31U);
            EXPECT_EQ(d[0].weapon, k_explosive);
            EXPECT_LT(d[0].position.z, fire.position.z);
        } else {
            EXPECT_TRUE(d.empty()) << "tick " << i;
        }
        detonations += static_cast<int>(d.size());
    }
    EXPECT_TRUE(ended) << "the round never reached the ground";
    EXPECT_EQ(detonations, 1);
}

TEST(RemoteProjectileReconstructorDetonations, ACatchUpGivesItInTheCatchUpStep) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire =
        makeDownwardShot(tickFromNanos(10 * k_physics_tick_ns), 32, k_explosive);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(ticksAfter(fire.tick, 60), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());
    ASSERT_EQ(reconstructor.detonations().size(), 1U);
    EXPECT_EQ(reconstructor.detonations()[0].projectile_id, 32U);
    reconstructor.step(ticksAfter(fire.tick, 61), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.detonations().empty());
}

TEST(RemoteProjectileReconstructorDetonations, ANonExplosiveRoundIntoTerrainGivesNone) {
    weapon::WeaponType const w = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    ASSERT_FALSE(yieldPropertiesForWeapon(w).has_explosion);
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeDownwardShot(tickFromNanos(10 * k_physics_tick_ns), 33, w);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    for (int i = 0; i <= 60; ++i) {
        reconstructor.step(ticksAfter(fire.tick, i), map, constraint, {}, {});
        EXPECT_TRUE(reconstructor.detonations().empty()) << i;
    }
    EXPECT_TRUE(reconstructor.projectiles().empty());
}

TEST(RemoteProjectileReconstructorDetonations, ALifetimeExpiryGivesNone) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent fire = makeDownwardShot(tickFromNanos(10 * k_physics_tick_ns), 34, k_explosive);
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 2'000'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    std::optional<ProjectileState> last;
    int i = 0;
    for (; i < 3'000; ++i) {
        reconstructor.step(ticksAfter(fire.tick, i), map, constraint, {}, {});
        EXPECT_TRUE(reconstructor.detonations().empty()) << i;
        if (reconstructor.projectiles().empty()) break;
        last = reconstructor.projectiles()[0];
    }
    ASSERT_LT(i, 3'000) << "the round never expired";
    ASSERT_TRUE(last.has_value());
    EXPECT_GT(last->live.position.z, 1'000'000 * mm)
        << "it must expire in the air, far from terrain";
}

TEST(RemoteProjectileReconstructorDetonations, AnIngestEndedRoundGivesNone) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire =
        makeDownwardShot(tickFromNanos(10 * k_physics_tick_ns), 35, k_explosive);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(fire.tick, map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1U);
    reconstructor.ingest({makeExplosionEvent(ticksAfter(fire.tick, 1), 35)}, constraint);
    for (int i = 1; i <= 60; ++i) {
        reconstructor.step(ticksAfter(fire.tick, i), map, constraint, {}, {});
        EXPECT_TRUE(reconstructor.detonations().empty()) << i;
    }
    EXPECT_TRUE(reconstructor.projectiles().empty());
}

TEST(RemoteProjectileReconstructorDetonations, IngestingAMeleeSwingChangesNothing) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent swing =
        makeDownwardShot(tickFromNanos(10 * k_physics_tick_ns), 0, weapon::WeaponType::k_none);
    swing.kind = NetEventKind::k_melee_swing;
    swing.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({swing}, constraint);
    EXPECT_TRUE(reconstructor.projectiles().empty());
    for (int i = 0; i <= 20; ++i) {
        reconstructor.step(ticksAfter(swing.tick, i), map, constraint, {}, {});
        EXPECT_TRUE(reconstructor.projectiles().empty()) << i;
        EXPECT_TRUE(reconstructor.detonations().empty()) << i;
    }

    // A tracked round with the swing's id is left as it was.
    NetGameEvent const fire = makeDownwardShot(ticksAfter(swing.tick, 30), 41, k_explosive);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(fire.tick, map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1U);
    std::vector<ProjectileState> const before = reconstructor.projectiles();
    NetGameEvent same_id = swing;
    same_id.projectile_id = 41;
    reconstructor.ingest({same_id}, constraint);
    ASSERT_EQ(reconstructor.projectiles().size(), 1U);
    EXPECT_QUANTITY_EQ(reconstructor.projectiles()[0].live.position.z, before[0].live.position.z);
    EXPECT_TRUE(reconstructor.detonations().empty());
}

TEST(RemoteProjectileReconstructorDetonations, ResetClearsThem) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire =
        makeDownwardShot(tickFromNanos(10 * k_physics_tick_ns), 36, k_explosive);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(ticksAfter(fire.tick, 60), map, constraint, {}, {});
    ASSERT_FALSE(reconstructor.detonations().empty());
    reconstructor.reset();
    EXPECT_TRUE(reconstructor.detonations().empty());
}

// Rubber patches: a reconstructed bouncing round steps exactly as stepProjectile with the same
// patches, tick by tick, and the patch changes its flight.
std::vector<ProjectileState> referenceFlight(NetGameEvent const& fire, GameMap const& map,
                                             std::vector<RubberPatch> const& patches, int ticks) {
    ProjectileState ref;
    ref.spawn.id = fire.projectile_id;
    ref.spawn.owner = fire.owner;
    ref.spawn.weapon = fire.weapon;
    ref.live.position = fire.position;
    ref.live.prev_position = fire.position;
    ref.live.velocity = fire.velocity;
    ref.spawn.spawn_timestamp = fire.tick;
    std::vector<ProjectileState> out;
    for (int i = 0; i <= ticks; ++i) {
        TickPoint const now = tickFromNanos(toNanos(fire.tick) + i * k_physics_tick_ns);
        ref = stepProjectile(ref, map, now, MovementConstraint{}, map.structures, patches);
        out.push_back(ref);
        if (ref.live.should_despawn) break;
    }
    return out;
}

TEST(RemoteProjectileReconstructor, BouncingRoundOnARubberPatchMatchesStepProjectileTickByTick) {
    GameMap const map = flatFloor();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    NetGameEvent fire = makeFireEvent(fire_tick, k_remote_id, 77);
    fire.weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 3'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{500 * mm / s, 0 * mm / s, -15'000 * mm / s};

    RubberPatch patch;
    patch.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, 500 * mm};
    patch.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    patch.spawn_tick = tickFromNanos(0);
    std::vector<RubberPatch> const patches{patch};

    constexpr int k_ticks = 40;
    std::vector<ProjectileState> const ref = referenceFlight(fire, map, patches, k_ticks);
    std::vector<ProjectileState> const plain = referenceFlight(fire, map, {}, k_ticks);
    ASSERT_EQ(ref.size(), static_cast<std::size_t>(k_ticks + 1));
    bool differs = false;
    for (std::size_t i = 0; i < ref.size() && i < plain.size(); ++i) {
        if (ref[i].live.velocity.z != plain[i].live.velocity.z) differs = true;
    }
    EXPECT_TRUE(differs) << "test setup: the patch must change the reference flight";

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    for (int i = 0; i <= k_ticks; ++i) {
        TickPoint const now = tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns);
        reconstructor.step(now, map, constraint, {}, {}, patches);
        ASSERT_EQ(reconstructor.projectiles().size(), 1U) << i;
        ProjectileState const& recon = reconstructor.projectiles()[0];
        EXPECT_EQ(recon.live.position.x, ref[i].live.position.x) << i;
        EXPECT_EQ(recon.live.position.z, ref[i].live.position.z) << i;
        EXPECT_EQ(recon.live.velocity.x, ref[i].live.velocity.x) << i;
        EXPECT_EQ(recon.live.velocity.z, ref[i].live.velocity.z) << i;
    }
}

// --- Rounds removed before any step() published them: unseenEnded().

constexpr std::uint64_t k_unseen_owner = 2;

TickPoint ticksAfter(TickPoint t, std::int64_t n) {
    return tickFromNanos(toNanos(t) + n * k_physics_tick_ns);
}

// An independent stepProjectile reference for `fire`, stepped from its spawn tick through `last`
// (inclusive) or until it despawns: the last stepped state and its tick.
struct ReferenceEnd {
    ProjectileState state;
    TickPoint tick;
};

ReferenceEnd referenceRun(NetGameEvent const& fire, GameMap const& map, TickPoint last) {
    ProjectileState ref;
    ref.spawn.id = fire.projectile_id;
    ref.spawn.owner = fire.owner;
    ref.spawn.weapon = fire.weapon;
    ref.live.position = fire.position;
    ref.live.prev_position = fire.position;
    ref.live.velocity = fire.velocity;
    ref.spawn.spawn_timestamp = fire.tick;
    MovementConstraint const constraint;
    TickPoint t = fire.tick;
    for (;;) {
        ref = stepProjectile(ref, map, t, constraint);
        if (ref.live.should_despawn || t >= last) return {ref, t};
        t = ticksAfter(t, 1);
    }
}

TEST(RemoteProjectileReconstructor, ShortFlightInOneBatchIsListedUnseenNeverPublished) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_unseen_owner, 600, weapon::ProjectileType::k_bullet_light);
    NetGameEvent explosion = makeExplosionEvent(ticksAfter(fire_tick, 3), 600);
    explosion.owner = k_unseen_owner;

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire, explosion}, constraint);
    EXPECT_TRUE(reconstructor.projectiles().empty());
    reconstructor.step(ticksAfter(fire_tick, 20), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());

    ReferenceEnd const ref = referenceRun(fire, map, ticksAfter(fire_tick, 3));
    ASSERT_EQ(reconstructor.unseenEnded().size(), 1u);
    UnseenRemoteRound const& u = reconstructor.unseenEnded().front();
    EXPECT_EQ(u.id, 600u);
    EXPECT_EQ(u.weapon, fire.weapon);
    EXPECT_EQ(u.owner, k_unseen_owner);
    EXPECT_EQ(u.owner_team, 0);
    EXPECT_QUANTITY_EQ(u.muzzle.x, fire.position.x);
    EXPECT_QUANTITY_EQ(u.muzzle.y, fire.position.y);
    EXPECT_QUANTITY_EQ(u.muzzle.z, fire.position.z);
    EXPECT_EQ(u.spawn_tick, fire_tick);
    EXPECT_LE(u.end_tick, ticksAfter(fire_tick, 3));
    EXPECT_EQ(u.end_tick, ref.tick);
    EXPECT_QUANTITY_EQ(u.end_position.x, ref.state.live.position.x);
    EXPECT_QUANTITY_EQ(u.end_position.y, ref.state.live.position.y);
    EXPECT_QUANTITY_EQ(u.end_position.z, ref.state.live.position.z);
}

TEST(RemoteProjectileReconstructor, RoundEndedBySolidWithinCatchUpIsListedUnseenAtTheHitTick) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    // Fired straight down from 1 m above the flat ground: the ground is the solid it hits.
    NetGameEvent fire = makeFireEvent(fire_tick, k_unseen_owner, 601);
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    TickPoint const now = ticksAfter(fire_tick, 20);
    reconstructor.step(now, map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());

    ReferenceEnd const ref = referenceRun(fire, map, now);
    ASSERT_TRUE(ref.state.live.should_despawn) << "the reference must hit the ground in time";
    ASSERT_EQ(reconstructor.unseenEnded().size(), 1u);
    UnseenRemoteRound const& u = reconstructor.unseenEnded().front();
    EXPECT_EQ(u.id, 601u);
    EXPECT_EQ(u.end_tick, ref.tick);
    EXPECT_LT(u.end_tick, now);
    EXPECT_QUANTITY_EQ(u.end_position.z, ref.state.live.position.z);
}

PlayerState agentOnTeam(std::uint64_t id, std::uint8_t team) {
    PlayerState a = agentAt(id, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm});
    a.spawn.team_id = team;
    return a;
}

TEST(RemoteProjectileReconstructorOwnerTeam, APublishedRoundTakesItsOwnersTeamFromAgents) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_remote_id, 700)}, constraint);
    reconstructor.step(ticksAfter(fire_tick, 2), map, constraint, {},
                       {agentOnTeam(9, 1), agentOnTeam(k_remote_id, 2)});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(reconstructor.projectiles()[0].spawn.owner, k_remote_id);
    EXPECT_EQ(reconstructor.projectiles()[0].spawn.owner_team, 2);
}

TEST(RemoteProjectileReconstructorOwnerTeam, AnOwnerMissingFromAgentsGivesTeamZero) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_remote_id, 701)}, constraint);
    reconstructor.step(ticksAfter(fire_tick, 2), map, constraint, {}, {agentOnTeam(9, 2)});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(reconstructor.projectiles()[0].spawn.owner_team, 0);
}

TEST(RemoteProjectileReconstructorOwnerTeam, ALaterTeamChangeOfTheOwnerKeepsThePublishedTeam) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_remote_id, 702)}, constraint);
    reconstructor.step(ticksAfter(fire_tick, 2), map, constraint, {},
                       {agentOnTeam(k_remote_id, 2)});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ASSERT_EQ(reconstructor.projectiles()[0].spawn.owner_team, 2);

    reconstructor.step(ticksAfter(fire_tick, 3), map, constraint, {},
                       {agentOnTeam(k_remote_id, 1)});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(reconstructor.projectiles()[0].spawn.owner_team, 2);

    // An owner gone from agents later does not reset it either.
    reconstructor.step(ticksAfter(fire_tick, 4), map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_EQ(reconstructor.projectiles()[0].spawn.owner_team, 2);
}

TEST(RemoteProjectileReconstructorOwnerTeam, AnUnseenEndedEntryCarriesItsOwnersTeam) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    NetGameEvent const fire = makeFireEvent(fire_tick, k_unseen_owner, 703);
    NetGameEvent explosion = makeExplosionEvent(ticksAfter(fire_tick, 3), 703);
    explosion.owner = k_unseen_owner;

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire, explosion}, constraint);
    reconstructor.step(ticksAfter(fire_tick, 20), map, constraint, {},
                       {agentOnTeam(k_unseen_owner, 2)});
    EXPECT_TRUE(reconstructor.projectiles().empty());
    ASSERT_EQ(reconstructor.unseenEnded().size(), 1u);
    EXPECT_EQ(reconstructor.unseenEnded().front().owner, k_unseen_owner);
    EXPECT_EQ(reconstructor.unseenEnded().front().owner_team, 2);
}

TEST(RemoteProjectileReconstructor, PublishedRoundIsNeverListedUnseen) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_unseen_owner, 602)}, constraint);
    reconstructor.step(ticksAfter(fire_tick, 2), map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    reconstructor.ingest({makeExplosionEvent(ticksAfter(fire_tick, 3), 602)}, constraint);
    reconstructor.step(ticksAfter(fire_tick, 4), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());
    EXPECT_TRUE(reconstructor.unseenEnded().empty());
}

TEST(RemoteProjectileReconstructor, BeamRoundIsNeverListedUnseen) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest(
        {makeFireEvent(fire_tick, k_unseen_owner, 603, weapon::ProjectileType::k_rail_slug),
         makeDespawnEvent(ticksAfter(fire_tick, 1), 603)},
        constraint);
    for (int i = 20; i <= 200; i += 20) {
        reconstructor.step(ticksAfter(fire_tick, i), map, constraint, {}, {});
        EXPECT_TRUE(reconstructor.unseenEnded().empty()) << "step " << i;
    }
}

TEST(RemoteProjectileReconstructor, UnseenEndedIsReplacedByEveryStep) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    EXPECT_TRUE(reconstructor.unseenEnded().empty()) << "empty before the first step";
    reconstructor.ingest({makeFireEvent(fire_tick, k_unseen_owner, 604),
                          makeDespawnEvent(ticksAfter(fire_tick, 3), 604)},
                         constraint);
    reconstructor.step(ticksAfter(fire_tick, 20), map, constraint, {}, {});
    ASSERT_EQ(reconstructor.unseenEnded().size(), 1u);
    reconstructor.step(ticksAfter(fire_tick, 21), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.unseenEnded().empty());
}

TEST(RemoteProjectileReconstructor, ResetEmptiesUnseenEnded) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_unseen_owner, 605),
                          makeDespawnEvent(ticksAfter(fire_tick, 3), 605)},
                         constraint);
    reconstructor.step(ticksAfter(fire_tick, 20), map, constraint, {}, {});
    ASSERT_EQ(reconstructor.unseenEnded().size(), 1u);
    reconstructor.reset();
    EXPECT_TRUE(reconstructor.unseenEnded().empty());
}

TEST(RemoteProjectileReconstructor, NeverSteppedUnseenRoundEndsAtItsMuzzleAndFireTick) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    NetGameEvent const fire = makeFireEvent(fire_tick, k_unseen_owner, 606);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire, makeDespawnEvent(ticksAfter(fire_tick, -1), 606)}, constraint);
    reconstructor.step(ticksAfter(fire_tick, 20), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());
    ASSERT_EQ(reconstructor.unseenEnded().size(), 1u);
    UnseenRemoteRound const& u = reconstructor.unseenEnded().front();
    EXPECT_EQ(u.end_tick, u.spawn_tick);
    EXPECT_EQ(u.spawn_tick, fire_tick);
    EXPECT_QUANTITY_EQ(u.end_position.x, fire.position.x);
    EXPECT_QUANTITY_EQ(u.end_position.y, fire.position.y);
    EXPECT_QUANTITY_EQ(u.end_position.z, fire.position.z);
}

TEST(RemoteProjectileReconstructor, UnpublishedRoundWithALaterDespawnIsRemovedByAnEarlierStep) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({makeFireEvent(fire_tick, k_unseen_owner, 607),
                          makeDespawnEvent(ticksAfter(fire_tick, 10), 607)},
                         constraint);
    TickPoint const now = ticksAfter(fire_tick, 2);
    reconstructor.step(now, map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());
    ASSERT_EQ(reconstructor.unseenEnded().size(), 1u);
    EXPECT_EQ(reconstructor.unseenEnded().front().end_tick, now);
}

// --- A settled hover mine without a despawn: k_remote_settled_mine_linger.

// A remote hover mine thrown down and forward onto the flat ground from 1.5 m.
NetGameEvent makeMineThrow(TickPoint tick, std::uint64_t projectile_id) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tick;
    e.owner = k_remote_id;
    e.projectile_id = projectile_id;
    e.weapon = weapon::WeaponType::k_mine_explosive;
    e.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1'500 * mm};
    e.velocity = Vec3<ExactSpeed>{1'000 * mm / s, 0 * mm / s, -3'000 * mm / s};
    return e;
}

constexpr int k_settle_search_ticks = 300;

// Steps `reconstructor` (which has ingested `fire`) one tick at a time from the fire tick until
// the published round is settledHoverMine; that step's now_tick, or nullopt.
std::optional<TickPoint> stepUntilSettled(RemoteProjectileReconstructor& reconstructor,
                                          NetGameEvent const& fire, GameMap const& map) {
    MovementConstraint const constraint;
    for (int i = 0; i <= k_settle_search_ticks; ++i) {
        TickPoint const now = ticksAfter(fire.tick, i);
        reconstructor.step(now, map, constraint, {}, {});
        if (reconstructor.projectiles().size() != 1u) return std::nullopt;
        if (settledHoverMine(reconstructor.projectiles()[0])) return now;
    }
    return std::nullopt;
}

TickPoint plusLinger(TickPoint t, std::int64_t extra_ns = 0) {
    return tickFromNanos(toNanos(t) + toNanos(k_remote_settled_mine_linger) + extra_ns);
}

TEST(RemoteSettledMine, AThrownHoverMineSettlesOnTheGround) {
    GameMap const map = makeFlatMap();
    NetGameEvent const fire = makeMineThrow(tickFromNanos(100 * k_physics_tick_ns), 700);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, MovementConstraint{});
    std::optional<TickPoint> const settled = stepUntilSettled(reconstructor, fire, map);
    ASSERT_TRUE(settled.has_value()) << "test setup: the mine must settle while published";
    EXPECT_GT(*settled, fire.tick);
}

TEST(RemoteSettledMine, StaysOneTickShortOfTheLingerAndIsGoneAtIt) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeMineThrow(tickFromNanos(100 * k_physics_tick_ns), 701);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    std::optional<TickPoint> const settled = stepUntilSettled(reconstructor, fire, map);
    ASSERT_TRUE(settled.has_value());

    reconstructor.step(plusLinger(*settled, -k_physics_tick_ns), map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u) << "one tick short of the linger";
    EXPECT_TRUE(settledHoverMine(reconstructor.projectiles()[0])) << "kept at its settled state";
    EXPECT_EQ(reconstructor.projectiles()[0].spawn.id, 701u);

    reconstructor.step(plusLinger(*settled), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty()) << "now_tick - t == linger removes it";
    EXPECT_TRUE(reconstructor.detonations().empty()) << "the linger is not a detonation";
    EXPECT_TRUE(reconstructor.unseenEnded().empty()) << "it was published";
}

TEST(RemoteSettledMine, IsGoneByAStepFarPastTheLinger) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeMineThrow(tickFromNanos(100 * k_physics_tick_ns), 702);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    std::optional<TickPoint> const settled = stepUntilSettled(reconstructor, fire, map);
    ASSERT_TRUE(settled.has_value());

    reconstructor.step(plusLinger(*settled, 7 * k_physics_tick_ns), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());
    EXPECT_TRUE(reconstructor.detonations().empty());
}

TEST(RemoteSettledMine, ADespawnAfterPublishingRemovesItAtTheNextStep) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeMineThrow(tickFromNanos(100 * k_physics_tick_ns), 703);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    std::optional<TickPoint> const settled = stepUntilSettled(reconstructor, fire, map);
    ASSERT_TRUE(settled.has_value());
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    reconstructor.ingest({makeDespawnEvent(*settled, 703)}, constraint);
    reconstructor.step(ticksAfter(*settled, 1), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty()) << "well before the linger";
    EXPECT_TRUE(reconstructor.unseenEnded().empty());
}

TEST(RemoteSettledMine, AnExplosionAfterPublishingRemovesItAtTheNextStep) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeMineThrow(tickFromNanos(100 * k_physics_tick_ns), 704);
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    std::optional<TickPoint> const settled = stepUntilSettled(reconstructor, fire, map);
    ASSERT_TRUE(settled.has_value());

    reconstructor.ingest({makeExplosionEvent(*settled, 704)}, constraint);
    reconstructor.step(ticksAfter(*settled, 1), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());
}

TEST(RemoteSettledMine, SettledAndLingeredOutBeforePublishingIsListedUnseen) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeMineThrow(tickFromNanos(100 * k_physics_tick_ns), 705);

    // The settle tick, from a reconstructor that publishes every tick.
    RemoteProjectileReconstructor probe(k_local_id);
    probe.ingest({fire}, constraint);
    std::optional<TickPoint> const settled = stepUntilSettled(probe, fire, map);
    ASSERT_TRUE(settled.has_value());

    // One late step catches the unpublished round up through its settle and its whole linger.
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(plusLinger(*settled), map, constraint, {}, {});
    EXPECT_TRUE(reconstructor.projectiles().empty());
    EXPECT_TRUE(reconstructor.detonations().empty());
    ASSERT_EQ(reconstructor.unseenEnded().size(), 1u);
    UnseenRemoteRound const& u = reconstructor.unseenEnded().front();
    EXPECT_EQ(u.id, 705u);
    EXPECT_EQ(u.weapon, fire.weapon);
    EXPECT_EQ(u.owner, fire.owner);
    EXPECT_EQ(u.spawn_tick, fire.tick);
    EXPECT_GE(u.end_tick, *settled);
}

TEST(RemoteSettledMine, AnUnpublishedRoundOneTickShortOfTheLingerIsPublished) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    NetGameEvent const fire = makeMineThrow(tickFromNanos(100 * k_physics_tick_ns), 706);
    RemoteProjectileReconstructor probe(k_local_id);
    probe.ingest({fire}, constraint);
    std::optional<TickPoint> const settled = stepUntilSettled(probe, fire, map);
    ASSERT_TRUE(settled.has_value());

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(plusLinger(*settled, -k_physics_tick_ns), map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    EXPECT_TRUE(settledHoverMine(reconstructor.projectiles()[0]));
    EXPECT_TRUE(reconstructor.unseenEnded().empty());
}

// Non-mine rounds keep their own end: present on every step before the tick stepProjectile ends
// them (a solid, a fuse or the lifetime), gone from that step on, with no linger.
TEST(RemoteSettledMine, NonMineRoundsEndWhereStepProjectileEndsThem) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    std::uint64_t id = 720;
    for (weapon::WeaponType const w : {weapon::WeaponType::k_grenade_bouncy_explosive,
                                       weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky,
                                                              weapon::PayloadType::k_explosive),
                                       weapon::armThrowWeapon(weapon::ImpactBehavior::k_impact,
                                                              weapon::PayloadType::k_explosive)}) {
        NetGameEvent fire = makeMineThrow(tickFromNanos(100 * k_physics_tick_ns), id++);
        fire.weapon = w;
        ProjectileState ref;
        ref.spawn.id = fire.projectile_id;
        ref.spawn.owner = fire.owner;
        ref.spawn.weapon = fire.weapon;
        ref.live.position = fire.position;
        ref.live.prev_position = fire.position;
        ref.live.velocity = fire.velocity;
        ref.spawn.spawn_timestamp = fire.tick;

        RemoteProjectileReconstructor reconstructor(k_local_id);
        reconstructor.ingest({fire}, constraint);
        bool ended = false;
        for (int i = 0; i <= 1'000 && !ended; ++i) {
            TickPoint const now = ticksAfter(fire.tick, i);
            ref = stepProjectile(ref, map, now, constraint);
            ended = ref.live.should_despawn || isProjectileExpired(ref, now);
            reconstructor.step(now, map, constraint, {}, {});
            ASSERT_EQ(reconstructor.projectiles().size(), ended ? 0u : 1u)
                << static_cast<int>(w) << " tick " << i;
            if (!ended) EXPECT_FALSE(settledHoverMine(reconstructor.projectiles()[0]));
        }
        EXPECT_TRUE(ended) << static_cast<int>(w) << ": the reference never ended";
    }
}

// --- every published beam round is drawn from its k_fire position -----------------------------
//
// step's \detail: a published beam-kind round's spawn.origin is its k_fire position while it
// flies, lingers frozen, or was caught up past now.

Vec3<Length> asLength(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

// The one published round is drawn from the fire position at `now`.
void expectBeamFromFirePosition(ProjectileState const& round, TickPoint /*now*/,
                                NetGameEvent const& fire, char const* label) {
    EXPECT_QUANTITY_EQ(round.spawn.origin.x, fire.position.x) << label;
    EXPECT_QUANTITY_EQ(round.spawn.origin.y, fire.position.y) << label;
    EXPECT_QUANTITY_EQ(round.spawn.origin.z, fire.position.z) << label;
}

// A railgun k_fire along +x on verticalSideCavern, `standoff_mm` short of its east wall's face
// (the fixture's wall: centred on x = +8000 mm, 200 mm half-width), mid-cavern in height.
NetGameEvent railShotAtWall(TickPoint tick, std::uint64_t id, std::int64_t standoff_mm,
                            std::int64_t speed_mm_per_s) {
    NetGameEvent e = makeFireEvent(tick, k_remote_id, id, weapon::ProjectileType::k_rail_slug);
    e.position = Vec3Point<ExactLength>{(7800 - standoff_mm) * mm, 0 * mm, 2000 * mm};
    e.velocity = Vec3<ExactSpeed>{speed_mm_per_s * mm / s, 0 * mm / s, 0 * mm / s};
    return e;
}

// Far faster than the 1 m standoff per tick: the slug meets the wall in its spawn tick.
constexpr std::int64_t k_spawn_tick_hit_speed = 5'000'000;

TEST(RemoteRailBeamConvention, AtTheFireTickPrevPositionIsTheFirePositionExactly) {
    GameMap const map = verticalSideCavern();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    NetGameEvent const fire = railShotAtWall(fire_tick, 500, 1000, k_spawn_tick_hit_speed);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(fire_tick, map, constraint, {}, {});

    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ProjectileState const& round = reconstructor.projectiles()[0];
    EXPECT_EQ(toMillimeters(round.live.prev_position.x), toMillimeters(fire.position.x));
    EXPECT_EQ(toMillimeters(round.live.prev_position.y), toMillimeters(fire.position.y));
    EXPECT_EQ(toMillimeters(round.live.prev_position.z), toMillimeters(fire.position.z));
}

TEST(RemoteRailBeamConvention, ShotEndingInItsSpawnTickIsDrawnFromTheMuzzleWhileItLingers) {
    GameMap const map = verticalSideCavern();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    NetGameEvent const fire = railShotAtWall(fire_tick, 501, 1000, k_spawn_tick_hit_speed);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    std::optional<Vec3Point<ExactLength>> end_position;
    for (int const n : {0, 1, 2, 5, 19}) {
        TickPoint const now = ticksAfter(fire_tick, n);
        reconstructor.step(now, map, constraint, {}, {});
        ASSERT_EQ(reconstructor.projectiles().size(), 1u) << "n " << n;
        ProjectileState const& round = reconstructor.projectiles()[0];
        expectBeamFromFirePosition(round, now, fire, "spawn-tick hit");
        if (!end_position) {
            end_position = round.live.position;
            continue;
        }
        EXPECT_EQ(toMillimeters(round.live.position.x), toMillimeters(end_position->x)) << n;
        EXPECT_EQ(toMillimeters(round.live.position.y), toMillimeters(end_position->y)) << n;
        EXPECT_EQ(toMillimeters(round.live.position.z), toMillimeters(end_position->z)) << n;
    }
}

TEST(RemoteRailBeamConvention, ShotEndingAFewTicksDownrangeIsDrawnFromTheMuzzleEveryTick) {
    GameMap const map = verticalSideCavern();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    // 14 m short of the wall at 5 m per tick: the slug hits it a few ticks after the fire.
    NetGameEvent const fire = railShotAtWall(fire_tick, 502, 14'000, 500'000);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    std::vector<std::int64_t> published_x;
    for (int n = 0; n <= 15; ++n) {
        TickPoint const now = ticksAfter(fire_tick, n);
        reconstructor.step(now, map, constraint, {}, {});
        ASSERT_EQ(reconstructor.projectiles().size(), 1u) << "n " << n;
        expectBeamFromFirePosition(reconstructor.projectiles()[0], now, fire, "downrange hit");
        published_x.push_back(toMillimeters(reconstructor.projectiles()[0].live.position.x));
    }
    // Premise: it moved downrange, then ended there (its published position stops moving).
    EXPECT_GT(published_x.back(), toMillimeters(fire.position.x));
    EXPECT_EQ(published_x[published_x.size() - 2], published_x.back())
        << "the slug never ended downrange";
}

TEST(RemoteRailBeamConvention, ShotCaughtUpPastNowByARecordedDespawnIsDrawnFromTheMuzzle) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_remote_id, 504, weapon::ProjectileType::k_rail_slug);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire, makeDespawnEvent(ticksAfter(fire_tick, 8), fire.projectile_id)},
                         constraint);
    std::vector<std::int64_t> published_x;
    for (int const n : {3, 5}) {
        TickPoint const now = ticksAfter(fire_tick, n);
        reconstructor.step(now, map, constraint, {}, {});
        ASSERT_EQ(reconstructor.projectiles().size(), 1u) << "n " << n;
        expectBeamFromFirePosition(reconstructor.projectiles()[0], now, fire, "caught up past now");
        published_x.push_back(toMillimeters(reconstructor.projectiles()[0].live.position.x));
    }
    // Premise: the recorded despawn made the step at F+3 catch the round up to its own end, so a
    // later step finds it frozen there instead of still in flight.
    EXPECT_GT(published_x[0], toMillimeters(fire.position.x));
    EXPECT_EQ(published_x[0], published_x[1]) << "the round was not caught up past now";
}

TEST(RemoteRailBeamConvention, LateFireEventIsDrawnFromTheMuzzle) {
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    TickPoint const now = ticksAfter(fire_tick, 4);

    {
        GameMap const map = makeFlatMap();
        NetGameEvent const fire =
            makeFireEvent(fire_tick, k_remote_id, 505, weapon::ProjectileType::k_rail_slug);
        RemoteProjectileReconstructor reconstructor(k_local_id);
        reconstructor.ingest({fire}, constraint);
        reconstructor.step(now, map, constraint, {}, {});
        ASSERT_EQ(reconstructor.projectiles().size(), 1u);
        expectBeamFromFirePosition(reconstructor.projectiles()[0], now, fire, "late, in flight");
    }
    {
        GameMap const map = verticalSideCavern();
        NetGameEvent const fire = railShotAtWall(fire_tick, 506, 1000, k_spawn_tick_hit_speed);
        RemoteProjectileReconstructor reconstructor(k_local_id);
        reconstructor.ingest({fire}, constraint);
        reconstructor.step(now, map, constraint, {}, {});
        ASSERT_EQ(reconstructor.projectiles().size(), 1u);
        expectBeamFromFirePosition(reconstructor.projectiles()[0], now, fire, "late, ended");
    }
}

TEST(RemoteRailBeamConvention, StepBeforeTheFireTickPublishesItAtTheFirePosition) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_remote_id, 507, weapon::ProjectileType::k_rail_slug);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(ticksAfter(fire_tick, -2), map, constraint, {}, {});

    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    ProjectileState const& round = reconstructor.projectiles()[0];
    EXPECT_EQ(toMillimeters(round.live.prev_position.x), toMillimeters(fire.position.x));
    EXPECT_EQ(toMillimeters(round.live.prev_position.y), toMillimeters(fire.position.y));
    EXPECT_EQ(toMillimeters(round.live.prev_position.z), toMillimeters(fire.position.z));
    EXPECT_EQ(toMillimeters(round.live.position.x), toMillimeters(fire.position.x));
    EXPECT_EQ(toMillimeters(round.live.position.y), toMillimeters(fire.position.y));
    EXPECT_EQ(toMillimeters(round.live.position.z), toMillimeters(fire.position.z));
}

TEST(RemoteRailBeamConvention, LastTickInsideTheLingerStillDrawsFromTheMuzzleThenItIsGone) {
    GameMap const map = verticalSideCavern();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    NetGameEvent const fire = railShotAtWall(fire_tick, 508, 1000, k_spawn_tick_hit_speed);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    reconstructor.step(fire_tick, map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);

    // It ended in its fire tick, so its linger runs from there.
    TickPoint const last_inside =
        tickFromNanos(toNanos(fire_tick) + toNanos(k_remote_beam_linger) - k_physics_tick_ns);
    reconstructor.step(last_inside, map, constraint, {}, {});
    ASSERT_EQ(reconstructor.projectiles().size(), 1u);
    expectBeamFromFirePosition(reconstructor.projectiles()[0], last_inside, fire, "last inside");

    reconstructor.step(tickFromNanos(toNanos(fire_tick) + toNanos(k_remote_beam_linger)), map,
                       constraint, {}, {});
    EXPECT_EQ(reconstructor.projectiles().size(), 0u);
}

// The reference a reconstructed round must match: its k_fire state, stepped once per tick from
// its own fire tick on.
ProjectileState firedRound(NetGameEvent const& fire) {
    ProjectileState ref;
    ref.spawn.id = fire.projectile_id;
    ref.spawn.owner = fire.owner;
    ref.spawn.weapon = referenceWeapon(weapon::projectile(fire.weapon));
    ref.spawn.spawn_timestamp = fire.tick;
    ref.live.position = fire.position;
    ref.live.prev_position = fire.position;
    ref.live.velocity = fire.velocity;
    return ref;
}

TEST(RemoteRailBeamConvention, NonBeamRoundsArePublishedExactlyAsStepped) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);

    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_disc, weapon::ProjectileType::k_bullet_light}) {
        NetGameEvent const fire = makeFireEvent(fire_tick, k_remote_id, 509, kind);
        ProjectileState ref = firedRound(fire);
        RemoteProjectileReconstructor reconstructor(k_local_id);
        reconstructor.ingest({fire}, constraint);

        for (int n = 0; n <= 5; ++n) {
            TickPoint const now = ticksAfter(fire_tick, n);
            ref = stepProjectile(ref, map, now, constraint);
            if (ref.live.should_despawn) break;
            reconstructor.step(now, map, constraint, {}, {});
            ASSERT_EQ(reconstructor.projectiles().size(), 1u) << static_cast<int>(kind) << n;
            ProjectileState const& got = reconstructor.projectiles()[0];
            EXPECT_EQ(toMillimeters(got.live.prev_position.x),
                      toMillimeters(ref.live.prev_position.x));
            EXPECT_EQ(toMillimeters(got.live.prev_position.y),
                      toMillimeters(ref.live.prev_position.y));
            EXPECT_EQ(toMillimeters(got.live.prev_position.z),
                      toMillimeters(ref.live.prev_position.z));
            EXPECT_EQ(toMillimeters(got.live.position.x), toMillimeters(ref.live.position.x));
            EXPECT_EQ(toMillimeters(got.live.position.y), toMillimeters(ref.live.position.y));
            EXPECT_EQ(toMillimeters(got.live.position.z), toMillimeters(ref.live.position.z));
            EXPECT_EQ(got.live.velocity.x.numerical_value_in(mm / s),
                      ref.live.velocity.x.numerical_value_in(mm / s));
            EXPECT_EQ(got.live.velocity.y.numerical_value_in(mm / s),
                      ref.live.velocity.y.numerical_value_in(mm / s));
            EXPECT_EQ(got.live.velocity.z.numerical_value_in(mm / s),
                      ref.live.velocity.z.numerical_value_in(mm / s));
        }
    }
}

// A rail round's published copy is its stepped state through flight and the whole linger:
// prev_position/position equal an independent stepProjectile reference at every tick it flies,
// stay at the reference's last stepped state while it lingers frozen, and spawn.origin stays the
// k_fire position throughout.
TEST(RemoteRailBeamConvention, PublishedRailRoundCarriesItsSteppedStateThroughTheLinger) {
    GameMap const map = verticalSideCavern();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    // 14 m short of the wall at 5 m per tick: a few ticks of flight, then the linger.
    NetGameEvent const fire = railShotAtWall(fire_tick, 510, 14'000, 500'000);

    ProjectileState ref = firedRound(fire);
    std::optional<TickPoint> ended_at;
    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    bool saw_flight = false;
    bool saw_linger = false;
    for (int n = 0; n < 60; ++n) {
        TickPoint const now = ticksAfter(fire_tick, n);
        if (!ended_at) {
            ref = stepProjectile(ref, map, now, constraint);
            if (ref.live.should_despawn || isProjectileExpired(ref, now)) ended_at = now;
        }
        reconstructor.step(now, map, constraint, {}, {});
        if (ended_at && toNanos(now) - toNanos(*ended_at) >= toNanos(k_remote_beam_linger)) {
            EXPECT_EQ(reconstructor.projectiles().size(), 0u) << "n " << n;
            break;
        }
        ASSERT_EQ(reconstructor.projectiles().size(), 1u) << "n " << n;
        ProjectileState const& got = reconstructor.projectiles()[0];
        (ended_at ? saw_linger : saw_flight) = true;

        EXPECT_QUANTITY_EQ(got.live.prev_position.x, ref.live.prev_position.x) << "n " << n;
        EXPECT_QUANTITY_EQ(got.live.prev_position.y, ref.live.prev_position.y) << "n " << n;
        EXPECT_QUANTITY_EQ(got.live.prev_position.z, ref.live.prev_position.z) << "n " << n;
        EXPECT_QUANTITY_EQ(got.live.position.x, ref.live.position.x) << "n " << n;
        EXPECT_QUANTITY_EQ(got.live.position.y, ref.live.position.y) << "n " << n;
        EXPECT_QUANTITY_EQ(got.live.position.z, ref.live.position.z) << "n " << n;
        EXPECT_FALSE(got.live.should_despawn) << "n " << n;
        expectBeamFromFirePosition(got, now, fire, "stepped through the linger");
    }
    EXPECT_TRUE(saw_flight) << "the fixture must fly at least one tick before it ends";
    EXPECT_TRUE(saw_linger) << "the fixture must linger at least one tick after it ends";
}

// Smoke: the client's entry points (ingest, then step every tick) for a remote rail shot into a
// wall; the beam a renderer builds from each published state starts at the shooter's muzzle,
// ends at the published position and never points behind the shooter.
TEST(RemoteRailBeamSmoke, ARailShotIntoAWallIsDrawnForwardFromTheMuzzleAtEveryTick) {
    GameMap const map = verticalSideCavern();
    MovementConstraint const constraint = freeHeading();
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    NetGameEvent const fire = railShotAtWall(fire_tick, 510, 2000, k_spawn_tick_hit_speed);
    Vec3<Length> const muzzle = asLength(fire.position);
    Length const tolerance = 1.0 * mm;

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);

    for (int n = 0; n < 20; ++n) {
        TickPoint const now = ticksAfter(fire_tick, n);
        reconstructor.step(now, map, constraint, {}, {});
        ASSERT_EQ(reconstructor.projectiles().size(), 1u) << "n " << n;
        ProjectileState const& round = reconstructor.projectiles()[0];
        Vec3<Length> const position = asLength(round.live.position);
        Vec3<Length> const start = asLength(round.spawn.origin);

        EXPECT_QUANTITY_NEAR(start.x, muzzle.x, tolerance) << "n " << n;
        EXPECT_QUANTITY_NEAR(start.y, muzzle.y, tolerance) << "n " << n;
        EXPECT_QUANTITY_NEAR(start.z, muzzle.z, tolerance) << "n " << n;

        Vec3<Length> const along = position - start;
        double const forward = along.x.numerical_value_in(mm) *
                                   static_cast<double>(fire.velocity.x.numerical_value_in(mm / s)) +
                               along.y.numerical_value_in(mm) *
                                   static_cast<double>(fire.velocity.y.numerical_value_in(mm / s)) +
                               along.z.numerical_value_in(mm) *
                                   static_cast<double>(fire.velocity.z.numerical_value_in(mm / s));
        EXPECT_GT(forward, 0.0) << "n " << n << ": the beam points behind the muzzle";
    }
}

// --- ProjectileSpawn::origin: a reconstructed round's is its k_fire event's position ---

void expectOriginIsFirePosition(ProjectileState const& p, NetGameEvent const& fire, int tick) {
    EXPECT_QUANTITY_EQ(p.spawn.origin.x, fire.position.x) << "tick " << tick;
    EXPECT_QUANTITY_EQ(p.spawn.origin.y, fire.position.y) << "tick " << tick;
    EXPECT_QUANTITY_EQ(p.spawn.origin.z, fire.position.z) << "tick " << tick;
}

TEST(RemoteProjectileReconstructor, AFlyingRoundsOriginIsItsFirePositionAtEveryStep) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint{std::nullopt};
    TickPoint const fire_tick = tickFromNanos(40 * k_physics_tick_ns);
    NetGameEvent const fire = makeFireEvent(fire_tick, k_remote_id, 501);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    for (int i = 0; i < 8; ++i) {
        reconstructor.step(tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns), map,
                           constraint, {}, {});
        ASSERT_EQ(reconstructor.projectiles().size(), 1u) << "tick " << i;
        expectOriginIsFirePosition(reconstructor.projectiles()[0], fire, i);
    }
    EXPECT_NE(toMillimeters(reconstructor.projectiles()[0].live.position.x),
              toMillimeters(fire.position.x))
        << "setup: the round has flown off its fire position";
}

// A beam-kind round keeps its origin while it flies and while it lingers frozen after its end.
TEST(RemoteProjectileReconstructor, ABeamRoundsOriginIsItsFirePositionInFlightAndInTheLinger) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint;
    TickPoint const fire_tick = tickFromNanos(20 * k_physics_tick_ns);
    NetGameEvent const fire =
        makeFireEvent(fire_tick, k_remote_id, 502, weapon::ProjectileType::k_rail_slug);

    RemoteProjectileReconstructor reconstructor(k_local_id);
    reconstructor.ingest({fire}, constraint);
    std::optional<Vec3Point<ExactLength>> last;
    bool saw_frozen = false;
    for (int i = 0; i < 400; ++i) {
        reconstructor.step(tickFromNanos(toNanos(fire_tick) + i * k_physics_tick_ns), map,
                           constraint, {}, {});
        if (reconstructor.projectiles().empty()) break;
        ProjectileState const& p = reconstructor.projectiles()[0];
        expectOriginIsFirePosition(p, fire, i);
        if (last && last->x == p.live.position.x && last->y == p.live.position.y &&
            last->z == p.live.position.z) {
            saw_frozen = true;
        }
        last = p.live.position;
    }
    EXPECT_TRUE(saw_frozen) << "setup: the round lingered frozen after its end";
    EXPECT_TRUE(reconstructor.projectiles().empty()) << "setup: the linger ended";
}

// ---- hiding on a predicted agent contact ------------------------------------------------------

constexpr std::uint64_t k_victim = 5;
constexpr std::uint64_t k_hid_id = 900;

// A k_light agent standing at (x_mm, 0, 0).
PlayerState standing(double x_mm, std::uint64_t id = k_victim) {
    PlayerState a = makeAgent(x_mm, 0.0, id, suit::SuitType::k_light);
    a.live.body.grounded = true;
    return a;
}

std::int64_t victimCentreMm() {
    return std::llround(suitCapsule(suit::SuitType::k_light).heightMm().numerical_value_in(mm) /
                        2.0);
}

// A remote round of `w` at the victim's capsule-centre height, from x = `from_mm` along +x.
NetGameEvent shotAlongX(TickPoint tick, weapon::WeaponType w, std::int64_t from_mm,
                        std::int64_t speed_mm_s, std::uint64_t id = k_hid_id) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tick;
    e.owner = k_remote_id;
    e.projectile_id = id;
    e.weapon = w;
    e.position = Vec3Point<ExactLength>{from_mm * mm, 0 * mm, victimCentreMm() * mm};
    e.velocity = Vec3<ExactSpeed>{speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
    return e;
}

ProjectileState const* findRound(RemoteProjectileReconstructor const& r, std::uint64_t id) {
    for (ProjectileState const& p : r.projectiles()) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

bool hasDetonation(std::vector<ExplosionEvent> const& list, std::uint64_t id) {
    for (ExplosionEvent const& e : list) {
        if (e.projectile_id == id) return true;
    }
    return false;
}

bool hasBounce(std::vector<BounceEvent> const& list, std::uint64_t id) {
    for (BounceEvent const& e : list) {
        if (e.projectile_id == id) return true;
    }
    return false;
}

// The contact the kernel's rules give for `fire` against `agents` (unchanging), stepping the round
// with stepProjectile on `map`: its tick and point, or nullopt within `max_ticks`.
struct ReferenceContact {
    TickPoint tick;
    RoundContact contact;
};
std::optional<ReferenceContact> referenceContact(NetGameEvent const& fire, GameMap const& map,
                                                 std::vector<PlayerState> const& agents,
                                                 int max_ticks) {
    ProjectileState p;
    p.spawn.id = fire.projectile_id;
    p.spawn.owner = fire.owner;
    p.spawn.weapon = fire.weapon;
    p.spawn.spawn_timestamp = fire.tick;
    p.spawn.origin = fire.position;
    p.live.position = fire.position;
    p.live.prev_position = fire.position;
    p.live.velocity = fire.velocity;
    for (int i = 0; i < max_ticks; ++i) {
        TickPoint const t = ticksAfter(fire.tick, i);
        p = stepProjectile(p, map, t, freeHeading());
        std::vector<ContactTarget> targets;
        for (PlayerState const& a : agents) targets.push_back(contactTargetOf(a, t));
        if (std::optional<RoundContact> c = firstAgentContact(p, t, targets)) {
            return ReferenceContact{t, *c};
        }
        if (p.live.should_despawn) return std::nullopt;
    }
    return std::nullopt;
}

// Per step: whether the round was listed, and its state then.
struct StepView {
    TickPoint tick;
    std::optional<ProjectileState> round;
    bool detonated = false;
    bool leadable = false;
    bool bounced = false;
};

// No prediction holds the round: relist() before every step keeps it judged by the
// reconstructor's own contact test.
StepView stepAndLook(RemoteProjectileReconstructor& r, TickPoint now, GameMap const& map,
                     std::vector<PlayerState> const& agents, std::uint64_t id = k_hid_id) {
    r.relist();
    r.step(now, map, freeHeading(), {}, agents);
    StepView v;
    v.tick = now;
    if (ProjectileState const* p = findRound(r, id)) v.round = *p;
    v.detonated = hasDetonation(r.detonations(), id);
    v.leadable = hasDetonation(r.leadableDetonations(), id);
    v.bounced = hasBounce(r.bounces(), id);
    return v;
}

TickPoint const k_hide_fire_tick = tickFromNanos(100 * k_physics_tick_ns);

// The disc of the contract: fired at a standing victim, a wall 4.8 m behind it.
TEST(RemoteRoundHiding, ARoundIsOutputOnceAtTheContactThenNeverAgainEvenPastTheWall) {
    GameMap const map = verticalSideCavern();
    std::vector<PlayerState> const agents = {standing(3'000.0)};
    NetGameEvent const fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_disc_launcher_m, -6'000, 60'000);
    std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 100);
    ASSERT_TRUE(ref.has_value()) << "test setup: the disc meets the victim";

    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    int listed_at_contact = 0;
    for (int i = 0; i <= 80; ++i) {
        StepView const v = stepAndLook(r, ticksAfter(k_hide_fire_tick, i), map, agents);
        EXPECT_FALSE(v.detonated) << i;
        EXPECT_FALSE(v.leadable) << i;
        EXPECT_FALSE(v.bounced) << i;
        if (v.tick < ref->tick) {
            ASSERT_TRUE(v.round.has_value()) << "flying before the contact, tick " << i;
            EXPECT_FALSE(v.round->live.should_despawn) << i;
        } else if (v.tick == ref->tick) {
            ASSERT_TRUE(v.round.has_value()) << "output once at the contact";
            ++listed_at_contact;
            EXPECT_TRUE(v.round->live.should_despawn);
            EXPECT_QUANTITY_EQ(v.round->live.position.x, ref->contact.point.x);
            EXPECT_QUANTITY_EQ(v.round->live.position.y, ref->contact.point.y);
            EXPECT_QUANTITY_EQ(v.round->live.position.z, ref->contact.point.z);
        } else {
            EXPECT_FALSE(v.round.has_value()) << "hidden after its contact, tick " << i;
        }
    }
    EXPECT_EQ(listed_at_contact, 1);
    EXPECT_TRUE(r.unseenEnded().empty());
}

TEST(RemoteRoundHiding, AnExplosionAfterTheContactOutputEndsItForGood) {
    GameMap const map = makeFlatMap();
    std::vector<PlayerState> const agents = {standing(3'000.0)};
    NetGameEvent const fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_disc_launcher_m, 0, 60'000);
    std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 100);
    ASSERT_TRUE(ref.has_value());

    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    TickPoint t = k_hide_fire_tick;
    for (; t <= ref->tick; t = ticksAfter(t, 1)) (void)stepAndLook(r, t, map, agents);
    NetGameEvent boom = makeExplosionEvent(ref->tick, k_hid_id);
    r.ingest({boom}, freeHeading());
    for (int i = 0; i < 100; ++i, t = ticksAfter(t, 1)) {
        StepView const v = stepAndLook(r, t, map, agents);
        EXPECT_FALSE(v.round.has_value()) << i;
        EXPECT_FALSE(v.detonated) << i;
    }
    EXPECT_TRUE(r.unseenEnded().empty()) << "it was output at its contact";
}

// Steps every tick until the hidden round is listed again; returns that tick.
std::optional<TickPoint> reappearance(RemoteProjectileReconstructor& r, GameMap const& map,
                                      std::vector<PlayerState> const& agents, TickPoint contact,
                                      int max_ticks) {
    for (int i = 1; i <= max_ticks; ++i) {
        StepView const v = stepAndLook(r, ticksAfter(contact, i), map, agents);
        if (v.round.has_value()) return v.tick;
        EXPECT_FALSE(v.detonated);
    }
    return std::nullopt;
}

// A slow disc in the cavern: hit 2 m from the muzzle, with room to fly on unseen past the
// timeout before it ends at the wall or floor.
struct HiddenRun {
    GameMap map = verticalSideCavern();
    std::vector<PlayerState> agents = {standing(-5'000.0)};
    NetGameEvent fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_disc_launcher_m, -7'000, 25'000);
};

void expectReappearsAfter(NanosecondI64 round_trip, std::optional<NanosecondI64> set) {
    HiddenRun run;
    std::optional<ReferenceContact> const ref =
        referenceContact(run.fire, run.map, run.agents, 100);
    ASSERT_TRUE(ref.has_value());
    RemoteProjectileReconstructor r(k_local_id);
    if (set) r.setRoundTrip(*set);
    r.ingest({run.fire}, freeHeading());
    for (TickPoint t = k_hide_fire_tick; t <= ref->tick; t = ticksAfter(t, 1)) {
        (void)stepAndLook(r, t, run.map, run.agents);
    }
    std::optional<TickPoint> const back = reappearance(r, run.map, run.agents, ref->tick, 200);
    ASSERT_TRUE(back.has_value()) << "shown again by the timeout";
    NanosecondI64 const wait = round_trip + k_hidden_round_grace;
    EXPECT_GE(toNanos(*back - ref->tick), toNanos(wait));
    EXPECT_LT(toNanos(*back - ref->tick), toNanos(wait) + k_physics_tick_ns);
    ProjectileState const& shown = *findRound(r, k_hid_id);
    EXPECT_FALSE(shown.live.should_despawn);
    EXPECT_GT(shown.live.position.x, ref->contact.point.x) << "at its stepped state, flown on";

    // From then it reports its end as a detonation, but never as a leadable one.
    bool detonated = false;
    for (int i = 1; i <= 200 && !detonated; ++i) {
        StepView const v = stepAndLook(r, ticksAfter(*back, i), run.map, run.agents);
        EXPECT_FALSE(v.leadable) << i;
        detonated = v.detonated;
    }
    EXPECT_TRUE(detonated) << "its wall or floor detonation is reported after it is shown again";
}

TEST(RemoteRoundHiding, WithoutAnEndEventItReappearsAfterTheGivenRoundTripPlusGrace) {
    NanosecondI64 const rtt = 50'000'000 * ns;
    expectReappearsAfter(rtt, rtt);
}

TEST(RemoteRoundHiding, WithoutAnEndEventItReappearsAfterTheDefaultRoundTripPlusGrace) {
    expectReappearsAfter(k_default_round_trip, std::nullopt);
}

TEST(RemoteRoundHiding, ANegativeRoundTripCountsAsZero) {
    expectReappearsAfter(0 * ns, -80'000'000 * ns);
}

TEST(RemoteRoundHiding, ResetKeepsTheRoundTrip) {
    HiddenRun run;
    std::optional<ReferenceContact> const ref =
        referenceContact(run.fire, run.map, run.agents, 100);
    ASSERT_TRUE(ref.has_value());
    RemoteProjectileReconstructor r(k_local_id);
    NanosecondI64 const rtt = 30'000'000 * ns;
    r.setRoundTrip(rtt);
    r.ingest(
        {shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_disc_launcher_m, -7'000, 25'000, 1)},
        freeHeading());
    r.step(k_hide_fire_tick, run.map, freeHeading(), {}, run.agents);
    r.reset();
    r.ingest({run.fire}, freeHeading());
    for (TickPoint t = k_hide_fire_tick; t <= ref->tick; t = ticksAfter(t, 1)) {
        (void)stepAndLook(r, t, run.map, run.agents);
    }
    std::optional<TickPoint> const back = reappearance(r, run.map, run.agents, ref->tick, 200);
    ASSERT_TRUE(back.has_value());
    EXPECT_GE(toNanos(*back - ref->tick), toNanos(rtt + k_hidden_round_grace));
    EXPECT_LT(toNanos(*back - ref->tick), toNanos(rtt + k_hidden_round_grace) + k_physics_tick_ns);
}

NetGameEvent attachTo(TickPoint tick, std::uint64_t id, std::uint64_t agent,
                      Vec3<ExactLength> offset) {
    return makeAttachEvent(tick, id, agent, offset);
}

// A sticky grenade into a victim standing 3 m before the cavern's wall.
struct StickyRun {
    GameMap map = verticalSideCavern();
    std::vector<PlayerState> agents = {standing(4'800.0)};
    NetGameEvent fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_grenade_sticky_explosive, 0, 40'000);
};

TEST(RemoteRoundHiding, AStickyRoundHeldAtItsContactRidesTheAgentAfterALateAttach) {
    StickyRun run;
    std::optional<ReferenceContact> const ref =
        referenceContact(run.fire, run.map, run.agents, 100);
    ASSERT_TRUE(ref.has_value());
    ASSERT_TRUE(ref->contact.attaches) << "test setup: a sticky hit";

    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({run.fire}, freeHeading());
    TickPoint t = k_hide_fire_tick;
    for (; t <= ref->tick; t = ticksAfter(t, 1)) (void)stepAndLook(r, t, run.map, run.agents);
    constexpr int k_attach_delay = 30;
    for (int i = 1; i < k_attach_delay; ++i, t = ticksAfter(t, 1)) {
        StepView const v = stepAndLook(r, ticksAfter(ref->tick, i), run.map, run.agents);
        EXPECT_FALSE(v.round.has_value()) << "hidden until its k_attach, " << i;
    }
    Vec3<ExactLength> const offset{-300 * mm, 0 * mm, victimCentreMm() * mm};
    r.ingest({attachTo(ref->tick, k_hid_id, k_victim, offset)}, freeHeading());
    for (int i = k_attach_delay; i < k_attach_delay + 5; ++i) {
        StepView const v = stepAndLook(r, ticksAfter(ref->tick, i), run.map, run.agents);
        ASSERT_TRUE(v.round.has_value()) << "shown again riding the agent, " << i;
        EXPECT_EQ(v.round->live.motion, ProjectileMotion::k_attached);
        EXPECT_EQ(v.round->live.attached_agent, k_victim);
        Vec3Point<ExactLength> const expected = run.agents[0].live.body.position + offset;
        EXPECT_QUANTITY_EQ(v.round->live.position.x, expected.x);
        EXPECT_QUANTITY_EQ(v.round->live.position.z, expected.z);
    }
}

TEST(RemoteRoundHiding, ARoundShownAgainByTheTimeoutIsNeverHiddenAgain) {
    // The held sticky round resumes from its contact tick, through the victim it was hidden on.
    StickyRun run;
    std::optional<ReferenceContact> const ref =
        referenceContact(run.fire, run.map, run.agents, 100);
    ASSERT_TRUE(ref.has_value());
    RemoteProjectileReconstructor r(k_local_id);
    r.setRoundTrip(0 * ns);
    r.ingest({run.fire}, freeHeading());
    for (TickPoint t = k_hide_fire_tick; t <= ref->tick; t = ticksAfter(t, 1)) {
        (void)stepAndLook(r, t, run.map, run.agents);
    }
    std::optional<TickPoint> const back = reappearance(r, run.map, run.agents, ref->tick, 100);
    ASSERT_TRUE(back.has_value());
    for (int i = 1; i <= 60; ++i) {
        StepView const v = stepAndLook(r, ticksAfter(*back, i), run.map, run.agents);
        ASSERT_TRUE(v.round.has_value()) << "listed every step after it is shown again, " << i;
        EXPECT_FALSE(v.round->live.should_despawn) << i;
    }
}

TEST(RemoteRoundHiding, ARailSlugIsFrozenAtTheContactForTheLingerNeverHidden) {
    GameMap const map = verticalSideCavern();
    std::vector<PlayerState> const agents = {standing(0.0)};
    NetGameEvent const fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_railgun, -6'000, 500'000);
    ASSERT_EQ(weapon::projectile(fire.weapon), weapon::ProjectileType::k_rail_slug);
    std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 20);
    ASSERT_TRUE(ref.has_value());

    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    std::optional<TickPoint> gone;
    for (int i = 0; i <= 60 && !gone; ++i) {
        StepView const v = stepAndLook(r, ticksAfter(k_hide_fire_tick, i), map, agents);
        EXPECT_FALSE(v.detonated) << i;
        EXPECT_TRUE(r.unseenEnded().empty()) << i;
        if (!v.round) {
            gone = v.tick;
            break;
        }
        EXPECT_FALSE(v.round->live.should_despawn) << "never hidden, " << i;
        if (v.tick >= ref->tick) {
            EXPECT_QUANTITY_EQ(v.round->live.position.x, ref->contact.point.x) << i;
            EXPECT_QUANTITY_EQ(v.round->live.position.y, ref->contact.point.y) << i;
            EXPECT_QUANTITY_EQ(v.round->live.position.z, ref->contact.point.z) << i;
        }
    }
    ASSERT_TRUE(gone.has_value());
    EXPECT_EQ(toNanos(*gone - ref->tick), toNanos(k_remote_beam_linger));
}

TEST(RemoteRoundHiding, AHitDuringDeferredSteppingIsListedUnseenAtTheContact) {
    GameMap const map = makeFlatMap();
    std::vector<PlayerState> const agents = {standing(3'000.0)};
    NetGameEvent const fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_disc_launcher_m, 0, 60'000);
    std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 100);
    ASSERT_TRUE(ref.has_value());
    int const contact_ticks =
        static_cast<int>((toNanos(ref->tick) - toNanos(k_hide_fire_tick)) / k_physics_tick_ns);

    // The victim is the local agent: a round that can reach it is never warped.
    RemoteProjectileReconstructor r(k_victim);
    // The client steps (and stores its agents) every tick before the batch arrives.
    for (int i = 0; i < contact_ticks + 10; ++i) {
        r.step(ticksAfter(k_hide_fire_tick, i), map, freeHeading(), {}, agents);
    }
    r.ingest({fire, makeExplosionEvent(ticksAfter(ref->tick, 5), k_hid_id)}, freeHeading());
    StepView const v =
        stepAndLook(r, ticksAfter(k_hide_fire_tick, contact_ticks + 10), map, agents);
    EXPECT_FALSE(v.round.has_value());
    EXPECT_FALSE(v.detonated);
    ASSERT_EQ(r.unseenEnded().size(), 1u);
    UnseenRemoteRound const& u = r.unseenEnded().front();
    EXPECT_EQ(u.id, k_hid_id);
    EXPECT_EQ(u.end_tick, ref->tick);
    EXPECT_QUANTITY_EQ(u.end_position.x, ref->contact.point.x);
    EXPECT_QUANTITY_EQ(u.end_position.y, ref->contact.point.y);
    EXPECT_QUANTITY_EQ(u.end_position.z, ref->contact.point.z);
}

TEST(RemoteRoundHiding, TicksWithoutStoredTargetsAreNotTested) {
    GameMap const map = makeFlatMap();
    std::vector<PlayerState> const agents = {standing(3'000.0)};
    NetGameEvent const fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_disc_launcher_m, 0, 60'000);
    std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 100);
    ASSERT_TRUE(ref.has_value());

    // Ingested late; the one step that sees the agents is well past the contact tick.
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    TickPoint const now = ticksAfter(ref->tick, 20);
    StepView const v = stepAndLook(r, now, map, agents);
    ASSERT_TRUE(v.round.has_value()) << "not hidden: no targets for its contact tick";
    EXPECT_FALSE(v.round->live.should_despawn);
    EXPECT_GT(v.round->live.position.x, ref->contact.point.x);
}

TEST(RemoteRoundHiding, LeadableDetonationsAreAllDetonationsOfNeverHiddenRounds) {
    GameMap const map = makeFlatMap();
    RemoteProjectileReconstructor r(k_local_id);
    EXPECT_TRUE(r.leadableDetonations().empty());
    NetGameEvent const fire =
        makeDownwardShot(tickFromNanos(10 * k_physics_tick_ns), 31, k_explosive);
    r.ingest({fire}, MovementConstraint{});
    int seen = 0;
    for (int i = 0; i <= 60; ++i) {
        r.step(ticksAfter(fire.tick, i), map, MovementConstraint{}, {}, {});
        ASSERT_EQ(r.leadableDetonations().size(), r.detonations().size()) << i;
        for (std::size_t k = 0; k < r.detonations().size(); ++k) {
            EXPECT_EQ(r.leadableDetonations()[k].projectile_id, r.detonations()[k].projectile_id);
            EXPECT_EQ(r.leadableDetonations()[k].tick, r.detonations()[k].tick);
        }
        seen += static_cast<int>(r.detonations().size());
    }
    EXPECT_EQ(seen, 1) << "test setup: one detonation";
    r.reset();
    EXPECT_TRUE(r.leadableDetonations().empty());
}
// ---- drawing a round first seen late (warp) ---------------------------------------------------

TEST(ThreatExemptRadius, IsTheExemptRadiusForAWeaponWithoutAnExplosion) {
    constexpr weapon::WeaponType k_w = weapon::WeaponType::k_chaingun_s;
    ASSERT_EQ(extension<weapon::Explosion>(k_w), nullptr) << "test setup: no blast";
    EXPECT_QUANTITY_EQ(threatExemptRadius(k_w), k_threat_exempt_radius);
}

TEST(ThreatExemptRadius, IsTheLargerOfTheExemptRadiusAndTheGrownBlast) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_grenade_launcher_m,
          weapon::WeaponType::k_mortar}) {
        weapon::Explosion const* const e = extension<weapon::Explosion>(w);
        ASSERT_NE(e, nullptr) << "test setup: a blast";
        MilliMeterF64 const grown = e->radius + k_threat_blast_margin;
        EXPECT_QUANTITY_EQ(threatExemptRadius(w), std::max(k_threat_exempt_radius, grown));
        EXPECT_GE(threatExemptRadius(w), k_threat_exempt_radius);
    }
}

TEST(ThreatExemptRadius, TheMortarsGrownBlastExceedsTheExemptRadius) {
    weapon::Explosion const* const e = extension<weapon::Explosion>(weapon::WeaponType::k_mortar);
    ASSERT_NE(e, nullptr);
    EXPECT_GT(threatExemptRadius(weapon::WeaponType::k_mortar), k_threat_exempt_radius);
    EXPECT_QUANTITY_EQ(threatExemptRadius(weapon::WeaponType::k_mortar),
                       e->radius + k_threat_blast_margin);
}

constexpr std::uint64_t k_local = 7;
constexpr std::uint64_t k_warp_id = 950;
constexpr int k_lag = 20;
constexpr std::int64_t k_warp_speed = 60'000;
TickPoint const k_warp_fire = tickFromNanos(200 * k_physics_tick_ns);

TickPoint firstSeen() { return ticksAfter(k_warp_fire, k_lag); }
NanosecondI64 warpWindow() { return catchUpWindow(firstSeen() - k_warp_fire); }
int windowTicks() { return static_cast<int>(toNanos(warpWindow()) / k_physics_tick_ns); }

// A remote round of `w` from `from` along +x at `speed_mm_s`, fired at k_warp_fire.
NetGameEvent warpShot(weapon::WeaponType w, Vec3Point<ExactLength> from,
                      std::int64_t speed_mm_s = k_warp_speed, std::uint64_t id = k_warp_id) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = k_warp_fire;
    e.owner = k_remote_id;
    e.projectile_id = id;
    e.weapon = w;
    e.position = from;
    e.velocity = Vec3<ExactSpeed>{speed_mm_s * mm / s, 0 * mm / s, 0 * mm / s};
    return e;
}

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

// An open-air disc 5 m up on the wide floor.
NetGameEvent openDisc(std::uint64_t id = k_warp_id) {
    return warpShot(weapon::WeaponType::k_disc_launcher_m, pointMm(-30'000, 0, 5'000), k_warp_speed,
                    id);
}

// An agent whose capsule centre is at `centre`.
PlayerState agentCentredAt(std::uint64_t id, Vec3Point<ExactLength> const& centre) {
    PlayerState a = standing(0.0, id);
    a.live.body.position = centre + Vec3<ExactLength>{0 * mm, 0 * mm, -victimCentreMm() * mm};
    a.live.body.prev_position = a.live.body.position;
    a.live.body.grounded = false;
    return a;
}

// The local agent 30 m to the side of every open-air path.
PlayerState farLocal() { return agentCentredAt(k_local, pointMm(0, 30'000, 5'000)); }

double distanceMm(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    double const dx = static_cast<double>(toMillimeters(a.x) - toMillimeters(b.x));
    double const dy = static_cast<double>(toMillimeters(a.y) - toMillimeters(b.y));
    double const dz = static_cast<double>(toMillimeters(a.z) - toMillimeters(b.z));
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

std::optional<ProjectileState> findIn(std::vector<ProjectileState> const& list, std::uint64_t id) {
    for (ProjectileState const& p : list) {
        if (p.spawn.id == id) return p;
    }
    return std::nullopt;
}

std::optional<CatchUpClock> clockOf(RemoteProjectileReconstructor const& r, std::uint64_t id) {
    for (RoundClock const& c : r.clocks()) {
        if (c.projectile_id == id) return c.clock;
    }
    return std::nullopt;
}

bool isIdentity(CatchUpClock const& c) { return c.origin == c.first_shown; }

// The truth of `fire` per tick from its fire tick: a reconstructor that sees it on time.
std::vector<std::optional<ProjectileState>> truthPerTick(NetGameEvent const& fire,
                                                         GameMap const& map,
                                                         std::vector<PlayerState> const& agents,
                                                         int ticks) {
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    std::vector<std::optional<ProjectileState>> out;
    for (int i = 0; i <= ticks; ++i) {
        r.step(ticksAfter(fire.tick, i), map, freeHeading(), {}, agents);
        out.push_back(findIn(r.projectiles(), fire.projectile_id));
    }
    return out;
}

// One step of a late reconstructor, seen for round `id`.
struct WarpView {
    TickPoint now;
    std::optional<ProjectileState> truth;
    std::optional<ProjectileState> drawn;
    std::optional<CatchUpClock> clock;
    bool detonated = false;
    bool leadable = false;
    bool unseen = false;
};

// No prediction holds the round: relist() before every step keeps it judged by the
// reconstructor's own contact test.
WarpView warpStep(RemoteProjectileReconstructor& r, TickPoint now, GameMap const& map,
                  std::vector<PlayerState> const& agents, std::uint64_t id = k_warp_id) {
    r.relist();
    r.step(now, map, freeHeading(), {}, agents);
    WarpView v;
    v.now = now;
    v.truth = findIn(r.projectiles(), id);
    v.drawn = findIn(r.presentedProjectiles(), id);
    v.clock = clockOf(r, id);
    v.detonated = hasDetonation(r.detonations(), id);
    v.leadable = hasDetonation(r.leadableDetonations(), id);
    for (UnseenRemoteRound const& u : r.unseenEnded()) v.unseen = v.unseen || u.id == id;
    return v;
}

// The drawn tick S of a warped round listed at `now` (step(): spawn_timestamp = now - (S - fire)).
TickPoint drawnTick(ProjectileState const& p, TickPoint now, TickPoint fire) {
    return fire + (now - p.spawn.spawn_timestamp);
}

int ticksBetween(TickPoint from, TickPoint to) {
    return static_cast<int>((toNanos(to) - toNanos(from)) / k_physics_tick_ns);
}

void expectSamePosition(ProjectileState const& a, ProjectileState const& b) {
    EXPECT_QUANTITY_EQ(a.live.position.x, b.live.position.x);
    EXPECT_QUANTITY_EQ(a.live.position.y, b.live.position.y);
    EXPECT_QUANTITY_EQ(a.live.position.z, b.live.position.z);
}

void expectDrawnAtTruth(WarpView const& v) {
    ASSERT_EQ(v.drawn.has_value(), v.truth.has_value());
    if (!v.truth) return;
    expectSamePosition(*v.drawn, *v.truth);
    EXPECT_EQ(v.drawn->spawn.spawn_timestamp, v.truth->spawn.spawn_timestamp);
    EXPECT_EQ(v.drawn->live.should_despawn, v.truth->live.should_despawn);
}

TEST(RemoteRoundWarp, ALateDiscIsDrawnFromItsFireTickStateAndCatchesUpWithItsTruth) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents = {farLocal()};
    NetGameEvent const fire = openDisc();
    ASSERT_LT(threatExemptRadius(fire.weapon), 30'000.0 * mm) << "test setup: far";
    int const run = k_lag + windowTicks() + 15;
    std::vector<std::optional<ProjectileState>> const truth = truthPerTick(fire, map, agents, run);
    for (std::optional<ProjectileState> const& t : truth) {
        ASSERT_TRUE(t.has_value()) << "test setup: the disc flies through the run";
    }

    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    std::optional<TickPoint> last_s;
    std::optional<std::int64_t> last_x;
    for (int i = 0; k_lag + i <= run; ++i) {
        TickPoint const now = ticksAfter(firstSeen(), i);
        WarpView const v = warpStep(r, now, map, agents);
        ASSERT_TRUE(v.truth.has_value()) << i;
        ASSERT_TRUE(v.drawn.has_value()) << i;
        // Drawing leaves the truth as it is.
        expectSamePosition(*v.truth, *truth[static_cast<std::size_t>(k_lag + i)]);
        ASSERT_TRUE(v.clock.has_value()) << i;
        EXPECT_EQ(v.clock->origin, k_warp_fire);
        EXPECT_EQ(v.clock->first_shown, firstSeen());

        TickPoint const s = drawnTick(*v.drawn, now, k_warp_fire);
        EXPECT_GE(s, k_warp_fire) << i;
        EXPECT_LE(s, now) << i;
        int const s_index = ticksBetween(k_warp_fire, s);
        expectSamePosition(*v.drawn, *truth[static_cast<std::size_t>(s_index)]);
        EXPECT_FALSE(v.drawn->live.should_despawn) << i;
        if (i == 0) {
            EXPECT_EQ(s, k_warp_fire) << "first drawn at its fire-tick state, age 0";
            EXPECT_QUANTITY_EQ(now - v.drawn->spawn.spawn_timestamp, 0 * ns);
        }
        if (now - firstSeen() >= warpWindow()) {
            expectDrawnAtTruth(v);
        }
        if (last_s) {
            EXPECT_GE(s, *last_s) << "the drawn tick never goes back, " << i;
        }
        if (last_x) {
            EXPECT_GE(toMillimeters(v.drawn->live.position.x), *last_x) << "never backwards, " << i;
        }
        last_s = s;
        last_x = toMillimeters(v.drawn->live.position.x);
    }
}

TEST(RemoteRoundWarp, BulletsAndRailSlugsAreDrawnAtTruth) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents = {farLocal()};
    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_bullet_light, weapon::ProjectileType::k_rail_slug}) {
        NetGameEvent const fire =
            warpShot(referenceWeapon(kind), pointMm(-30'000, 0, 5'000), 300'000);
        RemoteProjectileReconstructor r(k_local);
        r.ingest({fire}, freeHeading());
        bool listed = false;
        for (int i = 0; i < 40; ++i) {
            WarpView const v = warpStep(r, ticksAfter(firstSeen(), i), map, agents);
            expectDrawnAtTruth(v);
            EXPECT_EQ(r.presentedProjectiles().size(), r.projectiles().size()) << i;
            EXPECT_TRUE(r.clocks().empty()) << i;
            listed = listed || v.truth.has_value();
        }
        EXPECT_TRUE(listed) << "test setup: the round was tracked";
    }
}

TEST(RemoteRoundWarp, ARoundFirstSeenBeyondTheMaxLagIsDrawnAtTruth) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents = {farLocal()};
    NetGameEvent const fire =
        warpShot(weapon::WeaponType::k_disc_launcher_m, pointMm(-30'000, 0, 5'000), 10'000);
    TickPoint const first = k_warp_fire + k_catch_up_max_lag + k_catch_up_max_lag / 2;
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    bool listed = false;
    for (int i = 0; i < 30; ++i) {
        WarpView const v = warpStep(r, ticksAfter(first, i), map, agents);
        expectDrawnAtTruth(v);
        EXPECT_FALSE(v.clock.has_value()) << i;
        listed = listed || v.truth.has_value();
    }
    EXPECT_TRUE(listed) << "test setup: the disc still flew 1.5 s after its fire tick";
}

TEST(RemoteRoundWarp, ADiscFiredAtTheLocalAgentIsDrawnAtTruth) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = openDisc();
    std::vector<PlayerState> const agents = {
        agentCentredAt(k_local, fire.position + Vec3<ExactLength>{30'000 * mm, 0 * mm, 0 * mm})};
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    for (int i = 0; i < 60; ++i) {
        WarpView const v = warpStep(r, ticksAfter(firstSeen(), i), map, agents);
        expectDrawnAtTruth(v);
        if (v.clock) EXPECT_TRUE(isIdentity(*v.clock)) << i;
    }
}

TEST(RemoteRoundWarp, ADeadLocalAgentIsNoThreat) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = openDisc();
    PlayerState dead =
        agentCentredAt(k_local, fire.position + Vec3<ExactLength>{30'000 * mm, 0 * mm, 0 * mm});
    dead.live.vitals.armor = 0;
    std::vector<PlayerState> const agents = {dead};
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    WarpView const v = warpStep(r, firstSeen(), map, agents);
    ASSERT_TRUE(v.clock.has_value()) << "warped: nothing is a threat to a dead agent";
    EXPECT_FALSE(isIdentity(*v.clock));
    ASSERT_TRUE(v.drawn.has_value());
    EXPECT_QUANTITY_EQ(firstSeen() - v.drawn->spawn.spawn_timestamp, 0 * ns);
}

// The local agent `side_mm` to the side of where the disc's truth is shortly before the window
// ends: reached only by the look-ahead of the first drawing step.
std::vector<PlayerState> localBesideTheLookAhead(GameMap const& map, NetGameEvent const& fire,
                                                 std::int64_t side_mm) {
    std::vector<std::optional<ProjectileState>> const truth =
        truthPerTick(fire, map, {farLocal()}, k_lag + windowTicks());
    std::optional<ProjectileState> const ahead =
        truth[static_cast<std::size_t>(k_lag + windowTicks() - 3)];
    EXPECT_TRUE(ahead.has_value());
    if (!ahead) return {};
    Vec3Point<ExactLength> const centre =
        ahead->live.position + Vec3<ExactLength>{0 * mm, side_mm * mm, 0 * mm};
    MilliMeterF64 const radius = threatExemptRadius(fire.weapon);
    for (int i = 0; i <= k_lag; ++i) {
        EXPECT_GT(distanceMm(truth[static_cast<std::size_t>(i)]->live.position, centre),
                  toMillimetersF64(radius))
            << "test setup: the past is outside the threat radius, " << i;
    }
    return {agentCentredAt(k_local, centre)};
}

TEST(RemoteRoundWarp, ADiscWhoseLookAheadPassesCloseToTheLocalAgentIsDrawnAtTruth) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = openDisc();
    ASSERT_LT(5'000.0 * mm, threatExemptRadius(fire.weapon));
    std::vector<PlayerState> const agents = localBesideTheLookAhead(map, fire, 5'000);
    ASSERT_FALSE(agents.empty());
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    for (int i = 0; i < 40; ++i) {
        WarpView const v = warpStep(r, ticksAfter(firstSeen(), i), map, agents);
        expectDrawnAtTruth(v);
        if (v.clock) EXPECT_TRUE(isIdentity(*v.clock)) << i;
    }
}

TEST(RemoteRoundWarp, ADiscWhoseLookAheadPassesFarFromTheLocalAgentIsWarped) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = openDisc();
    ASSERT_GT(20'000.0 * mm, threatExemptRadius(fire.weapon));
    std::vector<PlayerState> const agents = localBesideTheLookAhead(map, fire, 20'000);
    ASSERT_FALSE(agents.empty());
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    WarpView const v = warpStep(r, firstSeen(), map, agents);
    ASSERT_TRUE(v.clock.has_value());
    EXPECT_FALSE(isIdentity(*v.clock));
    ASSERT_TRUE(v.drawn.has_value());
    EXPECT_QUANTITY_EQ(firstSeen() - v.drawn->spawn.spawn_timestamp, 0 * ns);
}

TEST(RemoteRoundWarp, AWarpedRoundTheLocalAgentRunsTowardIsSnappedToTruthOnThatStep) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = openDisc();
    std::vector<PlayerState> agents = localBesideTheLookAhead(map, fire, 20'000);
    ASSERT_FALSE(agents.empty());
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    constexpr int k_turn = 3;
    for (int i = 0; i < k_turn; ++i) {
        WarpView const v = warpStep(r, ticksAfter(firstSeen(), i), map, agents);
        ASSERT_TRUE(v.clock.has_value());
        EXPECT_FALSE(isIdentity(*v.clock)) << "warped while far, " << i;
    }
    // Runs at the path: its body velocity points at where the disc will be.
    agents[0].live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, -110'000 * mm / s, 0 * mm / s};
    for (int i = k_turn; i < k_turn + 20; ++i) {
        WarpView const v = warpStep(r, ticksAfter(firstSeen(), i), map, agents);
        expectDrawnAtTruth(v);
        ASSERT_TRUE(v.clock.has_value()) << i;
        EXPECT_EQ(v.clock->origin, firstSeen()) << "the identity at its first_shown, " << i;
        EXPECT_EQ(v.clock->first_shown, firstSeen()) << i;
    }
}

TEST(RemoteRoundWarp, AnExplosionAheadOfTheDrawingEndsTheTruthAtOnceAndTheDrawingLater) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents = {farLocal()};
    RemoteProjectileReconstructor r(k_local);
    r.ingest({openDisc()}, freeHeading());
    (void)warpStep(r, firstSeen(), map, agents);
    TickPoint const boom_tick = ticksAfter(firstSeen(), 1);
    WarpView v = warpStep(r, boom_tick, map, agents);
    ASSERT_TRUE(v.drawn.has_value());
    ASSERT_LT(drawnTick(*v.drawn, boom_tick, k_warp_fire), boom_tick) << "test setup: behind";
    r.ingest({makeExplosionEvent(boom_tick, k_warp_id)}, freeHeading());

    int ends = 0;
    bool done = false;
    for (int i = 2; i < 60; ++i) {
        TickPoint const now = ticksAfter(firstSeen(), i);
        v = warpStep(r, now, map, agents);
        EXPECT_FALSE(v.truth.has_value()) << "gone from the truth at once, " << i;
        EXPECT_FALSE(v.unseen) << i;
        if (done) {
            EXPECT_FALSE(v.drawn.has_value()) << "not listed after its end, " << i;
            continue;
        }
        ASSERT_TRUE(v.drawn.has_value()) << "drawn until its drawn tick reaches the event, " << i;
        EXPECT_TRUE(v.clock.has_value()) << "its clock is listed while it is drawn, " << i;
        TickPoint const s = drawnTick(*v.drawn, now, k_warp_fire);
        if (v.drawn->live.should_despawn) {
            ++ends;
            done = true;
            EXPECT_GE(s, boom_tick);
        } else {
            EXPECT_LT(s, boom_tick) << i;
        }
    }
    EXPECT_EQ(ends, 1) << "listed once with should_despawn";
}

// A disc in the cavern toward its wall, the local agent far outside.
struct WallRun {
    GameMap map = verticalSideCavern();
    std::vector<PlayerState> agents = {agentCentredAt(k_local, pointMm(0, -40'000, 1'000))};
};

TEST(RemoteRoundWarp, AWallDetonationIsReportedWhenTheTruthReachesTheWall) {
    WallRun run;
    NetGameEvent const fire = warpShot(weapon::WeaponType::k_disc_launcher_m,
                                       pointMm(-7'000, 0, victimCentreMm()), k_warp_speed);
    // The on-time reference: the tick its truth detonates.
    std::optional<TickPoint> true_boom;
    {
        RemoteProjectileReconstructor ref(k_local);
        ref.ingest({fire}, freeHeading());
        for (int i = 0; i < 100 && !true_boom; ++i) {
            ref.step(ticksAfter(k_warp_fire, i), run.map, freeHeading(), {}, run.agents);
            if (hasDetonation(ref.detonations(), k_warp_id)) true_boom = ticksAfter(k_warp_fire, i);
        }
    }
    ASSERT_TRUE(true_boom.has_value());
    ASSERT_GT(*true_boom, firstSeen()) << "test setup: it hits the wall after it is first seen";

    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    int detonation_steps = 0;
    int ends = 0;
    for (int i = 0; i < 80; ++i) {
        TickPoint const now = ticksAfter(firstSeen(), i);
        WarpView const v = warpStep(r, now, run.map, run.agents);
        EXPECT_FALSE(v.unseen) << i;
        EXPECT_EQ(v.leadable, v.detonated) << i;
        if (v.detonated) {
            ++detonation_steps;
            EXPECT_EQ(now, *true_boom) << "reported at the true tick, not the drawn one";
            ASSERT_TRUE(v.drawn.has_value());
            EXPECT_LT(drawnTick(*v.drawn, now, k_warp_fire), now) << "drawn behind meanwhile";
            EXPECT_FALSE(v.drawn->live.should_despawn);
        }
        if (v.drawn && v.drawn->live.should_despawn) ++ends;
    }
    EXPECT_EQ(detonation_steps, 1);
    EXPECT_EQ(ends, 1) << "the drawing ends once, after the truth did";
}

TEST(RemoteRoundWarp, AWarpedRoundWhoseTruthEndsBeforeItIsDrawnIsNeverUnseen) {
    WallRun run;
    NetGameEvent const fire = warpShot(weapon::WeaponType::k_disc_launcher_m,
                                       pointMm(5'000, 0, victimCentreMm()), k_warp_speed);
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    WarpView const first = warpStep(r, firstSeen(), run.map, run.agents);
    EXPECT_FALSE(first.truth.has_value()) << "test setup: its truth ended in the catch-up";
    EXPECT_FALSE(first.unseen);
    ASSERT_TRUE(first.drawn.has_value()) << "drawn from its muzzle instead";
    EXPECT_QUANTITY_EQ(firstSeen() - first.drawn->spawn.spawn_timestamp, 0 * ns);
    ASSERT_TRUE(first.clock.has_value());
    EXPECT_FALSE(isIdentity(*first.clock));
    int ends = 0;
    for (int i = 1; i < 60; ++i) {
        WarpView const v = warpStep(r, ticksAfter(firstSeen(), i), run.map, run.agents);
        EXPECT_FALSE(v.unseen) << i;
        if (v.drawn && v.drawn->live.should_despawn) ++ends;
    }
    EXPECT_EQ(ends, 1);
}

// A victim (not the local agent) on the open-air disc's path, `ahead_mm` from its muzzle.
std::vector<PlayerState> victimOnThePath(NetGameEvent const& fire, std::int64_t ahead_mm) {
    return {
        agentCentredAt(k_victim, fire.position + Vec3<ExactLength>{ahead_mm * mm, 0 * mm, 0 * mm}),
        farLocal()};
}

TEST(RemoteRoundWarp, AHiddenWarpedRoundIsDrawnNoFurtherThanItsContact) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = openDisc();
    std::vector<PlayerState> const agents = victimOnThePath(fire, 20'000);
    std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 100);
    ASSERT_TRUE(ref.has_value());
    ASSERT_GT(ref->tick, firstSeen()) << "test setup: the contact is after the first step";

    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    // Up to the timeout that would show it again.
    TickPoint const shown_again = ref->tick + k_default_round_trip + k_hidden_round_grace;
    int ends = 0;
    for (int i = 0; ticksAfter(firstSeen(), i) < shown_again; ++i) {
        WarpView const v = warpStep(r, ticksAfter(firstSeen(), i), map, agents);
        if (!v.drawn) continue;
        EXPECT_LE(toMillimeters(v.drawn->live.position.x), toMillimeters(ref->contact.point.x))
            << i;
        if (v.drawn->live.should_despawn) {
            ++ends;
            EXPECT_QUANTITY_EQ(v.drawn->live.position.x, ref->contact.point.x);
            EXPECT_QUANTITY_EQ(v.drawn->live.position.y, ref->contact.point.y);
            EXPECT_QUANTITY_EQ(v.drawn->live.position.z, ref->contact.point.z);
        }
    }
    EXPECT_EQ(ends, 1) << "listed once at its contact";
}

TEST(RemoteRoundWarp, AHiddenWarpedRoundEndsWhereItsDrawnPathMeetsAnAgentFirst) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = openDisc();
    std::vector<PlayerState> agents = victimOnThePath(fire, 14'000);
    std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 100);
    ASSERT_TRUE(ref.has_value());
    ASSERT_GT(ref->tick, firstSeen());

    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    TickPoint now = firstSeen();
    WarpView v = warpStep(r, now, map, agents);
    for (; now < ref->tick;) {
        now = ticksAfter(now, 1);
        v = warpStep(r, now, map, agents);
    }
    ASSERT_TRUE(v.drawn.has_value());
    ASSERT_FALSE(v.drawn->live.should_despawn) << "test setup: drawn behind its contact";
    // The victim steps back onto the drawn path, just ahead of the drawn round.
    std::int64_t const cross_x = toMillimeters(v.drawn->live.position.x) + 3'000;
    ASSERT_LT(cross_x, toMillimeters(ref->contact.point.x) - 2'000) << "test setup: room";
    agents[0] = agentCentredAt(k_victim, pointMm(cross_x, 0, toMillimeters(fire.position.z)));

    int ends = 0;
    TickPoint const shown_again = ref->tick + k_default_round_trip + k_hidden_round_grace;
    for (int i = 1; ticksAfter(now, i) < shown_again; ++i) {
        v = warpStep(r, ticksAfter(now, i), map, agents);
        if (!v.drawn) continue;
        EXPECT_LE(toMillimeters(v.drawn->live.position.x), cross_x) << i;
        if (v.drawn->live.should_despawn) ++ends;
    }
    EXPECT_EQ(ends, 1) << "ended once, where the drawn path met the agent";
}

TEST(RemoteRoundWarp, AHiddenWarpedRoundShownAgainByTheTimeoutIsDrawnAtTruth) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = openDisc();
    std::vector<PlayerState> const agents = victimOnThePath(fire, 14'000);
    std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 100);
    ASSERT_TRUE(ref.has_value());
    ASSERT_GT(ref->tick, firstSeen());

    RemoteProjectileReconstructor r(k_local);
    r.setRoundTrip(0 * ns);
    r.ingest({fire}, freeHeading());
    bool shown_again = false;
    for (int i = 0; i < 80; ++i) {
        TickPoint const now = ticksAfter(firstSeen(), i);
        WarpView const v = warpStep(r, now, map, agents);
        if (now <= ref->tick || !v.truth) {
            EXPECT_FALSE(shown_again && !v.truth) << "listed every step once shown, " << i;
            continue;
        }
        shown_again = true;
        expectDrawnAtTruth(v);
        ASSERT_TRUE(v.clock.has_value()) << i;
        EXPECT_TRUE(isIdentity(*v.clock)) << i;
    }
    EXPECT_TRUE(shown_again) << "test setup: shown again by the timeout";
}

TEST(RemoteRoundWarp, AnAttachedWarpedRoundIsDrawnRidingItsAgentsCurrentPosition) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const fire = warpShot(weapon::WeaponType::k_grenade_sticky_explosive,
                                       pointMm(-30'000, 0, 5'000), 20'000);
    PlayerState rider = agentCentredAt(k_victim, pointMm(10'000, -10'000, 2'000));
    std::vector<PlayerState> agents = {rider, farLocal()};
    RemoteProjectileReconstructor r(k_local);
    r.ingest({fire}, freeHeading());
    (void)warpStep(r, firstSeen(), map, agents);
    WarpView v = warpStep(r, ticksAfter(firstSeen(), 1), map, agents);
    ASSERT_TRUE(v.clock.has_value());
    ASSERT_FALSE(isIdentity(*v.clock)) << "test setup: warped";
    Vec3<ExactLength> const offset{-300 * mm, 0 * mm, victimCentreMm() * mm};
    r.ingest({attachTo(ticksAfter(firstSeen(), 1), k_warp_id, k_victim, offset)}, freeHeading());

    int attached = 0;
    for (int i = 2; i < 60; ++i) {
        agents[0].live.body.position =
            agents[0].live.body.position + Vec3<ExactLength>{100 * mm, 0 * mm, 0 * mm};
        agents[0].live.body.prev_position = agents[0].live.body.position;
        v = warpStep(r, ticksAfter(firstSeen(), i), map, agents);
        if (!v.drawn || v.drawn->live.motion != ProjectileMotion::k_attached) continue;
        ++attached;
        Vec3Point<ExactLength> const expected = agents[0].live.body.position + offset;
        EXPECT_QUANTITY_EQ(v.drawn->live.position.x, expected.x) << i;
        EXPECT_QUANTITY_EQ(v.drawn->live.position.y, expected.y) << i;
        EXPECT_QUANTITY_EQ(v.drawn->live.position.z, expected.z) << i;
    }
    EXPECT_GT(attached, 0) << "drawn riding the agent";
}

TEST(RemoteRoundWarp, PresentedListsTheTrackedRoundsFirstThenTheWarpedOnesWhoseTruthEnded) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents = {farLocal()};
    constexpr std::uint64_t k_ended = 951;
    constexpr std::uint64_t k_flying = 952;
    RemoteProjectileReconstructor r(k_local);
    r.ingest({openDisc(k_ended), openDisc(k_flying)}, freeHeading());
    (void)warpStep(r, firstSeen(), map, agents);
    r.ingest({makeExplosionEvent(firstSeen(), k_ended)}, freeHeading());
    (void)warpStep(r, ticksAfter(firstSeen(), 1), map, agents);
    ASSERT_EQ(r.projectiles().size(), 1u);
    EXPECT_EQ(r.projectiles()[0].spawn.id, k_flying);
    ASSERT_EQ(r.presentedProjectiles().size(), 2u) << "the ended one still drawn behind";
    EXPECT_EQ(r.presentedProjectiles()[0].spawn.id, k_flying);
    EXPECT_EQ(r.presentedProjectiles()[1].spawn.id, k_ended);
}

TEST(RemoteRoundWarp, ClocksListWarpedAndSnappedRoundsAndResetEmptiesThem) {
    GameMap const map = wideFlatFloor();
    NetGameEvent const far = openDisc(960);
    NetGameEvent const at_local = warpShot(weapon::WeaponType::k_disc_launcher_m,
                                           pointMm(-30'000, 30'000, 5'000), k_warp_speed, 961);
    NetGameEvent const bullet = warpShot(referenceWeapon(weapon::ProjectileType::k_bullet_light),
                                         pointMm(-30'000, -30'000, 5'000), 300'000, 962);
    RemoteProjectileReconstructor r(k_local);
    EXPECT_TRUE(r.clocks().empty()) << "before the first step";
    EXPECT_TRUE(r.presentedProjectiles().empty());
    r.ingest({far, at_local, bullet}, freeHeading());
    (void)warpStep(r, firstSeen(), map, {farLocal()});
    std::optional<CatchUpClock> const warped = clockOf(r, 960);
    ASSERT_TRUE(warped.has_value());
    EXPECT_EQ(warped->origin, k_warp_fire);
    EXPECT_EQ(warped->first_shown, firstSeen());
    EXPECT_FALSE(clockOf(r, 962).has_value()) << "a bullet gets no clock";

    // Round 961 flies at the local agent (30 m ahead on its line): exempt at its decision, so it
    // gets no clock.
    EXPECT_FALSE(clockOf(r, 961).has_value());

    r.reset();
    EXPECT_TRUE(r.clocks().empty());
    EXPECT_TRUE(r.presentedProjectiles().empty());
}

// ---- predictable remote rounds and the prediction's listing -----------------------------------

constexpr std::uint64_t k_turret_bit = game::k_deployable_projectile_id_flag;
constexpr std::uint64_t k_flag_bit = k_flag_projectile_id_flag;

ProjectileState roundOfWeapon(std::uint64_t id, std::uint64_t owner, weapon::WeaponType w) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    p.spawn.weapon = w;
    return p;
}

TEST(PredictableRemoteRound, AnIdIsAgentMintedIffNeitherHighBitIsSet) {
    EXPECT_TRUE(isAgentMintedProjectileId(42));
    EXPECT_TRUE(isAgentMintedProjectileId((std::uint64_t{3} << 32) | 7));
    EXPECT_FALSE(isAgentMintedProjectileId(k_turret_bit | 42));
    EXPECT_FALSE(isAgentMintedProjectileId(k_flag_bit | 42));
    EXPECT_FALSE(isAgentMintedProjectileId(k_turret_bit | k_flag_bit | 42));
}

TEST(PredictableRemoteRound, ADiscWithAnAgentMintedIdIsPredictableWhateverItsOwner) {
    EXPECT_TRUE(isPredictableRemoteRound(
        roundOfWeapon(42, k_remote_id, weapon::WeaponType::k_disc_launcher_m)));
    EXPECT_TRUE(isPredictableRemoteRound(
        roundOfWeapon(42, k_local_id, weapon::WeaponType::k_disc_launcher_m)));
}

TEST(PredictableRemoteRound, TurretAndFlagIdsAreNotPredictable) {
    EXPECT_FALSE(isPredictableRemoteRound(
        roundOfWeapon(k_turret_bit | 42, k_remote_id, weapon::WeaponType::k_disc_launcher_m)));
    EXPECT_FALSE(isPredictableRemoteRound(
        roundOfWeapon(k_flag_bit | 42, k_remote_id, weapon::WeaponType::k_disc_launcher_m)));
}

TEST(PredictableRemoteRound, BeamsAndHoverMinesInFlightOrSettledAreNotPredictable) {
    ProjectileState const slug =
        roundOfWeapon(42, k_remote_id, referenceWeapon(weapon::ProjectileType::k_rail_slug));
    ASSERT_TRUE(isBeamProjectile(projectileBody(slug))) << "test setup";
    EXPECT_FALSE(isPredictableRemoteRound(slug));

    ProjectileState mine = roundOfWeapon(43, k_remote_id, weapon::WeaponType::k_mine_explosive);
    ASSERT_EQ(projectileBehavior(mine), weapon::ImpactBehavior::k_hover) << "test setup";
    ASSERT_FALSE(settledHoverMine(mine));
    EXPECT_FALSE(isPredictableRemoteRound(mine)) << "in flight";
    mine.live.motion = ProjectileMotion::k_hover;
    ASSERT_TRUE(settledHoverMine(mine));
    EXPECT_FALSE(isPredictableRemoteRound(mine)) << "settled";
}

constexpr std::uint64_t k_list_id = 960;
TickPoint const k_list_fire_tick = tickFromNanos(100 * k_physics_tick_ns);

// A remote disc along +x at the victim's centre height, far from every agent unless one is passed.
NetGameEvent listDisc(std::uint64_t id = k_list_id, TickPoint tick = k_list_fire_tick) {
    return shotAlongX(tick, weapon::WeaponType::k_disc_launcher_m, -7'000, 25'000, id);
}

void expectSameRound(ProjectileState const& got, ProjectileState const& want) {
    EXPECT_EQ(got.spawn.id, want.spawn.id);
    EXPECT_EQ(got.spawn.owner, want.spawn.owner);
    EXPECT_EQ(got.spawn.weapon, want.spawn.weapon);
    EXPECT_EQ(got.spawn.spawn_timestamp, want.spawn.spawn_timestamp);
    EXPECT_QUANTITY_EQ(got.live.position.x, want.live.position.x);
    EXPECT_QUANTITY_EQ(got.live.position.y, want.live.position.y);
    EXPECT_QUANTITY_EQ(got.live.position.z, want.live.position.z);
    EXPECT_QUANTITY_EQ(got.live.prev_position.x, want.live.prev_position.x);
    EXPECT_QUANTITY_EQ(got.live.velocity.x, want.live.velocity.x);
    EXPECT_QUANTITY_EQ(got.live.velocity.z, want.live.velocity.z);
    EXPECT_EQ(got.live.should_despawn, want.live.should_despawn);
    EXPECT_EQ(got.live.motion, want.live.motion);
}

bool listsId(RemoteProjectileReconstructor const& r, std::uint64_t id) {
    return std::any_of(r.newRounds().begin(), r.newRounds().end(),
                       [id](ProjectileState const& p) { return p.spawn.id == id; });
}

TEST(RemoteRoundListing, ARoundIsListedOnceByItsFirstStepAsProjectilesHoldsIt) {
    GameMap const map = verticalSideCavern();
    RemoteProjectileReconstructor r(k_local_id);
    EXPECT_TRUE(r.newRounds().empty()) << "before the first step";
    r.ingest({listDisc()}, freeHeading());
    r.step(ticksAfter(k_list_fire_tick, 3), map, freeHeading(), {}, {});
    ASSERT_EQ(r.newRounds().size(), 1U);
    ASSERT_EQ(r.projectiles().size(), 1U);
    expectSameRound(r.newRounds()[0], r.projectiles()[0]);
    for (int i = 4; i < 10; ++i) {
        r.step(ticksAfter(k_list_fire_tick, i), map, freeHeading(), {}, {});
        EXPECT_TRUE(r.newRounds().empty()) << i;
        EXPECT_NE(findRound(r, k_list_id), nullptr) << i;
    }
}

TEST(RemoteRoundListing, TwoRoundsOfOneBatchAreListedTogetherInProjectilesOrder) {
    GameMap const map = verticalSideCavern();
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({listDisc(k_list_id), listDisc(k_list_id + 1)}, freeHeading());
    r.step(k_list_fire_tick, map, freeHeading(), {}, {});
    ASSERT_EQ(r.projectiles().size(), 2U);
    ASSERT_EQ(r.newRounds().size(), 2U);
    for (std::size_t i = 0; i < 2; ++i) expectSameRound(r.newRounds()[i], r.projectiles()[i]);
}

TEST(RemoteRoundListing, ARoundWhoseDespawnArrivesBeforeItsFirstStepIsNeverListed) {
    GameMap const map = verticalSideCavern();
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({listDisc(), makeDespawnEvent(ticksAfter(k_list_fire_tick, 2), k_list_id)},
             freeHeading());
    for (int i = 0; i < 10; ++i) {
        r.step(ticksAfter(k_list_fire_tick, 4 + i), map, freeHeading(), {}, {});
        EXPECT_FALSE(listsId(r, k_list_id)) << i;
    }
}

TEST(RemoteRoundListing, ARoundThatHitsTheFloorDuringItsCatchUpIsUnseenNotListed) {
    GameMap const map = makeFlatMap();
    // A bullet: never drawn late, so its unseen end is listed (step()'s Warp rule).
    NetGameEvent fire = listDisc();
    fire.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    fire.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -60'000 * mm / s};
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    r.step(ticksAfter(k_list_fire_tick, 20), map, freeHeading(), {}, {});
    ASSERT_EQ(r.unseenEnded().size(), 1U) << "test setup: it hit the floor unseen";
    EXPECT_EQ(r.unseenEnded()[0].id, k_list_id);
    EXPECT_TRUE(r.newRounds().empty());
}

TEST(RemoteRoundListing, ARoundHiddenByItsOwnTestDuringItsCatchUpIsNeverListed) {
    HiddenRun run;
    run.fire.projectile_id = k_list_id;
    std::optional<ReferenceContact> const ref =
        referenceContact(run.fire, run.map, run.agents, 100);
    ASSERT_TRUE(ref.has_value());
    RemoteProjectileReconstructor r(k_local_id);
    r.setRoundTrip(0 * ns);
    r.ingest({run.fire}, freeHeading());
    // The first step's catch-up crosses the contact.
    TickPoint t = ticksAfter(ref->tick, 1);
    r.step(t, run.map, freeHeading(), {}, run.agents);
    ProjectileState const* at_contact = findRound(r, k_list_id);
    ASSERT_NE(at_contact, nullptr) << "output at its contact state";
    EXPECT_TRUE(at_contact->live.should_despawn);
    EXPECT_FALSE(listsId(r, k_list_id)) << "not on the contact-state step";
    bool shown_again = false;
    for (int i = 1; i <= 100; ++i) {
        t = ticksAfter(t, 1);
        r.step(t, run.map, freeHeading(), {}, run.agents);
        if (ProjectileState const* p = findRound(r, k_list_id)) {
            shown_again = shown_again || !p->live.should_despawn;
        }
        EXPECT_FALSE(listsId(r, k_list_id)) << i;
    }
    EXPECT_TRUE(shown_again) << "test setup: shown again by the timeout";
}

TEST(RemoteRoundListing, ARoundPublishedBeforeItsFireTickIsListedByTheStepReachingIt) {
    GameMap const map = verticalSideCavern();
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({listDisc()}, freeHeading());
    for (int i = -3; i < 0; ++i) {
        r.step(ticksAfter(k_list_fire_tick, i), map, freeHeading(), {}, {});
        ASSERT_NE(findRound(r, k_list_id), nullptr) << "published unstepped, " << i;
        EXPECT_TRUE(r.newRounds().empty()) << i;
    }
    r.step(k_list_fire_tick, map, freeHeading(), {}, {});
    ASSERT_EQ(r.newRounds().size(), 1U);
    expectSameRound(r.newRounds()[0], *findRound(r, k_list_id));
    r.step(ticksAfter(k_list_fire_tick, 1), map, freeHeading(), {}, {});
    EXPECT_TRUE(r.newRounds().empty());
}

TEST(RemoteRoundListing, BeamHoverMineTurretAndFlagRoundsAreNeverListed) {
    GameMap const map = verticalSideCavern();
    RemoteProjectileReconstructor r(k_local_id);
    NetGameEvent const slug = makeFireEvent(k_list_fire_tick, k_remote_id, k_list_id,
                                            weapon::ProjectileType::k_rail_slug);
    NetGameEvent mine = listDisc(k_list_id + 1);
    mine.weapon = weapon::WeaponType::k_mine_explosive;
    NetGameEvent const turret = listDisc(k_turret_bit | (k_list_id + 2));
    NetGameEvent const flag = listDisc(k_flag_bit | (k_list_id + 3));
    r.ingest({slug, mine, turret, flag}, freeHeading());
    bool any_tracked = false;
    for (int i = 0; i < 20; ++i) {
        r.step(ticksAfter(k_list_fire_tick, i), map, freeHeading(), {}, {});
        any_tracked = any_tracked || !r.projectiles().empty();
        EXPECT_TRUE(r.newRounds().empty()) << i;
    }
    EXPECT_TRUE(any_tracked) << "test setup";
    EXPECT_NE(findRound(r, k_turret_bit | (k_list_id + 2)), nullptr) << "test setup";
}

TEST(RemoteRoundListing, ResetEmptiesTheListAndIngestLeavesItUnchanged) {
    GameMap const map = verticalSideCavern();
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({listDisc()}, freeHeading());
    r.step(k_list_fire_tick, map, freeHeading(), {}, {});
    ASSERT_EQ(r.newRounds().size(), 1U);
    r.ingest({listDisc(k_list_id + 1)}, freeHeading());
    ASSERT_EQ(r.newRounds().size(), 1U) << "ingest does not change it";
    EXPECT_EQ(r.newRounds()[0].spawn.id, k_list_id);
    r.notePredictedContact(k_list_id, ticksAfter(k_list_fire_tick, 5),
                           Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm});
    ASSERT_EQ(r.newRounds().size(), 1U) << "a note does not change it";
    r.reset();
    EXPECT_TRUE(r.newRounds().empty());
    r.step(ticksAfter(k_list_fire_tick, 1), map, freeHeading(), {}, {});
    EXPECT_TRUE(r.newRounds().empty()) << "nothing tracked after reset";
}

TEST(RemoteRoundListing, RelistMakesTheNextStepListTheTrackedRoundsAgainOnce) {
    GameMap const map = verticalSideCavern();
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({listDisc(k_list_id), listDisc(k_list_id + 1)}, freeHeading());
    r.step(k_list_fire_tick, map, freeHeading(), {}, {});
    ASSERT_EQ(r.newRounds().size(), 2U);
    r.relist();
    EXPECT_EQ(r.newRounds().size(), 2U) << "relist keeps the content until the next step";
    r.step(ticksAfter(k_list_fire_tick, 1), map, freeHeading(), {}, {});
    ASSERT_EQ(r.newRounds().size(), 2U) << "listed again";
    for (std::size_t i = 0; i < 2; ++i) expectSameRound(r.newRounds()[i], r.projectiles()[i]);
    r.step(ticksAfter(k_list_fire_tick, 2), map, freeHeading(), {}, {});
    EXPECT_TRUE(r.newRounds().empty());
    r.relist();
    EXPECT_TRUE(r.newRounds().empty());
    r.step(ticksAfter(k_list_fire_tick, 3), map, freeHeading(), {}, {});
    EXPECT_EQ(r.newRounds().size(), 2U);
}

// ---- rounds judged by the prediction: notePredictedContact --------------------------------------

// HiddenRun's slow disc and victim in the cavern.
struct JudgedRun {
    HiddenRun run;
    std::optional<ReferenceContact> ref;
    RemoteProjectileReconstructor r{k_local_id};

    JudgedRun() {
        run.fire.projectile_id = k_list_id;
        ref = referenceContact(run.fire, run.map, run.agents, 100);
        r.ingest({run.fire}, freeHeading());
    }
    StepView stepTo(TickPoint t) {
        r.step(t, run.map, freeHeading(), {}, run.agents);
        StepView v;
        v.tick = t;
        if (ProjectileState const* p = findRound(r, k_list_id)) v.round = *p;
        v.detonated = hasDetonation(r.detonations(), k_list_id);
        v.bounced = hasBounce(r.bounces(), k_list_id);
        return v;
    }
};

Vec3Point<ExactLength> const k_noted_point{-6'100 * mm, 123 * mm, 456 * mm};

TEST(RemoteRoundJudge, AListedDiscCrossingAnAgentWithoutANoteFliesOn) {
    JudgedRun j;
    ASSERT_TRUE(j.ref.has_value()) << "test setup: its path crosses the victim";
    StepView const first = j.stepTo(k_list_fire_tick);
    ASSERT_TRUE(listsId(j.r, k_list_id));
    for (TickPoint t = ticksAfter(k_list_fire_tick, 1); t <= ticksAfter(j.ref->tick, 5);
         t = ticksAfter(t, 1)) {
        StepView const v = j.stepTo(t);
        ASSERT_TRUE(v.round.has_value()) << "not hidden at " << toNanos(t);
        EXPECT_FALSE(v.round->live.should_despawn);
    }
    EXPECT_GT(findRound(j.r, k_list_id)->live.position.x, j.ref->contact.point.x)
        << "flown on past its contact";
    (void)first;
}

TEST(RemoteRoundJudge, ANotedContactOutputsTheRoundOnceAtThePointThenOmitsIt) {
    JudgedRun j;
    ASSERT_TRUE(j.ref.has_value());
    j.r.setRoundTrip(k_default_round_trip);
    TickPoint const noted = ticksAfter(k_list_fire_tick, 3);
    (void)j.stepTo(k_list_fire_tick);
    ASSERT_TRUE(listsId(j.r, k_list_id));
    j.r.notePredictedContact(k_list_id, noted, k_noted_point);
    int outputs_at_point = 0;
    for (int i = 1; i <= 15; ++i) {
        StepView const v = j.stepTo(ticksAfter(k_list_fire_tick, i));
        EXPECT_FALSE(v.detonated) << i;
        EXPECT_FALSE(v.bounced) << i;
        if (v.tick < noted) {
            ASSERT_TRUE(v.round.has_value()) << i;
            EXPECT_FALSE(v.round->live.should_despawn) << i;
        } else if (v.tick == noted) {
            ASSERT_TRUE(v.round.has_value()) << "output once at the noted point";
            ++outputs_at_point;
            EXPECT_TRUE(v.round->live.should_despawn);
            EXPECT_QUANTITY_EQ(v.round->live.position.x, k_noted_point.x);
            EXPECT_QUANTITY_EQ(v.round->live.position.y, k_noted_point.y);
            EXPECT_QUANTITY_EQ(v.round->live.position.z, k_noted_point.z);
        } else {
            EXPECT_FALSE(v.round.has_value()) << "omitted after the noted contact, " << i;
        }
    }
    EXPECT_EQ(outputs_at_point, 1);
}

TEST(RemoteRoundJudge, ANotedContactReachedInOneCatchUpIsOutputAtThePoint) {
    JudgedRun j;
    (void)j.stepTo(k_list_fire_tick);
    TickPoint const noted = ticksAfter(k_list_fire_tick, 3);
    j.r.notePredictedContact(k_list_id, noted, k_noted_point);
    StepView const v = j.stepTo(ticksAfter(k_list_fire_tick, 6));
    ASSERT_TRUE(v.round.has_value());
    EXPECT_TRUE(v.round->live.should_despawn);
    EXPECT_QUANTITY_EQ(v.round->live.position.x, k_noted_point.x);
    EXPECT_FALSE(j.stepTo(ticksAfter(k_list_fire_tick, 7)).round.has_value());
}

TEST(RemoteRoundJudge, AnExplosionAfterTheNotedContactEndsItForGood) {
    JudgedRun j;
    j.r.setRoundTrip(0 * ns);
    TickPoint const noted = ticksAfter(k_list_fire_tick, 3);
    (void)j.stepTo(k_list_fire_tick);
    j.r.notePredictedContact(k_list_id, noted, k_noted_point);
    for (TickPoint t = ticksAfter(k_list_fire_tick, 1); t <= noted; t = ticksAfter(t, 1)) {
        (void)j.stepTo(t);
    }
    j.r.ingest({makeExplosionEvent(noted, k_list_id)}, freeHeading());
    for (int i = 1; i <= 60; ++i) {
        StepView const v = j.stepTo(ticksAfter(noted, i));
        EXPECT_FALSE(v.round.has_value()) << i;
        EXPECT_FALSE(v.detonated) << i;
    }
    EXPECT_TRUE(j.r.unseenEnded().empty()) << "it was output at its noted contact";
}

TEST(RemoteRoundJudge, WithoutAnEndEventItIsShownAgainAndThenHiddenByItsOwnTest) {
    // The noted contact is early on the path; the victim stands further along it.
    JudgedRun j;
    j.run.agents = {standing(-1'000.0)};
    j.ref = referenceContact(j.run.fire, j.run.map, j.run.agents, 200);
    ASSERT_TRUE(j.ref.has_value()) << "test setup: the path crosses the victim";
    NanosecondI64 const rtt = 0 * ns;
    j.r.setRoundTrip(rtt);
    TickPoint const noted = ticksAfter(k_list_fire_tick, 3);
    TickPoint const back_at = tickFromNanos(toNanos(noted) + toNanos(rtt + k_hidden_round_grace));
    ASSERT_LT(back_at, j.ref->tick) << "test setup: shown again before it reaches the victim";
    (void)j.stepTo(k_list_fire_tick);
    j.r.notePredictedContact(k_list_id, noted, k_noted_point);
    std::optional<TickPoint> shown;
    int outputs_at_contact = 0;
    for (TickPoint t = ticksAfter(k_list_fire_tick, 1); t <= ticksAfter(j.ref->tick, 10);
         t = ticksAfter(t, 1)) {
        StepView const v = j.stepTo(t);
        if (t > noted && t < back_at) {
            EXPECT_FALSE(v.round.has_value()) << "hidden until the timeout";
        }
        if (t >= back_at && !shown) {
            ASSERT_TRUE(v.round.has_value()) << "shown again by the timeout";
            shown = t;
        }
        if (t == j.ref->tick) {
            ASSERT_TRUE(v.round.has_value()) << "output at its own contact";
            ++outputs_at_contact;
            EXPECT_TRUE(v.round->live.should_despawn);
            EXPECT_QUANTITY_EQ(v.round->live.position.x, j.ref->contact.point.x);
        } else if (t > j.ref->tick) {
            EXPECT_FALSE(v.round.has_value()) << "hidden by its own test";
        }
    }
    EXPECT_EQ(outputs_at_contact, 1);
}

TEST(RemoteRoundJudge, ANotedContactOnTheTickItHitsTheFloorReportsNoDetonation) {
    GameMap const map = makeFlatMap();
    NetGameEvent fire = listDisc();
    fire.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -20'000 * mm / s};
    // Where it hits the floor without a note.
    std::optional<TickPoint> floor_tick;
    {
        RemoteProjectileReconstructor plain(k_local_id);
        plain.ingest({fire}, freeHeading());
        for (int i = 0; i < 40 && !floor_tick; ++i) {
            plain.step(ticksAfter(k_list_fire_tick, i), map, freeHeading(), {}, {});
            if (hasDetonation(plain.detonations(), k_list_id)) {
                floor_tick = ticksAfter(k_list_fire_tick, i);
            }
        }
    }
    ASSERT_TRUE(floor_tick.has_value()) << "test setup: it detonates on the floor";
    ASSERT_GT(*floor_tick, k_list_fire_tick);
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    r.step(k_list_fire_tick, map, freeHeading(), {}, {});
    ASSERT_TRUE(listsId(r, k_list_id));
    r.notePredictedContact(k_list_id, *floor_tick, k_noted_point);
    for (TickPoint t = ticksAfter(k_list_fire_tick, 1); t <= ticksAfter(*floor_tick, 3);
         t = ticksAfter(t, 1)) {
        r.step(t, map, freeHeading(), {}, {});
        EXPECT_FALSE(hasDetonation(r.detonations(), k_list_id)) << toNanos(t);
        ProjectileState const* p = findRound(r, k_list_id);
        if (t == *floor_tick) {
            ASSERT_NE(p, nullptr) << "output at the noted point on the floor tick, "
                                  << ticksBetween(k_list_fire_tick, t) << " ticks after the fire";
            EXPECT_TRUE(p->live.should_despawn);
            EXPECT_QUANTITY_EQ(p->live.position.x, k_noted_point.x);
        } else if (t > *floor_tick) {
            EXPECT_EQ(p, nullptr);
        } else {
            ASSERT_NE(p, nullptr) << "flying before the floor, "
                                  << ticksBetween(k_list_fire_tick, t);
            EXPECT_FALSE(p->live.should_despawn);
        }
    }
}

// A note that is ignored leaves the listed round flying, not hidden, through `until`.
void expectFliesThrough(JudgedRun& j, TickPoint from, TickPoint until) {
    for (TickPoint t = from; t <= until; t = ticksAfter(t, 1)) {
        StepView const v = j.stepTo(t);
        ASSERT_TRUE(v.round.has_value()) << toNanos(t);
        EXPECT_FALSE(v.round->live.should_despawn) << toNanos(t);
    }
}

TEST(RemoteRoundJudge, ANoteForAnUnknownIdChangesNothing) {
    JudgedRun j;
    (void)j.stepTo(k_list_fire_tick);
    j.r.notePredictedContact(k_list_id + 77, ticksAfter(k_list_fire_tick, 3), k_noted_point);
    expectFliesThrough(j, ticksAfter(k_list_fire_tick, 1), ticksAfter(k_list_fire_tick, 8));
}

TEST(RemoteRoundJudge, ANoteForARoundNotYetListedIsIgnored) {
    JudgedRun j;
    j.r.notePredictedContact(k_list_id, ticksAfter(k_list_fire_tick, 3), k_noted_point);
    expectFliesThrough(j, k_list_fire_tick, ticksAfter(k_list_fire_tick, 8));
}

TEST(RemoteRoundJudge, ANoteForATickTheRoundWasAlreadySteppedToIsIgnored) {
    JudgedRun j;
    (void)j.stepTo(k_list_fire_tick);
    (void)j.stepTo(ticksAfter(k_list_fire_tick, 4));
    j.r.notePredictedContact(k_list_id, ticksAfter(k_list_fire_tick, 4), k_noted_point);
    j.r.notePredictedContact(k_list_id, ticksAfter(k_list_fire_tick, 2), k_noted_point);
    expectFliesThrough(j, ticksAfter(k_list_fire_tick, 5), ticksAfter(k_list_fire_tick, 10));
}

TEST(RemoteRoundJudge, ANoteForAHiddenRoundIsIgnored) {
    JudgedRun j;
    j.r.setRoundTrip(0 * ns);
    TickPoint const noted = ticksAfter(k_list_fire_tick, 3);
    (void)j.stepTo(k_list_fire_tick);
    j.r.notePredictedContact(k_list_id, noted, k_noted_point);
    for (TickPoint t = ticksAfter(k_list_fire_tick, 1); t <= noted; t = ticksAfter(t, 1)) {
        (void)j.stepTo(t);
    }
    TickPoint const back_at = tickFromNanos(toNanos(noted) + toNanos(k_hidden_round_grace));
    TickPoint const second = ticksAfter(back_at, 2);
    j.r.notePredictedContact(k_list_id, second, k_noted_point);
    for (TickPoint t = ticksAfter(noted, 1); t < back_at; t = ticksAfter(t, 1)) {
        EXPECT_FALSE(j.stepTo(t).round.has_value()) << "hidden, " << toNanos(t);
    }
    expectFliesThrough(j, back_at, ticksAfter(second, 2));
}

TEST(RemoteRoundJudge, RelistDropsAPendingNote) {
    JudgedRun j;
    (void)j.stepTo(k_list_fire_tick);
    j.r.notePredictedContact(k_list_id, ticksAfter(k_list_fire_tick, 3), k_noted_point);
    j.r.relist();
    expectFliesThrough(j, ticksAfter(k_list_fire_tick, 1), ticksAfter(k_list_fire_tick, 8));
}

TEST(RemoteRoundJudge, ALaterNoteReplacesTheEarlierOne) {
    JudgedRun j;
    (void)j.stepTo(k_list_fire_tick);
    j.r.notePredictedContact(k_list_id, ticksAfter(k_list_fire_tick, 3), k_noted_point);
    j.r.notePredictedContact(k_list_id, ticksAfter(k_list_fire_tick, 5), k_noted_point);
    expectFliesThrough(j, ticksAfter(k_list_fire_tick, 1), ticksAfter(k_list_fire_tick, 4));
    StepView const v = j.stepTo(ticksAfter(k_list_fire_tick, 5));
    ASSERT_TRUE(v.round.has_value());
    EXPECT_TRUE(v.round->live.should_despawn);
}

// A sticky round's noted contact where the reference rule says it attaches.
TEST(RemoteRoundJudge, ANotedAttachingContactHoldsTheRoundUntilItsAttach) {
    StickyRun run;
    run.fire.projectile_id = k_list_id;
    std::optional<ReferenceContact> const ref =
        referenceContact(run.fire, run.map, run.agents, 100);
    ASSERT_TRUE(ref.has_value());
    ASSERT_TRUE(ref->contact.attaches) << "test setup: a sticky hit";
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({run.fire}, freeHeading());
    r.step(k_hide_fire_tick, run.map, freeHeading(), {}, run.agents);
    ASSERT_TRUE(listsId(r, k_list_id));
    r.notePredictedContact(k_list_id, ref->tick, ref->contact.point);
    int outputs = 0;
    TickPoint t = ticksAfter(k_hide_fire_tick, 1);
    for (; t <= ref->tick; t = ticksAfter(t, 1)) {
        r.step(t, run.map, freeHeading(), {}, run.agents);
        if (t == ref->tick) {
            ProjectileState const* p = findRound(r, k_list_id);
            ASSERT_NE(p, nullptr) << "output once at the noted point";
            ++outputs;
            EXPECT_TRUE(p->live.should_despawn);
            EXPECT_QUANTITY_EQ(p->live.position.x, ref->contact.point.x);
        }
    }
    constexpr int k_attach_delay = 10;
    for (int i = 1; i < k_attach_delay; ++i) {
        r.step(ticksAfter(ref->tick, i), run.map, freeHeading(), {}, run.agents);
        EXPECT_EQ(findRound(r, k_list_id), nullptr) << "absent until its k_attach, " << i;
    }
    Vec3<ExactLength> const offset{-300 * mm, 0 * mm, victimCentreMm() * mm};
    r.ingest({attachTo(ref->tick, k_list_id, k_victim, offset)}, freeHeading());
    for (int i = k_attach_delay; i < k_attach_delay + 5; ++i) {
        r.step(ticksAfter(ref->tick, i), run.map, freeHeading(), {}, run.agents);
        ProjectileState const* p = findRound(r, k_list_id);
        ASSERT_NE(p, nullptr) << "riding the agent after its k_attach, " << i;
        EXPECT_FALSE(p->live.should_despawn);
        EXPECT_EQ(p->live.motion, ProjectileMotion::k_attached);
        EXPECT_EQ(p->live.attached_agent, k_victim);
    }
    EXPECT_EQ(outputs, 1);
}

TEST(RemoteRoundJudge, ANotedAttachingContactWithoutAnAttachIsShownAgainAfterTheTimeout) {
    StickyRun run;
    run.fire.projectile_id = k_list_id;
    std::optional<ReferenceContact> const ref =
        referenceContact(run.fire, run.map, run.agents, 100);
    ASSERT_TRUE(ref.has_value());
    ASSERT_TRUE(ref->contact.attaches);
    RemoteProjectileReconstructor r(k_local_id);
    r.setRoundTrip(0 * ns);
    r.ingest({run.fire}, freeHeading());
    r.step(k_hide_fire_tick, run.map, freeHeading(), {}, run.agents);
    r.notePredictedContact(k_list_id, ref->tick, ref->contact.point);
    for (TickPoint t = ticksAfter(k_hide_fire_tick, 1); t <= ref->tick; t = ticksAfter(t, 1)) {
        r.step(t, run.map, freeHeading(), {}, run.agents);
    }
    std::optional<TickPoint> back;
    for (int i = 1; i <= 60 && !back; ++i) {
        TickPoint const t = ticksAfter(ref->tick, i);
        r.step(t, run.map, freeHeading(), {}, run.agents);
        if (findRound(r, k_list_id) != nullptr) back = t;
    }
    ASSERT_TRUE(back.has_value()) << "shown again by the timeout";
    EXPECT_GE(toNanos(*back - ref->tick), toNanos(k_hidden_round_grace));
    EXPECT_LT(toNanos(*back - ref->tick), toNanos(k_hidden_round_grace) + k_physics_tick_ns);
}

// ---- listing at the client's tick, untouched notes, contacts that end the round ---------------

TEST(RemoteRoundListing, ARoundSteppedPastNowIsListedOnlyWhenAStepReachesItsTick) {
    // A client rebuilt at an earlier tick: relist(), then steps below the round's stepped tick.
    GameMap const map = verticalSideCavern();
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({listDisc()}, freeHeading());
    TickPoint const t = ticksAfter(k_list_fire_tick, 10);
    r.step(t, map, freeHeading(), {}, {});
    ASSERT_TRUE(listsId(r, k_list_id));
    ProjectileState const truth = *findRound(r, k_list_id);
    r.relist();
    for (int i = 5; i < 10; ++i) {
        r.step(ticksAfter(k_list_fire_tick, i), map, freeHeading(), {}, {});
        EXPECT_FALSE(listsId(r, k_list_id)) << "waits below its stepped tick, " << i;
    }
    r.step(t, map, freeHeading(), {}, {});
    ASSERT_EQ(r.newRounds().size(), 1U) << "listed by the step reaching its tick";
    expectSameRound(r.newRounds()[0], truth);
    r.step(ticksAfter(t, 1), map, freeHeading(), {}, {});
    EXPECT_FALSE(listsId(r, k_list_id));
}

TEST(RemoteRoundJudge, AnUntouchedNoteHidesAFlyingRoundAndItsDetonationIsNotLed) {
    JudgedRun j;
    j.run.fire.weapon = weapon::WeaponType::k_grenade_launcher_m;
    j.r.reset();
    j.r.ingest({j.run.fire}, freeHeading());
    j.run.agents = {};
    TickPoint const noted = ticksAfter(k_list_fire_tick, 3);
    (void)j.stepTo(k_list_fire_tick);
    ASSERT_TRUE(listsId(j.r, k_list_id));
    j.r.notePredictedContact(k_list_id, noted, k_noted_point, true);
    int outputs = 0;
    for (int i = 1; i <= 15; ++i) {
        StepView const v = j.stepTo(ticksAfter(k_list_fire_tick, i));
        EXPECT_FALSE(hasDetonation(j.r.leadableDetonations(), k_list_id)) << i;
        if (v.tick == noted) {
            ASSERT_TRUE(v.round.has_value());
            ++outputs;
            EXPECT_TRUE(v.round->live.should_despawn);
            EXPECT_QUANTITY_EQ(v.round->live.position.x, k_noted_point.x);
            EXPECT_QUANTITY_EQ(v.round->live.position.z, k_noted_point.z);
            EXPECT_FALSE(v.detonated);
        } else if (v.tick > noted) {
            EXPECT_FALSE(v.round.has_value()) << i;
        }
    }
    EXPECT_EQ(outputs, 1);
}

TEST(RemoteRoundJudge, AnUntouchedNoteYieldsToTheRoundsOwnEndOnTheFloor) {
    GameMap const map = makeFlatMap();
    NetGameEvent fire = listDisc();
    fire.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -20'000 * mm / s};
    std::optional<TickPoint> floor_tick;
    Vec3Point<ExactLength> floor_point;
    {
        RemoteProjectileReconstructor plain(k_local_id);
        plain.ingest({fire}, freeHeading());
        for (int i = 0; i < 40 && !floor_tick; ++i) {
            plain.step(ticksAfter(k_list_fire_tick, i), map, freeHeading(), {}, {});
            for (ExplosionEvent const& e : plain.detonations()) {
                if (e.projectile_id != k_list_id) continue;
                floor_tick = e.tick;
                floor_point = e.position;
            }
        }
    }
    ASSERT_TRUE(floor_tick.has_value()) << "test setup: it detonates on the floor";
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    r.step(k_list_fire_tick, map, freeHeading(), {}, {});
    ASSERT_TRUE(listsId(r, k_list_id));
    r.notePredictedContact(k_list_id, *floor_tick, k_noted_point, true);
    bool detonated = false;
    for (TickPoint t = ticksAfter(k_list_fire_tick, 1); t <= ticksAfter(*floor_tick, 3);
         t = ticksAfter(t, 1)) {
        r.step(t, map, freeHeading(), {}, {});
        if (t != *floor_tick) {
            EXPECT_FALSE(hasDetonation(r.detonations(), k_list_id)) << toNanos(t);
            continue;
        }
        detonated = true;
        EXPECT_TRUE(hasDetonation(r.detonations(), k_list_id)) << "its own end is reported";
        EXPECT_TRUE(hasDetonation(r.leadableDetonations(), k_list_id)) << "and leadable";
        for (ExplosionEvent const& e : r.detonations()) {
            if (e.projectile_id != k_list_id) continue;
            EXPECT_QUANTITY_EQ(e.position.z, floor_point.z) << "at its truth";
            EXPECT_QUANTITY_EQ(e.position.x, floor_point.x);
        }
    }
    EXPECT_TRUE(detonated);
}

// A victim standing just before the cavern's east wall, placed so that a fast disc meets it on the
// tick the same disc hits the wall (a long last step before the wall): {victim x, that tick}.
struct SameTickEnd {
    double victim_x = 0.0;
    TickPoint tick;
    RoundContact contact;
};
std::optional<SameTickEnd> victimWhereContactAndWallCoincide(NetGameEvent const& fire,
                                                             GameMap const& map) {
    std::optional<TickPoint> wall_tick;
    RemoteProjectileReconstructor plain(k_local_id);
    plain.ingest({fire}, freeHeading());
    for (int i = 0; i < 60 && !wall_tick; ++i) {
        plain.step(ticksAfter(fire.tick, i), map, freeHeading(), {}, {});
        if (hasDetonation(plain.detonations(), fire.projectile_id)) {
            wall_tick = ticksAfter(fire.tick, i);
        }
    }
    if (!wall_tick) {
        ADD_FAILURE() << "test setup: the disc detonates at the wall";
        return std::nullopt;
    }
    for (double x = 7'700.0; x > 3'000.0; x -= 25.0) {
        std::vector<PlayerState> const agents = {standing(x)};
        std::optional<ReferenceContact> const ref = referenceContact(fire, map, agents, 60);
        if (ref && ref->tick == *wall_tick) return SameTickEnd{x, ref->tick, ref->contact};
    }
    return std::nullopt;
}

TEST(RemoteRoundHiding, AShownRoundHiddenOnTheTickItHitsTheWallIsOutputOnceAtTheContact) {
    GameMap const map = verticalSideCavern();
    NetGameEvent const fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_disc_launcher_m, -1'100, 150'000);
    std::optional<SameTickEnd> const end = victimWhereContactAndWallCoincide(fire, map);
    ASSERT_TRUE(end.has_value()) << "test setup: a victim meeting the disc on its wall tick";
    std::vector<PlayerState> const agents = {standing(end->victim_x)};
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    int outputs = 0;
    for (int i = 0; i <= 40; ++i) {
        StepView const v = stepAndLook(r, ticksAfter(k_hide_fire_tick, i), map, agents);
        EXPECT_FALSE(v.detonated) << i;
        EXPECT_TRUE(r.unseenEnded().empty()) << i;
        if (v.tick < end->tick) {
            ASSERT_TRUE(v.round.has_value()) << "shown in flight, " << i;
        } else if (v.tick == end->tick) {
            ASSERT_TRUE(v.round.has_value()) << "output once at its contact";
            ++outputs;
            EXPECT_TRUE(v.round->live.should_despawn);
            EXPECT_QUANTITY_EQ(v.round->live.position.x, end->contact.point.x);
            EXPECT_QUANTITY_EQ(v.round->live.position.z, end->contact.point.z);
        } else {
            EXPECT_FALSE(v.round.has_value()) << i;
        }
    }
    EXPECT_EQ(outputs, 1);
}

TEST(RemoteRoundWarp, AWarpedRoundHiddenOnTheTickItHitsTheWallIsDrawnOnceAtTheContact) {
    GameMap const map = verticalSideCavern();
    NetGameEvent const fire =
        shotAlongX(k_hide_fire_tick, weapon::WeaponType::k_disc_launcher_m, -1'100, 150'000);
    std::optional<SameTickEnd> const end = victimWhereContactAndWallCoincide(fire, map);
    ASSERT_TRUE(end.has_value()) << "test setup";
    std::vector<PlayerState> const agents = {standing(end->victim_x)};
    RemoteProjectileReconstructor r(k_local_id);
    r.ingest({fire}, freeHeading());
    bool warped = false;
    int drawn_ends = 0;
    std::optional<int> drawn_end_at;
    for (int i = 3; i <= 80; ++i) {
        r.relist();
        r.step(ticksAfter(k_hide_fire_tick, i), map, freeHeading(), {}, agents);
        warped = warped || clockOf(r, k_hid_id).has_value();
        EXPECT_FALSE(hasDetonation(r.detonations(), k_hid_id)) << i;
        std::optional<ProjectileState> const drawn = findIn(r.presentedProjectiles(), k_hid_id);
        if (drawn_end_at) {
            EXPECT_FALSE(drawn.has_value()) << "drawing ended, " << i;
        } else if (drawn && drawn->live.should_despawn) {
            ++drawn_ends;
            drawn_end_at = i;
            EXPECT_QUANTITY_EQ(drawn->live.position.x, end->contact.point.x);
            EXPECT_QUANTITY_EQ(drawn->live.position.z, end->contact.point.z);
        }
    }
    EXPECT_TRUE(warped) << "test setup: drawn late";
    EXPECT_EQ(drawn_ends, 1);
}

}  // namespace
}  // namespace unbound
