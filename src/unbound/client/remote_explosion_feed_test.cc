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
#include "unbound/state/explosion.hpp"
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

Explosion ledAt(Vec3Point<ExactLength> position, TickPoint tick,
                weapon::WeaponType w = weapon::k_default_arm_throw) {
    return Explosion{.position = position, .source_weapon = w, .spawn_timestamp = tick};
}

void expectSameExplosion(Explosion const& a, Explosion const& b) {
    EXPECT_EQ(toMillimeters(a.position.x), toMillimeters(b.position.x));
    EXPECT_EQ(toMillimeters(a.position.y), toMillimeters(b.position.y));
    EXPECT_EQ(toMillimeters(a.position.z), toMillimeters(b.position.z));
    EXPECT_EQ(a.source_weapon, b.source_weapon);
    EXPECT_EQ(toNanos(a.spawn_timestamp), toNanos(b.spawn_timestamp));
}

// An event 10 ticks after `led`'s stamp for the same id, `dx_mm` along x from the led position.
NetGameEvent serverEventFor(std::uint64_t id, Explosion const& led, double dx_mm) {
    NetGameEvent e = makeExplosionEvent(
        tickFromNanos(toNanos(led.spawn_timestamp) + 10 * k_physics_tick_ns), id);
    e.position = led.position;
    e.position.x = led.position.x + static_cast<std::int64_t>(dx_mm) * mm;
    return e;
}

TickPoint const k_led_tick = tickFromNanos(20 * k_physics_tick_ns);
Vec3Point<ExactLength> const k_led_pos{5'000 * mm, -3'000 * mm, 100 * mm};

TEST(RemoteExplosionFeedLead, AFreshLeadAddsTheGivenExplosion) {
    RemoteExplosionFeed feed;
    Explosion const led = ledAt(k_led_pos, k_led_tick);
    feed.lead(9, led);
    ASSERT_EQ(feed.explosions().size(), 1u);
    expectSameExplosion(feed.explosions()[0], led);
}

TEST(RemoteExplosionFeedLead, ASecondLeadOfTheSameIdChangesNothing) {
    RemoteExplosionFeed feed;
    Explosion const led = ledAt(k_led_pos, k_led_tick);
    feed.lead(9, led);
    feed.lead(9, ledAt(Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}, tickFromNanos(0)));
    ASSERT_EQ(feed.explosions().size(), 1u);
    expectSameExplosion(feed.explosions()[0], led);
}

TEST(RemoteExplosionFeedLead, ALeadAfterIngestingTheIdChangesNothing) {
    RemoteExplosionFeed feed;
    NetGameEvent const e = makeExplosionEvent(k_led_tick, 9);
    feed.ingest({e});
    feed.lead(9, ledAt(k_led_pos, k_led_tick));
    ASSERT_EQ(feed.explosions().size(), 1u);
    EXPECT_EQ(toMillimeters(feed.explosions()[0].position.x), toMillimeters(e.position.x));
}

TEST(RemoteExplosionFeedLead, ALeadWhoseWeaponHasNoExplosionIsIgnored) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (hasExtension<weapon::Explosion>(d.type)) continue;
        RemoteExplosionFeed feed;
        feed.lead(9, ledAt(k_led_pos, k_led_tick, d.type));
        EXPECT_TRUE(feed.explosions().empty()) << d.name;
    }
}

TEST(RemoteExplosionFeedLead, AServerEventWithinTheMatchDistanceAddsNothing) {
    for (double const dx : {0.0, k_led_explosion_match_mm / 2.0, k_led_explosion_match_mm}) {
        RemoteExplosionFeed feed;
        Explosion const led = ledAt(k_led_pos, k_led_tick);
        feed.lead(9, led);
        NetGameEvent const e = serverEventFor(9, led, dx);
        feed.ingest({e});
        ASSERT_EQ(feed.explosions().size(), 1u) << dx;
        expectSameExplosion(feed.explosions()[0], led);
        feed.ingest({e});  // a third delivery
        EXPECT_EQ(feed.explosions().size(), 1u) << dx;
    }
}

TEST(RemoteExplosionFeedLead, AServerEventBeyondTheMatchDistanceAddsASecondBlast) {
    RemoteExplosionFeed feed;
    Explosion const led = ledAt(k_led_pos, k_led_tick);
    feed.lead(9, led);
    NetGameEvent const e = serverEventFor(9, led, k_led_explosion_match_mm * 3.0);
    feed.ingest({e});
    ASSERT_EQ(feed.explosions().size(), 2u);
    expectSameExplosion(feed.explosions()[0], led);
    expectSameExplosion(
        feed.explosions()[1],
        Explosion{.position = e.position, .source_weapon = e.weapon, .spawn_timestamp = e.tick});
    feed.ingest({e});
    EXPECT_EQ(feed.explosions().size(), 2u);
}

TEST(RemoteExplosionFeedLead, PruneDropsALedEntryByItsOwnStamp) {
    RemoteExplosionFeed feed;
    feed.lead(9, ledAt(k_led_pos, k_led_tick));
    feed.prune(tickFromNanos(toNanos(k_led_tick) + 5 * k_physics_tick_ns));
    EXPECT_EQ(feed.explosions().size(), 1u);
    constexpr std::int64_t k_well_past_retention_ns = 60LL * 1'000'000'000LL;
    feed.prune(tickFromNanos(toNanos(k_led_tick) + k_well_past_retention_ns));
    EXPECT_TRUE(feed.explosions().empty());
}

TEST(RemoteExplosionFeedLead, ResetClearsLedEntries) {
    RemoteExplosionFeed feed;
    feed.lead(9, ledAt(k_led_pos, k_led_tick));
    feed.reset();
    EXPECT_TRUE(feed.explosions().empty());
    // The id is forgotten too: a new lead of it is fresh again.
    feed.lead(9, ledAt(k_led_pos, k_led_tick));
    EXPECT_EQ(feed.explosions().size(), 1u);
}

}  // namespace
}  // namespace unbound
