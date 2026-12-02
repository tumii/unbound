/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/segment_font.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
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

TEST(GlyphMask, OnlyDAndBUseTheBevelSegments) {
    std::uint32_t const bevel = (1U << static_cast<unsigned>(GlyphSegment::k_bevel_upper)) |
                                (1U << static_cast<unsigned>(GlyphSegment::k_right_mid)) |
                                (1U << static_cast<unsigned>(GlyphSegment::k_bevel_lower));
    for (int c = 0; c < 256; ++c) {
        auto const ch = static_cast<char>(c);
        bool const d_or_b = ch == 'D' || ch == 'B' || ch == 'd' || ch == 'b';
        if (!d_or_b) {
            EXPECT_EQ(glyphMask(ch) & bevel, 0U) << "char " << c;
        }
    }
    EXPECT_NE(glyphMask('D') & bevel, 0U);
    EXPECT_NE(glyphMask('B') & bevel, 0U);
}

std::uint32_t bits(std::initializer_list<GlyphSegment> segs) {
    std::uint32_t m = 0;
    for (GlyphSegment s : segs) {
        m |= 1U << static_cast<unsigned>(s);
    }
    return m;
}

TEST(GlyphMask, DAndBAreTheDocumentedOutlines) {
    using enum GlyphSegment;
    std::uint32_t const d = bits({k_a1, k_d1, k_e, k_f, k_bevel_upper, k_right_mid, k_bevel_lower});
    EXPECT_EQ(glyphMask('D'), d);
    EXPECT_EQ(glyphMask('d'), d);
    EXPECT_EQ(glyphMask('B'), d | bits({k_g1, k_g2}));
    EXPECT_EQ(glyphMask('b'), d | bits({k_g1, k_g2}));
}

TEST(GlyphMask, LookalikesDiffer) {
    EXPECT_NE(glyphMask('D'), glyphMask('O'));
    EXPECT_NE(glyphMask('D'), glyphMask('0'));
    EXPECT_NE(glyphMask('D'), glyphMask('Q'));
    EXPECT_NE(glyphMask('B'), glyphMask('8'));
}

// The bevel strokes join into the documented right side: (0.5, 1) -> (1, 0.6) -> (1, 0.4) ->
// (0.5, 0), endpoints in either direction.
TEST(GlyphStrokes, BevelSegmentsTraceTheDocumentedRightSide) {
    struct Seg {
        GlyphSegment seg;
        double ax, ay, bx, by;
    };
    Seg const expected[] = {{GlyphSegment::k_bevel_upper, 0.5, 1.0, 1.0, 0.6},
                            {GlyphSegment::k_right_mid, 1.0, 0.6, 1.0, 0.4},
                            {GlyphSegment::k_bevel_lower, 1.0, 0.4, 0.5, 0.0}};
    for (char ch : {'D', 'B'}) {
        std::uint32_t const mask = glyphMask(ch);
        std::vector<GlyphStroke> const strokes = glyphStrokes(ch);
        for (Seg const& e : expected) {
            auto const bit = static_cast<unsigned>(e.seg);
            ASSERT_NE(mask & (1U << bit), 0U) << ch << " misses segment " << bit;
            // Strokes come one per set segment in segment order.
            std::size_t const index =
                static_cast<std::size_t>(std::popcount(mask & ((1U << bit) - 1U)));
            ASSERT_LT(index, strokes.size());
            GlyphStroke const s = strokes[index];
            bool const forward = std::abs(s.x0 - e.ax) < 1e-9 && std::abs(s.y0 - e.ay) < 1e-9 &&
                                 std::abs(s.x1 - e.bx) < 1e-9 && std::abs(s.y1 - e.by) < 1e-9;
            bool const backward = std::abs(s.x0 - e.bx) < 1e-9 && std::abs(s.y0 - e.by) < 1e-9 &&
                                  std::abs(s.x1 - e.ax) < 1e-9 && std::abs(s.y1 - e.ay) < 1e-9;
            EXPECT_TRUE(forward || backward) << ch << " segment " << bit;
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
