#include "src/unbound/render/segment_font.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"

namespace unbound::render {
namespace {

TEST(GlyphMask, EveryPrintableNonSpaceHasAMask) {
    for (int c = 0x21; c <= 0x7E; ++c) {
        EXPECT_NE(glyphMask(static_cast<char>(c)), 0U) << "char " << c;
    }
}

TEST(GlyphMask, SpaceIsEmpty) { EXPECT_EQ(glyphMask(' '), 0U); }

TEST(GlyphMask, NonPrintableBytesAreEmpty) {
    EXPECT_EQ(glyphMask('\0'), 0U);
    EXPECT_EQ(glyphMask('\n'), 0U);
    EXPECT_EQ(glyphMask(static_cast<char>(0x1F)), 0U);
    EXPECT_EQ(glyphMask(static_cast<char>(0x7F)), 0U);
    EXPECT_EQ(glyphMask(static_cast<char>(0x80)), 0U);
    EXPECT_EQ(glyphMask(static_cast<char>(0xFF)), 0U);
}

TEST(GlyphMask, LowercaseSharesUppercase) {
    for (char c = 'a'; c <= 'z'; ++c) {
        EXPECT_EQ(glyphMask(c), glyphMask(static_cast<char>(c - 'a' + 'A'))) << c;
    }
}

TEST(GlyphMask, LettersAndDigitsArePairwiseDistinct) {
    std::string chars;
    for (char c = 'A'; c <= 'Z'; ++c) {
        chars += c;
    }
    for (char c = '0'; c <= '9'; ++c) {
        chars += c;
    }
    for (std::size_t i = 0; i < chars.size(); ++i) {
        for (std::size_t j = i + 1; j < chars.size(); ++j) {
            EXPECT_NE(glyphMask(chars[i]), glyphMask(chars[j])) << chars[i] << " vs " << chars[j];
        }
    }
}

TEST(GlyphMask, UsesOnlyTheSegmentBits) {
    std::uint32_t const all = (1U << static_cast<unsigned>(GlyphSegment::k_count)) - 1U;
    for (int c = 0; c < 256; ++c) {
        EXPECT_EQ(glyphMask(static_cast<char>(c)) & ~all, 0U) << "char " << c;
    }
}

TEST(GlyphStrokes, OneStrokePerSetSegmentInsideTheCell) {
    for (int c = 0x20; c <= 0x7E; ++c) {
        auto const ch = static_cast<char>(c);
        std::vector<GlyphStroke> const strokes = glyphStrokes(ch);
        EXPECT_EQ(strokes.size(), static_cast<std::size_t>(std::popcount(glyphMask(ch))))
            << "char " << c;
        for (GlyphStroke const& s : strokes) {
            for (double v : {s.x0, s.y0, s.x1, s.y1}) {
                EXPECT_GE(v, 0.0) << "char " << c;
                EXPECT_LE(v, 1.0) << "char " << c;
            }
        }
    }
}

TEST(GlyphStrokes, EmptyMaskGivesNoStrokes) {
    EXPECT_TRUE(glyphStrokes(' ').empty());
    EXPECT_TRUE(glyphStrokes('\0').empty());
}

TEST(GlyphStrokes, DotIsZeroLength) {
    std::uint32_t const dp = 1U << static_cast<unsigned>(GlyphSegment::k_dp);
    bool found = false;
    for (int c = 0x21; c <= 0x7E; ++c) {
        auto const ch = static_cast<char>(c);
        if ((glyphMask(ch) & dp) == 0U) {
            continue;
        }
        found = true;
        GlyphStroke const s = glyphStrokes(ch).back();  // segment order: dp is last
        EXPECT_DOUBLE_EQ(s.x0, s.x1) << "char " << c;
        EXPECT_DOUBLE_EQ(s.y0, s.y1) << "char " << c;
    }
    EXPECT_TRUE(found);
}

}  // namespace
}  // namespace unbound::render
