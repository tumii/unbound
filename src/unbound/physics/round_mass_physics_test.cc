/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The physics readers of weapon::roundMass: the blast push on free rounds (applyExplosionForce),
// the perfectly inelastic outcome of the pair pass (resolveProjectileCollisions), and a stepWorld
// smoke of a grenade burst between a disc S and a disc L round. Masses are read from the tables;
// only their ratios are asserted.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/round_mass.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::roundMass;
using weapon::WeaponType;

double massRatio(WeaponType heavy, WeaponType light) {
    return (roundMass(heavy) / roundMass(light)).numerical_value_in(mp_units::one);
}

double mmPerS(ExactSpeed v) { return static_cast<double>(v.numerical_value_in(mm / s)); }

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

ProjectileState freeRound(WeaponType w, std::uint64_t id, Vec3Point<ExactLength> at) {
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.id = id;
    p.spawn.owner = 99;
    p.live.position = at;
    p.live.prev_position = at;
    return p;
}

double radiusMm(WeaponType blast) {
    Explosion e;
    e.source_weapon = blast;
    return toMillimetersF64(explosionRadius(e));
}

// One blast of a fixed push, centred at the origin, on one free round at rest `offset_mm` along
// +x. Returns the round's x velocity after it.
double blastPushX(WeaponType w, double offset_mm) {
    Explosion explosion;
    explosion.position = pointAt(0.0, 0.0, 0.0);
    explosion.source_weapon = WeaponType::k_grenade_impact_explosive;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {freeRound(w, 1, pointAt(offset_mm, 0.0, 0.0))};
    applyExplosionForce(explosion, 1'000'000.0 * kg * mm / s, 0.0, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &rounds);
    EXPECT_EQ(rounds[0].live.velocity.y, 0 * mm / s);
    EXPECT_EQ(rounds[0].live.velocity.z, 0 * mm / s);
    return mmPerS(rounds[0].live.velocity.x);
}

TEST(RoundMassBlastTest, LighterRoundTakesTheLargerPushInTheMassRatio) {
    double const offset = radiusMm(WeaponType::k_grenade_impact_explosive) * 0.25;
    double const s_push = blastPushX(WeaponType::k_disc_launcher_s, offset);
    double const l_push = blastPushX(WeaponType::k_disc_launcher_l, offset);
    ASSERT_GT(l_push, 0.0) << "pushed outward, along +x";
    EXPECT_GT(s_push, l_push);
    double const ratio = massRatio(WeaponType::k_disc_launcher_l, WeaponType::k_disc_launcher_s);
    // Each push is rounded to mm/s.
    EXPECT_NEAR(s_push, ratio * l_push, 0.5 + 0.5 * ratio);
}

TEST(RoundMassBlastTest, ShurikenMRoundTakesTheDiscMRoundsPush) {
    double const offset = radiusMm(WeaponType::k_grenade_impact_explosive) * 0.25;
    double const disc = blastPushX(WeaponType::k_disc_launcher_m, offset);
    EXPECT_GT(disc, 0.0);
    EXPECT_EQ(blastPushX(WeaponType::k_shuriken_launcher_m, offset), disc);
}

// A chaingun round (triggers on contact) meets a free ball (bounces, does not trigger) head on
// along x: the ball takes the perfectly inelastic outcome with the round's mass.
TEST(RoundMassPairTest, BallHitByAChaingunRoundTakesTheInelasticShareOfTheClosingSpeed) {
    WeaponType const bullet = WeaponType::k_chaingun_s;
    WeaponType const ball = WeaponType::k_ball_launcher;
    ASSERT_FALSE(hasExtension<weapon::Explosion>(ball)) << "else the small-vs-explosive rule";
    double const r = weapon::describe(weapon::projectile(bullet)).radius.numerical_value_in(mm) +
                     weapon::describe(weapon::projectile(ball)).radius.numerical_value_in(mm);
    constexpr double k_height_mm = 5000.0;
    std::int64_t const speed = std::llround(5.0 * r * 1e9 / k_physics_tick_ns);
    ProjectileState a = freeRound(bullet, 1, pointAt(2.0 * r, 0.0, k_height_mm));
    a.spawn.owner = 1;
    a.live.prev_position = pointAt(-3.0 * r, 0.0, k_height_mm);
    a.live.velocity = Vec3<ExactSpeed>{speed * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState b = freeRound(ball, 2, pointAt(-2.0 * r, 0.0, k_height_mm));
    b.spawn.owner = 2;
    b.live.prev_position = pointAt(3.0 * r, 0.0, k_height_mm);
    b.live.velocity = Vec3<ExactSpeed>{-speed * mm / s, 0 * mm / s, 0 * mm / s};
    TickPoint const now = tickFromNanos(0);
    ASSERT_TRUE(triggersOnProjectileContact(a, now));
    ASSERT_FALSE(triggersOnProjectileContact(b, now));

    std::vector<ProjectileState> rounds = {a, b};
    std::vector<PlayerState> agents;
    resolveProjectileCollisions(&agents, now, &rounds);

    EXPECT_TRUE(rounds[0].live.should_despawn);
    EXPECT_FALSE(rounds[1].live.should_despawn);
    double const closing = 2.0 * static_cast<double>(speed);
    double const share = (roundMass(bullet) / (roundMass(bullet) + roundMass(ball)))
                             .numerical_value_in(mp_units::one);
    double const dv = mmPerS(rounds[1].live.velocity.x) - mmPerS(b.live.velocity.x);
    EXPECT_NEAR(dv, share * closing, 1.0);
}

// --- Smoke through stepWorld ---

constexpr std::uint64_t k_bystander = 1;

WorldState stepOnce(WorldState const& w, GameMap const& map, WorldStepEvents* events) {
    WorldInput input;
    for (std::size_t i = 0; i < w.agents.size(); ++i) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        input.agent_inputs.push_back(AgentInput(in));
    }
    return stepWorld(w, input, map, nullptr, events);
}

ProjectileState const* findRound(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

// An impact explosive grenade bursts on a flat floor between a disc S round and a disc L round
// flying apart, mirrored about it. The blast's share of each round's velocity change is read
// against an identical world without the grenade.
TEST(RoundMassSmokeTest, GrenadeBurstPushesTheDiscSRoundHarderInTheMassRatio) {
    GameMap const map = flatFloor();
    WeaponType const grenade = WeaponType::k_grenade_impact_explosive;
    double const r = radiusMm(grenade);
    double const offset = r * 0.2;
    double const height = std::max(r * 0.15, 600.0);
    ASSERT_LT(std::hypot(offset, height), r * 0.5) << "setup: both rounds inside half the radius";

    WorldState base;
    PlayerState bystander;
    bystander.spawn.agent_id = k_bystander;
    bystander.live.body.position = pointAt(0.0, r * 20.0, 0.0);
    bystander.live.body.prev_position = bystander.live.body.position;
    base.agents = {bystander};
    base.rules.constraint = freeHeading();
    TickPoint const born = base.tick - 20 * k_physics_tick_ns * ns;

    auto disc = [&](WeaponType w, std::uint64_t id, double sign) {
        ProjectileState p = freeRound(w, id, pointAt(sign * offset, 0.0, height));
        p.spawn.owner = k_bystander;
        p.spawn.spawn_timestamp = born;
        p.live.velocity = Vec3<ExactSpeed>{static_cast<std::int64_t>(sign * 2000.0) * mm / s,
                                           0 * mm / s, 0 * mm / s};
        return p;
    };
    base.projectiles = {disc(WeaponType::k_disc_launcher_s, 11, 1.0),
                        disc(WeaponType::k_disc_launcher_l, 12, -1.0)};

    WorldState blast = base;
    ProjectileState g = freeRound(grenade, 13, pointAt(0.0, 0.0, 150.0));
    g.spawn.owner = k_bystander;
    g.spawn.spawn_timestamp = born;
    g.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -10'000 * mm / s};
    blast.projectiles.push_back(g);

    WorldState quiet = base;
    bool burst = false;
    WorldStepEvents events;
    for (int t = 0; t < 10 && !burst; ++t) {
        events = WorldStepEvents{};
        blast = stepOnce(blast, map, &events);
        quiet = stepOnce(quiet, map, nullptr);
        burst = !events.explosions.empty();
    }
    ASSERT_TRUE(burst) << "the impact grenade must burst on the floor";
    Vec3Point<ExactLength> const centre = events.explosions.front().position;

    // (blast's share of the velocity change, offset of the round from the centre)
    auto push = [&](std::uint64_t id) {
        ProjectileState const* with = findRound(blast, id);
        ProjectileState const* without = findRound(quiet, id);
        EXPECT_NE(with, nullptr) << id;
        EXPECT_NE(without, nullptr) << id;
        if (with == nullptr || without == nullptr) return std::pair{Vec3d{}, Vec3d{}};
        Vec3d const d{mmPerS(with->live.velocity.x - without->live.velocity.x),
                      mmPerS(with->live.velocity.y - without->live.velocity.y),
                      mmPerS(with->live.velocity.z - without->live.velocity.z)};
        Vec3d const out{toMillimetersF64(with->live.position.x - centre.x),
                        toMillimetersF64(with->live.position.y - centre.y),
                        toMillimetersF64(with->live.position.z - centre.z)};
        return std::pair{d, out};
    };
    auto const [s_push, s_out] = push(11);
    auto const [l_push, l_out] = push(12);
    double const s_mag = std::sqrt(dot(s_push, s_push));
    double const l_mag = std::sqrt(dot(l_push, l_push));
    ASSERT_GT(l_mag, 0.0);
    EXPECT_GT(dot(s_push, s_out), 0.0) << "the S round is pushed away from the centre";
    EXPECT_GT(dot(l_push, l_out), 0.0) << "the L round is pushed away from the centre";
    EXPECT_NEAR(s_mag,
                massRatio(WeaponType::k_disc_launcher_l, WeaponType::k_disc_launcher_s) * l_mag,
                1.0);
}

}  // namespace
}  // namespace unbound
