/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Test contract, joint angles: lateralDirection and lateralCoordinates,
// jointAngles (rest, trunk recovery, consistency, mirror, rigid invariance), limbBend,
// limbRestLengthsMm and limbJointsFrom (A3: the round trip on every pose torsoSkeletonPose and
// posedSkeleton produce).
#include "src/unbound/animation/joint_angles.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<Limb, 4> k_limbs = {Limb::k_left_arm, Limb::k_right_arm, Limb::k_left_leg,
                                         Limb::k_right_leg};
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

Vec3<double> const k_x{1.0, 0.0, 0.0};
Vec3<double> const k_y{0.0, 1.0, 0.0};
Vec3<double> const k_z{0.0, 0.0, 1.0};

double mmOf(Length l) { return l.numerical_value_in(mm); }

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

void expectPointNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tol) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tol);
}

// The smallest absolute difference of two angles (degrees) modulo 360.
double cyclicGap(double a, double b) {
    double d = std::fmod(a - b, 360.0);
    if (d < 0.0) d += 360.0;
    return std::min(d, 360.0 - d);
}

void expectDirectionsNear(LimbDirections const& e, LimbDirections const& a, double tol) {
    EXPECT_NEAR(e.theta_u, a.theta_u, tol);
    EXPECT_LE(cyclicGap(e.alpha_u, a.alpha_u), tol);
    EXPECT_NEAR(e.theta_v, a.theta_v, tol);
    EXPECT_LE(cyclicGap(e.alpha_v, a.alpha_v), tol);
}

// A generic right-handed orthonormal frame (a rotation of the unit axes).
struct Axes {
    Vec3<double> right;
    Vec3<double> forward;
    Vec3<double> up;
};

// `v` rotated by `angle` (radians) about the unit `axis` (Rodrigues).
Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    return v * std::cos(angle) + cross(axis, v) * std::sin(angle) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle)));
}

Axes genericAxes() {
    Vec3<double> const axis = normalized(Vec3<double>{0.3, -0.5, 0.8});
    return Axes{rotated(k_x, axis, 0.7), rotated(k_y, axis, 0.7), rotated(k_z, axis, 0.7)};
}

PlayerState stateOf(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    return state;
}

// `pose` turned rigidly by `angle` about `axis` through the world origin, then moved by `shift`.
SkeletonPose rigidlyMoved(SkeletonPose pose, Vec3<double> const& axis, double angle,
                          Vec3<double> const& shift_mm) {
    for (BoneFrame& b : pose.bones) {
        Vec3<double> const o{mmOf(b.origin.x), mmOf(b.origin.y), mmOf(b.origin.z)};
        Vec3<double> const r = rotated(o, axis, angle) + shift_mm;
        b.origin = Vec3<Length>{(r.x * mm), (r.y * mm), (r.z * mm)};
        b.right = rotated(b.right, axis, angle);
        b.forward = rotated(b.forward, axis, angle);
        b.up = rotated(b.up, axis, angle);
    }
    return pose;
}

// The motions torsoSkeletonPose is exercised with: rest, each trunk angle in and out of the
// table ranges, root lean, a drop, a stride and a combination.
std::vector<BodyMotion> drivenMotions() {
    return {
        BodyMotion{},
        BodyMotion{.torso_pitch = 10.0 * k_deg},
        BodyMotion{.torso_pitch = -12.0 * k_deg, .head_pitch = 50.0 * k_deg},
        BodyMotion{.torso_pitch = 40.0 * k_deg,
                   .head_pitch = -80.0 * k_deg,
                   .neck_pitch = lookNeckPitch(-80.0 * k_deg)},
        BodyMotion{.head_pitch = 89.0 * k_deg},
        BodyMotion{.root_pitch = 0.3, .root_roll = -0.2, .torso_pitch = 0.2, .head_pitch = 0.4},
        BodyMotion{.root_pitch = -0.3, .torso_pitch = 0.3, .drop = 80.0 * mm},
        BodyMotion{.right_foot = {.right = 30.0 * mm, .forward = -150.0 * mm, .lift = 60.0 * mm}}};
}

// --- lateralDirection and lateralCoordinates ---

TEST(LateralDirectionTest, ThePolesAreRightAndMinusRightForEveryAzimuth) {
    Axes const f = genericAxes();
    for (double const alpha : {-180.0, -90.0, 0.0, 37.0, 90.0}) {
        expectDirNear(f.right, lateralDirection(0.0, alpha, f.right, f.forward, f.up), 1e-12);
        expectDirNear(-f.right, lateralDirection(180.0, alpha, f.right, f.forward, f.up), 1e-12);
    }
}

TEST(LateralDirectionTest, TheEquatorAzimuthsAreDownForwardUpAndBack) {
    Axes const f = genericAxes();
    expectDirNear(-f.up, lateralDirection(90.0, 0.0, f.right, f.forward, f.up), 1e-12);
    expectDirNear(f.forward, lateralDirection(90.0, 90.0, f.right, f.forward, f.up), 1e-12);
    expectDirNear(f.up, lateralDirection(90.0, 180.0, f.right, f.forward, f.up), 1e-12);
    expectDirNear(f.up, lateralDirection(90.0, -180.0, f.right, f.forward, f.up), 1e-12);
    expectDirNear(-f.forward, lateralDirection(90.0, -90.0, f.right, f.forward, f.up), 1e-12);
}

TEST(LateralDirectionTest, IsUnitAndPeriodicInAzimuth) {
    Axes const f = genericAxes();
    for (double const theta : {0.0, 12.0, 90.0, 133.0, 180.0}) {
        for (double const alpha : {-170.0, -45.0, 0.0, 64.0, 179.0}) {
            Vec3<double> const d = lateralDirection(theta, alpha, f.right, f.forward, f.up);
            EXPECT_NEAR(magnitude(d), 1.0, 1e-12);
            expectDirNear(d, lateralDirection(theta, alpha + 360.0, f.right, f.forward, f.up),
                          1e-12);
        }
    }
}

TEST(LateralCoordinatesTest, InvertsLateralDirectionAwayFromThePoles) {
    for (double const theta : {1.0, 30.0, 90.0, 121.5, 179.0}) {
        for (double const alpha : {-180.0, -133.0, -90.0, 0.0, 17.0, 90.0, 179.5}) {
            std::array<double, 2> const c =
                lateralCoordinates(lateralDirection(theta, alpha, k_x, k_y, k_z));
            EXPECT_NEAR(c[0], theta, 1e-12) << theta << " " << alpha;
            EXPECT_NEAR(c[1], alpha, 1e-12) << theta << " " << alpha;
        }
    }
}

TEST(LateralCoordinatesTest, AzimuthLiesInMinus180To180AndUpIsMinus180) {
    std::array<double, 2> const up = lateralCoordinates(k_z);
    EXPECT_DOUBLE_EQ(up[0], 90.0);
    EXPECT_EQ(up[1], -180.0);
    std::array<double, 2> const down = lateralCoordinates(-k_z);
    EXPECT_DOUBLE_EQ(down[1], 0.0);
    EXPECT_DOUBLE_EQ(lateralCoordinates(k_y)[1], 90.0);
    EXPECT_DOUBLE_EQ(lateralCoordinates(-k_y)[1], -90.0);
}

TEST(LateralCoordinatesTest, AtThePolesThetaIs0Or180AndAlphaIs0OrMinus180) {
    std::array<double, 2> const right = lateralCoordinates(k_x);
    std::array<double, 2> const left = lateralCoordinates(-k_x);
    EXPECT_EQ(right[0], 0.0);
    EXPECT_EQ(left[0], 180.0);
    for (double const a : {right[1], left[1]}) {
        EXPECT_TRUE(a == 0.0 || a == -180.0) << a;
    }
}

TEST(LateralCoordinatesTest, NegatingRightMapsThetaTo180MinusThetaAndKeepsAlpha) {
    for (double const theta : {10.0, 60.0, 90.0, 150.0}) {
        for (double const alpha : {-120.0, -10.0, 45.0, 170.0}) {
            Vec3<double> d = lateralDirection(theta, alpha, k_x, k_y, k_z);
            d.x = -d.x;
            std::array<double, 2> const c = lateralCoordinates(d);
            EXPECT_NEAR(c[0], 180.0 - theta, 1e-12);
            EXPECT_NEAR(c[1], alpha, 1e-12);
        }
    }
}

// --- jointAngles ---

// The coordinates of the rest segment from joint `a` to joint `b` in the body frame (`right`
// negated for a left limb).
std::array<double, 2> restCoordinates(suit::SuitType suit, Bone a, Bone b, bool left) {
    Skeleton const& s = suitSkeleton(suit);
    FrameOffsetMm const ja = s.joint[toUnderlying(a)];
    FrameOffsetMm const jb = s.joint[toUnderlying(b)];
    Vec3<double> d{static_cast<double>((jb.right - ja.right).numerical_value_in(mm)),
                   static_cast<double>((jb.forward - ja.forward).numerical_value_in(mm)),
                   static_cast<double>((jb.up - ja.up).numerical_value_in(mm))};
    d = normalized(d);
    if (left) d.x = -d.x;
    return lateralCoordinates(d);
}

TEST(JointAnglesTest, TheRestPoseHasAZeroConsistentTrunkAndTheRestLimbDirections) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        SkeletonPose const pose = restSkeletonPose(stateOf(suit), aimDirFromYawPitch(0.4, 0.0));
        JointAngles const a = jointAngles(suit, pose);
        EXPECT_TRUE(a.trunk_consistent);
        EXPECT_NEAR(a.trunk.torso_pitch, 0.0, 1e-12);
        EXPECT_NEAR(a.trunk.head_pitch, 0.0, 1e-12);
        for (Limb const limb : k_limbs) {
            LimbBones const b = limbBones(limb);
            std::array<double, 2> const u =
                restCoordinates(suit, b.first, b.second, isLeftLimb(limb));
            std::array<double, 2> const v =
                restCoordinates(suit, b.second, b.end, isLeftLimb(limb));
            expectDirectionsNear(LimbDirections{u[0], u[1], v[0], v[1]},
                                 a.limbs[toUnderlying(limb)], 1e-9);
        }
    }
}

TEST(JointAnglesTest, RecoversTheTrunkAnglesOfTorsoSkeletonPoseInAndOutOfRange) {
    for (suit::SuitType const suit : k_suits) {
        for (BodyMotion const& m : drivenMotions()) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " torso " << m.torso_pitch
                                              << " head " << m.head_pitch);
            SkeletonPose const pose =
                torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(-1.1, 0.2), m);
            JointAngles const a = jointAngles(suit, pose);
            EXPECT_TRUE(a.trunk_consistent);
            EXPECT_NEAR(a.trunk.torso_pitch, m.torso_pitch, 1e-9);
            EXPECT_NEAR(a.trunk.head_pitch, m.head_pitch, 1e-9);
        }
    }
}

TEST(JointAnglesTest, AYawedHeadIsInconsistent) {
    SkeletonPose pose =
        torsoSkeletonPose(stateOf(suit::SuitType::k_medium), aimDirFromYawPitch(0.0, 0.0),
                          BodyMotion{.torso_pitch = 0.1, .head_pitch = 0.2});
    BoneFrame& head = pose.bones[toUnderlying(Bone::k_head)];
    Vec3<double> const axis = head.up;
    head.right = rotated(head.right, axis, 10.0 * k_deg);
    head.forward = rotated(head.forward, axis, 10.0 * k_deg);
    EXPECT_FALSE(jointAngles(suit::SuitType::k_medium, pose).trunk_consistent);
}

TEST(JointAnglesTest, MirrorPosesGiveEqualLeftAndRightDirections) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        // Every motion without a stride is mirror-symmetric (no root roll).
        for (BodyMotion const& m :
             {BodyMotion{}, BodyMotion{.torso_pitch = 0.2, .head_pitch = -0.3},
              BodyMotion{.root_pitch = 0.2, .torso_pitch = 0.1, .drop = 60.0 * mm}}) {
            JointAngles const a = jointAngles(
                suit, torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(0.9, 0.0), m));
            expectDirectionsNear(a.limbs[toUnderlying(Limb::k_left_arm)],
                                 a.limbs[toUnderlying(Limb::k_right_arm)], 1e-9);
            expectDirectionsNear(a.limbs[toUnderlying(Limb::k_left_leg)],
                                 a.limbs[toUnderlying(Limb::k_right_leg)], 1e-9);
        }
    }
}

TEST(JointAnglesTest, TurningThePoseAboutWorldUpChangesNothing) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    for (BodyMotion const& m : drivenMotions()) {
        JointAngles const a =
            jointAngles(suit, torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(0.0, 0.0), m));
        JointAngles const b =
            jointAngles(suit, torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(2.3, 0.0), m));
        EXPECT_EQ(a.trunk_consistent, b.trunk_consistent);
        EXPECT_NEAR(a.trunk.torso_pitch, b.trunk.torso_pitch, 1e-9);
        EXPECT_NEAR(a.trunk.head_pitch, b.trunk.head_pitch, 1e-9);
        for (std::size_t i = 0; i < k_limb_count; ++i) {
            expectDirectionsNear(a.limbs[i], b.limbs[i], 1e-9);
        }
    }
}

TEST(JointAnglesTest, ARigidMotionOfTheWholePoseChangesNothing) {
    suit::SuitType const suit = suit::SuitType::k_light;
    for (BodyMotion const& m : drivenMotions()) {
        SkeletonPose const pose = torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(0.5, 0.0), m);
        JointAngles const a = jointAngles(suit, pose);
        JointAngles const b =
            jointAngles(suit, rigidlyMoved(pose, normalized(Vec3<double>{0.4, 0.7, -0.2}), 1.3,
                                           Vec3<double>{300.0, -2000.0, 55.0}));
        EXPECT_EQ(a.trunk_consistent, b.trunk_consistent);
        EXPECT_NEAR(a.trunk.torso_pitch, b.trunk.torso_pitch, 1e-9);
        EXPECT_NEAR(a.trunk.head_pitch, b.trunk.head_pitch, 1e-9);
        for (std::size_t i = 0; i < k_limb_count; ++i) {
            expectDirectionsNear(a.limbs[i], b.limbs[i], 1e-9);
        }
    }
}

TEST(JointAnglesTest, DoesNotDependOnTheSuitArgument) {
    SkeletonPose const pose =
        torsoSkeletonPose(stateOf(suit::SuitType::k_medium), aimDirFromYawPitch(0.2, 0.0),
                          BodyMotion{.root_pitch = 0.2, .torso_pitch = 0.1, .head_pitch = 0.3});
    JointAngles const a = jointAngles(suit::SuitType::k_light, pose);
    JointAngles const b = jointAngles(suit::SuitType::k_heavy, pose);
    EXPECT_EQ(a.trunk, b.trunk);
    EXPECT_EQ(a.limbs, b.limbs);
    EXPECT_EQ(a.trunk_consistent, b.trunk_consistent);
}

// --- jointAngles, the neck rule ---

// A trunk motion whose neck is `lookNeckPitch(head)` plus `neck_offset` (radians).
BodyMotion neckMotion(double torso, double head, double neck_offset) {
    return BodyMotion{
        .torso_pitch = torso, .head_pitch = head, .neck_pitch = lookNeckPitch(head) + neck_offset};
}

// Torso pitches inside and outside k_torso_pitch_range, head pitches above, at and below zero
// (radians).
std::vector<std::array<double, 2>> neckTrunkAngles() {
    double const in = 0.5 * (k_torso_pitch_range.min + k_torso_pitch_range.max) * k_deg;
    double const out = (k_torso_pitch_range.max + 10.0) * k_deg;
    std::vector<std::array<double, 2>> r;
    for (double const torso : {in, out}) {
        for (double const head : {0.4, 0.0, -0.6}) r.push_back({torso, head});
    }
    return r;
}

SkeletonPose neckPose(suit::SuitType suit, BodyMotion const& m) {
    return torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(-0.8, 0.0), m);
}

TEST(JointAnglesNeckTest, ANeckOnTheRuleIsConsistentAndTheTrunkIsRecovered) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [torso, head] : neckTrunkAngles()) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " torso " << torso << " head " << head);
            JointAngles const a = jointAngles(suit, neckPose(suit, neckMotion(torso, head, 0.0)));
            EXPECT_TRUE(a.trunk_consistent);
            EXPECT_NEAR(a.trunk.torso_pitch, torso, 1e-9);
            EXPECT_NEAR(a.trunk.head_pitch, head, 1e-9);
        }
    }
}

TEST(JointAnglesNeckTest, ANeckOffTheRuleIsInconsistentAndTheTrunkIsStillRecovered) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [torso, head] : neckTrunkAngles()) {
            for (double const off : {1e-3, -1e-3}) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " torso " << torso
                                                  << " head " << head << " off " << off);
                JointAngles const a =
                    jointAngles(suit, neckPose(suit, neckMotion(torso, head, off)));
                EXPECT_FALSE(a.trunk_consistent);
                EXPECT_NEAR(a.trunk.torso_pitch, torso, 1e-9);
                EXPECT_NEAR(a.trunk.head_pitch, head, 1e-9);
            }
        }
    }
}

TEST(JointAnglesNeckTest, TheNeckToleranceIsOneMicroradian) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [torso, head] : neckTrunkAngles()) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " torso " << torso << " head " << head);
            for (double const sign : {1.0, -1.0}) {
                EXPECT_TRUE(jointAngles(suit, neckPose(suit, neckMotion(torso, head, sign * 5e-7)))
                                .trunk_consistent);
                EXPECT_FALSE(jointAngles(suit, neckPose(suit, neckMotion(torso, head, sign * 2e-6)))
                                 .trunk_consistent);
            }
        }
    }
}

TEST(JointAnglesNeckTest, ANeckTurnedAboutTheChestsForwardOrUpIsInconsistent) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [torso, head] : neckTrunkAngles()) {
            SkeletonPose const pose = neckPose(suit, neckMotion(torso, head, 0.0));
            ASSERT_TRUE(jointAngles(suit, pose).trunk_consistent);
            BoneFrame const& chest = pose.bones[toUnderlying(Bone::k_chest)];
            for (Vec3<double> const& axis : {chest.forward, chest.up}) {
                SkeletonPose turned = pose;
                BoneFrame& neck = turned.bones[toUnderlying(Bone::k_neck)];
                neck.right = rotated(neck.right, axis, 1e-3);
                neck.forward = rotated(neck.forward, axis, 1e-3);
                neck.up = rotated(neck.up, axis, 1e-3);
                EXPECT_FALSE(jointAngles(suit, turned).trunk_consistent)
                    << suit::name(suit) << " torso " << torso << " head " << head;
            }
        }
    }
}

TEST(JointAnglesNeckTest, TheNeckEntersNoLimbDirection) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [torso, head] : neckTrunkAngles()) {
            JointAngles const on = jointAngles(suit, neckPose(suit, neckMotion(torso, head, 0.0)));
            for (double const off : {1e-3, -1e-3}) {
                JointAngles const a =
                    jointAngles(suit, neckPose(suit, neckMotion(torso, head, off)));
                for (std::size_t i = 0; i < k_limb_count; ++i) {
                    expectDirectionsNear(on.limbs[i], a.limbs[i], 1e-9);
                }
            }
        }
    }
}

// --- limbBend ---

TEST(LimbBendTest, AStraightLimbHasNoRoll) {
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        for (LimbDirections const& d :
             {LimbDirections{90.0, 0.0, 90.0, 0.0}, LimbDirections{40.0, 120.0, 40.0, 120.0}}) {
            LimbBend const b = limbBend(kind, d);
            EXPECT_NEAR(b.phi, 0.0, 1e-5);  // acos near 1 loses half the digits
            EXPECT_FALSE(b.psi.has_value());
        }
    }
}

TEST(LimbBendTest, ARightAngleBendIs90) {
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        // u straight down, v forward; and u forward, v up.
        EXPECT_NEAR(limbBend(kind, LimbDirections{90.0, 0.0, 90.0, 90.0}).phi, 90.0, 1e-9);
        EXPECT_NEAR(limbBend(kind, LimbDirections{90.0, 90.0, 90.0, -180.0}).phi, 90.0, 1e-9);
        EXPECT_NEAR(limbBend(kind, LimbDirections{90.0, 0.0, 0.0, 0.0}).phi, 90.0, 1e-9);
    }
}

TEST(LimbBendTest, PhiAndPsiLieInTheirDocumentedIntervals) {
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        for (double tu = 5.0; tu < 180.0; tu += 35.0) {
            for (double au = -180.0; au < 180.0; au += 50.0) {
                for (double tv = 0.0; tv <= 180.0; tv += 30.0) {
                    for (double av = -180.0; av < 180.0; av += 45.0) {
                        LimbBend const b = limbBend(kind, LimbDirections{tu, au, tv, av});
                        EXPECT_GE(b.phi, 0.0);
                        EXPECT_LE(b.phi, 180.0);
                        if (b.psi) {
                            EXPECT_GT(*b.psi, -180.0);
                            EXPECT_LE(*b.psi, 180.0);
                        }
                    }
                }
            }
        }
    }
}

TEST(LimbBendTest, ReversingTheBendPlaneChangesRollBy180) {
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        for (LimbDirections const& d :
             {LimbDirections{90.0, 0.0, 70.0, 60.0}, LimbDirections{30.0, -40.0, 100.0, 150.0},
              LimbDirections{120.0, 170.0, 60.0, -20.0},
              LimbDirections{75.0, 95.0, 20.0, -100.0}}) {
            Vec3<double> const u = lateralDirection(d.theta_u, d.alpha_u, k_x, k_y, k_z);
            Vec3<double> const v = lateralDirection(d.theta_v, d.alpha_v, k_x, k_y, k_z);
            Vec3<double> const mirrored = u * (2.0 * dot(u, v)) - v;
            std::array<double, 2> const c = lateralCoordinates(normalized(mirrored));
            LimbBend const a = limbBend(kind, d);
            LimbBend const b = limbBend(kind, LimbDirections{d.theta_u, d.alpha_u, c[0], c[1]});
            ASSERT_TRUE(a.psi.has_value());
            ASSERT_TRUE(b.psi.has_value());
            EXPECT_NEAR(a.phi, b.phi, 1e-9);
            EXPECT_NEAR(cyclicGap(*a.psi, *b.psi), 180.0, 1e-9);
        }
    }
}

TEST(LimbBendTest, ASagittalBendHasTheSameRollAtEveryFlexion) {
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        std::vector<double> const alphas = kind == LimbKind::k_arm
                                               ? std::vector<double>{0, 30, 60, 90, 120, 150, 180}
                                               : std::vector<double>{-30, 0, 30, 60, 90, 120};
        for (double const bend : {10.0, 45.0, 90.0, 135.0}) {
            std::optional<double> first;
            for (double const a : alphas) {
                double const av = a + bend;
                double const wrapped = av - (360.0 * std::floor((av + 180.0) / 360.0));
                LimbBend const b = limbBend(kind, LimbDirections{90.0, a, 90.0, wrapped});
                ASSERT_TRUE(b.psi.has_value());
                if (!first) first = *b.psi;
                EXPECT_NEAR(cyclicGap(*b.psi, *first), 0.0, 1e-9)
                    << "kind " << static_cast<int>(kind) << " alpha_u " << a << " bend " << bend;
            }
        }
    }
}

// Outside the precondition, at and next to the reference's antipode, the result stays finite;
// the samples include upper directions whose `1 + dot(u0, u)` is at most 1e-300 (exactly
// opposite in floating point), the case where the Rodrigues denominator would vanish.
TEST(LimbBendTest, IsFiniteAtAndNextToTheReferencesAntipode) {
    Vec3<double> const x{1.0, 0.0, 0.0};
    Vec3<double> const y{0.0, 1.0, 0.0};
    Vec3<double> const z{0.0, 0.0, 1.0};
    for (LimbKind const kind : {LimbKind::k_arm, LimbKind::k_leg}) {
        SphericalDirection const r = rollReference(kind);
        Vec3<double> const u0 = lateralDirection(r.theta, r.alpha, x, y, z);
        int opposite = 0;
        for (int k = -200; k <= 200; ++k) {
            for (double const theta_u : {r.theta, 180.0 - r.theta}) {
                double const alpha_u = r.alpha - 180.0 + k * 1e-14;
                double const gap = 1.0 + dot(u0, lateralDirection(theta_u, alpha_u, x, y, z));
                if (gap <= 1e-300) ++opposite;
                LimbBend const b = limbBend(kind, LimbDirections{theta_u, alpha_u, 40.0, 10.0});
                EXPECT_TRUE(std::isfinite(b.phi)) << static_cast<int>(kind) << " " << k;
                if (b.psi) EXPECT_TRUE(std::isfinite(*b.psi)) << static_cast<int>(kind) << " " << k;
            }
        }
        for (double const offset : {1e-3, 1e-6, 1e-9}) {
            LimbBend const b = limbBend(
                kind, LimbDirections{r.theta + offset, r.alpha - 180.0 + offset, 40.0, 10.0});
            EXPECT_TRUE(std::isfinite(b.phi));
            if (b.psi) EXPECT_TRUE(std::isfinite(*b.psi));
        }
        EXPECT_GT(opposite, 0) << static_cast<int>(kind);
    }
}

// --- limbRestLengthsMm and limbJointsFrom ---

TEST(LimbRestLengthsTest, AreTheRestJointDistancesAndEqualForBothSides) {
    for (suit::SuitType const suit : k_suits) {
        Skeleton const& s = suitSkeleton(suit);
        auto const dist = [&](Bone a, Bone b) {
            FrameOffsetMm const ja = s.joint[toUnderlying(a)];
            FrameOffsetMm const jb = s.joint[toUnderlying(b)];
            return std::hypot(static_cast<double>((jb.right - ja.right).numerical_value_in(mm)),
                              static_cast<double>((jb.forward - ja.forward).numerical_value_in(mm)),
                              static_cast<double>((jb.up - ja.up).numerical_value_in(mm)));
        };
        for (Limb const limb : k_limbs) {
            LimbBones const b = limbBones(limb);
            std::array<double, 2> const l = limbRestLengthsMm(suit, limb);
            EXPECT_NEAR(l[0], dist(b.first, b.second), 1e-9);
            EXPECT_NEAR(l[1], dist(b.second, b.end), 1e-9);
        }
        EXPECT_EQ(limbRestLengthsMm(suit, Limb::k_left_arm),
                  limbRestLengthsMm(suit, Limb::k_right_arm));
        EXPECT_EQ(limbRestLengthsMm(suit, Limb::k_left_leg),
                  limbRestLengthsMm(suit, Limb::k_right_leg));
    }
}

// A3: every torsoSkeletonPose pose round-trips through jointAngles and limbJointsFrom.
TEST(LimbJointsFromTest, InvertsJointAnglesOnEveryTorsoSkeletonPose) {
    for (suit::SuitType const suit : k_suits) {
        for (BodyMotion const& m : drivenMotions()) {
            SkeletonPose const pose =
                torsoSkeletonPose(stateOf(suit), aimDirFromYawPitch(0.7, -0.3), m);
            JointAngles const a = jointAngles(suit, pose);
            EXPECT_TRUE(a.trunk_consistent);
            for (Limb const limb : k_limbs) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " limb " << static_cast<int>(limb) << " torso "
                             << m.torso_pitch);
                LimbBones const b = limbBones(limb);
                std::array<Vec3<Length>, 2> const j = limbJointsFrom(
                    suit, limb, pose.bones[toUnderlying(b.parent)], a.limbs[toUnderlying(limb)]);
                expectPointNear(pose.bones[toUnderlying(b.second)].origin, j[0], 1e-6 * mm);
                expectPointNear(pose.bones[toUnderlying(b.end)].origin, j[1], 1e-6 * mm);
            }
        }
    }
}

// A3 on posedSkeleton: legs and k_ready arms round-trip exactly; a solved arm (a held gun) keeps
// its directions (its segment lengths are the body proportions', not the rest lengths).
TEST(LimbJointsFromTest, PosedSkeletonLegsRoundTripAndHeldArmsKeepTheirDirections) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = stateOf(suit);
        state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        state.live.look.view_pitch = pitchToQuantum(20.0 * k_deg);
        WeaponAim const aim = weaponAimOf(state);
        SkeletonPose const pose =
            posedSkeleton(state, aim, k_now, BodyMotion{.torso_pitch = 0.1, .head_pitch = 0.3});
        JointAngles const a = jointAngles(suit, pose);
        EXPECT_TRUE(a.trunk_consistent) << suit::name(suit);
        for (Limb const limb : k_limbs) {
            SCOPED_TRACE(::testing::Message()
                         << suit::name(suit) << " limb " << static_cast<int>(limb));
            LimbBones const b = limbBones(limb);
            BoneFrame const& parent = pose.bones[toUnderlying(b.parent)];
            std::array<Vec3<Length>, 2> const j =
                limbJointsFrom(suit, limb, parent, a.limbs[toUnderlying(limb)]);
            Vec3<Length> const s = pose.bones[toUnderlying(b.first)].origin;
            Vec3<Length> const e = pose.bones[toUnderlying(b.second)].origin;
            Vec3<Length> const w = pose.bones[toUnderlying(b.end)].origin;
            if (!isArm(limb)) {
                expectPointNear(e, j[0], 1e-6 * mm);
                expectPointNear(w, j[1], 1e-6 * mm);
            }
            expectDirNear(normalized(e - s), normalized(j[0] - s), 1e-9);
            expectDirNear(normalized(w - e), normalized(j[1] - j[0]), 1e-9);
        }
    }
}

TEST(LimbJointsFromTest, SegmentLengthsAreTheRestLengths) {
    Axes const f = genericAxes();
    BoneFrame const parent{.origin = Vec3<Length>{(100.0 * mm), (-40.0 * mm), (1300.0 * mm)},
                           .right = f.right,
                           .forward = f.forward,
                           .up = f.up};
    for (suit::SuitType const suit : k_suits) {
        for (Limb const limb : k_limbs) {
            std::array<double, 2> const l = limbRestLengthsMm(suit, limb);
            Skeleton const& s = suitSkeleton(suit);
            LimbBones const b = limbBones(limb);
            FrameOffsetMm const jp = s.joint[toUnderlying(b.parent)];
            FrameOffsetMm const jf = s.joint[toUnderlying(b.first)];
            Vec3<Length> const shoulder =
                bonePoint(parent, FrameOffsetMm{.right = jf.right - jp.right,
                                                .forward = jf.forward - jp.forward,
                                                .up = jf.up - jp.up});
            for (LimbDirections const& d : {LimbDirections{90.0, 0.0, 90.0, 90.0},
                                            LimbDirections{20.0, -50.0, 150.0, 170.0}}) {
                std::array<Vec3<Length>, 2> const j = limbJointsFrom(suit, limb, parent, d);
                EXPECT_NEAR(mmOf(magnitude(j[0] - shoulder)), l[0], 1e-9);
                EXPECT_NEAR(mmOf(magnitude(j[1] - j[0])), l[1], 1e-9);
            }
        }
    }
}

TEST(LimbJointsFromTest, TheLeftLimbMirrorsTheRight) {
    // An unrotated parent at the origin: the mirror plane is x = 0.
    BoneFrame const parent{.origin = {}, .right = k_x, .forward = k_y, .up = k_z};
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [left, right] : {std::array{Limb::k_left_arm, Limb::k_right_arm},
                                          std::array{Limb::k_left_leg, Limb::k_right_leg}}) {
            for (LimbDirections const& d : {LimbDirections{90.0, 0.0, 90.0, 90.0},
                                            LimbDirections{35.0, 140.0, 100.0, -60.0}}) {
                std::array<Vec3<Length>, 2> const l = limbJointsFrom(suit, left, parent, d);
                std::array<Vec3<Length>, 2> const r = limbJointsFrom(suit, right, parent, d);
                for (std::size_t i = 0; i < 2; ++i) {
                    EXPECT_QUANTITY_NEAR(l[i].x, -r[i].x, 1e-9 * mm);
                    EXPECT_QUANTITY_NEAR(l[i].y, r[i].y, 1e-9 * mm);
                    EXPECT_QUANTITY_NEAR(l[i].z, r[i].z, 1e-9 * mm);
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
