/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/fov.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

// Test contract for render/fov.hpp: range normalisation, command application, the render-side
// transition, and the horizontal -> vertical conversion. Pure math, no fixtures needed.
namespace unbound::render {
namespace {

constexpr double k_pi = std::numbers::pi;
double degToRad(double deg) { return deg * k_pi / 180.0; }

// --------------------------------------------------------------------------
// normalizeFovRange
// --------------------------------------------------------------------------

TEST(NormalizeFovRangeTest, OrderedInputPassesThrough) {
    FovRange const r = normalizeFovRange(45, 90, 110);
    EXPECT_DOUBLE_EQ(r.lo_deg, 45.0);
    EXPECT_DOUBLE_EQ(r.rest_deg, 90.0);
    EXPECT_DOUBLE_EQ(r.hi_deg, 110.0);
}

TEST(NormalizeFovRangeTest, ReversedMinMaxStillOrdersLoAndHi) {
    FovRange const r = normalizeFovRange(110, 90, 45);
    EXPECT_DOUBLE_EQ(r.lo_deg, 45.0);
    EXPECT_DOUBLE_EQ(r.rest_deg, 90.0);
    EXPECT_DOUBLE_EQ(r.hi_deg, 110.0);
}

TEST(NormalizeFovRangeTest, RestOutsideTheMinMaxSpanBecomesTheNewLo) {
    FovRange const r = normalizeFovRange(90, 30, 60);
    EXPECT_DOUBLE_EQ(r.lo_deg, 30.0);
    EXPECT_DOUBLE_EQ(r.rest_deg, 30.0);
    EXPECT_DOUBLE_EQ(r.hi_deg, 90.0);
}

TEST(NormalizeFovRangeTest, AllEqualGivesAZeroWidthRange) {
    FovRange const r = normalizeFovRange(90, 90, 90);
    EXPECT_DOUBLE_EQ(r.lo_deg, 90.0);
    EXPECT_DOUBLE_EQ(r.rest_deg, 90.0);
    EXPECT_DOUBLE_EQ(r.hi_deg, 90.0);
}

TEST(NormalizeFovRangeTest, InputsBelowAndAboveHardBoundsClampFirst) {
    FovRange const r = normalizeFovRange(5, 90, 500);
    EXPECT_DOUBLE_EQ(r.lo_deg, static_cast<double>(k_fov_hard_min_deg));
    EXPECT_DOUBLE_EQ(r.rest_deg, 90.0);
    EXPECT_DOUBLE_EQ(r.hi_deg, static_cast<double>(k_fov_hard_max_deg));
}

TEST(NormalizeFovRangeTest, RestBelowHardMinClampsBeforeOrdering) {
    FovRange const r = normalizeFovRange(30, 5, 40);
    EXPECT_DOUBLE_EQ(r.lo_deg, static_cast<double>(k_fov_hard_min_deg));
    EXPECT_DOUBLE_EQ(r.rest_deg, static_cast<double>(k_fov_hard_min_deg));
    EXPECT_DOUBLE_EQ(r.hi_deg, 40.0);
}

// --------------------------------------------------------------------------
// applyFovCommands -- range 45/90/110, step 5, base 90 unless noted.
// --------------------------------------------------------------------------

FovRange const k_range{45.0, 90.0, 110.0};
constexpr double k_step = 5.0;

TEST(ApplyFovCommandsTest, NoCommandsReturnsBaseAndLeavesStateUnchanged) {
    FovControlState state;
    double const target = applyFovCommands(&state, k_range, k_step, FovCommands{});
    EXPECT_DOUBLE_EQ(target, 90.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 90.0);
}

TEST(ApplyFovCommandsTest, StepInSubtractsStepDeg) {
    FovControlState state;
    FovCommands commands;
    commands.step_in = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 85.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 85.0);
}

TEST(ApplyFovCommandsTest, StepOutAfterStepInReturnsToTheOriginalBase) {
    FovControlState state;
    FovCommands in;
    in.step_in = true;
    ASSERT_DOUBLE_EQ(applyFovCommands(&state, k_range, k_step, in), 85.0);

    FovCommands out;
    out.step_out = true;
    double const target = applyFovCommands(&state, k_range, k_step, out);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

TEST(ApplyFovCommandsTest, StepInAndStepOutTogetherCancelToNoChange) {
    FovControlState state;
    FovCommands commands;
    commands.step_in = true;
    commands.step_out = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

TEST(ApplyFovCommandsTest, TenStepInsFromFiftyClampAtLo) {
    FovControlState state;
    state.base_deg = 50.0;
    FovCommands commands;
    commands.step_in = true;
    double target = 0.0;
    for (int i = 0; i < 10; ++i) target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 45.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 45.0);
}

TEST(ApplyFovCommandsTest, SetMinReturnsLoAndUpdatesState) {
    FovControlState state;
    FovCommands commands;
    commands.set_min = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 45.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 45.0);
}

TEST(ApplyFovCommandsTest, SetMaxReturnsHiAndUpdatesState) {
    FovControlState state;
    FovCommands commands;
    commands.set_max = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 110.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 110.0);
}

TEST(ApplyFovCommandsTest, ResetFromASteppedBaseReturnsToRest) {
    FovControlState state;
    state.base_deg = 60.0;
    FovCommands commands;
    commands.reset = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 90.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 90.0);
}

TEST(ApplyFovCommandsTest, ResetTakesPrecedenceOverSetMinAndSetMaxTheSameFrame) {
    FovControlState state;
    FovCommands commands;
    commands.reset = true;
    commands.set_min = true;
    commands.set_max = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

TEST(ApplyFovCommandsTest, SetMinTakesPrecedenceOverSetMaxWithNoReset) {
    FovControlState state;
    FovCommands commands;
    commands.set_min = true;
    commands.set_max = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 45.0);
}

TEST(ApplyFovCommandsTest, SetMaxPlusStepInTheSameFrameStepsFromTheNewSetValue) {
    FovControlState state;
    FovCommands commands;
    commands.set_max = true;
    commands.step_in = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 105.0);
}

TEST(ApplyFovCommandsTest, HoldInReturnsLoButLeavesStateAtBase) {
    FovControlState state;
    FovCommands commands;
    commands.hold_in = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 45.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 90.0);
}

TEST(ApplyFovCommandsTest, HoldOutReturnsHiButLeavesStateAtBase) {
    FovControlState state;
    FovCommands commands;
    commands.hold_out = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 110.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 90.0);
}

TEST(ApplyFovCommandsTest, BothHoldsTogetherReturnBase) {
    FovControlState state;
    FovCommands commands;
    commands.hold_in = true;
    commands.hold_out = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 90.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 90.0);
}

TEST(ApplyFovCommandsTest, HoldInPlusStepInReturnsLoAndAdvancesTheStoredBase) {
    FovControlState state;
    FovCommands commands;
    commands.hold_in = true;
    commands.step_in = true;
    double const target = applyFovCommands(&state, k_range, k_step, commands);
    EXPECT_DOUBLE_EQ(target, 45.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 85.0);
}

TEST(ApplyFovCommandsTest, BaseOutsideTheRangeClampsEvenWithNoCommands) {
    FovControlState state;
    state.base_deg = 30.0;  // below k_range.lo_deg (45)
    double const target = applyFovCommands(&state, k_range, k_step, FovCommands{});
    EXPECT_DOUBLE_EQ(target, 45.0);
    EXPECT_DOUBLE_EQ(state.base_deg, 45.0);
}

TEST(ApplyFovCommandsTest, ZeroStepDegMakesStepsNoOps) {
    FovControlState state;
    FovCommands commands;
    commands.step_in = true;
    double const target = applyFovCommands(&state, k_range, /*step_deg=*/0.0, commands);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

TEST(ApplyFovCommandsTest, NegativeStepDegMakesStepsNoOps) {
    FovControlState state;
    FovCommands commands;
    commands.step_in = true;
    double const target = applyFovCommands(&state, k_range, /*step_deg=*/-5.0, commands);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

// --------------------------------------------------------------------------
// advanceFovTransition
// --------------------------------------------------------------------------

TEST(AdvanceFovTransitionTest, FreshStateSnapsToTheFirstTarget) {
    FovTransition state;
    double const target = advanceFovTransition(&state, 60.0, 100.0, 5'000'000'000);
    EXPECT_DOUBLE_EQ(target, 60.0);
    EXPECT_DOUBLE_EQ(state.current_deg, 60.0);
    EXPECT_DOUBLE_EQ(state.start_deg, 60.0);
    EXPECT_DOUBLE_EQ(state.target_deg, 60.0);
    EXPECT_EQ(state.start_ns, 5'000'000'000);
}

TEST(AdvanceFovTransitionTest, SameTargetLaterStaysAtIt) {
    FovTransition state;
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 60.0, 100.0, 5'000'000'000), 60.0);
    double const target = advanceFovTransition(&state, 60.0, 100.0, 5'500'000'000);
    EXPECT_DOUBLE_EQ(target, 60.0);
}

TEST(AdvanceFovTransitionTest, RetargetInstantIsTZeroAtTheOldCurrentValue) {
    FovTransition state;
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 60.0, 100.0, 6'000'000'000), 60.0);
    double const target = advanceFovTransition(&state, 90.0, 100.0, 6'000'000'000);
    EXPECT_DOUBLE_EQ(target, 60.0);
}

TEST(AdvanceFovTransitionTest, HalfwayThroughTheGlideInterpolatesLinearly) {
    FovTransition state;
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 60.0, 100.0, 6'000'000'000), 60.0);
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 90.0, 100.0, 6'000'000'000), 60.0);
    double const target = advanceFovTransition(&state, 90.0, 100.0, 6'000'000'000 + 50'000'000);
    EXPECT_DOUBLE_EQ(target, 75.0);
}

TEST(AdvanceFovTransitionTest, AtTheFullTransitionTimeReachesTheTargetExactly) {
    FovTransition state;
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 60.0, 100.0, 6'000'000'000), 60.0);
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 90.0, 100.0, 6'000'000'000), 60.0);
    double const target = advanceFovTransition(&state, 90.0, 100.0, 6'000'000'000 + 100'000'000);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

TEST(AdvanceFovTransitionTest, PastTheTransitionTimeClampsAtTheTarget) {
    FovTransition state;
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 60.0, 100.0, 6'000'000'000), 60.0);
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 90.0, 100.0, 6'000'000'000), 60.0);
    double const target = advanceFovTransition(&state, 90.0, 100.0, 6'000'000'000 + 1'000'000'000);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

TEST(AdvanceFovTransitionTest, ZeroTransitionMsSnapsInstantlyOnANonFirstCall) {
    FovTransition state;
    // First call: snaps to 60 regardless of transition_ms.
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 60.0, 100.0, 1000), 60.0);
    double const target = advanceFovTransition(&state, 90.0, 0.0, 1000);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

TEST(AdvanceFovTransitionTest, NegativeTransitionMsBehavesLikeZero) {
    FovTransition state;
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 60.0, 100.0, 1000), 60.0);
    double const target = advanceFovTransition(&state, 90.0, -25.0, 1000);
    EXPECT_DOUBLE_EQ(target, 90.0);
}

// Retargeting mid-glide restarts the interpolation from the CURRENT value,
// not from the old target or the old start.
TEST(AdvanceFovTransitionTest, RetargetingMidGlideRestartsFromTheCurrentValue) {
    FovTransition state;
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 60.0, 100.0, 0), 60.0);  // snap to 60
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 90.0, 100.0, 0),
                     60.0);  // retarget 60 -> 90 at t=0
    double const halfway = advanceFovTransition(&state, 90.0, 100.0, 50'000'000);
    ASSERT_DOUBLE_EQ(halfway, 75.0);

    // Switch target again, still at the 50% mark: the new glide starts at 75.
    double const restart = advanceFovTransition(&state, 30.0, 100.0, 50'000'000);
    EXPECT_DOUBLE_EQ(restart, 75.0);

    double const finished = advanceFovTransition(&state, 30.0, 100.0, 150'000'000);
    EXPECT_DOUBLE_EQ(finished, 30.0);
}

TEST(AdvanceFovTransitionTest, NowBeforeStartStaysAtStartDeg) {
    FovTransition state;
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 50.0, 100.0, 10'000), 50.0);  // snap to 50
    // Retarget: start_deg = 50, start_ns = 10000.
    ASSERT_DOUBLE_EQ(advanceFovTransition(&state, 80.0, 100.0, 10'000), 50.0);
    double const target = advanceFovTransition(&state, 80.0, 100.0, 5'000);  // now < start_ns
    EXPECT_DOUBLE_EQ(target, 50.0);
}

// --------------------------------------------------------------------------
// verticalFovRad
// --------------------------------------------------------------------------

TEST(VerticalFovRadTest, SquareAspectReturnsExactlyTheHorizontalAngle) {
    EXPECT_NEAR(verticalFovRad(90.0, 1.0), k_pi / 2.0, 1e-12);
}

TEST(VerticalFovRadTest, NinetyDegreesAt16by9MatchesTheDocumentedValue) {
    EXPECT_NEAR(verticalFovRad(90.0, 16.0 / 9.0), 1.0246, 1e-3);
}

TEST(VerticalFovRadTest, MatchesTheDocumentedClosedFormAtSixtyDegreesFourByThree) {
    double const expected = 2.0 * std::atan(std::tan(degToRad(30.0)) * 0.75);
    EXPECT_NEAR(verticalFovRad(60.0, 4.0 / 3.0), expected, 1e-12);
}

TEST(VerticalFovRadTest, MonotonicIncreasingInHorizontalDegreesAtFixedAspect) {
    double const aspect = 16.0 / 9.0;
    double const low = verticalFovRad(30.0, aspect);
    double const mid = verticalFovRad(60.0, aspect);
    double const high = verticalFovRad(90.0, aspect);
    EXPECT_LT(low, mid);
    EXPECT_LT(mid, high);
}

TEST(VerticalFovRadTest, StrictlyDecreasingInAspectAtFixedDegrees) {
    double const square = verticalFovRad(90.0, 1.0);
    double const wide = verticalFovRad(90.0, 1.5);
    double const wider = verticalFovRad(90.0, 2.0);
    EXPECT_GT(square, wide);
    EXPECT_GT(wide, wider);
}

TEST(VerticalFovRadTest, ExtremeInputsStayFiniteAndInRange) {
    double const a = verticalFovRad(20.0, 2.0);
    double const b = verticalFovRad(120.0, 0.5);
    EXPECT_TRUE(std::isfinite(a));
    EXPECT_GT(a, 0.0);
    EXPECT_LT(a, k_pi);
    EXPECT_TRUE(std::isfinite(b));
    EXPECT_GT(b, 0.0);
    EXPECT_LT(b, k_pi);
}

// --------------------------------------------------------------------------
// crosshairOffsetYPx (playtest fixup: the crosshair reads the launch elevation)
// --------------------------------------------------------------------------

constexpr double k_fov = 1.0;  // any vertical FOV in (0, pi)
constexpr double k_h = 900.0;

TEST(CrosshairOffsetYPxTest, AnElevationEqualToTheCameraPitchIsCentred) {
    for (double const pitch : {-0.6, 0.0, 0.3}) {
        EXPECT_NEAR(crosshairOffsetYPx(pitch, pitch, k_fov, k_h), 0.0, 1e-9) << pitch;
    }
}

TEST(CrosshairOffsetYPxTest, AboveTheViewIsNegativeBelowIsPositive) {
    EXPECT_LT(crosshairOffsetYPx(0.2, 0.0, k_fov, k_h), 0.0);
    EXPECT_GT(crosshairOffsetYPx(-0.2, 0.0, k_fov, k_h), 0.0);
    EXPECT_LT(crosshairOffsetYPx(0.3, 0.1, k_fov, k_h), 0.0);
}

TEST(CrosshairOffsetYPxTest, TheFovEdgeMapsToTheScreenEdge) {
    EXPECT_NEAR(crosshairOffsetYPx(k_fov / 2.0, 0.0, k_fov, k_h), -k_h / 2.0, 1e-6);
    EXPECT_NEAR(crosshairOffsetYPx(-k_fov / 2.0, 0.0, k_fov, k_h), k_h / 2.0, 1e-6);
}

TEST(CrosshairOffsetYPxTest, OffScreenDirectionsClampToTheEdge) {
    for (double const e : {0.9, 1.5, 3.0, 10.0}) {
        EXPECT_DOUBLE_EQ(crosshairOffsetYPx(e, 0.0, k_fov, k_h), -k_h / 2.0) << e;
        EXPECT_DOUBLE_EQ(crosshairOffsetYPx(-e, 0.0, k_fov, k_h), k_h / 2.0) << e;
    }
}

TEST(CrosshairOffsetYPxTest, MonotonicInElevationAndSymmetric) {
    double prev = crosshairOffsetYPx(-0.5, 0.0, k_fov, k_h);
    for (double e = -0.45; e <= 0.5; e += 0.05) {
        double const now = crosshairOffsetYPx(e, 0.0, k_fov, k_h);
        EXPECT_LT(now, prev) << e;
        EXPECT_NEAR(now, -crosshairOffsetYPx(-e, 0.0, k_fov, k_h), 1e-9) << e;
        prev = now;
    }
}

TEST(CrosshairOffsetYPxTest, ScalesWithTheViewportHeight) {
    double const a = crosshairOffsetYPx(0.2, 0.0, k_fov, k_h);
    EXPECT_NEAR(crosshairOffsetYPx(0.2, 0.0, k_fov, 2.0 * k_h), 2.0 * a, 1e-9);
    EXPECT_DOUBLE_EQ(crosshairOffsetYPx(0.2, 0.0, k_fov, 0.0), 0.0);
}

}  // namespace
}  // namespace unbound::render
