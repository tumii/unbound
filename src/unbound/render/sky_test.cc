/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/sky.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>

#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound::render {
namespace {

GameMap withSky(LayerRgba const& sky) {
    GameMap map;
    map.sky_color = sky;
    return map;
}

TEST(SkyTest, AMapWithASkyColourIsClearedToIt) {
    LayerRgba const sky{0.25f, 0.5f, 0.75f, 1.0f};
    SDL_FColor const clear = skyClearColor(withSky(sky));
    EXPECT_FLOAT_EQ(clear.r, sky.r);
    EXPECT_FLOAT_EQ(clear.g, sky.g);
    EXPECT_FLOAT_EQ(clear.b, sky.b);
    EXPECT_FLOAT_EQ(clear.a, sky.a);
}

GameMap withStars(float stars) {
    GameMap map;
    map.skybox.stars = stars;
    return map;
}

GameMap withSkyAndStars(float stars) {
    GameMap map = withSky(LayerRgba{0.1f, 0.1f, 0.1f, 1.0f});
    map.skybox.stars = stars;
    return map;
}

TEST(SkyTest, AMapWithASkyColourDrawsNoStarsOrSkyboxEvenWithStarsOn) {
    GameMap const map = withSkyAndStars(1.0f);
    EXPECT_FALSE(drawsStars(map));
    EXPECT_FALSE(drawsSkybox(map));
}

TEST(SkyTest, AMapWithASkyColourAndStarsOffDrawsNoStarsOrSkybox) {
    GameMap const map = withSkyAndStars(0.0f);
    EXPECT_FALSE(drawsStars(map));
    EXPECT_FALSE(drawsSkybox(map));
}

TEST(SkyTest, AMapWithoutASkyColourDrawsStarsAndSkybox) {
    GameMap const map = withStars(1.0f);
    EXPECT_TRUE(drawsStars(map));
    EXPECT_TRUE(drawsSkybox(map));
}

TEST(SkyTest, AMapWithStarsOffDrawsTheSkyboxButNoStars) {
    GameMap const map = withStars(0.0f);
    EXPECT_FALSE(drawsStars(map));
    EXPECT_TRUE(drawsSkybox(map));
}

TEST(SkyTest, ADefaultMapDrawsStars) { EXPECT_TRUE(drawsStars(GameMap{})); }

TEST(SkyTest, DrawsStarsDoesNotDependOnFaceSize) {
    GameMap without = withStars(1.0f);
    without.skybox.face_size = 0;
    GameMap with = withStars(1.0f);
    with.skybox.face_size = 4;
    with.skybox.rgba.assign(6u * 4u * 4u * 4u, 128);
    EXPECT_TRUE(drawsStars(without));
    EXPECT_TRUE(drawsStars(with));
    without.skybox.stars = 0.0f;
    with.skybox.stars = 0.0f;
    EXPECT_FALSE(drawsStars(without));
    EXPECT_FALSE(drawsStars(with));
}

TEST(SkyTest, DrawsStarsAtEveryPositiveLevelAndNoneAtZero) {
    struct Case {
        float level;
        bool draws;
    };
    for (Case const& c : {Case{0.0f, false}, Case{0.01f, true}, Case{1.0f, true}}) {
        EXPECT_EQ(drawsStars(withStars(c.level)), c.draws) << c.level;
        EXPECT_FALSE(drawsStars(withSkyAndStars(c.level))) << c.level;
    }
}

// --- starLevel ----------------------------------------------------------------------

TEST(StarLevelTest, ALevelInsideTheRangeIsKept) {
    EXPECT_FLOAT_EQ(starLevel(withStars(0.0f)), 0.0f);
    EXPECT_FLOAT_EQ(starLevel(withStars(1.0f)), 1.0f);
    EXPECT_FLOAT_EQ(starLevel(withStars(0.4f)), 0.4f);
}

TEST(StarLevelTest, ALevelJustAboveZeroIsKeptAndPositive) {
    float const tiny = std::nextafter(0.0f, 1.0f);
    EXPECT_EQ(starLevel(withStars(tiny)), tiny);
    EXPECT_GT(starLevel(withStars(tiny)), 0.0f);
}

TEST(StarLevelTest, ALevelOutsideTheRangeIsClamped) {
    EXPECT_FLOAT_EQ(starLevel(withStars(-0.5f)), 0.0f);
    EXPECT_FLOAT_EQ(starLevel(withStars(2.5f)), 1.0f);
}

TEST(StarLevelTest, NaNGivesZero) { EXPECT_FLOAT_EQ(starLevel(withStars(std::nanf(""))), 0.0f); }

TEST(StarLevelTest, ASkyColourGivesZeroWhateverTheStars) {
    EXPECT_FLOAT_EQ(starLevel(withSkyAndStars(1.0f)), 0.0f);
    EXPECT_FLOAT_EQ(starLevel(withSkyAndStars(0.4f)), 0.0f);
}

TEST(StarLevelTest, IndependentOfFacesAndSun) {
    for (float const stars : {0.0f, 0.4f, 1.0f}) {
        GameMap plain = withStars(stars);
        plain.skybox.face_size = 0;
        plain.skybox.sun.reset();
        GameMap faces = withStars(stars);
        faces.skybox.face_size = 4;
        faces.skybox.rgba.assign(6u * 4u * 4u * 4u, 128);
        GameMap faces_and_sun = faces;
        faces_and_sun.skybox.sun = SkySun{0.3, 0.4, 0.01};
        GameMap sun_only = plain;
        sun_only.skybox.sun = SkySun{0.3, 0.4, 0.01};
        float const expected = starLevel(plain);
        EXPECT_EQ(starLevel(faces), expected) << stars;
        EXPECT_EQ(starLevel(faces_and_sun), expected) << stars;
        EXPECT_EQ(starLevel(sun_only), expected) << stars;
    }
}

TEST(StarLevelTest, DrawsStarsIsExactlyAPositiveLevel) {
    std::array<GameMap, 9> maps{withStars(0.0f),          withStars(std::nextafter(0.0f, 1.0f)),
                                withStars(0.4f),          withStars(1.0f),
                                withStars(-0.5f),         withStars(2.5f),
                                withStars(std::nanf("")), withSkyAndStars(1.0f),
                                withSkyAndStars(0.4f)};
    maps[3].skybox.face_size = 4;
    maps[3].skybox.rgba.assign(6u * 4u * 4u * 4u, 128);
    maps[3].skybox.sun = SkySun{0.3, 0.4, 0.01};
    for (GameMap const& map : maps) {
        EXPECT_EQ(drawsStars(map), starLevel(map) > 0.0f) << map.skybox.stars;
    }
}

// The path the 3D frame takes: a map as built, its stars level edited, then a sky colour set.
TEST(StarLevelTest, SmokeDefaultMapThenDuskLevelThenSkyColour) {
    GameMap map;
    EXPECT_FLOAT_EQ(starLevel(map), 1.0f);
    EXPECT_TRUE(drawsStars(map));
    map.skybox.stars = 0.4f;
    EXPECT_FLOAT_EQ(starLevel(map), 0.4f);
    EXPECT_TRUE(drawsStars(map));
    map.sky_color = LayerRgba{0.1f, 0.1f, 0.1f, 1.0f};
    EXPECT_FLOAT_EQ(starLevel(map), 0.0f);
    EXPECT_FALSE(drawsStars(map));
}

// Without a sky colour the clear colour is one fixed default, whatever else the map carries.
TEST(SkyTest, AMapWithoutASkyColourKeepsOneDefaultClearColour) {
    GameMap other;
    other.width_m = 300.0;
    other.depth_m = 200.0;
    SDL_FColor const a = skyClearColor(GameMap{});
    SDL_FColor const b = skyClearColor(other);
    EXPECT_FLOAT_EQ(a.r, b.r);
    EXPECT_FLOAT_EQ(a.g, b.g);
    EXPECT_FLOAT_EQ(a.b, b.b);
    EXPECT_FLOAT_EQ(a.a, b.a);
    SDL_FColor const set = skyClearColor(withSky(LayerRgba{0.9f, 0.0f, 0.0f, 1.0f}));
    EXPECT_NE(a.r, set.r);
}

// --- sunDisc ------------------------------------------------------------------------

constexpr double k_sun_pi = 3.14159265358979323846;

GameMap withSunAndFaces(SkySun const& sun) {
    GameMap map;
    map.skybox.face_size = 4;
    map.skybox.rgba.assign(6u * 4u * 4u * 4u, 128);
    map.skybox.sun = sun;
    return map;
}

void expectDirection(SunDisc const& disc, double x, double y, double z) {
    EXPECT_NEAR(disc.direction[0], x, 1e-6);
    EXPECT_NEAR(disc.direction[1], y, 1e-6);
    EXPECT_NEAR(disc.direction[2], z, 1e-6);
}

TEST(SunDiscTest, EmptyWithASkyColour) {
    GameMap map = withSunAndFaces(SkySun{0.3, 0.4, 0.01});
    map.sky_color = LayerRgba{0.1f, 0.2f, 0.3f, 1.0f};
    EXPECT_FALSE(sunDisc(map).has_value());
}

TEST(SunDiscTest, EmptyWithoutASun) {
    GameMap map = withSunAndFaces(SkySun{});
    map.skybox.sun.reset();
    EXPECT_FALSE(sunDisc(map).has_value());
}

TEST(SunDiscTest, EmptyWithoutFaces) {
    GameMap map;
    map.skybox.sun = SkySun{0.3, 0.4, 0.01};
    EXPECT_FALSE(sunDisc(map).has_value());
}

TEST(SunDiscTest, AzimuthZeroElevationZeroPointsAlongPlusX) {
    auto const disc = sunDisc(withSunAndFaces(SkySun{0.0, 0.0, 0.01}));
    ASSERT_TRUE(disc.has_value());
    expectDirection(*disc, 1.0, 0.0, 0.0);
}

TEST(SunDiscTest, AzimuthQuarterTurnPointsAlongPlusY) {
    auto const disc = sunDisc(withSunAndFaces(SkySun{k_sun_pi / 2, 0.0, 0.01}));
    ASSERT_TRUE(disc.has_value());
    expectDirection(*disc, 0.0, 1.0, 0.0);
}

TEST(SunDiscTest, ElevationQuarterTurnPointsAlongPlusZ) {
    for (double const azimuth : {0.0, 1.0, -2.5}) {
        auto const disc = sunDisc(withSunAndFaces(SkySun{azimuth, k_sun_pi / 2, 0.01}));
        ASSERT_TRUE(disc.has_value());
        expectDirection(*disc, 0.0, 0.0, 1.0);
    }
}

TEST(SunDiscTest, AGeneralDirectionFollowsTheFormulaAndHasUnitLength) {
    double const a = 2.3;
    double const e = 0.7;
    auto const disc = sunDisc(withSunAndFaces(SkySun{a, e, 0.02}));
    ASSERT_TRUE(disc.has_value());
    expectDirection(*disc, std::cos(e) * std::cos(a), std::cos(e) * std::sin(a), std::sin(e));
    double const len = std::sqrt(double{disc->direction[0]} * disc->direction[0] +
                                 double{disc->direction[1]} * disc->direction[1] +
                                 double{disc->direction[2]} * disc->direction[2]);
    EXPECT_NEAR(len, 1.0, 1e-6);
}

TEST(SunDiscTest, SinRadiusIsSinOfHalfTheDiameter) {
    for (double const diameter : {0.0092, 0.05, 0.17}) {
        auto const disc = sunDisc(withSunAndFaces(SkySun{0.0, 0.5, diameter}));
        ASSERT_TRUE(disc.has_value());
        EXPECT_NEAR(disc->sin_radius, std::sin(diameter / 2.0), 1e-6) << diameter;
    }
}

TEST(SunDiscTest, ColourIsTheSunColourWithStarsOnOrOff) {
    for (float const stars : {1.0f, 0.0f}) {
        GameMap map = withSunAndFaces(SkySun{0.0, 0.5, 0.01});
        map.skybox.stars = stars;
        auto const disc = sunDisc(map);
        ASSERT_TRUE(disc.has_value()) << stars;
        EXPECT_EQ(disc->color, k_default_sun_color);
    }
}

TEST(SunDiscTest, EmptyWithAZeroDiameter) {
    EXPECT_FALSE(sunDisc(withSunAndFaces(SkySun{0.3, 0.4, 0.0})).has_value());
}

TEST(SunDiscTest, ColourIsTheSunsOwnColourWhateverItsIntensityAndAmbient) {
    std::array<float, 3> const pale{0.8f, 0.85f, 0.95f};
    for (float const intensity : {0.0f, 1.0f, 3.5f}) {
        for (float const ambient : {0.0f, 1.0f, 2.25f}) {
            SkySun sun{0.0, 0.5, 0.02};
            sun.color = pale;
            sun.intensity = intensity;
            sun.ambient = ambient;
            auto const disc = sunDisc(withSunAndFaces(sun));
            ASSERT_TRUE(disc.has_value()) << intensity << " " << ambient;
            EXPECT_EQ(disc->color, pale) << intensity << " " << ambient;
        }
    }
}

// --- sunDirection -------------------------------------------------------------------

std::array<float, 3> sunDir(double azimuth, double elevation) {
    return sunDirection(SkySun{azimuth, elevation, 0.01});
}

double lengthOf(std::array<float, 3> const& v) {
    return std::sqrt(double{v[0]} * v[0] + double{v[1]} * v[1] + double{v[2]} * v[2]);
}

TEST(SunDirectionTest, ElevationZeroIsHorizontalAndUnit) {
    for (double const azimuth : {0.0, 1.0, -2.5}) {
        auto const d = sunDir(azimuth, 0.0);
        EXPECT_NEAR(d[2], 0.0, 1e-6) << azimuth;
        EXPECT_NEAR(lengthOf(d), 1.0, 1e-6) << azimuth;
    }
}

TEST(SunDirectionTest, ElevationQuarterTurnPointsStraightUp) {
    for (double const azimuth : {0.0, 1.0, -2.5}) {
        auto const d = sunDir(azimuth, k_sun_pi / 2);
        EXPECT_NEAR(d[0], 0.0, 1e-6) << azimuth;
        EXPECT_NEAR(d[1], 0.0, 1e-6) << azimuth;
        EXPECT_NEAR(d[2], 1.0, 1e-6) << azimuth;
    }
}

TEST(SunDirectionTest, XAndYFollowCosAndSinOfTheAzimuthAtEveryElevation) {
    for (double const e : {0.0, 0.7, k_sun_pi / 2}) {
        for (double const a : {0.0, k_sun_pi / 2, k_sun_pi, -1.2}) {
            auto const d = sunDir(a, e);
            EXPECT_NEAR(d[0], std::cos(e) * std::cos(a), 1e-6) << a << " " << e;
            EXPECT_NEAR(d[1], std::cos(e) * std::sin(a), 1e-6) << a << " " << e;
            EXPECT_NEAR(d[2], std::sin(e), 1e-6) << a << " " << e;
            EXPECT_NEAR(lengthOf(d), 1.0, 1e-6) << a << " " << e;
        }
    }
}

TEST(SunDirectionTest, EqualsTheSunDiscDirectionOfAMapWithFacesAndASun) {
    SkySun const sun{2.3, 0.7, 0.02};
    auto const disc = sunDisc(withSunAndFaces(sun));
    ASSERT_TRUE(disc.has_value());
    EXPECT_EQ(disc->direction, sunDirection(sun));
}

}  // namespace
}  // namespace unbound::render
