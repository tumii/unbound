/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/explosion.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/events.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = suit::describe(state.spawn.suit_type).grenades;
    return state;
}

using namespace mp_units::si::unit_symbols;

double length(Vec3d const& v) { return std::sqrt(dot(v, v)); }

Vec3d toVec3d(Vec3<ExactSpeed> const& v) {
    return Vec3d{static_cast<double>(v.x.numerical_value_in(mm / s)),
                 static_cast<double>(v.y.numerical_value_in(mm / s)),
                 static_cast<double>(v.z.numerical_value_in(mm / s))};
}

// Single-ego convenience wrapping the multi-agent applyExplosionForce
// (these tests only assert on the one ego).
void applyExplosionForceToEgo(Explosion const& explosion, MomentumF64 peak_impulse,
                              double blast_yield, PlayerState& ego,
                              std::vector<ProjectileState>& projectiles) {
    std::vector<PlayerState> agents = {ego};
    // source_owner/source_team 0, no damage_out: these tests assert on the ego's own
    // velocity+health, not attribution (covered in game_server_test).
    applyExplosionForce(explosion, peak_impulse, blast_yield, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &projectiles);
    ego = agents[0];
}

// As applyExplosionForceToEgo, returning the damage events the blast emits.
std::vector<DamageEvent> applyExplosionForceToEgoWithEvents(Explosion const& explosion,
                                                            MomentumF64 peak_impulse,
                                                            double blast_yield, PlayerState& ego) {
    std::vector<PlayerState> agents = {ego};
    std::vector<ProjectileState> projectiles;
    std::vector<DamageEvent> damage;
    applyExplosionForce(explosion, peak_impulse, blast_yield, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &projectiles, &damage);
    ego = agents[0];
    return damage;
}

}  // namespace

TEST(ApplyExplosionForceTest, PushIsFullToHalfTheRadiusThenTapersToZero) {
    constexpr MomentumF64 k_peak_impulse = 800'000.0 * kg * mm / s;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    auto const delta_v_at = [&](double distance_mm) {
        PlayerState ego = freshAgent();
        ego.live.body.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(distance_mm) * mm, 0 * mm, 0 * mm};
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);
        return length(toVec3d(ego.live.body.velocity));
    };

    double const at_center = delta_v_at(0.0);
    double const at_half = delta_v_at(radius_mm * 0.5);
    double const at_three_quarters = delta_v_at(radius_mm * 0.75);
    double const at_full = delta_v_at(radius_mm);
    double const beyond = delta_v_at(radius_mm * 1.5);

    EXPECT_NEAR(
        at_center,
        (k_peak_impulse / suit::describe(suit::SuitType::k_light).mass).numerical_value_in(mm / s),
        1.0);
    EXPECT_NEAR(at_half, at_center, 1.0);
    EXPECT_NEAR(at_three_quarters, at_center * 0.5, 1.0);
    EXPECT_NEAR(at_full, 0.0, 1e-6);
    EXPECT_NEAR(beyond, 0.0, 1e-6);
}

TEST(ApplyExplosionForceTest, PushesRadiallyOutwardFromSeveralDirections) {
    constexpr MomentumF64 k_peak_impulse = 1'000'000.0 * kg * mm / s;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_imploder_s;

    std::vector<Vec3d> const directions = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {1, 1, 0},
    };
    for (Vec3d const& dir : directions) {
        Vec3d const unit = normalized(dir);
        double const distance_mm = 1000.0;
        PlayerState ego = freshAgent();
        ego.live.body.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(unit.x * distance_mm) * mm,
                                   static_cast<Millimeters>(unit.y * distance_mm) * mm,
                                   static_cast<Millimeters>(unit.z * distance_mm) * mm};
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);

        Vec3d const velocity = toVec3d(ego.live.body.velocity);
        Vec3d const velocity_dir = normalized(velocity);
        EXPECT_NEAR(dot(velocity_dir, unit), 1.0, 1e-3)
            << "direction (" << unit.x << "," << unit.y << "," << unit.z << ")";
    }
}

// The explicitly-confirmed requirement: explosion force pushes nearby
// *projectiles* too, not just the ego.
TEST(ApplyExplosionForceTest, PushesNearbyProjectilesTooNotJustTheEgo) {
    constexpr MomentumF64 k_peak_impulse = 1'000'000.0 * kg * mm / s;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_imploder_s;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(radius_mm * 100.0) * mm, 0 * mm, 0 * mm};  // far away, uninvolved

    std::vector<ProjectileState> projectiles(2);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(radius_mm * 0.25) * mm, 0 * mm, 0 * mm};  // well inside
    projectiles[1].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    projectiles[1].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(radius_mm * 1.5) * mm, 0 * mm, 0 * mm};  // outside the radius

    applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);

    EXPECT_GT(length(toVec3d(projectiles[0].live.velocity)), 0.0);
    EXPECT_EQ(projectiles[1].live.velocity.x, 0 * mm / s);
    EXPECT_EQ(projectiles[1].live.velocity.y, 0 * mm / s);
    EXPECT_EQ(projectiles[1].live.velocity.z, 0 * mm / s);
    // The far-away ego is outside the blast radius too.
    EXPECT_EQ(ego.live.body.velocity.x, 0 * mm / s);
}

// Damage uses the blast falloff: full centre damage out to *half* the blast radius (not just the
// exact centre), then a linear taper from there to exactly 0 at the full radius.
TEST(ApplyExplosionForceTest, DamageFalloffIsPlateauThenLinearTaper) {
    constexpr double k_blast_yield = 300.0;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    auto const armor_lost_at = [&](double distance_mm) {
        PlayerState ego = freshAgent();
        ego.live.vitals.shield = 0;  // drained, so damage reaches armor where this test can see it
        ego.live.body.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(distance_mm) * mm, 0 * mm, 0 * mm};
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, k_blast_yield, ego, projectiles);
        return ego.live.vitals.armor;
    };

    // Full peak damage anywhere within half the radius...
    suit::SuitDescription const& light = suit::describe(suit::SuitType::k_light);
    std::int32_t const reduction = light.armor_damage_reduction;
    EXPECT_EQ(armor_lost_at(0.0), light.armor - (300 - reduction));
    EXPECT_EQ(armor_lost_at(radius_mm * 0.5), light.armor - (300 - reduction));
    // ...then a linear taper from half radius to the edge...
    EXPECT_EQ(armor_lost_at(radius_mm * 0.75), light.armor - (150 - reduction));
    // ...reaching exactly 0 at (and beyond) the full radius.
    EXPECT_EQ(armor_lost_at(radius_mm), suit::describe(suit::SuitType::k_light).armor);
    EXPECT_EQ(armor_lost_at(radius_mm * 1.5), suit::describe(suit::SuitType::k_light).armor);
}

// applyExplosionForce must route the ego's damage through applyDamage,
// not apply it directly -- shield absorbs first, same as a direct hit.
TEST(ApplyExplosionForceTest, EgoDamageHitsShieldBeforeArmor) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_mortar;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // exact center -- full peak damage
    std::vector<ProjectileState> projectiles;

    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 200.0, ego, projectiles);

    EXPECT_EQ(ego.live.vitals.shield, k_shield_max_hitpoints - 200);
    EXPECT_EQ(ego.live.vitals.armor, suit::describe(suit::SuitType::k_light).armor);
    EXPECT_EQ(ego.live.vitals.last_damage, explosion.spawn_timestamp);
}

// A landing blast reports the source yaw toward the blast centre -- here the
// blast sits west (-x) of the victim.
TEST(ApplyExplosionForceTest, LandedBlastReportsTheSourceYawTowardTheBlastCentre) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_mortar;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};  // east of the blast

    std::vector<DamageEvent> const damage =
        applyExplosionForceToEgoWithEvents(explosion, 0.0 * kg * mm / s, 200.0, ego);

    ASSERT_TRUE(ego.live.vitals.last_damage.has_value());
    ASSERT_EQ(damage.size(), 1u);
    ASSERT_TRUE(damage[0].source_yaw.has_value());
    int const diff =
        static_cast<int>(*damage[0].source_yaw) - static_cast<int>(yawToQuantum(std::numbers::pi));
    EXPECT_LE(std::abs(diff), 1);
    EXPECT_TRUE(damage[0].shield_blocked);
}

// A blast landing exactly at the victim's own position (a self-splash at the
// feet) has zero horizontal offset -- last_damage is still set, but the event reports no source
// yaw rather than an arbitrary bearing.
TEST(ApplyExplosionForceTest, SelfSplashAtTheFeetReportsNoSourceYaw) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_mortar;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState ego = freshAgent();
    ego.live.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // exactly under the blast

    std::vector<DamageEvent> const damage =
        applyExplosionForceToEgoWithEvents(explosion, 0.0 * kg * mm / s, 200.0, ego);

    ASSERT_TRUE(ego.live.vitals.last_damage.has_value());
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_FALSE(damage[0].source_yaw.has_value());
}

// The push at the centre is peak_impulse / mass whatever the payload: the per-payload push lives
// in each row's own peak_impulse, not in a scale applied here.
TEST(ApplyExplosionForceTest, VelocityChangeAtTheCentreIsPeakImpulseOverMassForEveryPayload) {
    constexpr MomentumF64 k_peak_impulse = 800'000.0 * kg * mm / s;
    for (weapon::WeaponType w : {weapon::WeaponType::k_grenade_bouncy_explosive,
                                 weapon::WeaponType::k_grenade_bouncy_impulse,
                                 weapon::WeaponType::k_grenade_bouncy_shock}) {
        Explosion explosion;
        explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        explosion.source_weapon = w;
        PlayerState ego = freshAgent();
        ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);
        EXPECT_NEAR(length(toVec3d(ego.live.body.velocity)),
                    (k_peak_impulse / suit::describe(suit::SuitType::k_light).mass)
                        .numerical_value_in(mm / s),
                    1.0);
    }
}

// --- Shock payload: the damage rule switches to an
// energy-proportional hit and the target's overcharge is raised, per explosion.hpp's own \detail
// on applyExplosionForce. ---

// The same falloff fraction the ordinary damage path uses (plateau to half the radius, then
// a linear taper to 0 at the radius) feeds shockHitpoints instead of the blast_yield term:
// full-strength (fraction 1) within the plateau, exactly half that at 3/4 radius (fraction 0.5),
// and 0 at/beyond the radius (fraction 0).
TEST(ApplyExplosionForceTest, ShockDamageMatchesShockHitpointsAtEachFalloffBand) {
    constexpr std::int32_t k_energy = 1000;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    auto const armor_lost_at = [&](double distance_mm) {
        PlayerState ego = freshAgent();
        ego.live.vitals.energy = k_energy;
        ego.live.vitals.shield = 0;  // drained, so damage reaches armor where this test can see it
        ego.live.body.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(distance_mm) * mm, 0 * mm, 0 * mm};
        std::vector<ProjectileState> projectiles;
        // blast_yield is irrelevant to the shock rule (see the dedicated test below) -- passed
        // as a plainly wrong value so a bug that fell back to the ordinary formula would stand out.
        applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 999.0, ego, projectiles);
        return suit::describe(suit::SuitType::k_light).armor - ego.live.vitals.armor;
    };

    std::int32_t const reduction = suit::describe(suit::SuitType::k_light).armor_damage_reduction;
    EXPECT_EQ(armor_lost_at(0.0), shockHitpoints(k_energy, 1.0) - reduction);
    EXPECT_EQ(armor_lost_at(radius_mm * 0.5), shockHitpoints(k_energy, 1.0) - reduction)
        << "the plateau extends to half the radius, same as the ordinary damage falloff";
    EXPECT_EQ(armor_lost_at(radius_mm * 0.75), shockHitpoints(k_energy, 0.5) - reduction);
    EXPECT_EQ(armor_lost_at(radius_mm), 0);
}

// The blast_yield argument is NOT applied to a shock blast -- the energy-proportional figure
// replaces it, so varying it changes nothing.
TEST(ApplyExplosionForceTest, ShockDamageIgnoresBlastYield) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    auto const armor_lost = [&](double blast_yield) {
        Explosion e = explosion;
        PlayerState ego = freshAgent();
        ego.live.vitals.energy = 1000;
        ego.live.vitals.shield = 0;
        ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // dead centre
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(e, 0.0 * kg * mm / s, blast_yield, ego, projectiles);
        return suit::describe(suit::SuitType::k_light).armor - ego.live.vitals.armor;
    };

    std::int32_t const baseline = armor_lost(100.0);
    EXPECT_EQ(armor_lost(9999.0), baseline);
    EXPECT_EQ(armor_lost(0.0), baseline);
}

// A shock blast overcharges every agent it reaches, even one with no energy to lose -- 0 computed
// hitpoints still raises overcharge_remaining_ns to the documented window.
TEST(ApplyExplosionForceTest, ShockBlastOverchargesEvenAZeroEnergyTargetWithZeroDamage) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    PlayerState ego = freshAgent();
    ego.live.vitals.energy = 0;
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::vector<ProjectileState> projectiles;
    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 100.0, ego, projectiles);

    EXPECT_EQ(ego.live.vitals.armor, suit::describe(suit::SuitType::k_light).armor)
        << "no energy, no hitpoints removed";
    EXPECT_EQ(ego.live.vitals.overcharge_remaining_ns, k_overcharge_ns);
}

// A zero-energy target's shock hit removes 0 hitpoints (applyDamage's own
// no-op-below-a-positive-request rule), so despite landing well off-centre (a real bearing, not
// the zero-offset guard) last_damage is not touched and no damage event (with its source yaw) is
// emitted, even though the same hit still raises overcharge_remaining_ns.
TEST(ApplyExplosionForceTest,
     ZeroEnergyShockBlastLeavesLastDamageUntouchedEmitsNoEventButStillOvercharges) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    PlayerState ego = freshAgent();
    ego.live.vitals.energy = 0;
    ego.live.body.position =
        Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};  // off-centre, a real bearing
    std::vector<DamageEvent> const damage =
        applyExplosionForceToEgoWithEvents(explosion, 0.0 * kg * mm / s, 100.0, ego);

    EXPECT_FALSE(ego.live.vitals.last_damage.has_value());
    EXPECT_TRUE(damage.empty());
    EXPECT_EQ(ego.live.vitals.overcharge_remaining_ns, k_overcharge_ns);
}

// The overcharge assignment is a max-with-current, never a downgrade: an agent already overcharged
// past the documented window keeps its own (higher) remaining time.
TEST(ApplyExplosionForceTest, ShockBlastNeverLowersAnAlreadyHigherOvercharge) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    PlayerState ego = freshAgent();
    ego.live.vitals.energy = 1000;
    ego.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    NanosecondI64 const higher = 2 * k_overcharge_ns;
    ego.live.vitals.overcharge_remaining_ns = higher;
    std::vector<ProjectileState> projectiles;
    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 100.0, ego, projectiles);

    EXPECT_EQ(ego.live.vitals.overcharge_remaining_ns, higher);
}

// A blast the agent is beyond the radius of (fraction 0, damageLands aside) never overcharges --
// only a hit that actually lands raises it.
TEST(ApplyExplosionForceTest, ShockBlastBeyondItsRadiusNeitherDamagesNorOvercharges) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    PlayerState ego = freshAgent();
    ego.live.vitals.energy = 1000;
    ego.live.body.position =
        Vec3Point<ExactLength>{50'000 * mm, 0 * mm, 0 * mm};  // far outside the radius
    std::vector<ProjectileState> projectiles;
    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 100.0, ego, projectiles);

    EXPECT_EQ(ego.live.vitals.armor, suit::describe(suit::SuitType::k_light).armor);
    EXPECT_EQ(ego.live.vitals.overcharge_remaining_ns, 0 * ns);
}

// --- Friendly fire ------------------------------------------------------
// The blast is the shared damage path for the friendly-fire rule, and the one
// that must keep hurting its own firer (a disc/rocket jump is self-damage, not
// friendly fire). Two agents at the blast center: the firer (agent 1) and a
// second agent whose team the cases below vary.
namespace {

struct BlastResult {
    std::int32_t firer_shield = 0;
    std::int32_t other_shield = 0;
};

BlastResult blastBetween(std::uint8_t firer_team, std::uint8_t other_team, bool friendly_fire) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState firer = freshAgent();
    firer.spawn.agent_id = 1;
    firer.spawn.team_id = firer_team;
    PlayerState other = freshAgent();
    other.spawn.agent_id = 2;
    other.spawn.team_id = other_team;
    std::vector<PlayerState> agents = {firer, other};
    std::vector<ProjectileState> projectiles;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 200.0, /*source_owner=*/1, firer_team,
                        &agents, &projectiles, /*damage_out=*/nullptr, friendly_fire);
    return BlastResult{agents[0].live.vitals.shield, agents[1].live.vitals.shield};
}

}  // namespace

TEST(FriendlyFireTest, SameTeamTakesNoDamageWhenFriendlyFireIsOff) {
    BlastResult const result = blastBetween(2, 2, /*friendly_fire=*/false);
    EXPECT_EQ(result.other_shield, k_shield_max_hitpoints);
}

TEST(FriendlyFireTest, SameTeamTakesDamageWhenFriendlyFireIsOn) {
    BlastResult const result = blastBetween(2, 2, /*friendly_fire=*/true);
    EXPECT_EQ(result.other_shield, k_shield_max_hitpoints - 200);
}

TEST(FriendlyFireTest, OpposingTeamsAlwaysTakeDamage) {
    EXPECT_EQ(blastBetween(1, 2, /*friendly_fire=*/false).other_shield,
              k_shield_max_hitpoints - 200);
}

// Team 0 is FFA -- the rule must never suppress there, however the two agents
// line up.
TEST(FriendlyFireTest, TeamZeroIsUnaffected) {
    EXPECT_EQ(blastBetween(0, 0, /*friendly_fire=*/false).other_shield,
              k_shield_max_hitpoints - 200);
    EXPECT_EQ(blastBetween(0, 3, /*friendly_fire=*/false).other_shield,
              k_shield_max_hitpoints - 200);
    EXPECT_EQ(blastBetween(3, 0, /*friendly_fire=*/false).other_shield,
              k_shield_max_hitpoints - 200);
}

// Regression: a dead firer's splash must still honour friendly fire. `source_team` is read
// straight off the exploding ProjectileState's own `owner_team` (explosion.hpp's own doc comment),
// NOT looked up from `source_owner` against `agents` -- so a blast whose firer has already been
// pruned from `agents` entirely (not merely present-but-different-team) must still spare a
// teammate. `agents` below contains no entry for `source_owner` at all.
TEST(FriendlyFireTest, PrunedFirerSplashStillSparesATeammate) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState teammate = freshAgent();
    teammate.spawn.agent_id = 2;
    teammate.spawn.team_id = 1;
    std::vector<PlayerState> agents = {teammate};  // the firer (agent_id 1) is NOT here
    std::vector<ProjectileState> projectiles;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 200.0, /*source_owner=*/1,
                        /*source_team=*/1, &agents, &projectiles, /*damage_out=*/nullptr,
                        /*friendly_fire=*/false);

    EXPECT_EQ(agents[0].live.vitals.shield, k_shield_max_hitpoints);
}

// Same pruned-firer setup, but the other agent is on a different team: the splash must still hit
// it, so the fix isn't "never damages anyone once the firer is pruned".
TEST(FriendlyFireTest, PrunedFirerSplashStillHitsAnEnemy) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState enemy = freshAgent();
    enemy.spawn.agent_id = 2;
    enemy.spawn.team_id = 2;
    std::vector<PlayerState> agents = {enemy};  // the firer (agent_id 1) is NOT here
    std::vector<ProjectileState> projectiles;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 200.0, /*source_owner=*/1,
                        /*source_team=*/1, &agents, &projectiles, /*damage_out=*/nullptr,
                        /*friendly_fire=*/false);

    EXPECT_EQ(agents[0].live.vitals.shield, k_shield_max_hitpoints - 200);
}

// events.hpp's DamageEvent::position/velocity: for a splash hit, position is the target's own
// position (no single impactor position exists for a blast) and velocity is the zero vector --
// the outward push is reported by the matching ExplosionEvent instead, not here.
TEST(ApplyExplosionForceTest, SplashDamageEventCarriesTheTargetsOwnPositionAndZeroVelocity) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;

    PlayerState enemy = freshAgent();
    enemy.spawn.agent_id = 2;
    enemy.spawn.team_id = 2;
    enemy.live.body.position = Vec3Point<ExactLength>{1000 * mm, 500 * mm, 0 * mm};
    std::vector<PlayerState> agents = {enemy};
    std::vector<ProjectileState> projectiles;
    std::vector<DamageEvent> damage;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 200.0, /*source_owner=*/1,
                        /*source_team=*/1, &agents, &projectiles, &damage,
                        /*friendly_fire=*/false);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_QUANTITY_EQ(enemy.live.body.position.x, damage[0].position.x);
    EXPECT_QUANTITY_EQ(enemy.live.body.position.y, damage[0].position.y);
    EXPECT_QUANTITY_EQ(enemy.live.body.position.z, damage[0].position.z);
    EXPECT_EQ(damage[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(damage[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(damage[0].velocity.z, 0 * mm / s);
}

// --- applyExplosionForce with deployables -----------------------------------
// \detail: "the damage point is the nearest point of its solid to the blast
// centre ... damage = llround(f_nearest * (bluntHitpoints(peak_impulse) + blast_yield)),
// that point) through applyDeployableDamage; NO impulse is applied ...
// damageLands with the deployable's team_id decides ... deployables == nullptr
// skips the pass."

namespace {

DeployableState makeWideDeployable(double center_x_mm, double half_x_mm) {
    DeployableState d;
    d.spawn.id = 1;
    d.live.center =
        Vec3Point<ExactLength>{static_cast<Millimeters>(center_x_mm) * mm, 0 * mm, 0 * mm};
    d.spawn.half_extents =
        Vec3<ExactLength>{static_cast<Millimeters>(half_x_mm) * mm, 2000 * mm, 2000 * mm};
    d.live.hitpoints = 100;
    d.spawn.hitpoints_max = 100;
    return d;
}

}  // namespace

// A box whose NEAR face sits at a quarter of the blast radius from the blast centre, even though
// its centre is at three quarters, takes the SAME full peak damage a target at a quarter radius
// would -- the nearest-point rule, not the box's own centre distance.
TEST(ApplyExplosionForceTest, DeployableDamageUsesNearestPointNotTheBoxCentre) {
    constexpr double k_blast_yield = 300.0;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    // Near face at a quarter radius (well within the half-radius plateau), box centre at 3/4
    // radius (beyond the plateau, which alone would only earn the linearly-tapered fraction).
    // Ample hitpoints headroom so the result isn't ambiguously floored at 0.
    std::vector<DeployableState> deployables = {
        makeWideDeployable(radius_mm * 0.75, radius_mm * 0.5)};
    deployables[0].live.hitpoints = 100'000;
    deployables[0].spawn.hitpoints_max = 100'000;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> projectiles;
    std::vector<DeployableDamageEvent> deployable_damage;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, k_blast_yield, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &projectiles, /*damage_out=*/nullptr,
                        /*friendly_fire=*/false, &deployables, &deployable_damage);

    ASSERT_EQ(deployable_damage.size(), 1u);
    EXPECT_EQ(deployable_damage.front().deployable_id, 1u);
    // Full peak damage (not the tapered fraction the centre distance alone
    // would earn).
    EXPECT_EQ(deployable_damage.front().amount, static_cast<std::int32_t>(k_blast_yield));
    EXPECT_EQ(deployables[0].live.hitpoints, 100'000 - static_cast<std::int32_t>(k_blast_yield));
}

// deployables == nullptr skips the whole pass -- no crash, nothing to report.
TEST(ApplyExplosionForceTest, NullDeployablesPointerSkipsThePass) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;

    std::vector<PlayerState> agents;
    std::vector<ProjectileState> projectiles;
    // Passing neither deployables nor deployable_damage_out (both default to
    // nullptr) must not touch anything or crash.
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 300.0, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &projectiles);
    SUCCEED();
}

// No impulse ever reaches a deployable -- it has no velocity to check, so the
// property under test is that its geometry (position/half extents) never
// changes, however close or however large peak_impulse is.
TEST(ApplyExplosionForceTest, DeployablesNeverMoveEvenAtPointBlankRange) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;

    std::vector<DeployableState> deployables = {makeWideDeployable(500.0, 400.0)};  // point-blank
    DeployableState const before = deployables[0];
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> projectiles;
    applyExplosionForce(explosion, 5'000'000.0 * kg * mm / s, 300.0, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &projectiles, /*damage_out=*/nullptr,
                        /*friendly_fire=*/false, &deployables);

    EXPECT_EQ(toMillimeters(deployables[0].live.center.x), toMillimeters(before.live.center.x));
    EXPECT_EQ(toMillimeters(deployables[0].live.center.y), toMillimeters(before.live.center.y));
    EXPECT_EQ(toMillimeters(deployables[0].live.center.z), toMillimeters(before.live.center.z));
    EXPECT_EQ(toMillimeters(deployables[0].spawn.half_extents.x),
              toMillimeters(before.spawn.half_extents.x));
    EXPECT_EQ(toMillimeters(deployables[0].spawn.half_extents.y),
              toMillimeters(before.spawn.half_extents.y));
    EXPECT_EQ(toMillimeters(deployables[0].spawn.half_extents.z),
              toMillimeters(before.spawn.half_extents.z));
}

// A point further than `radius_mm` from every point of the box takes no
// damage at all.
TEST(ApplyExplosionForceTest, DeployableBeyondTheBlastRadiusTakesNoDamage) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;

    std::vector<DeployableState> deployables = {makeWideDeployable(50'000.0, 500.0)};  // far away
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> projectiles;
    std::vector<DeployableDamageEvent> deployable_damage;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 300.0, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &projectiles, /*damage_out=*/nullptr,
                        /*friendly_fire=*/false, &deployables, &deployable_damage);

    EXPECT_TRUE(deployable_damage.empty());
    EXPECT_EQ(deployables[0].live.hitpoints, 100);
}

// The deployable's own team_id decides via damageLands, same as an agent
// target's team.
TEST(ApplyExplosionForceTest, DeployableSameTeamSuppressedUnlessFriendlyFireIsOn) {
    auto const hitpoints_after = [](std::uint8_t source_team, std::uint8_t deployable_team,
                                    bool friendly_fire) {
        Explosion explosion;
        explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;

        DeployableState d = makeWideDeployable(0.0, 500.0);
        d.spawn.team_id = deployable_team;
        std::vector<DeployableState> deployables = {d};
        PlayerState source = freshAgent();
        source.spawn.agent_id = 1;
        source.spawn.team_id = source_team;
        source.live.body.position =
            Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far, uninvolved
        std::vector<PlayerState> agents = {source};
        std::vector<ProjectileState> projectiles;
        applyExplosionForce(explosion, 0.0 * kg * mm / s, 300.0, /*source_owner=*/1, source_team,
                            &agents, &projectiles, /*damage_out=*/nullptr, friendly_fire,
                            &deployables);
        return deployables[0].live.hitpoints;
    };

    EXPECT_EQ(hitpoints_after(2, 2, /*friendly_fire=*/false), 100);
    EXPECT_LT(hitpoints_after(2, 2, /*friendly_fire=*/true), 100);
    EXPECT_LT(hitpoints_after(2, 3, /*friendly_fire=*/false), 100);
    EXPECT_LT(hitpoints_after(2, 0, /*friendly_fire=*/false), 100);
}

// The load-bearing case: a rocket/disc jump is self-damage, never friendly
// fire, so it lands with friendly fire off -- on a team or not.
TEST(FriendlyFireTest, SelfDamageStillLandsWithFriendlyFireOff) {
    EXPECT_EQ(blastBetween(2, 2, /*friendly_fire=*/false).firer_shield,
              k_shield_max_hitpoints - 200);
    EXPECT_EQ(blastBetween(0, 0, /*friendly_fire=*/false).firer_shield,
              k_shield_max_hitpoints - 200);
}

// Regression: a blast at patch height 0.3 m beside the patch's +x face of a
// free flag pushes it away (-x), not down toward its pole base.
TEST(ApplyExplosionForceTest, BlastBesideAFlyingFlagsPatchPushesItAwayNotDown) {
    constexpr MomentumF64 k_peak_impulse = 1'000'000.0 * kg * mm / s;
    Explosion explosion;
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    double const patch_half_mm = toMillimetersF64(k_flag_patch_mm) / 2.0;
    double const patch_mid_z_mm = toMillimetersF64(k_flag_pole_height_mm) - patch_half_mm;
    explosion.position =
        Vec3Point<ExactLength>{static_cast<Millimeters>(std::llround(patch_half_mm + 300.0)) * mm,
                               0 * mm, static_cast<Millimeters>(std::llround(patch_mid_z_mm)) * mm};

    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = weapon::WeaponType::k_flag_throw;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    double const body_radius_mm =
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm);
    projectiles[0].live.position = Vec3Point<ExactLength>{
        0 * mm, 0 * mm, static_cast<Millimeters>(std::llround(body_radius_mm)) * mm};

    applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);

    Vec3d const v = toVec3d(projectiles[0].live.velocity);
    double const horizontal = std::hypot(v.x, v.y);
    EXPECT_LT(v.x, 0.0);
    EXPECT_GT(-v.x, std::abs(v.y));
    EXPECT_LT(std::abs(v.z), 0.25 * horizontal);
}

// --- one falloff, per-suit relations ----------------------

namespace {

constexpr std::array<suit::SuitType, 3> k_all_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

Explosion blastAtOrigin(weapon::WeaponType w) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = w;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);
    return explosion;
}

PlayerState agentOf(suit::SuitType suit, double x_mm, std::int32_t energy) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.vitals.energy = energy;
    state.live.vitals.armor = suit::describe(suit).armor;
    state.live.vitals.shield = k_shield_max_hitpoints;
    state.live.body.position =
        Vec3Point<ExactLength>{static_cast<Millimeters>(std::llround(x_mm)) * mm, 0 * mm, 0 * mm};
    return state;
}

struct BlastOutcome {
    double delta_v_mm_s = 0.0;
    std::int32_t hitpoints_lost = 0;
    NanosecondI64 overcharge = 0 * ns;
};

BlastOutcome blastOn(weapon::WeaponType w, suit::SuitType suit, double x_mm,
                     std::int32_t energy = 0) {
    Explosion const explosion = blastAtOrigin(w);
    auto const yield = yieldPropertiesForWeapon(w);
    PlayerState const before = agentOf(suit, x_mm, energy);
    std::vector<PlayerState> agents = {before};
    std::vector<ProjectileState> projectiles;
    applyExplosionForce(explosion, yield.explosion_peak_impulse, yield.explosion_blast_yield,
                        /*source_owner=*/0, /*source_team=*/0, &agents, &projectiles);
    PlayerState const& after = agents[0];
    return BlastOutcome{length(toVec3d(after.live.body.velocity)),
                        (before.live.vitals.shield + before.live.vitals.armor) -
                            (after.live.vitals.shield + after.live.vitals.armor),
                        after.live.vitals.overcharge_remaining_ns};
}

}  // namespace

TEST(ExplosionFalloffTest, FullToHalfTheRadiusLinearToTheRadiusZeroBeyond) {
    Explosion const explosion = blastAtOrigin(weapon::WeaponType::k_disc_launcher_s);
    double const r = toMillimetersF64(explosionRadius(explosion));
    auto const f = [&](double d) { return explosionFalloff(explosion, Vec3d{d, 0.0, 0.0}); };
    EXPECT_DOUBLE_EQ(f(0.0), 1.0);
    EXPECT_DOUBLE_EQ(f(0.25 * r), 1.0);
    EXPECT_DOUBLE_EQ(f(0.5 * r), 1.0);
    EXPECT_NEAR(f(0.75 * r), 0.5, 1e-9);
    EXPECT_DOUBLE_EQ(f(r), 0.0);
    EXPECT_DOUBLE_EQ(f(2.0 * r), 0.0);
    double last = f(0.5 * r);
    for (int i = 1; i < 20; ++i) {
        double const now = f(r * (0.5 + 0.5 * i / 20.0));
        EXPECT_LT(now, last) << i;
        last = now;
    }
}

// For an explosive row: at each falloff band every suit's velocity changes by f·P/mass and
// loses llround(f·blastCentreHitpoints), its shield taking its part whole and what overflows paying
// that suit's armor damage reduction.
TEST(ApplyExplosionForceTest, EverySuitGetsFalloffTimesPushOverMassAndCentreHitpoints) {
    weapon::WeaponType const w = weapon::WeaponType::k_disc_launcher_m;
    double const r = toMillimetersF64(explosionRadius(blastAtOrigin(w)));
    MomentumF64 const peak = yieldPropertiesForWeapon(w).explosion_peak_impulse;
    for (double const frac : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        double const d = frac * r;
        double const f = explosionFalloff(blastAtOrigin(w), Vec3d{d, 0.0, 0.0});
        for (suit::SuitType const suit : k_all_suits) {
            BlastOutcome const got = blastOn(w, suit, d);
            EXPECT_NEAR(got.delta_v_mm_s,
                        f * (peak / suit::describe(suit).mass).numerical_value_in(mm / s), 1.0)
                << "suit " << static_cast<int>(suit) << " at " << frac << "R";
            std::int64_t const demand = std::llround(f * blastCentreHitpoints(w));
            std::int64_t const overflow =
                std::max<std::int64_t>(0, demand - k_shield_max_hitpoints);
            std::int64_t const armor_loss =
                std::max<std::int64_t>(0, overflow - suit::describe(suit).armor_damage_reduction);
            EXPECT_EQ(got.hitpoints_lost, demand - overflow + armor_loss)
                << "suit " << static_cast<int>(suit) << " at " << frac << "R";
        }
    }
}

TEST(ApplyExplosionForceTest, VelocityChangesOfTwoSuitsAreInTheInverseMassRatio) {
    weapon::WeaponType const w = weapon::WeaponType::k_grenade_launcher_l;
    double const d = 0.25 * toMillimetersF64(explosionRadius(blastAtOrigin(w)));
    double const light_dv = blastOn(w, suit::SuitType::k_light, d).delta_v_mm_s;
    double const heavy_dv = blastOn(w, suit::SuitType::k_heavy, d).delta_v_mm_s;
    double const mass_ratio = (suit::describe(suit::SuitType::k_light).mass /
                               suit::describe(suit::SuitType::k_heavy).mass)
                                  .numerical_value_in(mp_units::one);
    ASSERT_GT(light_dv, 0.0);
    EXPECT_NEAR(heavy_dv, light_dv * mass_ratio, 2.0);
}

// An impulse payload deals only blunt damage, so its hitpoints equal the blunt hitpoints of the
// momentum the agent actually received.
TEST(ApplyExplosionForceTest, ImpulseBlastHitpointsAreTheBluntHitpointsOfTheReceivedMomentum) {
    weapon::WeaponType const w = weapon::WeaponType::k_grenade_bouncy_impulse;
    double const r = toMillimetersF64(explosionRadius(blastAtOrigin(w)));
    for (suit::SuitType const suit : k_all_suits) {
        for (double const frac : {0.0, 0.6, 0.8}) {
            BlastOutcome const got = blastOn(w, suit, frac * r);
            MomentumF64 const received{suit::describe(suit).mass * got.delta_v_mm_s * mm / s};
            EXPECT_NEAR(got.hitpoints_lost, std::llround(bluntHitpoints(received)), 1)
                << "suit " << static_cast<int>(suit) << " at " << frac << "R";
        }
    }
}

TEST(ApplyExplosionForceTest, ShockBlastDemandsItsPushTermPlusShockHitpointsAndOvercharges) {
    weapon::WeaponType const w = weapon::WeaponType::k_grenade_sticky_shock;
    constexpr std::int32_t k_energy = 800;
    double const r = toMillimetersF64(explosionRadius(blastAtOrigin(w)));
    MomentumF64 const peak = yieldPropertiesForWeapon(w).explosion_peak_impulse;
    for (double const frac : {0.0, 0.5, 0.75}) {
        double const d = frac * r;
        double const f = explosionFalloff(blastAtOrigin(w), Vec3d{d, 0.0, 0.0});
        for (suit::SuitType const suit : k_all_suits) {
            BlastOutcome const got = blastOn(w, suit, d, k_energy);
            EXPECT_EQ(got.hitpoints_lost,
                      std::llround(f * bluntHitpoints(peak) + shockHitpoints(k_energy, f)))
                << "suit " << static_cast<int>(suit) << " at " << frac << "R";
            EXPECT_EQ(got.overcharge, k_overcharge_ns);
        }
    }
}

// Deployables take llround(f_nearest·blastCentreHitpoints) for every payload, shock included.
TEST(ApplyExplosionForceTest, DeployableTakesFalloffTimesBlastCentreForEveryPayload) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_grenade_bouncy_explosive,
          weapon::WeaponType::k_grenade_bouncy_impulse, weapon::WeaponType::k_grenade_bouncy_shock,
          weapon::WeaponType::k_disc_launcher_s}) {
        Explosion const explosion = blastAtOrigin(w);
        double const r = toMillimetersF64(explosionRadius(explosion));
        auto const yield = yieldPropertiesForWeapon(w);
        for (double const near_face : {0.25, 0.75}) {
            double const half_x = 500.0;
            std::vector<DeployableState> deployables = {
                makeWideDeployable(near_face * r + half_x, half_x)};
            deployables[0].live.hitpoints = 100'000;
            deployables[0].spawn.hitpoints_max = 100'000;
            std::vector<PlayerState> agents;
            std::vector<ProjectileState> projectiles;
            std::vector<DeployableDamageEvent> events;
            applyExplosionForce(explosion, yield.explosion_peak_impulse,
                                yield.explosion_blast_yield, 0, 0, &agents, &projectiles, nullptr,
                                false, &deployables, &events);
            double const f = explosionFalloff(explosion, Vec3d{near_face * r, 0.0, 0.0});
            EXPECT_EQ(100'000 - deployables[0].live.hitpoints,
                      std::llround(f * blastCentreHitpoints(w)))
                << static_cast<int>(w) << " near face at " << near_face << "R";
        }
    }
}

// Every non-shock row, read through yieldPropertiesForWeapon as stepWorld does: at the centre and
// one millimetre inside half the radius (falloff 1) every suit gains peak / mass and is demanded
// llround(bluntHitpoints(peak) + yield), shield first, the overflow paying the armor reduction
// (capped at the suit's whole pool);
// at the radius nothing.
TEST(ApplyExplosionForceTest,
     EveryNonShockRowDealsPushPartPlusYieldInsideHalfTheRadiusNothingAtIt) {
    for (auto const& e : weapon::k_explosion_extensions) {
        weapon::WeaponType const w = e.key;
        if (weapon::describe(w).payload == weapon::PayloadType::k_shock) continue;
        double const r = toMillimetersF64(explosionRadius(blastAtOrigin(w)));
        MomentumF64 const peak = yieldPropertiesForWeapon(w).explosion_peak_impulse;
        std::int64_t const demand =
            std::llround(bluntHitpoints(peak) + yieldPropertiesForWeapon(w).explosion_blast_yield);
        for (double const d : {0.0, std::floor(0.5 * r) - 1.0}) {
            for (suit::SuitType const suit : k_all_suits) {
                BlastOutcome const got = blastOn(w, suit, d);
                EXPECT_NEAR(got.delta_v_mm_s,
                            (peak / suit::describe(suit).mass).numerical_value_in(mm / s), 1.0)
                    << static_cast<int>(w) << " suit " << static_cast<int>(suit) << " at " << d;
                std::int64_t const overflow =
                    std::max<std::int64_t>(0, demand - k_shield_max_hitpoints);
                std::int64_t const armor_loss = std::max<std::int64_t>(
                    0, overflow - suit::describe(suit).armor_damage_reduction);
                // A blast larger than the suit's whole pool removes the pool (a kill).
                std::int64_t const pool = k_shield_max_hitpoints + suit::describe(suit).armor;
                EXPECT_EQ(got.hitpoints_lost, std::min(pool, demand - overflow + armor_loss))
                    << static_cast<int>(w) << " suit " << static_cast<int>(suit) << " at " << d;
            }
        }
        BlastOutcome const edge = blastOn(w, suit::SuitType::k_light, r);
        EXPECT_EQ(edge.hitpoints_lost, 0) << static_cast<int>(w);
        EXPECT_EQ(edge.delta_v_mm_s, 0.0) << static_cast<int>(w);
    }
}

TEST(ApplyExplosionForceTest, EveryShockRowAtTheCentreDealsItsPushPartPlusFullShockHitpoints) {
    constexpr std::int32_t k_energy = 800;
    for (auto const& e : weapon::k_explosion_extensions) {
        weapon::WeaponType const w = e.key;
        if (weapon::describe(w).payload != weapon::PayloadType::k_shock) continue;
        MomentumF64 const peak = yieldPropertiesForWeapon(w).explosion_peak_impulse;
        BlastOutcome const got = blastOn(w, suit::SuitType::k_heavy, 0.0, k_energy);
        EXPECT_EQ(got.hitpoints_lost,
                  std::llround(bluntHitpoints(peak) + shockHitpoints(k_energy, 1.0)))
            << static_cast<int>(w);
    }
}

TEST(ApplyExplosionForceTest, AFreeProjectileAtHalfTheRadiusGetsTheFullPush) {
    weapon::WeaponType const w = weapon::WeaponType::k_disc_launcher_s;
    Explosion const explosion = blastAtOrigin(w);
    double const r = toMillimetersF64(explosionRadius(explosion));
    MomentumF64 const peak = yieldPropertiesForWeapon(w).explosion_peak_impulse;
    auto const pushed_at = [&](double d) {
        std::vector<ProjectileState> projectiles(1);
        projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_ball);
        projectiles[0].live.motion = ProjectileMotion::k_free;
        projectiles[0].live.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(std::llround(d)) * mm, 0 * mm, 0 * mm};
        std::vector<PlayerState> agents;
        applyExplosionForce(explosion, peak, 0.0, 0, 0, &agents, &projectiles);
        return length(toVec3d(projectiles[0].live.velocity));
    };
    double const near_centre = pushed_at(0.1 * r);
    ASSERT_GT(near_centre, 0.0);
    EXPECT_NEAR(pushed_at(0.5 * r), near_centre, 1.0);
    EXPECT_LT(pushed_at(0.75 * r), near_centre);
}

TEST(ApplyExplosionForceTest, ARoundFlaggedToDespawnKeepsItsVelocityWhileItsTwinIsPushed) {
    weapon::WeaponType const w = weapon::WeaponType::k_disc_launcher_s;
    Explosion const explosion = blastAtOrigin(w);
    double const r = toMillimetersF64(explosionRadius(explosion));
    MomentumF64 const peak = yieldPropertiesForWeapon(w).explosion_peak_impulse;
    Vec3<ExactSpeed> const flight{12'000 * mm / s, -3'000 * mm / s, -4'000 * mm / s};
    std::vector<ProjectileState> projectiles(2);
    for (ProjectileState& p : projectiles) {
        p.spawn.weapon = w;
        p.live.motion = ProjectileMotion::k_free;
        p.live.position = Vec3Point<ExactLength>{
            static_cast<Millimeters>(std::llround(0.1 * r)) * mm, 0 * mm, 0 * mm};
        p.live.velocity = flight;
    }
    projectiles[0].live.should_despawn = true;
    std::vector<PlayerState> agents;
    applyExplosionForce(explosion, peak, 0.0, 0, 0, &agents, &projectiles);

    EXPECT_EQ(projectiles[0].live.velocity.x, flight.x);
    EXPECT_EQ(projectiles[0].live.velocity.y, flight.y);
    EXPECT_EQ(projectiles[0].live.velocity.z, flight.z);
    EXPECT_GT(projectiles[1].live.velocity.x, flight.x);
}

TEST(ApplyExplosionForceTest, TheBurstingRoundAtTheBlastCentreKeepsItsPreBurstVelocity) {
    weapon::WeaponType const w = weapon::WeaponType::k_disc_launcher_s;
    Explosion const explosion = blastAtOrigin(w);
    MomentumF64 const peak = yieldPropertiesForWeapon(w).explosion_peak_impulse;
    Vec3<ExactSpeed> const flight{0 * mm / s, 20'000 * mm / s, -9'000 * mm / s};
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = w;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = explosion.position;
    projectiles[0].live.velocity = flight;
    projectiles[0].live.should_despawn = true;
    std::vector<PlayerState> agents;
    applyExplosionForce(explosion, peak, 0.0, 0, 0, &agents, &projectiles);

    EXPECT_EQ(projectiles[0].live.velocity.x, flight.x);
    EXPECT_EQ(projectiles[0].live.velocity.y, flight.y);
    EXPECT_EQ(projectiles[0].live.velocity.z, flight.z);
}

// DamageEvent::shield_blocked: a blast on a target whose shield is already 0 lands on armor only
// and is not a block.
TEST(ApplyExplosionForceTest, ABlastOnAnEmptyShieldIsNotABlock) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_mortar;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);
    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};
    ego.live.vitals.shield = 0;
    std::vector<DamageEvent> const damage =
        applyExplosionForceToEgoWithEvents(explosion, 0.0 * kg * mm / s, 200.0, ego);
    ASSERT_EQ(damage.size(), 1u);
    EXPECT_FALSE(damage[0].shield_blocked);
}

// DamageEvent::shield_blocked: a spawn-held target takes no damage, so a blast reports no block
// and no source yaw for it.
TEST(ApplyExplosionForceTest, ASpawnHeldTargetReportsNoBlockAndNoYaw) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_mortar;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);
    PlayerState ego = freshAgent();
    ego.live.body.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};
    ego.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    std::vector<DamageEvent> const damage =
        applyExplosionForceToEgoWithEvents(explosion, 0.0 * kg * mm / s, 200.0, ego);
    for (DamageEvent const& d : damage) {
        EXPECT_FALSE(d.shield_blocked);
        EXPECT_FALSE(d.source_yaw.has_value());
    }
}

}  // namespace unbound
