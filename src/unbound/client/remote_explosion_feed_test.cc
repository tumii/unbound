/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/remote_explosion_feed.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/game_events.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {
namespace {

NetGameEvent makeExplosionEvent(TickPoint tick, std::uint64_t projectile_id,
                                weapon::WeaponType w = weapon::k_default_arm_throw) {
    NetGameEvent e;
    e.kind = NetEventKind::k_explosion;
    e.tick = tick;
    e.owner = 1;
    e.projectile_id = projectile_id;
    e.weapon = w;
    e.position = Vec3Point<ExactLength>{1'000 * mm, 2'000 * mm, 3'000 * mm};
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
// position/tick/weapon, whose radius the weapon's yield gives.
TEST(RemoteExplosionFeed, OneEventProducesOneExplosion) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent const event = makeExplosionEvent(tick, 1);

    RemoteExplosionFeed feed;
    feed.ingest({event});

    ASSERT_EQ(feed.explosions().size(), 1u);
    Explosion const& explosion = feed.explosions()[0];
    EXPECT_EQ(toMillimeters(explosion.position.x), toMillimeters(event.position.x));
    EXPECT_EQ(toMillimeters(explosion.position.y), toMillimeters(event.position.y));
    EXPECT_EQ(toMillimeters(explosion.position.z), toMillimeters(event.position.z));
    EXPECT_EQ(explosion.source_weapon, event.weapon);
    EXPECT_EQ(toNanos(explosion.spawn_timestamp), toNanos(tick));
    EXPECT_EQ(explosionRadius(explosion),
              yieldPropertiesForWeapon(event.weapon).explosion_radius_mm);
}

// The tracked Explosion's payload is the event's weapon's payload.
TEST(RemoteExplosionFeed, ExplosionPayloadIsTheEventWeaponsPayload) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent const event =
        makeExplosionEvent(tick, 1, weapon::WeaponType::k_grenade_bouncy_impulse);

    RemoteExplosionFeed feed;
    feed.ingest({event});

    ASSERT_EQ(feed.explosions().size(), 1u);
    EXPECT_EQ(explosionPayload(feed.explosions()[0]), weapon::PayloadType::k_impulse);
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

// A k_melee_swing is a non-explosion event too: it adds nothing and leaves the tracked blasts.
TEST(RemoteExplosionFeed, MeleeSwingEventsIgnored) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);
    NetGameEvent swing = makeExplosionEvent(tick, 0, weapon::WeaponType::k_none);
    swing.kind = NetEventKind::k_melee_swing;

    RemoteExplosionFeed feed;
    feed.ingest({swing});
    EXPECT_TRUE(feed.explosions().empty());

    feed.ingest({makeExplosionEvent(tick, 4)});
    swing.projectile_id = 4;
    feed.ingest({swing});
    ASSERT_EQ(feed.explosions().size(), 1u);
    EXPECT_EQ(feed.explosions()[0].source_weapon, weapon::k_default_arm_throw);
}

// A k_explosion event whose weapon has no weapon::Explosion (only a malformed peer sends one) is
// ignored, for every such weapon.
TEST(RemoteExplosionFeed, ExplosionEventWhoseWeaponHasNoExplosionRowIsIgnored) {
    TickPoint const tick = tickFromNanos(10 * k_physics_tick_ns);
    std::uint64_t id = 1;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (hasExtension<weapon::Explosion>(d.type)) continue;
        RemoteExplosionFeed feed;
        feed.ingest({makeExplosionEvent(tick, id++, d.type)});
        EXPECT_TRUE(feed.explosions().empty()) << d.name;
    }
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
