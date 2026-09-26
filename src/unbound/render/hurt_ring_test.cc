#include "src/unbound/render/hurt_ring.hpp"

#include <gtest/gtest.h>

#include <numbers>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/shock.hpp"
#include "src/unbound/physics/state.hpp"

namespace unbound::render {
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

// The tick every sample below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// --- hurtRingAlpha ---

TEST(HurtRingAlphaTest, UnsetLastDamageIsZero) {
    PlayerState state = freshAgent();
    state.vitals.last_damage = std::nullopt;
    EXPECT_EQ(hurtRingAlpha(state, k_now), 0.0f);
}

TEST(HurtRingAlphaTest, AgeZeroIsPeak) {
    PlayerState state = freshAgent();
    state.vitals.last_damage = k_now;
    EXPECT_FLOAT_EQ(hurtRingAlpha(state, k_now), k_hurt_ring_peak_alpha);
}

TEST(HurtRingAlphaTest, MidAgeStrictlyDecreasesOverTwoSamples) {
    PlayerState early = freshAgent();
    early.vitals.last_damage = tickFromNanos(1'000'000'000 - toNanos(k_hurt_ring_duration_ns) / 4);

    PlayerState late = early;
    late.vitals.last_damage = tickFromNanos(1'000'000'000 - toNanos(k_hurt_ring_duration_ns) / 2);

    float const early_alpha = hurtRingAlpha(early, k_now);
    float const late_alpha = hurtRingAlpha(late, k_now);
    EXPECT_GT(early_alpha, 0.0f);
    EXPECT_LT(early_alpha, k_hurt_ring_peak_alpha);
    EXPECT_GT(late_alpha, 0.0f);
    EXPECT_LT(late_alpha, early_alpha);
}

TEST(HurtRingAlphaTest, ExactlyDurationIsZero) {
    PlayerState state = freshAgent();
    state.vitals.last_damage = tickFromNanos(1'000'000'000 - toNanos(k_hurt_ring_duration_ns));
    EXPECT_EQ(hurtRingAlpha(state, k_now), 0.0f);
}

TEST(HurtRingAlphaTest, BeyondDurationIsZero) {
    PlayerState state = freshAgent();
    state.vitals.last_damage = tickFromNanos(1'000'000'000 - toNanos(k_hurt_ring_duration_ns) * 2);
    EXPECT_EQ(hurtRingAlpha(state, k_now), 0.0f);
}

TEST(HurtRingAlphaTest, DeadAgentIsZero) {
    PlayerState state = freshAgent();
    state.vitals.last_damage = k_now;
    state.vitals.armor = 0;
    EXPECT_EQ(hurtRingAlpha(state, k_now), 0.0f);
}

TEST(HurtRingAlphaTest, LastDamageLaterThanTimestampCountsAsAgeZero) {
    PlayerState state = freshAgent();
    state.vitals.last_damage = tickFromNanos(1'000'000'000 + 50'000'000);
    EXPECT_FLOAT_EQ(hurtRingAlpha(state, k_now), k_hurt_ring_peak_alpha);
}

// The ease-out is quadratic, not linear (hurtRingAlpha's own \detail): at a quarter of the
// duration it must have dropped below what a LINEAR fade would give (0.75 of peak) -- this is
// what keeps sustained fire (repeated hits well under the duration apart) visibly pulsing instead
// of sitting near-solid.
TEST(HurtRingAlphaTest, DropsFasterThanALinearFadeEarlyOn) {
    PlayerState state = freshAgent();
    state.vitals.last_damage = tickFromNanos(1'000'000'000 - toNanos(k_hurt_ring_duration_ns) / 4);
    EXPECT_LT(hurtRingAlpha(state, k_now), 0.75f * k_hurt_ring_peak_alpha);
}

// --- hurtRingRadialFactor ---

TEST(HurtRingRadialFactorTest, ZeroAtTheInnerRadius) {
    EXPECT_NEAR(hurtRingRadialFactor(0.0f), 0.0f, 1e-6f);
}

TEST(HurtRingRadialFactorTest, ZeroAtTheOuterRadius) {
    EXPECT_NEAR(hurtRingRadialFactor(1.0f), 0.0f, 1e-6f);
}

TEST(HurtRingRadialFactorTest, PeaksAtTheMidpoint) {
    EXPECT_FLOAT_EQ(hurtRingRadialFactor(0.5f), 1.0f);
    EXPECT_GT(hurtRingRadialFactor(0.5f), hurtRingRadialFactor(0.25f));
    EXPECT_GT(hurtRingRadialFactor(0.5f), hurtRingRadialFactor(0.75f));
}

TEST(HurtRingRadialFactorTest, SymmetricAboutTheMidpoint) {
    EXPECT_FLOAT_EQ(hurtRingRadialFactor(0.3f), hurtRingRadialFactor(0.7f));
}

// --- hurtRingRadii ---

TEST(HurtRingRadiiTest, InnerLessThanOuterBothPositive) {
    HurtRingRadii const radii = hurtRingRadii(720.0f);
    EXPECT_GT(radii.inner_px, 0.0f);
    EXPECT_LT(radii.inner_px, radii.outer_px);
}

TEST(HurtRingRadiiTest, InnerIsExactlyHeightOverSix) {
    HurtRingRadii const radii = hurtRingRadii(720.0f);
    EXPECT_FLOAT_EQ(radii.inner_px, 720.0f / 6.0f);
}

TEST(HurtRingRadiiTest, LinearInHeight) {
    HurtRingRadii const at_720 = hurtRingRadii(720.0f);
    HurtRingRadii const at_1440 = hurtRingRadii(1440.0f);
    EXPECT_FLOAT_EQ(at_1440.inner_px, at_720.inner_px * 2.0f);
    EXPECT_FLOAT_EQ(at_1440.outer_px, at_720.outer_px * 2.0f);
}

// --- hurtArcScreenAngle ---

TEST(HurtArcScreenAngleTest, SourceAheadOfViewIsZero) {
    EXPECT_NEAR(hurtArcScreenAngle(0.0, 0.0), 0.0, 1e-9);
}

TEST(HurtArcScreenAngleTest, SourceToTheLeftIsNegative) {
    double const angle = hurtArcScreenAngle(std::numbers::pi / 2.0, 0.0);
    EXPECT_LT(angle, 0.0);
    EXPECT_NEAR(angle, -std::numbers::pi / 2.0, 1e-9);
}

TEST(HurtArcScreenAngleTest, SourceToTheRightIsPositive) {
    double const angle = hurtArcScreenAngle(-std::numbers::pi / 2.0, 0.0);
    EXPECT_GT(angle, 0.0);
    EXPECT_NEAR(angle, std::numbers::pi / 2.0, 1e-9);
}

TEST(HurtArcScreenAngleTest, SourceBehindIsPi) {
    EXPECT_NEAR(hurtArcScreenAngle(std::numbers::pi, 0.0), std::numbers::pi, 1e-9);
}

TEST(HurtArcScreenAngleTest, YawsNearPositiveAndNegativePiAreContinuous) {
    double const angle = hurtArcScreenAngle(std::numbers::pi - 0.01, -(std::numbers::pi - 0.01));
    EXPECT_GE(angle, -std::numbers::pi);
    EXPECT_LE(angle, std::numbers::pi);
}

// Every other hurtArcScreenAngle case above holds view_yaw at 0, which can't distinguish "the
// arc follows the damage's WORLD bearing" from "the arc follows the bearing RELATIVE to where the
// viewer is looking". Here the source sits at world yaw 0 (+x) while the viewer looks toward
// world +y (view_yaw = pi/2, a quarter turn CCW from +x) -- per the doc's own convention (yaw
// grows CCW seen from above, so a source to the viewer's LEFT has positive relative yaw and must
// draw on the left; screen angle is positive on the right), a source at world +x is now behind-
// right of that view, so it must read on the RIGHT (positive), not where it would sit for an
// unturned (view_yaw 0) viewer.
TEST(HurtArcScreenAngleTest, TurningTheViewMovesAWorldFixedSourceAcrossTheScreen) {
    double const angle = hurtArcScreenAngle(/*damage_yaw_rad=*/0.0, /*view_yaw_rad=*/
                                            std::numbers::pi / 2.0);
    EXPECT_GT(angle, 0.0);
    EXPECT_NEAR(angle, std::numbers::pi / 2.0, 1e-9);
}

TEST(HurtArcScreenAngleTest, ResultAlwaysInRange) {
    for (double damage_yaw = -10.0; damage_yaw <= 10.0; damage_yaw += 0.37) {
        for (double view_yaw = -10.0; view_yaw <= 10.0; view_yaw += 0.53) {
            double const angle = hurtArcScreenAngle(damage_yaw, view_yaw);
            EXPECT_GT(angle, -std::numbers::pi);
            EXPECT_LE(angle, std::numbers::pi);
        }
    }
}

// --- hurtArcWeight ---

TEST(HurtArcWeightTest, AtCentreIsFullWeight) { EXPECT_FLOAT_EQ(hurtArcWeight(0.5, 0.5), 1.0f); }

TEST(HurtArcWeightTest, ExactlyAtHalfWidthIsFullWeight) {
    EXPECT_FLOAT_EQ(hurtArcWeight(k_hurt_arc_half_width_rad, 0.0), 1.0f);
}

TEST(HurtArcWeightTest, MidFeatherIsStrictlyBetween) {
    double const mid = k_hurt_arc_half_width_rad + k_hurt_arc_feather_rad / 2.0;
    float const weight = hurtArcWeight(mid, 0.0);
    EXPECT_GT(weight, static_cast<float>(k_hurt_ring_base_alpha_scale));
    EXPECT_LT(weight, 1.0f);
}

TEST(HurtArcWeightTest, BeyondFeatherIsBaseScale) {
    double const beyond = k_hurt_arc_half_width_rad + k_hurt_arc_feather_rad + 0.1;
    EXPECT_FLOAT_EQ(hurtArcWeight(beyond, 0.0), static_cast<float>(k_hurt_ring_base_alpha_scale));
}

TEST(HurtArcWeightTest, WrapsAcrossPlusMinusPi) {
    // Centre near +pi, sample just past -pi -- the true angular gap is small even though the raw
    // difference is not.
    double const arc_center = std::numbers::pi - 0.01;
    double const sample = -std::numbers::pi + 0.01;
    EXPECT_FLOAT_EQ(hurtArcWeight(sample, arc_center), 1.0f);
}

TEST(HurtArcWeightTest, SymmetricLeftAndRightOfCentre) {
    double const offset = k_hurt_arc_half_width_rad + k_hurt_arc_feather_rad / 2.0;
    EXPECT_FLOAT_EQ(hurtArcWeight(offset, 0.0), hurtArcWeight(-offset, 0.0));
}

// --- hurtRingUsesOverchargeColor ---

TEST(HurtRingUsesOverchargeColorTest, TrueWhileOvercharged) {
    PlayerState state = freshAgent();
    state.vitals.overcharge_remaining_ns = k_overcharge_ns;
    EXPECT_TRUE(hurtRingUsesOverchargeColor(state));
}

TEST(HurtRingUsesOverchargeColorTest, FalseOtherwise) {
    PlayerState state = freshAgent();
    state.vitals.overcharge_remaining_ns = 0 * ns;
    EXPECT_FALSE(hurtRingUsesOverchargeColor(state));
}

// --- overchargeRingAlpha ---

PlayerState overchargedState(NanosecondI64 remaining) {
    PlayerState state = freshAgent();
    state.vitals.armor = 100;
    state.vitals.overcharge_remaining_ns = remaining;
    return state;
}

TEST(OverchargeRingAlphaTest, NotOverchargedIsZero) {
    EXPECT_EQ(overchargeRingAlpha(overchargedState(0 * ns)), 0.0f);
}

TEST(OverchargeRingAlphaTest, SteadyForTheWholeOvercharge) {
    EXPECT_EQ(overchargeRingAlpha(overchargedState(k_overcharge_ns)), k_overcharge_ring_alpha);
    EXPECT_EQ(overchargeRingAlpha(overchargedState(k_overcharge_ns / 2)), k_overcharge_ring_alpha);
    EXPECT_EQ(overchargeRingAlpha(overchargedState(1 * ns)), k_overcharge_ring_alpha);
}

TEST(OverchargeRingAlphaTest, BoundaryBetweenZeroAndOneNanosecondRemaining) {
    EXPECT_EQ(overchargeRingAlpha(overchargedState(0 * ns)), 0.0f);
    EXPECT_GT(overchargeRingAlpha(overchargedState(1 * ns)), 0.0f);
}

TEST(OverchargeRingAlphaTest, DeadAgentIsZero) {
    PlayerState state = overchargedState(k_overcharge_ns);
    state.vitals.armor = 0;
    EXPECT_EQ(overchargeRingAlpha(state), 0.0f);
}

TEST(OverchargeRingAlphaTest, IndependentOfLastDamage) {
    PlayerState unset = overchargedState(k_overcharge_ns / 2);
    unset.vitals.last_damage = std::nullopt;
    PlayerState fresh = unset;
    fresh.vitals.last_damage = k_now;
    PlayerState old = unset;
    old.vitals.last_damage = tickFromNanos(1'000'000'000 - 4 * toNanos(k_hurt_ring_duration_ns));
    EXPECT_GT(overchargeRingAlpha(unset), 0.0f);
    EXPECT_EQ(overchargeRingAlpha(fresh), overchargeRingAlpha(unset));
    EXPECT_EQ(overchargeRingAlpha(old), overchargeRingAlpha(unset));
}

// --- hurtRingVertexAlpha ---

TEST(HurtRingVertexAlphaTest, DamageDominates) {
    EXPECT_FLOAT_EQ(hurtRingVertexAlpha(0.8f, 0.5f, 0.1f, 0.5f), 0.8f * 0.5f * 0.5f);
}

TEST(HurtRingVertexAlphaTest, OverchargeDominates) {
    EXPECT_FLOAT_EQ(hurtRingVertexAlpha(0.4f, 0.35f, 0.6f, 0.5f), 0.6f * 0.5f);
}

TEST(HurtRingVertexAlphaTest, ZeroRadialFactorIsZero) {
    EXPECT_EQ(hurtRingVertexAlpha(0.45f, 1.0f, 0.6f, 0.0f), 0.0f);
}

TEST(HurtRingVertexAlphaTest, ProductAboveOneClampsToOne) {
    EXPECT_EQ(hurtRingVertexAlpha(3.0f, 1.0f, 0.0f, 1.0f), 1.0f);
    EXPECT_EQ(hurtRingVertexAlpha(0.0f, 0.0f, 2.0f, 1.0f), 1.0f);
}

TEST(HurtRingVertexAlphaTest, EqualTermsGiveTheSameValueFromEitherSide) {
    float const equal = hurtRingVertexAlpha(0.5f, 1.0f, 0.5f, 0.8f);
    EXPECT_FLOAT_EQ(equal, 0.5f * 0.8f);
    // Approaching the tie from the damage side and from the overcharge side meets at one value.
    EXPECT_NEAR(hurtRingVertexAlpha(0.5f + 1e-6f, 1.0f, 0.5f, 0.8f), equal, 1e-5f);
    EXPECT_NEAR(hurtRingVertexAlpha(0.5f, 1.0f, 0.5f + 1e-6f, 0.8f), equal, 1e-5f);
}

}  // namespace
}  // namespace unbound::render
