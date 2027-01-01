/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/knowledge.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/common/units.hpp"

namespace unbound {
namespace {

// The width of one sparse ring of `sphere`, per the detectionQuarters rule.
MilliMeterF64 ringOf(DetectionSphere sphere) {
    return (sphere.sparse_range - sphere.full_range) / k_detection_sparse_rings;
}

// A sphere whose ring edges are exact in floating point.
constexpr DetectionSphere k_sphere{1000.0 * mm, 4000.0 * mm};

TEST(DetectionQuartersTest, InsideTheFullRangeGivesFullInformation) {
    EXPECT_EQ(detectionQuarters(k_sphere, 0.0 * mm), k_info_quarters);
    EXPECT_EQ(detectionQuarters(k_sphere, k_sphere.full_range / 2.0), k_info_quarters);
    EXPECT_EQ(detectionQuarters(k_sphere, k_sphere.full_range), k_info_quarters);
}

TEST(DetectionQuartersTest, JustAboveTheFullRangeGivesOneQuarterLess) {
    EXPECT_EQ(detectionQuarters(k_sphere, k_sphere.full_range + 1.0 * mm), k_info_quarters - 1);
}

TEST(DetectionQuartersTest, EachRingsOuterEdgeBelongsToThatRing) {
    MilliMeterF64 const ring = ringOf(k_sphere);
    for (int r = 1; r <= k_detection_sparse_rings; ++r) {
        MilliMeterF64 const edge = k_sphere.full_range + ring * static_cast<double>(r);
        EXPECT_EQ(detectionQuarters(k_sphere, edge), k_info_quarters - r) << "ring " << r;
        if (r < k_detection_sparse_rings) {
            EXPECT_EQ(detectionQuarters(k_sphere, edge + 1.0 * mm), k_info_quarters - r - 1)
                << "just past ring " << r;
        }
    }
}

TEST(DetectionQuartersTest, ExactlyTheSparseRangeGivesOneAndBeyondItNone) {
    EXPECT_EQ(detectionQuarters(k_sphere, k_sphere.sparse_range), 1);
    EXPECT_EQ(detectionQuarters(k_sphere, k_sphere.sparse_range + 1.0 * mm), 0);
    EXPECT_EQ(detectionQuarters(k_sphere, k_sphere.sparse_range * 10.0), 0);
}

TEST(DetectionQuartersTest, InsideTheSparseRangeNeverGivesNone) {
    for (DetectionSphere const sphere :
         {DetectionSphere{0.1 * mm, 1.0 * mm}, DetectionSphere{7.0 * mm, 1000.3 * mm},
          k_flag_stand_detection, k_agent_detection}) {
        for (double const below : {0.0, 1e-9, 1e-6, 1e-3}) {
            MilliMeterF64 const d = sphere.sparse_range - below * mm;
            if (d <= sphere.full_range) continue;
            EXPECT_GE(detectionQuarters(sphere, d), 1) << d.numerical_value_in(mm);
        }
    }
}

TEST(DetectionQuartersTest, BothShippedSpheresGiveEveryCountAtTheirRingMidpoints) {
    for (DetectionSphere const sphere : {k_flag_stand_detection, k_agent_detection}) {
        ASSERT_LT(sphere.full_range, sphere.sparse_range);
        MilliMeterF64 const ring = ringOf(sphere);
        EXPECT_EQ(detectionQuarters(sphere, sphere.full_range / 2.0), 4);
        EXPECT_EQ(detectionQuarters(sphere, sphere.full_range + ring * 0.5), 3);
        EXPECT_EQ(detectionQuarters(sphere, sphere.full_range + ring * 1.5), 2);
        EXPECT_EQ(detectionQuarters(sphere, sphere.full_range + ring * 2.5), 1);
        EXPECT_EQ(detectionQuarters(sphere, sphere.sparse_range + ring * 0.5), 0);
    }
}

TEST(ZoneStandDetectionTest, EachRangeIsHalfTheTeamStandsRange) {
    EXPECT_EQ(k_zone_stand_detection.full_range * 2.0, k_flag_stand_detection.full_range);
    EXPECT_EQ(k_zone_stand_detection.sparse_range * 2.0, k_flag_stand_detection.sparse_range);
}

TEST(QuartersOfGatheredTest, NothingOrNegativeGivesZero) {
    EXPECT_EQ(quartersOfGathered(0 * ns), 0);
    EXPECT_EQ(quartersOfGathered(std::int64_t{-1} * ns), 0);
    EXPECT_EQ(quartersOfGathered(-k_info_gathered_max), 0);
}

TEST(QuartersOfGatheredTest, RoundsDownToWholeQuarters) {
    EXPECT_EQ(quartersOfGathered(k_info_quarter_duration - std::int64_t{1} * ns), 0);
    EXPECT_EQ(quartersOfGathered(k_info_quarter_duration), 1);
    EXPECT_EQ(quartersOfGathered(k_info_quarter_duration * 2 + std::int64_t{1} * ns), 2);
}

TEST(QuartersOfGatheredTest, ClampsAtFullInformation) {
    EXPECT_EQ(quartersOfGathered(k_info_gathered_max), k_info_quarters);
    EXPECT_EQ(quartersOfGathered(k_info_gathered_max + k_info_quarter_duration * 3),
              k_info_quarters);
}

}  // namespace
}  // namespace unbound
