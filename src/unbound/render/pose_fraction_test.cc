/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/pose_fraction.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/render/renderer_api.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound::render {
namespace {

constexpr std::int64_t k_snapshot_ns = 1000 * k_physics_tick_ns;

FrameScene sceneAt(std::int64_t pose_ns) {
    FrameScene s;
    s.snapshot_ns = k_snapshot_ns;
    s.pose_ns = pose_ns;
    return s;
}

TEST(PoseFractionTest, PoseAtTheSnapshotIsZero) {
    EXPECT_DOUBLE_EQ(poseFraction(sceneAt(k_snapshot_ns)), 0.0);
}

TEST(PoseFractionTest, PoseOneTickAfterTheSnapshotIsOne) {
    EXPECT_DOUBLE_EQ(poseFraction(sceneAt(k_snapshot_ns + k_physics_tick_ns)), 1.0);
}

TEST(PoseFractionTest, PoseAQuarterTickAfterTheSnapshotIsAQuarter) {
    EXPECT_DOUBLE_EQ(poseFraction(sceneAt(k_snapshot_ns + k_physics_tick_ns / 4)), 0.25);
}

TEST(PoseFractionTest, PoseBeforeTheSnapshotClampsToZero) {
    EXPECT_DOUBLE_EQ(poseFraction(sceneAt(k_snapshot_ns - 1)), 0.0);
    EXPECT_DOUBLE_EQ(poseFraction(sceneAt(k_snapshot_ns - 3 * k_physics_tick_ns)), 0.0);
}

TEST(PoseFractionTest, PoseMoreThanATickAfterTheSnapshotClampsToOne) {
    EXPECT_DOUBLE_EQ(poseFraction(sceneAt(k_snapshot_ns + k_physics_tick_ns + 1)), 1.0);
    EXPECT_DOUBLE_EQ(poseFraction(sceneAt(k_snapshot_ns + 5 * k_physics_tick_ns)), 1.0);
}

TEST(PoseFractionTest, IsUnaffectedByTheWallClockArrivalAndTickLength) {
    FrameScene const base = sceneAt(k_snapshot_ns + k_physics_tick_ns / 4);
    double const expected = poseFraction(base);
    for (std::int64_t const now : {std::int64_t{0}, k_snapshot_ns, k_snapshot_ns * 7}) {
        for (std::int64_t const arrival : {std::int64_t{-1}, std::int64_t{0}, k_snapshot_ns}) {
            for (std::int64_t const tick_wall :
                 {k_physics_tick_ns, 4 * k_physics_tick_ns, k_physics_tick_ns / 3}) {
                FrameScene s = base;
                s.now_ns = now;
                s.snapshot_arrival_ns = arrival;
                s.tick_wall_ns = tick_wall;
                EXPECT_DOUBLE_EQ(poseFraction(s), expected)
                    << now << " " << arrival << " " << tick_wall;
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render
