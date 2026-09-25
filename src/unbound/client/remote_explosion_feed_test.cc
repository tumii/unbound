#include "src/unbound/client/remote_explosion_feed.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/net/reliable_events.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "unbound/common/weapon/projectile_type.hpp"

namespace unbound {
namespace {

NetGameEvent makeExplosionEvent(TickPoint tick, std::uint64_t projectile_id,
                                weapon::ProjectileType kind = weapon::ProjectileType::k_grenade,
                                weapon::PayloadType payload = weapon::PayloadType::k_explosive) {
    NetGameEvent e;
    e.kind = NetEventKind::k_explosion;
    e.tick = tick;
    e.owner = 1;
    e.projectile_id = projectile_id;
    e.weapon = referenceWeapon(kind);
    e.position = Vec3Point<ExactLength>{1'000 * mm, 2'000 * mm, 3'000 * mm};
    e.payload = payload;
    return e;
}

NetGameEvent makeFireEvent(TickPoint tick, std::uint64_t projectile_id) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tick;
    e.owner = 1;
    e.projectile_id = projectile_id;
    e.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    return e;
}

// One k_explosion event becomes exactly one Explosion, carrying the event's
// position/tick/kind and the radius yieldPropertiesForWeapon derives.
TEST(RemoteExplosionFeed, OneEventProducesOneExplosion) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent const event = makeExplosionEvent(tick, 1, weapon::ProjectileType::k_grenade);

    RemoteExplosionFeed feed;
    feed.ingest({event});

    ASSERT_EQ(feed.explosions().size(), 1u);
    Explosion const& explosion = feed.explosions()[0];
    EXPECT_EQ(toMillimeters(explosion.position.x), toMillimeters(event.position.x));
    EXPECT_EQ(toMillimeters(explosion.position.y), toMillimeters(event.position.y));
    EXPECT_EQ(toMillimeters(explosion.position.z), toMillimeters(event.position.z));
    EXPECT_EQ(explosion.source_projectile_kind, weapon::ProjectileType::k_grenade);
    EXPECT_EQ(toNanos(explosion.spawn_timestamp), toNanos(tick));
    EXPECT_EQ(explosion.radius_mm,
              yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_grenade))
                  .explosion_radius_mm);
    EXPECT_EQ(explosion.payload, weapon::PayloadType::k_explosive);
}

// The tracked Explosion's payload is exactly the event's own payload.
TEST(RemoteExplosionFeed, ExplosionPayloadEqualsTheEventsPayload) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent const event = makeExplosionEvent(tick, 1, weapon::ProjectileType::k_grenade,
                                                  weapon::PayloadType::k_impulse);

    RemoteExplosionFeed feed;
    feed.ingest({event});

    ASSERT_EQ(feed.explosions().size(), 1u);
    EXPECT_EQ(feed.explosions()[0].payload, weapon::PayloadType::k_impulse);
}

// A duplicate delivery of the same projectile_id (retransmit) is a no-op.
TEST(RemoteExplosionFeed, DuplicateProjectileIdIsNoOp) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent const event = makeExplosionEvent(tick, 7);

    RemoteExplosionFeed feed;
    feed.ingest({event});
    feed.ingest({event});
    feed.ingest({event});

    EXPECT_EQ(feed.explosions().size(), 1u);
}

// Non-explosion events (k_fire, k_despawn) are ignored entirely.
TEST(RemoteExplosionFeed, NonExplosionEventsIgnored) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);

    RemoteExplosionFeed feed;
    feed.ingest({makeFireEvent(tick, 1)});

    EXPECT_TRUE(feed.explosions().empty());
}

// prune() drops an explosion once now_tick moves past the retention window,
// and keeps one still inside it.
TEST(RemoteExplosionFeed, PruneDropsOutsideRetentionKeepsInside) {
    TickPoint const spawn_tick = tickFromNanos(0);

    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(spawn_tick, 1)});
    ASSERT_EQ(feed.explosions().size(), 1u);

    // Still within any reasonable retention window (a few ticks later).
    feed.prune(tickFromNanos(toNanos(spawn_tick) + 5 * k_physics_tick_ns));
    EXPECT_EQ(feed.explosions().size(), 1u);

    // Far enough past spawn that any sane retention window has elapsed.
    constexpr std::int64_t k_well_past_retention_ns = 60LL * 1'000'000'000LL;  // 60s
    feed.prune(tickFromNanos(toNanos(spawn_tick) + k_well_past_retention_ns));
    EXPECT_TRUE(feed.explosions().empty());
}

// reset() drops everything tracked.
TEST(RemoteExplosionFeed, ResetClearsAll) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);

    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(tick, 1)});
    ASSERT_EQ(feed.explosions().size(), 1u);

    feed.reset();
    EXPECT_TRUE(feed.explosions().empty());
}

}  // namespace
}  // namespace unbound
