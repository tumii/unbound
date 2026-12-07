/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/round_ledger.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/beam_origin.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3Point<ExactLength> at(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

ProjectileState round(std::uint64_t id, Vec3Point<ExactLength> prev, Vec3Point<ExactLength> pos,
                      TickPoint spawn,
                      weapon::WeaponType weapon = weapon::WeaponType::k_chaingun_s) {
    ProjectileState p;
    p.spawn.id = id;
    p.live.prev_position = prev;
    p.live.position = pos;
    p.spawn.spawn_timestamp = spawn;
    p.spawn.weapon = weapon;
    return p;
}

WorldState worldAt(std::int64_t tick_index, std::vector<ProjectileState> projectiles) {
    WorldState w;
    w.tick = tickFromNanos(tick_index * k_physics_tick_ns);
    w.projectiles = std::move(projectiles);
    return w;
}

EndedRound const* findEnded(RoundLedger const& ledger, std::uint64_t id) {
    for (EndedRound const& r : ledger.ended()) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

std::size_t countEnded(RoundLedger const& ledger, std::uint64_t id) {
    std::size_t n = 0;
    for (EndedRound const& r : ledger.ended()) n += r.id == id ? 1 : 0;
    return n;
}

// Ticks in k_trail_history_retention_ns.
constexpr std::int64_t k_retention_ticks = k_trail_history_retention_ns / k_physics_tick_ns;

}  // namespace

// Component-wise equality of two exact points (Vec3Point has no operator==).
#define EXPECT_POINT_EQ(a, b)            \
    do {                                 \
        auto const& lhs_ = (a);          \
        auto const& rhs_ = (b);          \
        EXPECT_EQ(lhs_.x, rhs_.x) << #a; \
        EXPECT_EQ(lhs_.y, rhs_.y) << #a; \
        EXPECT_EQ(lhs_.z, rhs_.z) << #a; \
    } while (false)

TEST(RoundLedgerTest, ARoundAbsentFromTheNextWorldEndsAtItsLastObservedState) {
    RoundLedger ledger;
    TickPoint const spawn = tickFromNanos(10 * k_physics_tick_ns);
    ProjectileState const r1 = round(1, at(0, 0, 1000), at(500, 0, 1000), spawn);
    ProjectileState const r2 = round(2, at(0, 100, 1000), at(500, 100, 1000), spawn);
    WorldState const a = worldAt(10, {r1, r2});
    ledger.observe(a);
    EXPECT_TRUE(ledger.ended().empty());

    ProjectileState r2_later = r2;
    r2_later.live.prev_position = r2.live.position;
    r2_later.live.position = at(1000, 100, 1000);
    ledger.observe(worldAt(11, {r2_later}));

    ASSERT_EQ(ledger.ended().size(), 1u);
    EndedRound const& e = ledger.ended().front();
    EXPECT_EQ(e.id, 1u);
    EXPECT_EQ(e.weapon, r1.spawn.weapon);
    EXPECT_POINT_EQ(e.muzzle, r1.live.prev_position);
    EXPECT_EQ(e.spawn_tick, r1.spawn.spawn_timestamp);
    EXPECT_POINT_EQ(e.end_position, r1.live.position);
    EXPECT_EQ(e.end_tick, a.tick);
    EXPECT_EQ(findEnded(ledger, 2), nullptr);
}

TEST(RoundLedgerTest, AnEndedRoundCarriesItsFirstObservationsOwnerAndTeam) {
    RoundLedger ledger;
    TickPoint const spawn = tickFromNanos(10 * k_physics_tick_ns);
    ProjectileState first = round(1, at(0, 0, 1000), at(500, 0, 1000), spawn);
    first.spawn.owner = 7;
    first.spawn.owner_team = 2;
    ledger.observe(worldAt(10, {first}));
    ProjectileState later = first;
    later.live.prev_position = first.live.position;
    later.live.position = at(1000, 0, 1000);
    later.spawn.owner = 8;
    later.spawn.owner_team = 1;
    ledger.observe(worldAt(11, {later}));
    ledger.observe(worldAt(12, {}));
    EndedRound const* e = findEnded(ledger, 1);
    ASSERT_NE(e, nullptr);
    EXPECT_EQ(e->owner, 7u);
    EXPECT_EQ(e->owner_team, 2);
}

TEST(RoundLedgerTest, MuzzleIsTheFirstObservationsPrevPositionNotALaterOne) {
    RoundLedger ledger;
    TickPoint const spawn = tickFromNanos(0);
    ledger.observe(worldAt(0, {round(7, at(0, 0, 0), at(100, 0, 0), spawn)}));
    ledger.observe(worldAt(1, {round(7, at(100, 0, 0), at(200, 0, 0), spawn)}));
    ledger.observe(worldAt(2, {}));

    EndedRound const* e = findEnded(ledger, 7);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, at(0, 0, 0));
    EXPECT_POINT_EQ(e->end_position, at(200, 0, 0));
    EXPECT_EQ(e->end_tick, tickFromNanos(1 * k_physics_tick_ns));
}

// A remote round reconstructed late: its first observation is past its spawn tick, and that
// observation's prev_position is still its muzzle.
TEST(RoundLedgerTest, ARoundFirstObservedAfterItsSpawnTickKeepsThatObservationAsMuzzle) {
    RoundLedger ledger;
    TickPoint const spawn = tickFromNanos(2 * k_physics_tick_ns);
    ledger.observe(worldAt(5, {round(3, at(300, 0, 0), at(400, 0, 0), spawn)}));
    ledger.observe(worldAt(6, {}));

    EndedRound const* e = findEnded(ledger, 3);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, at(300, 0, 0));
    EXPECT_EQ(e->spawn_tick, spawn);
}

TEST(RoundLedgerTest, ADespawningRoundFirstSeenEndsAtThatPositionOnTheNextObservation) {
    RoundLedger ledger;
    ProjectileState r = round(4, at(0, 0, 0), at(250, 0, 0), tickFromNanos(3 * k_physics_tick_ns));
    r.live.should_despawn = true;
    WorldState const a = worldAt(3, {r});
    ledger.observe(a);
    ledger.observe(worldAt(4, {}));

    ASSERT_EQ(ledger.ended().size(), 1u);
    EXPECT_EQ(ledger.ended().front().id, 4u);
    EXPECT_POINT_EQ(ledger.ended().front().muzzle, r.live.prev_position);
    EXPECT_POINT_EQ(ledger.ended().front().end_position, r.live.position);
    EXPECT_EQ(ledger.ended().front().end_tick, a.tick);
}

TEST(RoundLedgerTest, FlagRoundsAreNeverListed) {
    RoundLedger ledger;
    ProjectileState const flag =
        round(9, at(0, 0, 0), at(10, 0, 0), tickFromNanos(0), weapon::WeaponType::k_flag_throw);
    ASSERT_EQ(projectileBody(flag), weapon::ProjectileType::k_flag) << "test premise";
    ledger.observe(worldAt(0, {flag}));
    ledger.observe(worldAt(1, {}));
    ledger.observe(worldAt(2, {}));
    EXPECT_TRUE(ledger.ended().empty());
}

TEST(RoundLedgerTest, AnEndedRoundStaysOneTickShortOfTheRetentionAndIsDroppedAtIt) {
    RoundLedger ledger;
    ledger.observe(worldAt(0, {round(5, at(0, 0, 0), at(10, 0, 0), tickFromNanos(0))}));
    ledger.observe(worldAt(1, {}));  // ends at tick 0
    ASSERT_NE(findEnded(ledger, 5), nullptr);

    ledger.observe(worldAt(k_retention_ticks - 1, {}));
    EXPECT_NE(findEnded(ledger, 5), nullptr) << "one tick short of the retention must stay";
    ledger.observe(worldAt(k_retention_ticks, {}));
    EXPECT_EQ(findEnded(ledger, 5), nullptr) << "at the retention age it must be dropped";
}

TEST(RoundLedgerTest, EndedRoundsAreListedOldestEndFirstAndSameTickEndsByAscendingId) {
    RoundLedger ledger;
    TickPoint const spawn = tickFromNanos(0);
    ledger.observe(worldAt(
        0, {round(30, at(0, 0, 0), at(1, 0, 0), spawn), round(20, at(0, 0, 0), at(1, 0, 0), spawn),
            round(10, at(0, 0, 0), at(1, 0, 0), spawn)}));
    ledger.observe(worldAt(1, {round(30, at(1, 0, 0), at(2, 0, 0), spawn)}));  // 10 and 20 end
    ledger.observe(worldAt(2, {}));                                            // 30 ends

    ASSERT_EQ(ledger.ended().size(), 3u);
    EXPECT_EQ(ledger.ended()[0].id, 10u);
    EXPECT_EQ(ledger.ended()[1].id, 20u);
    EXPECT_EQ(ledger.ended()[2].id, 30u);
    EXPECT_LE(ledger.ended()[1].end_tick, ledger.ended()[2].end_tick);
}

TEST(RoundLedgerTest, ResetForgetsTrackedAndEndedRounds) {
    RoundLedger ledger;
    TickPoint const spawn = tickFromNanos(0);
    ledger.observe(worldAt(
        0, {round(1, at(0, 0, 0), at(1, 0, 0), spawn), round(2, at(0, 0, 0), at(1, 0, 0), spawn)}));
    ledger.observe(worldAt(1, {round(2, at(1, 0, 0), at(2, 0, 0), spawn)}));
    ASSERT_FALSE(ledger.ended().empty());

    ledger.reset();
    EXPECT_TRUE(ledger.ended().empty());
    // Round 2 was tracked before the reset; a reset world without it must not end it.
    ledger.observe(worldAt(0, {}));
    EXPECT_TRUE(ledger.ended().empty());
}

TEST(RoundLedgerTest, AnIdReappearingAfterEndingIsTrackedAfreshAndItsOldEntryStays) {
    RoundLedger ledger;
    ledger.observe(worldAt(0, {round(6, at(0, 0, 0), at(10, 0, 0), tickFromNanos(0))}));
    ledger.observe(worldAt(1, {}));
    TickPoint const respawn = tickFromNanos(2 * k_physics_tick_ns);
    ledger.observe(worldAt(2, {round(6, at(5000, 0, 0), at(5100, 0, 0), respawn)}));
    ledger.observe(worldAt(3, {}));

    ASSERT_EQ(countEnded(ledger, 6), 2u);
    EndedRound const& newer = ledger.ended().back();
    EXPECT_EQ(newer.id, 6u);
    EXPECT_POINT_EQ(newer.muzzle, at(5000, 0, 0));
    EXPECT_EQ(newer.spawn_tick, respawn);
    EXPECT_POINT_EQ(newer.end_position, at(5100, 0, 0));
}

// Smoke: a shotgun fired point-blank at another agent, every stepped
// world observed -- every pellet shows up as ended within two observations, from its muzzle.
TEST(RoundLedgerSmokeTest, PointBlankShotgunPelletsAllEndWithTheirFireEventMuzzle) {
    GameMap const map = flatFloor();

    auto fresh = [](std::uint64_t id, Vec3Point<ExactLength> pos) {
        PlayerState s;
        s.spawn.agent_id = id;
        s.live.vitals.energy = suit::describe(s.spawn.suit_type).energy;
        s.live.vitals.armor = suit::describe(s.spawn.suit_type).armor;
        s.live.body.position = pos;
        return s;
    };
    PlayerState shooter = fresh(1, at(-2000, 0, 0));
    shooter.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_shotgun;
    shooter.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    PlayerState const target = fresh(2, at(-1200, 0, 0));

    WorldState world;
    world.agents = {shooter, target};

    PlayerInputState fire;
    fire.intents.select_slot = shooter.live.slots.current;
    fire.controls.fire_held = true;
    fire.intents.fire_pressed = true;
    fire.controls.aim_target = at(-1200, 0, 1000);
    WorldInput fire_input;
    fire_input.agent_inputs = {fire, PlayerInputState{}};
    WorldInput idle_input;
    idle_input.agent_inputs = {PlayerInputState{}, PlayerInputState{}};

    RoundLedger ledger;
    ledger.observe(world);
    WorldStepEvents events;
    world = stepWorld(world, fire_input, map, nullptr, &events);
    ledger.observe(world);

    std::size_t const pellets = weapon::describe(weapon::WeaponType::k_shotgun).firing.pellets;
    ASSERT_EQ(events.fires.size(), pellets) << "test premise: one shotgun volley";

    world = stepWorld(world, idle_input, map);
    ledger.observe(world);

    for (FireEvent const& f : events.fires) {
        EndedRound const* e = findEnded(ledger, f.projectile_id);
        ASSERT_NE(e, nullptr) << "pellet " << f.projectile_id
                              << " not ended within two observations";
        SCOPED_TRACE(f.projectile_id);
        EXPECT_POINT_EQ(e->muzzle, f.position);
        EXPECT_EQ(e->weapon, weapon::WeaponType::k_shotgun);
    }
}

namespace {

EndedRound endedAt(std::uint64_t id, std::int64_t end_tick_index) {
    EndedRound r;
    r.id = id;
    r.weapon = weapon::WeaponType::k_chaingun_s;
    r.muzzle = at(0, 0, 1000);
    r.spawn_tick = tickFromNanos(0);
    r.end_position = at(100, 0, 1000);
    r.end_tick = tickFromNanos(end_tick_index * k_physics_tick_ns);
    return r;
}

}  // namespace

TEST(RoundLedgerTest, AddEndedInsertsByEndTickAfterEqualEndTicks) {
    RoundLedger ledger;
    TickPoint const spawn = tickFromNanos(0);
    ledger.observe(worldAt(10, {round(1, at(0, 0, 0), at(1, 0, 0), spawn)}));
    ledger.observe(worldAt(11, {}));  // 1 ends at tick 10
    ledger.observe(worldAt(30, {round(3, at(0, 0, 0), at(1, 0, 0), spawn)}));
    ledger.observe(worldAt(31, {}));  // 3 ends at tick 30
    ASSERT_EQ(ledger.ended().size(), 2u);

    ledger.addEnded(endedAt(20, 20));
    ledger.addEnded(endedAt(21, 20));

    ASSERT_EQ(ledger.ended().size(), 4u);
    EXPECT_EQ(ledger.ended()[0].id, 1u);
    EXPECT_EQ(ledger.ended()[1].id, 20u);
    EXPECT_EQ(ledger.ended()[2].id, 21u);
    EXPECT_EQ(ledger.ended()[3].id, 3u);
    EXPECT_EQ(ledger.ended()[1].end_tick, tickFromNanos(20 * k_physics_tick_ns));
}

TEST(RoundLedgerTest, AddEndedKeepsTheGivenFields) {
    RoundLedger ledger;
    EndedRound r = endedAt(9, 4);
    r.owner = 2;
    ledger.addEnded(r);
    EndedRound const* e = findEnded(ledger, 9);
    ASSERT_NE(e, nullptr);
    EXPECT_EQ(e->weapon, r.weapon);
    EXPECT_POINT_EQ(e->muzzle, r.muzzle);
    EXPECT_EQ(e->spawn_tick, r.spawn_tick);
    EXPECT_POINT_EQ(e->end_position, r.end_position);
    EXPECT_EQ(e->end_tick, r.end_tick);
    EXPECT_EQ(e->owner, 2u);
}

TEST(RoundLedgerTest, AddEndedIsListedEvenWhenItsIdIsTracked) {
    RoundLedger ledger;
    ledger.observe(worldAt(5, {round(4, at(0, 0, 0), at(1, 0, 0), tickFromNanos(0))}));
    ledger.addEnded(endedAt(4, 5));
    EXPECT_EQ(countEnded(ledger, 4), 1u);
}

TEST(RoundLedgerTest, AnAddedRoundAgesOutByTheRetentionAtTheNextObserve) {
    RoundLedger ledger;
    ledger.addEnded(endedAt(5, 0));
    ledger.observe(worldAt(k_retention_ticks - 1, {}));
    EXPECT_NE(findEnded(ledger, 5), nullptr) << "one tick short of the retention must stay";
    ledger.observe(worldAt(k_retention_ticks, {}));
    EXPECT_EQ(findEnded(ledger, 5), nullptr) << "at the retention age it must be dropped";
}

namespace {

// A rail-speed velocity in a non-axis direction, from the railgun row.
Vec3<ExactSpeed> railVelocity() {
    std::int64_t const v =
        weapon::describe(weapon::WeaponType::k_railgun).launch_speed.numerical_value_in(mm / s);
    return Vec3<ExactSpeed>{v * 3 / 13 * mm / s, -v * 4 / 13 * mm / s, v * 12 / 13 * mm / s};
}

// A rail slug fired at `fire` in tick `spawn_index`, as published at tick `at_index` on the
// spawn-tick convention.
ProjectileState railAt(std::uint64_t id, Vec3Point<ExactLength> fire, std::int64_t spawn_index,
                       std::int64_t at_index) {
    Vec3<ExactSpeed> const v = railVelocity();
    std::int64_t const n = at_index - spawn_index;
    ProjectileState p =
        round(id, fire + beamTravel(v, n), fire + beamTravel(v, n + 1),
              tickFromNanos(spawn_index * k_physics_tick_ns), weapon::WeaponType::k_railgun);
    p.live.velocity = v;
    return p;
}

}  // namespace

TEST(RoundLedgerTest, ABeamRoundFirstObservedInItsSpawnTickHasItsPrevPositionAsMuzzle) {
    RoundLedger ledger;
    ProjectileState const r = railAt(11, at(1000, 2000, 3000), 4, 4);
    ASSERT_TRUE(isBeamProjectile(projectileBody(r))) << "test premise";
    ledger.observe(worldAt(4, {r}));
    ledger.observe(worldAt(5, {}));
    EndedRound const* e = findEnded(ledger, 11);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, r.live.prev_position);
}

TEST(RoundLedgerTest, ABeamRoundFirstObservedLateHasItsFireOriginAsMuzzle) {
    Vec3Point<ExactLength> const fire = at(1000, 2000, 3000);
    for (std::int64_t n : {1, 3, 10}) {
        SCOPED_TRACE(n);
        RoundLedger ledger;
        ProjectileState const r = railAt(12, fire, 4, 4 + n);
        ledger.observe(worldAt(4 + n, {r}));
        ledger.observe(worldAt(5 + n, {railAt(12, fire, 4, 5 + n)}));
        ledger.observe(worldAt(6 + n, {}));
        EndedRound const* e = findEnded(ledger, 12);
        ASSERT_NE(e, nullptr);
        EXPECT_POINT_EQ(e->muzzle, fire);
        EXPECT_EQ(e->spawn_tick, r.spawn.spawn_timestamp);
    }
}

TEST(RoundLedgerTest, ANonBeamRoundFirstObservedLateKeepsItsFirstPrevPositionAsMuzzle) {
    RoundLedger ledger;
    ProjectileState disc =
        round(13, at(4000, 0, 2000), at(4500, 0, 2000), tickFromNanos(2 * k_physics_tick_ns),
              weapon::WeaponType::k_disc_launcher_m);
    disc.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    ASSERT_EQ(projectileBody(disc), weapon::ProjectileType::k_disc) << "test premise";
    ledger.observe(worldAt(6, {disc}));
    ledger.observe(worldAt(7, {}));
    EndedRound const* e = findEnded(ledger, 13);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, disc.live.prev_position);
}

TEST(RoundLedgerTest, ABeamRoundReappearingAfterEndingGetsItsNewFireOriginAsMuzzle) {
    RoundLedger ledger;
    Vec3Point<ExactLength> const first_fire = at(0, 0, 1000);
    Vec3Point<ExactLength> const second_fire = at(9000, -500, 2000);
    ledger.observe(worldAt(3, {railAt(14, first_fire, 1, 3)}));
    ledger.observe(worldAt(4, {}));
    ledger.observe(worldAt(8, {railAt(14, second_fire, 5, 8)}));
    ledger.observe(worldAt(9, {}));

    ASSERT_EQ(countEnded(ledger, 14), 2u);
    EXPECT_POINT_EQ(ledger.ended().front().muzzle, first_fire);
    EXPECT_POINT_EQ(ledger.ended().back().muzzle, second_fire);
}

// Smoke: a remote rail shot reconstructed three ticks late and fed to the ledger the way the
// client does; its ended entry starts at the k_fire position.
TEST(RoundLedgerSmokeTest, ALateReconstructedRemoteRailShotEndsWithItsFirePositionAsMuzzle) {
    GameMap const map = makeFlatMap();
    MovementConstraint const constraint{std::nullopt};
    constexpr std::uint64_t k_id = 77;
    TickPoint const fire_tick = tickFromNanos(100 * k_physics_tick_ns);

    NetGameEvent fire;
    fire.kind = NetEventKind::k_fire;
    fire.tick = fire_tick;
    fire.owner = 1;
    fire.projectile_id = k_id;
    fire.weapon = weapon::WeaponType::k_railgun;
    fire.position = at(10'000, -3'000, 20'000);
    fire.velocity = railVelocity();

    RemoteProjectileReconstructor recon(0);
    recon.ingest({fire}, constraint);
    RoundLedger ledger;

    std::int64_t const linger_ticks = toNanos(k_remote_beam_linger) / k_physics_tick_ns;
    std::int64_t const lifetime_ticks =
        toNanos(weapon::describe(weapon::WeaponType::k_railgun).lifetime) / k_physics_tick_ns;
    std::int64_t const cap = 3 + lifetime_ticks + linger_ticks + 10;

    std::optional<Vec3Point<ExactLength>> last_position;
    bool gone = false;
    for (std::int64_t k = 3; k <= cap && !gone; ++k) {
        TickPoint const now = tickFromNanos(toNanos(fire_tick) + k * k_physics_tick_ns);
        recon.step(now, map, constraint, {}, {});
        WorldState w;
        w.tick = now;
        w.projectiles = recon.projectiles();
        ledger.observe(w);
        if (w.projectiles.empty()) {
            gone = true;
        } else {
            ASSERT_EQ(w.projectiles.size(), 1u);
            last_position = w.projectiles.front().live.position;
        }
    }
    ASSERT_TRUE(gone) << "the slug never left the reconstructor";
    ASSERT_TRUE(last_position.has_value()) << "the slug was never published";

    EndedRound const* e = findEnded(ledger, k_id);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, fire.position);
    EXPECT_POINT_EQ(e->end_position, *last_position);
    EXPECT_EQ(e->spawn_tick, fire_tick);
}

namespace {

FireEvent fireOf(ProjectileState const& p, Vec3Point<ExactLength> position) {
    FireEvent f;
    f.tick = p.spawn.spawn_timestamp;
    f.owner = p.spawn.owner;
    f.projectile_id = p.spawn.id;
    f.weapon = p.spawn.weapon;
    f.position = position;
    f.velocity = p.live.velocity;
    return f;
}

// A rail slug fired at `fire` in tick `spawn_index`, stepped by stepProjectile on the spawn-tick
// convention (one step in its spawn tick) through tick `at_index`, or until it hits.
ProjectileState steppedRail(GameMap const& map, Vec3Point<ExactLength> fire, Vec3<ExactSpeed> v,
                            std::int64_t spawn_index, std::int64_t at_index) {
    ProjectileState p;
    p.spawn.id = 90;
    p.spawn.owner = 1;
    p.spawn.weapon = weapon::WeaponType::k_railgun;
    p.spawn.spawn_timestamp = tickFromNanos(spawn_index * k_physics_tick_ns);
    p.live.position = fire;
    p.live.prev_position = fire;
    p.live.velocity = v;
    for (std::int64_t t = spawn_index; t <= at_index && !p.live.should_despawn; ++t) {
        p = stepProjectile(p, map, tickFromNanos(t * k_physics_tick_ns));
    }
    return p;
}

}  // namespace

TEST(RoundLedgerTest, ABeamRoundsMuzzleIsItsFireEntrysPositionWhenOneIsGiven) {
    RoundLedger ledger;
    ProjectileState const r = railAt(21, at(1000, 2000, 3000), 4, 7);
    Vec3Point<ExactLength> const fired_at = at(-500, 40, 2500);  // deliberately off the line
    FireEvent const f = fireOf(r, fired_at);
    ledger.observe(worldAt(7, {r}), std::span<FireEvent const>(&f, 1));
    ledger.observe(worldAt(8, {}));
    EndedRound const* e = findEnded(ledger, 21);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, fired_at);
}

TEST(RoundLedgerTest, AFireEntryForARoundNotFirstObservedInThisCallIsIgnored) {
    RoundLedger ledger;
    Vec3Point<ExactLength> const fire = at(1000, 2000, 3000);
    ProjectileState const first = railAt(22, fire, 4, 6);
    ledger.observe(worldAt(6, {first}));
    FireEvent const late = fireOf(first, at(-9000, 0, 100));
    ledger.observe(worldAt(7, {railAt(22, fire, 4, 7)}), std::span<FireEvent const>(&late, 1));
    // An entry for an id absent from the world is ignored too: it never ends up listed.
    FireEvent stray = late;
    stray.projectile_id = 99;
    ledger.observe(worldAt(8, {}), std::span<FireEvent const>(&stray, 1));
    ledger.observe(worldAt(9, {}));

    EndedRound const* e = findEnded(ledger, 22);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, fire);
    EXPECT_EQ(findEnded(ledger, 99), nullptr);
}

TEST(RoundLedgerTest, ANonBeamRoundIgnoresItsFireEntry) {
    RoundLedger ledger;
    ProjectileState disc =
        round(23, at(4000, 0, 2000), at(4500, 0, 2000), tickFromNanos(2 * k_physics_tick_ns),
              weapon::WeaponType::k_disc_launcher_m);
    disc.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    FireEvent const f = fireOf(disc, at(0, 0, 2000));
    ledger.observe(worldAt(6, {disc}), std::span<FireEvent const>(&f, 1));
    ledger.observe(worldAt(7, {}));
    EndedRound const* e = findEnded(ledger, 23);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, disc.live.prev_position);
}

// Without fires, a beam round already despawning in its first state still gets the documented
// fallback, beamFireOrigin of that state (not its origin).
TEST(RoundLedgerTest, ADespawningBeamRoundWithoutFiresTakesTheBeamFireOriginFallback) {
    RoundLedger ledger;
    ProjectileState r = railAt(24, at(1000, 2000, 3000), 4, 7);
    r.live.prev_position = at(1500, 1500, 3100);
    r.live.should_despawn = true;
    ledger.observe(worldAt(7, {r}));
    ledger.observe(worldAt(8, {}));
    EndedRound const* e = findEnded(ledger, 24);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle,
                    beamFireOrigin(r.live.prev_position, r.live.velocity, r.spawn.spawn_timestamp,
                                   tickFromNanos(7 * k_physics_tick_ns)));
}

// beamFireOrigin's bound for a late stepWorld round: real stepProjectile catch-up in free flight
// recovers the fire position within (n + 1) / 2 mm per axis.
TEST(BeamFireOriginIntegrationTest, AFreeFlyingSteppedRailRoundIsWithinTheDocumentedBound) {
    GameMap const map = wideFlatFloor();
    Vec3Point<ExactLength> const fire = at(123, -457, 2001);
    // Rail speed, steeply up with a small, non-whole-mm-per-tick sideways part, to stay over the
    // map.
    std::int64_t const speed_mm_s =
        weapon::describe(weapon::WeaponType::k_railgun).launch_speed.numerical_value_in(mm / s);
    Vec3<ExactSpeed> const v{speed_mm_s * 2 / 97 * mm / s, -speed_mm_s * 3 / 101 * mm / s,
                             speed_mm_s * 99 / 100 * mm / s};
    for (std::int64_t n : {1, 2, 3, 5}) {
        SCOPED_TRACE(n);
        ProjectileState const p = steppedRail(map, fire, v, 10, 10 + n);
        ASSERT_FALSE(p.live.should_despawn) << "test premise: still in free flight";
        ASSERT_FALSE(p.live.left_map_at.has_value()) << "test premise: inside the map";
        Vec3Point<ExactLength> const origin =
            beamFireOrigin(p.live.prev_position, p.live.velocity, p.spawn.spawn_timestamp,
                           tickFromNanos((10 + n) * k_physics_tick_ns));
        Vec3<ExactLength> const d = origin - fire;
        for (ExactLength axis : {d.x, d.y, d.z}) {
            EXPECT_LE(2 * (axis < 0 * mm ? -axis : axis), (n + 1) * mm);
        }
    }
}

// The reviewer's case: a late rail round that hits during its catch-up is first observed already
// despawning; with that step's fires its muzzle is the fire event's position.
TEST(RoundLedgerTest, ALateBeamRoundThatHitDuringCatchUpGetsItsFireEventPositionAsMuzzle) {
    GameMap const map = flatFloor();
    std::int64_t const v =
        weapon::describe(weapon::WeaponType::k_railgun).launch_speed.numerical_value_in(mm / s);
    std::int64_t const per_tick_mm = v * k_physics_tick_ns / 1'000'000'000;
    // Straight down from two and a half ticks of travel up: it hits in its third tick.
    Vec3Point<ExactLength> const fire = at(0, 0, per_tick_mm * 5 / 2);
    Vec3<ExactSpeed> const down{0 * mm / s, 0 * mm / s, -v * mm / s};
    ProjectileState const p = steppedRail(map, fire, down, 10, 13);
    ASSERT_TRUE(p.live.should_despawn) << "test premise: it hit during its catch-up";
    ASSERT_GT(toNanos(tickFromNanos(13 * k_physics_tick_ns)) - toNanos(p.spawn.spawn_timestamp), 0);

    RoundLedger ledger;
    FireEvent const f = fireOf(p, fire);
    ledger.observe(worldAt(13, {p}), std::span<FireEvent const>(&f, 1));
    ledger.observe(worldAt(14, {}));
    EndedRound const* e = findEnded(ledger, p.spawn.id);
    ASSERT_NE(e, nullptr);
    EXPECT_POINT_EQ(e->muzzle, fire);
    EXPECT_POINT_EQ(e->end_position, p.live.position);
}

TEST(RoundLedgerTest, ResetForgetsAnAddedRound) {
    RoundLedger ledger;
    ledger.addEnded(endedAt(5, 3));
    ASSERT_FALSE(ledger.ended().empty());
    ledger.reset();
    EXPECT_TRUE(ledger.ended().empty());
}

}  // namespace unbound
