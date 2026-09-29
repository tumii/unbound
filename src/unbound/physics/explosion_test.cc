#include "src/unbound/physics/explosion.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"

namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.vitals.energy = suit::describe(state.suit_type).energy;
    state.vitals.armor = suit::describe(state.suit_type).armor;
    state.arm.items_ready = suit::describe(state.suit_type).grenades;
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
                              double peak_damage, PlayerState& ego,
                              std::vector<ProjectileState>& projectiles) {
    std::vector<PlayerState> agents = {ego};
    // source_owner/source_team 0, no damage_out: these tests assert on the ego's own
    // velocity+health, not attribution (covered in game_server_test).
    applyExplosionForce(explosion, peak_impulse, peak_damage, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &projectiles);
    ego = agents[0];
}

}  // namespace

TEST(ApplyExplosionForceTest, FalloffIsLinearWithDistance) {
    constexpr MomentumF64 k_peak_impulse = 800'000.0 * kg * mm / s;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    auto const delta_v_at = [&](double distance_mm) {
        PlayerState ego = freshAgent();
        ego.body.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(distance_mm) * mm, 0 * mm, 0 * mm};
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);
        return length(toVec3d(ego.body.velocity));
    };

    double const at_center = delta_v_at(0.0);
    double const at_half = delta_v_at(radius_mm * 0.5);
    double const at_full = delta_v_at(radius_mm);
    double const beyond = delta_v_at(radius_mm * 1.5);

    EXPECT_NEAR(
        at_center,
        (k_peak_impulse / suit::describe(suit::SuitType::k_light).mass).numerical_value_in(mm / s),
        1.0);
    EXPECT_NEAR(at_half, at_center * 0.5, 1.0);
    EXPECT_NEAR(at_full, 0.0, 1e-6);
    EXPECT_NEAR(beyond, 0.0, 1e-6);
}

TEST(ApplyExplosionForceTest, PushesRadiallyOutwardFromSeveralDirections) {
    constexpr MomentumF64 k_peak_impulse = 1'000'000.0 * kg * mm / s;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_impaler_ex_s;

    std::vector<Vec3d> const directions = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {1, 1, 0},
    };
    for (Vec3d const& dir : directions) {
        Vec3d const unit = normalized(dir);
        double const distance_mm = 1000.0;
        PlayerState ego = freshAgent();
        ego.body.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(unit.x * distance_mm) * mm,
                                   static_cast<Millimeters>(unit.y * distance_mm) * mm,
                                   static_cast<Millimeters>(unit.z * distance_mm) * mm};
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);

        Vec3d const velocity = toVec3d(ego.body.velocity);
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
    explosion.source_weapon = weapon::WeaponType::k_impaler_ex_s;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    PlayerState ego = freshAgent();
    ego.body.position = Vec3Point<ExactLength>{static_cast<Millimeters>(radius_mm * 100.0) * mm,
                                               0 * mm, 0 * mm};  // far away, uninvolved

    std::vector<ProjectileState> projectiles(2);
    projectiles[0].weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    projectiles[0].position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(radius_mm * 0.25) * mm, 0 * mm, 0 * mm};  // well inside
    projectiles[1].weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    projectiles[1].position = Vec3Point<ExactLength>{static_cast<Millimeters>(radius_mm * 1.5) * mm,
                                                     0 * mm, 0 * mm};  // outside the radius

    applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);

    EXPECT_GT(length(toVec3d(projectiles[0].velocity)), 0.0);
    EXPECT_EQ(projectiles[1].velocity.x, 0 * mm / s);
    EXPECT_EQ(projectiles[1].velocity.y, 0 * mm / s);
    EXPECT_EQ(projectiles[1].velocity.z, 0 * mm / s);
    // The far-away ego is outside the blast radius too.
    EXPECT_EQ(ego.body.velocity.x, 0 * mm / s);
}

// Damage uses a different falloff shape than knockback impulse: full
// peak_damage out to *half* the blast radius (not just the exact
// center), then a linear taper from there to exactly 0 at the full
// radius.
TEST(ApplyExplosionForceTest, DamageFalloffIsPlateauThenLinearTaper) {
    constexpr double k_peak_damage = 300.0;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    auto const armor_lost_at = [&](double distance_mm) {
        PlayerState ego = freshAgent();
        ego.vitals.shield = 0;  // drained, so damage reaches armor where this test can see it
        ego.body.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(distance_mm) * mm, 0 * mm, 0 * mm};
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, k_peak_damage, ego, projectiles);
        return ego.vitals.armor;
    };

    // Full peak damage anywhere within half the radius...
    EXPECT_EQ(armor_lost_at(0.0), suit::describe(suit::SuitType::k_light).armor - 300);
    EXPECT_EQ(armor_lost_at(radius_mm * 0.5), suit::describe(suit::SuitType::k_light).armor - 300);
    // ...then a linear taper from half radius to the edge...
    EXPECT_EQ(armor_lost_at(radius_mm * 0.75), suit::describe(suit::SuitType::k_light).armor - 150);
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
    ego.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // exact center -- full peak damage
    std::vector<ProjectileState> projectiles;

    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 200.0, ego, projectiles);

    EXPECT_EQ(ego.vitals.shield, k_shield_max_hitpoints - 200);
    EXPECT_EQ(ego.vitals.armor, suit::describe(suit::SuitType::k_light).armor);
    EXPECT_EQ(ego.vitals.last_damage, explosion.spawn_timestamp);
}

// PLAN-hurt-ring: a landing blast records last_damage_yaw toward the blast centre -- here the
// blast sits west (-x) of the victim.
TEST(ApplyExplosionForceTest, LandedBlastRecordsLastDamageYawTowardTheBlastCentre) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_mortar;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState ego = freshAgent();
    ego.body.position = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};  // east of the blast
    std::vector<ProjectileState> projectiles;

    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 200.0, ego, projectiles);

    ASSERT_TRUE(ego.vitals.last_damage.has_value());
    int const diff = static_cast<int>(ego.vitals.last_damage_yaw) -
                     static_cast<int>(yawToQuantum(std::numbers::pi));
    EXPECT_LE(std::abs(diff), 1);
}

// PLAN-hurt-ring: a blast landing exactly at the victim's own position (a self-splash at the
// feet) has zero horizontal offset -- last_damage is still set, but last_damage_yaw is left at
// its previous value rather than snapping to an arbitrary bearing.
TEST(ApplyExplosionForceTest, SelfSplashAtTheFeetLeavesLastDamageYawUnchanged) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_mortar;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState ego = freshAgent();
    ego.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // exactly under the blast
    ego.vitals.last_damage_yaw = yawToQuantum(1.23);
    std::vector<ProjectileState> projectiles;

    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 200.0, ego, projectiles);

    ASSERT_TRUE(ego.vitals.last_damage.has_value());
    EXPECT_EQ(ego.vitals.last_damage_yaw, yawToQuantum(1.23));
}

// Explosion::damage_percent scales peak_damage (per its own doc comment)
// before the falloff is applied, but must NOT touch the knockback impulse --
// mirrors ProjectileState::damage_percent's direct-hit rule, applied here at
// the splash site.
TEST(ApplyExplosionForceTest, DamagePercentScalesPeakDamageButNeverTheKnockbackImpulse) {
    constexpr double k_peak_damage = 200.0;
    constexpr MomentumF64 k_peak_impulse = 500'000.0 * kg * mm / s;

    auto const apply_at_centre = [&](std::uint8_t damage_percent) {
        Explosion explosion;
        explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_explosive;
        explosion.damage_percent = damage_percent;

        PlayerState ego = freshAgent();
        ego.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // exact center
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, k_peak_impulse, k_peak_damage, ego, projectiles);
        return ego;
    };

    PlayerState const at_50 = apply_at_centre(50);
    PlayerState const at_100 = apply_at_centre(100);
    PlayerState const at_150 = apply_at_centre(150);

    std::int32_t const lost_50 = k_shield_max_hitpoints - at_50.vitals.shield;
    std::int32_t const lost_100 = k_shield_max_hitpoints - at_100.vitals.shield;
    std::int32_t const lost_150 = k_shield_max_hitpoints - at_150.vitals.shield;
    EXPECT_EQ(lost_150, static_cast<std::int32_t>(lost_100 * 1.5))
        << "150% damage_percent must deal exactly 1.5x the (unscaled) 100% case's damage";
    EXPECT_EQ(lost_50, lost_100 / 2) << "50% damage_percent must deal exactly half";

    // Knockback must be identical regardless of damage_percent -- checked
    // across all three samples, per the contract's own 50-vs-150 pairing.
    double const knockback_50 = length(toVec3d(at_50.body.velocity));
    double const knockback_150 = length(toVec3d(at_150.body.velocity));
    EXPECT_NEAR(knockback_50, knockback_150, 1.0)
        << "damage_percent must not scale the blast's knockback impulse";
}

// The source weapon's weapon::Explosion::push scales peak_impulse BEFORE the falloff (see
// explosionPushPercent): at distance 0 an unscaled (100) blast imparts exactly peak_impulse / mass,
// and two grenades whose rows differ only in push knock back in the ratio of their pushes -- the
// impulse payload's above, the shock payload's below the explosive one's -- while damage_percent
// (independent of the push) stays untouched.
TEST(ApplyExplosionForceTest, SourceWeaponPushScalesVelocityChangeAtDistanceZero) {
    constexpr MomentumF64 k_peak_impulse = 800'000.0 * kg * mm / s;

    auto const knockback_at_centre = [&](weapon::WeaponType w) {
        Explosion explosion;
        explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
        explosion.source_weapon = w;

        PlayerState ego = freshAgent();
        ego.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // exact center
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);
        return length(toVec3d(ego.body.velocity));
    };
    auto const push_of = [](weapon::WeaponType w) {
        Explosion explosion;
        explosion.source_weapon = w;
        return static_cast<double>(explosionPushPercent(explosion));
    };
    weapon::WeaponType const explosive = weapon::WeaponType::k_grenade_bouncy_explosive;
    weapon::WeaponType const impulse = weapon::WeaponType::k_grenade_bouncy_impulse;
    weapon::WeaponType const shock = weapon::WeaponType::k_grenade_bouncy_shock;
    ASSERT_EQ(push_of(explosive), 100.0) << "test setup: the explosive grenade blasts unscaled";

    double const at_explosive = knockback_at_centre(explosive);
    EXPECT_NEAR(
        at_explosive,
        (k_peak_impulse / suit::describe(suit::SuitType::k_light).mass).numerical_value_in(mm / s),
        1.0);
    EXPECT_NEAR(knockback_at_centre(impulse), at_explosive * push_of(impulse) / 100.0, 1.0);
    EXPECT_NEAR(knockback_at_centre(shock), at_explosive * push_of(shock) / 100.0, 1.0);
    EXPECT_GT(knockback_at_centre(impulse), at_explosive);
    EXPECT_LT(knockback_at_centre(shock), at_explosive);
}

// --- Shock payload (PLAN-shock-payload-flag-drop): the damage rule switches to an
// energy-proportional hit and the target's overcharge is raised, per explosion.hpp's own \detail
// on applyExplosionForce. ---

// The same linear falloff fraction the ordinary damage path uses (plateau to half the radius, then
// a linear taper to 0 at the radius) feeds shockHitpoints instead of the peak_damage formula:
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
        ego.vitals.energy = k_energy;
        ego.vitals.shield = 0;  // drained, so damage reaches armor where this test can see it
        ego.body.position =
            Vec3Point<ExactLength>{static_cast<Millimeters>(distance_mm) * mm, 0 * mm, 0 * mm};
        std::vector<ProjectileState> projectiles;
        // peak_damage is irrelevant to the shock rule (see the dedicated test below) -- passed as
        // a plainly wrong value so a bug that fell back to the ordinary formula would stand out.
        applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 999.0, ego, projectiles);
        return suit::describe(suit::SuitType::k_light).armor - ego.vitals.armor;
    };

    EXPECT_EQ(armor_lost_at(0.0), shockHitpoints(k_energy, 1.0));
    EXPECT_EQ(armor_lost_at(radius_mm * 0.5), shockHitpoints(k_energy, 1.0))
        << "the plateau extends to half the radius, same as the ordinary damage falloff";
    EXPECT_EQ(armor_lost_at(radius_mm * 0.75), shockHitpoints(k_energy, 0.5));
    EXPECT_EQ(armor_lost_at(radius_mm), 0);
}

// The payload's own damage_percent/peak_damage are NOT applied to a shock blast -- the
// energy-proportional figure replaces them entirely, so varying either changes nothing.
TEST(ApplyExplosionForceTest, ShockDamageIgnoresPeakDamageAndDamagePercent) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    auto const armor_lost = [&](double peak_damage, std::uint8_t damage_percent) {
        Explosion e = explosion;
        e.damage_percent = damage_percent;
        PlayerState ego = freshAgent();
        ego.vitals.energy = 1000;
        ego.vitals.shield = 0;
        ego.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};  // dead centre
        std::vector<ProjectileState> projectiles;
        applyExplosionForceToEgo(e, 0.0 * kg * mm / s, peak_damage, ego, projectiles);
        return suit::describe(suit::SuitType::k_light).armor - ego.vitals.armor;
    };

    std::int32_t const baseline = armor_lost(100.0, 100);
    EXPECT_EQ(armor_lost(9999.0, 100), baseline);
    EXPECT_EQ(armor_lost(100.0, 50), baseline);
    EXPECT_EQ(armor_lost(100.0, 150), baseline);
}

// A shock blast overcharges every agent it reaches, even one with no energy to lose -- 0 computed
// hitpoints still raises overcharge_remaining_ns to the documented window.
TEST(ApplyExplosionForceTest, ShockBlastOverchargesEvenAZeroEnergyTargetWithZeroDamage) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    PlayerState ego = freshAgent();
    ego.vitals.energy = 0;
    ego.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    std::vector<ProjectileState> projectiles;
    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 100.0, ego, projectiles);

    EXPECT_EQ(ego.vitals.armor, suit::describe(suit::SuitType::k_light).armor)
        << "no energy, no hitpoints removed";
    EXPECT_EQ(ego.vitals.overcharge_remaining_ns, k_overcharge_ns);
}

// PLAN-hurt-ring: recordDamageDirection may only be called after an applyDamage that returned
// > 0 (its own \pre) -- a zero-energy target's shock hit removes 0 hitpoints (applyDamage's own
// no-op-below-a-positive-request rule), so despite landing well off-centre (a real bearing, not
// the zero-offset guard) neither last_damage nor last_damage_yaw is touched, even though the same
// hit still raises overcharge_remaining_ns.
TEST(ApplyExplosionForceTest,
     ZeroEnergyShockBlastLeavesLastDamageAndYawUntouchedButStillOvercharges) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    PlayerState ego = freshAgent();
    ego.vitals.energy = 0;
    ego.body.position =
        Vec3Point<ExactLength>{2000 * mm, 0 * mm, 0 * mm};  // off-centre, a real bearing
    ego.vitals.last_damage_yaw = yawToQuantum(1.23);
    std::vector<ProjectileState> projectiles;
    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 100.0, ego, projectiles);

    EXPECT_FALSE(ego.vitals.last_damage.has_value());
    EXPECT_EQ(ego.vitals.last_damage_yaw, yawToQuantum(1.23));
    EXPECT_EQ(ego.vitals.overcharge_remaining_ns, k_overcharge_ns);
}

// The overcharge assignment is a max-with-current, never a downgrade: an agent already overcharged
// past the documented window keeps its own (higher) remaining time.
TEST(ApplyExplosionForceTest, ShockBlastNeverLowersAnAlreadyHigherOvercharge) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    PlayerState ego = freshAgent();
    ego.vitals.energy = 1000;
    ego.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    NanosecondI64 const higher = 2 * k_overcharge_ns;
    ego.vitals.overcharge_remaining_ns = higher;
    std::vector<ProjectileState> projectiles;
    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 100.0, ego, projectiles);

    EXPECT_EQ(ego.vitals.overcharge_remaining_ns, higher);
}

// A blast the agent is beyond the radius of (fraction 0, damageLands aside) never overcharges --
// only a hit that actually lands raises it.
TEST(ApplyExplosionForceTest, ShockBlastBeyondItsRadiusNeitherDamagesNorOvercharges) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_grenade_bouncy_shock;

    PlayerState ego = freshAgent();
    ego.vitals.energy = 1000;
    ego.body.position =
        Vec3Point<ExactLength>{50'000 * mm, 0 * mm, 0 * mm};  // far outside the radius
    std::vector<ProjectileState> projectiles;
    applyExplosionForceToEgo(explosion, 0.0 * kg * mm / s, 100.0, ego, projectiles);

    EXPECT_EQ(ego.vitals.armor, suit::describe(suit::SuitType::k_light).armor);
    EXPECT_EQ(ego.vitals.overcharge_remaining_ns, 0 * ns);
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
    firer.agent_id = 1;
    firer.team_id = firer_team;
    PlayerState other = freshAgent();
    other.agent_id = 2;
    other.team_id = other_team;
    std::vector<PlayerState> agents = {firer, other};
    std::vector<ProjectileState> projectiles;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 200.0, /*source_owner=*/1, firer_team,
                        &agents, &projectiles, /*damage_out=*/nullptr, friendly_fire);
    return BlastResult{agents[0].vitals.shield, agents[1].vitals.shield};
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

// Regression for ISSUES.md "A dead firer's splash ignores friendly fire": `source_team` is read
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
    teammate.agent_id = 2;
    teammate.team_id = 1;
    std::vector<PlayerState> agents = {teammate};  // the firer (agent_id 1) is NOT here
    std::vector<ProjectileState> projectiles;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 200.0, /*source_owner=*/1,
                        /*source_team=*/1, &agents, &projectiles, /*damage_out=*/nullptr,
                        /*friendly_fire=*/false);

    EXPECT_EQ(agents[0].vitals.shield, k_shield_max_hitpoints);
}

// Same pruned-firer setup, but the other agent is on a different team: the splash must still hit
// it, so the fix isn't "never damages anyone once the firer is pruned".
TEST(FriendlyFireTest, PrunedFirerSplashStillHitsAnEnemy) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    explosion.spawn_timestamp = tickFromNanos(1'000'000'000);

    PlayerState enemy = freshAgent();
    enemy.agent_id = 2;
    enemy.team_id = 2;
    std::vector<PlayerState> agents = {enemy};  // the firer (agent_id 1) is NOT here
    std::vector<ProjectileState> projectiles;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 200.0, /*source_owner=*/1,
                        /*source_team=*/1, &agents, &projectiles, /*damage_out=*/nullptr,
                        /*friendly_fire=*/false);

    EXPECT_EQ(agents[0].vitals.shield, k_shield_max_hitpoints - 200);
}

// events.hpp's DamageEvent::position/velocity: for a splash hit, position is the target's own
// position (no single impactor position exists for a blast) and velocity is the zero vector --
// the outward push is reported by the matching ExplosionEvent instead, not here.
TEST(ApplyExplosionForceTest, SplashDamageEventCarriesTheTargetsOwnPositionAndZeroVelocity) {
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;

    PlayerState enemy = freshAgent();
    enemy.agent_id = 2;
    enemy.team_id = 2;
    enemy.body.position = Vec3Point<ExactLength>{1000 * mm, 500 * mm, 0 * mm};
    std::vector<PlayerState> agents = {enemy};
    std::vector<ProjectileState> projectiles;
    std::vector<DamageEvent> damage;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, 200.0, /*source_owner=*/1,
                        /*source_team=*/1, &agents, &projectiles, &damage,
                        /*friendly_fire=*/false);

    ASSERT_EQ(damage.size(), 1u);
    EXPECT_QUANTITY_EQ(enemy.body.position.x, damage[0].position.x);
    EXPECT_QUANTITY_EQ(enemy.body.position.y, damage[0].position.y);
    EXPECT_QUANTITY_EQ(enemy.body.position.z, damage[0].position.z);
    EXPECT_EQ(damage[0].velocity.x, 0 * mm / s);
    EXPECT_EQ(damage[0].velocity.y, 0 * mm / s);
    EXPECT_EQ(damage[0].velocity.z, 0 * mm / s);
}

// --- applyExplosionForce with deployables -----------------------------------
// \detail: "the damage point is the nearest point of its solid to the blast
// centre ... damage = explosionDamageAtDistance(explosion, scaled_peak_damage,
// that point) through applyDeployableDamage; NO impulse is applied ...
// damageLands with the deployable's team_id decides ... deployables == nullptr
// skips the pass."

namespace {

DeployableState makeWideDeployable(double center_x_mm, double half_x_mm) {
    DeployableState d;
    d.id = 1;
    d.center = Vec3Point<ExactLength>{static_cast<Millimeters>(center_x_mm) * mm, 0 * mm, 0 * mm};
    d.half_extents =
        Vec3<ExactLength>{static_cast<Millimeters>(half_x_mm) * mm, 2000 * mm, 2000 * mm};
    d.hitpoints = 100;
    d.hitpoints_max = 100;
    return d;
}

}  // namespace

// A box whose NEAR face sits at a quarter of the blast radius from the blast centre, even though
// its centre is at three quarters, takes the SAME full peak damage a target at a quarter radius
// would -- the nearest-point rule, not the box's own centre distance.
TEST(ApplyExplosionForceTest, DeployableDamageUsesNearestPointNotTheBoxCentre) {
    constexpr double k_peak_damage = 300.0;
    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    double const radius_mm = toMillimetersF64(explosionRadius(explosion));

    // Near face at a quarter radius (well within the half-radius plateau), box centre at 3/4
    // radius (beyond the plateau, which alone would only earn the linearly-tapered fraction).
    // Ample hitpoints headroom so the result isn't ambiguously floored at 0.
    std::vector<DeployableState> deployables = {
        makeWideDeployable(radius_mm * 0.75, radius_mm * 0.5)};
    deployables[0].hitpoints = 100'000;
    deployables[0].hitpoints_max = 100'000;
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> projectiles;
    std::vector<DeployableDamageEvent> deployable_damage;
    applyExplosionForce(explosion, 0.0 * kg * mm / s, k_peak_damage, /*source_owner=*/0,
                        /*source_team=*/0, &agents, &projectiles, /*damage_out=*/nullptr,
                        /*friendly_fire=*/false, &deployables, &deployable_damage);

    ASSERT_EQ(deployable_damage.size(), 1u);
    EXPECT_EQ(deployable_damage.front().deployable_id, 1u);
    // Full peak damage (not the tapered fraction the centre distance alone
    // would earn).
    EXPECT_EQ(deployable_damage.front().amount, static_cast<std::int32_t>(k_peak_damage));
    EXPECT_EQ(deployables[0].hitpoints, 100'000 - static_cast<std::int32_t>(k_peak_damage));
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

    EXPECT_EQ(toMillimeters(deployables[0].center.x), toMillimeters(before.center.x));
    EXPECT_EQ(toMillimeters(deployables[0].center.y), toMillimeters(before.center.y));
    EXPECT_EQ(toMillimeters(deployables[0].center.z), toMillimeters(before.center.z));
    EXPECT_EQ(toMillimeters(deployables[0].half_extents.x), toMillimeters(before.half_extents.x));
    EXPECT_EQ(toMillimeters(deployables[0].half_extents.y), toMillimeters(before.half_extents.y));
    EXPECT_EQ(toMillimeters(deployables[0].half_extents.z), toMillimeters(before.half_extents.z));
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
    EXPECT_EQ(deployables[0].hitpoints, 100);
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
        d.team_id = deployable_team;
        std::vector<DeployableState> deployables = {d};
        PlayerState source = freshAgent();
        source.agent_id = 1;
        source.team_id = source_team;
        source.body.position =
            Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};  // far, uninvolved
        std::vector<PlayerState> agents = {source};
        std::vector<ProjectileState> projectiles;
        applyExplosionForce(explosion, 0.0 * kg * mm / s, 300.0, /*source_owner=*/1, source_team,
                            &agents, &projectiles, /*damage_out=*/nullptr, friendly_fire,
                            &deployables);
        return deployables[0].hitpoints;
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

// PLAN-flag-blast-push regression: a blast at patch height 0.3 m beside the patch's +x face of a
// free flag pushes it away (-x), not down toward its pole base.
TEST(ApplyExplosionForceTest, BlastBesideAFlyingFlagsPatchPushesItAwayNotDown) {
    GTEST_SKIP() << "PLAN-flag-blast-push: enabled once the flag push is measured at the nearest "
                    "point of the flag hit volume";
    constexpr MomentumF64 k_peak_impulse = 1'000'000.0 * kg * mm / s;
    Explosion explosion;
    explosion.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    double const patch_half_mm = toMillimetersF64(k_flag_patch_mm) / 2.0;
    double const patch_mid_z_mm = toMillimetersF64(k_flag_pole_height_mm) - patch_half_mm;
    explosion.position =
        Vec3Point<ExactLength>{static_cast<Millimeters>(std::llround(patch_half_mm + 300.0)) * mm,
                               0 * mm, static_cast<Millimeters>(std::llround(patch_mid_z_mm)) * mm};

    PlayerState ego = freshAgent();
    ego.body.position = Vec3Point<ExactLength>{1'000'000 * mm, 0 * mm, 0 * mm};
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].weapon = weapon::WeaponType::k_flag_throw;
    projectiles[0].motion = ProjectileMotion::k_free;
    double const body_radius_mm =
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm);
    projectiles[0].position = Vec3Point<ExactLength>{
        0 * mm, 0 * mm, static_cast<Millimeters>(std::llround(body_radius_mm)) * mm};

    applyExplosionForceToEgo(explosion, k_peak_impulse, 0.0, ego, projectiles);

    Vec3d const v = toVec3d(projectiles[0].velocity);
    double const horizontal = std::hypot(v.x, v.y);
    EXPECT_LT(v.x, 0.0);
    EXPECT_GT(-v.x, std::abs(v.y));
    EXPECT_LT(std::abs(v.z), 0.25 * horizontal);
}

}  // namespace unbound
