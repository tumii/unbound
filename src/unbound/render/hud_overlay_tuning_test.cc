/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_overlay_tuning.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include "unbound/common/color.hpp"

namespace unbound::render {
namespace {

// k_hurt_ring_color's own comment: the hit marker's red, derived from k_hitmarker_color's r, g, b.
TEST(HurtRingColorTest, ChannelsAreTheHitMarkersOwn) {
    EXPECT_EQ(k_hurt_ring_color.r, (k_hitmarker_color >> IM_COL32_R_SHIFT) & 0xFF);
    EXPECT_EQ(k_hurt_ring_color.g, (k_hitmarker_color >> IM_COL32_G_SHIFT) & 0xFF);
    EXPECT_EQ(k_hurt_ring_color.b, (k_hitmarker_color >> IM_COL32_B_SHIFT) & 0xFF);
}

}  // namespace
}  // namespace unbound::render
