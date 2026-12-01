/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/thruster_slew.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound {
namespace {

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    return std::atan2(magnitude(cross(a, b)), dot(a, b));
}

bool same(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

Vec3<double> const k_x{1.0, 0.0, 0.0};
Vec3<double> const k_y{0.0, 1.0, 0.0};
Vec3<double> const k_z{0.0, 0.0, 1.0};

/// \brief A unit vector `angle` from `k_x` in the x-y plane.
Vec3<double> inXy(double angle) { return {std::cos(angle), std::sin(angle), 0.0}; }

// --- slewedAxis ---

TEST(SlewedAxisTest, EqualVectorsReturnTo) {
    Vec3<double> const v = normalized(Vec3<double>{0.3, -0.4, 0.8});
    EXPECT_TRUE(same(slewedAxis(v, v, 0.1), v));
    EXPECT_TRUE(same(slewedAxis(v, v, 0.0), v));
}

TEST(SlewedAxisTest, AngleBelowReachReturnsToExactly) {
    Vec3<double> const to = inXy(0.5);
    EXPECT_TRUE(same(slewedAxis(k_x, to, 0.8), to));
}

TEST(SlewedAxisTest, AngleEqualToReachReturnsToExactly) {
    // atan2(1, 0) is pi/2 in double, so the angle equals the reach exactly.
    EXPECT_TRUE(same(slewedAxis(k_x, k_y, std::numbers::pi / 2.0), k_y));
}

TEST(SlewedAxisTest, AngleAboveReachTurnsByReachInThePlaneTowardTo) {
    Vec3<double> const from = normalized(Vec3<double>{0.2, 0.9, -0.1});
    Vec3<double> const to = normalized(Vec3<double>{-0.7, 0.1, 0.6});
    double const g = angleBetween(from, to);
    double const reach = 0.3;
    ASSERT_GT(g, reach);
    Vec3<double> const r = slewedAxis(from, to, reach);
    EXPECT_NEAR(magnitude(r), 1.0, 1e-12);
    EXPECT_NEAR(angleBetween(from, r), reach, 1e-9);
    EXPECT_NEAR(angleBetween(r, to), g - reach, 1e-9);
    EXPECT_NEAR(dot(r, normalized(cross(from, to))), 0.0, 1e-12);
    EXPECT_LT(angleBetween(r, to), g);
}

TEST(SlewedAxisTest, OneMicroradianInsideReachArrivesAndOutsideDoesNot) {
    double const g = 0.6;
    Vec3<double> const to = inXy(g);
    EXPECT_TRUE(same(slewedAxis(k_x, to, g + 1e-6), to));
    Vec3<double> const r = slewedAxis(k_x, to, g - 1e-6);
    EXPECT_FALSE(same(r, to));
    EXPECT_NEAR(angleBetween(k_x, r), g - 1e-6, 1e-9);
    EXPECT_NEAR(angleBetween(r, to), 1e-6, 1e-9);
}

TEST(SlewedAxisTest, OppositeVectorsTurnByReachDeterministicallyAlongEachAxis) {
    double const reach = 0.4;
    for (Vec3<double> const axis : {k_x, k_y, k_z}) {
        for (double const sign : {1.0, -1.0}) {
            Vec3<double> const from = axis * sign;
            Vec3<double> const to = axis * -sign;
            SCOPED_TRACE(::testing::Message() << from.x << "," << from.y << "," << from.z);
            Vec3<double> const r = slewedAxis(from, to, reach);
            EXPECT_NEAR(magnitude(r), 1.0, 1e-12);
            EXPECT_NEAR(angleBetween(from, r), reach, 1e-9);
            EXPECT_NEAR(angleBetween(r, to), std::numbers::pi - reach, 1e-9);
            EXPECT_TRUE(same(slewedAxis(from, to, reach), r));
            // The plane holds `from` and the tie-broken coordinate axis `e`, so the result is
            // perpendicular to cross(from, e).
            Vec3<double> const e = same(axis, k_x) ? k_y : k_x;
            EXPECT_NEAR(dot(r, cross(from, e)), 0.0, 1e-12);
        }
    }
}

TEST(SlewedAxisTest, OppositeOffAxisVectorsTurnByReach) {
    Vec3<double> const from = normalized(Vec3<double>{0.6, -0.3, 0.74});
    Vec3<double> const to = from * -1.0;
    Vec3<double> const r = slewedAxis(from, to, 1.0);
    EXPECT_NEAR(magnitude(r), 1.0, 1e-12);
    EXPECT_NEAR(angleBetween(from, r), 1.0, 1e-9);
    EXPECT_TRUE(same(slewedAxis(from, to, 1.0), r));
}

TEST(SlewedAxisTest, ZeroReachReturnsFromUnlessEqual) {
    Vec3<double> const to = inXy(1.2);
    Vec3<double> const r = slewedAxis(k_x, to, 0.0);
    EXPECT_NEAR(magnitude(r - k_x), 0.0, 1e-12);
    Vec3<double> const opposite = slewedAxis(k_z, k_z * -1.0, 0.0);
    EXPECT_NEAR(magnitude(opposite - k_z), 0.0, 1e-12);
}

TEST(SlewedAxisTest, RepeatedStepsArriveInCeilAngleOverReachStepsAndStay) {
    for (double const g : {1.0, 2.5, std::numbers::pi}) {
        double const reach = 0.3;
        Vec3<double> const to = g == std::numbers::pi ? k_x * -1.0 : inXy(g);
        Vec3<double> axis = k_x;
        int steps = 0;
        while (!same(axis, to) && steps < 100) {
            axis = slewedAxis(axis, to, reach);
            ++steps;
        }
        EXPECT_EQ(steps, static_cast<int>(std::ceil(g / reach))) << g;
        EXPECT_TRUE(same(slewedAxis(axis, to, reach), to)) << g;
    }
}

// --- resolveThrusterAims ---

constexpr std::int64_t k_ms = 1'000'000;

/// \brief The elapsed ns over which the slew turns by `angle`.
std::int64_t nsFor(double angle) {
    return static_cast<std::int64_t>(std::llround(angle / k_thruster_slew_rate_rad_s * 1e9));
}

std::vector<Vec3<double>> const k_down_pair = {{0.0, 0.0, -1.0}, {0.0, 0.0, -1.0}};
std::vector<Vec3<double>> const k_side_pair = {{1.0, 0.0, 0.0}, {-1.0, 0.0, 0.0}};

TEST(ResolveThrusterAimsTest, FirstCallPutsEveryPodOnItsTarget) {
    ThrusterAimHold hold;
    auto const aims = resolveThrusterAims(hold, 7, k_side_pair, 123 * k_ms);
    for (std::size_t i = 0; i < k_side_pair.size(); ++i) {
        EXPECT_TRUE(same(aims[i].axis_in_bone, k_side_pair[i])) << i;
        EXPECT_TRUE(aims[i].on_target) << i;
    }
    ASSERT_TRUE(hold.contains(7));
    EXPECT_EQ(hold.at(7).count, k_side_pair.size());
    EXPECT_EQ(hold.at(7).last_ns, 123 * k_ms);
    EXPECT_TRUE(hold.at(7).seen);
}

TEST(ResolveThrusterAimsTest, EntriesAtOrPastTheCountAreValueInitialised) {
    ThrusterAimHold hold;
    auto const aims = resolveThrusterAims(hold, 1, k_side_pair, 0);
    for (std::size_t i = k_side_pair.size(); i < k_max_thrusters; ++i) {
        EXPECT_TRUE(same(aims[i].axis_in_bone, Vec3<double>{})) << i;
        EXPECT_FALSE(aims[i].on_target) << i;
    }
}

TEST(ResolveThrusterAimsTest, ChangedTargetTurnsByRateTimesElapsed) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    double const turn = std::numbers::pi / 8.0;  // well short of the 90 degrees to go
    std::int64_t const elapsed = nsFor(turn);
    auto const aims = resolveThrusterAims(hold, 1, k_side_pair, elapsed);
    double const expected = k_thruster_slew_rate_rad_s * static_cast<double>(elapsed) * 1e-9;
    for (std::size_t i = 0; i < k_side_pair.size(); ++i) {
        EXPECT_NEAR(angleBetween(k_down_pair[i], aims[i].axis_in_bone), expected, 1e-9) << i;
        EXPECT_NEAR(angleBetween(aims[i].axis_in_bone, k_side_pair[i]),
                    std::numbers::pi / 2.0 - expected, 1e-9)
            << i;
        EXPECT_FALSE(aims[i].on_target) << i;
    }
}

TEST(ResolveThrusterAimsTest, ChangedTargetWithinReachIsReachedAndOnTarget) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    auto const aims =
        resolveThrusterAims(hold, 1, k_side_pair, nsFor(std::numbers::pi / 2.0 + 0.1));
    for (std::size_t i = 0; i < k_side_pair.size(); ++i) {
        EXPECT_TRUE(same(aims[i].axis_in_bone, k_side_pair[i])) << i;
        EXPECT_TRUE(aims[i].on_target) << i;
    }
}

TEST(ResolveThrusterAimsTest, OnTargetExactlyWhenTheTargetIsReached) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    std::int64_t const step = nsFor(std::numbers::pi / 7.0);
    std::int64_t now = 0;
    bool reached = false;
    for (int frame = 0; frame < 20; ++frame) {
        now += step;
        auto const aims = resolveThrusterAims(hold, 1, k_side_pair, now);
        for (std::size_t i = 0; i < k_side_pair.size(); ++i) {
            EXPECT_EQ(aims[i].on_target, same(aims[i].axis_in_bone, k_side_pair[i])) << frame;
        }
        reached = reached || aims[0].on_target;
        if (reached) EXPECT_TRUE(aims[0].on_target) << frame;
    }
    EXPECT_TRUE(reached);
}

TEST(ResolveThrusterAimsTest, SamePoseTimeSameTargetsChangesNothing) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    std::int64_t const t = nsFor(0.2);
    auto const first = resolveThrusterAims(hold, 1, k_side_pair, t);
    ThrusterAimHoldEntry const before = hold.at(1);
    auto const second = resolveThrusterAims(hold, 1, k_side_pair, t);
    ThrusterAimHoldEntry const& after = hold.at(1);
    for (std::size_t i = 0; i < k_max_thrusters; ++i) {
        EXPECT_TRUE(same(first[i].axis_in_bone, second[i].axis_in_bone)) << i;
        EXPECT_EQ(first[i].on_target, second[i].on_target) << i;
        EXPECT_TRUE(same(before.axis_in_bone[i], after.axis_in_bone[i])) << i;
    }
    EXPECT_EQ(before.count, after.count);
    EXPECT_EQ(before.last_ns, after.last_ns);
}

TEST(ResolveThrusterAimsTest, SamePoseTimeNewTargetsTurnsNoPodAndReportsAgainstThem) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    std::int64_t const t = nsFor(0.2);
    auto const first = resolveThrusterAims(hold, 1, k_side_pair, t);
    std::vector<Vec3<double>> const fresh = {first[0].axis_in_bone, {0.0, 1.0, 0.0}};
    auto const second = resolveThrusterAims(hold, 1, fresh, t);
    for (std::size_t i = 0; i < fresh.size(); ++i) {
        EXPECT_TRUE(same(first[i].axis_in_bone, second[i].axis_in_bone)) << i;
    }
    EXPECT_TRUE(second[0].on_target);
    EXPECT_FALSE(second[1].on_target);
}

TEST(ResolveThrusterAimsTest, EarlierPoseTimeSnapsToTheTargets) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 500 * k_ms);
    auto const aims = resolveThrusterAims(hold, 1, k_side_pair, 400 * k_ms);
    for (std::size_t i = 0; i < k_side_pair.size(); ++i) {
        EXPECT_TRUE(same(aims[i].axis_in_bone, k_side_pair[i])) << i;
        EXPECT_TRUE(aims[i].on_target) << i;
    }
    EXPECT_EQ(hold.at(1).last_ns, 400 * k_ms);
}

TEST(ResolveThrusterAimsTest, GapAtAndPastTheSnapLimitLandsOnTheTargets) {
    // At the limit the turn's reach exceeds any angle, and past it the pods snap: both arrive.
    for (std::int64_t const gap : {k_thruster_slew_snap_ns, k_thruster_slew_snap_ns + 1}) {
        ThrusterAimHold hold;
        (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
        auto const aims = resolveThrusterAims(hold, 1, k_side_pair, gap);
        for (std::size_t i = 0; i < k_side_pair.size(); ++i) {
            EXPECT_TRUE(same(aims[i].axis_in_bone, k_side_pair[i])) << gap << " " << i;
            EXPECT_TRUE(aims[i].on_target) << gap << " " << i;
        }
        EXPECT_EQ(hold.at(1).last_ns, gap);
    }
}

TEST(ResolveThrusterAimsTest, ADifferentTargetCountSnaps) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    std::vector<Vec3<double>> const three = {{1.0, 0.0, 0.0}, {-1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
    auto const aims = resolveThrusterAims(hold, 1, three, nsFor(0.1));
    for (std::size_t i = 0; i < three.size(); ++i) {
        EXPECT_TRUE(same(aims[i].axis_in_bone, three[i])) << i;
        EXPECT_TRUE(aims[i].on_target) << i;
    }
    EXPECT_EQ(hold.at(1).count, three.size());
}

TEST(ResolveThrusterAimsTest, AdvancingOneAgentLeavesTheOtherUntouched) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    (void)resolveThrusterAims(hold, 2, k_down_pair, 0);
    ThrusterAimHoldEntry const before = hold.at(2);
    (void)resolveThrusterAims(hold, 1, k_side_pair, nsFor(0.2));
    ThrusterAimHoldEntry const& after = hold.at(2);
    for (std::size_t i = 0; i < k_max_thrusters; ++i) {
        EXPECT_TRUE(same(before.axis_in_bone[i], after.axis_in_bone[i])) << i;
    }
    EXPECT_EQ(before.count, after.count);
    EXPECT_EQ(before.last_ns, after.last_ns);
    // Agent 2 still turns from its own memory.
    auto const aims = resolveThrusterAims(hold, 2, k_side_pair, nsFor(0.2));
    EXPECT_FALSE(aims[0].on_target);
}

// --- pruneThrusterAimHold ---

TEST(PruneThrusterAimHoldTest, AResolvedEntryStaysAndKeepsTurning) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    pruneThrusterAimHold(hold);
    ASSERT_TRUE(hold.contains(1));
    EXPECT_FALSE(hold.at(1).seen);
    auto const aims = resolveThrusterAims(hold, 1, k_side_pair, nsFor(0.2));
    EXPECT_FALSE(aims[0].on_target);
    EXPECT_FALSE(aims[1].on_target);
}

TEST(PruneThrusterAimHoldTest, AnEntryNotResolvedSinceTheLastPruneIsDroppedAndThenSnaps) {
    ThrusterAimHold hold;
    (void)resolveThrusterAims(hold, 1, k_down_pair, 0);
    (void)resolveThrusterAims(hold, 2, k_down_pair, 0);
    pruneThrusterAimHold(hold);
    (void)resolveThrusterAims(hold, 1, k_down_pair, 10 * k_ms);
    pruneThrusterAimHold(hold);
    EXPECT_TRUE(hold.contains(1));
    EXPECT_FALSE(hold.contains(2));
    auto const aims = resolveThrusterAims(hold, 2, k_side_pair, 20 * k_ms);
    EXPECT_TRUE(aims[0].on_target);
    EXPECT_TRUE(aims[1].on_target);
}

}  // namespace
}  // namespace unbound
