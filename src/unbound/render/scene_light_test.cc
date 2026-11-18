#include "src/unbound/render/scene_light.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "src/unbound/render/sky.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound::render {
namespace {

using Rgb = std::array<float, 3>;

GameMap withFaces(GameMap map) {
    map.skybox.face_size = 4;
    map.skybox.rgba.assign(6u * 4u * 4u * 4u, 128);
    return map;
}

GameMap withSun(SkySun const& sun, bool stars = true, bool faces = false) {
    GameMap map;
    map.skybox.stars = stars ? 1.0f : 0.0f;
    map.skybox.sun = sun;
    return faces ? withFaces(map) : map;
}

GameMap withStars(bool stars, bool faces = false) {
    GameMap map;
    map.skybox.stars = stars ? 1.0f : 0.0f;
    return faces ? withFaces(map) : map;
}

GameMap withSkyColour(GameMap map) {
    map.sky_color = LayerRgba{0.2f, 0.3f, 0.4f, 1.0f};
    return map;
}

SkySun const k_sun{0.6, 0.7, 0.01};

Rgb scaled(Rgb const& v, float s) { return {v[0] * s, v[1] * s, v[2] * s}; }

float peak(Rgb const& v) { return std::max({v[0], v[1], v[2]}); }

void expectRgbNear(Rgb const& a, Rgb const& b, char const* what) {
    for (int c = 0; c < 3; ++c) EXPECT_NEAR(a[c], b[c], 1e-6) << what << " channel " << c;
}

void expectLightEq(SceneLight const& a, SceneLight const& b) {
    EXPECT_EQ(a.direction, b.direction);
    EXPECT_EQ(a.key, b.key);
    EXPECT_EQ(a.ambient, b.ambient);
}

double dot(Rgb const& a, Rgb const& b) {
    return double{a[0]} * b[0] + double{a[1]} * b[1] + double{a[2]} * b[2];
}

// --- k_default_light_direction ----------------------------------------------------

TEST(DefaultLightDirectionTest, IsUnitAndParallelToTheShaderDirection) {
    Rgb const d = k_default_light_direction;
    EXPECT_NEAR(std::sqrt(dot(d, d)), 1.0, 1e-6);
    Rgb const raw{0.4f, 0.5f, 0.75f};
    EXPECT_NEAR(dot(d, raw) / std::sqrt(dot(raw, raw)), 1.0, 1e-6);
}

// --- skyLightKind ---------------------------------------------------------------

TEST(SkyLightKindTest, OverviewIsNeutralWithASunStarsOrASkyColour) {
    EXPECT_EQ(skyLightKind(withSun(k_sun, true, true), true), SkyLightKind::k_neutral);
    EXPECT_EQ(skyLightKind(withStars(true), true), SkyLightKind::k_neutral);
    EXPECT_EQ(skyLightKind(withStars(false), true), SkyLightKind::k_neutral);
    EXPECT_EQ(skyLightKind(withSkyColour(GameMap{}), true), SkyLightKind::k_neutral);
}

TEST(SkyLightKindTest, ASkyColourIsNeutralEvenWithASun) {
    EXPECT_EQ(skyLightKind(withSkyColour(withSun(k_sun, true, true)), false),
              SkyLightKind::k_neutral);
    EXPECT_EQ(skyLightKind(withSkyColour(withSun(k_sun, false, false)), false),
              SkyLightKind::k_neutral);
    EXPECT_EQ(skyLightKind(withSkyColour(withStars(true)), false), SkyLightKind::k_neutral);
}

TEST(SkyLightKindTest, ASunIsSunWithOrWithoutFacesAndStars) {
    for (bool const faces : {false, true})
        for (bool const stars : {false, true})
            EXPECT_EQ(skyLightKind(withSun(k_sun, stars, faces), false), SkyLightKind::k_sun)
                << "faces " << faces << " stars " << stars;
}

TEST(SkyLightKindTest, NoSunWithStarsIsMoonWithOrWithoutFaces) {
    EXPECT_EQ(skyLightKind(withStars(true, false), false), SkyLightKind::k_moon);
    EXPECT_EQ(skyLightKind(withStars(true, true), false), SkyLightKind::k_moon);
}

TEST(SkyLightKindTest, NoSunWithStarsOffIsOvercast) {
    EXPECT_EQ(skyLightKind(withStars(false, false), false), SkyLightKind::k_overcast);
    EXPECT_EQ(skyLightKind(withStars(false, true), false), SkyLightKind::k_overcast);
}

TEST(SkyLightKindTest, ADefaultMapIsMoon) {
    EXPECT_EQ(skyLightKind(GameMap{}, false), SkyLightKind::k_moon);
}

// --- sceneLight -----------------------------------------------------------------

TEST(SceneLightTest, NeutralAndOvercastAreTheNeutralLight) {
    expectLightEq(sceneLight(withSun(k_sun, true, true), true), k_neutral_scene_light);
    expectLightEq(sceneLight(withSkyColour(withSun(k_sun)), false), k_neutral_scene_light);
    expectLightEq(sceneLight(withStars(false), false), k_neutral_scene_light);
}

TEST(SceneLightTest, TheNeutralLightIsADefaultSceneLight) {
    expectLightEq(k_neutral_scene_light, SceneLight{});
    EXPECT_EQ(k_neutral_scene_light.direction, k_default_light_direction);
    EXPECT_EQ(k_neutral_scene_light.key, (Rgb{1.0f, 1.0f, 1.0f}));
    EXPECT_EQ(k_neutral_scene_light.ambient, (Rgb{1.0f, 1.0f, 1.0f}));
}

TEST(SceneLightTest, SunTakesItsDirectionAndColoursFromTheSunTables) {
    for (bool const faces : {false, true}) {
        SceneLight const l = sceneLight(withSun(k_sun, true, faces), false);
        expectRgbNear(l.direction, sunDirection(k_sun), "direction");
        expectRgbNear(l.key, scaled(k_default_sun_color, k_sun_key_level), "key");
        expectRgbNear(l.ambient, scaled(k_sun_ambient_tint, k_sun_ambient_level), "ambient");
    }
}

TEST(SceneLightTest, TheSunsKeyHasTheChannelRatiosOfItsColour) {
    for (Rgb const& colour :
         {Rgb{0.4f, 0.8f, 0.6f}, Rgb{1.0f, 0.5f, 0.25f}, Rgb{0.9f, 0.9f, 1.0f}}) {
        SkySun sun = k_sun;
        sun.color = colour;
        SceneLight const l = sceneLight(withSun(sun), false);
        ASSERT_GT(l.key[0], 0.0f);
        for (int c = 1; c < 3; ++c)
            EXPECT_NEAR(l.key[c] / l.key[0], colour[c] / colour[0], 1e-5) << "channel " << c;
    }
}

TEST(SceneLightTest, ASunWithTheDefaultColourLightsLikeADefaultSunAtThatPosition) {
    SkySun sun{0.6, 0.7, 0.05};
    sun.color = k_default_sun_color;
    SkySun plain;
    plain.azimuth_rad = sun.azimuth_rad;
    plain.elevation_rad = sun.elevation_rad;
    for (bool const faces : {false, true})
        expectLightEq(sceneLight(withSun(sun, true, faces), false),
                      sceneLight(withSun(plain, true, faces), false));
}

TEST(SceneLightTest, TwoSunAzimuthsGiveDifferentDirectionsAndEqualColours) {
    SceneLight const a = sceneLight(withSun(SkySun{0.3, 0.7, 0.01}), false);
    SceneLight const b = sceneLight(withSun(SkySun{2.1, 0.7, 0.01}), false);
    EXPECT_NE(a.direction, b.direction);
    EXPECT_EQ(a.key, b.key);
    EXPECT_EQ(a.ambient, b.ambient);
}

TEST(SceneLightTest, SunAmbientIsBelowNeutralAndItsKeyPeaksAboveOne) {
    SceneLight const l = sceneLight(withSun(k_sun), false);
    for (int c = 0; c < 3; ++c) EXPECT_LT(l.ambient[c], 1.0f) << c;
    EXPECT_GT(peak(l.key), 1.0f);
}

TEST(SceneLightTest, MoonKeepsTheDefaultDirectionAndTakesTheMoonTint) {
    for (bool const faces : {false, true}) {
        SceneLight const l = sceneLight(withStars(true, faces), false);
        EXPECT_EQ(l.direction, k_default_light_direction);
        expectRgbNear(l.key, scaled(k_moon_tint, k_moon_key_level), "key");
        expectRgbNear(l.ambient, scaled(k_moon_tint, k_moon_ambient_level), "ambient");
    }
}

TEST(SceneLightTest, MoonIsBelowNeutralInEveryChannel) {
    SceneLight const l = sceneLight(GameMap{}, false);
    for (int c = 0; c < 3; ++c) {
        EXPECT_LT(l.key[c], k_neutral_scene_light.key[c]) << c;
        EXPECT_LT(l.ambient[c], k_neutral_scene_light.ambient[c]) << c;
    }
}

TEST(SceneLightTest, NoKindLiftsAnUnlitSurfaceAboveOne) {
    GameMap const maps[] = {withSun(k_sun, true, true), withSun(SkySun{-1.0, 1.5, 0.01}),
                            withStars(true), withStars(false), withSkyColour(GameMap{})};
    for (GameMap const& map : maps)
        for (bool const overview : {false, true}) {
            SceneLight const l = sceneLight(map, overview);
            EXPECT_LE(
                k_world_ambient_weight * peak(l.ambient) + k_world_diffuse_weight * peak(l.key),
                1.0f + 1e-6f)
                << static_cast<int>(skyLightKind(map, overview));
        }
}

// --- worldLightAt ---------------------------------------------------------------

Rgb ambientPart(SceneLight const& l) { return scaled(l.ambient, k_world_ambient_weight); }

SceneLight const k_tinted{Rgb{0.0f, 0.6f, 0.8f}, Rgb{1.2f, 0.9f, 0.5f}, Rgb{0.7f, 0.8f, 0.9f}};

TEST(WorldLightAtTest, NormalAlongTheDirectionGetsAmbientPlusTheFullKey) {
    Rgb const lit = worldLightAt(k_tinted, k_tinted.direction);
    for (int c = 0; c < 3; ++c)
        EXPECT_NEAR(
            lit[c],
            k_world_ambient_weight * k_tinted.ambient[c] + k_world_diffuse_weight * k_tinted.key[c],
            1e-5)
            << c;
}

TEST(WorldLightAtTest, OppositeAndPerpendicularNormalsGetTheAmbientPartAlone) {
    Rgb const& d = k_tinted.direction;
    expectRgbNear(worldLightAt(k_tinted, Rgb{-d[0], -d[1], -d[2]}), ambientPart(k_tinted),
                  "opposite");
    expectRgbNear(worldLightAt(k_tinted, Rgb{1.0f, 0.0f, 0.0f}), ambientPart(k_tinted),
                  "perpendicular");
}

TEST(WorldLightAtTest, RisesWithTheCosineToTheLight) {
    // Unit normals in the y-z plane of rising dot with the direction (0, 0.6, 0.8).
    Rgb const normals[] = {{0.0f, 1.0f, 0.0f}, {0.0f, 0.8f, 0.6f}, {0.0f, 0.6f, 0.8f}};
    Rgb prev = worldLightAt(k_tinted, Rgb{0.0f, 0.0f, -1.0f});
    for (Rgb const& n : normals) {
        Rgb const lit = worldLightAt(k_tinted, n);
        for (int c = 0; c < 3; ++c) EXPECT_GE(lit[c], prev[c]) << c;
        prev = lit;
    }
    Rgb const low = worldLightAt(k_tinted, normals[0]);
    Rgb const high = worldLightAt(k_tinted, normals[2]);
    for (int c = 0; c < 3; ++c) EXPECT_GT(high[c], low[c]) << c;
}

TEST(WorldLightAtTest, NeutralLightOnFlatGroundIsTheUnlitTerm) {
    Rgb const lit = worldLightAt(k_neutral_scene_light, Rgb{0.0f, 0.0f, 1.0f});
    for (int c = 0; c < 3; ++c)
        EXPECT_NEAR(lit[c], 0.65 + 0.35 * double{k_default_light_direction[2]}, 1e-6) << c;
}

TEST(WorldLightAtTest, AColouredKeyTintsOnlyTheKeyPart) {
    SceneLight red = k_neutral_scene_light;
    red.key = {1.0f, 0.0f, 0.0f};
    Rgb const& d = red.direction;
    Rgb const facing = worldLightAt(red, d);
    Rgb const away = worldLightAt(red, Rgb{-d[0], -d[1], -d[2]});
    expectRgbNear(away, ambientPart(k_neutral_scene_light), "away");
    EXPECT_GT(facing[0], away[0]);
    EXPECT_NEAR(facing[1], away[1], 1e-6);
    EXPECT_NEAR(facing[2], away[2], 1e-6);
}

}  // namespace
}  // namespace unbound::render
