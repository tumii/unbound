#include "unbound/kinematics/look_rig.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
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

// The head's world pitch is the look's on the documented follow range [-(D + B), 65] degrees.
TEST(LookPoseTest, OnTheFollowRangeTheHeadsWorldPitchIsTheLook) {
    double const low = -(k_look_neck_down_limit + k_look_bend_down_max);
    for (double const d : degrees(-89.0, 65.0, 1.0)) {
        double const theta = d * k_deg;
        if (theta < low) continue;
        LookPose const pose = lookPose(theta);
        EXPECT_NEAR(pose.head_pitch - pose.torso_pitch, theta, 1e-12) << "pitch " << d;
    }
    LookPose const edge = lookPose(low);
    EXPECT_NEAR(edge.head_pitch - edge.torso_pitch, low, 1e-12);
}

TEST(LookPoseTest, BelowTheFollowRangeTheHeadsWorldPitchHoldsItsLowest) {
    double const low = -(k_look_neck_down_limit + k_look_bend_down_max);
    for (double const d : degrees(-95.0, -75.0, 0.5)) {
        if (d * k_deg >= low) continue;
        LookPose const pose = lookPose(d * k_deg);
        EXPECT_NEAR(pose.head_pitch - pose.torso_pitch, low, 1e-12) << "pitch " << d;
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
            // A 0.01-degree step (under 2e-4 rad) of a body under 2.5 m moves the eye well under 2
            // mm.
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

// The eye stays inside the hit capsule's radius at every look.
TEST(LookEyeOffsetTest, TheEyeStaysInsideTheCapsuleRadius) {
    for (suit::SuitType const suit : k_suits) {
        MilliMeterF64 const radius{suit::describe(suit).radius};
        for (double const d : degrees(-95.0, 95.0, 0.25)) {
            LookOffset const o = lookEyeOffset(suit, d * k_deg);
            EXPECT_LT(std::abs(mmOf(o.forward)), mmOf(radius))
                << suit::name(suit) << " pitch " << d;
        }
    }
}

// --- lookHeadFrontMm ---

TEST(LookHeadFrontMmTest, IsMonotoneInTheHeightAndMinusInfinityBelowTheHead) {
    for (suit::SuitType const suit : k_suits) {
        for (LookPose const pose : {LookPose{}, lookPose(-k_cap), lookPose(k_cap)}) {
            EXPECT_EQ(lookHeadFrontMm(suit, pose, -1000.0),
                      -std::numeric_limits<double>::infinity())
                << suit::name(suit);
            double previous = -std::numeric_limits<double>::infinity();
            for (double top = 0.0; top <= 3000.0; top += 50.0) {
                double const front = lookHeadFrontMm(suit, pose, top);
                EXPECT_GE(front, previous) << suit::name(suit) << " top " << top;
                previous = front;
            }
            EXPECT_TRUE(std::isfinite(previous)) << suit::name(suit);
        }
    }
}

TEST(LookHeadFrontMmTest, LookingDownTheHeadReachesFurtherForward) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_GT(lookHeadFrontMm(suit, lookPose(-k_cap), 3000.0),
                  lookHeadFrontMm(suit, LookPose{}, 3000.0))
            << suit::name(suit);
    }
}

// --- lookSteepStandoff ---

TEST(LookSteepStandoffTest, ShoulderAndThrowMountsHaveNoStandoff) {
    for (suit::SuitType const suit : k_suits) {
        for (FiringMount const m :
             {FiringMount::k_left_shoulder, FiringMount::k_right_shoulder, FiringMount::k_throw}) {
            SteepStandoff const s = lookSteepStandoff(suit, m);
            EXPECT_EQ(s.up, 0 * mm);
            EXPECT_EQ(s.down, 0 * mm);
        }
    }
}

TEST(LookSteepStandoffTest, HandHeldMountsKeepTheRestUpAndNeverStandCloserDown) {
    for (suit::SuitType const suit : k_suits) {
        for (FiringMount const m : {FiringMount::k_hand, FiringMount::k_sidearm}) {
            SteepStandoff const bent = lookSteepStandoff(suit, m);
            SteepStandoff const rest = firingSteepStandoff(suit, m);
            EXPECT_EQ(bent.up, rest.up) << suit::name(suit);
            EXPECT_GE(bent.down, rest.down) << suit::name(suit);
        }
    }
}

// At the vertical downward aim the hand-held firing point stands at least the clearance in
// front of the bent head and the bent chest, recomputed from the documented terms.
TEST(LookSteepStandoffTest, AtAVerticalDownAimTheFiringPointClearsTheBentHeadAndChest) {
    LookPose const bent = lookPose(-k_cap);
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        PlayerState state;
        state.spawn.suit_type = suit;
        double const chest = mmOf(
            lookPointOffset(
                suit, bent, LookCarrier::k_chest,
                FrameOffsetMm{.right = 0 * mm, .forward = land.chest_front, .up = p.shoulder_up})
                .forward);
        weapon::WeaponCategoryType const hand_class = suit::describe(suit).capacity.medium > 0
                                                          ? weapon::WeaponCategoryType::k_medium
                                                          : weapon::WeaponCategoryType::k_small;
        for (auto const [mount, held] :
             {std::pair{FiringMount::k_hand, hand_class},
              std::pair{FiringMount::k_sidearm, weapon::WeaponCategoryType::k_side_arm}}) {
            FrameOffsetMm const g = weaponClassTarget(held);
            FrameOffsetMm const o = firingOffset(suit, mount);
            double const top =
                static_cast<double>((p.shoulder_up - o.forward + 2 * g.forward + k_steep_aim_margin)
                                        .numerical_value_in(mm));
            double const head = lookHeadFrontMm(suit, bent, top);
            double const clear = static_cast<double>(steepAimClear(g.up).numerical_value_in(mm));
            Vec3<Length> const point = firingPoint(state, {0.0, 0.0, -1.0}, mount);
            // The fallback heading at a vertical aim is world +x; the feet are at the origin.
            EXPECT_GE(mmOf(point.x), std::max(head, chest) + clear - 1e-6)
                << suit::name(suit) << " mount " << static_cast<int>(mount);
        }
    }
}

// --- steepAimClear ---

TEST(SteepAimClearTest, IsTheDocumentedSum) {
    for (MilliMeterI32 const h : {0 * mm, 17 * mm, 80 * mm}) {
        EXPECT_EQ(steepAimClear(h), h + 2 * k_weapon_trigger_half_extents.up + k_steep_aim_margin);
    }
}

}  // namespace
}  // namespace unbound
