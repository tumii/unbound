/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/feed_glyph.hpp"

#include <gtest/gtest.h>

// feed_glyph.hpp's own Doxygen: feedGlyphWidth's relations per glyph (0 for k_none, one font for
// the two arrow halves, one shared end-cell width for skull, flag and blank, wider than an arrow
// half and proportional to the font).
namespace unbound::render {
namespace {

constexpr float k_fonts[] = {13.0f, 16.0f};

TEST(FeedGlyphWidthTest, NoneIsZeroAtEveryFont) {
    for (float const font : k_fonts) EXPECT_FLOAT_EQ(feedGlyphWidth(FeedGlyph::k_none, font), 0.0f);
}

TEST(FeedGlyphWidthTest, ArrowHalvesAreOneFontWide) {
    for (float const font : k_fonts) {
        EXPECT_FLOAT_EQ(feedGlyphWidth(FeedGlyph::k_arrow_shaft, font), font) << font;
        EXPECT_FLOAT_EQ(feedGlyphWidth(FeedGlyph::k_arrow_head, font), font) << font;
    }
}

TEST(FeedGlyphWidthTest, SkullFlagAndBlankShareOneEndCellWiderThanAFont) {
    for (float const font : k_fonts) {
        float const skull = feedGlyphWidth(FeedGlyph::k_skull, font);
        EXPECT_FLOAT_EQ(feedGlyphWidth(FeedGlyph::k_flag, font), skull) << font;
        EXPECT_FLOAT_EQ(feedGlyphWidth(FeedGlyph::k_blank, font), skull) << font;
        EXPECT_GT(skull, font) << "a lead in front of a font-sized symbol";
    }
}

TEST(FeedGlyphWidthTest, EveryWidthScalesWithTheFont) {
    for (FeedGlyph const g : {FeedGlyph::k_arrow_shaft, FeedGlyph::k_arrow_head, FeedGlyph::k_skull,
                              FeedGlyph::k_flag, FeedGlyph::k_blank}) {
        EXPECT_FLOAT_EQ(feedGlyphWidth(g, 26.0f), 2.0f * feedGlyphWidth(g, 13.0f))
            << static_cast<int>(g);
    }
}

TEST(FeedGlyphWidthTest, IsUsableAtCompileTime) {
    static_assert(feedGlyphWidth(FeedGlyph::k_none, 13.0f) == 0.0f);
    static_assert(feedGlyphWidth(FeedGlyph::k_skull, 13.0f) ==
                  feedGlyphWidth(FeedGlyph::k_flag, 13.0f));
}

}  // namespace
}  // namespace unbound::render
