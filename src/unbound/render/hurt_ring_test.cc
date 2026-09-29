#include "src/unbound/render/hurt_ring.hpp"

#include <gtest/gtest.h>

#include <numbers>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"
#include "unbound/game/shock.hpp"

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

// --- ringLayout ---

TEST(RingLayoutTest, BorderAndWidthFollowTheDocumentedFormulaAtTwoHeights) {
    for (float const height : {720.0f, 1080.0f}) {
        RingLayout const layout = ringLayout(height);
        float const middle = (k_hurt_ring_inner_fraction + k_hurt_ring_outer_fraction) / 2.0f;
        EXPECT_FLOAT_EQ(layout.border_px, k_ring_border_scale * middle * height);
        EXPECT_FLOAT_EQ(layout.width_px,
                        (k_hurt_ring_outer_fraction - k_hurt_ring_inner_fraction) * height);
    }
}

TEST(RingLayoutTest, ScalesLinearlyWithHeight) {
    RingLayout const small = ringLayout(720.0f);
    RingLayout const large = ringLayout(1440.0f);
    EXPECT_FLOAT_EQ(large.border_px, 2.0f * small.border_px);
    EXPECT_FLOAT_EQ(large.width_px, 2.0f * small.width_px);
}

TEST(RingLayoutTest, OverchargeInnerEdgeStaysOutsideTheCentre) {
    for (float const height : {1.0f, 240.0f, 720.0f, 1080.0f, 4320.0f}) {
        RingLayout const layout = ringLayout(height);
        EXPECT_GT(layout.width_px, 0.0f);
        EXPECT_GT(layout.border_px - layout.width_px, 0.0f);
    }
}

// --- overchargeRingVertexAlpha ---

TEST(OverchargeRingVertexAlphaTest, ZeroAtTheInnerEdge) {
    EXPECT_NEAR(overchargeRingVertexAlpha(overchargedState(k_overcharge_ns), 0.0f), 0.0f, 1e-6f);
}

TEST(OverchargeRingVertexAlphaTest, PeaksAtTheBorderWithTheSteadyAlpha) {
    PlayerState const state = overchargedState(k_overcharge_ns);
    EXPECT_FLOAT_EQ(overchargeRingVertexAlpha(state, 1.0f), overchargeRingAlpha(state));
}

TEST(OverchargeRingVertexAlphaTest, StrictlyIncreasingTowardTheBorder) {
    PlayerState const state = overchargedState(k_overcharge_ns);
    float previous = overchargeRingVertexAlpha(state, 0.0f);
    for (int i = 1; i <= 10; ++i) {
        float const current = overchargeRingVertexAlpha(state, static_cast<float>(i) / 10.0f);
        EXPECT_GT(current, previous) << "t = " << i / 10.0;
        previous = current;
    }
}

TEST(OverchargeRingVertexAlphaTest, ZeroOutsideItsSpan) {
    PlayerState const state = overchargedState(k_overcharge_ns);
    EXPECT_EQ(overchargeRingVertexAlpha(state, -0.01f), 0.0f);
    EXPECT_EQ(overchargeRingVertexAlpha(state, 1.01f), 0.0f);
}

TEST(OverchargeRingVertexAlphaTest, ZeroEverywhereWhenNotOvercharged) {
    PlayerState const state = overchargedState(0 * ns);
    for (float const t : {0.0f, 0.5f, 1.0f}) EXPECT_EQ(overchargeRingVertexAlpha(state, t), 0.0f);
}

TEST(OverchargeRingVertexAlphaTest, ZeroEverywhereForADeadAgent) {
    PlayerState state = overchargedState(k_overcharge_ns);
    state.vitals.armor = 0;
    for (float const t : {0.0f, 0.5f, 1.0f}) EXPECT_EQ(overchargeRingVertexAlpha(state, t), 0.0f);
}

// --- hurtRingOuterPx ---

TEST(HurtRingOuterPxTest, OnTheArcReachesTwoWidthsPastTheBorder) {
    RingLayout const layout = ringLayout(1080.0f);
    float const expected = layout.border_px + layout.width_px * (1.0f + k_hurt_arc_extra_width);
    EXPECT_FLOAT_EQ(hurtRingOuterPx(layout, 0.3, 0.3), expected);
    EXPECT_FLOAT_EQ(hurtRingOuterPx(layout, 0.3 + k_hurt_arc_half_width_rad, 0.3), expected);
}

TEST(HurtRingOuterPxTest, OffTheArcIsOneWidthPastTheBorder) {
    RingLayout const layout = ringLayout(1080.0f);
    double const beyond = k_hurt_arc_half_width_rad + k_hurt_arc_feather_rad + 0.1;
    EXPECT_FLOAT_EQ(hurtRingOuterPx(layout, beyond, 0.0), layout.border_px + layout.width_px);
    EXPECT_FLOAT_EQ(hurtRingOuterPx(layout, std::numbers::pi, 0.0),
                    layout.border_px + layout.width_px);
}

TEST(HurtRingOuterPxTest, MidFeatherIsHalfwayBetweenOnAndOffTheArc) {
    RingLayout const layout = ringLayout(1080.0f);
    float const on = hurtRingOuterPx(layout, 0.0, 0.0);
    float const off = hurtRingOuterPx(layout, std::numbers::pi, 0.0);
    double const mid = k_hurt_arc_half_width_rad + k_hurt_arc_feather_rad / 2.0;
    EXPECT_NEAR(hurtRingOuterPx(layout, mid, 0.0), (on + off) / 2.0f, 1e-3f);
    EXPECT_NEAR(hurtRingOuterPx(layout, -mid, 0.0), (on + off) / 2.0f, 1e-3f);
}

TEST(HurtRingOuterPxTest, NeverInsideTheBorderAtAnyAngle) {
    RingLayout const layout = ringLayout(720.0f);
    for (double angle = -std::numbers::pi; angle <= std::numbers::pi; angle += 0.05) {
        EXPECT_GT(hurtRingOuterPx(layout, angle, 1.0), layout.border_px);
    }
}

// --- hurtRingVertexAlpha ---

TEST(HurtRingVertexAlphaTest, PeaksAtTheBorderWithTheProduct) {
    EXPECT_FLOAT_EQ(hurtRingVertexAlpha(0.5f, 0.8f, 0.0f), 0.5f * 0.8f);
}

TEST(HurtRingVertexAlphaTest, ZeroAtTheOuterEdge) {
    EXPECT_NEAR(hurtRingVertexAlpha(k_hurt_ring_peak_alpha, 1.0f, 1.0f), 0.0f, 1e-6f);
}

TEST(HurtRingVertexAlphaTest, StrictlyDecreasingOutward) {
    float previous = hurtRingVertexAlpha(k_hurt_ring_peak_alpha, 1.0f, 0.0f);
    for (int i = 1; i <= 10; ++i) {
        float const current =
            hurtRingVertexAlpha(k_hurt_ring_peak_alpha, 1.0f, static_cast<float>(i) / 10.0f);
        EXPECT_LT(current, previous) << "t = " << i / 10.0;
        previous = current;
    }
}

TEST(HurtRingVertexAlphaTest, ZeroOutsideItsSpan) {
    EXPECT_EQ(hurtRingVertexAlpha(k_hurt_ring_peak_alpha, 1.0f, -0.01f), 0.0f);
    EXPECT_EQ(hurtRingVertexAlpha(k_hurt_ring_peak_alpha, 1.0f, 1.01f), 0.0f);
}

TEST(HurtRingVertexAlphaTest, ClampsAProductAboveOne) {
    EXPECT_FLOAT_EQ(hurtRingVertexAlpha(2.0f, 1.0f, 0.0f), 1.0f);
    EXPECT_LE(hurtRingVertexAlpha(2.0f, 1.0f, 0.1f), 1.0f);
}

TEST(HurtRingVertexAlphaTest, ZeroWhenEitherFactorIsZero) {
    EXPECT_EQ(hurtRingVertexAlpha(0.0f, 1.0f, 0.3f), 0.0f);
    EXPECT_EQ(hurtRingVertexAlpha(k_hurt_ring_peak_alpha, 0.0f, 0.3f), 0.0f);
}

TEST(HurtRingVertexAlphaTest, ArcIsBrighterThanTheBaseRing) {
    float const on_arc = hurtRingVertexAlpha(k_hurt_ring_peak_alpha, hurtArcWeight(0.0, 0.0), 0.2f);
    float const off_arc =
        hurtRingVertexAlpha(k_hurt_ring_peak_alpha, hurtArcWeight(std::numbers::pi, 0.0), 0.2f);
    EXPECT_GT(on_arc, off_arc);
    EXPECT_GT(off_arc, 0.0f);
}

}  // namespace
}  // namespace unbound::render
