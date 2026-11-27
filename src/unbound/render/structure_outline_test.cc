#include "src/unbound/render/structure_outline.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

#include "gtest/gtest.h"
#include "src/unbound/render/detail_level.hpp"

// The screen-space edge rule of the structure outline (structure_outline.hpp), on hand-built
// samples: a camera above a horizontal surface 10 m below it.
namespace unbound::render3d {
namespace {

constexpr float k_depth_mm = -10000.0f;

OutlineSample flat(float x, float y, float z) {
    return OutlineSample{true, {x, y, z}, {0.0f, 0.0f, 1.0f}};
}

// The flat sample at the same offset with its normal tipped `deg` about +y.
OutlineSample tipped(OutlineSample s, double deg) {
    double const a = deg * std::numbers::pi / 180.0;
    s.normal = {static_cast<float>(std::sin(a)), 0.0f, static_cast<float>(std::cos(a))};
    return s;
}

float tolerance(int radius_px, float footprint_mm) {
    return std::max(k_outline_min_step_mm, k_outline_step_px * radius_px * footprint_mm);
}

// --- outlineRadiusPx ---

TEST(OutlineRadiusPxTest, DocumentedBoundaries) {
    EXPECT_EQ(outlineRadiusPx(0), 1);
    EXPECT_EQ(outlineRadiusPx(719), 1);
    EXPECT_EQ(outlineRadiusPx(720), 1);
    EXPECT_EQ(outlineRadiusPx(1079), 1);
    EXPECT_EQ(outlineRadiusPx(1080), 2);
    EXPECT_EQ(outlineRadiusPx(1799), 2);
    EXPECT_EQ(outlineRadiusPx(1800), 3);
}

TEST(OutlineRadiusPxTest, NeverBelowOneAndNeverFallsAsTheHeightGrows) {
    int previous = outlineRadiusPx(0);
    for (std::uint32_t h = 0; h <= 8000; ++h) {
        int const r = outlineRadiusPx(h);
        EXPECT_GE(r, 1) << h;
        EXPECT_GE(r, previous) << h;
        previous = r;
    }
}

// --- outlineFootprintMm ---

TEST(OutlineFootprintMmTest, OrthographicIsTheReciprocalScaleAtAnyDistance) {
    DetailScale const scale{0.0, 0.5};
    for (float d : {0.0f, 1.0f, 1.0e6f}) {
        EXPECT_FLOAT_EQ(outlineFootprintMm(scale, d), 1.0f / 0.5f) << d;
    }
}

TEST(OutlineFootprintMmTest, PerspectiveIsProportionalToTheDistanceAboveOneMm) {
    DetailScale const scale{1000.0, 0.0};
    float const at_1000 = outlineFootprintMm(scale, 1000.0f);
    EXPECT_GT(at_1000, 0.0f);
    EXPECT_FLOAT_EQ(outlineFootprintMm(scale, 2000.0f), 2.0f * at_1000);
    EXPECT_FLOAT_EQ(outlineFootprintMm(scale, 50000.0f), 50.0f * at_1000);
    EXPECT_FLOAT_EQ(outlineFootprintMm(scale, 1000.0f), 1000.0f / 1000.0f);
}

TEST(OutlineFootprintMmTest, PerspectiveFloorsTheDistanceAtOneMm) {
    DetailScale const scale{1000.0, 0.0};
    float const at_1 = outlineFootprintMm(scale, 1.0f);
    EXPECT_GT(at_1, 0.0f);
    EXPECT_FLOAT_EQ(outlineFootprintMm(scale, 0.0f), at_1);
    EXPECT_FLOAT_EQ(outlineFootprintMm(scale, 0.5f), at_1);
}

TEST(OutlineFootprintMmTest, UnsetScaleIsZero) {
    EXPECT_EQ(outlineFootprintMm(DetailScale{}, 0.0f), 0.0f);
    EXPECT_EQ(outlineFootprintMm(DetailScale{}, 5000.0f), 0.0f);
}

TEST(OutlineFootprintMmTest, BothFieldsSetTakesTheOrthographicRule) {
    DetailScale const scale{1000.0, 0.25};
    EXPECT_FLOAT_EQ(outlineFootprintMm(scale, 1.0f), 1.0f / 0.25f);
    EXPECT_FLOAT_EQ(outlineFootprintMm(scale, 80000.0f), 1.0f / 0.25f);
}

// --- outlineSurfacesJoin ---

TEST(OutlineSurfacesJoinTest, IdenticalSamplesJoin) {
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    EXPECT_TRUE(outlineSurfacesJoin(p, p, 10.0f, 1));
    EXPECT_TRUE(outlineSurfacesJoin(p, p, 0.0f, 3));
}

TEST(OutlineSurfacesJoinTest, AShiftAlongThePlaneJoinsWhateverItsSize) {
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    for (float shift : {1.0f, 100.0f, 5000.0f, 40000.0f}) {
        EXPECT_TRUE(outlineSurfacesJoin(p, flat(shift, 0.0f, k_depth_mm), 0.0f, 1)) << shift;
        EXPECT_TRUE(outlineSurfacesJoin(p, flat(0.0f, -shift, k_depth_mm), 0.0f, 1)) << shift;
    }
}

TEST(OutlineSurfacesJoinTest, A14DegreeTurnJoinsAnd16DegreesDoesNot) {
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    EXPECT_TRUE(outlineSurfacesJoin(p, tipped(p, 14.0), 0.0f, 1));
    EXPECT_FALSE(outlineSurfacesJoin(p, tipped(p, 16.0), 0.0f, 1));
}

TEST(OutlineSurfacesJoinTest, StepToleranceWhereTheFootprintTermDominates) {
    int const r = 2;
    float const footprint = 10.0f;
    float const tol = tolerance(r, footprint);
    ASSERT_GT(k_outline_step_px * r * footprint, k_outline_min_step_mm);
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    EXPECT_TRUE(outlineSurfacesJoin(p, flat(0.0f, 0.0f, k_depth_mm + 0.99f * tol), footprint, r));
    EXPECT_FALSE(outlineSurfacesJoin(p, flat(0.0f, 0.0f, k_depth_mm + 1.01f * tol), footprint, r));
}

TEST(OutlineSurfacesJoinTest, StepToleranceWhereTheMinimumStepDominates) {
    float const tol = tolerance(1, 0.0f);
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    EXPECT_TRUE(outlineSurfacesJoin(p, flat(0.0f, 0.0f, k_depth_mm - 0.99f * tol), 0.0f, 1));
    EXPECT_FALSE(outlineSurfacesJoin(p, flat(0.0f, 0.0f, k_depth_mm - 1.01f * tol), 0.0f, 1));
}

TEST(OutlineSurfacesJoinTest, SwappingTheSamplesGivesTheSameResult) {
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    OutlineSample const cases[] = {
        p,
        flat(300.0f, 0.0f, k_depth_mm),
        tipped(p, 14.0),
        tipped(p, 16.0),
        flat(0.0f, 0.0f, k_depth_mm + 1.5f),
        flat(0.0f, 0.0f, k_depth_mm - 30.0f),
        tipped(flat(200.0f, 50.0f, k_depth_mm - 4.0f), 10.0),
    };
    for (float footprint : {0.0f, 1.0f, 10.0f}) {
        for (int r : {1, 2, 3}) {
            for (OutlineSample const& q : cases) {
                EXPECT_EQ(outlineSurfacesJoin(p, q, footprint, r),
                          outlineSurfacesJoin(q, p, footprint, r));
            }
        }
    }
}

// --- outlineEdgeAt ---

std::array<OutlineSample, 4> allOf(OutlineSample const& s) { return {s, s, s, s}; }

bool edgeAt(OutlineSample const& p, std::array<OutlineSample, 4> const& n) {
    return outlineEdgeAt(p, std::span<OutlineSample const, 4>(n), 0.0f, 1);
}

TEST(OutlineEdgeAtTest, AnUncoveredSampleNeverDraws) {
    OutlineSample const p{};
    OutlineSample const covered = flat(0.0f, 0.0f, k_depth_mm);
    EXPECT_FALSE(edgeAt(p, allOf(p)));
    EXPECT_FALSE(edgeAt(p, allOf(covered)));
    EXPECT_FALSE(edgeAt(p, {covered, OutlineSample{}, tipped(covered, 60.0), covered}));
}

TEST(OutlineEdgeAtTest, FourNeighboursEqualToTheSampleDoNotDraw) {
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    EXPECT_FALSE(edgeAt(p, allOf(p)));
}

TEST(OutlineEdgeAtTest, OneUncoveredNeighbourDrawsInEachPosition) {
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    for (int i = 0; i < 4; ++i) {
        std::array<OutlineSample, 4> n = allOf(p);
        n[i] = OutlineSample{};
        EXPECT_TRUE(edgeAt(p, n)) << i;
    }
}

TEST(OutlineEdgeAtTest, ACreaseDrawsOnTheNearerSideOnly) {
    OutlineSample const near = flat(0.0f, 0.0f, k_depth_mm);
    OutlineSample const far_crease = tipped(flat(0.0f, 0.0f, k_depth_mm - 0.5f), 16.0);
    ASSERT_FALSE(outlineSurfacesJoin(near, far_crease, 0.0f, 1));
    std::array<OutlineSample, 4> n = allOf(near);
    n[2] = far_crease;
    EXPECT_TRUE(edgeAt(near, n));

    OutlineSample const far = flat(0.0f, 0.0f, k_depth_mm - 0.5f);
    OutlineSample const near_crease = tipped(near, 16.0);
    ASSERT_FALSE(outlineSurfacesJoin(far, near_crease, 0.0f, 1));
    std::array<OutlineSample, 4> m = allOf(far);
    m[2] = near_crease;
    EXPECT_FALSE(edgeAt(far, m));
}

TEST(OutlineEdgeAtTest, AStepDrawsOnTheNearerSideOnly) {
    OutlineSample const near = flat(0.0f, 0.0f, k_depth_mm);
    OutlineSample const behind = flat(0.0f, 0.0f, k_depth_mm - 500.0f);
    std::array<OutlineSample, 4> n = allOf(near);
    n[0] = behind;
    EXPECT_TRUE(edgeAt(near, n));
    std::array<OutlineSample, 4> m = allOf(behind);
    m[0] = near;
    EXPECT_FALSE(edgeAt(behind, m));
}

TEST(OutlineEdgeAtTest, AJoiningNeighbourDoesNotDraw) {
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    std::array<OutlineSample, 4> n = allOf(p);
    n[1] = flat(800.0f, 0.0f, k_depth_mm);  // farther, same plane
    n[3] = tipped(p, 14.0);
    EXPECT_FALSE(edgeAt(p, n));
}

TEST(OutlineEdgeAtTest, AnEqualDistanceNonJoiningNeighbourDraws) {
    OutlineSample const p = flat(0.0f, 0.0f, k_depth_mm);
    std::array<OutlineSample, 4> n = allOf(p);
    n[3] = tipped(p, 16.0);
    EXPECT_TRUE(edgeAt(p, n));
}

}  // namespace
}  // namespace unbound::render3d
