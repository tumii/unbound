/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/structure_renderer.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "gtest/gtest.h"
#include "src/unbound/render/detail_level.hpp"
#include "src/unbound/render/distance_fog.hpp"
#include "src/unbound/render/scene_light.hpp"
#include "src/unbound/render/shadow_fit.hpp"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/structure_outline.hpp"
#include "src/unbound/world/spawn_zone.hpp"

namespace unbound::render3d {
namespace {

// --- makeStructureFragUniforms: the host-side packing pinned against the GLSL layout ----------

// The block's size is a static_assert in the header; the member offsets the GLSL reads are here.
TEST(MakeStructureFragUniformsTest, FeatureAndOutlineParamsSitAtTheirGlslOffsets) {
    EXPECT_EQ(offsetof(StructureFragUniforms, feature), 208u);
    EXPECT_EQ(offsetof(StructureFragUniforms, outline_params), 224u);
}

TEST(MakeStructureFragUniformsTest, DefaultsPackANonFeatureDraw) {
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, StructureStyle{},
        unbound::render::k_neutral_scene_light, unbound::render::noShadow());
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(u.feature[i], 0.0f) << i;
    }
}

TEST(MakeStructureFragUniformsTest, PacksFeatureEmissionAndLookInPlay) {
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, StructureStyle{},
        unbound::render::k_neutral_scene_light, unbound::render::noShadow(), true, 2.5f, 2);
    EXPECT_EQ(u.feature[0], 1.0f);
    EXPECT_EQ(u.feature[1], 2.5f);
    EXPECT_EQ(u.feature[2], 2.0f);
    EXPECT_EQ(u.feature[3], 0.0f);
}

TEST(MakeStructureFragUniformsTest, OverviewZeroesTheFeatureEmissionOnly) {
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, StructureStyle{},
        unbound::render::k_neutral_scene_light, unbound::render::noShadow(), true, 2.5f, 1);
    EXPECT_EQ(u.feature[0], 1.0f);
    EXPECT_EQ(u.feature[1], 0.0f);
    EXPECT_EQ(u.feature[2], 1.0f);
    EXPECT_EQ(u.feature[3], 0.0f);
}

TEST(MakeStructureFragUniformsTest, ANonFeatureDrawPassesItsEmissionAndLookThrough) {
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, StructureStyle{},
        unbound::render::k_neutral_scene_light, unbound::render::noShadow(), false, 0.75f, 0);
    EXPECT_EQ(u.feature[0], 0.0f);
    EXPECT_EQ(u.feature[1], 0.75f);
    EXPECT_EQ(u.feature[2], 0.0f);
}

TEST(MakeStructureFragUniformsTest, FogWeightLandsInCameraPosW) {
    StructureStyle const style;
    StructureFragUniforms const on = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light,
        unbound::render::noShadow());
    StructureFragUniforms const off = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light,
        unbound::render::noShadow());
    EXPECT_FLOAT_EQ(on.camera_pos_mm[3], 0.0f);
    EXPECT_FLOAT_EQ(off.camera_pos_mm[3], 1.0f);
}

float structureFogW(float camera_z_mm, bool overview, HeightRangeMm range) {
    return makeStructureFragUniforms(0.0f, 0.0f, camera_z_mm, overview, range, StructureStyle{},
                                     unbound::render::k_neutral_scene_light,
                                     unbound::render::noShadow())
        .camera_pos_mm[3];
}

TEST(MakeStructureFragUniformsTest, OverviewHasNoFogWeightAtAnyCameraHeight) {
    HeightRangeMm const range{-2000.0f, 5000.0f};
    EXPECT_EQ(structureFogW(range.max_mm - 50000.0f, true, range), 0.0f);
    EXPECT_EQ(structureFogW(range.max_mm, true, range), 0.0f);
    EXPECT_EQ(structureFogW(range.max_mm + 10.0f * render::k_fog_clear_end_mm, true, range), 0.0f);
}

TEST(MakeStructureFragUniformsTest, GameplayFogWeightFollowsTheHeightAboveTheRangeMax) {
    HeightRangeMm const range{-2000.0f, 5000.0f};
    EXPECT_EQ(structureFogW(range.max_mm, false, range), 1.0f);
    EXPECT_EQ(structureFogW(range.max_mm + render::k_fog_clear_end_mm, false, range), 0.0f);
    float const above =
        0.5f * (render::k_fog_clear_start_mm + render::k_fog_clear_end_mm) + 7000.0f;
    EXPECT_FLOAT_EQ(structureFogW(range.max_mm + above, false, range),
                    render::distanceFogWeight(above));
}

TEST(MakeStructureFragUniformsTest, GameplayFogWeightSubtractsTheMaxNotTheMin) {
    float const z = 250000.0f;
    HeightRangeMm const low{0.0f, 10000.0f};
    HeightRangeMm const high{0.0f, 80000.0f};
    EXPECT_FLOAT_EQ(structureFogW(z, false, low), render::distanceFogWeight(z - low.max_mm));
    EXPECT_FLOAT_EQ(structureFogW(z, false, high), render::distanceFogWeight(z - high.max_mm));
    EXPECT_LT(structureFogW(z, false, low), structureFogW(z, false, high));
}

TEST(MakeStructureFragUniformsTest, PacksCameraPositionAndHeightRange) {
    HeightRangeMm const range{-500.0f, 1500.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        1000.0f, -2000.0f, 3000.0f, false, range, StructureStyle{},
        unbound::render::k_neutral_scene_light, unbound::render::noShadow());
    EXPECT_FLOAT_EQ(u.camera_pos_mm[0], 1000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[1], -2000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[2], 3000.0f);
    EXPECT_FLOAT_EQ(u.height_range_mm[0], -500.0f);
    EXPECT_FLOAT_EQ(u.height_range_mm[1], 1500.0f);
}

TEST(MakeStructureFragUniformsTest, PacksTheStylesThreeColoursInOrder) {
    StructureStyle style;
    style.fill_color = LayerRgba{1.0f, 2.0f, 3.0f, 4.0f};
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.outline_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light,
        unbound::render::noShadow());

    EXPECT_FLOAT_EQ(u.fill_color[0], 1.0f);
    EXPECT_FLOAT_EQ(u.fill_color[1], 2.0f);
    EXPECT_FLOAT_EQ(u.fill_color[2], 3.0f);
    EXPECT_FLOAT_EQ(u.fill_color[3], 4.0f);
    EXPECT_FLOAT_EQ(u.grid_color[0], 5.0f);
    EXPECT_FLOAT_EQ(u.grid_color[1], 6.0f);
    EXPECT_FLOAT_EQ(u.grid_color[2], 7.0f);
    EXPECT_FLOAT_EQ(u.grid_color[3], 8.0f);
    EXPECT_FLOAT_EQ(u.outline_color[0], 9.0f);
    EXPECT_FLOAT_EQ(u.outline_color[1], 10.0f);
    EXPECT_FLOAT_EQ(u.outline_color[2], 11.0f);
    EXPECT_FLOAT_EQ(u.outline_color[3], 12.0f);
}

TEST(MakeStructureFragUniformsTest, OverviewZeroesGridAlphaButLeavesOutlineAlphaAlone) {
    StructureStyle style;
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.outline_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light,
        unbound::render::noShadow());
    EXPECT_FLOAT_EQ(u.grid_color[0], 5.0f);
    EXPECT_FLOAT_EQ(u.grid_color[3], 0.0f);
    EXPECT_FLOAT_EQ(u.outline_color[3], 12.0f);
}

// A style with no authored outline (alpha 0, every stock map's default) must still show a crease
// edge on the map-select camera -- the fill darkened by the documented rim-darken factor, alpha 1,
// not the authored (invisible) outline.
TEST(MakeStructureFragUniformsTest, OverviewSubstitutesAFillDerivedRimWhenNoOutlineIsAuthored) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.80f, 0.60f, 0.40f, 1.0f};
    style.outline_color = LayerRgba{0.0f, 0.0f, 0.0f, 0.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light,
        unbound::render::noShadow());
    EXPECT_NEAR(u.outline_color[0], 0.80f * unbound::k_overview_structure_rim_darken, 1e-6);
    EXPECT_NEAR(u.outline_color[1], 0.60f * unbound::k_overview_structure_rim_darken, 1e-6);
    EXPECT_NEAR(u.outline_color[2], 0.40f * unbound::k_overview_structure_rim_darken, 1e-6);
    EXPECT_FLOAT_EQ(u.outline_color[3], 1.0f);
}

// The same style, NOT in overview: the authored (zero-alpha) outline is copied verbatim, since
// the substitution is an overview-camera-only fallback.
TEST(MakeStructureFragUniformsTest, NonOverviewLeavesAZeroAlphaOutlineAlone) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.80f, 0.60f, 0.40f, 1.0f};
    style.outline_color = LayerRgba{0.0f, 0.0f, 0.0f, 0.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light,
        unbound::render::noShadow());
    EXPECT_FLOAT_EQ(u.outline_color[3], 0.0f);
}

render::SceneLight const k_odd_light{{0.0f, 0.6f, 0.8f}, {1.25f, 0.5f, 0.75f}, {0.3f, 0.4f, 0.6f}};

void expectVec4(float const (&got)[4], std::array<float, 3> const& rgb, char const* what) {
    for (int i = 0; i < 3; ++i) EXPECT_FLOAT_EQ(got[i], rgb[i]) << what << " " << i;
    EXPECT_FLOAT_EQ(got[3], 0.0f) << what;
}

TEST(MakeStructureFragUniformsTest, PacksTheSceneLightWithWZeroInAndOutOfOverview) {
    for (bool const overview : {false, true}) {
        StructureFragUniforms const u =
            makeStructureFragUniforms(1.0f, 2.0f, 3.0f, overview, HeightRangeMm{}, StructureStyle{},
                                      k_odd_light, render::noShadow());
        expectVec4(u.light_dir, k_odd_light.direction, "light_dir");
        expectVec4(u.light_key, k_odd_light.key, "light_key");
        expectVec4(u.light_ambient, k_odd_light.ambient, "light_ambient");
    }
}

TEST(MakeStructureFragUniformsTest, TheLightLeavesEveryOtherMemberUnchanged) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.8f, 0.6f, 0.4f, 1.0f};
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    for (LayerRgba const outline : {LayerRgba{9.0f, 10.0f, 11.0f, 12.0f}, LayerRgba{}}) {
        style.outline_color = outline;
        for (bool const overview : {false, true}) {
            StructureFragUniforms const a =
                makeStructureFragUniforms(10.0f, 20.0f, 30.0f, overview, HeightRangeMm{-1.0f, 2.0f},
                                          style, render::k_neutral_scene_light, render::noShadow());
            StructureFragUniforms const b =
                makeStructureFragUniforms(10.0f, 20.0f, 30.0f, overview, HeightRangeMm{-1.0f, 2.0f},
                                          style, k_odd_light, render::noShadow());
            for (int i = 0; i < 4; ++i) {
                EXPECT_EQ(a.camera_pos_mm[i], b.camera_pos_mm[i]) << i;
                EXPECT_EQ(a.height_range_mm[i], b.height_range_mm[i]) << i;
                EXPECT_EQ(a.fill_color[i], b.fill_color[i]) << i;
                EXPECT_EQ(a.grid_color[i], b.grid_color[i]) << i;
                EXPECT_EQ(a.outline_color[i], b.outline_color[i]) << i;
            }
        }
    }
}

// --- makeStructureFragUniforms: the shadow block -----------------------------------------------

void expectShadowEq(render::ShadowFragUniforms const& got, render::ShadowFragUniforms const& want,
                    char const* what) {
    for (int i = 0; i < 16; ++i) EXPECT_EQ(got.matrix[i], want.matrix[i]) << what << " m" << i;
    for (int i = 0; i < 4; ++i) EXPECT_EQ(got.params[i], want.params[i]) << what << " p" << i;
}

render::ShadowFragUniforms fittedShadow() {
    render::ShadowBounds const bounds{{-10000.0f, -20000.0f, -500.0f},
                                      {30000.0f, 15000.0f, 8000.0f}};
    return render::packShadow(render::shadowFit(bounds, {0.36f, 0.48f, 0.8f}));
}

TEST(MakeStructureFragUniformsTest, ShadowIsCopiedUnchangedInAndOutOfOverview) {
    StructureStyle style;
    style.outline_color = LayerRgba{};
    for (render::ShadowFragUniforms const& shadow : {render::noShadow(), fittedShadow()}) {
        for (bool const overview : {false, true}) {
            StructureFragUniforms const u = makeStructureFragUniforms(
                1.0f, 2.0f, 3.0f, overview, HeightRangeMm{-1.0f, 2.0f}, style, k_odd_light, shadow);
            expectShadowEq(u.shadow, shadow, overview ? "overview" : "play");
        }
    }
}

TEST(MakeStructureFragUniformsTest, TheShadowLeavesEveryOtherMemberUnchanged) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.8f, 0.6f, 0.4f, 1.0f};
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    for (LayerRgba const outline : {LayerRgba{9.0f, 10.0f, 11.0f, 12.0f}, LayerRgba{}}) {
        style.outline_color = outline;
        for (bool const overview : {false, true}) {
            StructureFragUniforms const a =
                makeStructureFragUniforms(10.0f, 20.0f, 30.0f, overview, HeightRangeMm{-1.0f, 2.0f},
                                          style, k_odd_light, render::noShadow());
            StructureFragUniforms const b =
                makeStructureFragUniforms(10.0f, 20.0f, 30.0f, overview, HeightRangeMm{-1.0f, 2.0f},
                                          style, k_odd_light, fittedShadow());
            for (int i = 0; i < 4; ++i) {
                EXPECT_EQ(a.camera_pos_mm[i], b.camera_pos_mm[i]) << i;
                EXPECT_EQ(a.height_range_mm[i], b.height_range_mm[i]) << i;
                EXPECT_EQ(a.fill_color[i], b.fill_color[i]) << i;
                EXPECT_EQ(a.grid_color[i], b.grid_color[i]) << i;
                EXPECT_EQ(a.outline_color[i], b.outline_color[i]) << i;
                EXPECT_EQ(a.light_dir[i], b.light_dir[i]) << i;
                EXPECT_EQ(a.light_key[i], b.light_key[i]) << i;
                EXPECT_EQ(a.light_ambient[i], b.light_ambient[i]) << i;
            }
        }
    }
}

// --- mergeStructureBatches ----------------------------------------------------------------

StructureBatch batch(std::uint32_t first_index, std::uint32_t index_count, LayerRgba fill) {
    StructureBatch b;
    b.first_index = first_index;
    b.index_count = index_count;
    b.style.fill_color = fill;
    return b;
}

TEST(MergeStructureBatchesTest, EmptyYieldsEmpty) {
    EXPECT_TRUE(mergeStructureBatches({}).empty());
}

TEST(MergeStructureBatchesTest, ConsecutiveEqualStyleBatchesMergeAndDifferentStyleDoesNot) {
    LayerRgba const style_a{1.0f, 0.0f, 0.0f, 1.0f};
    LayerRgba const style_b{0.0f, 1.0f, 0.0f, 1.0f};
    std::vector<StructureBatch> const batches = {
        batch(0, 6, style_a),
        batch(6, 12, style_a),
        batch(18, 6, style_b),
    };
    std::vector<StructureBatch> const merged = mergeStructureBatches(batches);
    ASSERT_EQ(merged.size(), 2u);
    EXPECT_EQ(merged[0].first_index, 0u);
    EXPECT_EQ(merged[0].index_count, 18u);
    EXPECT_EQ(merged[0].style.fill_color, style_a);
    EXPECT_EQ(merged[1].first_index, 18u);
    EXPECT_EQ(merged[1].index_count, 6u);
    EXPECT_EQ(merged[1].style.fill_color, style_b);
}

TEST(MergeStructureBatchesTest, EmptyBatchBetweenTwoOfTheSameStyleStillMerges) {
    LayerRgba const style_a{1.0f, 0.0f, 0.0f, 1.0f};
    std::vector<StructureBatch> const batches = {
        batch(0, 6, style_a),
        batch(6, 0, style_a),
        batch(6, 12, style_a),
    };
    std::vector<StructureBatch> const merged = mergeStructureBatches(batches);
    ASSERT_EQ(merged.size(), 1u);
    EXPECT_EQ(merged[0].first_index, 0u);
    EXPECT_EQ(merged[0].index_count, 18u);
}

TEST(MergeStructureBatchesTest, ASingleEmptyBatchYieldsEmpty) {
    EXPECT_TRUE(mergeStructureBatches({batch(0, 0, LayerRgba{})}).empty());
}

TEST(MergeStructureBatchesTest, TwoEqualStylesSeparatedByADifferentOneDoNotMerge) {
    LayerRgba const style_a{1.0f, 0.0f, 0.0f, 1.0f};
    LayerRgba const style_b{0.0f, 1.0f, 0.0f, 1.0f};
    std::vector<StructureBatch> const batches = {
        batch(0, 6, style_a),
        batch(6, 6, style_b),
        batch(12, 6, style_a),
    };
    std::vector<StructureBatch> const merged = mergeStructureBatches(batches);
    ASSERT_EQ(merged.size(), 3u);
    EXPECT_EQ(merged[0].style.fill_color, style_a);
    EXPECT_EQ(merged[1].style.fill_color, style_b);
    EXPECT_EQ(merged[2].style.fill_color, style_a);
}

TEST(MergeStructureBatchesTest, EqualFeatureLookAndEmissiveMerge) {
    LayerRgba const fill{0.5f, 0.5f, 0.5f, 1.0f};
    StructureBatch a = batch(0, 6, fill);
    a.feature = true;
    a.look = 2;
    a.emissive = 1.5f;
    StructureBatch b = a;
    b.first_index = 6;
    b.index_count = 9;
    std::vector<StructureBatch> const merged = mergeStructureBatches({a, b});
    ASSERT_EQ(merged.size(), 1u);
    EXPECT_EQ(merged[0].first_index, 0u);
    EXPECT_EQ(merged[0].index_count, 15u);
    EXPECT_TRUE(merged[0].feature);
    EXPECT_EQ(merged[0].look, 2);
    EXPECT_EQ(merged[0].emissive, 1.5f);
}

TEST(MergeStructureBatchesTest, DifferentFeatureLookOrEmissiveStayApart) {
    LayerRgba const fill{0.5f, 0.5f, 0.5f, 1.0f};
    StructureBatch const base = batch(0, 6, fill);
    StructureBatch feature = base;
    feature.feature = true;
    StructureBatch look = base;
    look.look = 1;
    StructureBatch emissive = base;
    emissive.emissive = 1.0f;
    for (StructureBatch other : {feature, look, emissive}) {
        other.first_index = 6;
        std::vector<StructureBatch> const merged = mergeStructureBatches({base, other});
        ASSERT_EQ(merged.size(), 2u);
        EXPECT_EQ(merged[0].index_count, 6u);
        EXPECT_EQ(merged[1].first_index, 6u);
        EXPECT_EQ(merged[1].feature, other.feature);
        EXPECT_EQ(merged[1].look, other.look);
        EXPECT_EQ(merged[1].emissive, other.emissive);
    }
}

TEST(MergeStructureBatchesTest, NeighboursThatDifferOnlyInTheOutlineSpawnZoneStayApart) {
    LayerRgba const fill{0.5f, 0.5f, 0.5f, 1.0f};
    StructureBatch a = batch(0, 6, fill);
    a.style.outline_spawn_zone = 0;
    StructureBatch b = batch(6, 9, fill);
    b.style.outline_spawn_zone = 1;
    std::vector<StructureBatch> const merged = mergeStructureBatches({a, b});
    ASSERT_EQ(merged.size(), 2u);
    EXPECT_EQ(merged[0].style.outline_spawn_zone, 0);
    EXPECT_EQ(merged[0].index_count, 6u);
    EXPECT_EQ(merged[1].style.outline_spawn_zone, 1);
    EXPECT_EQ(merged[1].index_count, 9u);
}

// --- outline parameters ---

TEST(MakeStructureFragUniformsTest, OutlineParamsAreCopiedInEveryOverviewAndFeatureCombination) {
    StructureOutlineParams const o{3.0f, 0.002f, 4.0f, 0.9f};
    for (bool overview : {false, true}) {
        for (bool feature : {false, true}) {
            StructureFragUniforms const u =
                makeStructureFragUniforms(0.0f, 0.0f, 0.0f, overview, HeightRangeMm{},
                                          StructureStyle{}, unbound::render::k_neutral_scene_light,
                                          unbound::render::noShadow(), feature, 1.5f, 1, o);
            EXPECT_EQ(u.outline_params[0], o.radius_px) << overview << feature;
            EXPECT_EQ(u.outline_params[1], o.footprint_per_mm) << overview << feature;
            EXPECT_EQ(u.outline_params[2], o.footprint_ortho_mm) << overview << feature;
            EXPECT_EQ(u.outline_params[3], o.crease_cos) << overview << feature;
        }
    }
}

TEST(MakeStructureFragUniformsTest, OutlineParamsDefaultToZero) {
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, StructureStyle{},
        unbound::render::k_neutral_scene_light, unbound::render::noShadow(), true, 1.0f, 2);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(u.outline_params[i], 0.0f) << i;
    }
}

StructureBatch outlineBatch(bool feature, float outline_alpha) {
    StructureBatch b;
    b.index_count = 3;
    b.feature = feature;
    b.style.outline_color.a = outline_alpha;
    return b;
}

TEST(StructureOutlinesWantedTest, EmptySpanWantsNone) {
    EXPECT_FALSE(structureOutlinesWanted({}, false));
    EXPECT_FALSE(structureOutlinesWanted({}, true));
}

TEST(StructureOutlinesWantedTest, FeatureBatchesAloneWantNoneEvenWithAnOutlineOrInOverview) {
    std::array<StructureBatch, 2> const b{outlineBatch(true, 1.0f), outlineBatch(true, 0.0f)};
    EXPECT_FALSE(structureOutlinesWanted(b, false));
    EXPECT_FALSE(structureOutlinesWanted(b, true));
}

TEST(StructureOutlinesWantedTest, AStructureWithoutAnOutlineWantsOneOnlyInOverview) {
    std::array<StructureBatch, 2> const b{outlineBatch(true, 1.0f), outlineBatch(false, 0.0f)};
    EXPECT_FALSE(structureOutlinesWanted(b, false));
    EXPECT_TRUE(structureOutlinesWanted(b, true));
}

TEST(StructureOutlinesWantedTest, AStructureWithAnOutlineWantsOneInBothModes) {
    std::array<StructureBatch, 1> const b{outlineBatch(false, 0.5f)};
    EXPECT_TRUE(structureOutlinesWanted(b, false));
    EXPECT_TRUE(structureOutlinesWanted(b, true));
}

TEST(StructureOutlinesWantedTest, AMarkedStructureWithoutAnOutlineWantsOneWhileItsZoneIsOwned) {
    std::array<StructureBatch, 2> b{outlineBatch(false, 0.0f), outlineBatch(false, 0.0f)};
    b[1].style.outline_spawn_zone = 1;
    std::uint8_t const owned[] = {k_zone_neutral, 2};
    std::uint8_t const neutral[] = {2, k_zone_neutral};
    EXPECT_TRUE(structureOutlinesWanted(b, false, owned));
    EXPECT_FALSE(structureOutlinesWanted(b, false, neutral));
    EXPECT_FALSE(structureOutlinesWanted(b, false)) << "without a list";
}

TEST(StructureOutlinesWantedTest, AMarkedFeatureBatchWantsNoneWhileItsZoneIsOwned) {
    std::array<StructureBatch, 1> b{outlineBatch(true, 0.0f)};
    b[0].style.outline_spawn_zone = 0;
    std::uint8_t const owned[] = {1};
    EXPECT_FALSE(structureOutlinesWanted(b, false, owned));
    EXPECT_FALSE(structureOutlinesWanted(b, true, owned));
}

TEST(StructureOutlineParamsTest, RadiusFollowsOutlineRadiusPx) {
    for (std::uint32_t h : {0u, 720u, 1080u, 1440u, 2160u}) {
        EXPECT_EQ(structureOutlineParams(h, DetailScale{1000.0, 0.0}).radius_px,
                  static_cast<float>(outlineRadiusPx(h)))
            << h;
    }
}

TEST(StructureOutlineParamsTest, PerspectiveSetsThePerMmFootprintOnly) {
    StructureOutlineParams const o = structureOutlineParams(1080, DetailScale{800.0, 0.0});
    EXPECT_FLOAT_EQ(o.footprint_per_mm, 1.0f / 800.0f);
    EXPECT_EQ(o.footprint_ortho_mm, 0.0f);
}

TEST(StructureOutlineParamsTest, OrthographicSetsTheOrthoFootprintOnly) {
    StructureOutlineParams const o = structureOutlineParams(1080, DetailScale{800.0, 0.25});
    EXPECT_EQ(o.footprint_per_mm, 0.0f);
    EXPECT_FLOAT_EQ(o.footprint_ortho_mm, 1.0f / 0.25f);
}

TEST(StructureOutlineParamsTest, UnsetScaleGivesNoFootprint) {
    StructureOutlineParams const o = structureOutlineParams(720, DetailScale{});
    EXPECT_EQ(o.footprint_per_mm, 0.0f);
    EXPECT_EQ(o.footprint_ortho_mm, 0.0f);
}

TEST(StructureOutlineParamsTest, CreaseCosineIsTheCosineOfTheCreaseAngle) {
    StructureOutlineParams const o = structureOutlineParams(720, DetailScale{800.0, 0.0});
    EXPECT_FLOAT_EQ(o.crease_cos,
                    static_cast<float>(std::cos(k_outline_crease_deg * std::numbers::pi / 180.0)));
}

}  // namespace
}  // namespace unbound::render3d
