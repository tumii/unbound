#include "src/unbound/render/hud_common.hpp"

#include <gtest/gtest.h>

#include "src/unbound/render/renderer_api.hpp"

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

TEST(MatchStripHasContentTest, SpectatingIsContent) {
    MatchHudView match;
    match.show = true;
    match.spectating = true;
    EXPECT_TRUE(matchStripHasContent(match));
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
    match.spectating = true;
    EXPECT_TRUE(matchStripHasContent(match));
}

}  // namespace
}  // namespace unbound::render
