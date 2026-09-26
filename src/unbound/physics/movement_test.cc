#include "src/unbound/physics/movement.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suit_type.hpp"

namespace unbound {
namespace {

// The movement helpers are fully dimensioned (velocity -> Vec3<Speed>,
// normals/directions -> Vec3<double>, accelerations -> Vec3<Acceleration>),
// so these tiny builders/unwrappers keep the assertions readable: construct
// typed inputs from raw mm-based numbers, and read typed results back out in
// the same mm/s, mm/s^2, 1/s units the expectations are written in.
Vec3<Speed> vel(double x, double y, double z) { return {x * mm / s, y * mm / s, z * mm / s}; }
Vec3<double> dir(double x, double y, double z) { return {x, y, z}; }
double inMmPerS(Speed v) { return v.numerical_value_in(mm / s); }
double inMmPerS2(Acceleration a) { return a.numerical_value_in(mm / (s * s)); }
double perSecond(PerSecondF64 c) { return c.numerical_value_in(mp_units::one / s); }
double accelLen(Vec3<Acceleration> const& a) {
    return magnitude(a).numerical_value_in(mm / (s * s));
}
double speedLen(Vec3<Speed> const& v) { return magnitude(v).numerical_value_in(mm / s); }

}  // namespace

// All tests here exercise the light suit -- the expected values below are
// pinned to its constants (suit.hpp).

// --- groundModeAccel: walking, standing, stiction ---

TEST(GroundModeAccelTest, NoDirectionFastSpeedIsPlainFriction) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(5000, 0, 0);  // 5 m/s, above the stiction threshold

    Vec3<Acceleration> const accel = groundModeAccel(suit, velocity, normal, Vec3<double>{});

    double const coeff = perSecond(groundFrictionCoeff(suit));
    EXPECT_NEAR(inMmPerS2(accel.x), 5000.0 * -coeff, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.y), 0.0, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.z), 0.0, 1e-6);
}

TEST(GroundModeAccelTest, NoDirectionSlowSpeedAddsStiction) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(1000, 0, 0);  // 1 m/s, below the 3 m/s stiction threshold

    Vec3<Acceleration> const accel = groundModeAccel(suit, velocity, normal, Vec3<double>{});

    double const plain_friction = perSecond(groundFrictionCoeff(suit)) * 1000.0;
    double const extra = k_stiction_max_decel.numerical_value_in(mm / (s * s)) *
                         (1.0 - 1000.0 / k_stiction_speed.numerical_value_in(mm / s));
    EXPECT_NEAR(inMmPerS2(accel.x), -(plain_friction + extra), 1e-6);
}

TEST(GroundModeAccelTest, SuppressStictionLeavesOnlyPlainFriction) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(1000, 0, 0);  // 1 m/s, below the stiction threshold

    Vec3<Acceleration> const accel =
        groundModeAccel(suit, velocity, normal, Vec3<double>{}, /*suppress_stiction=*/true);

    EXPECT_NEAR(inMmPerS2(accel.x), -perSecond(groundFrictionCoeff(suit)) * 1000.0, 1e-6);
}

TEST(GroundModeAccelTest, DecelerationNeverOvershootsPastZeroInOneTick) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(50, 0, 0);  // tiny residual creep

    Vec3<Acceleration> const accel = groundModeAccel(suit, velocity, normal, Vec3<double>{});
    double const new_vx = 50.0 + inMmPerS2(accel.x) * k_physics_tick.numerical_value_in(s);

    EXPECT_GE(new_vx, 0.0) << "decel overshot past zero into the opposite direction";
}

TEST(GroundModeAccelTest, NeverIncludesDriveEvenWithDirectionHeld) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);

    // At rest, with a direction held: friction has nothing to oppose
    // (tangential_speed is 0) and drive moved out to walkDriveAccel, so
    // this should be exactly zero -- not k_run_accel.
    Vec3<Acceleration> const accel = groundModeAccel(suit, Vec3<Speed>{}, normal, direction);

    EXPECT_NEAR(accelLen(accel), 0.0, 1e-9);
}

// --- walkDriveAccel: full strength below k_ski_min_speed,
// fading to zero by k_run_top_speed, independent of
// ground/ski friction mode -- see movement.hpp's doc comment for why. ---

TEST(WalkDriveAccelTest, ZeroWhenNoDirectionHeld) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);

    Vec3<Acceleration> const accel = walkDriveAccel(suit, Vec3<Speed>{}, normal, Vec3<double>{});

    EXPECT_NEAR(accelLen(accel), 0.0, 1e-9);
}

TEST(WalkDriveAccelTest, FullStrengthBelowSkiThreshold) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    Vec3<Speed> const velocity = vel(k_ski_min_speed.numerical_value_in(mm / s) - 1.0, 0, 0);

    Vec3<Acceleration> const accel = walkDriveAccel(suit, velocity, normal, direction);

    EXPECT_QUANTITY_NEAR(k_run_accel, accel.x, 1e-3 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(0 * mm / (s * s), accel.y, 1e-6 * mm / (s * s));
    EXPECT_QUANTITY_NEAR(0 * mm / (s * s), accel.z, 1e-6 * mm / (s * s));
}

TEST(WalkDriveAccelTest, FollowsSlopeTangent) {
    suit::SuitType const suit = suit::SuitType::k_light;
    // A slope tilted in x: the drive direction should pick up a z-tilt
    // to climb/descend, not stay purely horizontal.
    Vec3<double> const normal = normalized(Vec3<double>{-0.3, 0.0, 1.0});
    Vec3<double> const direction = dir(1, 0, 0);

    Vec3<Acceleration> const accel = walkDriveAccel(suit, Vec3<Speed>{}, normal, direction);

    EXPECT_GT(accel.x, 0 * mm / (s * s));
    EXPECT_GT(accel.z, 0 * mm / (s * s));  // climbing uphill in +x
    // stays in the tangent plane
    EXPECT_QUANTITY_NEAR(0 * mm / (s * s), dot(accel, normal), 1e-6 * mm / (s * s));
}

TEST(WalkDriveAccelTest, RampsLinearlyBetweenThresholds) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    double const midpoint = ((k_ski_min_speed + k_run_top_speed) / 2.0).numerical_value_in(mm / s);

    Vec3<Acceleration> const accel = walkDriveAccel(suit, vel(midpoint, 0, 0), normal, direction);

    EXPECT_QUANTITY_NEAR(k_run_accel / 2.0, accel.x, 1e-3 * mm / (s * s));
}

TEST(WalkDriveAccelTest, ZeroAtAndAboveTopSpeed) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);

    Vec3<Acceleration> const accel = walkDriveAccel(
        suit, vel(k_run_top_speed.numerical_value_in(mm / s) + 500.0, 0, 0), normal, direction);

    EXPECT_NEAR(accelLen(accel), 0.0, 1e-9);
}

// --- Ski modes ---

TEST(SkiOmnidirectionalAccelTest, OpposesTangentialVelocityWeakly) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(4000, 3000, 200);  // mostly tangential, small normal component

    Vec3<Acceleration> const accel = skiOmnidirectionalAccel(suit, velocity, normal);

    double const coeff = perSecond(k_ski_friction_coeff);  // normal component (z) excluded
    EXPECT_NEAR(inMmPerS2(accel.x), 4000.0 * -coeff, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.y), 3000.0 * -coeff, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.z), 0.0, 1e-6);
}

TEST(SkiDirectionalAccelTest, MatchesOmnidirectionalWhenAlreadyAlongDirection) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    Vec3<Speed> const velocity = vel(4000, 0, 0);  // already purely along `direction`

    Vec3<Acceleration> const omni = skiOmnidirectionalAccel(suit, velocity, normal);
    Vec3<Acceleration> const directional = skiDirectionalAccel(suit, velocity, normal, direction);

    EXPECT_NEAR(inMmPerS2(directional.x), inMmPerS2(omni.x), 1e-6);
    EXPECT_NEAR(inMmPerS2(directional.y), inMmPerS2(omni.y), 1e-6);
    EXPECT_NEAR(inMmPerS2(directional.z), inMmPerS2(omni.z), 1e-6);
}

TEST(SkiDirectionalAccelTest, NeverProducesAccelPerpendicularToDirection) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    // Velocity with a large component perpendicular to `direction`.
    Vec3<Speed> const velocity = vel(1000, 5000, 0);

    Vec3<Acceleration> const accel = skiDirectionalAccel(suit, velocity, normal, direction);

    EXPECT_NEAR(inMmPerS2(accel.y), 0.0, 1e-9);
}

// --- skiSteerAccel: carve authority scales with speed so the turn rate does
// not collapse when fast; unchanged at or below the reference speed. ---

TEST(SkiSteerAccelTest, UnchangedAtOrBelowReferenceSpeed) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const axis = dir(0, 1, 0);  // 90 deg off the velocity: sin = 1
    Speed const ref = k_ski_carve_speed_ref;
    Vec3<Speed> const velocity = {ref * 0.5, 0.0 * mm / s, 0.0 * mm / s};

    Vec3<Acceleration> const accel = skiSteerAccel(suit, velocity, normal, axis);

    // Below the reference the scale floors at 1: exactly the base carve accel.
    EXPECT_NEAR(accelLen(accel), inMmPerS2(k_ski_steer_accel), 1e-6);
}

TEST(SkiSteerAccelTest, AuthorityGrowsAsSpeedSquaredAboveReference) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const axis = dir(0, 1, 0);
    Speed const ref = k_ski_carve_speed_ref;
    Vec3<Speed> const fast = {ref * 3.0, 0.0 * mm / s, 0.0 * mm / s};  // 3x reference

    Vec3<Acceleration> const accel = skiSteerAccel(suit, fast, normal, axis);

    // (speed/ref)^2 = 9 at three times the reference speed.
    EXPECT_NEAR(accelLen(accel), 9.0 * inMmPerS2(k_ski_steer_accel), 1e-2);
}

TEST(SkiSteerAccelTest, TurnRateDoesNotCollapseAtHighSpeed) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const axis = dir(0, 1, 0);
    Speed const ref = k_ski_carve_speed_ref;

    // omega = |accel| / speed. A fixed-magnitude carve gives omega ~ 1/speed
    // (collapsing); the speed-scaled carve must keep it at least the
    // reference-speed rate as speed climbs.
    auto omega = [&](double mult) {
        Vec3<Speed> const v = {ref * mult, 0.0 * mm / s, 0.0 * mm / s};
        return accelLen(skiSteerAccel(suit, v, normal, axis)) /
               (ref * mult).numerical_value_in(mm / s);
    };
    double const omega_ref = omega(1.0);
    double const omega_fast = omega(4.0);
    EXPECT_GE(omega_fast, omega_ref);  // a fixed carve would give omega_ref / 4
}

// --- Jump ---

TEST(JumpImpulseTest, NoDirectionIsPurelyPerpendicular) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);

    Vec3<Speed> const impulse = jumpImpulse(suit, Vec3<Speed>{}, normal, Vec3<double>{});

    EXPECT_QUANTITY_NEAR(0 * mm / s, impulse.x, 1e-9 * mm / s);
    EXPECT_QUANTITY_NEAR(0 * mm / s, impulse.y, 1e-9 * mm / s);
    EXPECT_QUANTITY_NEAR(k_jump_impulse, impulse.z, 1e-6 * mm / s);
}

TEST(JumpImpulseTest, DirectionAddsFullBoostFromRest) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);

    Vec3<Speed> const impulse = jumpImpulse(suit, Vec3<Speed>{}, normal, direction);

    EXPECT_QUANTITY_NEAR(k_jump_directional_boost, impulse.x, 1e-6 * mm / s);
    EXPECT_QUANTITY_NEAR(k_jump_impulse, impulse.z, 1e-6 * mm / s);
}

TEST(JumpImpulseTest, DirectionMagnitudeDoesNotMatter) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);

    Vec3<Speed> const from_unit = jumpImpulse(suit, Vec3<Speed>{}, normal, dir(1, 0, 0));
    Vec3<Speed> const from_scaled = jumpImpulse(suit, Vec3<Speed>{}, normal, dir(50.0, 0, 0));

    EXPECT_NEAR(inMmPerS(from_unit.x), inMmPerS(from_scaled.x), 1e-6);
    EXPECT_NEAR(inMmPerS(from_unit.z), inMmPerS(from_scaled.z), 1e-6);
}

TEST(JumpImpulseTest, OnASlopeForwardJumpGoesFurtherThanBackward) {
    suit::SuitType const suit = suit::SuitType::k_light;
    // A slope leaning so its normal has a positive-x lean.
    Vec3<double> const normal = normalized(Vec3<double>{0.3, 0.0, 1.0});

    Vec3<Speed> const forward = jumpImpulse(suit, Vec3<Speed>{}, normal, dir(1, 0, 0));
    Vec3<Speed> const backward = jumpImpulse(suit, Vec3<Speed>{}, normal, dir(-1, 0, 0));

    EXPECT_GT(inMmPerS(forward.x), inMmPerS(backward.x));
    EXPECT_GT(speedLen(forward), speedLen(backward));
}

// --- PLAN-night10-ski-jump-exploit: the directional top-up's own class table --
// added = clamp(cap - dot(velocity, direction), 0, boost), with cap =
// k_run_top_speed and boost = k_jump_directional_boost. Every case below
// reads both from the suit, never a literal, so the assertions stay correct
// however cap/boost get retuned relative to each other. ---

namespace {
double expectedTopUpMmS(suit::SuitType suit, double v_d_mm_s) {
    double const cap = k_run_top_speed.numerical_value_in(mm / s);
    double const boost = k_jump_directional_boost.numerical_value_in(mm / s);
    double const raw = cap - v_d_mm_s;
    if (raw < 0.0) return 0.0;
    if (raw > boost) return boost;
    return raw;
}
}  // namespace

// Zero direction: no directional part at all, REGARDLESS of velocity -- not
// just at rest. Complements the pre-existing NoDirectionIsPurelyPerpendicular
// (which only exercises velocity == 0) by using a fast, arbitrary velocity.
TEST(JumpImpulseTest, ZeroDirectionIgnoresVelocityEntirely) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const moving = vel(9000, -4000, 0);

    Vec3<Speed> const impulse = jumpImpulse(suit, moving, normal, Vec3<double>{});

    EXPECT_QUANTITY_NEAR(0 * mm / s, impulse.x, 1e-9 * mm / s);
    EXPECT_QUANTITY_NEAR(0 * mm / s, impulse.y, 1e-9 * mm / s);
    EXPECT_QUANTITY_NEAR(k_jump_impulse, impulse.z, 1e-6 * mm / s);
}

// v_d == 0 via a velocity that is nonzero but purely PERPENDICULAR to
// `direction` -- distinct from the pre-existing at-rest cases, which get
// v_d == 0 trivially because the whole velocity vector is zero.
TEST(JumpImpulseTest, ZeroDotProductAddsFullBoostDespiteSidewaysVelocity) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    Vec3<Speed> const velocity = vel(0, 6000, 0);  // dot(velocity, direction) == 0

    Vec3<Speed> const impulse = jumpImpulse(suit, velocity, normal, direction);

    EXPECT_NEAR(inMmPerS(impulse.x), expectedTopUpMmS(suit, 0.0), 1e-6);
}

// 0 < v_d < cap - boost: still fully saturated at boost (the whole "from rest
// or a walk" region the plan's design describes).
TEST(JumpImpulseTest, SmallPositiveDotProductStillSaturatesAtFullBoost) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    double const cap = k_run_top_speed.numerical_value_in(mm / s);
    double const boost = k_jump_directional_boost.numerical_value_in(mm / s);
    double const v_d = (cap - boost) / 2.0;  // strictly between 0 and cap - boost
    ASSERT_GT(v_d, 0.0);
    ASSERT_LT(v_d, cap - boost);
    Vec3<Speed> const velocity = vel(v_d, 0, 0);

    Vec3<Speed> const impulse = jumpImpulse(suit, velocity, normal, direction);

    EXPECT_NEAR(inMmPerS(impulse.x), expectedTopUpMmS(suit, v_d), 1e-6);
    EXPECT_NEAR(inMmPerS(impulse.x), boost, 1e-6);
}

// cap - boost < v_d < cap: the partial top-up region, strictly between 0 and
// boost -- this is the case the old additive rule got wrong (it always added
// the full boost here).
TEST(JumpImpulseTest, LargeDotProductGivesPartialTopUp) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    double const cap = k_run_top_speed.numerical_value_in(mm / s);
    double const boost = k_jump_directional_boost.numerical_value_in(mm / s);
    double const v_d = cap - boost / 2.0;  // strictly between cap - boost and cap
    ASSERT_GT(v_d, cap - boost);
    ASSERT_LT(v_d, cap);
    Vec3<Speed> const velocity = vel(v_d, 0, 0);

    Vec3<Speed> const impulse = jumpImpulse(suit, velocity, normal, direction);

    double const expected = expectedTopUpMmS(suit, v_d);
    ASSERT_GT(expected, 0.0);
    ASSERT_LT(expected, boost);
    EXPECT_NEAR(inMmPerS(impulse.x), expected, 1e-6);
}

// v_d >= cap (boundary at equality): the top-up adds nothing -- a body
// already at or above the suit's own run top speed along `direction` cannot
// mint further speed from a jump. The perpendicular part is untouched.
TEST(JumpImpulseTest, DotProductAtCapAddsNothing) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    Vec3<Speed> const velocity = {k_run_top_speed, 0.0 * mm / s, 0.0 * mm / s};  // v_d == cap

    Vec3<Speed> const impulse = jumpImpulse(suit, velocity, normal, direction);

    EXPECT_QUANTITY_NEAR(0 * mm / s, impulse.x, 1e-6 * mm / s);
    EXPECT_QUANTITY_NEAR(k_jump_impulse, impulse.z, 1e-6 * mm / s);
}

// v_d < 0 (moving backward along `direction`): the full boost still applies,
// same as before this plan -- only a body moving WITH the jump's direction
// can ever have its top-up reduced.
TEST(JumpImpulseTest, NegativeDotProductAddsFullBoost) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    Vec3<Speed> const velocity = vel(-4000, 0, 0);  // v_d < 0

    Vec3<Speed> const impulse = jumpImpulse(suit, velocity, normal, direction);

    EXPECT_NEAR(inMmPerS(impulse.x), expectedTopUpMmS(suit, -4000.0), 1e-6);
    EXPECT_NEAR(inMmPerS(impulse.x), k_jump_directional_boost.numerical_value_in(mm / s), 1e-6);
}

// Sloped normal leaves the directional rule unchanged: the doc comment reads
// velocity only through dot(velocity, horizontal_direction), never
// ground_normal, so the same v_d must give the same top-up on a slope as on
// flat ground. The slope here tilts only in y (perpendicular to `direction`),
// so the perpendicular part never projects onto x and impulse.x isolates the
// directional top-up cleanly for both normals.
TEST(JumpImpulseTest, SlopedNormalLeavesDirectionalRuleUnchanged) {
    suit::SuitType const suit = suit::SuitType::k_light;
    Vec3<double> const flat_normal = dir(0, 0, 1);
    Vec3<double> const sloped_normal = normalized(Vec3<double>{0.0, 0.3, 1.0});
    Vec3<double> const direction = dir(1, 0, 0);
    double const cap = k_run_top_speed.numerical_value_in(mm / s);
    double const boost = k_jump_directional_boost.numerical_value_in(mm / s);
    double const v_d = cap - boost / 2.0;  // the partial-topup region
    Vec3<Speed> const velocity = vel(v_d, 0, 0);

    Vec3<Speed> const flat_impulse = jumpImpulse(suit, velocity, flat_normal, direction);
    Vec3<Speed> const sloped_impulse = jumpImpulse(suit, velocity, sloped_normal, direction);

    EXPECT_NEAR(inMmPerS(flat_impulse.x), inMmPerS(sloped_impulse.x), 1e-6);
    EXPECT_NEAR(inMmPerS(flat_impulse.x), expectedTopUpMmS(suit, v_d), 1e-6);
}

}  // namespace unbound
