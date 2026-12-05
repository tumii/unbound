/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/local_lights.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/render/local_light.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "unbound/common/types.hpp"

namespace unbound::render {
namespace {

constexpr float k_nan = std::numeric_limits<float>::quiet_NaN();
constexpr std::array<float, 3> k_orange{1.0f, 0.5f, 0.25f};
constexpr std::array<float, 3> k_black{0.0f, 0.0f, 0.0f};
constexpr Vec3d k_origin{0.0, 0.0, 0.0};
constexpr Vec3d k_up{0.0, 0.0, 1.0};
constexpr Vec3d k_camera_above{0.0, 0.0, 10000.0};

bool allZero(LocalLightFragUniforms const& b) {
    for (std::size_t i = 0; i < k_max_local_lights; ++i) {
        for (int k = 0; k < 4; ++k) {
            if (b.position_radius[i][k] != 0.0f || b.color[i][k] != 0.0f) return false;
        }
    }
    return true;
}

int keptCount(LocalLightFragUniforms const& b) {
    int n = 0;
    for (std::size_t i = 0; i < k_max_local_lights; ++i) {
        if (b.position_radius[i][3] > 0.0f) ++n;
    }
    return n;
}

LocalLight light(Vec3d p, double r, std::array<float, 3> c) { return LocalLight{p, r, c}; }

LocalLightFragUniforms oneLight(LocalLight const& l) {
    LocalLightFragUniforms b{};
    b.position_radius[0][0] = static_cast<float>(l.position_mm.x);
    b.position_radius[0][1] = static_cast<float>(l.position_mm.y);
    b.position_radius[0][2] = static_cast<float>(l.position_mm.z);
    b.position_radius[0][3] = static_cast<float>(l.radius_mm);
    b.color[0][0] = l.color[0];
    b.color[0][1] = l.color[1];
    b.color[0][2] = l.color[2];
    return b;
}

// lightHue

TEST(LightHueTest, LargestChannelBecomesOneAndRatiosAreKept) {
    auto const hue = lightHue({0.5f, 0.25f, 0.1f});
    ASSERT_TRUE(hue.has_value());
    EXPECT_FLOAT_EQ((*hue)[0], 1.0f);
    EXPECT_FLOAT_EQ((*hue)[1], 0.5f);
    EXPECT_FLOAT_EQ((*hue)[2], 0.2f);
}

TEST(LightHueTest, EqualChannelsGiveWhite) {
    auto const hue = lightHue({3.0f, 3.0f, 3.0f});
    ASSERT_TRUE(hue.has_value());
    for (float c : *hue) EXPECT_FLOAT_EQ(c, 1.0f);
}

TEST(LightHueTest, BlackAndNegativeOnlyHaveNoHue) {
    EXPECT_FALSE(lightHue(k_black).has_value());
    EXPECT_FALSE(lightHue({-1.0f, -0.5f, -2.0f}).has_value());
}

TEST(LightHueTest, NonFiniteChannelHasNoHue) {
    EXPECT_FALSE(lightHue({1.0f, k_nan, 0.5f}).has_value());
    EXPECT_FALSE(lightHue({std::numeric_limits<float>::infinity(), 0.0f, 0.0f}).has_value());
}

// explosionLight

TEST(ExplosionLightTest, PositionIsTheCentreAndRadiusIsReachTimesBlast) {
    Vec3d const centre{100.0, -200.0, 300.0};
    auto const l = explosionLight(centre, k_orange, 2000.0, 0.0f);
    ASSERT_TRUE(l.has_value());
    EXPECT_DOUBLE_EQ(l->position_mm.x, centre.x);
    EXPECT_DOUBLE_EQ(l->position_mm.y, centre.y);
    EXPECT_DOUBLE_EQ(l->position_mm.z, centre.z);
    EXPECT_DOUBLE_EQ(l->radius_mm, k_explosion_light_reach * 2000.0);
}

TEST(ExplosionLightTest, BrightestAtAgeZeroAndStrictlyDimmerWithAgeAtConstantRadius) {
    auto const a0 = explosionLight(k_origin, k_orange, 1000.0, 0.0f);
    auto const a1 = explosionLight(k_origin, k_orange, 1000.0, 0.3f);
    auto const a2 = explosionLight(k_origin, k_orange, 1000.0, 0.7f);
    ASSERT_TRUE(a0 && a1 && a2);
    EXPECT_FLOAT_EQ(a0->color[0], k_explosion_light_intensity);  // hue red channel is 1
    EXPECT_GT(a0->color[0], a1->color[0]);
    EXPECT_GT(a1->color[0], a2->color[0]);
    EXPECT_GT(a1->color[1], a2->color[1]);
    EXPECT_DOUBLE_EQ(a0->radius_mm, a1->radius_mm);
    EXPECT_DOUBLE_EQ(a1->radius_mm, a2->radius_mm);
}

TEST(ExplosionLightTest, AgeJustBelowOneStillGivesALight) {
    EXPECT_TRUE(explosionLight(k_origin, k_orange, 1000.0, std::nextafter(1.0f, 0.0f)).has_value());
}

TEST(ExplosionLightTest, AgeOutsideTheLifetimeGivesNone) {
    for (float age : {1.0f, 1.5f, -0.1f, k_nan}) {
        EXPECT_FALSE(explosionLight(k_origin, k_orange, 1000.0, age).has_value()) << age;
    }
}

TEST(ExplosionLightTest, NonPositiveBlastOrBlackColourGivesNone) {
    EXPECT_FALSE(explosionLight(k_origin, k_orange, 0.0, 0.0f).has_value());
    EXPECT_FALSE(explosionLight(k_origin, k_orange, -5.0, 0.0f).has_value());
    EXPECT_FALSE(explosionLight(k_origin, k_black, 1000.0, 0.0f).has_value());
}

// projectileLight

TEST(ProjectileLightTest, RadiusIsTheReachProductClampedToTheBounds) {
    double const tiny = k_projectile_light_min_radius_mm / k_projectile_light_reach / 10.0;
    double const mid = (k_projectile_light_min_radius_mm + k_projectile_light_max_radius_mm) / 2.0 /
                       k_projectile_light_reach;
    double const huge = k_projectile_light_max_radius_mm / k_projectile_light_reach * 10.0;
    auto const a = projectileLight(k_origin, k_orange, tiny, 1.0f);
    auto const b = projectileLight(k_origin, k_orange, mid, 1.0f);
    auto const c = projectileLight(k_origin, k_orange, huge, 1.0f);
    ASSERT_TRUE(a && b && c);
    EXPECT_DOUBLE_EQ(a->radius_mm, k_projectile_light_min_radius_mm);
    EXPECT_DOUBLE_EQ(b->radius_mm, k_projectile_light_reach * mid);
    EXPECT_DOUBLE_EQ(c->radius_mm, k_projectile_light_max_radius_mm);
}

TEST(ProjectileLightTest, RadiusIsMonotoneInDrawnRadius) {
    double prev = 0.0;
    for (double r = 1.0; r < 1000.0; r *= 1.5) {
        auto const l = projectileLight(k_origin, k_orange, r, 1.0f);
        ASSERT_TRUE(l.has_value());
        EXPECT_GE(l->radius_mm, prev);
        prev = l->radius_mm;
    }
}

TEST(ProjectileLightTest, PositionIsTheHead) {
    Vec3d const head{1.0, 2.0, 3.0};
    auto const l = projectileLight(head, k_orange, 50.0, 1.0f);
    ASSERT_TRUE(l.has_value());
    EXPECT_DOUBLE_EQ(l->position_mm.x, head.x);
    EXPECT_DOUBLE_EQ(l->position_mm.y, head.y);
    EXPECT_DOUBLE_EQ(l->position_mm.z, head.z);
}

TEST(ProjectileLightTest, ColourScalesWithFadeAndSaturatesAboveOne) {
    auto const full = projectileLight(k_origin, k_orange, 50.0, 1.0f);
    auto const half = projectileLight(k_origin, k_orange, 50.0, 0.5f);
    auto const over = projectileLight(k_origin, k_orange, 50.0, 3.0f);
    ASSERT_TRUE(full && half && over);
    EXPECT_FLOAT_EQ(full->color[0], k_projectile_light_intensity);
    for (int k = 0; k < 3; ++k) {
        EXPECT_FLOAT_EQ(half->color[k], full->color[k] * 0.5f);
        EXPECT_FLOAT_EQ(over->color[k], full->color[k]);
    }
}

TEST(ProjectileLightTest, NonPositiveFadeOrDrawnRadiusGivesNone) {
    for (float fade : {0.0f, -0.5f, k_nan}) {
        EXPECT_FALSE(projectileLight(k_origin, k_orange, 50.0, fade).has_value()) << fade;
    }
    EXPECT_FALSE(projectileLight(k_origin, k_orange, 0.0, 1.0f).has_value());
}

// thrusterLight

std::vector<Vec3d> pods(std::size_t n) {
    std::vector<Vec3d> v;
    for (std::size_t i = 0; i < n; ++i) {
        v.push_back({static_cast<double>(i) * 100.0, 50.0, 1000.0 + static_cast<double>(i)});
    }
    return v;
}

void expectSameLight(LocalLight const& a, LocalLight const& b) {
    EXPECT_NEAR(a.position_mm.x, b.position_mm.x, 1e-9);
    EXPECT_NEAR(a.position_mm.y, b.position_mm.y, 1e-9);
    EXPECT_NEAR(a.position_mm.z, b.position_mm.z, 1e-9);
    EXPECT_DOUBLE_EQ(a.radius_mm, b.radius_mm);
    for (int k = 0; k < 3; ++k) EXPECT_FLOAT_EQ(a.color[k], b.color[k]);
}

TEST(ThrusterLightTest, NoFiringPodsGivesNone) {
    EXPECT_FALSE(thrusterLight({}, k_orange, false).has_value());
    EXPECT_FALSE(thrusterLight({}, k_orange, true).has_value());
}

TEST(ThrusterLightTest, OnePodIsThePosition) {
    std::vector<Vec3d> const one{{100.0, -200.0, 300.0}};
    auto const l = thrusterLight(one, k_orange, false);
    ASSERT_TRUE(l.has_value());
    EXPECT_DOUBLE_EQ(l->position_mm.x, 100.0);
    EXPECT_DOUBLE_EQ(l->position_mm.y, -200.0);
    EXPECT_DOUBLE_EQ(l->position_mm.z, 300.0);
}

TEST(ThrusterLightTest, SeveralPodsArePositionedAtTheirMean) {
    std::vector<Vec3d> const ps{{0.0, 0.0, 0.0}, {300.0, 600.0, 900.0}, {-600.0, 300.0, 0.0}};
    auto const l = thrusterLight(ps, k_orange, false);
    ASSERT_TRUE(l.has_value());
    EXPECT_NEAR(l->position_mm.x, -100.0, 1e-9);
    EXPECT_NEAR(l->position_mm.y, 300.0, 1e-9);
    EXPECT_NEAR(l->position_mm.z, 300.0, 1e-9);
}

TEST(ThrusterLightTest, PodOrderDoesNotChangeTheLight) {
    auto ps = pods(5);
    auto const a = thrusterLight(ps, k_orange, false);
    std::reverse(ps.begin(), ps.end());
    std::swap(ps[1], ps[3]);
    auto const b = thrusterLight(ps, k_orange, false);
    ASSERT_TRUE(a && b);
    expectSameLight(*a, *b);
}

TEST(ThrusterLightTest, NonFiniteCoordinateGivesNone) {
    double const nan = std::numeric_limits<double>::quiet_NaN();
    double const inf = std::numeric_limits<double>::infinity();
    for (Vec3d bad : {Vec3d{nan, 0.0, 0.0}, Vec3d{0.0, inf, 0.0}, Vec3d{0.0, 0.0, -inf}}) {
        auto ps = pods(3);
        ps[1] = bad;
        EXPECT_FALSE(thrusterLight(ps, k_orange, false).has_value());
    }
}

TEST(ThrusterLightTest, BlackOrNonFiniteColourGivesNone) {
    auto const ps = pods(2);
    EXPECT_FALSE(thrusterLight(ps, k_black, false).has_value());
    EXPECT_FALSE(thrusterLight(ps, {1.0f, k_nan, 0.5f}, false).has_value());
    EXPECT_FALSE(
        thrusterLight(ps, {std::numeric_limits<float>::infinity(), 0.0f, 0.0f}, true).has_value());
}

TEST(ThrusterLightTest, ColourScaleDoesNotChangeTheLight) {
    auto const ps = pods(4);
    auto const a = thrusterLight(ps, k_orange, false);
    auto const b =
        thrusterLight(ps, {k_orange[0] * 3.5f, k_orange[1] * 3.5f, k_orange[2] * 3.5f}, false);
    ASSERT_TRUE(a && b);
    expectSameLight(*a, *b);
}

TEST(ThrusterLightTest, BrighterWithEachPodUpToFullThenTheSame) {
    std::size_t const full = k_thruster_light_full_flames;
    float prev = 0.0f;
    for (std::size_t n : {std::size_t{1}, std::size_t{2}, full - 1, full}) {
        auto const l = thrusterLight(pods(n), k_orange, false);
        ASSERT_TRUE(l.has_value()) << n;
        EXPECT_GT(l->color[0], prev) << n;
        prev = l->color[0];
    }
    auto const at_full = thrusterLight(pods(full), k_orange, false);
    auto const beyond = thrusterLight(pods(full + 1), k_orange, false);
    ASSERT_TRUE(at_full && beyond);
    for (int k = 0; k < 3; ++k) EXPECT_FLOAT_EQ(beyond->color[k], at_full->color[k]);
}

TEST(ThrusterLightTest, PeakRatioOfTwoCountsIsTheSquareRootOfTheirRatio) {
    std::size_t const full = k_thruster_light_full_flames;
    for (auto [a, b] : {std::pair<std::size_t, std::size_t>{1, full}, {2, full - 1}, {1, 2}}) {
        auto const la = thrusterLight(pods(a), k_orange, false);
        auto const lb = thrusterLight(pods(b), k_orange, false);
        ASSERT_TRUE(la && lb);
        double const expected = std::sqrt(static_cast<double>(a) / static_cast<double>(b));
        EXPECT_NEAR(la->color[0] / lb->color[0], expected, 1e-5) << a << " " << b;
    }
}

TEST(ThrusterLightTest, DashScalesEveryChannelByTheGainAndNothingElse) {
    auto const ps = pods(6);
    auto const off = thrusterLight(ps, k_orange, false);
    auto const on = thrusterLight(ps, k_orange, true);
    ASSERT_TRUE(off && on);
    for (int k = 0; k < 3; ++k) {
        EXPECT_FLOAT_EQ(on->color[k], off->color[k] * k_thruster_light_dash_gain);
    }
    EXPECT_DOUBLE_EQ(on->radius_mm, off->radius_mm);
    EXPECT_DOUBLE_EQ(on->position_mm.x, off->position_mm.x);
    EXPECT_DOUBLE_EQ(on->position_mm.y, off->position_mm.y);
    EXPECT_DOUBLE_EQ(on->position_mm.z, off->position_mm.z);
}

TEST(ThrusterLightTest, RadiusIsTheNamedRadiusAndHueIsTheColoursHue) {
    std::array<float, 3> const rgb{0.2f, 0.6f, 1.0f};
    for (std::size_t n : {std::size_t{1}, std::size_t{7}, k_thruster_light_full_flames + 3}) {
        for (bool dash : {false, true}) {
            auto const l = thrusterLight(pods(n), rgb, dash);
            ASSERT_TRUE(l.has_value());
            EXPECT_DOUBLE_EQ(l->radius_mm, k_thruster_light_radius_mm);
            EXPECT_NEAR(l->color[0] / l->color[2], rgb[0] / rgb[2], 1e-5);
            EXPECT_NEAR(l->color[1] / l->color[2], rgb[1] / rgb[2], 1e-5);
        }
    }
}

// localLightImportance

TEST(LocalLightImportanceTest, EqualsPeakInsideTheRadius) {
    auto const l = light({0.0, 0.0, 0.0}, 1000.0, {0.2f, 1.5f, 0.3f});
    EXPECT_DOUBLE_EQ(localLightImportance(l, {500.0, 0.0, 0.0}), 1.5);
    EXPECT_DOUBLE_EQ(localLightImportance(l, k_origin), 1.5);
}

TEST(LocalLightImportanceTest, FallsWithDistanceOutsideTheRadius) {
    auto const l = light(k_origin, 1000.0, {1.0f, 1.0f, 1.0f});
    double const near = localLightImportance(l, {2000.0, 0.0, 0.0});
    double const far = localLightImportance(l, {4000.0, 0.0, 0.0});
    EXPECT_LT(near, 1.0);
    EXPECT_LT(far, near);
}

TEST(LocalLightImportanceTest, MonotoneInPeakAndRadius) {
    Vec3d const cam{5000.0, 0.0, 0.0};
    EXPECT_LT(localLightImportance(light(k_origin, 1000.0, {1.0f, 0.0f, 0.0f}), cam),
              localLightImportance(light(k_origin, 1000.0, {2.0f, 0.0f, 0.0f}), cam));
    EXPECT_LT(localLightImportance(light(k_origin, 1000.0, {1.0f, 0.0f, 0.0f}), cam),
              localLightImportance(light(k_origin, 2000.0, {1.0f, 0.0f, 0.0f}), cam));
}

// packLocalLights

TEST(PackLocalLightsTest, EmptyZeroOrNegativeLimitAndOverviewGiveAllZero) {
    std::vector<LocalLight> const ls{light(k_origin, 1000.0, k_orange)};
    EXPECT_TRUE(allZero(packLocalLights({}, k_origin, 8, false)));
    EXPECT_TRUE(allZero(packLocalLights(ls, k_origin, 0, false)));
    EXPECT_TRUE(allZero(packLocalLights(ls, k_origin, -3, false)));
    EXPECT_TRUE(allZero(packLocalLights(ls, k_origin, 8, true)));
}

TEST(PackLocalLightsTest, FieldLayoutIsPositionRadiusAndColourWithZeroFourth) {
    std::vector<LocalLight> const ls{light({10.0, 20.0, 30.0}, 400.0, {0.1f, 0.2f, 0.3f})};
    auto const b = packLocalLights(ls, k_origin, 4, false);
    EXPECT_FLOAT_EQ(b.position_radius[0][0], 10.0f);
    EXPECT_FLOAT_EQ(b.position_radius[0][1], 20.0f);
    EXPECT_FLOAT_EQ(b.position_radius[0][2], 30.0f);
    EXPECT_FLOAT_EQ(b.position_radius[0][3], 400.0f);
    EXPECT_FLOAT_EQ(b.color[0][0], 0.1f);
    EXPECT_FLOAT_EQ(b.color[0][1], 0.2f);
    EXPECT_FLOAT_EQ(b.color[0][2], 0.3f);
    EXPECT_FLOAT_EQ(b.color[0][3], 0.0f);
}

TEST(PackLocalLightsTest, FewerThanLimitKeepsInputOrderAndZeroesTheRest) {
    // The far bright light first, a near dim one second: order stays as given.
    std::vector<LocalLight> const ls{light({90000.0, 0.0, 0.0}, 100.0, {0.1f, 0.0f, 0.0f}),
                                     light({1.0, 0.0, 0.0}, 5000.0, {5.0f, 0.0f, 0.0f})};
    auto const b = packLocalLights(ls, k_origin, 8, false);
    EXPECT_FLOAT_EQ(b.position_radius[0][0], 90000.0f);
    EXPECT_FLOAT_EQ(b.position_radius[1][0], 1.0f);
    EXPECT_EQ(keptCount(b), 2);
    for (std::size_t i = 2; i < k_max_local_lights; ++i) {
        for (int k = 0; k < 4; ++k) {
            EXPECT_EQ(b.position_radius[i][k], 0.0f);
            EXPECT_EQ(b.color[i][k], 0.0f);
        }
    }
}

TEST(PackLocalLightsTest, MoreThanLimitKeepsTheMostImportantFirst) {
    LocalLight const weak = light({20000.0, 0.0, 0.0}, 1000.0, {0.5f, 0.0f, 0.0f});
    LocalLight const mid = light({10000.0, 0.0, 0.0}, 1000.0, {1.0f, 0.0f, 0.0f});
    LocalLight const strong = light({100.0, 0.0, 0.0}, 1000.0, {1.0f, 0.0f, 0.0f});
    std::vector<LocalLight> const ls{weak, mid, strong};
    auto const b = packLocalLights(ls, k_origin, 2, false);
    EXPECT_EQ(keptCount(b), 2);
    EXPECT_FLOAT_EQ(b.position_radius[0][0], 100.0f);
    EXPECT_FLOAT_EQ(b.position_radius[1][0], 10000.0f);
}

TEST(PackLocalLightsTest, TiesResolvedByInputOrder) {
    LocalLight const a = light({3000.0, 0.0, 0.0}, 1000.0, {1.0f, 0.0f, 0.0f});
    LocalLight const b = light({-3000.0, 0.0, 0.0}, 1000.0, {1.0f, 0.0f, 0.0f});
    LocalLight const c = light({0.0, 3000.0, 0.0}, 1000.0, {1.0f, 0.0f, 0.0f});
    std::vector<LocalLight> const ls{a, b, c};
    auto const block = packLocalLights(ls, k_origin, 2, false);
    EXPECT_EQ(keptCount(block), 2);
    EXPECT_FLOAT_EQ(block.position_radius[0][0], 3000.0f);
    EXPECT_FLOAT_EQ(block.position_radius[1][0], -3000.0f);
}

TEST(PackLocalLightsTest, FarBrightAgainstNearDimInBothOrders) {
    // Far bright: importance 10 * 1000 / 50000 = 0.2; near dim: 0.5 (camera inside).
    LocalLight const far_bright = light({50000.0, 0.0, 0.0}, 1000.0, {10.0f, 0.0f, 0.0f});
    LocalLight const near_dim = light({0.0, 0.0, 0.0}, 1000.0, {0.5f, 0.0f, 0.0f});
    ASSERT_GT(localLightImportance(near_dim, k_origin), localLightImportance(far_bright, k_origin));
    std::vector<LocalLight> const ab{far_bright, near_dim};
    std::vector<LocalLight> const ba{near_dim, far_bright};
    for (auto const& ls : {ab, ba}) {
        auto const b = packLocalLights(ls, k_origin, 1, false);
        EXPECT_EQ(keptCount(b), 1);
        EXPECT_FLOAT_EQ(b.color[0][0], 0.5f);
    }
}

TEST(PackLocalLightsTest, LimitAboveMaxKeepsMaxOf129) {
    std::vector<LocalLight> ls;
    for (int i = 0; i < 129; ++i) ls.push_back(light({i * 100.0, 0.0, 0.0}, 1000.0, k_orange));
    EXPECT_EQ(keptCount(packLocalLights(ls, k_origin, 500, false)),
              static_cast<int>(k_max_local_lights));
}

TEST(PackLocalLightsTest, InvalidLightsTakeNoSlotAndDoNotEndTheList) {
    double const nan = std::numeric_limits<double>::quiet_NaN();
    std::vector<LocalLight> const ls{
        light({1.0, 0.0, 0.0}, 1000.0, k_orange), light({2.0, 0.0, 0.0}, 0.0, k_orange),
        light({3.0, 0.0, 0.0}, -5.0, k_orange),   light({4.0, 0.0, 0.0}, 1000.0, k_black),
        light({nan, 0.0, 0.0}, 1000.0, k_orange), light({6.0, 0.0, 0.0}, 1000.0, k_orange)};
    auto const b = packLocalLights(ls, k_origin, 8, false);
    EXPECT_EQ(keptCount(b), 2);
    EXPECT_FLOAT_EQ(b.position_radius[0][0], 1.0f);
    EXPECT_FLOAT_EQ(b.position_radius[1][0], 6.0f);
    EXPECT_EQ(b.position_radius[2][3], 0.0f);
}

// localLightAt

TEST(LocalLightAtTest, AllZeroBlockGivesZero) {
    LocalLightFragUniforms const b{};
    auto const c = localLightAt(b, k_origin, k_up, k_camera_above);
    for (float v : c) EXPECT_EQ(v, 0.0f);
}

TEST(LocalLightAtTest, LightAboveAFloorPointByDistance) {
    std::array<float, 3> const col{1.0f, 0.5f, 0.25f};
    auto at = [&](double h) {
        return localLightAt(oneLight(light({0.0, 0.0, h}, 1000.0, col)), k_origin, k_up,
                            k_camera_above);
    };
    EXPECT_GT(at(999.0)[0], 0.0f);
    EXPECT_EQ(at(1000.0)[0], 0.0f);
    EXPECT_EQ(at(1500.0)[0], 0.0f);
    auto const full = at(0.0);
    for (int k = 0; k < 3; ++k) EXPECT_FLOAT_EQ(full[k], col[k]);
    auto const half = at(500.0);
    for (int k = 0; k < 3; ++k) EXPECT_NEAR(half[k], col[k] * 0.75f * 0.75f, 1e-5f);
}

TEST(LocalLightAtTest, InPlaneLightGivesHalfAndBehindGivesZero) {
    std::array<float, 3> const col{1.0f, 1.0f, 1.0f};
    auto const above = localLightAt(oneLight(light({0.0, 0.0, 400.0}, 1000.0, col)), k_origin, k_up,
                                    k_camera_above);
    auto const side = localLightAt(oneLight(light({400.0, 0.0, 0.0}, 1000.0, col)), k_origin, k_up,
                                   k_camera_above);
    auto const behind = localLightAt(oneLight(light({0.0, 0.0, -400.0}, 1000.0, col)), k_origin,
                                     k_up, k_camera_above);
    EXPECT_GT(above[0], 0.0f);
    EXPECT_NEAR(side[0], above[0] * 0.5f, 1e-5f);
    EXPECT_NEAR(behind[0], 0.0f, 1e-6f);
}

TEST(LocalLightAtTest, NegatedNormalIsUnchangedAndCameraSideSelectsTheLitSide) {
    auto const b = oneLight(light({100.0, 0.0, 400.0}, 1000.0, {1.0f, 1.0f, 1.0f}));
    Vec3d const down{0.0, 0.0, -1.0};
    auto const n_up = localLightAt(b, k_origin, k_up, k_camera_above);
    auto const n_down = localLightAt(b, k_origin, down, k_camera_above);
    for (int k = 0; k < 3; ++k) EXPECT_FLOAT_EQ(n_up[k], n_down[k]);
    Vec3d const camera_below{0.0, 0.0, -10000.0};
    auto const from_below = localLightAt(b, k_origin, k_up, camera_below);
    EXPECT_GT(n_up[0], from_below[0]);
    // Mirror the light: now the side below is lit for the camera below.
    auto const b2 = oneLight(light({100.0, 0.0, -400.0}, 1000.0, {1.0f, 1.0f, 1.0f}));
    EXPECT_GT(localLightAt(b2, k_origin, k_up, camera_below)[0],
              localLightAt(b2, k_origin, k_up, k_camera_above)[0]);
}

TEST(LocalLightAtTest, TwoLightsAddAndEntryAfterZeroRadiusIsIgnored) {
    LocalLight const r = light({0.0, 0.0, 300.0}, 1000.0, {1.0f, 0.0f, 0.0f});
    LocalLight const g = light({0.0, 0.0, 500.0}, 1000.0, {0.0f, 1.0f, 0.5f});
    auto const cr = localLightAt(oneLight(r), k_origin, k_up, k_camera_above);
    auto const cg = localLightAt(oneLight(g), k_origin, k_up, k_camera_above);
    LocalLightFragUniforms both = oneLight(r);
    auto const gb = oneLight(g);
    std::copy(std::begin(gb.position_radius[0]), std::end(gb.position_radius[0]),
              both.position_radius[1]);
    std::copy(std::begin(gb.color[0]), std::end(gb.color[0]), both.color[1]);
    auto const sum = localLightAt(both, k_origin, k_up, k_camera_above);
    for (int k = 0; k < 3; ++k) EXPECT_NEAR(sum[k], cr[k] + cg[k], 1e-5f);

    LocalLightFragUniforms gap = oneLight(r);
    std::copy(std::begin(gb.position_radius[0]), std::end(gb.position_radius[0]),
              gap.position_radius[2]);
    std::copy(std::begin(gb.color[0]), std::end(gb.color[0]), gap.color[2]);
    auto const cut = localLightAt(gap, k_origin, k_up, k_camera_above);
    for (int k = 0; k < 3; ++k) EXPECT_FLOAT_EQ(cut[k], cr[k]);
}

TEST(LocalLightAtTest, PackedSingleLightRoundTrips) {
    LocalLight const l = light({200.0, -100.0, 600.0}, 1500.0, {0.7f, 0.3f, 1.2f});
    std::vector<LocalLight> const ls{l};
    Vec3d const p{50.0, 25.0, 0.0};
    auto const packed =
        localLightAt(packLocalLights(ls, k_camera_above, 1, false), p, k_up, k_camera_above);
    auto const direct = localLightAt(oneLight(l), p, k_up, k_camera_above);
    for (int k = 0; k < 3; ++k) EXPECT_FLOAT_EQ(packed[k], direct[k]);
    EXPECT_GT(packed[0], 0.0f);
}

// testLightCount / testLightGrid

TEST(TestLightCountTest, AcceptsWholeDecimalsInRange) {
    EXPECT_EQ(testLightCount(nullptr), 0);
    EXPECT_EQ(testLightCount(""), 0);
    EXPECT_EQ(testLightCount("0"), 0);
    EXPECT_EQ(testLightCount("1"), 1);
    EXPECT_EQ(testLightCount("128"), 128);
}

TEST(TestLightCountTest, RejectsEverythingElse) {
    for (char const* v : {"129", "-1", "+3", "12a", " 5"}) EXPECT_EQ(testLightCount(v), 0) << v;
}

TEST(TestLightGridTest, CountIsClamped) {
    EXPECT_TRUE(testLightGrid(0, k_origin).empty());
    EXPECT_TRUE(testLightGrid(-4, k_origin).empty());
    EXPECT_EQ(testLightGrid(1, k_origin).size(), 1u);
    EXPECT_EQ(testLightGrid(128, k_origin).size(), k_max_local_lights);
    EXPECT_EQ(testLightGrid(200, k_origin).size(), k_max_local_lights);
}

TEST(TestLightGridTest, HorizontalBoundingBoxIsCentredOnTheCentreForEveryCount) {
    Vec3d const centre{1000.0, -2000.0, 300.0};
    for (int n : {1, 2, 13, 25, 32, 128}) {
        auto const grid = testLightGrid(n, centre);
        ASSERT_EQ(grid.size(), static_cast<std::size_t>(n));
        double min_x = grid[0].position_mm.x, max_x = min_x;
        double min_y = grid[0].position_mm.y, max_y = min_y;
        for (auto const& l : grid) {
            min_x = std::min(min_x, l.position_mm.x);
            max_x = std::max(max_x, l.position_mm.x);
            min_y = std::min(min_y, l.position_mm.y);
            max_y = std::max(max_y, l.position_mm.y);
        }
        EXPECT_NEAR((min_x + max_x) / 2.0, centre.x, 1e-6) << n;
        EXPECT_NEAR((min_y + max_y) / 2.0, centre.y, 1e-6) << n;
    }
}

TEST(TestLightGridTest, RowsFillInOrderAndEachRowIsCentredAtTheSpacing) {
    Vec3d const centre{0.0, 0.0, 0.0};
    int const side = k_test_light_side;
    for (int n : {1, 13, 32, 128}) {
        auto const grid = testLightGrid(n, centre);
        int const rows = (n + side - 1) / side;
        std::set<double> row_ys;
        for (int r = 0; r < rows; ++r) {
            int const first = r * side;
            int const w = std::min(side, n - first);
            double sum_x = 0.0;
            for (int c = 0; c < w; ++c) {
                auto const& l = grid[static_cast<std::size_t>(first + c)];
                sum_x += l.position_mm.x;
                EXPECT_DOUBLE_EQ(l.position_mm.y,
                                 grid[static_cast<std::size_t>(first)].position_mm.y);
                EXPECT_DOUBLE_EQ(l.position_mm.z, centre.z + k_test_light_height_mm);
                if (c > 0) {
                    EXPECT_NEAR(l.position_mm.x -
                                    grid[static_cast<std::size_t>(first + c - 1)].position_mm.x,
                                k_test_light_spacing_mm, 1e-6);
                }
            }
            EXPECT_NEAR(sum_x / w, centre.x, 1e-6) << "n " << n << " row " << r;
            row_ys.insert(grid[static_cast<std::size_t>(first)].position_mm.y);
            if (r > 0) {
                EXPECT_NEAR(grid[static_cast<std::size_t>(first)].position_mm.y -
                                grid[static_cast<std::size_t>(first - side)].position_mm.y,
                            k_test_light_spacing_mm, 1e-6);
            }
        }
        EXPECT_EQ(row_ys.size(), static_cast<std::size_t>(rows)) << n;
    }
}

TEST(TestLightGridTest, PositionsAreDistinctAndAllSurvivePacking) {
    auto const grid = testLightGrid(128, k_origin);
    std::set<std::tuple<double, double, double>> seen;
    for (auto const& l : grid) seen.insert({l.position_mm.x, l.position_mm.y, l.position_mm.z});
    EXPECT_EQ(seen.size(), grid.size());
    EXPECT_EQ(keptCount(packLocalLights(grid, k_origin, 128, false)), 128);
}

TEST(TestLightGridTest, CentreShiftsEveryPositionByTheSameVector) {
    Vec3d const shift{1000.0, -2000.0, 500.0};
    auto const a = testLightGrid(40, k_origin);
    auto const b = testLightGrid(40, shift);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_DOUBLE_EQ(b[i].position_mm.x - a[i].position_mm.x, shift.x);
        EXPECT_DOUBLE_EQ(b[i].position_mm.y - a[i].position_mm.y, shift.y);
        EXPECT_DOUBLE_EQ(b[i].position_mm.z - a[i].position_mm.z, shift.z);
    }
}

TEST(FrameSceneLocalLightsTest, DefaultsToTheNamedDefault) {
    EXPECT_EQ(FrameScene{}.local_lights, k_local_lights_default);
}

// Smoke: one blast and three rounds, packed with limit 2 for a camera at the blast.
TEST(LocalLightsSmokeTest, BlastAndRoundsLightTheFloorUnderTheBlastOnly) {
    Vec3d const blast{0.0, 0.0, 500.0};
    std::vector<LocalLight> ls;
    if (auto l = explosionLight(blast, k_orange, 1000.0, 0.1f)) ls.push_back(*l);
    for (double x : {3000.0, 6000.0, 9000.0}) {
        if (auto l = projectileLight({x, 0.0, 800.0}, {0.2f, 0.6f, 1.0f}, 40.0, 1.0f)) {
            ls.push_back(*l);
        }
    }
    ASSERT_EQ(ls.size(), 4u);
    auto const block = packLocalLights(ls, blast, 2, false);
    EXPECT_EQ(keptCount(block), 2);
    EXPECT_GT(localLightAt(block, {0.0, 0.0, 0.0}, k_up, blast)[0], 0.0f);
    double reach = 0.0;
    for (auto const& l : ls) reach = std::max(reach, std::abs(l.position_mm.x) + l.radius_mm);
    auto const far = localLightAt(block, {reach + 1000.0, reach + 1000.0, 0.0}, k_up, blast);
    for (float v : far) EXPECT_EQ(v, 0.0f);
}

// Smoke: four firing pods 1 m above a floor light the floor under them, not beyond the radius.
TEST(LocalLightsSmokeTest, ThrusterLightLightsTheFloorUnderThePodsOnly) {
    std::array<float, 3> const rgb{0.2f, 0.6f, 1.0f};
    std::vector<Vec3d> const ps{{-200.0, -200.0, 1000.0},
                                {200.0, -200.0, 1000.0},
                                {-200.0, 200.0, 1000.0},
                                {200.0, 200.0, 1000.0}};
    auto const l = thrusterLight(ps, rgb, false);
    ASSERT_TRUE(l.has_value());
    std::vector<LocalLight> const ls{*l};
    Vec3d const camera{0.0, -3000.0, 4000.0};
    auto const block = packLocalLights(ls, camera, k_local_lights_default, false);
    auto const under = localLightAt(block, {0.0, 0.0, 0.0}, k_up, camera);
    EXPECT_GT(under[2], 0.0f);
    EXPECT_NEAR(under[0] / under[2], rgb[0] / rgb[2], 1e-4);
    EXPECT_NEAR(under[1] / under[2], rgb[1] / rgb[2], 1e-4);
    auto const far =
        localLightAt(block, {k_thruster_light_radius_mm + 1000.0, 0.0, 0.0}, k_up, camera);
    for (float v : far) EXPECT_EQ(v, 0.0f);
}

}  // namespace
}  // namespace unbound::render
