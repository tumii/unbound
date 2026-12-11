/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The late-judgement helpers from their contract: backDate's lag formula and its one gravity term,
// frameAgent's frame and presence rules, and the judgedAt / landJudged split.

#include "src/unbound/physics/late_judge.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/late_action.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_tick_ns = 10'000'000;

TickPoint tickAt(std::int64_t index) { return tickFromNanos(index * k_tick_ns); }

LateImpulse impulse(std::int64_t tick_index, Speed dx, Speed dy, Speed dz) {
    return LateImpulse{.agent_id = 7, .tick = tickAt(tick_index), .velocity_delta = {dx, dy, dz}};
}

Length lenTol(Length expected) { return 1e-9 * (mp_units::abs(expected) + 1.0 * mm); }
Speed spdTol(Speed expected) { return 1e-9 * (mp_units::abs(expected) + 1.0 * mm / s); }

void expectBackDate(LateBackDate const& got, Vec3<Length> disp, Vec3<Speed> dv) {
    EXPECT_QUANTITY_NEAR(disp.x, got.displacement.x, lenTol(disp.x));
    EXPECT_QUANTITY_NEAR(disp.y, got.displacement.y, lenTol(disp.y));
    EXPECT_QUANTITY_NEAR(disp.z, got.displacement.z, lenTol(disp.z));
    EXPECT_QUANTITY_NEAR(dv.x, got.velocity_change.x, spdTol(dv.x));
    EXPECT_QUANTITY_NEAR(dv.y, got.velocity_change.y, spdTol(dv.y));
    EXPECT_QUANTITY_NEAR(dv.z, got.velocity_change.z, spdTol(dv.z));
}

// A supported author's height above the support is kept in whole mm per tick of the model (as
// step() stores the feet), so its vertical displacement is the closed form within half a mm per
// modelled tick.
void expectBackDateRoundedHeight(LateBackDate const& got, Vec3<Length> disp, Vec3<Speed> dv,
                                 double ticks) {
    EXPECT_QUANTITY_NEAR(disp.x, got.displacement.x, lenTol(disp.x));
    EXPECT_QUANTITY_NEAR(disp.y, got.displacement.y, lenTol(disp.y));
    EXPECT_QUANTITY_NEAR(disp.z, got.displacement.z, Length(0.5 * mm * (ticks + 1.0)));
    EXPECT_QUANTITY_NEAR(dv.x, got.velocity_change.x, spdTol(dv.x));
    EXPECT_QUANTITY_NEAR(dv.y, got.velocity_change.y, spdTol(dv.y));
    EXPECT_QUANTITY_NEAR(dv.z, got.velocity_change.z, spdTol(dv.z));
}

Vec3<Length> lagDisplacement(Vec3<Speed> dv, double lag) {
    SecondF64 const t = k_physics_tick;
    return {Length(dv.x * lag * t), Length(dv.y * lag * t), Length(dv.z * lag * t)};
}

Length gravityDrop(double lag) {
    SecondF64 const t = k_physics_tick;
    return Length(k_gravity * t * t * lag * (lag + 1.0) / 2.0);
}

Vec3<Speed> zeroSpeed() { return {0.0 * m / s, 0.0 * m / s, 0.0 * m / s}; }
Vec3<Length> zeroLength() { return {0.0 * m, 0.0 * m, 0.0 * m}; }

// ---- backDate ----

TEST(BackDateTest, EmptySpanGivesZero) {
    expectBackDate(backDate({}, tickAt(100), true), zeroLength(), zeroSpeed());
}

TEST(BackDateTest, ImpulseAtOrAfterNowIsNotCounted) {
    std::vector<LateImpulse> const at_now{impulse(100, 1.0 * m / s, 2.0 * m / s, 5.0 * m / s)};
    expectBackDate(backDate(at_now, tickAt(100), true), zeroLength(), zeroSpeed());
    std::vector<LateImpulse> const after{impulse(101, 1.0 * m / s, 2.0 * m / s, 5.0 * m / s)};
    expectBackDate(backDate(after, tickAt(100), false), zeroLength(), zeroSpeed());
}

TEST(BackDateTest, UnsupportedAuthorGetsLagDisplacementOnlyForAnyVerticalSign) {
    for (double const dz : {3.0, 0.0, -2.0}) {
        Vec3<Speed> const dv{1.5 * m / s, -0.5 * m / s, dz * m / s};
        std::vector<LateImpulse> const imps{impulse(95, dv.x, dv.y, dv.z)};
        expectBackDate(backDate(imps, tickAt(100), false), lagDisplacement(dv, 5.0), zeroSpeed());
    }
}

TEST(BackDateTest, SupportedAuthorWithoutLiftGetsNoGravityTerm) {
    Vec3<Speed> const dv{1.0 * m / s, 2.0 * m / s, 0.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(97, dv.x, dv.y, dv.z)};
    expectBackDate(backDate(imps, tickAt(100), true), lagDisplacement(dv, 3.0), zeroSpeed());
}

TEST(BackDateTest, SupportedAuthorsDownwardPartIsHeldByTheSupport) {
    // The support stops the in-time author's fall at once and bounces it back at the agents'
    // restitution: the downward part the late author was given is taken back, the bounce kept,
    // and the bounce rises (within the ground tolerance, so without gravity) over the lag.
    Vec3<Speed> const dv{1.0 * m / s, 2.0 * m / s, -2.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(97, dv.x, dv.y, dv.z)};
    Speed const bounce = -dv.z * k_impact_bounce_fraction;
    Vec3<Length> disp = lagDisplacement(dv, 3.0);
    disp.z = Length(bounce * (3.0 * k_physics_tick));
    expectBackDateRoundedHeight(backDate(imps, tickAt(100), true), disp,
                                {0.0 * m / s, 0.0 * m / s, bounce - dv.z}, 3.0);
}

TEST(BackDateTest, SupportedLiftLargerThanLagGravityLosesLagGravity) {
    std::int64_t const lag = 3;
    Speed const lag_gravity = k_gravity * (static_cast<double>(lag) * k_physics_tick);
    Vec3<Speed> const dv{0.0 * m / s, 0.0 * m / s, lag_gravity * 10.0};
    std::vector<LateImpulse> const imps{impulse(100 - lag, dv.x, dv.y, dv.z)};
    Vec3<Length> disp = lagDisplacement(dv, lag);
    disp.z -= gravityDrop(lag);
    expectBackDateRoundedHeight(backDate(imps, tickAt(100), true), disp,
                                {0.0 * m / s, 0.0 * m / s, -lag_gravity}, lag);
}

TEST(BackDateTest, SupportedLiftSmallerThanLagGravityLosesTheWholeLift) {
    // The in-time author lands well before now: it is back on the support, and of its lift only
    // the landing's bounce (at most the restitution of the lift and one tick of gravity) is left.
    std::int64_t const lag = 10;
    Speed const lag_gravity = k_gravity * (static_cast<double>(lag) * k_physics_tick);
    Vec3<Speed> const dv{0.5 * m / s, 0.0 * m / s, lag_gravity * 0.25};
    std::vector<LateImpulse> const imps{impulse(100 - lag, dv.x, dv.y, dv.z)};
    LateBackDate const got = backDate(imps, tickAt(100), true);
    Vec3<Length> const disp = lagDisplacement(dv, lag);
    EXPECT_QUANTITY_NEAR(disp.x, got.displacement.x, lenTol(disp.x));
    EXPECT_QUANTITY_NEAR(disp.y, got.displacement.y, lenTol(disp.y));
    Length const late_travel_z(dv.z * k_physics_tick);
    EXPECT_QUANTITY_NEAR(-late_travel_z, got.displacement.z, lenTol(late_travel_z));
    EXPECT_QUANTITY_NEAR(0.0 * m / s, got.velocity_change.x, spdTol(0.0 * m / s));
    EXPECT_QUANTITY_NEAR(0.0 * m / s, got.velocity_change.y, spdTol(0.0 * m / s));
    Speed const most_bounce = (dv.z + k_gravity * k_physics_tick) * k_impact_bounce_fraction;
    EXPECT_GE(got.velocity_change.z, -dv.z);
    EXPECT_LE(got.velocity_change.z, -dv.z + most_bounce);
}

TEST(BackDateTest, SupportedLiftEqualToLagGravityLosesExactlyIt) {
    std::int64_t const lag = 4;
    Speed const lag_gravity = k_gravity * (static_cast<double>(lag) * k_physics_tick);
    Vec3<Speed> const dv{0.0 * m / s, 0.0 * m / s, lag_gravity};
    std::vector<LateImpulse> const imps{impulse(100 - lag, dv.x, dv.y, dv.z)};
    Vec3<Length> disp = lagDisplacement(dv, lag);
    disp.z -= gravityDrop(lag);
    expectBackDateRoundedHeight(backDate(imps, tickAt(100), true), disp,
                                {0.0 * m / s, 0.0 * m / s, -dv.z}, lag);
}

TEST(BackDateTest, LagIsWholeTicksRoundedDown) {
    Vec3<Speed> const dv{2.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    // 2.5 ticks back: L = 2.
    std::vector<LateImpulse> const imps{LateImpulse{
        .agent_id = 7, .tick = tickFromNanos(100 * k_tick_ns - 25'000'000), .velocity_delta = dv}};
    expectBackDate(backDate(imps, tickAt(100), false), lagDisplacement(dv, 2.0), zeroSpeed());
    // Less than a tick back: L = 0, nothing moves.
    std::vector<LateImpulse> const sub{LateImpulse{
        .agent_id = 7, .tick = tickFromNanos(100 * k_tick_ns - 4'000'000), .velocity_delta = dv}};
    expectBackDate(backDate(sub, tickAt(100), false), zeroLength(), zeroSpeed());
}

TEST(BackDateTest, LagBoundariesOneTickAndLateWindow) {
    for (std::int64_t const lag : {std::int64_t{1}, std::int64_t{k_action_late_window_ticks}}) {
        Vec3<Speed> const dv{1.0 * m / s, 0.0 * m / s, 4.0 * m / s};
        std::vector<LateImpulse> const imps{impulse(200 - lag, dv.x, dv.y, dv.z)};
        Speed const lag_gravity = k_gravity * (static_cast<double>(lag) * k_physics_tick);
        Vec3<Length> disp = lagDisplacement(dv, static_cast<double>(lag));
        disp.z -= gravityDrop(static_cast<double>(lag));
        Speed const lost = lag_gravity < dv.z ? lag_gravity : dv.z;
        expectBackDateRoundedHeight(backDate(imps, tickAt(200), true), disp,
                                    {0.0 * m / s, 0.0 * m / s, -lost}, static_cast<double>(lag));
    }
}

TEST(BackDateTest, SeveralImpulsesDisplacementsAdd) {
    Vec3<Speed> const a{1.0 * m / s, 0.0 * m / s, -1.0 * m / s};
    Vec3<Speed> const b{0.0 * m / s, 3.0 * m / s, 0.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(98, a.x, a.y, a.z), impulse(95, b.x, b.y, b.z)};
    Vec3<Length> const disp = lagDisplacement(a, 2.0) + lagDisplacement(b, 5.0);
    // Unsupported: the downward part of `a` is not held by a support.
    expectBackDate(backDate(imps, tickAt(100), false), disp, zeroSpeed());
}

TEST(BackDateTest, TwoLiftsTakeGravityOnceWithLargestLagAndSummedLift) {
    Vec3<Speed> const a{0.0 * m / s, 0.0 * m / s, 0.2 * m / s};
    Vec3<Speed> const b{0.0 * m / s, 0.0 * m / s, 0.3 * m / s};
    std::vector<LateImpulse> const imps{impulse(98, a.x, a.y, a.z), impulse(94, b.x, b.y, b.z)};
    double const big_l = 6.0;
    Vec3<Length> disp = lagDisplacement(a, 2.0) + lagDisplacement(b, big_l);
    disp.z -= gravityDrop(big_l);
    // The author is still airborne at `now`: it has lost the lag's gravity once (not once per
    // lift).
    Speed const lag_gravity = k_gravity * (big_l * k_physics_tick);
    expectBackDateRoundedHeight(backDate(imps, tickAt(100), true), disp,
                                {0.0 * m / s, 0.0 * m / s, -lag_gravity}, big_l);
}

TEST(BackDateTest, NonLiftingImpulseLagDoesNotSetGravityLag) {
    Vec3<Speed> const lift{0.0 * m / s, 0.0 * m / s, 5.0 * m / s};
    Vec3<Speed> const flat{2.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(97, lift.x, lift.y, lift.z),
                                        impulse(85, flat.x, flat.y, flat.z)};
    Vec3<Length> disp = lagDisplacement(lift, 3.0) + lagDisplacement(flat, 15.0);
    disp.z -= gravityDrop(3.0);
    Speed const lag_gravity = k_gravity * (3.0 * k_physics_tick);
    expectBackDateRoundedHeight(backDate(imps, tickAt(100), true), disp,
                                {0.0 * m / s, 0.0 * m / s, -lag_gravity}, 15.0);
}

TEST(BackDateTest, ImpulseAtNowAmongCountedOnesIsIgnored) {
    Vec3<Speed> const counted{1.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(96, counted.x, counted.y, counted.z),
                                        impulse(100, 0.0 * m / s, 0.0 * m / s, 9.0 * m / s)};
    // The ignored one lifts; ignored, it neither moves the author nor adds a gravity term.
    expectBackDate(backDate(imps, tickAt(100), true), lagDisplacement(counted, 4.0), zeroSpeed());
}

// ---- backDate's supported model: stages, landings and lift-off ----

// The vertical in-time path late_judge.hpp's supported model gives one impulse `dz` at the tick
// `lag` ticks before now, on flat ground without friction: travel `d`, velocity `u`, height `h`.
struct VerticalPath {
    Length d;
    Speed u;
    double h_mm = 0.0;
};

VerticalPath inTimeVertical(Speed dz, int lag, LateImpulseStage stage) {
    double const t = k_physics_tick.numerical_value_in(s);
    double const g = k_gravity.numerical_value_in(m / (s * s));
    double const lift = dz.numerical_value_in(m / s);
    double u = 0.0;
    double d_mm = 0.0;
    double h_mm = 0.0;
    for (int tau = 0; tau <= lag; ++tau) {
        if (h_mm > k_ground_epsilon_mm) u -= g * t;
        if (tau == 0 && stage == LateImpulseStage::k_in_step) u += lift;
        double const raw = h_mm + u * t * 1000.0;
        d_mm += u * t * 1000.0;
        double const next = std::max(0.0, std::round(raw));
        if (raw < 0.0) u -= u * (1.0 + k_impact_bounce_fraction);
        d_mm += next - raw;
        h_mm = next;
        if (tau == 0 && stage == LateImpulseStage::k_after_step) u += lift;
    }
    return {d_mm * mm, u * m / s, h_mm};
}

LateImpulse staged(std::int64_t tick_index, Speed dz, LateImpulseStage stage) {
    return LateImpulse{.agent_id = 7,
                       .tick = tickAt(tick_index),
                       .velocity_delta = {0.0 * m / s, 0.0 * m / s, dz},
                       .stage = stage};
}

TEST(BackDateStageTest, ASupportedAfterStepLiftStartsFromTheGroundOnTheTickAfterItsOwn) {
    int const lag = 5;
    Speed const dz = 3.0 * m / s;
    std::vector<LateImpulse> const after{staged(100 - lag, dz, LateImpulseStage::k_after_step)};
    LateBackDate const got = backDate(after, tickAt(100), true);
    VerticalPath const want = inTimeVertical(dz, lag, LateImpulseStage::k_after_step);
    // An after-step change has not moved the late author yet: its late travel is zero.
    expectBackDateRoundedHeight(got, {0.0 * m, 0.0 * m, want.d},
                                {0.0 * m / s, 0.0 * m / s, want.u - dz}, lag);
    EXPECT_TRUE(got.lifted_off);
    EXPECT_GT(want.h_mm, k_ground_epsilon_mm) << "setup: the in-time author is off the ground";

    // The same in-time path as an in-step lift one tick later, whose late travel is one tick of it.
    std::vector<LateImpulse> const in_step{staged(100 - lag + 1, dz, LateImpulseStage::k_in_step)};
    LateBackDate const later = backDate(in_step, tickAt(100), true);
    Length const late_travel(dz * k_physics_tick);
    EXPECT_QUANTITY_NEAR(later.displacement.z + late_travel, got.displacement.z, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(later.velocity_change.z, got.velocity_change.z, 1e-9 * m / s);
    EXPECT_TRUE(later.lifted_off);
}

TEST(BackDateStageTest, ALargeChangeIntoTheSupportBouncesAtRestitutionAndLiftsOff) {
    // A blast at the author's feet: far into the support, after the step.
    int const lag = 5;
    Speed const dz = -20.0 * m / s;
    std::vector<LateImpulse> const imps{staged(100 - lag, dz, LateImpulseStage::k_after_step)};
    LateBackDate const got = backDate(imps, tickAt(100), true);
    VerticalPath const want = inTimeVertical(dz, lag, LateImpulseStage::k_after_step);
    ASSERT_GT(want.h_mm, k_ground_epsilon_mm) << "setup: the bounce must lift the author";
    EXPECT_TRUE(got.lifted_off);
    EXPECT_GT(got.displacement.z, 0.0 * m);
    EXPECT_GT(got.velocity_change.z, 0.0 * m / s);
    expectBackDateRoundedHeight(got, {0.0 * m, 0.0 * m, want.d},
                                {0.0 * m / s, 0.0 * m / s, want.u - dz}, lag);
}

TEST(BackDateStageTest, LiftedOffIsFalseWhenTheInTimeAuthorStandsAtNow) {
    // No counted impulse.
    EXPECT_FALSE(backDate({}, tickAt(100), true).lifted_off);
    // An airborne author, whatever its lift.
    std::vector<LateImpulse> const lift{staged(95, 3.0 * m / s, LateImpulseStage::k_in_step)};
    EXPECT_FALSE(backDate(lift, tickAt(100), false).lifted_off);
    // A level change keeps the author on the ground.
    std::vector<LateImpulse> const level{impulse(95, 2.0 * m / s, 0.0 * m / s, 0.0 * m / s)};
    EXPECT_FALSE(backDate(level, tickAt(100), true).lifted_off);
    // A small lift the in-time author has landed from well before now.
    int const lag = 19;
    Speed const small = 0.3 * m / s;
    ASSERT_LE(inTimeVertical(small, lag, LateImpulseStage::k_in_step).h_mm, k_ground_epsilon_mm)
        << "setup: the in-time author must have landed";
    std::vector<LateImpulse> const landed{staged(100 - lag, small, LateImpulseStage::k_in_step)};
    EXPECT_FALSE(backDate(landed, tickAt(100), true).lifted_off);
}

// ---- backDate with ground friction ----

constexpr PerSecondF64 k_friction = 6.0 / s;

double keep() { return 1.0 - (k_friction * k_physics_tick).numerical_value_in(mp_units::one); }

double keptSum(int lag) {
    double sum = 0.0;
    double rj = 1.0;
    for (int j = 1; j <= lag; ++j) {
        rj *= keep();
        sum += rj;
    }
    return sum;
}

double keptPow(int lag) {
    double rj = 1.0;
    for (int j = 1; j <= lag; ++j) rj *= keep();
    return rj;
}

// What one counted impulse on the ground contributes with normal `n`: the normal part moves
// unchanged, the tangential part decays by r per tick.
LateBackDate frictionShare(Vec3<Speed> dv, Vec3<double> n, int lag) {
    double const along = dv.x.numerical_value_in(m / s) * n.x +
                         dv.y.numerical_value_in(m / s) * n.y +
                         dv.z.numerical_value_in(m / s) * n.z;
    Vec3<Speed> const dn{along * n.x * m / s, along * n.y * m / s, along * n.z * m / s};
    Vec3<Speed> const dt = dv - dn;
    SecondF64 const t = k_physics_tick;
    LateBackDate out;
    out.displacement =
        Vec3<Length>(dn * (static_cast<double>(lag) * t)) + Vec3<Length>(dt * (t * keptSum(lag)));
    out.velocity_change = dt * -(1.0 - keptPow(lag));
    return out;
}

Vec3<double> const k_up{0.0, 0.0, 1.0};

TEST(BackDateFrictionTest, GroundedLevelImpulseDecaysTangentiallyOverTheLag) {
    Vec3<Speed> const dv{2.0 * m / s, -1.0 * m / s, 0.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(95, dv.x, dv.y, dv.z)};
    LateBackDate const want = frictionShare(dv, k_up, 5);
    expectBackDate(backDate(imps, tickAt(100), true, k_friction, k_up), want.displacement,
                   want.velocity_change);
}

TEST(BackDateFrictionTest, NormalPartIsHeldByTheSupportTangentialPartDecays) {
    // A downward impulse on flat ground: the support holds its normal (vertical) part (its bounce
    // too slow to raise the whole-mm height), its tangential part decays.
    Vec3<Speed> const dv{1.0 * m / s, 0.0 * m / s, -0.2 * m / s};
    std::vector<LateImpulse> const imps{impulse(90, dv.x, dv.y, dv.z)};
    LateBackDate want = frictionShare(dv, k_up, 10);
    want.displacement.z = 0.0 * m;
    want.velocity_change.z = -dv.z * (1.0 + k_impact_bounce_fraction);
    expectBackDate(backDate(imps, tickAt(100), true, k_friction, k_up), want.displacement,
                   want.velocity_change);
}

TEST(BackDateFrictionTest, ATiltedNormalSplitsAlongThatNormal) {
    Vec3<double> const n{0.6, 0.0, 0.8};
    // Along the tilted support (no part off it), so the author stays on it.
    Vec3<Speed> const dv{0.8 * m / s, 0.0 * m / s, -0.6 * m / s};
    std::vector<LateImpulse> const imps{impulse(97, dv.x, dv.y, dv.z)};
    LateBackDate const want = frictionShare(dv, n, 3);
    expectBackDate(backDate(imps, tickAt(100), true, k_friction, n), want.displacement,
                   want.velocity_change);
}

TEST(BackDateFrictionTest, EachImpulseDecaysOverItsOwnLag) {
    Vec3<Speed> const a{1.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    Vec3<Speed> const b{0.0 * m / s, 3.0 * m / s, 0.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(99, a.x, a.y, a.z), impulse(81, b.x, b.y, b.z)};
    LateBackDate const wa = frictionShare(a, k_up, 1);
    LateBackDate const wb = frictionShare(b, k_up, 19);
    expectBackDate(backDate(imps, tickAt(100), true, k_friction, k_up),
                   wa.displacement + wb.displacement, wa.velocity_change + wb.velocity_change);
}

TEST(BackDateFrictionTest, ZeroFrictionIsTheFrictionFreeRule) {
    Vec3<Speed> const dv{2.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(95, dv.x, dv.y, dv.z)};
    expectBackDate(backDate(imps, tickAt(100), true, 0.0 / s, k_up), lagDisplacement(dv, 5.0),
                   zeroSpeed());
}

TEST(BackDateFrictionTest, AnUnsupportedAuthorGetsNoFriction) {
    Vec3<Speed> const dv{2.0 * m / s, 0.0 * m / s, 0.0 * m / s};
    std::vector<LateImpulse> const imps{impulse(95, dv.x, dv.y, dv.z)};
    expectBackDate(backDate(imps, tickAt(100), false, k_friction, k_up), lagDisplacement(dv, 5.0),
                   zeroSpeed());
}

TEST(BackDateFrictionTest, ALiftThatLeavesTheGroundGetsNoFriction) {
    int const lag = 3;
    Speed const lag_gravity = k_gravity * (static_cast<double>(lag) * k_physics_tick);
    Vec3<Speed> const dv{2.0 * m / s, 0.0 * m / s, lag_gravity * 10.0};
    std::vector<LateImpulse> const imps{impulse(100 - lag, dv.x, dv.y, dv.z)};
    Vec3<Length> disp = lagDisplacement(dv, lag);
    disp.z -= gravityDrop(lag);
    expectBackDateRoundedHeight(backDate(imps, tickAt(100), true, k_friction, k_up), disp,
                                {0.0 * m / s, 0.0 * m / s, -lag_gravity}, lag);
}

TEST(BackDateFrictionTest, ALiftTooSmallToLeaveTheGroundKeepsFriction) {
    // A lift of under half a mm per tick never raises the whole-mm height off the support: the
    // author stays on the ground, its tangential part decays and its small lift is kept.
    int const lag = 10;
    Vec3<Speed> const dv{2.0 * m / s, 0.0 * m / s, 0.04 * m / s};
    std::vector<LateImpulse> const imps{LateImpulse{.agent_id = 7,
                                                    .tick = tickAt(100 - lag),
                                                    .velocity_delta = dv,
                                                    .stage = LateImpulseStage::k_after_step}};
    LateBackDate want = frictionShare(dv, k_up, lag);
    want.displacement.z = 0.0 * m;
    expectBackDate(backDate(imps, tickAt(100), true, k_friction, k_up), want.displacement,
                   want.velocity_change);
}

// ---- frameAgent ----

void expectSamePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    EXPECT_QUANTITY_EQ(a.x, b.x);
    EXPECT_QUANTITY_EQ(a.y, b.y);
    EXPECT_QUANTITY_EQ(a.z, b.z);
}

PlayerState agentWithId(std::uint64_t id, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = Vec3Point<ExactLength>{} + Vec3<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    return p;
}

TEST(FrameAgentTest, FindsEntryInsideTheFrameSpan) {
    std::vector<PlayerState> const a{agentWithId(1, 10), agentWithId(2, 20)};
    std::vector<PlayerState> const b{agentWithId(2, 30), agentWithId(1, 40)};
    std::vector<LateJudgeFrame> const frames{{tickAt(5), a}, {tickAt(6), b}};
    EXPECT_EQ(frameAgent(frames, tickAt(5), tickAt(8), 2), &a[1]);
    EXPECT_EQ(frameAgent(frames, tickAt(6), tickAt(8), 1), &b[1]);
}

TEST(FrameAgentTest, NoFrameAtTickGivesNull) {
    std::vector<PlayerState> const a{agentWithId(1, 10)};
    std::vector<LateJudgeFrame> const frames{{tickAt(5), a}};
    EXPECT_EQ(frameAgent(frames, tickAt(4), tickAt(8), 1), nullptr);
}

TEST(FrameAgentTest, FrameLackingIdGivesNull) {
    std::vector<PlayerState> const a{agentWithId(1, 10)};
    std::vector<LateJudgeFrame> const frames{{tickAt(5), a}};
    EXPECT_EQ(frameAgent(frames, tickAt(5), tickAt(8), 2), nullptr);
}

TEST(FrameAgentTest, LaterFrameLackingIdGivesNull) {
    std::vector<PlayerState> const a{agentWithId(1, 10)};
    std::vector<PlayerState> const gone{agentWithId(3, 10)};
    std::vector<PlayerState> const back{agentWithId(1, 10)};
    std::vector<LateJudgeFrame> const frames{{tickAt(5), a}, {tickAt(6), gone}, {tickAt(7), back}};
    EXPECT_EQ(frameAgent(frames, tickAt(5), tickAt(8), 1), nullptr);
    EXPECT_EQ(frameAgent(frames, tickAt(7), tickAt(8), 1), &back[0]);
}

TEST(FrameAgentTest, FrameAtOrAfterNowLackingIdIsIgnored) {
    std::vector<PlayerState> const a{agentWithId(1, 10)};
    std::vector<PlayerState> const gone{};
    std::vector<LateJudgeFrame> const frames{{tickAt(5), a}, {tickAt(8), gone}, {tickAt(9), gone}};
    EXPECT_EQ(frameAgent(frames, tickAt(5), tickAt(8), 1), &a[0]);
}

TEST(FrameAgentTest, TickAtOrAfterNowGivesNull) {
    std::vector<PlayerState> const a{agentWithId(1, 10)};
    std::vector<LateJudgeFrame> const frames{{tickAt(8), a}, {tickAt(9), a}};
    EXPECT_EQ(frameAgent(frames, tickAt(8), tickAt(8), 1), nullptr);
    EXPECT_EQ(frameAgent(frames, tickAt(9), tickAt(8), 1), nullptr);
}

TEST(FrameAgentTest, DuplicateFramesAtTickFirstWins) {
    std::vector<PlayerState> const first{agentWithId(1, 10)};
    std::vector<PlayerState> const second{agentWithId(1, 99)};
    std::vector<LateJudgeFrame> const frames{{tickAt(5), first}, {tickAt(5), second}};
    EXPECT_EQ(frameAgent(frames, tickAt(5), tickAt(8), 1), &first[0]);
}

// ---- judgedAt / landJudged ----

PlayerState livePlayer() {
    PlayerState p = agentWithId(4, 1000);
    p.spawn.team_id = 1;
    p.live.body.velocity = {100 * mm / s, 0 * mm / s, 50 * mm / s};
    p.live.body.grounded = true;
    p.live.vitals.armor = 80;
    p.live.vitals.shield = 30;
    p.live.slots.current = 2;
    p.live.arm.items_ready = 3;
    p.live.grapple.target_id = 11;
    p.live.melee.swing_yaw = 123;
    p.live.look.view_yaw = 1000;
    p.live.look.view_pitch = -200;
    p.live.look.laser_on = true;
    return p;
}

PlayerState framedPlayer() {
    PlayerState p = agentWithId(4, -5000);
    // A frame's other fields must not leak into the judged copy.
    p.spawn.team_id = 2;
    p.live.body.velocity = {-300 * mm / s, 40 * mm / s, -10 * mm / s};
    p.live.body.grounded = false;
    p.live.vitals.armor = 5;
    p.live.slots.current = 0;
    p.live.look.view_yaw = 4000;
    p.live.look.view_pitch = 700;
    p.live.look.laser_on = false;
    return p;
}

TEST(JudgedAtTest, BodyAndViewFromFrameEverythingElseLive) {
    PlayerState const live = livePlayer();
    PlayerState const framed = framedPlayer();
    PlayerState const j = judgedAt(live, framed);
    expectSamePoint(j.live.body.position, framed.live.body.position);
    EXPECT_QUANTITY_EQ(framed.live.body.velocity.x, j.live.body.velocity.x);
    EXPECT_EQ(j.live.body.grounded, framed.live.body.grounded);
    EXPECT_EQ(j.live.look.view_yaw, framed.live.look.view_yaw);
    EXPECT_EQ(j.live.look.view_pitch, framed.live.look.view_pitch);
    EXPECT_EQ(j.spawn.team_id, live.spawn.team_id);
    EXPECT_EQ(j.live.vitals.armor, live.live.vitals.armor);
    EXPECT_EQ(j.live.slots.current, live.live.slots.current);
    EXPECT_EQ(j.live.arm.items_ready, live.live.arm.items_ready);
    EXPECT_EQ(j.live.grapple.target_id, live.live.grapple.target_id);
    EXPECT_EQ(j.live.melee.swing_yaw, live.live.melee.swing_yaw);
    EXPECT_EQ(j.live.look.laser_on, live.live.look.laser_on);
}

TEST(LandJudgedTest, UnchangedJudgementIsANoOp) {
    PlayerState live = livePlayer();
    PlayerState const before = live;
    PlayerState const framed = framedPlayer();
    Vec3<ExactSpeed> const change = landJudged(live, judgedAt(live, framed), framed);
    EXPECT_QUANTITY_EQ(0 * mm / s, change.x);
    EXPECT_QUANTITY_EQ(0 * mm / s, change.y);
    EXPECT_QUANTITY_EQ(0 * mm / s, change.z);
    expectSamePoint(live.live.body.position, before.live.body.position);
    EXPECT_QUANTITY_EQ(before.live.body.velocity.x, live.live.body.velocity.x);
    EXPECT_EQ(live.live.look.view_yaw, before.live.look.view_yaw);
    EXPECT_EQ(live.live.vitals.armor, before.live.vitals.armor);
}

TEST(LandJudgedTest, KeepsLiveBodyAndViewButAddsTheVelocityDelta) {
    PlayerState live = livePlayer();
    PlayerState const before = live;
    PlayerState const framed = framedPlayer();
    PlayerState judged = judgedAt(live, framed);
    Vec3<ExactSpeed> const delta{70 * mm / s, -20 * mm / s, 900 * mm / s};
    judged.live.body.velocity = judged.live.body.velocity + delta;
    judged.live.body.position =
        judged.live.body.position + Vec3<ExactLength>{1 * mm, 2 * mm, 3 * mm};
    judged.live.look.view_yaw = 9;
    Vec3<ExactSpeed> const change = landJudged(live, judged, framed);
    EXPECT_QUANTITY_EQ(delta.x, change.x);
    EXPECT_QUANTITY_EQ(delta.y, change.y);
    EXPECT_QUANTITY_EQ(delta.z, change.z);
    expectSamePoint(live.live.body.position, before.live.body.position);
    EXPECT_EQ(live.live.body.grounded, before.live.body.grounded);
    EXPECT_QUANTITY_EQ(before.live.body.velocity.x + delta.x, live.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(before.live.body.velocity.y + delta.y, live.live.body.velocity.y);
    EXPECT_QUANTITY_EQ(before.live.body.velocity.z + delta.z, live.live.body.velocity.z);
    EXPECT_EQ(live.live.look.view_yaw, before.live.look.view_yaw);
    EXPECT_EQ(live.live.look.view_pitch, before.live.look.view_pitch);
}

TEST(LandJudgedTest, VitalsAndOtherFieldsChangedByJudgementLand) {
    PlayerState live = livePlayer();
    PlayerState const framed = framedPlayer();
    PlayerState judged = judgedAt(live, framed);
    judged.live.vitals.armor = 12;
    judged.live.vitals.shield = 0;
    judged.live.vitals.overcharge_remaining_ns = 500'000'000 * ns;
    judged.live.look.laser_on = false;
    judged.live.projectiles_spawned = 6;
    landJudged(live, judged, framed);
    EXPECT_EQ(live.live.vitals.armor, 12);
    EXPECT_EQ(live.live.vitals.shield, 0);
    EXPECT_QUANTITY_EQ(500'000'000 * ns, live.live.vitals.overcharge_remaining_ns);
    EXPECT_FALSE(live.live.look.laser_on);
    EXPECT_EQ(live.live.projectiles_spawned, 6U);
}

}  // namespace
}  // namespace unbound
