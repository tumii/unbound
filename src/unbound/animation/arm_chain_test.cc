/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_chain.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// The chain kernels of arm_chain.hpp: slerpUnit and solveTwoBone.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

double distanceMm(Vec3<Length> const& a, Vec3<Length> const& b) {
    return magnitude(a - b).numerical_value_in(mm);
}

// --- solveTwoBone ---

Vec3<double> mmVec(Vec3<Length> const& v) {
    return Vec3<double>{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                        v.z.numerical_value_in(mm)};
}

Vec3<Length> const k_root{100.0 * mm, -200.0 * mm, 1500.0 * mm};
Vec3<double> const k_down_hint{0.0, 0.0, -1.0};

struct Lengths {
    Length first;
    Length second;
};

// Equal and unequal segment lengths.
std::array<Lengths, 2> const k_lengths = {Lengths{300.0 * mm, 300.0 * mm},
                                          Lengths{320.0 * mm, 250.0 * mm}};

void expectSegmentLengths(TwoBonePosture const& p, Lengths const& l) {
    EXPECT_NEAR(distanceMm(p.joint, p.root) / l.first.numerical_value_in(mm), 1.0, 1e-9);
    EXPECT_NEAR(distanceMm(p.effector, p.joint) / l.second.numerical_value_in(mm), 1.0, 1e-9);
}

// `n` of the header: the part of `hint` orthogonal to `target - root`.
double hintSide(TwoBonePosture const& p, Vec3<Length> const& target, Vec3<double> const& hint) {
    Vec3<double> const along = normalized(mmVec(target - p.root));
    Vec3<double> const n = hint - along * dot(hint, along);
    return dot(mmVec(p.joint - p.root), n);
}

TEST(SolveTwoBoneTest, InsideTheAnnulusTheEffectorIsOnTheTargetAndTheJointOnTheHintSide) {
    Vec3<double> const hint{0.3, 1.0, -0.4};
    for (Lengths const& l : k_lengths) {
        for (double const fraction : {0.2, 0.5, 0.9}) {
            double const lo = std::abs((l.first - l.second).numerical_value_in(mm));
            double const hi = (l.first + l.second).numerical_value_in(mm);
            double const d = lo + ((hi - lo) * fraction) + 1.0;
            Vec3<Length> const target = k_root + normalized(Vec3<double>{1.0, 0.2, 0.1}) * (d * mm);
            TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, hint);
            expectSegmentLengths(p, l);
            EXPECT_NEAR(distanceMm(p.effector, target), 0.0, 1e-6) << fraction;
            EXPECT_GE(hintSide(p, target, hint), 0.0) << fraction;
            EXPECT_NEAR(distanceMm(p.root, k_root), 0.0, 1e-9);
        }
    }
}

TEST(SolveTwoBoneTest, ATargetAtExactlyFullReachIsReachedWithAStraightLimb) {
    for (Lengths const& l : k_lengths) {
        Vec3<Length> const target = k_root + Vec3<double>{0.0, 1.0, 0.0} * (l.first + l.second);
        TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, k_down_hint);
        expectSegmentLengths(p, l);
        EXPECT_NEAR(distanceMm(p.effector, target), 0.0, 1e-6);
    }
}

TEST(SolveTwoBoneTest, BeyondReachTheLimbIsStraightTowardTheTarget) {
    for (Lengths const& l : k_lengths) {
        Vec3<double> const dir = normalized(Vec3<double>{0.5, -0.4, 0.7});
        Vec3<Length> const target = k_root + dir * (l.first + l.second + 400.0 * mm);
        TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, k_down_hint);
        expectSegmentLengths(p, l);
        Vec3<Length> const expected = k_root + dir * (l.first + l.second);
        EXPECT_NEAR(distanceMm(p.effector, expected), 0.0, 1e-6);
        Vec3<Length> const expected_joint = k_root + dir * l.first;
        EXPECT_NEAR(distanceMm(p.joint, expected_joint), 0.0, 1e-6);
    }
}

// The full-reach band (k_two_bone_full_reach_tolerance_mm): a target within it, on the reach
// sphere, or 1e-10 mm (far above one rounding step, far inside the band) to either side of it
// gives the exactly straight limb with no bend toward the hint (orthogonal to the direction, so a
// bend would show fully along it) and the joint on the root-to-target line.
TEST(SolveTwoBoneTest, TargetsWithinTheFullReachBandGiveTheSameStraightLimbWithNoBend) {
    Vec3<double> const dir = normalized(Vec3<double>{0.6, -0.3, 0.2});
    Vec3<double> const hint = normalized(cross(dir, Vec3<double>{0.0, 0.0, 1.0}));
    for (Lengths const& l : k_lengths) {
        Length const reach = l.first + l.second;
        Vec3<Length> const straight_joint = k_root + dir * l.first;
        Vec3<Length> const straight_effector = k_root + dir * reach;
        std::array<Length, 4> const distances = {reach - (k_two_bone_full_reach_tolerance_mm * 0.5),
                                                 reach - (1e-10 * mm), reach, reach + (1e-10 * mm)};
        for (Length const d : distances) {
            Vec3<Length> const target = k_root + dir * d;
            TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, hint);
            SCOPED_TRACE(::testing::Message()
                         << "reach - d = " << (reach - d).numerical_value_in(mm));
            expectSegmentLengths(p, l);
            EXPECT_NEAR(distanceMm(p.joint, straight_joint), 0.0, 1e-9);
            EXPECT_NEAR(distanceMm(p.effector, straight_effector), 0.0, 1e-9);
            EXPECT_NEAR(dot(mmVec(p.joint - p.root), hint), 0.0, 1e-9);
            EXPECT_NEAR(magnitude(cross(mmVec(p.joint - p.root), dir)), 0.0, 1e-9);
        }
    }
}

// Just inside the band's lower edge the limb is not forced straight: the effector is on the
// target and the joint bends toward the hint.
TEST(SolveTwoBoneTest, JustBelowTheFullReachBandTheLimbBendsTowardTheHint) {
    Vec3<double> const dir = normalized(Vec3<double>{0.6, -0.3, 0.2});
    Vec3<double> const hint = normalized(cross(dir, Vec3<double>{0.0, 0.0, 1.0}));
    for (Lengths const& l : k_lengths) {
        Length const d = l.first + l.second - (k_two_bone_full_reach_tolerance_mm * 1000.0);
        Vec3<Length> const target = k_root + dir * d;
        TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, hint);
        expectSegmentLengths(p, l);
        EXPECT_NEAR(distanceMm(p.effector, target), 0.0, 1e-6);
        EXPECT_GT(dot(mmVec(p.joint - p.root), hint), 0.0);
    }
}

TEST(SolveTwoBoneTest, BelowTheInnerRadiusTheLimbFoldsTowardTheTarget) {
    Lengths const l{320.0 * mm, 250.0 * mm};
    Vec3<double> const dir = normalized(Vec3<double>{-0.3, 0.8, 0.2});
    Vec3<Length> const target = k_root + dir * (30.0 * mm);
    TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, k_down_hint);
    expectSegmentLengths(p, l);
    Vec3<Length> const expected = k_root + dir * (l.first - l.second);
    EXPECT_NEAR(distanceMm(p.effector, expected), 0.0, 1e-6);
}

// The inner-reach band (k_two_bone_inner_reach_tolerance_mm): a target within it, on the inner
// reach sphere, or 1e-10 mm to either side of it gives the exactly folded limb with no bend
// toward the hint, the joint ahead of the root when the first segment is the longer one and
// behind it otherwise.
TEST(SolveTwoBoneTest, TargetsWithinTheInnerReachBandGiveTheSameFoldedLimbWithNoBend) {
    Vec3<double> const dir = normalized(Vec3<double>{-0.3, 0.8, 0.2});
    Vec3<double> const hint = normalized(cross(dir, Vec3<double>{0.0, 0.0, 1.0}));
    for (Lengths const& l : {Lengths{320.0 * mm, 250.0 * mm}, Lengths{250.0 * mm, 320.0 * mm}}) {
        Length const inner = abs(l.first - l.second);
        double const joint_side = l.first > l.second ? 1.0 : -1.0;
        Vec3<Length> const folded_joint = k_root + dir * (l.first * joint_side);
        Vec3<Length> const folded_effector = k_root + dir * inner;
        std::array<Length, 5> const distances = {
            inner - (1e-10 * mm), inner, inner + (1e-10 * mm),
            inner + (k_two_bone_inner_reach_tolerance_mm * 0.5),
            inner + k_two_bone_inner_reach_tolerance_mm};
        for (Length const d : distances) {
            Vec3<Length> const target = k_root + dir * d;
            TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, hint);
            SCOPED_TRACE(::testing::Message()
                         << "first " << l.first.numerical_value_in(mm)
                         << " d - inner = " << (d - inner).numerical_value_in(mm));
            expectSegmentLengths(p, l);
            EXPECT_NEAR(distanceMm(p.joint, folded_joint), 0.0, 1e-9);
            EXPECT_NEAR(distanceMm(p.effector, folded_effector), 0.0, 1e-9);
            EXPECT_NEAR(dot(mmVec(p.joint - p.root), hint), 0.0, 1e-9);
            EXPECT_NEAR(magnitude(cross(mmVec(p.joint - p.root), dir)), 0.0, 1e-9);
        }
    }
}

// Just above the inner band the limb is not forced folded: the effector is on the target and
// the joint bends toward the hint.
TEST(SolveTwoBoneTest, JustAboveTheInnerReachBandTheLimbBendsTowardTheHint) {
    Vec3<double> const dir = normalized(Vec3<double>{-0.3, 0.8, 0.2});
    Vec3<double> const hint = normalized(cross(dir, Vec3<double>{0.0, 0.0, 1.0}));
    for (Lengths const& l : {Lengths{320.0 * mm, 250.0 * mm}, Lengths{250.0 * mm, 320.0 * mm}}) {
        Length const d = abs(l.first - l.second) + (k_two_bone_inner_reach_tolerance_mm * 1000.0);
        Vec3<Length> const target = k_root + dir * d;
        TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, hint);
        expectSegmentLengths(p, l);
        EXPECT_NEAR(distanceMm(p.effector, target), 0.0, 1e-6);
        EXPECT_GT(dot(mmVec(p.joint - p.root), hint), 0.0);
    }
}

TEST(SolveTwoBoneTest, ATargetOnTheRootUsesTheHintAsTheDirectionAndStaysFinite) {
    Vec3<double> const hint{0.0, 0.0, -2.0};
    for (Lengths const& l : k_lengths) {
        TwoBonePosture const p = solveTwoBone(k_root, k_root, l.first, l.second, hint);
        expectSegmentLengths(p, l);
        Vec3<Length> const expected = k_root + normalized(hint) * abs(l.first - l.second);
        EXPECT_NEAR(distanceMm(p.effector, expected), 0.0, 1e-6);
        EXPECT_TRUE(std::isfinite(p.joint.x.numerical_value_in(mm)));
        EXPECT_TRUE(std::isfinite(p.joint.y.numerical_value_in(mm)));
        EXPECT_TRUE(std::isfinite(p.joint.z.numerical_value_in(mm)));
    }
}

TEST(SolveTwoBoneTest, AHintParallelToTheTargetStillReachesItWithFiniteExactLengths) {
    for (Lengths const& l : k_lengths) {
        for (Vec3<double> const dir : {Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0}}) {
            Vec3<Length> const target = k_root + dir * (400.0 * mm);
            TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, dir);
            expectSegmentLengths(p, l);
            EXPECT_NEAR(distanceMm(p.effector, target), 0.0, 1e-6);
            EXPECT_TRUE(std::isfinite(p.joint.x.numerical_value_in(mm)));
            EXPECT_TRUE(std::isfinite(p.joint.y.numerical_value_in(mm)));
            EXPECT_TRUE(std::isfinite(p.joint.z.numerical_value_in(mm)));
        }
    }
}

TEST(SolveTwoBoneTest, FlippingTheHintFlipsTheJointToTheOtherSide) {
    Lengths const l{300.0 * mm, 300.0 * mm};
    Vec3<Length> const target = k_root + Vec3<double>{1.0, 0.0, 0.0} * (400.0 * mm);
    Vec3<double> const up{0.0, 0.0, 1.0};
    TwoBonePosture const above = solveTwoBone(k_root, target, l.first, l.second, up);
    TwoBonePosture const below = solveTwoBone(k_root, target, l.first, l.second, up * -1.0);
    EXPECT_GT(above.joint.z, k_root.z);
    EXPECT_LT(below.joint.z, k_root.z);
}

TEST(SolveTwoBoneTest, IsDeterministicToTheBit) {
    Vec3<Length> const target{450.0 * mm, 90.0 * mm, 1320.0 * mm};
    Vec3<double> const hint{0.2, -0.7, -0.5};
    TwoBonePosture const a = solveTwoBone(k_root, target, 320.0 * mm, 250.0 * mm, hint);
    TwoBonePosture const b = solveTwoBone(k_root, target, 320.0 * mm, 250.0 * mm, hint);
    for (auto const& [x, y] : {std::pair{a.root, b.root}, std::pair{a.joint, b.joint},
                               std::pair{a.effector, b.effector}}) {
        EXPECT_EQ(x.x.numerical_value_in(mm), y.x.numerical_value_in(mm));
        EXPECT_EQ(x.y.numerical_value_in(mm), y.y.numerical_value_in(mm));
        EXPECT_EQ(x.z.numerical_value_in(mm), y.z.numerical_value_in(mm));
    }
}

// --- slerpUnit ---

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

void expectSameDirection(Vec3<double> const& expected, Vec3<double> const& actual, double tol) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

Vec3<double> const k_slerp_a = normalized(Vec3<double>{1.0, 0.2, -0.3});
Vec3<double> const k_slerp_b = normalized(Vec3<double>{-0.1, 0.9, 0.4});
Vec3<double> const k_any_axis{0.0, 0.0, 1.0};

TEST(SlerpUnitTest, EndpointsAreTheInputs) {
    expectSameDirection(k_slerp_a, slerpUnit(k_slerp_a, k_slerp_b, 0.0, k_any_axis), 1e-12);
    expectSameDirection(k_slerp_b, slerpUnit(k_slerp_a, k_slerp_b, 1.0, k_any_axis), 1e-12);
}

TEST(SlerpUnitTest, ResultIsUnitAndItsAngleFromAIsTTimesTheTotalAngle) {
    double const total = angleBetween(k_slerp_a, k_slerp_b);
    for (double const t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        Vec3<double> const r = slerpUnit(k_slerp_a, k_slerp_b, t, k_any_axis);
        EXPECT_NEAR(magnitude(r), 1.0, 1e-12) << "t=" << t;
        EXPECT_NEAR(angleBetween(k_slerp_a, r), t * total, 1e-9) << "t=" << t;
        EXPECT_NEAR(angleBetween(r, k_slerp_b), (1.0 - t) * total, 1e-9) << "t=" << t;
    }
}

TEST(SlerpUnitTest, TIsClampedToZeroOne) {
    expectSameDirection(k_slerp_a, slerpUnit(k_slerp_a, k_slerp_b, -0.5, k_any_axis), 1e-12);
    expectSameDirection(k_slerp_b, slerpUnit(k_slerp_a, k_slerp_b, 1.7, k_any_axis), 1e-12);
}

TEST(SlerpUnitTest, EqualEndsGiveTheInput) {
    for (double const t : {0.0, 0.3, 1.0}) {
        expectSameDirection(k_slerp_a, slerpUnit(k_slerp_a, k_slerp_a, t, k_any_axis), 1e-12);
    }
}

TEST(SlerpUnitTest, AntiparallelEndsRotateAboutTheGivenAxis) {
    Vec3<double> const a{1.0, 0.0, 0.0};
    Vec3<double> const b{-1.0, 0.0, 0.0};
    for (Vec3<double> const& axis : {Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 1.0, 0.0}}) {
        Vec3<double> const mid = slerpUnit(a, b, 0.5, axis);
        EXPECT_NEAR(magnitude(mid), 1.0, 1e-12);
        EXPECT_NEAR(dot(mid, a), 0.0, 1e-9);
        EXPECT_NEAR(dot(mid, b), 0.0, 1e-9);
        EXPECT_NEAR(dot(mid, axis), 0.0, 1e-9)
            << "the midpoint lies in the plane normal to the axis";
        {
            SCOPED_TRACE("right-hand rule: a quarter turn of a about axis is cross(axis, a)");
            expectSameDirection(cross(axis, a), mid, 1e-9);
        }
        for (double const t : {0.25, 0.75}) {
            Vec3<double> const r = slerpUnit(a, b, t, axis);
            EXPECT_NEAR(dot(r, axis), 0.0, 1e-9);
            EXPECT_NEAR(angleBetween(a, r), t * std::numbers::pi, 1e-9);
        }
    }
}

}  // namespace
}  // namespace unbound
