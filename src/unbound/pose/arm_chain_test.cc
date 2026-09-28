#include "src/unbound/pose/arm_chain.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

// The two-bone kernel of arm_chain.hpp (solveTwoBone).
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
