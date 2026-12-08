/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/look_rig.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr double k_cap = k_aim_frame_max_elevation;
constexpr double k_deg = k_look_degree;

double mmOf(Length v) { return v.numerical_value_in(mm); }

// Integer degrees in [from, to].
std::vector<double> degrees(double from, double to, double step) {
    std::vector<double> out;
    for (double d = from; d <= to + 1e-9; d += step) out.push_back(d);
    return out;
}

FrameOffsetMm at(I32 forward, I32 up) {
    return FrameOffsetMm{.right = 0 * mm, .forward = forward * mm, .up = up * mm};
}

double distance(LookOffset const& a, LookOffset const& b) {
    return std::hypot(mmOf(a.forward - b.forward), mmOf(a.up - b.up));
}

// --- lookPose ---

TEST(LookPoseTest, ALevelLookIsTheRestPoseExactly) { EXPECT_EQ(lookPose(0.0), LookPose{}); }

TEST(LookPoseTest, TheTorsoBendIsNonIncreasingInTheLookPitch) {
    double previous = std::numeric_limits<double>::infinity();
    for (double const d : degrees(-95.0, 95.0, 0.1)) {
        double const torso = lookPose(d * k_deg).torso_pitch;
        EXPECT_LE(torso, previous) << "pitch " << d;
        previous = torso;
    }
}

TEST(LookPoseTest, TheTorsoIsUprightFromLevelUpToTheKneeBendsForwardDownAndLeansBackUp) {
    EXPECT_EQ(lookPose(1.0 * k_deg).torso_pitch, 0.0);
    EXPECT_EQ(lookPose(30.0 * k_deg).torso_pitch, 0.0);
    // The largest sampled pitch at which the torso is still upright: the upright band reaches it
    // from level without a gap.
    double largest_upright = 0.0;
    for (double const d : degrees(0.0, 89.0, 0.1)) {
        if (lookPose(d * k_deg).torso_pitch != 0.0) break;
        largest_upright = d;
    }
    for (double const d : degrees(0.0, largest_upright, 0.1)) {
        EXPECT_EQ(lookPose(d * k_deg).torso_pitch, 0.0) << "pitch " << d;
    }
    EXPECT_GE(largest_upright, 30.0);
    for (double const d : degrees(-89.0, -0.1, 0.1)) {
        EXPECT_GT(lookPose(d * k_deg).torso_pitch, 0.0) << "pitch " << d;
    }
    EXPECT_LT(lookPose(k_cap).torso_pitch, 0.0);
    EXPECT_LT(lookPose(k_cap - 1.0 * k_deg).torso_pitch, 0.0);
}

TEST(LookPoseTest, TheTorsoReachesItsDocumentedExtremes) {
    EXPECT_DOUBLE_EQ(lookPose(-k_cap).torso_pitch, k_look_bend_down_max);
    EXPECT_DOUBLE_EQ(lookPose(k_cap).torso_pitch, -k_look_lean_back_max);
}

TEST(LookPoseTest, BothFieldsAreContinuousInThePitch) {
    LookPose previous = lookPose(-95.0 * k_deg);
    for (double const d : degrees(-95.0 + 0.01, 95.0, 0.01)) {
        LookPose const pose = lookPose(d * k_deg);
        EXPECT_LT(std::abs(pose.torso_pitch - previous.torso_pitch), 0.01) << "pitch " << d;
        EXPECT_LT(std::abs(pose.head_pitch - previous.head_pitch), 0.01) << "pitch " << d;
        previous = pose;
    }
}

TEST(LookPoseTest, BeyondTheCapThePoseIsConstant) {
    for (double const d : {90.0, 95.0, 180.0}) {
        EXPECT_EQ(lookPose(d * k_deg), lookPose(k_cap)) << d;
        EXPECT_EQ(lookPose(-d * k_deg), lookPose(-k_cap)) << d;
    }
}

TEST(LookPoseTest, TheHeadStaysWithinTheNeckLimits) {
    for (double const d : degrees(-95.0, 95.0, 0.1)) {
        double const head = lookPose(d * k_deg).head_pitch;
        EXPECT_GE(head, -k_look_neck_down_limit) << "pitch " << d;
        EXPECT_LE(head, k_look_neck_up_limit) << "pitch " << d;
    }
}

// The documented upper edge F of the range on which the head follows an upward look.
double followTop() {
    double const rate = k_look_lean_back_max / (k_cap - k_look_bend_knee);
    return (k_look_neck_up_limit - k_look_bend_knee * rate) / (1.0 - rate);
}

void expectFollowsDown(double view_pitch) {
    LookPose const pose = lookPose(view_pitch);
    EXPECT_NEAR(pose.head_pitch - pose.torso_pitch, std::clamp(view_pitch, -k_cap, k_cap), 1e-12)
        << "view pitch " << view_pitch;
    EXPECT_GT(pose.head_pitch, -k_look_neck_down_limit) << "view pitch " << view_pitch;
}

// Looking down the neck limit is never reached: the head's world pitch is the clamped look for
// every view pitch in [-pi/2, 0], beyond the cap included.
TEST(LookPoseTest, LookingDownTheHeadFollowsTheLookAllTheWayAndNeverReachesTheNeckLimit) {
    constexpr int k_steps = 9000;
    for (int i = 0; i <= k_steps; ++i) expectFollowsDown(-(std::numbers::pi / 2.0) * i / k_steps);
}

TEST(LookPoseTest, LookingDownTheHeadFollowsTheLookAtAndAroundEachBoundary) {
    for (double const edge : {0.0, -k_look_bend_start, -k_cap}) {
        for (double const p : {edge, std::nextafter(edge, -1.0), std::nextafter(edge, 1.0),
                               edge - 1e-6, edge + 1e-6}) {
            if (p > 0.0) continue;
            expectFollowsDown(p);
        }
    }
}

TEST(LookPoseTest, LookingUpTheHeadsWorldPitchIsTheLookUpToTheFollowTop) {
    double const top = followTop();
    ASSERT_GT(top, 0.0);
    for (double const d : degrees(0.0, 89.0, 0.25)) {
        double const theta = d * k_deg;
        if (theta > top) break;
        LookPose const pose = lookPose(theta);
        EXPECT_NEAR(pose.head_pitch - pose.torso_pitch, theta, 1e-12) << "pitch " << d;
    }
    LookPose const edge = lookPose(top);
    EXPECT_NEAR(edge.head_pitch - edge.torso_pitch, top, 1e-12);
}

TEST(LookPoseTest, BeyondTheCapDownTheHeadsWorldPitchHoldsTheCap) {
    for (double const d : degrees(-120.0, -k_cap / k_deg, 0.5)) {
        LookPose const pose = lookPose(d * k_deg);
        EXPECT_NEAR(pose.head_pitch - pose.torso_pitch, -k_cap, 1e-12) << "pitch " << d;
    }
}

TEST(LookPoseTest, AboveTheFollowRangeTheNeckHoldsItsLimitAndTheWorldPitchTrailsTheLook) {
    double previous = -std::numeric_limits<double>::infinity();
    int sampled = 0;
    for (double const d : degrees(65.5, 89.0, 0.5)) {
        double const theta = d * k_deg;
        LookPose const pose = lookPose(theta);
        double const world = pose.head_pitch - pose.torso_pitch;
        EXPECT_EQ(pose.head_pitch, k_look_neck_up_limit) << "pitch " << d;
        EXPECT_LT(world, theta) << "pitch " << d;
        EXPECT_GT(world, previous) << "pitch " << d;
        previous = world;
        ++sampled;
    }
    EXPECT_GT(sampled, 0);
}

// --- lookPointOffset ---

TEST(LookPointOffsetTest, AtTheRestPoseEveryPointIsItsRestPointOnBothCarriers) {
    for (suit::SuitType const suit : k_suits) {
        for (FrameOffsetMm const p : {at(0, 0), at(120, 1500), at(-80, 1720), at(35, 900)}) {
            for (LookCarrier const carrier : {LookCarrier::k_chest, LookCarrier::k_head}) {
                LookOffset const o = lookPointOffset(suit, LookPose{}, carrier, p);
                EXPECT_QUANTITY_NEAR(MilliMeterF64{p.forward}, o.forward, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(MilliMeterF64{p.up}, o.up, 1e-9 * mm);
            }
        }
    }
}

TEST(LookPointOffsetTest, TheRightComponentIsIgnored) {
    LookPose const pose{.torso_pitch = 0.3, .head_pitch = -0.2};
    for (suit::SuitType const suit : k_suits) {
        for (LookCarrier const carrier : {LookCarrier::k_chest, LookCarrier::k_head}) {
            FrameOffsetMm const p = at(100, 1600);
            FrameOffsetMm q = p;
            q.right = 150 * mm;
            LookOffset const a = lookPointOffset(suit, pose, carrier, p);
            LookOffset const b = lookPointOffset(suit, pose, carrier, q);
            EXPECT_QUANTITY_EQ(a.forward, b.forward);
            EXPECT_QUANTITY_EQ(a.up, b.up);
        }
    }
}

TEST(LookPointOffsetTest, HeadPitchMovesNoChestPointAndTurnsHeadPointsAboutTheHeadJoint) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const head_joint = suitSkeleton(suit).joint[toUnderlying(Bone::k_head)];
        FrameOffsetMm const joint_sagittal =
            at(head_joint.forward.numerical_value_in(mm), head_joint.up.numerical_value_in(mm));
        for (double const torso : {-0.2, 0.0, 0.35}) {
            LookPose const base{.torso_pitch = torso, .head_pitch = 0.0};
            LookOffset const joint0 =
                lookPointOffset(suit, base, LookCarrier::k_head, joint_sagittal);
            for (double const head : {-0.8, -0.3, 0.4, 1.0}) {
                LookPose const turned{.torso_pitch = torso, .head_pitch = head};
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " torso " << torso << " head " << head);
                for (FrameOffsetMm const p : {at(150, 1300), at(-50, 1000)}) {
                    LookOffset const a = lookPointOffset(suit, base, LookCarrier::k_chest, p);
                    LookOffset const b = lookPointOffset(suit, turned, LookCarrier::k_chest, p);
                    EXPECT_QUANTITY_EQ(a.forward, b.forward);
                    EXPECT_QUANTITY_EQ(a.up, b.up);
                }
                LookOffset const joint =
                    lookPointOffset(suit, turned, LookCarrier::k_head, joint_sagittal);
                EXPECT_QUANTITY_NEAR(joint0.forward, joint.forward, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(joint0.up, joint.up, 1e-9 * mm);
                FrameOffsetMm const eye = eyeRestPoint(suitGeometry(suit).body_proportions);
                double const r0 =
                    distance(lookPointOffset(suit, base, LookCarrier::k_head, eye), joint0);
                double const r1 =
                    distance(lookPointOffset(suit, turned, LookCarrier::k_head, eye), joint);
                EXPECT_NEAR(r0, r1, 1e-9);
            }
        }
    }
}

TEST(LookPointOffsetTest, DistancesOnOneCarrierArePreservedForEitherTorsoSign) {
    std::array<FrameOffsetMm, 4> const points = {at(0, 1400), at(200, 1650), at(-120, 1800),
                                                 at(60, 1100)};
    for (suit::SuitType const suit : k_suits) {
        for (double const torso : {-0.23, -0.05, 0.1, 0.44}) {
            for (double const head : {-0.85, 0.0, 1.1}) {
                LookPose const pose{.torso_pitch = torso, .head_pitch = head};
                for (LookCarrier const carrier : {LookCarrier::k_chest, LookCarrier::k_head}) {
                    for (std::size_t i = 0; i < points.size(); ++i) {
                        for (std::size_t j = i + 1; j < points.size(); ++j) {
                            double const rest = std::hypot(
                                static_cast<double>(
                                    (points[i].forward - points[j].forward).numerical_value_in(mm)),
                                static_cast<double>(
                                    (points[i].up - points[j].up).numerical_value_in(mm)));
                            double const bent =
                                distance(lookPointOffset(suit, pose, carrier, points[i]),
                                         lookPointOffset(suit, pose, carrier, points[j]));
                            EXPECT_NEAR(rest, bent, 1e-9)
                                << suit::name(suit) << " torso " << torso << " head " << head;
                        }
                    }
                }
            }
        }
    }
}

// --- lookEyeOffset ---

TEST(LookEyeOffsetTest, AtALevelLookIsTheEyeRestPointExactly) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const e = eyeRestPoint(suitGeometry(suit).body_proportions);
        LookOffset const o = lookEyeOffset(suit, 0.0);
        // Exact up to the mm-to-metre conversion of the Length representation.
        EXPECT_QUANTITY_NEAR(MilliMeterF64{e.forward}, o.forward, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(MilliMeterF64{e.up}, o.up, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(eyeHeightMm(suit), o.up, 1e-9 * mm);
        EXPECT_GT(o.forward, 0.0 * mm);
    }
}

TEST(LookEyeOffsetTest, IsLookPointOffsetOfTheRestEyeOnTheHead) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const e = eyeRestPoint(suitGeometry(suit).body_proportions);
        for (double const d : degrees(-89.0, 89.0, 7.0)) {
            LookOffset const a = lookEyeOffset(suit, d * k_deg);
            LookOffset const b = lookPointOffset(suit, lookPose(d * k_deg), LookCarrier::k_head, e);
            EXPECT_QUANTITY_EQ(b.forward, a.forward);
            EXPECT_QUANTITY_EQ(b.up, a.up);
        }
    }
}

TEST(LookEyeOffsetTest, LookingDownMovesTheEyeForwardAndDown) {
    for (suit::SuitType const suit : k_suits) {
        LookOffset const level = lookEyeOffset(suit, 0.0);
        LookOffset const down = lookEyeOffset(suit, -k_cap);
        EXPECT_GT(down.forward, level.forward) << suit::name(suit);
        EXPECT_LT(down.up, level.up) << suit::name(suit);
    }
}

TEST(LookEyeOffsetTest, IsContinuousAndConstantBeyondTheCap) {
    for (suit::SuitType const suit : k_suits) {
        LookOffset previous = lookEyeOffset(suit, -95.0 * k_deg);
        for (double const d : degrees(-95.0 + 0.01, 95.0, 0.01)) {
            LookOffset const o = lookEyeOffset(suit, d * k_deg);
            // A finite-step proxy for the header's "continuous in view_pitch": a 0.01-degree step
            // (under 2e-4 rad) of a body under 2.5 m turns the eye by well under 2 mm, so a larger
            // step is a jump.
            EXPECT_LT(distance(o, previous), 2.0) << suit::name(suit) << " pitch " << d;
            previous = o;
        }
        for (double const d : {90.0, 120.0}) {
            LookOffset const up = lookEyeOffset(suit, d * k_deg);
            LookOffset const down = lookEyeOffset(suit, -d * k_deg);
            EXPECT_QUANTITY_EQ(lookEyeOffset(suit, k_cap).forward, up.forward);
            EXPECT_QUANTITY_EQ(lookEyeOffset(suit, k_cap).up, up.up);
            EXPECT_QUANTITY_EQ(lookEyeOffset(suit, -k_cap).forward, down.forward);
            EXPECT_QUANTITY_EQ(lookEyeOffset(suit, -k_cap).up, down.up);
        }
    }
}

// The eye stays inside the hit capsule's radius at every look; the sweep is fine (0.1 degree)
// because the largest offset lies in mid range, not at the steepest look.
TEST(LookEyeOffsetTest, TheEyeStaysInsideTheCapsuleRadius) {
    for (suit::SuitType const suit : k_suits) {
        MilliMeterF64 const radius{suit::describe(suit).radius};
        for (double const d : degrees(-95.0, 95.0, 0.1)) {
            LookOffset const o = lookEyeOffset(suit, d * k_deg);
            EXPECT_LT(std::abs(mmOf(o.forward)), mmOf(radius))
                << suit::name(suit) << " pitch " << d;
        }
    }
}

// --- lookNeckPitch ---

TEST(LookNeckPitchTest, IsZeroLookingLevelOrUp) {
    for (double const head : {0.0, 1e-9, 0.3, k_look_neck_up_limit, 2.0}) {
        EXPECT_EQ(lookNeckPitch(head), 0.0) << head;
    }
}

TEST(LookNeckPitchTest, IsTheShareOfTheDownwardHeadPitchNeverPositiveAndAtMostTheHeadPitch) {
    double previous = -std::numeric_limits<double>::infinity();
    for (double const d : degrees(-90.0, 90.0, 0.5)) {
        double const head = d * k_deg;
        double const neck = lookNeckPitch(head);
        EXPECT_DOUBLE_EQ(neck, k_look_neck_share * std::min(head, 0.0)) << d;
        EXPECT_LE(neck, 0.0) << d;
        EXPECT_LE(std::abs(neck), std::abs(head)) << d;
        EXPECT_GE(neck, previous) << d;
        previous = neck;
    }
}

// --- lookHipOffset ---

// The right leg's hip, knee and ankle joints in the sagittal plane (mm).
struct LegJoints {
    double hip_forward;
    double hip_up;
    double knee_forward;
    double knee_up;
    double ankle_forward;
    double ankle_up;
};

LegJoints rightLeg(suit::SuitType suit) {
    auto const& j = suitSkeleton(suit).joint;
    auto const f = [&](Bone b) { return mmOf(MilliMeterF64{j[toUnderlying(b)].forward}); };
    auto const u = [&](Bone b) { return mmOf(MilliMeterF64{j[toUnderlying(b)].up}); };
    return LegJoints{.hip_forward = f(Bone::k_right_thigh),
                     .hip_up = u(Bone::k_right_thigh),
                     .knee_forward = f(Bone::k_right_shin),
                     .knee_up = u(Bone::k_right_shin),
                     .ankle_forward = f(Bone::k_right_foot),
                     .ankle_up = u(Bone::k_right_foot)};
}

TEST(LookHipOffsetTest, NoShiftIsExactlyZero) {
    for (suit::SuitType const suit : k_suits) {
        LookOffset const o = lookHipOffset(suit, 0.0);
        EXPECT_EQ(mmOf(o.forward), 0.0) << suit::name(suit);
        EXPECT_EQ(mmOf(o.up), 0.0) << suit::name(suit);
    }
}

TEST(LookHipOffsetTest, MovesBackByTheShareOfTheLegHeightAndNeverUp) {
    for (suit::SuitType const suit : k_suits) {
        LegJoints const leg = rightLeg(suit);
        double const h = leg.hip_up - leg.ankle_up;
        for (double const share : {1e-6, 0.12, k_look_hip_back_limit}) {
            LookOffset const o = lookHipOffset(suit, share);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " share " << share);
            EXPECT_QUANTITY_NEAR(o.forward, -share * h * mm, 1e-9 * mm);
            EXPECT_LE(o.up, 0.0 * mm);
        }
    }
}

TEST(LookHipOffsetTest, TheDropIsNonIncreasingAndContinuousFromZero) {
    constexpr int k_steps = 3000;
    for (suit::SuitType const suit : k_suits) {
        LookOffset previous = lookHipOffset(suit, 0.0);
        for (int i = 1; i <= k_steps; ++i) {
            double const share = k_look_hip_back_limit * i / k_steps;
            LookOffset const o = lookHipOffset(suit, share);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " share " << share);
            EXPECT_LE(o.up, previous.up);
            EXPECT_LT(distance(o, previous), 2.0);
            previous = o;
        }
    }
}

TEST(LookHipOffsetTest, TheMovedHipStillReachesTheAnkleAtRest) {
    for (suit::SuitType const suit : k_suits) {
        LegJoints const leg = rightLeg(suit);
        double const reach =
            std::hypot(leg.knee_forward - leg.hip_forward, leg.knee_up - leg.hip_up) +
            std::hypot(leg.ankle_forward - leg.knee_forward, leg.ankle_up - leg.knee_up);
        for (double const d : degrees(0.0, 300.0, 1.0)) {
            double const share = std::min(d / 1000.0, k_look_hip_back_limit);
            LookOffset const o = lookHipOffset(suit, share);
            double const hip_f = leg.hip_forward + mmOf(o.forward);
            double const hip_u = leg.hip_up + mmOf(o.up);
            EXPECT_LE(std::hypot(leg.ankle_forward - hip_f, leg.ankle_up - hip_u), reach + 1e-6)
                << suit::name(suit) << " share " << share;
        }
    }
}

// --- lookPose: the neck and the hips ---

TEST(LookPoseNeckHipTest, TheNeckFollowsTheHeadByTheRule) {
    for (double const d : degrees(-90.0, 90.0, 0.25)) {
        LookPose const pose = lookPose(d * k_deg);
        EXPECT_EQ(pose.neck_pitch, lookNeckPitch(pose.head_pitch)) << d;
        if (d >= 0.0) EXPECT_EQ(pose.neck_pitch, 0.0) << d;
    }
}

TEST(LookPoseNeckHipTest, TheHipShiftIsBoundedZeroAboveItsStartAndNonIncreasingInThePitch) {
    double previous = std::numeric_limits<double>::infinity();
    for (double const d : degrees(-90.0, 90.0, 0.25)) {
        double const theta = d * k_deg;
        double const hip = lookPose(theta).hip_back;
        EXPECT_GE(hip, 0.0) << d;
        EXPECT_LE(hip, k_look_hip_back_share) << d;
        EXPECT_LE(hip, previous) << d;
        if (theta >= -k_look_hip_back_start) EXPECT_EQ(hip, 0.0) << d;
        previous = hip;
    }
    EXPECT_EQ(lookPose(-k_look_hip_back_start).hip_back, 0.0);
}

TEST(LookPoseNeckHipTest, TheHipShiftIsTheShareAtAndBeyondTheCap) {
    for (double const theta : {-k_cap, -k_cap - 1e-3, -90.0 * k_deg, -95.0 * k_deg, -4.0}) {
        EXPECT_DOUBLE_EQ(lookPose(theta).hip_back, k_look_hip_back_share) << theta;
    }
}

TEST(LookPoseNeckHipTest, AllFourFieldsAreContinuousInThePitch) {
    LookPose previous = lookPose(-95.0 * k_deg);
    for (double const d : degrees(-95.0 + 0.01, 95.0, 0.01)) {
        LookPose const pose = lookPose(d * k_deg);
        EXPECT_LT(std::abs(pose.torso_pitch - previous.torso_pitch), 0.01) << d;
        EXPECT_LT(std::abs(pose.head_pitch - previous.head_pitch), 0.01) << d;
        EXPECT_LT(std::abs(pose.neck_pitch - previous.neck_pitch), 0.01) << d;
        EXPECT_LT(std::abs(pose.hip_back - previous.hip_back), 0.01) << d;
        previous = pose;
    }
}

// --- lookPointOffset: the neck and the hips, on hand-built poses ---

FrameOffsetMm sagittalJoint(suit::SuitType suit, Bone b) {
    FrameOffsetMm const j = suitSkeleton(suit).joint[toUnderlying(b)];
    return FrameOffsetMm{.right = 0 * mm, .forward = j.forward, .up = j.up};
}

double restDistance(FrameOffsetMm const& a, FrameOffsetMm const& b) {
    return std::hypot(mmOf(MilliMeterF64{a.forward - b.forward}), mmOf(MilliMeterF64{a.up - b.up}));
}

TEST(LookPointOffsetNeckTest, NeckPitchMovesNoChestPointAndSwingsTheHeadJointOnTheNeck) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const neck_joint = sagittalJoint(suit, Bone::k_neck);
        FrameOffsetMm const head_joint = sagittalJoint(suit, Bone::k_head);
        FrameOffsetMm const eye = eyeRestPoint(suitGeometry(suit).body_proportions);
        for (double const torso : {0.0, 0.3}) {
            for (double const head : {-0.4, 0.0, 0.5}) {
                LookPose const base{.torso_pitch = torso, .head_pitch = head};
                for (double const neck : {-0.6, -0.2, 0.0, 0.2}) {
                    LookPose const pose{
                        .torso_pitch = torso, .head_pitch = head, .neck_pitch = neck};
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " torso " << torso
                                                      << " head " << head << " neck " << neck);
                    for (FrameOffsetMm const p : {at(150, 1300), at(-50, 1000), neck_joint}) {
                        LookOffset const a = lookPointOffset(suit, base, LookCarrier::k_chest, p);
                        LookOffset const b = lookPointOffset(suit, pose, LookCarrier::k_chest, p);
                        EXPECT_QUANTITY_EQ(a.forward, b.forward);
                        EXPECT_QUANTITY_EQ(a.up, b.up);
                    }
                    LookOffset const n =
                        lookPointOffset(suit, pose, LookCarrier::k_chest, neck_joint);
                    LookOffset const h =
                        lookPointOffset(suit, pose, LookCarrier::k_head, head_joint);
                    EXPECT_NEAR(distance(n, h), restDistance(head_joint, neck_joint), 1e-6);
                    LookOffset const e = lookPointOffset(suit, pose, LookCarrier::k_head, eye);
                    EXPECT_NEAR(distance(e, h), restDistance(eye, head_joint), 1e-6);
                }
            }
        }
    }
}

TEST(LookPointOffsetNeckTest, ADownwardNeckMovesTheHeadJointForwardAndDownOnAnUprightTorso) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const head_joint = sagittalJoint(suit, Bone::k_head);
        LookOffset const rest = lookPointOffset(suit, LookPose{}, LookCarrier::k_head, head_joint);
        for (double const neck : {-0.6, -0.2}) {
            LookOffset const moved = lookPointOffset(suit, LookPose{.neck_pitch = neck},
                                                     LookCarrier::k_head, head_joint);
            EXPECT_GT(moved.forward, rest.forward) << suit::name(suit) << " " << neck;
            EXPECT_LT(moved.up, rest.up) << suit::name(suit) << " " << neck;
        }
    }
}

TEST(LookPointOffsetHipTest, TheHipShiftMovesEveryPointOfEitherCarrierByTheHipOffset) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const eye = eyeRestPoint(suitGeometry(suit).body_proportions);
        for (double const hip : {0.0, 0.05, 0.19, 0.3}) {
            LookOffset const shift = lookHipOffset(suit, hip);
            for (LookPose const& base :
                 {LookPose{}, LookPose{.torso_pitch = 0.3, .head_pitch = -0.5},
                  LookPose{.torso_pitch = -0.1, .head_pitch = 0.4, .neck_pitch = -0.3}}) {
                LookPose pose = base;
                pose.hip_back = hip;
                for (LookCarrier const carrier : {LookCarrier::k_chest, LookCarrier::k_head}) {
                    for (FrameOffsetMm const p : {at(120, 1500), at(-80, 1720), eye}) {
                        LookOffset const a = lookPointOffset(suit, base, carrier, p);
                        LookOffset const b = lookPointOffset(suit, pose, carrier, p);
                        SCOPED_TRACE(::testing::Message() << suit::name(suit) << " hip " << hip);
                        EXPECT_QUANTITY_NEAR(a.forward + shift.forward, b.forward, 1e-6 * mm);
                        EXPECT_QUANTITY_NEAR(a.up + shift.up, b.up, 1e-6 * mm);
                    }
                }
            }
        }
    }
}

// Zero neck and hip fields: spelled out they change nothing bit for bit, and the head joint is
// where the chest carries it (the rule without the neck).
TEST(LookPointOffsetNeckTest, WithoutNeckAndHipTheResultIsTheTwoFieldRule) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const head_joint = sagittalJoint(suit, Bone::k_head);
        FrameOffsetMm const eye = eyeRestPoint(suitGeometry(suit).body_proportions);
        for (double const torso : {-0.2, 0.0, 0.35}) {
            for (double const head : {-0.8, 0.0, 0.9}) {
                LookPose const two{.torso_pitch = torso, .head_pitch = head};
                LookPose const four{
                    .torso_pitch = torso, .head_pitch = head, .neck_pitch = 0.0, .hip_back = 0.0};
                for (LookCarrier const carrier : {LookCarrier::k_chest, LookCarrier::k_head}) {
                    LookOffset const a = lookPointOffset(suit, two, carrier, eye);
                    LookOffset const b = lookPointOffset(suit, four, carrier, eye);
                    EXPECT_EQ(mmOf(a.forward), mmOf(b.forward));
                    EXPECT_EQ(mmOf(a.up), mmOf(b.up));
                }
                LookOffset const h = lookPointOffset(suit, two, LookCarrier::k_head, head_joint);
                LookOffset const h_on_chest =
                    lookPointOffset(suit, two, LookCarrier::k_chest, head_joint);
                EXPECT_QUANTITY_NEAR(h.forward, h_on_chest.forward, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(h.up, h_on_chest.up, 1e-9 * mm);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
