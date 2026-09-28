#include "src/unbound/pose/arm_chain.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

// PLAN-arm-kinematics's own Test contract for arm_chain.hpp's four free functions
// (postureViolation, solvePosture, advancePosture, posturePath). Never exercised through the
// utility arm's own tuning (arm_pose.hpp's utilityArmSpec, armKeyframes) -- every spec, base
// point and target here is local to this file, chosen only to isolate one constraint/behaviour at
// a time, per the plan's own "Must not be tested" list (no FABRIK iteration count, no pinned
// intermediate joint position along a path).
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double degToRad(double deg) { return deg * std::numbers::pi / 180.0; }

Length const k_seg = 300.0 * mm;

// A generic 3x300mm chain: generous bend (120 deg, "a near-fold") and root cone (90 deg) limits,
// straight down at rest -- used by every test below except the ones that need a tighter spec of
// their own to isolate a single constraint.
ArmChainSpec const k_spec = {
    .segment_length = {k_seg, k_seg, k_seg},
    .bend_max_rad = {degToRad(120.0), degToRad(120.0)},
    .root_cone_half_angle_rad = degToRad(90.0),
    .rest_direction = Vec3<double>{0.0, 0.0, -1.0},
    .max_rate_rad_s = 10.0,
};

Vec3<Length> const k_base{0.0 * mm, 0.0 * mm, 0.0 * mm};

double angleBetweenRad(Vec3<double> const& a, Vec3<double> const& b) {
    return std::acos(std::clamp(dot(a, b), -1.0, 1.0));
}

// `spec.rest_direction`, extended `spec.segment_length[i]` at each step -- satisfies every
// constraint of `spec` trivially (0 bend, 0 cone offset, exact lengths), so it is always a valid
// hint/`from` posture for `spec` regardless of `spec`'s own limits.
ArmPosture straightPosture(ArmChainSpec const& spec, Vec3<Length> const& base) {
    std::array<Vec3<Length>, 4> joint;
    joint[0] = base;
    for (int i = 0; i < 3; ++i) {
        joint[i + 1] = joint[i] + spec.rest_direction * spec.segment_length[i];
    }
    return ArmPosture{joint};
}

double distanceMm(Vec3<Length> const& a, Vec3<Length> const& b) {
    return magnitude(a - b).numerical_value_in(mm);
}

// --- postureViolation ---

TEST(PostureViolationTest, StraightChainAlongRestDirectionIsNone) {
    ArmPosture const posture = straightPosture(k_spec, k_base);
    EXPECT_EQ(postureViolation(k_spec, posture), ArmPostureViolation::k_none);
}

TEST(PostureViolationTest, OneSegmentOnePercentTooLongIsASegmentLengthViolation) {
    ArmPosture posture = straightPosture(k_spec, k_base);
    posture.joint[1] = posture.joint[0] + k_spec.rest_direction * (k_spec.segment_length[0] * 1.01);
    EXPECT_EQ(postureViolation(k_spec, posture), ArmPostureViolation::k_segment_length);
}

TEST(PostureViolationTest, BaseDirectionPastTheRootConeIsARootConeViolation) {
    double const theta = degToRad(100.0);  // 10 deg past the 90 deg cone half-angle
    Vec3<double> const dir{std::sin(theta), 0.0, -std::cos(theta)};
    std::array<Vec3<Length>, 4> joint;
    joint[0] = k_base;
    for (int i = 0; i < 3; ++i) joint[i + 1] = joint[i] + dir * k_spec.segment_length[i];
    ArmPosture const posture{joint};
    EXPECT_EQ(postureViolation(k_spec, posture), ArmPostureViolation::k_root_cone);
}

TEST(PostureViolationTest, TurnAtJointOneOverTheBendMaxIsABendJointOneViolation) {
    double const phi = k_spec.bend_max_rad[0] + degToRad(1.0);
    Vec3<double> const dir0 = k_spec.rest_direction;
    Vec3<double> const dir1{std::sin(phi), 0.0, -std::cos(phi)};
    std::array<Vec3<Length>, 4> joint;
    joint[0] = k_base;
    joint[1] = joint[0] + dir0 * k_spec.segment_length[0];
    joint[2] = joint[1] + dir1 * k_spec.segment_length[1];
    joint[3] = joint[2] + dir1 * k_spec.segment_length[2];  // no further bend at joint_2
    ArmPosture const posture{joint};
    EXPECT_EQ(postureViolation(k_spec, posture), ArmPostureViolation::k_bend_joint_1);
}

TEST(PostureViolationTest, TurnAtJointTwoOverTheBendMaxIsABendJointTwoViolation) {
    double const phi = k_spec.bend_max_rad[1] + degToRad(1.0);
    Vec3<double> const dir0 = k_spec.rest_direction;  // 0 bend at joint_1
    Vec3<double> const dir2{std::sin(phi), 0.0, -std::cos(phi)};
    std::array<Vec3<Length>, 4> joint;
    joint[0] = k_base;
    joint[1] = joint[0] + dir0 * k_spec.segment_length[0];
    joint[2] = joint[1] + dir0 * k_spec.segment_length[1];
    joint[3] = joint[2] + dir2 * k_spec.segment_length[2];
    ArmPosture const posture{joint};
    EXPECT_EQ(postureViolation(k_spec, posture), ArmPostureViolation::k_bend_joint_2);
}

// Enum-order rule: k_segment_length is checked (and so reported) before k_root_cone, even though
// this posture's base direction is also 10 deg past the cone.
TEST(PostureViolationTest, LengthAndConeBothViolatedReportsSegmentLengthFirst) {
    double const theta = degToRad(100.0);
    Vec3<double> const dir{std::sin(theta), 0.0, -std::cos(theta)};
    std::array<Vec3<Length>, 4> joint;
    joint[0] = k_base;
    joint[1] = joint[0] + dir * (k_spec.segment_length[0] * 1.01);
    joint[2] = joint[1] + dir * k_spec.segment_length[1];
    joint[3] = joint[2] + dir * k_spec.segment_length[2];
    ArmPosture const posture{joint};
    EXPECT_EQ(postureViolation(k_spec, posture), ArmPostureViolation::k_segment_length);
}

// --- solvePosture ---

TEST(SolvePostureTest, ReachableTargetWithinLimitsLandsWithinToleranceAndIsCompliant) {
    Vec3<Length> const target = k_base + Vec3<Length>{300.0 * mm, 0.0 * mm, -600.0 * mm};
    ArmPosture const hint = straightPosture(k_spec, k_base);

    ArmPosture const result = solvePosture(k_spec, k_base, target, hint);

    EXPECT_EQ(postureViolation(k_spec, result), ArmPostureViolation::k_none);
    EXPECT_LE(distanceMm(result.joint[3], target),
              k_arm_chain_target_tolerance_mm.numerical_value_in(mm));
}

TEST(SolvePostureTest, TargetBeyondTotalReachLandsOnTheReachSphereTowardTheTarget) {
    Vec3<Length> const target = k_base + k_spec.rest_direction * (5000.0 * mm);
    ArmPosture const hint = straightPosture(k_spec, k_base);

    ArmPosture const result = solvePosture(k_spec, k_base, target, hint);

    EXPECT_EQ(postureViolation(k_spec, result), ArmPostureViolation::k_none);
    Length const reach =
        k_spec.segment_length[0] + k_spec.segment_length[1] + k_spec.segment_length[2];
    Vec3<Length> const expected_effector = k_base + k_spec.rest_direction * reach;
    EXPECT_LE(distanceMm(result.joint[3], expected_effector),
              k_arm_chain_target_tolerance_mm.numerical_value_in(mm));
}

// A target 300mm from the base, reachable only by folding the chain back on itself far more than
// a 5 deg-per-joint bend budget allows (three 300mm links bent at most 5+5=10 deg total can only
// shorten the fully-extended 900mm reach to roughly 898mm -- nowhere near 300mm), regardless of
// which direction FABRIK aims the (nearly unconstrained, 179 deg) root cone. The bend limit is
// what binds here, isolated from the root cone by making the cone generous.
TEST(SolvePostureTest, ATargetNeedingMoreBendThanTheLimitAllowsStaysCompliantButMissesByALot) {
    ArmChainSpec tight_bend_spec = k_spec;
    tight_bend_spec.bend_max_rad = {degToRad(5.0), degToRad(5.0)};
    tight_bend_spec.root_cone_half_angle_rad = degToRad(179.0);

    Vec3<Length> const target = k_base + k_spec.rest_direction * (300.0 * mm);
    ArmPosture const hint = straightPosture(tight_bend_spec, k_base);

    ArmPosture const result = solvePosture(tight_bend_spec, k_base, target, hint);

    EXPECT_EQ(postureViolation(tight_bend_spec, result), ArmPostureViolation::k_none);
    EXPECT_GT(distanceMm(result.joint[3], target),
              k_arm_chain_target_tolerance_mm.numerical_value_in(mm));
}

TEST(SolvePostureTest, IsDeterministicAcrossRepeatedCallsWithTheSameArguments) {
    Vec3<Length> const target = k_base + Vec3<Length>{300.0 * mm, 0.0 * mm, -600.0 * mm};
    ArmPosture const hint = straightPosture(k_spec, k_base);

    ArmPosture const first = solvePosture(k_spec, k_base, target, hint);
    ArmPosture const second = solvePosture(k_spec, k_base, target, hint);

    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(first.joint[i].x, second.joint[i].x) << "joint " << i;
        EXPECT_EQ(first.joint[i].y, second.joint[i].y) << "joint " << i;
        EXPECT_EQ(first.joint[i].z, second.joint[i].z) << "joint " << i;
    }
}

// The hint's own \pre is only `hint.joint[0] == base`; every other field may be arbitrarily wrong
// (here: a hugely-too-long first segment, a hugely-too-short second, a wildly turned third) and
// the result must still reach the same, otherwise perfectly reachable, target.
TEST(SolvePostureTest, AHintViolatingEveryOtherConstraintStillReachesAReachableTarget) {
    Vec3<Length> const target = k_base + Vec3<Length>{300.0 * mm, 0.0 * mm, -600.0 * mm};
    std::array<Vec3<Length>, 4> bad_joint;
    bad_joint[0] = k_base;
    bad_joint[1] = k_base + Vec3<Length>{0.0 * mm, 0.0 * mm, -9000.0 * mm};
    bad_joint[2] = bad_joint[1] + Vec3<Length>{1.0 * mm, 0.0 * mm, 0.0 * mm};
    bad_joint[3] = bad_joint[2] + Vec3<Length>{5000.0 * mm, 0.0 * mm, 0.0 * mm};
    ArmPosture const bad_hint{bad_joint};
    ASSERT_NE(postureViolation(k_spec, bad_hint), ArmPostureViolation::k_none)
        << "test setup: the hint must actually violate a constraint";

    ArmPosture const result = solvePosture(k_spec, k_base, target, bad_hint);

    EXPECT_EQ(postureViolation(k_spec, result), ArmPostureViolation::k_none);
    EXPECT_LE(distanceMm(result.joint[3], target),
              k_arm_chain_target_tolerance_mm.numerical_value_in(mm));
}

// --- advancePosture ---

TEST(AdvancePostureTest, SmallDtRotatesEachSegmentByAtMostTheRateCapAndStaysCompliant) {
    ArmPosture const from = straightPosture(k_spec, k_base);
    Vec3<Length> const target = k_base + Vec3<Length>{300.0 * mm, 0.0 * mm, -600.0 * mm};
    SecondF64 const dt = 0.001 * s;

    ArmPosture const result = advancePosture(k_spec, from, target, dt);

    EXPECT_EQ(postureViolation(k_spec, result), ArmPostureViolation::k_none);
    double const max_angle_rad = k_spec.max_rate_rad_s * dt.numerical_value_in(s) + 1e-9;
    for (int i = 0; i < 3; ++i) {
        Vec3<double> const from_dir = normalized(from.joint[i + 1] - from.joint[i]);
        Vec3<double> const result_dir = normalized(result.joint[i + 1] - result.joint[i]);
        EXPECT_LE(angleBetweenRad(from_dir, result_dir), max_angle_rad) << "segment " << i;
    }
}

TEST(AdvancePostureTest, HugeDtConvergesToTheSolvedPostureAndStaysCompliant) {
    ArmPosture const from = straightPosture(k_spec, k_base);
    Vec3<Length> const target = k_base + Vec3<Length>{300.0 * mm, 0.0 * mm, -600.0 * mm};
    SecondF64 const huge_dt = 1000.0 * s;

    ArmPosture const expected = solvePosture(k_spec, k_base, target, from);
    ArmPosture const result = advancePosture(k_spec, from, target, huge_dt);

    EXPECT_EQ(postureViolation(k_spec, result), ArmPostureViolation::k_none);
    for (int i = 0; i < 4; ++i) {
        EXPECT_NEAR(expected.joint[i].x.numerical_value_in(mm),
                    result.joint[i].x.numerical_value_in(mm), 1e-6)
            << "joint " << i;
        EXPECT_NEAR(expected.joint[i].y.numerical_value_in(mm),
                    result.joint[i].y.numerical_value_in(mm), 1e-6)
            << "joint " << i;
        EXPECT_NEAR(expected.joint[i].z.numerical_value_in(mm),
                    result.joint[i].z.numerical_value_in(mm), 1e-6)
            << "joint " << i;
    }
}

// --- posturePath ---

TEST(PosturePathTest, ZeroElapsedReturnsFromExactly) {
    ArmPosture const from = straightPosture(k_spec, k_base);
    Vec3<Length> const target = k_base + Vec3<Length>{300.0 * mm, 0.0 * mm, -600.0 * mm};

    ArmPosture const result = posturePath(k_spec, from, target, 0.0);

    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(result.joint[i].x, from.joint[i].x) << "joint " << i;
        EXPECT_EQ(result.joint[i].y, from.joint[i].y) << "joint " << i;
        EXPECT_EQ(result.joint[i].z, from.joint[i].z) << "joint " << i;
    }
}

TEST(PosturePathTest, EffectorDistanceToTargetIsNonIncreasingOverTheSweep) {
    ArmPosture const from = straightPosture(k_spec, k_base);
    Vec3<Length> const target = k_base + Vec3<Length>{300.0 * mm, 0.0 * mm, -600.0 * mm};

    double previous_distance_mm = distanceMm(from.joint[3], target);
    for (double elapsed = 0.01; elapsed <= 0.5 + 1e-9; elapsed += 0.01) {
        ArmPosture const posture = posturePath(k_spec, from, target, elapsed);
        double const distance_mm = distanceMm(posture.joint[3], target);
        EXPECT_LE(distance_mm, previous_distance_mm + 1e-6) << "elapsed=" << elapsed;
        previous_distance_mm = distance_mm;
    }
}

TEST(PosturePathTest, ComposesAcrossAStepAlignedSplit) {
    ArmPosture const from = straightPosture(k_spec, k_base);
    Vec3<Length> const target = k_base + Vec3<Length>{300.0 * mm, 0.0 * mm, -600.0 * mm};
    double const t1 = 2.0 * k_arm_chain_step_s;  // an exact multiple of the sub-step
    double const t2 = 0.035;

    ArmPosture const combined = posturePath(k_spec, from, target, t1 + t2);
    ArmPosture const midpoint = posturePath(k_spec, from, target, t1);
    ArmPosture const split = posturePath(k_spec, midpoint, target, t2);

    for (int i = 0; i < 4; ++i) {
        EXPECT_NEAR(combined.joint[i].x.numerical_value_in(mm),
                    split.joint[i].x.numerical_value_in(mm), 1e-6)
            << "joint " << i;
        EXPECT_NEAR(combined.joint[i].y.numerical_value_in(mm),
                    split.joint[i].y.numerical_value_in(mm), 1e-6)
            << "joint " << i;
        EXPECT_NEAR(combined.joint[i].z.numerical_value_in(mm),
                    split.joint[i].z.numerical_value_in(mm), 1e-6)
            << "joint " << i;
    }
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

TEST(SolveTwoBoneTest, BelowTheInnerRadiusTheLimbFoldsTowardTheTarget) {
    Lengths const l{320.0 * mm, 250.0 * mm};
    Vec3<double> const dir = normalized(Vec3<double>{-0.3, 0.8, 0.2});
    Vec3<Length> const target = k_root + dir * (30.0 * mm);
    TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, k_down_hint);
    expectSegmentLengths(p, l);
    Vec3<Length> const expected = k_root + dir * (l.first - l.second);
    EXPECT_NEAR(distanceMm(p.effector, expected), 0.0, 1e-6);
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

}  // namespace
}  // namespace unbound
