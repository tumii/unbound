#include "src/unbound/render/bounds_grid_renderer.hpp"

#include "gtest/gtest.h"
#include "src/unbound/render/bounds_grid_tuning.hpp"

namespace unbound::render3d {
namespace {

TEST(BoundsGridFragUniformsTest, StructSizeMatchesTheFiveVec4Layout) {
    EXPECT_EQ(sizeof(BoundsGridFragUniforms), 80u);
}

TEST(MakeBoundsGridFragUniformsTest, OverviewFlagLandsInFocusPosW) {
    BoundsStyle const style;
    BoundsGridFragUniforms const on =
        makeBoundsGridFragUniforms(0.0f, 0.0f, 0.0f, true, style, 0.0f, 0.0f, 0.0f, PlayBoundsMm{});
    BoundsGridFragUniforms const off = makeBoundsGridFragUniforms(0.0f, 0.0f, 0.0f, false, style,
                                                                  0.0f, 0.0f, 0.0f, PlayBoundsMm{});
    EXPECT_FLOAT_EQ(on.focus_pos_mm[3], 1.0f);
    EXPECT_FLOAT_EQ(off.focus_pos_mm[3], 0.0f);
}

TEST(MakeBoundsGridFragUniformsTest, PacksTheFocusPosition) {
    BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(
        1000.0f, -2000.0f, 3000.0f, false, BoundsStyle{}, 0.0f, 0.0f, 0.0f, PlayBoundsMm{});
    EXPECT_FLOAT_EQ(u.focus_pos_mm[0], 1000.0f);
    EXPECT_FLOAT_EQ(u.focus_pos_mm[1], -2000.0f);
    EXPECT_FLOAT_EQ(u.focus_pos_mm[2], 3000.0f);
}

TEST(MakeBoundsGridFragUniformsTest, PacksTheStyleColourInOrder) {
    BoundsStyle style;
    style.color = LayerRgba{0.1f, 0.2f, 0.3f, 0.4f};
    BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(0.0f, 0.0f, 0.0f, false, style,
                                                                0.0f, 0.0f, 0.0f, PlayBoundsMm{});
    EXPECT_FLOAT_EQ(u.color[0], 0.1f);
    EXPECT_FLOAT_EQ(u.color[1], 0.2f);
    EXPECT_FLOAT_EQ(u.color[2], 0.3f);
    EXPECT_FLOAT_EQ(u.color[3], 0.4f);
}

TEST(MakeBoundsGridFragUniformsTest, PacksSpacingAndTheHostFadeConstants) {
    BoundsStyle style;
    style.grid_spacing_mm = 2000.0;
    BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(0.0f, 0.0f, 0.0f, false, style,
                                                                0.0f, 0.0f, 0.0f, PlayBoundsMm{});
    EXPECT_FLOAT_EQ(u.params[0], 2000.0f);
    EXPECT_FLOAT_EQ(u.params[1], static_cast<float>(unbound::render::k_bounds_fade_start_mm));
    EXPECT_FLOAT_EQ(u.params[2], static_cast<float>(unbound::render::k_bounds_fade_full_mm));
    EXPECT_FLOAT_EQ(u.params[3], 0.0f);
}

TEST(MakeBoundsGridFragUniformsTest, PacksTheCameraPosition) {
    BoundsGridFragUniforms const u = makeBoundsGridFragUniforms(
        0.0f, 0.0f, 0.0f, false, BoundsStyle{}, 4000.0f, -5000.0f, 6000.0f, PlayBoundsMm{});
    EXPECT_FLOAT_EQ(u.camera_pos_mm[0], 4000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[1], -5000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[2], 6000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[3], 0.0f);
}

}  // namespace
}  // namespace unbound::render3d
