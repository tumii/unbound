/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/shadow_fit.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "src/unbound/render/sky.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::render {
namespace {

using Vec3 = std::array<float, 3>;

constexpr float k_uv_eps = 1e-5f;

GameMap sunMap() {
    GameMap map;
    SkySun sun;
    sun.azimuth_rad = 1.0;
    sun.elevation_rad = 0.6;
    sun.diameter_rad = 0.01;
    sun.intensity = 1.0f;
    map.skybox.sun = sun;
    return map;
}

ShadowBounds box(Vec3 min, Vec3 max) { return ShadowBounds{min, max}; }

ShadowBounds emptyBox() { return box({1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, -1.0f}); }

void expectBoxEq(ShadowBounds const& a, ShadowBounds const& b) {
    for (int i = 0; i < 3; ++i) {
        EXPECT_FLOAT_EQ(a.min[i], b.min[i]) << "axis " << i;
        EXPECT_FLOAT_EQ(a.max[i], b.max[i]) << "axis " << i;
    }
}

bool isEmpty(ShadowBounds const& b) {
    for (int i = 0; i < 3; ++i) {
        if (b.min[i] > b.max[i]) {
            return true;
        }
    }
    return false;
}

Vec3 dirFrom(double azimuth, double elevation) {
    return {static_cast<float>(std::cos(elevation) * std::cos(azimuth)),
            static_cast<float>(std::cos(elevation) * std::sin(azimuth)),
            static_cast<float>(std::sin(elevation))};
}

std::vector<Vec3> testDirections() {
    SkySun sun;
    sun.azimuth_rad = 2.3;
    sun.elevation_rad = 0.7;
    sun.diameter_rad = 0.01;
    return {
        Vec3{0.0f, 0.0f, 1.0f},
        dirFrom(0.0, std::numbers::pi / 4.0),
        dirFrom(std::numbers::pi / 4.0, 10.0 * std::numbers::pi / 180.0),
        sunDirection(sun),
    };
}

ShadowBounds const k_box = box({-50000.0f, -30000.0f, 0.0f}, {50000.0f, 30000.0f, 20000.0f});

// sunShadowsDisabled ---------------------------------------------------------------------------

TEST(SunShadowsDisabled, UnsetEmptyAndZeroLeaveShadowsOn) {
    EXPECT_FALSE(sunShadowsDisabled(nullptr));
    EXPECT_FALSE(sunShadowsDisabled(""));
    EXPECT_FALSE(sunShadowsDisabled("0"));
}

TEST(SunShadowsDisabled, EveryOtherStringSwitchesShadowsOff) {
    EXPECT_TRUE(sunShadowsDisabled("1"));
    EXPECT_TRUE(sunShadowsDisabled("yes"));
    EXPECT_TRUE(sunShadowsDisabled("00"));
    EXPECT_TRUE(sunShadowsDisabled(" 0"));
}

// castsSunShadow -------------------------------------------------------------------------------

TEST(CastsSunShadow, ValidSunAboveMinimumElevationCasts) {
    EXPECT_TRUE(castsSunShadow(sunMap(), false));
}

TEST(CastsSunShadow, OverviewDoesNotCast) { EXPECT_FALSE(castsSunShadow(sunMap(), true)); }

TEST(CastsSunShadow, SkyColourDoesNotCast) {
    GameMap map = sunMap();
    map.sky_color.emplace();
    EXPECT_FALSE(castsSunShadow(map, false));
}

TEST(CastsSunShadow, NoSunDoesNotCast) {
    GameMap map = sunMap();
    map.skybox.sun.reset();
    EXPECT_FALSE(castsSunShadow(map, false));
}

TEST(CastsSunShadow, ZeroDiameterDoesNotCast) {
    GameMap map = sunMap();
    map.skybox.sun->diameter_rad = 0.0;
    EXPECT_FALSE(castsSunShadow(map, false));
}

TEST(CastsSunShadow, ZeroIntensityDoesNotCast) {
    GameMap map = sunMap();
    map.skybox.sun->intensity = 0.0f;
    EXPECT_FALSE(castsSunShadow(map, false));
}

TEST(CastsSunShadow, MinimumElevationIsTheBoundary) {
    GameMap map = sunMap();
    map.skybox.sun->elevation_rad = k_shadow_min_elevation_rad - 1e-6;
    EXPECT_FALSE(castsSunShadow(map, false));
    map.skybox.sun->elevation_rad = k_shadow_min_elevation_rad;
    EXPECT_TRUE(castsSunShadow(map, false));
    map.skybox.sun->elevation_rad = k_shadow_min_elevation_rad + 1e-6;
    EXPECT_TRUE(castsSunShadow(map, false));
}

TEST(CastsSunShadow, IndependentOfFacesAndStars) {
    for (bool const casts : {true, false}) {
        GameMap map = sunMap();
        if (!casts) {
            map.skybox.sun->intensity = 0.0f;
        }
        for (std::uint32_t const faces : {0u, 4u}) {
            for (float const stars : {0.0f, 1.0f}) {
                GameMap m = map;
                m.skybox.face_size = faces;
                m.skybox.rgba.assign(static_cast<std::size_t>(faces) * faces * 4 * 6, 128);
                m.skybox.stars = stars;
                EXPECT_EQ(castsSunShadow(m, false), casts)
                    << "faces " << faces << " stars " << stars;
            }
        }
    }
}

// unionBounds ----------------------------------------------------------------------------------

TEST(UnionBounds, OverlappingBoxesGiveTheEnclosingBox) {
    auto const u = unionBounds(box({0, 0, 0}, {10, 10, 10}), box({5, -5, 2}, {15, 5, 20}));
    expectBoxEq(u, box({0, -5, 0}, {15, 10, 20}));
}

TEST(UnionBounds, DisjointBoxesGiveTheEnclosingBox) {
    auto const u = unionBounds(box({0, 0, 0}, {1, 1, 1}), box({10, 20, 30}, {11, 21, 31}));
    expectBoxEq(u, box({0, 0, 0}, {11, 21, 31}));
}

TEST(UnionBounds, EmptyWithFullGivesTheFullInBothOrders) {
    auto const full = box({-3, -2, -1}, {1, 2, 3});
    expectBoxEq(unionBounds(emptyBox(), full), full);
    expectBoxEq(unionBounds(full, emptyBox()), full);
    // Empty on only one axis still counts as empty.
    auto const flat = box({0, 0, 5}, {1, 1, 4});
    expectBoxEq(unionBounds(flat, full), full);
}

TEST(UnionBounds, TwoEmptyGiveEmpty) { EXPECT_TRUE(isEmpty(unionBounds(emptyBox(), emptyBox()))); }

// shadowFit ------------------------------------------------------------------------------------

TEST(ShadowFit, EveryCornerAndTheCentreLandInsideTheMap) {
    for (auto const& d : testDirections()) {
        auto const fit = shadowFit(k_box, d);
        std::vector<Vec3> points;
        for (int i = 0; i < 8; ++i) {
            points.push_back({(i & 1) ? k_box.max[0] : k_box.min[0],
                              (i & 2) ? k_box.max[1] : k_box.min[1],
                              (i & 4) ? k_box.max[2] : k_box.min[2]});
        }
        points.push_back({0.0f, 0.0f, 10000.0f});
        for (auto const& p : points) {
            auto const c = shadowCoord(fit, p);
            EXPECT_GT(c.uv[0], 0.0f);
            EXPECT_LT(c.uv[0], 1.0f);
            EXPECT_GT(c.uv[1], 0.0f);
            EXPECT_LT(c.uv[1], 1.0f);
            EXPECT_GT(c.depth, 0.0f);
            EXPECT_LT(c.depth, 1.0f);
        }
    }
}

TEST(ShadowFit, PointsOnOneLightRayShareUvAndNearerTheLightIsDeeper) {
    for (auto const& d : testDirections()) {
        auto const fit = shadowFit(k_box, d);
        Vec3 const low{1000.0f, -2000.0f, 2000.0f};
        float const t = 15000.0f / d[2];
        Vec3 const high{low[0] + t * d[0], low[1] + t * d[1], low[2] + t * d[2]};
        auto const a = shadowCoord(fit, low);
        auto const b = shadowCoord(fit, high);
        float const texel_uv = 1.0f / static_cast<float>(fit.size);
        EXPECT_NEAR(a.uv[0], b.uv[0], 0.01f * texel_uv);
        EXPECT_NEAR(a.uv[1], b.uv[1], 0.01f * texel_uv);
        EXPECT_GT(b.depth, a.depth);
    }
}

TEST(ShadowFit, HorizontalTexelStepMovesUvByOneTexel) {
    for (auto const& d : testDirections()) {
        auto const fit = shadowFit(k_box, d);
        float const texel_uv = 1.0f / static_cast<float>(fit.size);
        Vec3 const p{0.0f, 0.0f, 5000.0f};
        auto const c = shadowCoord(fit, p);
        auto const cx = shadowCoord(fit, {p[0] + fit.texel_mm, p[1], p[2]});
        auto const cy = shadowCoord(fit, {p[0], p[1] + fit.texel_mm, p[2]});
        EXPECT_NEAR(cx.uv[0] - c.uv[0], texel_uv, 0.01f * texel_uv);
        EXPECT_NEAR(cx.uv[1] - c.uv[1], 0.0f, 0.01f * texel_uv);
        EXPECT_NEAR(cy.uv[1] - c.uv[1], -texel_uv, 0.01f * texel_uv);
        EXPECT_NEAR(cy.uv[0] - c.uv[0], 0.0f, 0.01f * texel_uv);
    }
}

TEST(ShadowFit, VerticalStepOfHalfTheRangeMovesDepthByHalf) {
    for (auto const& d : testDirections()) {
        auto const fit = shadowFit(k_box, d);
        auto const a = shadowCoord(fit, {0.0f, 0.0f, 1000.0f});
        auto const b = shadowCoord(fit, {0.0f, 0.0f, 1000.0f + fit.height_range_mm / 2.0f});
        EXPECT_NEAR(b.depth - a.depth, 0.5f, 1e-4f);
    }
}

TEST(ShadowFit, SizeIsOneOfTheTableAndTexelMeetsTheTargetUnlessLast) {
    for (auto const& d : testDirections()) {
        for (float const half : {1000.0f, 50000.0f, 200000.0f, 1000000.0f}) {
            auto const fit = shadowFit(box({-half, -half, 0.0f}, {half, half, 10000.0f}), d);
            bool const in_table = fit.size == k_shadow_sizes[0] || fit.size == k_shadow_sizes[1] ||
                                  fit.size == k_shadow_sizes[2];
            EXPECT_TRUE(in_table) << fit.size;
            if (fit.size != k_shadow_sizes.back()) {
                EXPECT_LE(fit.texel_mm, k_shadow_target_texel_mm);
            }
        }
    }
}

TEST(ShadowFit, SmallBoxGetsTheFirstSize) {
    auto const fit = shadowFit(box({0, 0, 0}, {10000.0f, 10000.0f, 1000.0f}), {0.0f, 0.0f, 1.0f});
    EXPECT_EQ(fit.size, k_shadow_sizes.front());
}

TEST(ShadowFit, TwoKilometreBoxGetsTheLastSize) {
    for (auto const& d : testDirections()) {
        auto const fit = shadowFit(box({0, 0, 0}, {2.0e6f, 2.0e6f, 1000.0f}), d);
        EXPECT_EQ(fit.size, k_shadow_sizes.back());
    }
}

TEST(ShadowFit, LightStraightAboveCoversTheLongerExtentExactly) {
    auto const fit = shadowFit(k_box, {0.0f, 0.0f, 1.0f});
    float const covered = fit.texel_mm * static_cast<float>(fit.size - 2 * k_shadow_edge_texels);
    EXPECT_NEAR(covered, k_box.max[0] - k_box.min[0], 1.0f);
}

TEST(ShadowFit, LowerLightNeverGivesSmallerCoverage) {
    auto const top = shadowFit(k_box, {0.0f, 0.0f, 1.0f});
    float const top_cover = top.texel_mm * static_cast<float>(top.size);
    for (auto const& d : testDirections()) {
        auto const fit = shadowFit(k_box, d);
        EXPECT_GE(fit.texel_mm * static_cast<float>(fit.size), top_cover * (1.0f - 1e-6f));
    }
}

// shadowBiasMm ---------------------------------------------------------------------------------

TEST(ShadowBiasMm, HorizontalSurfaceGetsTheBase) {
    auto const fit = shadowFit(k_box, dirFrom(0.3, 0.8));
    EXPECT_FLOAT_EQ(shadowBiasMm(fit, {0.0f, 0.0f, 1.0f}, dirFrom(0.3, 0.8)),
                    k_shadow_bias_base_mm);
}

TEST(ShadowBiasMm, TiltingAwayFromTheLightRaisesIt) {
    Vec3 const d{0.0f, 0.0f, 1.0f};
    auto const fit = shadowFit(k_box, d);
    float previous = shadowBiasMm(fit, {0.0f, 0.0f, 1.0f}, d);
    for (float t = 0.1f; t < 1.5f; t += 0.1f) {
        float const b = shadowBiasMm(fit, {std::sin(t), 0.0f, std::cos(t)}, d);
        EXPECT_GT(b, previous) << "tilt " << t;
        previous = b;
    }
}

TEST(ShadowBiasMm, AtAndBeyondTheFacingCapStaysFiniteAndEqual) {
    auto const fit = shadowFit(k_box, {0.0f, 0.0f, 1.0f});
    Vec3 const n{1.0f, 0.0f, 0.0f};  // |n.xy| = 1; dot(n, d) = d.x.
    auto dir = [](float x) { return Vec3{x, std::sqrt(1.0f - 0.25f - x * x), 0.5f}; };
    float const at = shadowBiasMm(fit, n, dir(k_shadow_min_facing));
    float const beyond = shadowBiasMm(fit, n, dir(k_shadow_min_facing / 2.0f));
    float const far_beyond = shadowBiasMm(fit, n, dir(1e-4f));
    EXPECT_TRUE(std::isfinite(at));
    EXPECT_FLOAT_EQ(at, beyond);
    EXPECT_FLOAT_EQ(at, far_beyond);
    EXPECT_GT(at, k_shadow_bias_base_mm);
}

TEST(ShadowBiasMm, SlopeTermScalesWithTexelSize) {
    ShadowFit fit = shadowFit(k_box, {0.0f, 0.0f, 1.0f});
    Vec3 const d = dirFrom(0.0, 0.9);
    Vec3 const n{std::sin(0.5f), 0.0f, std::cos(0.5f)};
    float const slope1 = shadowBiasMm(fit, n, d) - k_shadow_bias_base_mm;
    fit.texel_mm *= 2.0f;
    float const slope2 = shadowBiasMm(fit, n, d) - k_shadow_bias_base_mm;
    EXPECT_GT(slope1, 0.0f);
    EXPECT_NEAR(slope2, 2.0f * slope1, 1e-3f * slope1);
}

// shadowLit ------------------------------------------------------------------------------------

TEST(ShadowLit, OnTheStoredSurfaceIsLit) {
    auto const fit = shadowFit(k_box, {0.0f, 0.0f, 1.0f});
    EXPECT_TRUE(shadowLit(fit, 0.5f, k_shadow_bias_base_mm, 0.5f));
}

TEST(ShadowLit, LowerByMoreThanTheBiasIsNotLit) {
    auto const fit = shadowFit(k_box, {0.0f, 0.0f, 1.0f});
    float const bias = k_shadow_bias_base_mm;
    float const below = 0.5f - 2.0f * bias / fit.height_range_mm;
    EXPECT_FALSE(shadowLit(fit, below, bias, 0.5f));
}

TEST(ShadowLit, HigherIsLit) {
    auto const fit = shadowFit(k_box, {0.0f, 0.0f, 1.0f});
    EXPECT_TRUE(shadowLit(fit, 0.6f, k_shadow_bias_base_mm, 0.5f));
}

// packShadow / noShadow ------------------------------------------------------------------------

TEST(PackShadow, CopiesTheMatrixInOrderAndDocumentedParams) {
    auto const fit = shadowFit(k_box, dirFrom(0.4, 0.7));
    auto const u = packShadow(fit);
    for (int i = 0; i < 16; ++i) {
        EXPECT_EQ(u.matrix[i], fit.matrix[static_cast<std::size_t>(i)]) << i;
    }
    EXPECT_FLOAT_EQ(u.params[0], 1.0f / static_cast<float>(fit.size));
    EXPECT_FLOAT_EQ(u.params[1], fit.texel_mm);
    EXPECT_FLOAT_EQ(u.params[2], fit.height_range_mm);
    EXPECT_EQ(u.params[3], 1.0f);
}

TEST(NoShadow, IdentityMatrixAndOffParams) {
    auto const u = noShadow();
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            EXPECT_EQ(u.matrix[c * 4 + r], c == r ? 1.0f : 0.0f) << c << "," << r;
        }
    }
    EXPECT_EQ(u.params[0], 1.0f);
    EXPECT_EQ(u.params[1], 0.0f);
    EXPECT_EQ(u.params[2], 1.0f);
    EXPECT_EQ(u.params[3], 0.0f);
}

// Smoke ----------------------------------------------------------------------------------------

TEST(ShadowFitSmoke, TowerShadowsTheFloorBehindItButNotTwiceAsFar) {
    auto const bounds = box({-200000.0f, -200000.0f, 0.0f}, {200000.0f, 200000.0f, 60000.0f});
    SkySun sun;
    sun.azimuth_rad = 0.9;
    sun.elevation_rad = 40.0 * std::numbers::pi / 180.0;
    sun.diameter_rad = 0.01;
    Vec3 const d = sunDirection(sun);
    auto const fit = shadowFit(bounds, d);

    float const tower_h = 20000.0f;
    float const reach = tower_h / std::tan(static_cast<float>(sun.elevation_rad));
    float const hx = d[0] / std::hypot(d[0], d[1]);
    float const hy = d[1] / std::hypot(d[0], d[1]);
    Vec3 const top{10000.0f, -5000.0f, tower_h};
    Vec3 const floor{top[0] - hx * reach, top[1] - hy * reach, 0.0f};
    Vec3 const far_floor{top[0] - 2.0f * hx * reach, top[1] - 2.0f * hy * reach, 0.0f};

    auto const ct = shadowCoord(fit, top);
    auto const cf = shadowCoord(fit, floor);
    auto const cff = shadowCoord(fit, far_floor);
    float const texel_uv = 1.0f / static_cast<float>(fit.size);
    EXPECT_NEAR(ct.uv[0], cf.uv[0], texel_uv);
    EXPECT_NEAR(ct.uv[1], cf.uv[1], texel_uv);
    EXPECT_GT(ct.depth, cf.depth);

    float const bias = shadowBiasMm(fit, {0.0f, 0.0f, 1.0f}, d);
    EXPECT_FALSE(shadowLit(fit, cf.depth, bias, ct.depth));
    EXPECT_TRUE(shadowLit(fit, cff.depth, bias, cff.depth));
}

}  // namespace
}  // namespace unbound::render
