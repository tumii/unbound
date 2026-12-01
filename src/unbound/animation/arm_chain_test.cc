/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_chain.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// The chain kernels of arm_chain.hpp: slerpUnit, solveChain and solveTwoBone.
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

// The full-reach band (k_two_bone_full_reach_tolerance_mm): a target within it, or on the reach
// sphere up to rounding on either side, gives the exactly straight limb with no bend toward the
// hint, the same limb whichever side the rounding falls.
TEST(SolveTwoBoneTest, TargetsWithinTheFullReachBandGiveTheSameStraightLimbWithNoBend) {
    Vec3<double> const dir = normalized(Vec3<double>{0.6, -0.3, 0.2});
    // A hint orthogonal to the direction, so a bend would show fully along it.
    Vec3<double> const hint = normalized(cross(dir, Vec3<double>{0.0, 0.0, 1.0}));
    for (Lengths const& l : k_lengths) {
        Length const reach = l.first + l.second;
        Vec3<Length> const straight_joint = k_root + dir * l.first;
        Vec3<Length> const straight_effector = k_root + dir * reach;
        std::array<Length, 4> const distances = {reach - (k_two_bone_full_reach_tolerance_mm * 0.5),
                                                 reach - (1e-13 * mm), reach, reach + (1e-13 * mm)};
        for (Length const d : distances) {
            Vec3<Length> const target = k_root + dir * d;
            TwoBonePosture const p = solveTwoBone(k_root, target, l.first, l.second, hint);
            SCOPED_TRACE(::testing::Message()
                         << "reach - d = " << (reach - d).numerical_value_in(mm));
            expectSegmentLengths(p, l);
            EXPECT_NEAR(distanceMm(p.joint, straight_joint), 0.0, 1e-9);
            EXPECT_NEAR(distanceMm(p.effector, straight_effector), 0.0, 1e-9);
            EXPECT_NEAR(dot(mmVec(p.joint - p.root), hint), 0.0, 1e-9);
            // The joint on the root-to-target line.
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
        // Right-hand rule: a quarter turn of `a` about `axis` is cross(axis, a).
        expectSameDirection(cross(axis, a), mid, 1e-9);
        for (double const t : {0.25, 0.75}) {
            Vec3<double> const r = slerpUnit(a, b, t, axis);
            EXPECT_NEAR(dot(r, axis), 0.0, 1e-9);
            EXPECT_NEAR(angleBetween(a, r), t * std::numbers::pi, 1e-9);
        }
    }
}

// --- solveChain ---

Vec3<Length> const k_base{-150.0 * mm, 80.0 * mm, 1200.0 * mm};

// A tiny deterministic generator for hint directions (no std::random: same bits everywhere).
struct Lcg {
    std::uint64_t state;
    double next() {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<double>(state >> 11) / static_cast<double>(1ULL << 53) * 2.0 - 1.0;
    }
    Vec3<double> direction() {
        for (;;) {
            Vec3<double> const v{next(), next(), next()};
            double const m = magnitude(v);
            if (m > 0.1 && m <= 1.0) return v * (1.0 / m);
        }
    }
};

// A hint of `lengths.size() + 1` points from `base`, random directions.
std::vector<Vec3<Length>> randomHint(Lcg& rng, std::span<Length const> lengths) {
    std::vector<Vec3<Length>> hint{k_base};
    for (Length const l : lengths) hint.push_back(hint.back() + rng.direction() * l);
    return hint;
}

Length sumOf(std::span<Length const> lengths) {
    Length s = 0.0 * mm;
    for (Length const l : lengths) s = s + l;
    return s;
}

std::vector<std::vector<Length>> const k_chains = {
    {400.0 * mm},
    {250.0 * mm, 250.0 * mm},
    {250.0 * mm, 250.0 * mm, 500.0 * mm},
    {120.0 * mm, 150.0 * mm, 130.0 * mm, 170.0 * mm},
    {160.0 * mm, 160.0 * mm, 160.0 * mm, 160.0 * mm, 160.0 * mm},
};

void expectChainShape(ChainPosture const& c, std::span<Length const> lengths) {
    ASSERT_EQ(c.segment_count, lengths.size());
    EXPECT_EQ(c.joint[0].x.numerical_value_in(mm), k_base.x.numerical_value_in(mm));
    EXPECT_EQ(c.joint[0].y.numerical_value_in(mm), k_base.y.numerical_value_in(mm));
    EXPECT_EQ(c.joint[0].z.numerical_value_in(mm), k_base.z.numerical_value_in(mm));
    for (std::size_t i = 0; i < lengths.size(); ++i) {
        EXPECT_NEAR(distanceMm(c.joint[i + 1], c.joint[i]) / lengths[i].numerical_value_in(mm), 1.0,
                    1e-9)
            << "segment " << i;
    }
    for (std::size_t i = lengths.size() + 1; i < c.joint.size(); ++i) {
        EXPECT_EQ(magnitude(c.joint[i]).numerical_value_in(mm), 0.0) << "entry " << i;
    }
}

// The documented convergence class: d in [r + 0.25 S, 0.9 S], r = max(0, 2 max(lengths) - S).
TEST(SolveChainTest, ReachableTargetsAreReachedWithinTheToleranceWhateverTheHint) {
    Lcg rng{7};
    for (std::vector<Length> const& lengths : k_chains) {
        if (lengths.size() < 2) continue;
        Length const s = sumOf(lengths);
        Length const r = std::max<Length>(0.0 * mm, *std::ranges::max_element(lengths) * 2.0 - s);
        for (double const f : {0.0, 0.3, 0.6, 1.0}) {
            Length const d = r + s * 0.25 + (s * 0.9 - r - s * 0.25) * f;
            for (int trial = 0; trial < 20; ++trial) {
                Vec3<Length> const target = k_base + rng.direction() * d;
                std::vector<Vec3<Length>> const hint = randomHint(rng, lengths);
                ChainPosture const c = solveChain(k_base, target, lengths, hint);
                expectChainShape(c, lengths);
                EXPECT_LE(distanceMm(c.joint[lengths.size()], target),
                          k_arm_chain_target_tolerance_mm.numerical_value_in(mm))
                    << "n=" << lengths.size() << " d=" << d.numerical_value_in(mm);
            }
        }
    }
}

TEST(SolveChainTest, UnreachableTargetsGiveAStraightChainTowardTheTarget) {
    Lcg rng{11};
    for (std::vector<Length> const& lengths : k_chains) {
        Length const s = sumOf(lengths);
        Vec3<double> const dir = rng.direction();
        Vec3<Length> const target = k_base + dir * (s * 1.5);
        ChainPosture const c = solveChain(k_base, target, lengths, randomHint(rng, lengths));
        expectChainShape(c, lengths);
        Length along = 0.0 * mm;
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            along = along + lengths[i];
            EXPECT_NEAR(distanceMm(c.joint[i + 1], k_base + dir * along), 0.0, 1e-6)
                << "n=" << lengths.size() << " joint " << i + 1;
        }
    }
}

TEST(SolveChainTest, ATargetAtExactlyTheFullReachIsReachedByTheStraightChain) {
    Lcg rng{13};
    for (std::vector<Length> const& lengths : k_chains) {
        Vec3<double> const dir{0.0, 0.0, -1.0};
        Vec3<Length> const target = k_base + dir * sumOf(lengths);
        ChainPosture const c = solveChain(k_base, target, lengths, randomHint(rng, lengths));
        expectChainShape(c, lengths);
        EXPECT_NEAR(distanceMm(c.joint[lengths.size()], target), 0.0, 1e-6)
            << "n=" << lengths.size();
        EXPECT_NEAR(distanceMm(c.joint[1], k_base + dir * lengths[0]), 0.0, 1e-6);
    }
}

TEST(SolveChainTest, ATargetOnTheBaseKeepsTheHintsDirections) {
    Lcg rng{17};
    for (std::vector<Length> const& lengths : k_chains) {
        std::vector<Vec3<Length>> const hint = randomHint(rng, lengths);
        ChainPosture const c = solveChain(k_base, k_base, lengths, hint);
        expectChainShape(c, lengths);
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            Vec3<double> const want = normalized(hint[i + 1] - hint[i]);
            Vec3<double> const got = normalized(c.joint[i + 1] - c.joint[i]);
            EXPECT_NEAR(dot(want, got), 1.0, 1e-9) << "n=" << lengths.size() << " segment " << i;
        }
    }
}

TEST(SolveChainTest, ARelengthenedHintKeepsItsDirectionsWhenItsSegmentsHaveOtherLengths) {
    std::vector<Length> const lengths{200.0 * mm, 300.0 * mm, 100.0 * mm};
    std::vector<Vec3<Length>> const hint{k_base,
                                         k_base + Vec3<Length>{0.0 * mm, 0.0 * mm, 50.0 * mm},
                                         k_base + Vec3<Length>{70.0 * mm, 0.0 * mm, 50.0 * mm},
                                         k_base + Vec3<Length>{70.0 * mm, -900.0 * mm, 50.0 * mm}};
    ChainPosture const c = solveChain(k_base, k_base, lengths, hint);
    expectChainShape(c, lengths);
    EXPECT_NEAR(dot(normalized(c.joint[1] - c.joint[0]), Vec3<double>{0.0, 0.0, 1.0}), 1.0, 1e-9);
    EXPECT_NEAR(dot(normalized(c.joint[2] - c.joint[1]), Vec3<double>{1.0, 0.0, 0.0}), 1.0, 1e-9);
    EXPECT_NEAR(dot(normalized(c.joint[3] - c.joint[2]), Vec3<double>{0.0, -1.0, 0.0}), 1.0, 1e-9);
}

TEST(SolveChainTest, IsDeterministicToTheBit) {
    Lcg rng{19};
    for (std::vector<Length> const& lengths : k_chains) {
        std::vector<Vec3<Length>> const hint = randomHint(rng, lengths);
        Vec3<Length> const target = k_base + rng.direction() * (sumOf(lengths) * 0.6);
        ChainPosture const a = solveChain(k_base, target, lengths, hint);
        ChainPosture const b = solveChain(k_base, target, lengths, hint);
        ASSERT_EQ(a.segment_count, b.segment_count);
        for (std::size_t i = 0; i < a.joint.size(); ++i) {
            EXPECT_EQ(a.joint[i].x.numerical_value_in(mm), b.joint[i].x.numerical_value_in(mm));
            EXPECT_EQ(a.joint[i].y.numerical_value_in(mm), b.joint[i].y.numerical_value_in(mm));
            EXPECT_EQ(a.joint[i].z.numerical_value_in(mm), b.joint[i].z.numerical_value_in(mm));
        }
    }
}

// Every class keeps the base and the exact lengths for every chain length 1..5, targets inside
// the reach included (where a single segment only has to keep its shape).
TEST(SolveChainTest, BaseAndLengthsAreExactInEveryClass) {
    Lcg rng{23};
    for (std::vector<Length> const& lengths : k_chains) {
        for (double const f : {0.0, 0.05, 0.5, 0.9, 1.0, 2.0}) {
            Vec3<Length> const target = k_base + rng.direction() * (sumOf(lengths) * f);
            expectChainShape(solveChain(k_base, target, lengths, randomHint(rng, lengths)),
                             lengths);
        }
    }
}

}  // namespace
}  // namespace unbound
