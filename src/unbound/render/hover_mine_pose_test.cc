/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hover_mine_pose.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

// hoverMinePose's own \detail: a pure function of (sim time, entity id) -- both angles always land
// in [0, 2*pi), each periodic in its own period, phase-shifted by id, t_ns < 0 treated as 0,
// deterministic. The test contract explicitly forbids pinning the two period constants by value or
// any mesh contents -- nothing here asserts a literal for either.
namespace unbound::render {
namespace {

constexpr double k_two_pi = 2.0 * std::numbers::pi;

std::vector<std::int64_t> const k_sample_times_ns = {
    0, 1, 500'000'000, 1'234'567'890, 7'999'999'999, 30'000'000'000};
std::vector<std::uint64_t> const k_sample_ids = {0, 1, 2, 42, 1ull << 40};

TEST(HoverMinePoseTest, BothAnglesAlwaysLandInZeroToTwoPi) {
    for (std::int64_t const t_ns : k_sample_times_ns) {
        for (std::uint64_t const id : k_sample_ids) {
            HoverMinePose const pose = hoverMinePose(t_ns, id);
            EXPECT_GE(pose.horizontal_pitch_rad, 0.0) << "t_ns=" << t_ns << " id=" << id;
            EXPECT_LT(pose.horizontal_pitch_rad, k_two_pi) << "t_ns=" << t_ns << " id=" << id;
            EXPECT_GE(pose.vertical_yaw_rad, 0.0) << "t_ns=" << t_ns << " id=" << id;
            EXPECT_LT(pose.vertical_yaw_rad, k_two_pi) << "t_ns=" << t_ns << " id=" << id;
        }
    }
}

// \detail: "hoverMinePose(t, id) and hoverMinePose(t + period, id) return the same angle for the
// disc whose own period that is (exactly, integer arithmetic under the hood)" -- checked here for
// the horizontal disc's own period, k_hover_mine_pitch_period_ns (never asserted by value).
TEST(HoverMinePoseTest, HorizontalPitchRepeatsAfterItsOwnPeriod) {
    std::uint64_t const id = 7;
    for (std::int64_t const t_ns : k_sample_times_ns) {
        HoverMinePose const pose = hoverMinePose(t_ns, id);
        HoverMinePose const one_period_later =
            hoverMinePose(t_ns + k_hover_mine_pitch_period_ns, id);
        EXPECT_NEAR(pose.horizontal_pitch_rad, one_period_later.horizontal_pitch_rad, 1e-9)
            << "t_ns=" << t_ns;
    }
}

// Same periodicity claim, for the vertical disc's own (different) period,
// k_hover_mine_yaw_period_ns.
TEST(HoverMinePoseTest, VerticalYawRepeatsAfterItsOwnPeriod) {
    std::uint64_t const id = 7;
    for (std::int64_t const t_ns : k_sample_times_ns) {
        HoverMinePose const pose = hoverMinePose(t_ns, id);
        HoverMinePose const one_period_later = hoverMinePose(t_ns + k_hover_mine_yaw_period_ns, id);
        EXPECT_NEAR(pose.vertical_yaw_rad, one_period_later.vertical_yaw_rad, 1e-9)
            << "t_ns=" << t_ns;
    }
}

// \detail: "a per-id offset so neighbouring mines are never in lockstep" -- two distinct ids must
// disagree on at least one of the two angles at a shared sim time.
TEST(HoverMinePoseTest, DifferentIdsDisagreeOnAtLeastOneAngleAtTheSameTime) {
    std::int64_t const t_ns = 1'000'000'000;
    HoverMinePose const a = hoverMinePose(t_ns, 1);
    HoverMinePose const b = hoverMinePose(t_ns, 2);
    bool const pitch_differs = std::abs(a.horizontal_pitch_rad - b.horizontal_pitch_rad) > 1e-9;
    bool const yaw_differs = std::abs(a.vertical_yaw_rad - b.vertical_yaw_rad) > 1e-9;
    EXPECT_TRUE(pitch_differs || yaw_differs);
}

// \detail: "t_ns < 0 is treated as t_ns == 0."
TEST(HoverMinePoseTest, NegativeTimeIsTreatedAsZero) {
    std::uint64_t const id = 99;
    HoverMinePose const at_zero = hoverMinePose(0, id);
    for (std::int64_t const negative_t_ns :
         {std::int64_t{-1}, std::int64_t{-1'000}, std::int64_t{-9'999'999'999}}) {
        HoverMinePose const at_negative = hoverMinePose(negative_t_ns, id);
        EXPECT_DOUBLE_EQ(at_negative.horizontal_pitch_rad, at_zero.horizontal_pitch_rad)
            << "t_ns=" << negative_t_ns;
        EXPECT_DOUBLE_EQ(at_negative.vertical_yaw_rad, at_zero.vertical_yaw_rad)
            << "t_ns=" << negative_t_ns;
    }
}

// \detail: "Pure: the same (t_ns, id) always returns the same angles, so a joined client and the
// host draw the identical figure for the identical snapshot."
TEST(HoverMinePoseTest, SameInputsAlwaysGiveTheSameOutput) {
    HoverMinePose const first = hoverMinePose(3'141'592'653, 12345);
    HoverMinePose const second = hoverMinePose(3'141'592'653, 12345);
    EXPECT_DOUBLE_EQ(first.horizontal_pitch_rad, second.horizontal_pitch_rad);
    EXPECT_DOUBLE_EQ(first.vertical_yaw_rad, second.vertical_yaw_rad);
}

}  // namespace
}  // namespace unbound::render
