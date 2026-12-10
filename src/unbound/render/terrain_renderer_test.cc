/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/terrain_renderer.hpp"

#include <array>
#include <cstddef>
#include <limits>

#include "gtest/gtest.h"
#include "src/unbound/render/distance_fog.hpp"
#include "src/unbound/render/scene_light.hpp"
#include "src/unbound/render/shadow_fit.hpp"
#include "src/unbound/render/sky.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::render3d {
namespace {

TEST(TerrainRendererTest, Layer0DoesNotNeedTheBiasedPipeline) {
    EXPECT_FALSE(needsDepthBiasPipeline(0));
}

TEST(TerrainRendererTest, EveryLayerAboveZeroNeedsTheBiasedPipeline) {
    EXPECT_TRUE(needsDepthBiasPipeline(1));
    EXPECT_TRUE(needsDepthBiasPipeline(2));
    EXPECT_TRUE(needsDepthBiasPipeline(7));
}

TEST(TerrainRendererTest, LayerZeroAndEvenLayersDoNotCullTheUpperSide) {
    for (std::size_t layer = 0; layer <= 64; layer += 2) {
        EXPECT_FALSE(cullsUpperSide(layer)) << "layer " << layer;
    }
}

TEST(TerrainRendererTest, OddLayersAreCeilingsThatCullTheUpperSide) {
    for (std::size_t layer = 1; layer <= 65; layer += 2) {
        EXPECT_TRUE(cullsUpperSide(layer)) << "layer " << layer;
    }
}

TEST(TerrainRendererTest, EveryCeilingLayerAlsoNeedsTheBiasedPipeline) {
    for (std::size_t layer = 0; layer <= 65; ++layer) {
        if (cullsUpperSide(layer)) EXPECT_TRUE(needsDepthBiasPipeline(layer)) << "layer " << layer;
    }
}

// Sign must pull the biased layer's rasterized depth UP: camera3d.hpp's
// convention is reversed Z, near -> 1, far -> 0 with a GREATER compare
// (gpu_context.hpp), so a larger depth wins a tied compare -- see header comment. A zero bias
// would leave the depth-test tie exactly as ambiguous as without a bias -- the whole point is to
// break it deterministically.
TEST(TerrainRendererTest, BiasConstantIsPositive) {
    EXPECT_GT(k_layer_depth_bias_constant_factor, 0.0f);
}

// --- layerDepthBiasConstantFactor: three classes over a range of layers -------------------------

// Small indices plus the top of the std::size_t range (every value is valid input).
std::size_t const k_bias_layers[] = {0,
                                     1,
                                     2,
                                     3,
                                     4,
                                     5,
                                     6,
                                     7,
                                     8,
                                     9,
                                     10,
                                     11,
                                     1000,
                                     1001,
                                     std::numeric_limits<std::size_t>::max() - 1,
                                     std::numeric_limits<std::size_t>::max()};

TEST(LayerDepthBiasConstantFactorTest, Layer0IsExactlyZero) {
    EXPECT_EQ(layerDepthBiasConstantFactor(0), 0.0f);
}

TEST(LayerDepthBiasConstantFactorTest, EvenLayersAboveZeroUseThePositiveConstant) {
    for (std::size_t layer : k_bias_layers) {
        if (layer == 0 || layer % 2 != 0) continue;
        EXPECT_EQ(layerDepthBiasConstantFactor(layer), k_layer_depth_bias_constant_factor)
            << "layer " << layer;
        EXPECT_GT(layerDepthBiasConstantFactor(layer), 0.0f) << "layer " << layer;
    }
}

TEST(LayerDepthBiasConstantFactorTest, OddLayersUseTheNegativeNegationOfTheConstant) {
    for (std::size_t layer : k_bias_layers) {
        if (layer % 2 != 1) continue;
        EXPECT_EQ(layerDepthBiasConstantFactor(layer), -k_layer_depth_bias_constant_factor)
            << "layer " << layer;
        EXPECT_LT(layerDepthBiasConstantFactor(layer), 0.0f) << "layer " << layer;
    }
}

TEST(LayerDepthBiasConstantFactorTest, NonZeroExactlyWhenTheBiasedPipelineIsNeeded) {
    for (std::size_t layer : k_bias_layers)
        EXPECT_EQ(layerDepthBiasConstantFactor(layer) != 0.0f, needsDepthBiasPipeline(layer))
            << "layer " << layer;
}

TEST(LayerDepthBiasConstantFactorTest, NegativeExactlyForCeilingLayers) {
    for (std::size_t layer : k_bias_layers)
        EXPECT_EQ(layerDepthBiasConstantFactor(layer) < 0.0f, cullsUpperSide(layer))
            << "layer " << layer;
}

// A ceiling loses a depth tie against layer 0, which loses against ground above 0.
TEST(LayerDepthBiasConstantFactorTest, CeilingBelowFloorBelowGroundOrdering) {
    for (std::size_t ceiling : {std::size_t{1}, std::size_t{3}, std::size_t{9}})
        for (std::size_t ground : {std::size_t{2}, std::size_t{4}, std::size_t{10}}) {
            EXPECT_LT(layerDepthBiasConstantFactor(ceiling), layerDepthBiasConstantFactor(0));
            EXPECT_LT(layerDepthBiasConstantFactor(0), layerDepthBiasConstantFactor(ground));
        }
}

TEST(LayerDepthBiasConstantFactorTest, IsUsableInAConstantExpression) {
    static_assert(layerDepthBiasConstantFactor(0) == 0.0f);
    static_assert(layerDepthBiasConstantFactor(1) < 0.0f);
    static_assert(layerDepthBiasConstantFactor(2) > 0.0f);
}

// --- makeTerrainFragUniforms: the host-side packing pinned against the GLSL layout ------------

TEST(MakeTerrainFragUniformsTest, FogWeightLandsInCameraPosW) {
    LayerStyle const style;
    TerrainFragUniforms const on =
        makeTerrainFragUniforms(0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style,
                                unbound::render::k_neutral_scene_light, render::noShadow());
    TerrainFragUniforms const off =
        makeTerrainFragUniforms(0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style,
                                unbound::render::k_neutral_scene_light, render::noShadow());
    EXPECT_FLOAT_EQ(on.camera_pos_mm[3], 0.0f);
    EXPECT_FLOAT_EQ(off.camera_pos_mm[3], 1.0f);
}

float terrainFogW(float camera_z_mm, bool overview, HeightRangeMm range) {
    return makeTerrainFragUniforms(0.0f, 0.0f, camera_z_mm, overview, range, LayerStyle{},
                                   unbound::render::k_neutral_scene_light, render::noShadow())
        .camera_pos_mm[3];
}

TEST(MakeTerrainFragUniformsTest, OverviewHasNoFogWeightAtAnyCameraHeight) {
    HeightRangeMm const range{-2000.0f, 5000.0f};
    EXPECT_EQ(terrainFogW(range.max_mm - 50000.0f, true, range), 0.0f);
    EXPECT_EQ(terrainFogW(range.max_mm, true, range), 0.0f);
    EXPECT_EQ(terrainFogW(range.max_mm + 10.0f * render::k_fog_clear_end_mm, true, range), 0.0f);
}

TEST(MakeTerrainFragUniformsTest, GameplayFogWeightFollowsTheHeightAboveTheRangeMax) {
    HeightRangeMm const range{-2000.0f, 5000.0f};
    EXPECT_EQ(terrainFogW(range.max_mm, false, range), 1.0f);
    EXPECT_EQ(terrainFogW(range.max_mm + render::k_fog_clear_end_mm, false, range), 0.0f);
    float const above =
        0.5f * (render::k_fog_clear_start_mm + render::k_fog_clear_end_mm) + 7000.0f;
    EXPECT_FLOAT_EQ(terrainFogW(range.max_mm + above, false, range),
                    render::distanceFogWeight(above));
}

TEST(MakeTerrainFragUniformsTest, GameplayFogWeightSubtractsTheMaxNotTheMin) {
    float const z = 250000.0f;
    HeightRangeMm const low{0.0f, 10000.0f};
    HeightRangeMm const high{0.0f, 80000.0f};
    EXPECT_FLOAT_EQ(terrainFogW(z, false, low), render::distanceFogWeight(z - low.max_mm));
    EXPECT_FLOAT_EQ(terrainFogW(z, false, high), render::distanceFogWeight(z - high.max_mm));
    EXPECT_LT(terrainFogW(z, false, low), terrainFogW(z, false, high));
}

TEST(MakeTerrainFragUniformsTest, PacksCameraPositionAndHeightRange) {
    HeightRangeMm const range{-500.0f, 1500.0f};
    TerrainFragUniforms const u =
        makeTerrainFragUniforms(1000.0f, -2000.0f, 3000.0f, false, range, LayerStyle{},
                                unbound::render::k_neutral_scene_light, render::noShadow());
    EXPECT_FLOAT_EQ(u.camera_pos_mm[0], 1000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[1], -2000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[2], 3000.0f);
    EXPECT_FLOAT_EQ(u.height_range_mm[0], -500.0f);
    EXPECT_FLOAT_EQ(u.height_range_mm[1], 1500.0f);
}

TEST(MakeTerrainFragUniformsTest, OverviewZeroesGridAndHeightLineAlphaButKeepsRgb) {
    LayerStyle style;
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.height_line_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    TerrainFragUniforms const u =
        makeTerrainFragUniforms(0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style,
                                unbound::render::k_neutral_scene_light, render::noShadow());
    EXPECT_FLOAT_EQ(u.grid_color[0], 5.0f);
    EXPECT_FLOAT_EQ(u.grid_color[1], 6.0f);
    EXPECT_FLOAT_EQ(u.grid_color[2], 7.0f);
    EXPECT_FLOAT_EQ(u.grid_color[3], 0.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[0], 9.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[1], 10.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[2], 11.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[3], 0.0f);
}

LayerStyle lineStyle() {
    LayerStyle style;
    style.grid_color = LayerRgba{0.5f, 0.5f, 0.5f, 0.8f};
    style.height_line_color = LayerRgba{0.2f, 0.2f, 0.2f, 0.6f};
    return style;
}

TerrainFragUniforms gameplayAt(float camera_z_mm, HeightRangeMm range) {
    return makeTerrainFragUniforms(0.0f, 0.0f, camera_z_mm, false, range, lineStyle(),
                                   unbound::render::k_neutral_scene_light, render::noShadow());
}

TEST(MakeTerrainFragUniformsTest, GridAndHeightLinesKeepTheirStrengthUpToTheFogClearStart) {
    HeightRangeMm const range{-2000.0f, 5000.0f};
    for (float const above :
         {0.0f, 0.5f * render::k_fog_clear_start_mm, render::k_fog_clear_start_mm}) {
        TerrainFragUniforms const u = gameplayAt(range.max_mm + above, range);
        EXPECT_FLOAT_EQ(u.grid_color[3], lineStyle().grid_color.a) << above;
        EXPECT_FLOAT_EQ(u.height_line_color[3], lineStyle().height_line_color.a) << above;
    }
}

TEST(MakeTerrainFragUniformsTest, GridAndHeightLinesFadeOutWithCameraHeightLikeMapSelect) {
    HeightRangeMm const range{-2000.0f, 5000.0f};
    float previous_grid = lineStyle().grid_color.a;
    float previous_line = lineStyle().height_line_color.a;
    for (float above = 0.0f; above <= 1.2f * render::k_fog_clear_end_mm; above += 10000.0f) {
        TerrainFragUniforms const u = gameplayAt(range.max_mm + above, range);
        EXPECT_LE(u.grid_color[3], previous_grid) << above;
        EXPECT_LE(u.height_line_color[3], previous_line) << above;
        previous_grid = u.grid_color[3];
        previous_line = u.height_line_color[3];
    }
    TerrainFragUniforms const top = gameplayAt(range.max_mm + render::k_fog_clear_end_mm, range);
    TerrainFragUniforms const overview =
        makeTerrainFragUniforms(0.0f, 0.0f, 0.0f, true, range, lineStyle(),
                                unbound::render::k_neutral_scene_light, render::noShadow());
    EXPECT_EQ(top.grid_color[3], overview.grid_color[3]);
    EXPECT_EQ(top.height_line_color[3], overview.height_line_color[3]);
    float const mid = 0.5f * (render::k_fog_clear_start_mm + render::k_fog_clear_end_mm);
    TerrainFragUniforms const half = gameplayAt(range.max_mm + mid, range);
    EXPECT_GT(half.grid_color[3], 0.0f);
    EXPECT_LT(half.grid_color[3], lineStyle().grid_color.a);
}

TEST(MakeTerrainFragUniformsTest, PacksTheStylesThreeColoursInOrder) {
    LayerStyle style;
    style.fill_color = LayerRgba{1.0f, 2.0f, 3.0f, 4.0f};
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.height_line_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    TerrainFragUniforms const u =
        makeTerrainFragUniforms(0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style,
                                unbound::render::k_neutral_scene_light, render::noShadow());

    EXPECT_FLOAT_EQ(u.fill_color[0], 1.0f);
    EXPECT_FLOAT_EQ(u.fill_color[1], 2.0f);
    EXPECT_FLOAT_EQ(u.fill_color[2], 3.0f);
    EXPECT_FLOAT_EQ(u.fill_color[3], 4.0f);
    EXPECT_FLOAT_EQ(u.grid_color[0], 5.0f);
    EXPECT_FLOAT_EQ(u.grid_color[1], 6.0f);
    EXPECT_FLOAT_EQ(u.grid_color[2], 7.0f);
    EXPECT_FLOAT_EQ(u.grid_color[3], 8.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[0], 9.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[1], 10.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[2], 11.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[3], 12.0f);
}

render::SceneLight const k_odd_light{{0.0f, 0.6f, 0.8f}, {1.25f, 0.5f, 0.75f}, {0.3f, 0.4f, 0.6f}};

void expectVec4(float const (&got)[4], std::array<float, 3> const& rgb, char const* what) {
    for (int i = 0; i < 3; ++i) EXPECT_FLOAT_EQ(got[i], rgb[i]) << what << " " << i;
    EXPECT_FLOAT_EQ(got[3], 0.0f) << what;
}

TEST(MakeTerrainFragUniformsTest, PacksTheSceneLightWithWZeroInAndOutOfOverview) {
    for (bool const overview : {false, true}) {
        TerrainFragUniforms const u =
            makeTerrainFragUniforms(1.0f, 2.0f, 3.0f, overview, HeightRangeMm{}, LayerStyle{},
                                    k_odd_light, render::noShadow());
        expectVec4(u.light_dir, k_odd_light.direction, "light_dir");
        expectVec4(u.light_key, k_odd_light.key, "light_key");
        expectVec4(u.light_ambient, k_odd_light.ambient, "light_ambient");
    }
}

TEST(MakeTerrainFragUniformsTest, TheLightLeavesEveryOtherMemberUnchanged) {
    LayerStyle style;
    style.fill_color = LayerRgba{1.0f, 2.0f, 3.0f, 4.0f};
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.height_line_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    for (bool const overview : {false, true}) {
        TerrainFragUniforms const a =
            makeTerrainFragUniforms(10.0f, 20.0f, 30.0f, overview, HeightRangeMm{-1.0f, 2.0f},
                                    style, render::k_neutral_scene_light, render::noShadow());
        TerrainFragUniforms const b =
            makeTerrainFragUniforms(10.0f, 20.0f, 30.0f, overview, HeightRangeMm{-1.0f, 2.0f},
                                    style, k_odd_light, render::noShadow());
        for (int i = 0; i < 4; ++i) {
            EXPECT_EQ(a.camera_pos_mm[i], b.camera_pos_mm[i]) << i;
            EXPECT_EQ(a.height_range_mm[i], b.height_range_mm[i]) << i;
            EXPECT_EQ(a.fill_color[i], b.fill_color[i]) << i;
            EXPECT_EQ(a.grid_color[i], b.grid_color[i]) << i;
            EXPECT_EQ(a.height_line_color[i], b.height_line_color[i]) << i;
        }
    }
}

// --- Smoke: a map's scene light through the uniform block to the lit ground ----------------

render::SceneLight lightFromBlock(TerrainFragUniforms const& u) {
    return render::SceneLight{{u.light_dir[0], u.light_dir[1], u.light_dir[2]},
                              {u.light_key[0], u.light_key[1], u.light_key[2]},
                              {u.light_ambient[0], u.light_ambient[1], u.light_ambient[2]}};
}

TEST(SceneLightSmokeTest, DimmerSunGroundIsDarkerAndSunFacingIsBrighter) {
    constexpr double k_pi = 3.14159265358979323846;
    GameMap sun_map;
    sun_map.skybox.stars = false;
    sun_map.skybox.sun =
        SkySun{.azimuth_rad = 1.0, .elevation_rad = 40.0 * k_pi / 180.0, .diameter_rad = 0.01};
    GameMap dim_map = sun_map;
    dim_map.skybox.sun->intensity = 0.5f;
    dim_map.skybox.sun->ambient = 0.5f;

    auto const block = [](GameMap const& map) {
        return makeTerrainFragUniforms(0.0f, 0.0f, 5000.0f, false, HeightRangeMm{}, LayerStyle{},
                                       render::sceneLight(map), render::noShadow());
    };
    render::SceneLight const sun = lightFromBlock(block(sun_map));
    render::SceneLight const dim = lightFromBlock(block(dim_map));

    std::array<float, 3> const flat{0.0f, 0.0f, 1.0f};
    std::array<float, 3> const sun_flat = render::worldLightAt(sun, flat);
    std::array<float, 3> const dim_flat = render::worldLightAt(dim, flat);
    std::array<float, 3> const sun_facing =
        render::worldLightAt(sun, render::sunDirection(*sun_map.skybox.sun));
    for (int c = 0; c < 3; ++c) {
        EXPECT_LT(dim_flat[c], sun_flat[c]) << c;
        EXPECT_GT(sun_facing[c], sun_flat[c]) << c;
    }
}

// --- makeTerrainFragUniforms: the shadow block is copied unchanged -----------------------------

render::ShadowBounds const k_box{{{-4000.0f, -3000.0f, -200.0f}}, {{6000.0f, 5000.0f, 1800.0f}}};
std::array<float, 3> const k_sun_dir{0.3f, 0.4f, 0.8660254f};

void expectShadowEq(render::ShadowFragUniforms const& got, render::ShadowFragUniforms const& want) {
    for (int i = 0; i < 16; ++i) EXPECT_EQ(got.matrix[i], want.matrix[i]) << "matrix " << i;
    for (int i = 0; i < 4; ++i) EXPECT_EQ(got.params[i], want.params[i]) << "params " << i;
}

TEST(MakeTerrainFragUniformsTest, CopiesTheShadowBlockMemberByMemberInAndOutOfOverview) {
    render::ShadowFragUniforms const on = render::packShadow(render::shadowFit(k_box, k_sun_dir));
    for (render::ShadowFragUniforms const& shadow : {render::noShadow(), on}) {
        for (bool const overview : {false, true}) {
            TerrainFragUniforms const u = makeTerrainFragUniforms(
                1.0f, 2.0f, 3.0f, overview, HeightRangeMm{}, LayerStyle{}, k_odd_light, shadow);
            expectShadowEq(u.shadow, shadow);
        }
    }
}

TEST(MakeTerrainFragUniformsTest, PacksTheFadeColourAndRangeInAndOutOfOverview) {
    LayerStyle style;
    style.fade_color = LayerRgba{0.1f, 0.2f, 0.3f, 0.4f};
    style.fade_start_mm = -1500.0f;
    style.fade_full_mm = 25000.0f;
    for (bool const overview : {false, true}) {
        TerrainFragUniforms const u =
            makeTerrainFragUniforms(1.0f, 2.0f, 3.0f, overview, HeightRangeMm{}, style,
                                    unbound::render::k_neutral_scene_light, render::noShadow());
        EXPECT_FLOAT_EQ(u.fade_color[0], 0.1f) << overview;
        EXPECT_FLOAT_EQ(u.fade_color[1], 0.2f) << overview;
        EXPECT_FLOAT_EQ(u.fade_color[2], 0.3f) << overview;
        EXPECT_FLOAT_EQ(u.fade_color[3], 0.4f) << overview;
        EXPECT_FLOAT_EQ(u.fade_range_mm[0], -1500.0f) << overview;
        EXPECT_FLOAT_EQ(u.fade_range_mm[1], 25000.0f) << overview;
        EXPECT_FLOAT_EQ(u.fade_range_mm[2], 0.0f) << overview;
        EXPECT_FLOAT_EQ(u.fade_range_mm[3], 0.0f) << overview;
    }
}

TEST(MakeTerrainFragUniformsTest, ADefaultStylePacksAZeroAlphaFade) {
    TerrainFragUniforms const u =
        makeTerrainFragUniforms(0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, LayerStyle{},
                                unbound::render::k_neutral_scene_light, render::noShadow());
    EXPECT_FLOAT_EQ(u.fade_color[3], 0.0f);
}

TEST(MakeTerrainFragUniformsTest, TheShadowLeavesEveryOtherMemberUnchanged) {
    LayerStyle style;
    style.fill_color = LayerRgba{1.0f, 2.0f, 3.0f, 4.0f};
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.height_line_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    render::ShadowFragUniforms const on = render::packShadow(render::shadowFit(k_box, k_sun_dir));
    for (bool const overview : {false, true}) {
        TerrainFragUniforms const a =
            makeTerrainFragUniforms(10.0f, 20.0f, 30.0f, overview, HeightRangeMm{-1.0f, 2.0f},
                                    style, k_odd_light, render::noShadow());
        TerrainFragUniforms const b = makeTerrainFragUniforms(
            10.0f, 20.0f, 30.0f, overview, HeightRangeMm{-1.0f, 2.0f}, style, k_odd_light, on);
        for (int i = 0; i < 4; ++i) {
            EXPECT_EQ(a.camera_pos_mm[i], b.camera_pos_mm[i]) << i;
            EXPECT_EQ(a.height_range_mm[i], b.height_range_mm[i]) << i;
            EXPECT_EQ(a.fill_color[i], b.fill_color[i]) << i;
            EXPECT_EQ(a.grid_color[i], b.grid_color[i]) << i;
            EXPECT_EQ(a.height_line_color[i], b.height_line_color[i]) << i;
            EXPECT_EQ(a.light_dir[i], b.light_dir[i]) << i;
            EXPECT_EQ(a.light_key[i], b.light_key[i]) << i;
            EXPECT_EQ(a.light_ambient[i], b.light_ambient[i]) << i;
        }
    }
}

// --- Smoke: a map's sun through the shadow fit into the terrain uniform block -----------------

TEST(SunShadowSmokeTest, TheBlockSwitchesShadowsOnAndMapsTheBoundsCentreInsideClip) {
    constexpr double k_pi = 3.14159265358979323846;
    SkySun const sun{1.0, 40.0 * k_pi / 180.0, 0.01};
    TerrainFragUniforms const u = makeTerrainFragUniforms(
        0.0f, 0.0f, 5000.0f, false, HeightRangeMm{}, LayerStyle{}, render::k_neutral_scene_light,
        render::packShadow(render::shadowFit(k_box, render::sunDirection(sun))));
    EXPECT_EQ(u.shadow.params[3], 1.0f);

    std::array<float, 4> const centre{(k_box.min[0] + k_box.max[0]) / 2.0f,
                                      (k_box.min[1] + k_box.max[1]) / 2.0f,
                                      (k_box.min[2] + k_box.max[2]) / 2.0f, 1.0f};
    std::array<float, 4> clip{};
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) clip[row] += u.shadow.matrix[col * 4 + row] * centre[col];
    EXPECT_GT(clip[0] / clip[3], -1.0f);
    EXPECT_LT(clip[0] / clip[3], 1.0f);
    EXPECT_GT(clip[1] / clip[3], -1.0f);
    EXPECT_LT(clip[1] / clip[3], 1.0f);
}

}  // namespace
}  // namespace unbound::render3d
