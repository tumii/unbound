/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Tests for the flag hit volume (physics/flag_hit_volume.hpp) and how flying and planted flags
// meet other rounds (projectile.hpp resolveProjectileCollisions, explosion.hpp
// applyExplosionForce). Geometry is asserted against flag.hpp's constants by name.

#include "src/unbound/physics/flag_hit_volume.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/events.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

TickPoint at(std::int64_t ns_since_origin) { return tickFromNanos(ns_since_origin); }

Vec3<Length> len(Vec3Point<ExactLength> const& p) {
    return Vec3<Length>{Length{p.x}, Length{p.y}, Length{p.z}};
}

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

double mmOf(Length l) { return l.numerical_value_in(mm); }

Vec3Point<ExactLength> roundedPoint(Vec3<Length> const& v) {
    return pointMm(std::llround(mmOf(v.x)), std::llround(mmOf(v.y)), std::llround(mmOf(v.z)));
}

// Patch centre height above the pole base, from the documented volume.
Length patchCentreHeight() { return k_flag_pole_height_mm - k_flag_patch_mm / 2.0; }

// A flag round launched by the public entry point, at rest with its pole base at `base`.
ProjectileState flagRoundAt(Vec3Point<ExactLength> const& base) {
    WorldState world;
    world.flags = {FlagState{}};
    launchFlagProjectile(&world, 0, base, Vec3<ExactSpeed>{}, 9);
    ProjectileState p = world.projectiles.at(0);
    p.live.prev_position = p.live.position;
    return p;
}

ProjectileState roundOf(WeaponType w, std::uint64_t id, Vec3Point<ExactLength> const& from,
                        Vec3Point<ExactLength> const& to) {
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.owner = id;
    p.spawn.id = id;
    p.spawn.spawn_timestamp = at(0);
    p.live.prev_position = from;
    p.live.position = to;
    auto const per_tick = [](ExactLength d) {
        return static_cast<std::int64_t>(std::llround(static_cast<double>(toMillimeters(d)) * 1e9 /
                                                      static_cast<double>(k_physics_tick_ns)));
    };
    p.live.velocity =
        Vec3<ExactSpeed>{per_tick(to.x - from.x) * mm / s, per_tick(to.y - from.y) * mm / s,
                         per_tick(to.z - from.z) * mm / s};
    return p;
}

double radiusMm(WeaponType w) {
    return weapon::describe(weapon::projectile(w)).radius.numerical_value_in(mm);
}

// A round of `w` crossing the patch along +y at the patch centre height, a quarter patch off the
// pole axis in x (clear of the pole), from 1 m before to 1 m after the patch plane.
ProjectileState crossingThePatch(WeaponType w, std::uint64_t id,
                                 Vec3Point<ExactLength> const& base) {
    auto const h = static_cast<std::int64_t>(std::lround(mmOf(patchCentreHeight())));
    auto const dx = static_cast<std::int64_t>(std::lround(mmOf(k_flag_patch_mm / 4.0)));
    Vec3Point<ExactLength> const from = base + Vec3<ExactLength>{dx * mm, -1000 * mm, h * mm};
    Vec3Point<ExactLength> const to = base + Vec3<ExactLength>{dx * mm, 1000 * mm, h * mm};
    return roundOf(w, id, from, to);
}

void expectSamePosition(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_EQ(toMillimeters(a.x - b.x), 0);
    EXPECT_EQ(toMillimeters(a.y - b.y), 0);
    EXPECT_EQ(toMillimeters(a.z - b.z), 0);
}

void expectUnchanged(ProjectileState const& before, ProjectileState const& after) {
    expectSamePosition(before.live.position, after.live.position);
    EXPECT_QUANTITY_EQ(before.live.velocity.x, after.live.velocity.x);
    EXPECT_QUANTITY_EQ(before.live.velocity.y, after.live.velocity.y);
    EXPECT_QUANTITY_EQ(before.live.velocity.z, after.live.velocity.z);
    EXPECT_EQ(before.live.should_despawn, after.live.should_despawn);
    EXPECT_EQ(before.live.motion, after.live.motion);
}

// The point `hit_t` along the round's own segment, within 1 mm per axis.
void expectAtContact(ProjectileState const& before, ProjectileState const& after, double hit_t) {
    Vec3<Length> const a = len(before.live.prev_position);
    Vec3<Length> const b = len(before.live.position);
    Vec3<Length> const expected = a + (b - a) * hit_t;
    Vec3<Length> const got = len(after.live.position);
    EXPECT_QUANTITY_NEAR(expected.x, got.x, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(expected.y, got.y, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(expected.z, got.z, 1.0 * mm);
}

FlagState flagIn(FlagPhase phase, Vec3Point<ExactLength> const& position) {
    FlagState f;
    f.live.phase = phase;
    f.live.position = position;
    f.spawn.stand = position;
    f.live.holder = phase == FlagPhase::k_carried ? 7 : 0;
    return f;
}

void expectSameFlag(FlagState const& a, FlagState const& b) {
    EXPECT_EQ(a.live.phase, b.live.phase);
    expectSamePosition(a.live.position, b.live.position);
    EXPECT_QUANTITY_EQ(a.live.velocity.x, b.live.velocity.x);
    EXPECT_QUANTITY_EQ(a.live.velocity.y, b.live.velocity.y);
    EXPECT_QUANTITY_EQ(a.live.velocity.z, b.live.velocity.z);
    EXPECT_EQ(a.live.launches, b.live.launches);
    EXPECT_EQ(a.live.holder, b.live.holder);
}

}  // namespace

// --- flagHitVolume ---

TEST(FlagHitVolumeTest, PoleAndPatchMatchTheDocumentedGeometryAtAnyBase) {
    for (Vec3<Length> const base : {Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm},
                                    Vec3<Length>{-3500.0 * mm, 12'000.0 * mm, 740.0 * mm}}) {
        FlagHitVolume const v = flagHitVolume(base);
        EXPECT_QUANTITY_EQ(base.x, v.pole_bottom.x);
        EXPECT_QUANTITY_EQ(base.y, v.pole_bottom.y);
        EXPECT_QUANTITY_EQ(base.z, v.pole_bottom.z);
        EXPECT_QUANTITY_EQ(0.0 * mm, v.pole_top.x - v.pole_bottom.x);
        EXPECT_QUANTITY_EQ(0.0 * mm, v.pole_top.y - v.pole_bottom.y);
        EXPECT_QUANTITY_EQ(k_flag_pole_height_mm, v.pole_top.z - v.pole_bottom.z);
        EXPECT_QUANTITY_EQ(k_flag_pole_radius_mm, v.pole_radius);

        EXPECT_EQ(v.patch.kind, StructureKind::k_box);
        EXPECT_EQ(v.patch.yaw_rad, 0.0);
        EXPECT_NEAR(v.patch.center_x_mm, mmOf(base.x), 1e-9);
        EXPECT_NEAR(v.patch.center_y_mm, mmOf(base.y), 1e-9);
        EXPECT_NEAR(v.patch.center_z_mm + v.patch.half_z_mm, mmOf(v.pole_top.z), 1e-9)
            << "the patch's top face is level with the pole top";
        EXPECT_NEAR(v.patch.half_x_mm, mmOf(k_flag_patch_mm / 2.0), 1e-9);
        EXPECT_NEAR(v.patch.half_y_mm, mmOf(k_flag_patch_half_thickness_mm), 1e-9);
        EXPECT_NEAR(v.patch.half_z_mm, mmOf(k_flag_patch_mm / 2.0), 1e-9);
    }
}

// --- sweptSphereFlagHit: static flag ---

namespace {

Vec3<Length> const k_base{1000.0 * mm, -2000.0 * mm, 500.0 * mm};
Length const k_r = 60.0 * mm;

Vec3<Length> offset(double x, double y, Length z) {
    return k_base + Vec3<Length>{x * mm, y * mm, z};
}

std::optional<FlagContact> sweepStatic(Vec3<Length> const& from, Vec3<Length> const& to,
                                       Length radius = k_r) {
    return sweptSphereFlagHit(from, to, radius, k_base, k_base);
}

}  // namespace

TEST(SweptSphereFlagHitTest, SphereCrossingThePatchFromMinusYHitsWithAMinusYNormal) {
    auto const hit = sweepStatic(offset(0.0, -1500.0, patchCentreHeight()),
                                 offset(0.0, 1500.0, patchCentreHeight()));
    ASSERT_TRUE(hit.has_value());
    EXPECT_GT(hit->hit_t, 0.0);
    EXPECT_LT(hit->hit_t, 1.0);
    EXPECT_NEAR(hit->normal.x, 0.0, 1e-6);
    EXPECT_NEAR(hit->normal.y, -1.0, 1e-6);
    EXPECT_NEAR(hit->normal.z, 0.0, 1e-6);
}

TEST(SweptSphereFlagHitTest, SphereCrossingThePoleBelowThePatchHitsWithARoughlyMinusXNormal) {
    Length const low = (k_flag_pole_height_mm - k_flag_patch_mm) / 2.0;
    auto const hit = sweepStatic(offset(-1500.0, 0.0, low), offset(1500.0, 0.0, low));
    ASSERT_TRUE(hit.has_value());
    EXPECT_LT(hit->normal.x, -0.9);
    EXPECT_NEAR(std::sqrt(dot(hit->normal, hit->normal)), 1.0, 1e-6);
}

TEST(SweptSphereFlagHitTest, SpherePassingBesideThePoleBelowThePatchMisses) {
    Length const low = (k_flag_pole_height_mm - k_flag_patch_mm) / 2.0;
    double const clear = mmOf(k_flag_pole_radius_mm + k_r) + 5.0;
    for (double y : {clear, -clear}) {
        EXPECT_FALSE(sweepStatic(offset(-1500.0, y, low), offset(1500.0, y, low)).has_value()) << y;
    }
}

TEST(SweptSphereFlagHitTest, SpherePassingBesideThePatchFacesMisses) {
    Length const h = patchCentreHeight();
    // Beside the broad faces, parallel to them, over the patch's +x half (clear of the pole).
    double const beside_y = mmOf(k_flag_patch_half_thickness_mm + k_r) + 5.0;
    EXPECT_FALSE(sweepStatic(offset(200.0, beside_y, h), offset(1500.0, beside_y, h)).has_value());
    EXPECT_FALSE(
        sweepStatic(offset(200.0, -beside_y, h), offset(1500.0, -beside_y, h)).has_value());
    // Beyond the patch's x edges, crossing along y.
    double const beyond_x = mmOf(k_flag_patch_mm / 2.0 + k_r) + 5.0;
    for (double x : {beyond_x, -beyond_x}) {
        EXPECT_FALSE(sweepStatic(offset(x, -1500.0, h), offset(x, 1500.0, h)).has_value()) << x;
    }
}

TEST(SweptSphereFlagHitTest, CrossingPatchAndPoleReturnsTheEarlierContact) {
    Length const h = patchCentreHeight();
    // Along -x at the patch height from beyond the patch's +x edge: the patch's +x face comes
    // first, the pole at the axis later.
    auto const hit = sweepStatic(offset(2000.0, 0.0, h), offset(-2000.0, 0.0, h));
    ASSERT_TRUE(hit.has_value());
    EXPECT_GT(hit->normal.x, 0.9) << "the patch's +x face, not the pole";
    // The same path below the patch meets only the pole, later along the sweep.
    Length const low = (k_flag_pole_height_mm - k_flag_patch_mm) / 2.0;
    auto const pole_only = sweepStatic(offset(2000.0, 0.0, low), offset(-2000.0, 0.0, low));
    ASSERT_TRUE(pole_only.has_value());
    EXPECT_LT(hit->hit_t, pole_only->hit_t);
}

TEST(SweptSphereFlagHitTest, SphereAlreadyOverlappingAtTheStartHitsAtZero) {
    Length const h = patchCentreHeight();
    auto const in_patch = sweepStatic(offset(200.0, 0.0, h), offset(200.0, 1500.0, h));
    ASSERT_TRUE(in_patch.has_value());
    EXPECT_EQ(in_patch->hit_t, 0.0);
    auto const on_pole = sweepStatic(offset(0.0, 0.0, 300.0 * mm), offset(1500.0, 0.0, 300.0 * mm));
    ASSERT_TRUE(on_pole.has_value());
    EXPECT_EQ(on_pole->hit_t, 0.0);
}

TEST(SweptSphereFlagHitTest, AMovingFlagHitsAStationarySphereOnItsPath) {
    Vec3<Length> const sphere = offset(0.0, 0.0, patchCentreHeight());
    Vec3<Length> const base_start = k_base + Vec3<Length>{0.0 * mm, -1500.0 * mm, 0.0 * mm};
    Vec3<Length> const base_end = k_base + Vec3<Length>{0.0 * mm, 1500.0 * mm, 0.0 * mm};
    auto const hit = sweptSphereFlagHit(sphere, sphere, k_r, base_start, base_end);
    ASSERT_TRUE(hit.has_value());
    EXPECT_GT(hit->hit_t, 0.0);
    EXPECT_GT(hit->normal.y, 0.9) << "the flag comes from -y, so the sphere is on its +y side";
    // Only the relative motion matters: the mirrored problem (sphere moving, flag still) agrees.
    auto const mirrored = sweptSphereFlagHit(
        sphere + Vec3<Length>{0.0 * mm, 1500.0 * mm, 0.0 * mm},
        sphere + Vec3<Length>{0.0 * mm, -1500.0 * mm, 0.0 * mm}, k_r, k_base, k_base);
    ASSERT_TRUE(mirrored.has_value());
    EXPECT_NEAR(mirrored->hit_t, hit->hit_t, 1e-9);
}

// --- applyExplosionForce on a flying flag round, every blast weapon ---

// Measured at the nearest point of the flag hit volume.
TEST(FlagBlastScaleTest, EveryBlastWeaponPushesAFlyingFlagRoundByTheScaledFormula) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 5000);
    ProjectileState const flag = flagRoundAt(base);
    Vec3<Length> const centre = len(flag.live.position);
    Speed const tol = 1.0 * mm / s;
    int checked = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        weapon::Explosion const* ex = extension<weapon::Explosion>(d.type);
        if (ex == nullptr || ex->radius <= 0.0 * mm) continue;
        Explosion blast;
        blast.source_weapon = d.type;
        // Half the radius away, below and to the side of the round's centre.
        Vec3<double> const dir = normalized(Vec3<double>{3.0, 0.0, 4.0});
        Length const dist = ex->radius / 2.0;
        blast.position = roundedPoint(centre - dir * dist);
        Vec3<Length> const from_blast =
            nearestFlagPoint(len(base), len(blast.position)) - len(blast.position);
        Length const dd = magnitude(from_blast);
        std::vector<PlayerState> agents;
        std::vector<ProjectileState> rounds = {flag};
        applyExplosionForce(blast, ex->peak_impulse, 0.0, 3, 0, &agents, &rounds);
        double const falloff = explosionFalloff(
            blast,
            Vec3d{(nearestFlagPoint(len(base), len(blast.position))).x.numerical_value_in(mm),
                  (nearestFlagPoint(len(base), len(blast.position))).y.numerical_value_in(mm),
                  (nearestFlagPoint(len(base), len(blast.position))).z.numerical_value_in(mm)});
        Speed const expected = k_flag_impulse_scale * ex->peak_impulse * falloff /
                               weapon::describe(weapon::ProjectileType::k_flag).mass;
        Vec3<double> const u = normalized(from_blast);
        Vec3<Speed> const got{rounds[0].live.velocity};
        int const w = static_cast<int>(d.type);
        EXPECT_QUANTITY_NEAR(expected * u.x, got.x, tol) << w;
        EXPECT_QUANTITY_NEAR(expected * u.y, got.y, tol) << w;
        EXPECT_QUANTITY_NEAR(expected * u.z, got.z, tol) << w;
        ++checked;
    }
    EXPECT_GT(checked, 1);
}

// --- resolveProjectileCollisions: flying flag rounds ---

TEST(FlagPairTest, BulletThroughTheFlyingFlagsPatchEndsAndPushesItByTheScaledExchange) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 5000);
    ProjectileState const flag = flagRoundAt(base);
    ProjectileState const bullet = crossingThePatch(WeaponType::k_chaingun_s, 5, base);
    auto const contact = sweptSphereFlagHit(
        len(bullet.live.prev_position), len(bullet.live.position),
        weapon::describe(weapon::projectile(bullet.spawn.weapon)).radius, len(base), len(base));
    ASSERT_TRUE(contact.has_value()) << "setup: the bullet must cross the patch";

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {flag, bullet};
    resolveProjectileCollisions(&agents, at(0), &rounds);

    EXPECT_TRUE(rounds[1].live.should_despawn);
    EXPECT_FALSE(rounds[0].live.should_despawn);
    // Unscaled exchange along the contact normal (b = flag, a = bullet, normal from b toward a).
    Vec3<Speed> v_bullet{bullet.live.velocity};
    Vec3<Speed> v_flag{flag.live.velocity};
    resolveBodyCollision(&v_bullet, weapon::describe(weapon::projectile(bullet.spawn.weapon)).mass,
                         &v_flag, weapon::describe(weapon::ProjectileType::k_flag).mass,
                         contact->normal, 0.0);
    Vec3<Speed> const before{flag.live.velocity};
    Vec3<Speed> const after{rounds[0].live.velocity};
    Speed const tol = 1.0 * mm / s;
    EXPECT_QUANTITY_NEAR((v_flag.x - before.x) * k_flag_impulse_scale, after.x - before.x, tol);
    EXPECT_QUANTITY_NEAR((v_flag.y - before.y) * k_flag_impulse_scale, after.y - before.y, tol);
    EXPECT_QUANTITY_NEAR((v_flag.z - before.z) * k_flag_impulse_scale, after.z - before.z, tol);
    EXPECT_GT(after.y, before.y) << "pushed along the bullet";
}

TEST(FlagPairTest, DiscThroughTheFlyingFlagsPatchEndsAtItsContactPosition) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 5000);
    ProjectileState const flag = flagRoundAt(base);
    WeaponType const disc = WeaponType::k_disc_launcher_s;
    ProjectileState const d = crossingThePatch(disc, 5, base);
    auto const contact = sweptSphereFlagHit(len(d.live.prev_position), len(d.live.position),
                                            radiusMm(disc) * mm, len(base), len(base));
    ASSERT_TRUE(contact.has_value());

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {flag, d};
    resolveProjectileCollisions(&agents, at(0), &rounds);

    EXPECT_TRUE(rounds[1].live.should_despawn);
    expectAtContact(d, rounds[1], contact->hit_t);
    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_EQ(rounds[0].live.motion, ProjectileMotion::k_free);
}

TEST(FlagPairTest, BouncyGrenadeInItsWindowAndTheFlyingFlagBothContinue) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 5000);
    ProjectileState const flag = flagRoundAt(base);
    ProjectileState const g = crossingThePatch(WeaponType::k_grenade_launcher_s, 5, base);
    ASSERT_FALSE(triggersOnProjectileContact(g, at(0))) << "setup: inside its bounce window";

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {flag, g};
    resolveProjectileCollisions(&agents, at(0), &rounds);

    EXPECT_FALSE(rounds[0].live.should_despawn);
    EXPECT_FALSE(rounds[1].live.should_despawn);
    EXPECT_EQ(rounds[1].live.motion, ProjectileMotion::k_free);
    EXPECT_NE(toMillimeters(rounds[1].live.position.y - rounds[1].live.prev_position.y), 0)
        << "the grenade is never rewound to where it entered the tick";
}

TEST(FlagPairTest, TwoOverlappingFlagRoundsNeverInteract) {
    WorldState world;
    world.flags = {FlagState{}, FlagState{}};
    launchFlagProjectile(&world, 0, pointMm(0, 0, 5000),
                         Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 0 * mm / s}, 1);
    launchFlagProjectile(&world, 1, pointMm(100, 0, 5000),
                         Vec3<ExactSpeed>{-3000 * mm / s, 0 * mm / s, 0 * mm / s}, 2);
    ASSERT_EQ(world.projectiles.size(), 2u);
    std::vector<ProjectileState> const before = world.projectiles;
    std::vector<ProjectileState> rounds = before;
    std::vector<PlayerState> agents;
    resolveProjectileCollisions(&agents, at(0), &rounds);
    expectUnchanged(before[0], rounds[0]);
    expectUnchanged(before[1], rounds[1]);
}

// --- resolveProjectileCollisions: planted flags as static obstacles ---

TEST(PlantedFlagObstacleTest, DiscThroughThePatchEndsAtItsContactAndTheFlagIsUntouched) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 0);
    std::vector<FlagState> const flags = {flagIn(FlagPhase::k_dropped, base)};
    WeaponType const disc = WeaponType::k_disc_launcher_s;
    ProjectileState const d = crossingThePatch(disc, 5, base);
    auto const contact = sweptSphereFlagHit(len(d.live.prev_position), len(d.live.position),
                                            radiusMm(disc) * mm, len(base), len(base));
    ASSERT_TRUE(contact.has_value());
    ASSERT_GT(contact->hit_t, 0.0);

    std::vector<FlagState> const flags_before = flags;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {d};
    resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false, nullptr, flags);

    EXPECT_TRUE(rounds[0].live.should_despawn);
    expectAtContact(d, rounds[0], contact->hit_t);
    expectSameFlag(flags_before[0], flags[0]);
}

TEST(PlantedFlagObstacleTest, BouncyGrenadeReflectsAtItsContactWithItsOwnRestitution) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 0);
    std::vector<FlagState> const flags = {flagIn(FlagPhase::k_dropped, base)};
    WeaponType const grenade = WeaponType::k_grenade_launcher_s;
    ProjectileState const g = crossingThePatch(grenade, 5, base);
    ASSERT_FALSE(triggersOnProjectileContact(g, at(0)));
    auto const contact = sweptSphereFlagHit(len(g.live.prev_position), len(g.live.position),
                                            radiusMm(grenade) * mm, len(base), len(base));
    ASSERT_TRUE(contact.has_value());

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {g};
    resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false, nullptr, flags);

    EXPECT_FALSE(rounds[0].live.should_despawn);
    expectAtContact(g, rounds[0], contact->hit_t);
    double const e = weapon::describe(projectileBody(g)).restitution;
    Vec3<Speed> const v{g.live.velocity};
    Vec3<double> const n = contact->normal;
    Speed const vn = v.x * n.x + v.y * n.y + v.z * n.z;
    ASSERT_LT(vn, 0.0 * mm / s) << "setup: moving into the patch";
    Vec3<Speed> const expected = v - n * ((1.0 + e) * vn);
    Vec3<Speed> const got{rounds[0].live.velocity};
    Speed const tol = 1.0 * mm / s;
    EXPECT_QUANTITY_NEAR(expected.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(expected.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(expected.z, got.z, tol);
}

TEST(PlantedFlagObstacleTest, BulletEndsOnAPlantedFlag) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 0);
    std::vector<FlagState> const flags = {flagIn(FlagPhase::k_dropped, base)};
    std::vector<FlagState> const flags_before = flags;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {crossingThePatch(WeaponType::k_chaingun_s, 5, base)};
    resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false, nullptr, flags);
    EXPECT_TRUE(rounds[0].live.should_despawn);
    expectSameFlag(flags_before[0], flags[0]);
}

TEST(PlantedFlagObstacleTest, HomeCarriedAndFlyingFlagsHaveNoVolume) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 0);
    for (FlagPhase phase : {FlagPhase::k_home, FlagPhase::k_carried, FlagPhase::k_flying}) {
        std::vector<FlagState> const flags = {flagIn(phase, base)};
        ProjectileState const d = crossingThePatch(WeaponType::k_disc_launcher_s, 5, base);
        std::vector<PlayerState> agents;
        std::vector<ProjectileState> rounds = {d};
        resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false, nullptr, flags);
        expectUnchanged(d, rounds[0]);
    }
}

// --- Smoke through stepWorld ---

namespace {

GameMap flatMap() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, 9, 9, 10'000.0);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(9, 9, 10'000.0, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

}  // namespace

TEST(PlantedFlagSmokeTest, DiscFiredAtAPlantedFlagsPatchExplodesOnItsVolumeAndOnlyNudgesIt) {
    GameMap const map = flatMap();
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    Vec3Point<ExactLength> const base = pointMm(0, 0, 0);
    FlagState flag = flagIn(FlagPhase::k_dropped, base);
    flag.live.return_remaining_ns = 30'000'000'000 * ns;
    world.flags = {flag};

    WeaponType const disc = WeaponType::k_disc_launcher_s;
    auto const h = static_cast<std::int64_t>(std::lround(mmOf(patchCentreHeight())));
    ProjectileState d;
    d.spawn.weapon = disc;
    d.spawn.owner = 3;
    d.spawn.id = 700;
    d.spawn.spawn_timestamp = world.tick;
    d.live.position = base + Vec3<ExactLength>{-20'000 * mm, 0 * mm, h * mm};
    d.live.prev_position = d.live.position;
    d.live.velocity = Vec3<ExactSpeed>{100'000 * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles = {d};

    FlagHitVolume const v = flagHitVolume(len(base));
    Length const grow = radiusMm(disc) * mm;
    Length const half_xy = std::max(v.patch.half_x_mm, mmOf(v.pole_radius)) * mm + grow;
    Length const half_y = std::max(v.patch.half_y_mm, mmOf(v.pole_radius)) * mm + grow;

    std::optional<ExplosionEvent> blast;
    for (int t = 0; t < 120 && !blast; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        for (ExplosionEvent const& e : events.explosions) {
            if (e.projectile_id == 700) blast = e;
        }
    }
    ASSERT_TRUE(blast.has_value()) << "the disc must explode";
    Vec3<Length> const p = len(blast->position);
    EXPECT_LE(mp_units::abs(p.x - v.pole_bottom.x), half_xy);
    EXPECT_LE(mp_units::abs(p.y - v.pole_bottom.y), half_y);
    EXPECT_GE(p.z, v.pole_bottom.z - v.pole_radius - grow);
    EXPECT_LE(p.z, v.pole_top.z + v.pole_radius + grow);
    EXPECT_GT(p.z, v.pole_top.z - k_flag_patch_mm - grow) << "on the patch, not at the pole's foot";

    world = stepWorld(world, WorldInput{}, map);
    FlagState const& after = world.flags[0];
    ASSERT_TRUE(after.live.phase == FlagPhase::k_dropped ||
                after.live.phase == FlagPhase::k_flying);
    if (after.live.phase == FlagPhase::k_flying) {
        weapon::Explosion const& ex = *extension<weapon::Explosion>(disc);
        // Measured at the nearest point of the volume.
        Length const dd = magnitude(nearestFlagPoint(len(base), p) - p);
        double const ratio = (dd / ex.radius).numerical_value_in(mp_units::one);
        double const falloff = ratio <= 0.5 ? 1.0 : std::max(0.0, (1.0 - ratio) / 0.5);
        Speed const bound = k_flag_impulse_scale * ex.peak_impulse * falloff /
                            weapon::describe(weapon::ProjectileType::k_flag).mass;
        ProjectileState const* round = nullptr;
        for (ProjectileState const& r : world.projectiles) {
            if (r.spawn.id == flagProjectileId(0, after.live.launches)) round = &r;
        }
        ASSERT_NE(round, nullptr);
        Speed const speed = magnitude(Vec3<Speed>{round->live.velocity});
        // Up to two ticks of gravity on top of the push.
        Speed const slack = k_gravity * (2.0 * k_physics_tick_ns * ns) + 2.0 * mm / s;
        EXPECT_LE(speed, bound + slack);
    }
}

// --- Round 1 (review F1, F2): receding rounds, flag at index j, moving base, multi-tick ---

TEST(PlantedFlagObstacleTest, ARoundMovingAwayWhileOverlappingKeepsPositionAndVelocity) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 0);
    std::vector<FlagState> const flags = {flagIn(FlagPhase::k_dropped, base)};
    auto const h = static_cast<std::int64_t>(std::lround(mmOf(patchCentreHeight())));
    // Starts overlapping the patch's -y face and moves further toward -y (away from it).
    ProjectileState const g = roundOf(WeaponType::k_grenade_launcher_s, 5,
                                      base + Vec3<ExactLength>{200 * mm, -30 * mm, h * mm},
                                      base + Vec3<ExactLength>{200 * mm, -80 * mm, h * mm});
    ASSERT_FALSE(triggersOnProjectileContact(g, at(0)));
    ASSERT_TRUE(sweptSphereFlagHit(len(g.live.prev_position), len(g.live.position),
                                   radiusMm(g.spawn.weapon) * mm, len(base), len(base))
                    .has_value())
        << "setup: overlapping the patch";
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {g};
    resolveProjectileCollisions(&agents, at(0), &rounds, nullptr, false, nullptr, flags);
    expectUnchanged(g, rounds[0]);
}

TEST(FlagPairTest, FlagAtTheHigherIndexIsPushedByTheScaledExchangeToo) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 5000);
    ProjectileState const flag = flagRoundAt(base);
    ProjectileState const bullet = crossingThePatch(WeaponType::k_chaingun_s, 5, base);
    auto const contact = sweptSphereFlagHit(
        len(bullet.live.prev_position), len(bullet.live.position),
        weapon::describe(weapon::projectile(bullet.spawn.weapon)).radius, len(base), len(base));
    ASSERT_TRUE(contact.has_value());

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {bullet, flag};
    resolveProjectileCollisions(&agents, at(0), &rounds);

    EXPECT_TRUE(rounds[0].live.should_despawn);
    EXPECT_FALSE(rounds[1].live.should_despawn);
    Vec3<Speed> v_bullet{bullet.live.velocity};
    Vec3<Speed> v_flag{flag.live.velocity};
    resolveBodyCollision(&v_bullet, weapon::describe(weapon::projectile(bullet.spawn.weapon)).mass,
                         &v_flag, weapon::describe(weapon::ProjectileType::k_flag).mass,
                         contact->normal, 0.0);
    Vec3<Speed> const after{rounds[1].live.velocity};
    Speed const tol = 1.0 * mm / s;
    EXPECT_QUANTITY_NEAR(v_flag.x * k_flag_impulse_scale, after.x, tol);
    EXPECT_QUANTITY_NEAR(v_flag.y * k_flag_impulse_scale, after.y, tol);
    EXPECT_QUANTITY_NEAR(v_flag.z * k_flag_impulse_scale, after.z, tol);
    EXPECT_GT(after.y, 0.0 * mm / s) << "pushed along the bullet";
}

TEST(FlagPairTest, AFlagRoundWhoseBaseMovesThisTickMeetsARoundOnlyItsMotionReaches) {
    // The flag sweeps +y from 1 m before to 1 m past a nearly still disc: neither end pose
    // touches it, the moving volume does.
    Vec3Point<ExactLength> const base_start = pointMm(0, -1000, 5000);
    Vec3Point<ExactLength> const base_end = pointMm(0, 1000, 5000);
    ProjectileState flag = flagRoundAt(base_start);
    Vec3<ExactLength> const lift = flag.live.position - base_start;
    flag.live.position = base_end + lift;
    flag.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 20'000 * mm / s, 0 * mm / s};
    WeaponType const disc = WeaponType::k_disc_launcher_s;
    auto const h = static_cast<std::int64_t>(std::lround(mmOf(patchCentreHeight())));
    ProjectileState const d =
        roundOf(disc, 5, base_start + Vec3<ExactLength>{200 * mm, 1000 * mm, h * mm},
                base_start + Vec3<ExactLength>{250 * mm, 1000 * mm, h * mm});
    Length const r = radiusMm(disc) * mm;
    ASSERT_FALSE(sweptSphereFlagHit(len(d.live.prev_position), len(d.live.position), r,
                                    len(base_start), len(base_start))
                     .has_value());
    ASSERT_FALSE(sweptSphereFlagHit(len(d.live.prev_position), len(d.live.position), r,
                                    len(base_end), len(base_end))
                     .has_value());
    auto const contact = sweptSphereFlagHit(len(d.live.prev_position), len(d.live.position), r,
                                            len(base_start), len(base_end));
    ASSERT_TRUE(contact.has_value());

    for (std::size_t flag_index : {std::size_t{0}, std::size_t{1}}) {
        std::vector<ProjectileState> rounds = flag_index == 0
                                                  ? std::vector<ProjectileState>{flag, d}
                                                  : std::vector<ProjectileState>{d, flag};
        std::vector<PlayerState> agents;
        resolveProjectileCollisions(&agents, at(0), &rounds);
        ProjectileState const& d_after = rounds[1 - flag_index];
        EXPECT_TRUE(d_after.live.should_despawn) << flag_index;
        expectAtContact(d, d_after, contact->hit_t);
        EXPECT_FALSE(rounds[flag_index].live.should_despawn) << flag_index;
    }
}

namespace {

bool overlapsVolume(ProjectileState const& p, Vec3Point<ExactLength> const& base) {
    return sweptSphereFlagHit(len(p.live.position), len(p.live.position),
                              radiusMm(p.spawn.weapon) * mm, len(base), len(base))
        .has_value();
}

ProjectileState const* findRound(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

// A round of `w` thrown +x at a planted flag's patch from 3 m: it rebounds (its x velocity turns
// non-positive), moves every tick while free and airborne, never passes the pole axis, and ends
// up clear of the volume.
void expectReboundsOffAPlantedFlag(WeaponType w) {
    GameMap const map = flatMap();
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    Vec3Point<ExactLength> const base = pointMm(0, 0, 0);
    FlagState flag = flagIn(FlagPhase::k_dropped, base);
    flag.live.return_remaining_ns = 30'000'000'000 * ns;
    world.flags = {flag};
    auto const h = static_cast<std::int64_t>(std::lround(mmOf(patchCentreHeight())));
    ProjectileState p;
    p.spawn.weapon = w;
    p.spawn.owner = 3;
    p.spawn.id = 800;
    p.spawn.spawn_timestamp = world.tick;
    p.live.position = base + Vec3<ExactLength>{-3000 * mm, 300 * mm, (h + 300) * mm};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{15'000 * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles = {p};
    ASSERT_FALSE(triggersOnProjectileContact(p, world.tick)) << static_cast<int>(w);

    double const clearance = radiusMm(w) + 5.0;
    bool rebounded = false;
    bool left_after_rebound = false;
    int moving_ticks = 0;
    for (int t = 0; t < 90; ++t) {
        ProjectileState const* before = findRound(world, 800);
        if (before == nullptr || before->live.motion != ProjectileMotion::k_free) break;
        Vec3Point<ExactLength> const prev = before->live.position;
        world = stepWorld(world, WorldInput{}, map);
        ProjectileState const* after = findRound(world, 800);
        if (after == nullptr || after->live.should_despawn ||
            after->live.motion != ProjectileMotion::k_free) {
            break;
        }
        if (static_cast<double>(toMillimeters(after->live.position.z)) <= clearance) break;
        EXPECT_FALSE(toMillimeters(prev.x - after->live.position.x) == 0 &&
                     toMillimeters(prev.y - after->live.position.y) == 0 &&
                     toMillimeters(prev.z - after->live.position.z) == 0)
            << "weapon " << static_cast<int>(w) << " hangs at tick " << t;
        ++moving_ticks;
        if (after->live.velocity.x <= 0 * mm / s) rebounded = true;
        if (rebounded && !overlapsVolume(*after, base)) left_after_rebound = true;
        EXPECT_LT(toMillimeters(after->live.position.x), toMillimeters(base.x))
            << "never through the patch, weapon " << static_cast<int>(w);
        EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_dropped);
    }
    EXPECT_GT(moving_ticks, 5) << static_cast<int>(w);
    EXPECT_TRUE(rebounded) << static_cast<int>(w);
    EXPECT_TRUE(left_after_rebound) << static_cast<int>(w);
}

}  // namespace

TEST(PlantedFlagSmokeTest, GrenadeInItsWindowReboundsOffAPlantedFlagAndLeavesIt) {
    expectReboundsOffAPlantedFlag(WeaponType::k_grenade_launcher_s);
}

TEST(PlantedFlagSmokeTest, BallReboundsOffAPlantedFlagAndLeavesIt) {
    expectReboundsOffAPlantedFlag(WeaponType::k_ball_launcher);
}

TEST(FlagPairSmokeTest, GrenadeInItsWindowSeparatesFromAFlyingFlagInsteadOfDriftingThrough) {
    GameMap const map = flatMap();
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    world.flags = {FlagState{}};
    Vec3Point<ExactLength> const launch_base = pointMm(0, 0, 20'000);
    launchFlagProjectile(&world, 0, launch_base, Vec3<ExactSpeed>{}, 9);
    ASSERT_EQ(world.projectiles.size(), 1u);
    std::uint64_t const flag_id = world.projectiles[0].spawn.id;
    Vec3<ExactLength> const lift = world.projectiles[0].live.position - launch_base;

    WeaponType const grenade = WeaponType::k_grenade_launcher_s;
    auto const h = static_cast<std::int64_t>(std::lround(mmOf(patchCentreHeight())));
    ProjectileState g;
    g.spawn.weapon = grenade;
    g.spawn.owner = 3;
    g.spawn.id = 800;
    g.spawn.spawn_timestamp = world.tick;
    g.live.position = pointMm(-3000, 300, 20'000 + h);
    g.live.prev_position = g.live.position;
    g.live.velocity = Vec3<ExactSpeed>{15'000 * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles.push_back(g);

    Length const r = radiusMm(grenade) * mm;
    int first_contact = -1;
    bool separated = false;
    for (int t = 0; t < 45 && !separated; ++t) {
        world = stepWorld(world, WorldInput{}, map);
        ProjectileState const* f = findRound(world, flag_id);
        ProjectileState const* q = findRound(world, 800);
        ASSERT_NE(f, nullptr);
        ASSERT_NE(q, nullptr) << "the grenade is still in its window at tick " << t;
        Vec3Point<ExactLength> flag_base = f->live.position;
        flag_base.x -= lift.x;
        flag_base.y -= lift.y;
        flag_base.z -= lift.z;
        Speed const closing = Speed{q->live.velocity.x} - Speed{f->live.velocity.x};
        EXPECT_LT(toMillimeters(q->live.position.x - flag_base.x), 0)
            << "the grenade never drifts through the patch, tick " << t;
        bool const touching = sweptSphereFlagHit(len(q->live.position), len(q->live.position), r,
                                                 len(flag_base), len(flag_base))
                                  .has_value();
        if (first_contact < 0 && (touching || closing <= 0.0 * mm / s)) first_contact = t;
        if (first_contact >= 0 && closing <= 0.0 * mm / s) separated = true;
        if (first_contact >= 0) {
            EXPECT_LE(t - first_contact, 3) << "separates within a few ticks";
        }
    }
    EXPECT_GE(first_contact, 0) << "setup: the grenade must reach the flag";
    EXPECT_TRUE(separated);
}

// --- nearestFlagPoint, flagBlastVelocityDelta, flagPoleBaseOf ---

namespace {

// Geometry read off the documented volume at `base`.
struct VolumeFrame {
    FlagHitVolume v;
    Length half_x;
    Length half_y;
    Length patch_mid_z;
    Length patch_bottom_z;
};

VolumeFrame frameAt(Vec3<Length> const& base) {
    FlagHitVolume const v = flagHitVolume(base);
    return VolumeFrame{v, v.patch.half_x_mm * mm, v.patch.half_y_mm * mm, v.patch.center_z_mm * mm,
                       (v.patch.center_z_mm - v.patch.half_z_mm) * mm};
}

void expectPointNear(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    Length const tol = 1e-6 * mm;
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tol);
}

Vec3<Length> lenOf(double x, double y, double z) { return Vec3<Length>{x * mm, y * mm, z * mm}; }

Explosion discBlastAt(Vec3<Length> const& at) {
    Explosion e;
    e.source_weapon = WeaponType::k_disc_launcher_s;
    e.position = roundedPoint(at);
    return e;
}

MomentumF64 discScaledImpulse() {
    weapon::Explosion const& ex = *extension<weapon::Explosion>(WeaponType::k_disc_launcher_s);
    return ex.peak_impulse;
}

Length discRadius() { return extension<weapon::Explosion>(WeaponType::k_disc_launcher_s)->radius; }

/// \brief The largest vertical share of a push's horizontal magnitude the beside-the-patch checks
///   accept as "barely vertical".
constexpr double k_barely_vertical_share = 0.25;

double horizontalOf(Vec3d const& v) { return std::hypot(v.x, v.y); }
double magnitudeOf(Vec3d const& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

}  // namespace

TEST(NearestFlagPointTest, BesideThePoleBelowThePatchIsOnThePoleSurface) {
    Vec3<Length> const base = lenOf(100.0, -200.0, 3000.0);
    VolumeFrame const f = frameAt(base);
    Length const z = (base.z + f.patch_bottom_z) / 2.0;
    Vec3<Length> const p{base.x + 800.0 * mm, base.y, z};
    expectPointNear(Vec3<Length>{base.x + f.v.pole_radius, base.y, z}, nearestFlagPoint(base, p));
}

TEST(NearestFlagPointTest, BesideThePatchFacesIsTheClampedFacePoint) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 0.0);
    VolumeFrame const f = frameAt(base);
    // Beyond the +x edge, level with the patch centre.
    expectPointNear(
        Vec3<Length>{f.half_x, 0.0 * mm, f.patch_mid_z},
        nearestFlagPoint(base, Vec3<Length>{f.half_x + 300.0 * mm, 0.0 * mm, f.patch_mid_z}));
    // In front of the +y face, off the pole.
    Length const x = f.half_x * 0.75;
    expectPointNear(Vec3<Length>{x, f.half_y, f.patch_mid_z},
                    nearestFlagPoint(base, Vec3<Length>{x, 300.0 * mm, f.patch_mid_z}));
}

TEST(NearestFlagPointTest, AboveThePatchTopIsOnTheTopFace) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 0.0);
    VolumeFrame const f = frameAt(base);
    Length const x = f.half_x * 0.75;
    expectPointNear(Vec3<Length>{x, 0.0 * mm, f.v.pole_top.z},
                    nearestFlagPoint(base, Vec3<Length>{x, 0.0 * mm, f.v.pole_top.z + 400.0 * mm}));
}

TEST(NearestFlagPointTest, APointInsideThePatchOrThePoleIsItself) {
    Vec3<Length> const base = lenOf(500.0, 500.0, 1000.0);
    VolumeFrame const f = frameAt(base);
    Vec3<Length> const in_patch{base.x + f.half_x / 2.0, base.y, f.patch_mid_z};
    expectPointNear(in_patch, nearestFlagPoint(base, in_patch));
    Vec3<Length> const in_pole{base.x + f.v.pole_radius / 2.0, base.y,
                               (base.z + f.patch_bottom_z) / 2.0};
    expectPointNear(in_pole, nearestFlagPoint(base, in_pole));
}

TEST(NearestFlagPointTest, BelowTheBaseIsOnTheBottomCap) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 2000.0);
    FlagHitVolume const v = flagHitVolume(base);
    expectPointNear(Vec3<Length>{0.0 * mm, 0.0 * mm, base.z - v.pole_radius},
                    nearestFlagPoint(base, Vec3<Length>{0.0 * mm, 0.0 * mm, base.z - 500.0 * mm}));
    // Diagonally below: on the cap along the line from the base toward the point.
    Vec3<Length> const p{300.0 * mm, 0.0 * mm, base.z - 400.0 * mm};
    Vec3<double> const dir = normalized(p - base);
    expectPointNear(base + dir * v.pole_radius, nearestFlagPoint(base, p));
}

// A point above the patch top, off the axis, equally far from the top face and the pole's top
// cap: the documented tie rule picks the pole point.
TEST(NearestFlagPointTest, OnATieThePolePointWins) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 0.0);
    VolumeFrame const f = frameAt(base);
    Length const r = f.v.pole_radius;
    // At (2r, 0, top + 1.5r) the cap is 2.5r - r = 1.5r away, the top face 1.5r.
    ASSERT_LE(2.0 * r, f.half_x) << "setup: the point lies over the patch";
    Vec3<Length> const p{2.0 * r, 0.0 * mm, f.v.pole_top.z + 1.5 * r};
    expectPointNear(Vec3<Length>{0.8 * r, 0.0 * mm, f.v.pole_top.z + 0.6 * r},
                    nearestFlagPoint(base, p));
}

TEST(NearestFlagPointTest, IsTranslationInvariantInTheBase) {
    Vec3<Length> const shift = lenOf(1234.0, -567.0, 890.0);
    Vec3<Length> const p = lenOf(700.0, 40.0, 1500.0);
    Vec3<Length> const base = lenOf(0.0, 0.0, 0.0);
    expectPointNear(nearestFlagPoint(base, p) + shift, nearestFlagPoint(base + shift, p + shift));
}

TEST(FlagBlastVelocityDeltaTest, BesideThePatchPlusXFacePushesMinusXAndBarelyVertically) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    VolumeFrame const f = frameAt(base);
    Explosion const e = discBlastAt(Vec3<Length>{f.half_x + 300.0 * mm, 0.0 * mm, f.patch_mid_z});
    Vec3d const dv = flagBlastVelocityDelta(e, discScaledImpulse(), base);
    EXPECT_LT(dv.x, 0.0);
    EXPECT_GT(-dv.x, std::abs(dv.y));
    EXPECT_LT(std::abs(dv.z), k_barely_vertical_share * horizontalOf(dv));
}

TEST(FlagBlastVelocityDeltaTest, BelowTheBasePushesUp) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    Explosion const e = discBlastAt(base - lenOf(0.0, 0.0, 400.0));
    Vec3d const dv = flagBlastVelocityDelta(e, discScaledImpulse(), base);
    EXPECT_GT(dv.z, 0.0);
    EXPECT_LT(horizontalOf(dv), 1e-6 * dv.z);
}

TEST(FlagBlastVelocityDeltaTest, BesideThePolesMiddlePushesHorizontallyAway) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    VolumeFrame const f = frameAt(base);
    Length const z = (base.z + f.patch_bottom_z) / 2.0;
    Explosion const e = discBlastAt(Vec3<Length>{0.0 * mm, -500.0 * mm, z});
    Vec3d const dv = flagBlastVelocityDelta(e, discScaledImpulse(), base);
    EXPECT_GT(dv.y, 0.0);
    // The blast centre is rounded to mm; its nearest pole point is level with it.
    EXPECT_LT(std::abs(dv.z), 0.01 * dv.y);
    EXPECT_LT(std::abs(dv.x), 0.01 * dv.y);
}

TEST(FlagBlastVelocityDeltaTest, ACentreInsideThePatchPushesHorizontallyAcrossThePole) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    VolumeFrame const f = frameAt(base);
    Explosion const e = discBlastAt(Vec3<Length>{f.half_x / 2.0, 0.0 * mm, f.patch_mid_z});
    Vec3d const dv = flagBlastVelocityDelta(e, discScaledImpulse(), base);
    EXPECT_LT(dv.x, 0.0) << "from the centre toward the pole axis";
    EXPECT_DOUBLE_EQ(dv.z, 0.0);
    EXPECT_NEAR(dv.y, 0.0, 1e-9 * -dv.x);
}

TEST(FlagBlastVelocityDeltaTest, ACentreOnTheAxisInsideThePolePushesStraightUp) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    VolumeFrame const f = frameAt(base);
    Explosion const e = discBlastAt(Vec3<Length>{0.0 * mm, 0.0 * mm, f.patch_mid_z});
    Vec3d const dv = flagBlastVelocityDelta(e, discScaledImpulse(), base);
    EXPECT_GT(dv.z, 0.0);
    EXPECT_DOUBLE_EQ(dv.x, 0.0);
    EXPECT_DOUBLE_EQ(dv.y, 0.0);
}

TEST(FlagBlastVelocityDeltaTest, IsZeroAtAndBeyondTheRadiusFromTheNearestPoint) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    VolumeFrame const f = frameAt(base);
    for (Length extra : {0.0 * mm, 1.0 * mm, 1000.0 * mm}) {
        Length const x = std::ceil(mmOf(f.half_x + discRadius() + extra)) * mm;
        Explosion const e = discBlastAt(Vec3<Length>{x, 0.0 * mm, f.patch_mid_z});
        Vec3d const dv = flagBlastVelocityDelta(e, discScaledImpulse(), base);
        EXPECT_DOUBLE_EQ(magnitudeOf(dv), 0.0) << mmOf(extra);
    }
}

TEST(FlagBlastVelocityDeltaTest, BelowTheBaseMagnitudeFollowsTheFalloffAtTheNearestPoint) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    FlagHitVolume const v = flagHitVolume(base);
    MomentumF64 const impulse = discScaledImpulse();
    double previous = std::numeric_limits<double>::infinity();
    for (double below_mm : {2600.0, 3200.0, 4000.0}) {
        Vec3<Length> const centre = base - lenOf(0.0, 0.0, below_mm);
        Explosion const e = discBlastAt(centre);
        Length const d = magnitude(nearestFlagPoint(base, centre) - centre);
        EXPECT_QUANTITY_NEAR(d, below_mm * mm - v.pole_radius, 1e-6 * mm) << "setup";
        if (d >= discRadius()) continue;
        double const ratio = (d / discRadius()).numerical_value_in(mp_units::one);
        double const falloff = ratio <= 0.5 ? 1.0 : (1.0 - ratio) / 0.5;
        Speed const expected = impulse * falloff * k_flag_impulse_scale /
                               weapon::describe(weapon::ProjectileType::k_flag).mass;
        Vec3d const dv = flagBlastVelocityDelta(e, impulse, base);
        EXPECT_QUANTITY_NEAR(dv.z * mm / s, expected, 1e-6 * mm / s) << below_mm;
        EXPECT_LT(dv.z, previous) << "weaker further away";
        previous = dv.z;
    }
}

TEST(FlagBlastVelocityDeltaTest, ScalesLinearlyWithTheImpulse) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    VolumeFrame const f = frameAt(base);
    Explosion const e =
        discBlastAt(Vec3<Length>{f.half_x + 300.0 * mm, 200.0 * mm, f.patch_mid_z + 100.0 * mm});
    Vec3d const one = flagBlastVelocityDelta(e, discScaledImpulse(), base);
    Vec3d const two = flagBlastVelocityDelta(e, discScaledImpulse() * 2.0, base);
    EXPECT_NEAR(two.x, 2.0 * one.x, 1e-9 * magnitudeOf(two));
    EXPECT_NEAR(two.y, 2.0 * one.y, 1e-9 * magnitudeOf(two));
    EXPECT_NEAR(two.z, 2.0 * one.z, 1e-9 * magnitudeOf(two));
}

TEST(FlagPoleBaseOfTest, UndoesTheRaiseLaunchFlagProjectileApplies) {
    for (Vec3Point<ExactLength> const base :
         {pointMm(0, 0, 0), pointMm(1234, -5678, 9000), pointMm(-3, 7, -250)}) {
        ProjectileState const round = flagRoundAt(base);
        Vec3Point<ExactLength> const got = flagPoleBaseOf(round.live.position);
        EXPECT_EQ(toMillimeters(got.x), toMillimeters(base.x));
        EXPECT_EQ(toMillimeters(got.y), toMillimeters(base.y));
        EXPECT_EQ(toMillimeters(got.z), toMillimeters(base.z));
    }
}

// Through applyExplosionForce: a flying flag round receives exactly flagBlastVelocityDelta at the
// pole base flagPoleBaseOf(centre).
TEST(FlagBlastScaleTest, AFlyingFlagRoundReceivesFlagBlastVelocityDeltaAtItsPoleBase) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 5000);
    ProjectileState const flag = flagRoundAt(base);
    VolumeFrame const f = frameAt(len(base));
    Explosion const e =
        discBlastAt(Vec3<Length>{f.half_x + 250.0 * mm, 150.0 * mm, f.patch_mid_z - 100.0 * mm});
    MomentumF64 const impulse = discScaledImpulse();
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> rounds = {flag};
    applyExplosionForce(e, impulse, 0.0, 3, 0, &agents, &rounds);
    Vec3d const expected =
        flagBlastVelocityDelta(e, impulse, len(flagPoleBaseOf(flag.live.position)));
    ASSERT_GT(magnitudeOf(expected), 0.0) << "setup: within the radius";
    Vec3<Speed> const after{rounds[0].live.velocity};
    Speed const tol = 1.0 * mm / s;
    EXPECT_QUANTITY_NEAR(after.x, expected.x * mm / s, tol);
    EXPECT_QUANTITY_NEAR(after.y, expected.y * mm / s, tol);
    EXPECT_QUANTITY_NEAR(after.z, expected.z * mm / s, tol);
}

TEST(FlagBlastScaleTest, ANonFlagRoundBesideAFlyingFlagGetsTheBitIdenticalPushItGetsAlone) {
    Vec3Point<ExactLength> const base = pointMm(0, 0, 5000);
    ProjectileState const flag = flagRoundAt(base);
    VolumeFrame const f = frameAt(len(base));
    Explosion const e = discBlastAt(Vec3<Length>{f.half_x + 250.0 * mm, 0.0 * mm, f.patch_mid_z});
    ProjectileState ball;
    ball.spawn.weapon = WeaponType::k_disc_launcher_s;
    ball.spawn.id = 77;
    ball.live.motion = ProjectileMotion::k_free;
    ball.live.position = pointMm(800, 300, std::llround(mmOf(f.patch_mid_z)));
    ball.live.velocity = Vec3<ExactSpeed>{100 * mm / s, -200 * mm / s, 300 * mm / s};
    MomentumF64 const impulse = discScaledImpulse();
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> alone = {ball};
    std::vector<ProjectileState> beside = {flag, ball};
    applyExplosionForce(e, impulse, 0.0, 3, 0, &agents, &alone);
    applyExplosionForce(e, impulse, 0.0, 3, 0, &agents, &beside);
    ASSERT_NE(alone[0].live.velocity.x, ball.live.velocity.x) << "setup: the ball is pushed";
    EXPECT_EQ(beside[1].live.velocity.x, alone[0].live.velocity.x);
    EXPECT_EQ(beside[1].live.velocity.y, alone[0].live.velocity.y);
    EXPECT_EQ(beside[1].live.velocity.z, alone[0].live.velocity.z);
}

// World smoke: a thrown flag passes a disc that detonates on it at patch
// height from +x; after that tick the flag moves away (-x) and was not pushed downward.
// ISSUE 26-09-15-08 Flag blast world smoke: the -x check cannot tell the blast from the contact
// push
TEST(FlagBlastSmokeTest, AThrownFlagPassingADetonatingDiscTurnsAwayNotDown) {
    GameMap const map = flatMap();
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    world.flags = {FlagState{}};
    Vec3Point<ExactLength> const launch_base = pointMm(0, -2000, 20'000);
    launchFlagProjectile(&world, 0, launch_base,
                         Vec3<ExactSpeed>{0 * mm / s, 10'000 * mm / s, 0 * mm / s}, 9);
    ASSERT_EQ(world.projectiles.size(), 1u);
    std::uint64_t const flag_id = world.projectiles[0].spawn.id;

    auto const h = static_cast<std::int64_t>(std::lround(mmOf(patchCentreHeight())));
    ProjectileState d;
    d.spawn.weapon = WeaponType::k_disc_launcher_s;
    d.spawn.owner = 3;
    d.spawn.id = 700;
    d.spawn.spawn_timestamp = world.tick;
    d.live.position = pointMm(6000, 0, 20'000 + h);
    d.live.prev_position = d.live.position;
    d.live.velocity = Vec3<ExactSpeed>{-60'000 * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles.push_back(d);

    std::optional<ExplosionEvent> blast;
    Vec3<Speed> before{};
    Vec3<Speed> after{};
    for (int t = 0; t < 60 && !blast; ++t) {
        ProjectileState const* f = findRound(world, flag_id);
        ASSERT_NE(f, nullptr);
        before = Vec3<Speed>{f->live.velocity};
        WorldStepEvents events;
        world = stepWorld(world, WorldInput{}, map, nullptr, &events);
        for (ExplosionEvent const& e : events.explosions) {
            if (e.projectile_id == 700) blast = e;
        }
        if (ProjectileState const* g = findRound(world, flag_id))
            after = Vec3<Speed>{g->live.velocity};
    }
    ASSERT_TRUE(blast.has_value()) << "the disc must detonate on the flag";
    ASSERT_GT(toMillimeters(blast->position.z), 20'000) << "setup: above the pole base";
    Vec3<Speed> const change = after - before;
    Speed const gravity_tick = k_gravity * (k_physics_tick_ns * ns);
    Speed const horizontal = magnitude(Vec3<Speed>{change.x, change.y, 0.0 * mm / s});
    EXPECT_LT(change.x, 0.0 * mm / s) << "away from a blast on +x";
    EXPECT_GT(change.z + gravity_tick + 1.0 * mm / s, -k_barely_vertical_share * horizontal)
        << "not pushed downward beyond one tick of gravity";
}

// --- plantedFlagBlastVelocityDelta ---

namespace {

// A blast of `w` at `at` (rounded to mm), with the scaled impulse unearthPlantedFlags documents:
// the weapon's peak impulse times its push percent.
struct TableBlast {
    Explosion e;
    MomentumF64 impulse;
};

TableBlast tableBlastAt(WeaponType w, Vec3<Length> const& at) {
    weapon::Explosion const& ex = *extension<weapon::Explosion>(w);
    Explosion e;
    e.source_weapon = w;
    e.position = roundedPoint(at);
    return TableBlast{e, ex.peak_impulse};
}

// Every table weapon with an Explosion row of positive radius.
std::vector<WeaponType> blastWeapons() {
    std::vector<WeaponType> out;
    for (weapon::WeaponDescription const& w : weapon::k_weapons) {
        weapon::Explosion const* ex = extension<weapon::Explosion>(w.type);
        if (ex != nullptr && ex->radius > 0.0 * mm) out.push_back(w.type);
    }
    return out;
}

Vec3<Length> comOf(Vec3<Length> const& base) {
    return Vec3<Length>{base.x, base.y, base.z + k_flag_com_height_mm};
}

Vec3d plantedAt(TableBlast const& b, Vec3<Length> const& base) {
    return plantedFlagBlastVelocityDelta(b.e, b.impulse, base);
}

// Blast positions, relative to the base, one per class the contract names.
std::vector<Vec3<Length>> classOffsets(Vec3<Length> const& base) {
    VolumeFrame const f = frameAt(base);
    Length const r = f.v.pole_radius;
    Length const com_h = k_flag_com_height_mm;
    return {
        // Below the base.
        lenOf(0.0, 0.0, -400.0),
        // Beside, base height.
        lenOf(0.0, -600.0, 0.0),
        // Beside, COM height.
        Vec3<Length>{0.0 * mm, -600.0 * mm, com_h},
        // Beside, above COM.
        Vec3<Length>{0.0 * mm, -600.0 * mm, com_h + 400.0 * mm},
        // Beside the patch.
        Vec3<Length>{f.half_x + 300.0 * mm, 0.0 * mm, f.patch_mid_z - base.z},
        // Inside the pole.
        Vec3<Length>{r / 2.0, 0.0 * mm, (f.patch_bottom_z - base.z) / 2.0},
    };
}

}  // namespace

TEST(PlantedFlagBlastVelocityDeltaTest,
     MagnitudeIsTheShareRatioOfTheFlyingPushForEveryClassAndWeapon) {
    Vec3<Length> const base = lenOf(300.0, -200.0, 1000.0);
    for (WeaponType const w : blastWeapons()) {
        for (Vec3<Length> const& off : classOffsets(base)) {
            TableBlast const b = tableBlastAt(w, base + off);
            double const expected = magnitudeOf(flagBlastVelocityDelta(b.e, b.impulse, base)) *
                                    k_planted_flag_impulse_scale / k_flag_impulse_scale;
            EXPECT_NEAR(magnitudeOf(plantedAt(b, base)), expected, 1e-9 * (1.0 + expected))
                << static_cast<int>(w) << " at z+" << mmOf(off.z);
        }
    }
}

TEST(PlantedFlagBlastVelocityDeltaTest, IsAimedFromTheBlastAtTheCentreOfMass) {
    Vec3<Length> const base = lenOf(300.0, -200.0, 1000.0);
    for (Vec3<Length> const& off : classOffsets(base)) {
        TableBlast const b = tableBlastAt(WeaponType::k_disc_launcher_s, base + off);
        Vec3d const dv = plantedAt(b, base);
        double const m = magnitudeOf(dv);
        ASSERT_GT(m, 0.0) << "setup: within the radius, z+" << mmOf(off.z);
        Vec3<double> const aim = normalized(comOf(base) - len(b.e.position));
        EXPECT_NEAR(dv.x / m, aim.x, 1e-6) << mmOf(off.z);
        EXPECT_NEAR(dv.y / m, aim.y, 1e-6) << mmOf(off.z);
        EXPECT_NEAR(dv.z / m, aim.z, 1e-6) << mmOf(off.z);
    }
}

TEST(PlantedFlagBlastVelocityDeltaTest, ZSignFollowsTheBlastHeightRelativeToTheCentreOfMass) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 0.0);
    Length const com_h = k_flag_com_height_mm;
    auto const at = [&](Length z) {
        return plantedAt(
            tableBlastAt(WeaponType::k_disc_launcher_s, Vec3<Length>{0.0 * mm, -600.0 * mm, z}),
            base);
    };
    Vec3d const below = at(com_h - 500.0 * mm);
    Vec3d const level = at(com_h);
    Vec3d const above = at(com_h + 400.0 * mm);
    ASSERT_GT(magnitudeOf(level), 0.0) << "setup: within the radius";
    EXPECT_GT(below.z, 0.0);
    EXPECT_NEAR(level.z, 0.0, 1e-6 * magnitudeOf(level)) << "level with the centre of mass";
    EXPECT_LT(above.z, 0.0);
    for (Vec3d const& dv : {below, level, above}) {
        EXPECT_GT(dv.y, 0.0) << "away from a blast on -y, toward the axis";
    }
}

TEST(PlantedFlagBlastVelocityDeltaTest, ABlastAtTheCentreOfMassPushesStraightUp) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 500.0);
    Vec3d const dv = plantedAt(tableBlastAt(WeaponType::k_disc_launcher_s, comOf(base)), base);
    EXPECT_GT(dv.z, 0.0);
    EXPECT_DOUBLE_EQ(dv.x, 0.0);
    EXPECT_DOUBLE_EQ(dv.y, 0.0);
}

TEST(PlantedFlagBlastVelocityDeltaTest, IsZeroAtAndBeyondTheRadiusFromTheNearestPoint) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 5000.0);
    VolumeFrame const f = frameAt(base);
    for (Length extra : {0.0 * mm, 1.0 * mm, 1000.0 * mm}) {
        Length const x = std::ceil(mmOf(f.half_x + discRadius() + extra)) * mm;
        TableBlast const b =
            tableBlastAt(WeaponType::k_disc_launcher_s, Vec3<Length>{x, 0.0 * mm, f.patch_mid_z});
        Vec3d const dv = plantedAt(b, base);
        EXPECT_DOUBLE_EQ(dv.x, 0.0) << mmOf(extra);
        EXPECT_DOUBLE_EQ(dv.y, 0.0) << mmOf(extra);
        EXPECT_DOUBLE_EQ(dv.z, 0.0) << mmOf(extra);
        EXPECT_DOUBLE_EQ(magnitudeOf(flagBlastVelocityDelta(b.e, b.impulse, base)), 0.0);
    }
}

TEST(PlantedFlagBlastVelocityDeltaTest, IsTranslationInvariantInBaseAndBlastTogether) {
    Vec3<Length> const shift = lenOf(1234.0, -567.0, 890.0);
    Vec3<Length> const base = lenOf(0.0, 0.0, 0.0);
    for (Vec3<Length> const& off : classOffsets(base)) {
        Vec3d const a = plantedAt(tableBlastAt(WeaponType::k_disc_launcher_m, base + off), base);
        Vec3d const b = plantedAt(tableBlastAt(WeaponType::k_disc_launcher_m, base + shift + off),
                                  base + shift);
        double const tol = 1e-6 * (1.0 + magnitudeOf(a));
        EXPECT_NEAR(a.x, b.x, tol);
        EXPECT_NEAR(a.y, b.y, tol);
        EXPECT_NEAR(a.z, b.z, tol);
    }
}

// The centre of mass the push aims at is the centre of the hit volume's patch.
TEST(PlantedFlagBlastVelocityDeltaTest, AimsAtThePatchCentre) {
    Vec3<Length> const base = lenOf(300.0, -200.0, 1000.0);
    StructurePrimitive const& patch = flagHitVolume(base).patch;
    Vec3<Length> const patch_centre{patch.center_x_mm * mm, patch.center_y_mm * mm,
                                    patch.center_z_mm * mm};
    for (Vec3<Length> const& off : classOffsets(base)) {
        TableBlast const b = tableBlastAt(WeaponType::k_disc_launcher_s, base + off);
        Vec3d const dv = plantedAt(b, base);
        double const m = magnitudeOf(dv);
        ASSERT_GT(m, 0.0) << "setup: within the radius, z+" << mmOf(off.z);
        Vec3<Length> const aim_at = patch_centre - len(b.e.position);
        if (magnitude(aim_at) < 1.0 * mm) continue;
        Vec3<double> const aim = normalized(aim_at);
        EXPECT_NEAR(dv.x / m, aim.x, 1e-6) << mmOf(off.z);
        EXPECT_NEAR(dv.y / m, aim.y, 1e-6) << mmOf(off.z);
        EXPECT_NEAR(dv.z / m, aim.z, 1e-6) << mmOf(off.z);
    }
}

TEST(PlantedFlagBlastVelocityDeltaTest, ABlastAtThePoleBaseRisesOneLevelWithThePatchCentreDoesNot) {
    Vec3<Length> const base = lenOf(0.0, 0.0, 0.0);
    Length const patch_z = flagHitVolume(base).patch.center_z_mm * mm;
    Vec3d const at_base =
        plantedAt(tableBlastAt(WeaponType::k_grenade_impact_explosive, base), base);
    EXPECT_GT(at_base.z, 0.0);
    Vec3d const level = plantedAt(
        tableBlastAt(WeaponType::k_disc_launcher_s, Vec3<Length>{0.0 * mm, -600.0 * mm, patch_z}),
        base);
    ASSERT_GT(magnitudeOf(level), 0.0) << "setup: within the radius";
    EXPECT_NEAR(level.z, 0.0, 1e-6 * magnitudeOf(level));
}

}  // namespace unbound
