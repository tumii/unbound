/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_common.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

// matchStripHasContent: the top-centre match strip has content only for a slice-wars front label
// a spectator's queue line or shootout next-round rows; `show` and the banner fields do not count.
namespace unbound::render {
namespace {

TEST(MatchStripHasContentTest, DefaultShownViewHasNoContent) {
    MatchHudView match;
    match.show = true;
    EXPECT_FALSE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, FrontLabelIsContent) {
    MatchHudView match;
    match.show = true;
    match.front_label = "front";
    EXPECT_TRUE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, SpectatingAloneIsNotContent) {
    MatchHudView match;
    match.show = true;
    match.spectating = true;
    EXPECT_FALSE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, BannerAloneIsNotContent) {
    MatchHudView match;
    match.show = true;
    match.banner_text = "round 1";
    match.banner_alpha = 1.0f;
    EXPECT_FALSE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, ShootoutLineRowsAreContent) {
    MatchHudView match;
    match.show = true;
    match.shootout_line_rows = {"CORE: Ann > Bob"};
    EXPECT_TRUE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, EmptyShootoutLineRowsAreNotContent) {
    MatchHudView match;
    match.show = true;
    match.shootout_line_rows.clear();
    EXPECT_FALSE(matchStripHasContent(match));
}

TEST(MatchStripHasContentTest, IgnoresShow) {
    MatchHudView match;
    match.show = false;
    match.front_label = "front: slice 3/5";
    EXPECT_TRUE(matchStripHasContent(match));
}

// hitMarkerColor: the plain marker keeps k_hitmarker_color; a blocked one takes the buckler's rgb.
U8 channel(ImU32 c, int shift) { return static_cast<U8>((c >> shift) & 0xFF); }

TEST(HitMarkerColorTest, AnUnblockedHitIsTheHitMarkerColour) {
    EXPECT_EQ(hitMarkerColor(false), k_hitmarker_color);
}

TEST(HitMarkerColorTest, ABlockedHitIsTheBucklersRgbAtTheHitMarkerAlpha) {
    ImU32 const c = hitMarkerColor(true);
    Color const buckler = weapon::color(weapon::WeaponType::k_buckler);
    EXPECT_EQ(channel(c, IM_COL32_R_SHIFT), buckler.r);
    EXPECT_EQ(channel(c, IM_COL32_G_SHIFT), buckler.g);
    EXPECT_EQ(channel(c, IM_COL32_B_SHIFT), buckler.b);
    EXPECT_EQ(channel(c, IM_COL32_A_SHIFT), channel(k_hitmarker_color, IM_COL32_A_SHIFT));
}

TEST(HitMarkerColorTest, TheTwoColoursDiffer) {
    EXPECT_NE(hitMarkerColor(true), hitMarkerColor(false));
}

}  // namespace
}  // namespace unbound::render
