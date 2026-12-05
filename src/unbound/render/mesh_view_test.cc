/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/mesh_view.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string_view>

#include "src/unbound/render/entity_shader_uniforms.hpp"
#include "src/unbound/render/mesh_view_uniforms.hpp"

namespace {

using unbound::render::MeshView;
using unbound::render::meshViewFromToken;
using unbound::render::meshViewToken;
using unbound::render3d::applyMeshView;
using unbound::render3d::EntityFragUniforms;
using unbound::render3d::EntityLighting;
using unbound::render3d::k_clay_color;
using unbound::render3d::k_clay_entity_lighting;
using unbound::render3d::k_suit_lighting;
using unbound::render3d::k_unlit_entity_lighting;
using unbound::render3d::k_wireframe_color;
using unbound::render3d::setFragLighting;

constexpr MeshView k_views[]{MeshView::k_shaded, MeshView::k_wireframe, MeshView::k_clay};

TEST(MeshViewTokenTest, EveryViewRoundTripsThroughItsToken) {
    for (MeshView const view : k_views) {
        EXPECT_EQ(meshViewFromToken(meshViewToken(view)), std::optional<MeshView>(view));
    }
}

TEST(MeshViewTokenTest, TheThreeTokensMapToTheirViews) {
    EXPECT_EQ(meshViewFromToken("shaded"), std::optional<MeshView>(MeshView::k_shaded));
    EXPECT_EQ(meshViewFromToken("wireframe"), std::optional<MeshView>(MeshView::k_wireframe));
    EXPECT_EQ(meshViewFromToken("clay"), std::optional<MeshView>(MeshView::k_clay));
}

TEST(MeshViewTokenTest, AnyOtherTokenIsNullopt) {
    for (std::string_view const token :
         {"", "Shaded", "WIREFRAME", "clay ", " clay", "wire", "normals"}) {
        EXPECT_EQ(meshViewFromToken(token), std::nullopt) << "'" << token << "'";
    }
}

TEST(MeshViewTokenTest, AnOutOfRangeViewIsShaded) {
    EXPECT_EQ(meshViewToken(static_cast<MeshView>(200)), "shaded");
}

TEST(MeshViewTokenTest, TheConversionsAreConstantExpressions) {
    static_assert(meshViewFromToken("clay") == MeshView::k_clay);
    static_assert(meshViewToken(MeshView::k_wireframe) == "wireframe");
}

// Every field a distinct non-zero number.
EntityFragUniforms distinctUniforms() {
    EntityFragUniforms u{};
    float next = 1.0f;
    for (float& f : u.palette) f = next++;
    for (float& f : u.glow) f = next++;
    for (float& f : u.tone_glow) f = next++;
    for (float& f : u.light) f = next++;
    for (float& f : u.tone_specular) f = next++;
    for (float& f : u.view) f = next++;
    for (float& f : u.clip) f = next++;
    for (float& f : u.exposure) f = next++;
    return u;
}

void expectArraysEqual(float const* a, float const* b, int n, char const* what) {
    for (int i = 0; i < n; ++i) EXPECT_EQ(a[i], b[i]) << what << "[" << i << "]";
}

void expectAllZero(float const* a, int n, char const* what) {
    for (int i = 0; i < n; ++i) EXPECT_EQ(a[i], 0.0f) << what << "[" << i << "]";
}

void expectPaletteIs(EntityFragUniforms const& u, float const color[4]) {
    for (int tone = 0; tone < 4; ++tone) {
        for (int c = 0; c < 4; ++c) {
            EXPECT_EQ(u.palette[tone * 4 + c], color[c]) << "tone " << tone << " channel " << c;
        }
    }
}

void expectLightingIs(EntityFragUniforms const& u, EntityLighting const& lighting) {
    EntityFragUniforms expected = distinctUniforms();
    setFragLighting(expected, lighting);
    expectArraysEqual(u.light, expected.light, 4, "light");
    expectArraysEqual(u.tone_specular, expected.tone_specular, 4, "tone_specular");
    expectArraysEqual(u.exposure, expected.exposure, 4, "exposure");
}

TEST(ApplyMeshViewTest, ShadedChangesNothing) {
    EntityFragUniforms const before = distinctUniforms();
    EntityFragUniforms after = before;
    applyMeshView(after, MeshView::k_shaded);
    expectArraysEqual(after.palette, before.palette, 16, "palette");
    expectArraysEqual(after.glow, before.glow, 4, "glow");
    expectArraysEqual(after.tone_glow, before.tone_glow, 4, "tone_glow");
    expectArraysEqual(after.light, before.light, 4, "light");
    expectArraysEqual(after.tone_specular, before.tone_specular, 4, "tone_specular");
    expectArraysEqual(after.view, before.view, 4, "view");
    expectArraysEqual(after.clip, before.clip, 4, "clip");
    expectArraysEqual(after.exposure, before.exposure, 4, "exposure");
}

TEST(ApplyMeshViewTest, WireframeIsPaleUnlitAndPatternless) {
    EntityFragUniforms const before = distinctUniforms();
    EntityFragUniforms after = before;
    applyMeshView(after, MeshView::k_wireframe);
    expectPaletteIs(after, k_wireframe_color);
    expectAllZero(after.glow, 4, "glow");
    expectAllZero(after.tone_glow, 4, "tone_glow");
    expectLightingIs(after, k_unlit_entity_lighting);
    expectAllZero(after.view, 4, "view");
    expectArraysEqual(after.clip, before.clip, 4, "clip");
}

TEST(ApplyMeshViewTest, ClayIsOneLitGreyKeepingTheViewDirection) {
    EntityFragUniforms const before = distinctUniforms();
    EntityFragUniforms after = before;
    applyMeshView(after, MeshView::k_clay);
    expectPaletteIs(after, k_clay_color);
    expectAllZero(after.glow, 4, "glow");
    expectAllZero(after.tone_glow, 4, "tone_glow");
    expectLightingIs(after, k_clay_entity_lighting);
    expectArraysEqual(after.view, before.view, 3, "view");
    EXPECT_EQ(after.view[3], 0.0f);
    expectArraysEqual(after.clip, before.clip, 4, "clip");
}

TEST(ApplyMeshViewTest, IsUsableInConstantExpressions) {
    constexpr float k_wire_red = [] {
        EntityFragUniforms u{};
        u.palette[0] = 0.1f;
        applyMeshView(u, MeshView::k_wireframe);
        return u.palette[0];
    }();
    static_assert(k_wire_red == k_wireframe_color[0]);
}

TEST(MeshViewConstantsTest, ClayLightingHasSkyAboveGroundAKeyLightAndEqualHighlights) {
    EXPECT_LT(k_clay_entity_lighting.ambient_ground, k_clay_entity_lighting.ambient_sky);
    EXPECT_GT(k_clay_entity_lighting.diffuse, 0.0f);
    EXPECT_GT(k_clay_entity_lighting.tone_specular[0], 0.0f);
    for (int tone = 1; tone < 4; ++tone) {
        EXPECT_EQ(k_clay_entity_lighting.tone_specular[tone],
                  k_clay_entity_lighting.tone_specular[0]);
    }
}

TEST(MeshViewConstantsTest, BothInspectionLightingsHaveNoExposureGainAndNoSoftCap) {
    for (EntityLighting const& lighting : {k_clay_entity_lighting, k_unlit_entity_lighting}) {
        EXPECT_EQ(lighting.exposure, 1.0f);
        EXPECT_LE(lighting.white, 0.0f);
    }
}

// The suit's exposure gain does not leak into either inspection view.
TEST(ApplyMeshViewTest, NeitherViewKeepsTheSuitExposure) {
    for (MeshView const view : {MeshView::k_wireframe, MeshView::k_clay}) {
        EntityFragUniforms u = distinctUniforms();
        setFragLighting(u, k_suit_lighting);
        applyMeshView(u, view);
        EXPECT_EQ(u.exposure[0], 1.0f) << meshViewToken(view);
        EXPECT_LE(u.exposure[1], 0.0f) << meshViewToken(view);
    }
}

TEST(MeshViewConstantsTest, BothColoursAreOpaqueGreys) {
    for (float const* color : {k_wireframe_color, k_clay_color}) {
        EXPECT_EQ(color[3], 1.0f);
        EXPECT_EQ(color[0], color[1]);
        EXPECT_EQ(color[1], color[2]);
    }
}

}  // namespace
