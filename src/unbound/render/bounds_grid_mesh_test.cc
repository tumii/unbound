/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/bounds_grid_mesh.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

#include "gtest/gtest.h"
#include "src/unbound/render/bounds_grid_tuning.hpp"
#include "src/unbound/world/play_bounds.hpp"

namespace unbound::render3d {
namespace {

constexpr double k_min_x = -1000.0;
constexpr double k_max_x = 2000.0;
constexpr double k_min_y = -500.0;
constexpr double k_max_y = 1500.0;
constexpr double k_z_min = 100.0;
constexpr double k_z_max = 900.0;

PlayBoundsMm testBounds() { return PlayBoundsMm{k_min_x, k_max_x, k_min_y, k_max_y}; }

TEST(BuildBoundsGridMeshTest, HasSixteenVerticesAndTwentyFourIndices) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testBounds(), k_z_min, k_z_max);
    EXPECT_EQ(mesh.vertices.size(), 16u);
    EXPECT_EQ(mesh.indices.size(), 24u);
}

TEST(BuildBoundsGridMeshTest, EveryVertexLiesOnTheRectangleAndWithinTheZRange) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testBounds(), k_z_min, k_z_max);
    for (TerrainVertex const& v : mesh.vertices) {
        bool const on_x_face = v.position[0] == static_cast<float>(k_min_x) ||
                               v.position[0] == static_cast<float>(k_max_x);
        bool const on_y_face = v.position[1] == static_cast<float>(k_min_y) ||
                               v.position[1] == static_cast<float>(k_max_y);
        EXPECT_TRUE(on_x_face || on_y_face);
        EXPECT_GE(v.position[2], static_cast<float>(k_z_min));
        EXPECT_LE(v.position[2], static_cast<float>(k_z_max));
    }
}

TEST(BuildBoundsGridMeshTest, FaceNormalsAreTheDocumentedInwardAxes) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testBounds(), k_z_min, k_z_max);
    ASSERT_EQ(mesh.vertices.size(), 16u);
    std::array<float, 3> const expected[4] = {
        {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};
    for (int face = 0; face < 4; ++face) {
        for (int i = 0; i < 4; ++i) {
            TerrainVertex const& v = mesh.vertices[static_cast<std::size_t>(face * 4 + i)];
            EXPECT_FLOAT_EQ(v.normal[0], expected[face][0]) << "face " << face;
            EXPECT_FLOAT_EQ(v.normal[1], expected[face][1]) << "face " << face;
            EXPECT_FLOAT_EQ(v.normal[2], expected[face][2]) << "face " << face;
        }
    }
}

TEST(BuildBoundsGridMeshTest, EveryTriangleWindsCcwSeenFromItsInwardNormal) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testBounds(), k_z_min, k_z_max);
    ASSERT_EQ(mesh.indices.size() % 3, 0u);
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        TerrainVertex const& a = mesh.vertices[mesh.indices[i]];
        TerrainVertex const& b = mesh.vertices[mesh.indices[i + 1]];
        TerrainVertex const& c = mesh.vertices[mesh.indices[i + 2]];
        float const e1[3] = {b.position[0] - a.position[0], b.position[1] - a.position[1],
                             b.position[2] - a.position[2]};
        float const e2[3] = {c.position[0] - a.position[0], c.position[1] - a.position[1],
                             c.position[2] - a.position[2]};
        float const cross[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                                e1[0] * e2[1] - e1[1] * e2[0]};
        float const dot = cross[0] * a.normal[0] + cross[1] * a.normal[1] + cross[2] * a.normal[2];
        EXPECT_GT(dot, 0.0f) << "triangle at index " << i;
    }
}

TEST(BuildBoundsGridMeshTest, EveryIndexIsBelowSixteen) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testBounds(), k_z_min, k_z_max);
    for (std::uint32_t index : mesh.indices) EXPECT_LT(index, 16u);
}

TEST(BuildBoundsGridMeshTest, RejectsDegenerateXAxis) {
    EXPECT_THROW(buildBoundsGridMesh(PlayBoundsMm{0.0, 0.0, k_min_y, k_max_y}, k_z_min, k_z_max),
                 std::invalid_argument);
}

TEST(BuildBoundsGridMeshTest, RejectsDegenerateYAxis) {
    EXPECT_THROW(
        buildBoundsGridMesh(PlayBoundsMm{k_min_x, k_max_x, 500.0, 500.0}, k_z_min, k_z_max),
        std::invalid_argument);
}

TEST(BuildBoundsGridMeshTest, RejectsDegenerateZRange) {
    EXPECT_THROW(buildBoundsGridMesh(testBounds(), 500.0, 500.0), std::invalid_argument);
    EXPECT_THROW(buildBoundsGridMesh(testBounds(), 900.0, 100.0), std::invalid_argument);
}

TEST(InsetBoundsTest, ShrinksEverySideByTheInset) {
    PlayBoundsMm const result = insetBounds(PlayBoundsMm{0.0, 100.0, 0.0, 50.0}, 10.0);
    EXPECT_EQ(result, (PlayBoundsMm{10.0, 90.0, 10.0, 40.0}));
}

TEST(InsetBoundsTest, ZeroInsetLeavesTheRectangleUnchanged) {
    PlayBoundsMm const bounds{0.0, 100.0, 0.0, 50.0};
    EXPECT_EQ(insetBounds(bounds, 0.0), bounds);
}

TEST(InsetBoundsTest, InsetAtHalfTheSmallerSideThrows) {
    EXPECT_THROW(insetBounds(PlayBoundsMm{0.0, 100.0, 0.0, 50.0}, 25.0), std::invalid_argument);
}

TEST(InsetBoundsTest, NegativeInsetThrows) {
    EXPECT_THROW(insetBounds(PlayBoundsMm{0.0, 100.0, 0.0, 50.0}, -1.0), std::invalid_argument);
}

TEST(BuildBoundsRingMeshTest, HasSixteenVerticesAndTwentyFourIndices) {
    BoundsGridMesh const mesh = buildBoundsRingMesh(testBounds(), 500.0, 100.0);
    EXPECT_EQ(mesh.vertices.size(), 16u);
    EXPECT_EQ(mesh.indices.size(), 24u);
}

TEST(BuildBoundsRingMeshTest, EveryVertexLiesInThePlaneAndWithinTheOuterRectangle) {
    BoundsGridMesh const mesh = buildBoundsRingMesh(testBounds(), 500.0, 100.0);
    for (TerrainVertex const& v : mesh.vertices) {
        EXPECT_FLOAT_EQ(v.position[2], 500.0f);
        EXPECT_GE(v.position[0], static_cast<float>(k_min_x));
        EXPECT_LE(v.position[0], static_cast<float>(k_max_x));
        EXPECT_GE(v.position[1], static_cast<float>(k_min_y));
        EXPECT_LE(v.position[1], static_cast<float>(k_max_y));
    }
}

TEST(BuildBoundsRingMeshTest, EveryNormalPointsUp) {
    BoundsGridMesh const mesh = buildBoundsRingMesh(testBounds(), 500.0, 100.0);
    for (TerrainVertex const& v : mesh.vertices) {
        EXPECT_FLOAT_EQ(v.normal[0], 0.0f);
        EXPECT_FLOAT_EQ(v.normal[1], 0.0f);
        EXPECT_FLOAT_EQ(v.normal[2], 1.0f);
    }
}

TEST(BuildBoundsRingMeshTest, OuterEdgeReachesEveryCornerOfBounds) {
    BoundsGridMesh const mesh = buildBoundsRingMesh(testBounds(), 500.0, 100.0);
    auto const has = [&](float x, float y) {
        for (TerrainVertex const& v : mesh.vertices) {
            if (v.position[0] == x && v.position[1] == y) return true;
        }
        return false;
    };
    EXPECT_TRUE(has(static_cast<float>(k_min_x), static_cast<float>(k_min_y)));
    EXPECT_TRUE(has(static_cast<float>(k_max_x), static_cast<float>(k_min_y)));
    EXPECT_TRUE(has(static_cast<float>(k_max_x), static_cast<float>(k_max_y)));
    EXPECT_TRUE(has(static_cast<float>(k_min_x), static_cast<float>(k_max_y)));
}

TEST(BuildBoundsRingMeshTest, RejectsDegenerateBounds) {
    EXPECT_THROW(buildBoundsRingMesh(PlayBoundsMm{0.0, 0.0, k_min_y, k_max_y}, 500.0, 100.0),
                 std::invalid_argument);
}

TEST(BuildBoundsRingMeshTest, RejectsNonPositiveRingWidth) {
    EXPECT_THROW(buildBoundsRingMesh(testBounds(), 500.0, 0.0), std::invalid_argument);
    EXPECT_THROW(buildBoundsRingMesh(testBounds(), 500.0, -1.0), std::invalid_argument);
}

TEST(BuildBoundsRingMeshTest, RejectsRingWidthWiderThanHalfTheSmallerSide) {
    // k_max_y - k_min_y == 2000, the smaller side; half of it is 1000.
    EXPECT_THROW(buildBoundsRingMesh(testBounds(), 500.0, 1000.1), std::invalid_argument);
}

// --- circle ---

constexpr double k_cx = 1000.0;
constexpr double k_cy = -500.0;
constexpr double k_r = 5000.0;

PlayBoundsMm testCircle() { return circleBounds(k_cx, k_cy, k_r); }

std::size_t circleSegments() {
    return static_cast<std::size_t>(unbound::render::k_bounds_circle_segments);
}

double radiusOf(TerrainVertex const& v) {
    return std::hypot(static_cast<double>(v.position[0]) - k_cx,
                      static_cast<double>(v.position[1]) - k_cy);
}

// Triangle geometric normal (unnormalised) dotted with the first vertex's normal.
float windingDot(BoundsGridMesh const& mesh, std::size_t i) {
    TerrainVertex const& a = mesh.vertices[mesh.indices[i]];
    TerrainVertex const& b = mesh.vertices[mesh.indices[i + 1]];
    TerrainVertex const& c = mesh.vertices[mesh.indices[i + 2]];
    float const e1[3] = {b.position[0] - a.position[0], b.position[1] - a.position[1],
                         b.position[2] - a.position[2]};
    float const e2[3] = {c.position[0] - a.position[0], c.position[1] - a.position[1],
                         c.position[2] - a.position[2]};
    float const cross[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                            e1[0] * e2[1] - e1[1] * e2[0]};
    return cross[0] * a.normal[0] + cross[1] * a.normal[1] + cross[2] * a.normal[2];
}

TEST(BuildBoundsGridMeshCircleTest, FourVerticesAndSixIndicesPerSegment) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testCircle(), k_z_min, k_z_max);
    EXPECT_EQ(mesh.vertices.size(), 4u * circleSegments());
    EXPECT_EQ(mesh.indices.size(), 6u * circleSegments());
    for (std::uint32_t idx : mesh.indices) EXPECT_LT(idx, mesh.vertices.size());
}

TEST(BuildBoundsGridMeshCircleTest, EveryVertexIsOnTheCircleAtOneOfTheTwoHeights) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testCircle(), k_z_min, k_z_max);
    for (TerrainVertex const& v : mesh.vertices) {
        EXPECT_NEAR(radiusOf(v), k_r, 1e-3);
        EXPECT_TRUE(v.position[2] == static_cast<float>(k_z_min) ||
                    v.position[2] == static_cast<float>(k_z_max));
    }
}

TEST(BuildBoundsGridMeshCircleTest, NormalsAreUnitHorizontalAndPointAtTheCentre) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testCircle(), k_z_min, k_z_max);
    for (TerrainVertex const& v : mesh.vertices) {
        double const nx = v.normal[0];
        double const ny = v.normal[1];
        EXPECT_NEAR(std::hypot(nx, ny, static_cast<double>(v.normal[2])), 1.0, 1e-5);
        EXPECT_EQ(v.normal[2], 0.0f);
        double const to_cx = (k_cx - v.position[0]) / radiusOf(v);
        double const to_cy = (k_cy - v.position[1]) / radiusOf(v);
        EXPECT_NEAR(nx * to_cx + ny * to_cy, 1.0, 1e-5);
    }
}

TEST(BuildBoundsGridMeshCircleTest, EveryTriangleWindsCcwSeenFromInside) {
    BoundsGridMesh const mesh = buildBoundsGridMesh(testCircle(), k_z_min, k_z_max);
    ASSERT_EQ(mesh.indices.size() % 3, 0u);
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        EXPECT_GT(windingDot(mesh, i), 0.0f) << "triangle at index " << i;
    }
}

TEST(BuildBoundsGridMeshCircleTest, RejectsNonPositiveRadiusAndDegenerateZ) {
    EXPECT_THROW(buildBoundsGridMesh(circleBounds(0.0, 0.0, 0.0), k_z_min, k_z_max),
                 std::invalid_argument);
    EXPECT_THROW(buildBoundsGridMesh(circleBounds(0.0, 0.0, -5.0), k_z_min, k_z_max),
                 std::invalid_argument);
    EXPECT_THROW(buildBoundsGridMesh(testCircle(), k_z_max, k_z_max), std::invalid_argument);
}

TEST(InsetBoundsCircleTest, ShrinksTheRadiusOnly) {
    PlayBoundsMm const inset = insetBounds(testCircle(), 250.0);
    EXPECT_EQ(inset.shape, PlayBoundsShape::k_circle);
    EXPECT_DOUBLE_EQ(inset.center_x_mm, k_cx);
    EXPECT_DOUBLE_EQ(inset.center_y_mm, k_cy);
    EXPECT_DOUBLE_EQ(inset.radius_mm, k_r - 250.0);
    EXPECT_EQ(insetBounds(testCircle(), 0.0), testCircle());
}

TEST(InsetBoundsCircleTest, RejectsNegativeInsetAndInsetReachingTheRadius) {
    EXPECT_THROW(insetBounds(testCircle(), -1.0), std::invalid_argument);
    EXPECT_THROW(insetBounds(testCircle(), k_r), std::invalid_argument);
}

TEST(BuildBoundsRingMeshCircleTest, VerticesLieInTheAnnulusWithUpNormalsAndCcwFromAbove) {
    double const w = 400.0;
    BoundsGridMesh const mesh = buildBoundsRingMesh(testCircle(), 500.0, w);
    ASSERT_FALSE(mesh.vertices.empty());
    for (TerrainVertex const& v : mesh.vertices) {
        EXPECT_EQ(v.position[2], 500.0f);
        EXPECT_GE(radiusOf(v), k_r - w - 1e-3);
        EXPECT_LE(radiusOf(v), k_r + 1e-3);
        EXPECT_EQ(v.normal[0], 0.0f);
        EXPECT_EQ(v.normal[1], 0.0f);
        EXPECT_EQ(v.normal[2], 1.0f);
    }
    ASSERT_EQ(mesh.indices.size() % 3, 0u);
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        EXPECT_GT(windingDot(mesh, i), 0.0f) << "triangle at index " << i;
    }
}

TEST(BuildBoundsRingMeshCircleTest, RejectsRingWidthOutsideZeroToRadius) {
    EXPECT_THROW(buildBoundsRingMesh(testCircle(), 500.0, 0.0), std::invalid_argument);
    EXPECT_THROW(buildBoundsRingMesh(testCircle(), 500.0, k_r + 1.0), std::invalid_argument);
    EXPECT_NO_THROW(buildBoundsRingMesh(testCircle(), 500.0, k_r));
}

}  // namespace
}  // namespace unbound::render3d
