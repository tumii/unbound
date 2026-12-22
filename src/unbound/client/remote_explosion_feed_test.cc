/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/remote_explosion_feed.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/catch_up_clock.hpp"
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
#include "unbound/test_support/quantity_matchers.hpp"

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

TEST(RemoteExplosionFeed, AnIngestedExplosionCarriesItsEventsOwnerAndProjectileId) {
    NetGameEvent first = makeExplosionEvent(tickFromNanos(10 * k_physics_tick_ns), 7);
    first.owner = 3;
    NetGameEvent second = makeExplosionEvent(tickFromNanos(11 * k_physics_tick_ns), 8);
    second.owner = 4;

    RemoteExplosionFeed feed;
    feed.ingest({first, second});

    ASSERT_EQ(feed.explosions().size(), 2u);
    EXPECT_EQ(feed.explosions()[0].owner, first.owner);
    EXPECT_EQ(feed.explosions()[0].projectile_id, first.projectile_id);
    EXPECT_EQ(feed.explosions()[1].owner, second.owner);
    EXPECT_EQ(feed.explosions()[1].projectile_id, second.projectile_id);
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
    return Explosion{.position = position, .source_weapon = w, .spawn_timestamp = tick, .owner = 6};
}

// Every field but projectile_id, which lead() sets from its own argument.
void expectSameExplosion(Explosion const& a, Explosion const& b) {
    EXPECT_EQ(toMillimeters(a.position.x), toMillimeters(b.position.x));
    EXPECT_EQ(toMillimeters(a.position.y), toMillimeters(b.position.y));
    EXPECT_EQ(toMillimeters(a.position.z), toMillimeters(b.position.z));
    EXPECT_EQ(a.source_weapon, b.source_weapon);
    EXPECT_EQ(toNanos(a.spawn_timestamp), toNanos(b.spawn_timestamp));
    EXPECT_EQ(a.owner, b.owner);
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

TEST(RemoteExplosionFeedLead, TheLedExplosionCarriesTheLeadsProjectileIdNotThePredictedOne) {
    RemoteExplosionFeed feed;
    Explosion led = ledAt(k_led_pos, k_led_tick);
    led.projectile_id = 12;
    feed.lead(9, led);
    ASSERT_EQ(feed.explosions().size(), 1u);
    EXPECT_EQ(feed.explosions()[0].projectile_id, 9u);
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
        EXPECT_NE(feed.explosions()[0].owner, e.owner) << "test setup: the owners tell them apart";
        EXPECT_EQ(feed.explosions()[0].projectile_id, 9u);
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
    expectSameExplosion(feed.explosions()[1], Explosion{.position = e.position,
                                                        .source_weapon = e.weapon,
                                                        .spawn_timestamp = e.tick,
                                                        .owner = e.owner});
    EXPECT_EQ(feed.explosions()[1].projectile_id, e.projectile_id);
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

// ---- presented() ----------------------------------------------------------------------------

TickPoint ticksAfter(TickPoint t, int n) {
    return tickFromNanos(toNanos(t) + n * k_physics_tick_ns);
}

NanosecondI64 ageAt(Explosion const& e, TickPoint now) { return now - e.spawn_timestamp; }

TickPoint const k_blast_tick = tickFromNanos(100 * k_physics_tick_ns);
constexpr int k_lag_ticks = 10;

TEST(RemoteExplosionFeedPresented, AnEmptyFeedPresentsNothing) {
    RemoteExplosionFeed feed;
    EXPECT_TRUE(feed.presented(k_blast_tick).empty());
}

TEST(RemoteExplosionFeedPresented, ALateBlastStartsAtAgeZeroAndCatchesUpWithinTheWindow) {
    RemoteExplosionFeed feed;
    NetGameEvent const e = makeExplosionEvent(k_blast_tick, 1);
    feed.ingest({e});
    TickPoint const first = ticksAfter(k_blast_tick, k_lag_ticks);
    NanosecondI64 const lag = first - k_blast_tick;
    ASSERT_GT(toNanos(lag), 0);
    ASSERT_LE(lag, k_catch_up_max_lag);

    std::vector<Explosion> const shown = feed.presented(first);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_QUANTITY_EQ(ageAt(shown[0], first), 0 * ns);
    EXPECT_EQ(toMillimeters(shown[0].position.x), toMillimeters(e.position.x));
    EXPECT_EQ(toMillimeters(shown[0].position.y), toMillimeters(e.position.y));
    EXPECT_EQ(toMillimeters(shown[0].position.z), toMillimeters(e.position.z));
    EXPECT_EQ(shown[0].source_weapon, e.weapon);

    TickPoint const mid = first + catchUpWindow(lag) / 2;
    std::vector<Explosion> const half = feed.presented(mid);
    ASSERT_EQ(half.size(), 1u);
    EXPECT_LT(toNanos(ageAt(half[0], mid)), toNanos(mid - k_blast_tick));
    EXPECT_GE(toNanos(ageAt(half[0], mid)), toNanos(mid - first));

    TickPoint const synced = first + catchUpWindow(lag);
    std::vector<Explosion> const at_w = feed.presented(synced);
    ASSERT_EQ(at_w.size(), 1u);
    EXPECT_EQ(at_w[0].spawn_timestamp, k_blast_tick) << "true age from the window on";
    TickPoint const later = ticksAfter(synced, 7);
    std::vector<Explosion> const after = feed.presented(later);
    ASSERT_EQ(after.size(), 1u);
    EXPECT_EQ(after[0].spawn_timestamp, k_blast_tick);
}

TEST(RemoteExplosionFeedPresented, ALateBlastKeepsItsOwnerAndProjectileId) {
    RemoteExplosionFeed feed;
    NetGameEvent e = makeExplosionEvent(k_blast_tick, 21);
    e.owner = 5;
    feed.ingest({e});
    std::vector<Explosion> const shown = feed.presented(ticksAfter(k_blast_tick, k_lag_ticks));
    ASSERT_EQ(shown.size(), 1u);
    ASSERT_NE(shown[0].spawn_timestamp, k_blast_tick) << "test setup: the copy is restamped";
    EXPECT_EQ(shown[0].owner, e.owner);
    EXPECT_EQ(shown[0].projectile_id, e.projectile_id);
}

TEST(RemoteExplosionFeedPresented, ABlastShownOnItsOwnTickKeepsItsStamp) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    for (int i = 0; i < 5; ++i) {
        std::vector<Explosion> const shown = feed.presented(ticksAfter(k_blast_tick, i));
        ASSERT_EQ(shown.size(), 1u);
        EXPECT_EQ(shown[0].spawn_timestamp, k_blast_tick) << i;
    }
}

TEST(RemoteExplosionFeedPresented, ABlastFirstShownBeyondTheMaxLagKeepsItsStamp) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    TickPoint const first = k_blast_tick + k_catch_up_max_lag + k_catch_up_max_lag / 2;
    std::vector<Explosion> const shown = feed.presented(first);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0].spawn_timestamp, k_blast_tick);
}

TEST(RemoteExplosionFeedPresented, TwoBlastsFirstShownAtDifferentTicksRunOnTheirOwnClocks) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    TickPoint const first_a = ticksAfter(k_blast_tick, k_lag_ticks);
    (void)feed.presented(first_a);

    feed.ingest({makeExplosionEvent(ticksAfter(k_blast_tick, 5), 2)});
    TickPoint const first_b = ticksAfter(first_a, 6);
    std::vector<Explosion> const both = feed.presented(first_b);
    ASSERT_EQ(both.size(), 2u);
    // Order of explosions(): the first ingested first.
    EXPECT_GT(toNanos(ageAt(both[0], first_b)), 0) << "the first is already running";
    EXPECT_QUANTITY_EQ(ageAt(both[1], first_b), 0 * ns) << "the second starts now";

    NanosecondI64 const lag_a = first_a - k_blast_tick;
    NanosecondI64 const lag_b = first_b - ticksAfter(k_blast_tick, 5);
    TickPoint const probe = first_b + k_physics_tick_ns * 2 * ns;
    std::vector<Explosion> const later = feed.presented(probe);
    ASSERT_EQ(later.size(), 2u);
    EXPECT_QUANTITY_EQ(ageAt(later[0], probe), presentedAge(lag_a, probe - first_a));
    EXPECT_QUANTITY_EQ(ageAt(later[1], probe), presentedAge(lag_b, probe - first_b));
}

TEST(RemoteExplosionFeedPresented, ExplosionsAndPruneKeepTheTrueStamps) {
    RemoteExplosionFeed with_presented;
    RemoteExplosionFeed without;
    for (RemoteExplosionFeed* f : {&with_presented, &without}) {
        f->ingest({makeExplosionEvent(k_blast_tick, 1)});
    }
    TickPoint now = ticksAfter(k_blast_tick, k_lag_ticks);
    for (int i = 0; i < 20; ++i, now = ticksAfter(now, 1)) {
        (void)with_presented.presented(now);
        ASSERT_EQ(with_presented.explosions().size(), 1u);
        EXPECT_EQ(with_presented.explosions()[0].spawn_timestamp, k_blast_tick) << i;
    }
    // Pruned at the same ticks as a feed that never presented: the true age decides.
    for (std::int64_t step_ms : {100, 500, 1'000, 1'500, 1'900, 2'000, 2'100, 3'000, 60'000}) {
        TickPoint const t = tickFromNanos(toNanos(k_blast_tick) + step_ms * 1'000'000);
        (void)with_presented.presented(t);
        with_presented.prune(t);
        without.prune(t);
        EXPECT_EQ(with_presented.explosions().size(), without.explosions().size()) << step_ms;
    }
    EXPECT_TRUE(with_presented.explosions().empty()) << "test setup: pruned by the end";
}

TEST(RemoteExplosionFeedPresented, ALeadStampedNowIsShownUnwarped) {
    RemoteExplosionFeed feed;
    TickPoint const now = ticksAfter(k_blast_tick, 3);
    Explosion const led = ledAt(k_led_pos, now);
    feed.lead(9, led);
    std::vector<Explosion> const shown = feed.presented(now);
    ASSERT_EQ(shown.size(), 1u);
    expectSameExplosion(shown[0], led);
    std::vector<Explosion> const next = feed.presented(ticksAfter(now, 4));
    ASSERT_EQ(next.size(), 1u);
    EXPECT_EQ(next[0].spawn_timestamp, now);
}

TEST(RemoteExplosionFeedPresented, AfterResetAReingestedIdStartsAFreshClock) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    (void)feed.presented(ticksAfter(k_blast_tick, k_lag_ticks));
    feed.reset();
    EXPECT_TRUE(feed.presented(ticksAfter(k_blast_tick, k_lag_ticks + 1)).empty());

    TickPoint const again = ticksAfter(k_blast_tick, k_lag_ticks + 2);
    feed.ingest({makeExplosionEvent(ticksAfter(k_blast_tick, k_lag_ticks), 1)});
    TickPoint const first = ticksAfter(again, 8);
    std::vector<Explosion> const shown = feed.presented(first);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_QUANTITY_EQ(ageAt(shown[0], first), 0 * ns);
}

// ---- presented() with round clocks -------------------------------------------------------------

// The clock of a round fired `fired_before` ticks before k_blast_tick and first drawn
// `drawn_after` ticks after it.
RoundClock roundClock(std::uint64_t id, int fired_before, int drawn_after) {
    return RoundClock{id, CatchUpClock{ticksAfter(k_blast_tick, -fired_before),
                                       ticksAfter(k_blast_tick, drawn_after)}};
}

TEST(RemoteExplosionFeedPresentedClocks, ABlastWaitsForItsRoundsDrawnTickThenCatchesUp) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    RoundClock const rc = roundClock(1, 10, 5);
    std::vector<RoundClock> const clocks = {rc};
    TickPoint now = rc.clock.first_shown;
    ASSERT_LT(presentedTick(rc.clock, now), k_blast_tick) << "test setup: drawn behind";
    for (; presentedTick(rc.clock, now) < k_blast_tick; now = ticksAfter(now, 1)) {
        EXPECT_TRUE(feed.presented(now, clocks).empty()) << "waits for its round";
    }
    TickPoint const first = now;
    std::vector<Explosion> const shown = feed.presented(first, clocks);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_QUANTITY_EQ(ageAt(shown[0], first), 0 * ns) << "first drawn at age 0";

    NanosecondI64 const lag = first - k_blast_tick;
    ASSERT_GT(toNanos(lag), 0) << "test setup: first drawn late";
    TickPoint const synced = first + catchUpWindow(lag);
    for (now = ticksAfter(first, 1); now <= ticksAfter(synced, 5); now = ticksAfter(now, 1)) {
        std::vector<Explosion> const later = feed.presented(now, clocks);
        ASSERT_EQ(later.size(), 1u);
        if (now >= synced) {
            EXPECT_EQ(later[0].spawn_timestamp, k_blast_tick) << "its true age";
        } else {
            EXPECT_LE(toNanos(ageAt(later[0], now)), toNanos(now - k_blast_tick));
        }
    }
}

TEST(RemoteExplosionFeedPresentedClocks, ABlastAlreadyShownIsNotWithdrawnByALaterClock) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    TickPoint const first = ticksAfter(k_blast_tick, 3);
    ASSERT_EQ(feed.presented(first).size(), 1u);
    RoundClock const rc = roundClock(1, 10, 3);
    TickPoint const next = ticksAfter(first, 1);
    ASSERT_LT(presentedTick(rc.clock, next), k_blast_tick) << "test setup: behind its stamp";
    EXPECT_EQ(feed.presented(next, std::vector<RoundClock>{rc}).size(), 1u);
}

TEST(RemoteExplosionFeedPresentedClocks, ABlastKeepsItsBoundClockAfterItsIdLeavesTheClocks) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    RoundClock const rc = roundClock(1, 10, 5);
    TickPoint now = rc.clock.first_shown;
    ASSERT_LT(presentedTick(rc.clock, ticksAfter(now, 1)), k_blast_tick) << "test setup";
    EXPECT_TRUE(feed.presented(now, std::vector<RoundClock>{rc}).empty());
    now = ticksAfter(now, 1);
    for (; presentedTick(rc.clock, now) < k_blast_tick; now = ticksAfter(now, 1)) {
        EXPECT_TRUE(feed.presented(now).empty()) << "still bound";
    }
    std::vector<Explosion> const shown = feed.presented(now);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_QUANTITY_EQ(ageAt(shown[0], now), 0 * ns);
}

TEST(RemoteExplosionFeedPresentedClocks, ABlastBoundToAnIdentityClockIsWarpedFromItsFirstShowing) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    TickPoint const first = k_blast_tick + 150'000'000 * ns;
    std::vector<RoundClock> const clocks = {RoundClock{1, CatchUpClock{first, first}}};
    std::vector<Explosion> const shown = feed.presented(first, clocks);
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_QUANTITY_EQ(ageAt(shown[0], first), 0 * ns) << "age 0, not its true age";
}

TEST(RemoteExplosionFeedPresentedClocks, ABlastWithoutItsRoundsClockBehavesAsWithoutClocks) {
    RemoteExplosionFeed with_clocks;
    RemoteExplosionFeed without;
    for (RemoteExplosionFeed* f : {&with_clocks, &without}) {
        f->ingest({makeExplosionEvent(k_blast_tick, 1)});
    }
    std::vector<RoundClock> const others = {roundClock(2, 10, 5)};
    for (int i = k_lag_ticks; i < k_lag_ticks + 40; ++i) {
        TickPoint const now = ticksAfter(k_blast_tick, i);
        std::vector<Explosion> const a = with_clocks.presented(now, others);
        std::vector<Explosion> const b = without.presented(now);
        ASSERT_EQ(a.size(), b.size()) << i;
        ASSERT_EQ(a.size(), 1u) << i;
        EXPECT_EQ(a[0].spawn_timestamp, b[0].spawn_timestamp) << i;
    }
}

TEST(RemoteExplosionFeedPresentedClocks, ExplosionsKeepTheTrueStamps) {
    RemoteExplosionFeed feed;
    feed.ingest({makeExplosionEvent(k_blast_tick, 1)});
    RoundClock const rc = roundClock(1, 10, 5);
    for (int i = 5; i < 60; ++i) {
        (void)feed.presented(ticksAfter(k_blast_tick, i), std::vector<RoundClock>{rc});
        ASSERT_EQ(feed.explosions().size(), 1u);
        EXPECT_EQ(feed.explosions()[0].spawn_timestamp, k_blast_tick) << i;
    }
}

}  // namespace
}  // namespace unbound
