#include "src/unbound/render/scene_light.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "src/unbound/render/entity_lighting.hpp"
#include "src/unbound/render/entity_shader_uniforms.hpp"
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

SkySun const k_sun{0.6, 0.7, 0.01};

Rgb scaled(Rgb const& v, float s) { return {v[0] * s, v[1] * s, v[2] * s}; }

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

// --- sceneLight -----------------------------------------------------------------

TEST(SceneLightTest, TheNeutralLightIsADefaultSceneLight) {
    expectLightEq(k_neutral_scene_light, SceneLight{});
    EXPECT_EQ(k_neutral_scene_light.direction, k_default_light_direction);
    EXPECT_EQ(k_neutral_scene_light.key, (Rgb{1.0f, 1.0f, 1.0f}));
    EXPECT_EQ(k_neutral_scene_light.ambient, (Rgb{1.0f, 1.0f, 1.0f}));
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

SkySun litSun() {
    SkySun sun{0.6, 0.7, 0.01};
    sun.color = {0.8f, 0.5f, 0.3f};
    sun.intensity = 0.7f;
    sun.ambient = 0.4f;
    return sun;
}

TEST(SceneLightTest, OverviewWithASunIsNeutral) {
    expectLightEq(sceneLight(withSun(litSun()), true), k_neutral_scene_light);
}

TEST(SceneLightTest, ASkyColourWithASunIsNeutral) {
    GameMap map = withSun(litSun());
    map.sky_color = LayerRgba{.r = 0.2F, .g = 0.3F, .b = 0.4F, .a = 1.0F};
    expectLightEq(sceneLight(map, false), k_neutral_scene_light);
}

TEST(SceneLightTest, NoSunIsNeutralWithAndWithoutStars) {
    for (float const stars : {0.0f, 1.0f}) {
        GameMap map;
        map.skybox.stars = stars;
        expectLightEq(sceneLight(map, false), k_neutral_scene_light);
        expectLightEq(sceneLight(withFaces(map), false), k_neutral_scene_light);
    }
}

TEST(SceneLightTest, ADefaultMapIsNeutral) {
    expectLightEq(sceneLight(GameMap{}, false), k_neutral_scene_light);
}

TEST(SceneLightTest, ASunGivesItsDirectionColourTimesIntensityAndItsAmbient) {
    SkySun const sun = litSun();
    SceneLight const l = sceneLight(withSun(sun), false);
    EXPECT_EQ(l.direction, sunDirection(sun));
    expectRgbNear(l.key, scaled(sun.color, sun.intensity), "key");
    expectRgbNear(l.ambient, Rgb{sun.ambient, sun.ambient, sun.ambient}, "ambient");
}

TEST(SceneLightTest, IgnoresDiameterFacesAndStars) {
    SkySun sun = litSun();
    SceneLight const ref = sceneLight(withSun(sun, true, false), false);
    for (double const diameter : {0.0, 0.01, 0.05}) {
        sun.diameter_rad = diameter;
        for (bool const stars : {false, true})
            for (bool const faces : {false, true})
                expectLightEq(sceneLight(withSun(sun, stars, faces), false), ref);
    }
}

TEST(SceneLightTest, IntensityZeroLeavesTheAmbientOnly) {
    SkySun sun = litSun();
    sun.intensity = 0.0f;
    SceneLight const l = sceneLight(withSun(sun), false);
    expectRgbNear(l.key, Rgb{0.0f, 0.0f, 0.0f}, "key");
    expectRgbNear(l.ambient, Rgb{sun.ambient, sun.ambient, sun.ambient}, "ambient");
}

TEST(SceneLightTest, AmbientZeroLeavesTheKeyOnly) {
    SkySun sun = litSun();
    sun.ambient = 0.0f;
    SceneLight const l = sceneLight(withSun(sun), false);
    expectRgbNear(l.ambient, Rgb{0.0f, 0.0f, 0.0f}, "ambient");
    expectRgbNear(l.key, scaled(sun.color, sun.intensity), "key");
}

TEST(SceneLightTest, LevelsAboveOneAreNotClamped) {
    SkySun sun = litSun();
    sun.color = {1.0f, 1.0f, 1.0f};
    sun.intensity = 2.5f;
    sun.ambient = 1.8f;
    SceneLight const l = sceneLight(withSun(sun), false);
    expectRgbNear(l.key, Rgb{2.5f, 2.5f, 2.5f}, "key");
    expectRgbNear(l.ambient, Rgb{1.8f, 1.8f, 1.8f}, "ambient");
}

TEST(SceneLightTest, AWhiteUnitSunDiffersFromNeutralInDirectionOnly) {
    SkySun sun{0.6, 0.7, 0.01};
    sun.color = {1.0f, 1.0f, 1.0f};
    sun.intensity = 1.0f;
    sun.ambient = 1.0f;
    SceneLight const l = sceneLight(withSun(sun), false);
    EXPECT_EQ(l.key, k_neutral_scene_light.key);
    EXPECT_EQ(l.ambient, k_neutral_scene_light.ambient);
    EXPECT_EQ(l.direction, sunDirection(sun));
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

// --- packSceneLight --------------------------------------------------------------

void expectPacked(SceneLight const& l) {
    SceneLightFragUniforms const b = packSceneLight(l);
    for (int c = 0; c < 3; ++c) {
        EXPECT_EQ(b.light_dir[c], l.direction[c]) << c;
        EXPECT_EQ(b.light_key[c], l.key[c]) << c;
        EXPECT_EQ(b.light_ambient[c], l.ambient[c]) << c;
    }
    EXPECT_EQ(b.light_dir[3], 0.0f);
    EXPECT_EQ(b.light_key[3], 0.0f);
    EXPECT_EQ(b.light_ambient[3], 0.0f);
}

static_assert(packSceneLight(k_neutral_scene_light).light_key[3] == 0.0f);

TEST(PackSceneLightTest, TheNeutralLightPacksItsFieldsWithFourthZero) {
    expectPacked(k_neutral_scene_light);
}

TEST(PackSceneLightTest, DistinctChannelsLandInTheirOwnSlots) {
    SceneLight l;
    l.direction = {0.48f, -0.6f, 0.64f};
    l.key = {0.9f, 0.4f, 1.7f};
    l.ambient = {0.2f, 0.35f, 0.05f};
    expectPacked(l);
}

// --- smoke: a map's dim bluish sun through the entity lighting -------------------

TEST(SceneLitEntitySmokeTest, ADimBluishSunDarkensTheSuitAndLeavesTheFlatSetUnchanged) {
    SkySun sun{0.6, 0.7, 0.01};
    sun.color = {0.5f, 0.6f, 0.9f};
    sun.intensity = 0.8f;
    sun.ambient = 0.6f;
    SceneLight const light = sceneLight(withSun(sun), false);
    for (int c = 0; c < 3; ++c) {
        ASSERT_LT(light.key[c], 1.0f);
        ASSERT_LT(light.ambient[c], 1.0f);
    }
    Rgb const color{0.6f, 0.5f, 0.4f};
    Rgb const normal = light.direction;
    Rgb const view{0.0f, -1.0f, 0.0f};
    Rgb const nk = k_neutral_scene_light.key;
    Rgb const na = k_neutral_scene_light.ambient;
    using render3d::entityLitColor;
    Rgb const suit = entityLitColor(render3d::k_suit_lighting, color, 0, normal, light.direction,
                                    view, light.key, light.ambient);
    Rgb const suit_neutral =
        entityLitColor(render3d::k_suit_lighting, color, 0, normal, light.direction, view, nk, na);
    Rgb const flat = entityLitColor(render3d::k_flat_entity_lighting, color, 0, normal,
                                    light.direction, view, light.key, light.ambient);
    Rgb const flat_neutral = entityLitColor(render3d::k_flat_entity_lighting, color, 0, normal,
                                            light.direction, view, nk, na);
    for (int c = 0; c < 3; ++c) {
        EXPECT_LT(suit[c], suit_neutral[c]) << c;
        EXPECT_EQ(flat[c], flat_neutral[c]) << c;
    }
    SceneLightFragUniforms const block = packSceneLight(light);
    for (int c = 0; c < 3; ++c) EXPECT_EQ(block.light_key[c], light.key[c]) << c;
}

}  // namespace
}  // namespace unbound::render
