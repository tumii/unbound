/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_vertex.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>

// mailTone, paletteToneOf, mailAxisOf and meshAxisVector against entity_vertex.hpp: round trips,
// the plain tones untouched, the six signed unit axes.
namespace unbound::render3d {
namespace {

constexpr std::array<MeshTone, 4> k_tones = {MeshTone::k_primary, MeshTone::k_secondary,
                                             MeshTone::k_undersuit, MeshTone::k_emissive};
constexpr std::array<MeshAxis, 6> k_axes = {MeshAxis::k_pos_x, MeshAxis::k_neg_x,
                                            MeshAxis::k_pos_y, MeshAxis::k_neg_y,
                                            MeshAxis::k_pos_z, MeshAxis::k_neg_z};

TEST(MailToneTest, EveryToneAndAxisRoundTrips) {
    for (MeshTone const tone : k_tones) {
        for (MeshAxis const axis : k_axes) {
            std::uint32_t const t = mailTone(tone, axis);
            EXPECT_EQ(paletteToneOf(t), tone);
            ASSERT_TRUE(mailAxisOf(t).has_value());
            EXPECT_EQ(*mailAxisOf(t), axis);
            EXPECT_NE(t & k_tone_mail_bit, 0u);
        }
    }
}

TEST(MailToneTest, DistinctToneAxisPairsGiveDistinctTones) {
    for (MeshTone const a : k_tones) {
        for (MeshAxis const x : k_axes) {
            for (MeshTone const b : k_tones) {
                for (MeshAxis const y : k_axes) {
                    if (a == b && x == y) continue;
                    EXPECT_NE(mailTone(a, x), mailTone(b, y));
                }
            }
        }
    }
}

TEST(MailToneTest, APlainToneIsItsOwnPaletteIndexWithoutAMailAxis) {
    for (MeshTone const tone : k_tones) {
        auto const t = static_cast<std::uint32_t>(tone);
        EXPECT_EQ(paletteToneOf(t), tone);
        EXPECT_FALSE(mailAxisOf(t).has_value());
    }
}

TEST(SelfGlowBitTest, DiffersFromThePaletteMailAndAxisBits) {
    EXPECT_EQ(k_tone_self_glow_bit & k_tone_palette_mask, 0u);
    EXPECT_EQ(k_tone_self_glow_bit & k_tone_mail_bit, 0u);
    EXPECT_EQ(k_tone_self_glow_bit & (k_tone_mail_axis_mask << k_tone_mail_axis_shift), 0u);
}

TEST(SelfGlowBitTest, APlainToneKeepsItsPaletteIndexAndStaysWithoutAMailAxis) {
    for (MeshTone const tone : k_tones) {
        std::uint32_t const t = static_cast<std::uint32_t>(tone) | k_tone_self_glow_bit;
        EXPECT_EQ(paletteToneOf(t), tone);
        EXPECT_FALSE(mailAxisOf(t).has_value());
    }
}

TEST(SelfGlowBitTest, AMailToneKeepsItsPaletteIndexAndAxis) {
    for (MeshTone const tone : k_tones) {
        for (MeshAxis const axis : k_axes) {
            std::uint32_t const t = mailTone(tone, axis) | k_tone_self_glow_bit;
            EXPECT_EQ(paletteToneOf(t), tone);
            ASSERT_TRUE(mailAxisOf(t).has_value());
            EXPECT_EQ(*mailAxisOf(t), axis);
        }
    }
}

TEST(EmberToneTest, TheBitDiffersFromEveryOtherToneBit) {
    EXPECT_EQ(k_tone_ember_bit & k_tone_palette_mask, 0u);
    EXPECT_EQ(k_tone_ember_bit & k_tone_mail_bit, 0u);
    EXPECT_EQ(k_tone_ember_bit & (k_tone_mail_axis_mask << k_tone_mail_axis_shift), 0u);
    EXPECT_EQ(k_tone_ember_bit & k_tone_self_glow_bit, 0u);
}

TEST(EmberToneTest, AnEmberIsTheEmissivePaletteEntryWithTheBitAndNoMail) {
    auto const ember = static_cast<std::uint32_t>(MeshTone::k_ember);
    EXPECT_EQ(ember, static_cast<std::uint32_t>(MeshTone::k_emissive) | k_tone_ember_bit);
    EXPECT_EQ(paletteToneOf(ember), MeshTone::k_emissive);
    EXPECT_FALSE(mailAxisOf(ember).has_value());
}

TEST(EmberToneTest, TheWeightLiesBetweenADarkPlateAndTheFullGlow) {
    EXPECT_GT(k_tone_ember_weight, 0.0f);
    EXPECT_LT(k_tone_ember_weight, 1.0f);
}

TEST(MeshAxisVectorTest, TheSixAreTheSignedUnitAxes) {
    std::array<std::array<float, 3>, 6> const expected = {
        {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    for (std::size_t i = 0; i < k_axes.size(); ++i) {
        std::array<float, 3> const v = meshAxisVector(k_axes[i]);
        EXPECT_FLOAT_EQ(std::hypot(v[0], v[1], v[2]), 1.0f) << i;
        EXPECT_EQ(v, expected[i]) << i;
    }
}

// The shader's mirrors of the tone weights, read from its source.
TEST(EntityVertexShaderTest, TheShaderMirrorsTheToneWeights) {
    char const* const root = std::getenv("TEST_SRCDIR");
    ASSERT_NE(root, nullptr);
    std::ifstream file(std::string(root) + "/_main/src/unbound/render/shaders/entity.frag");
    ASSERT_TRUE(file.good());
    std::stringstream source;
    source << file.rdbuf();
    auto const mirrored = [&](std::string const& name) {
        std::string const text = source.str();
        std::size_t const at = text.find("const float " + name + " = ");
        if (at == std::string::npos) {
            ADD_FAILURE() << name << " is not in the shader";
            return std::numeric_limits<float>::quiet_NaN();
        }
        return std::strtof(text.c_str() + at + name.size() + 15, nullptr);
    };
    EXPECT_FLOAT_EQ(mirrored("k_tone_ember_weight"), k_tone_ember_weight);
    EXPECT_FLOAT_EQ(mirrored("k_tone_self_glow_weight"), k_tone_self_glow_weight);
}

// --- blendTone / blendWeightOf / blendLeftOf ---

constexpr std::uint32_t k_blend_bits = 0x1FF00u;
constexpr double k_half_step = 0.5 / 255.0;

TEST(BlendToneTest, WeightZeroClearsTheBlendBitsForEitherSide) {
    std::uint32_t const t = 0xFFFFFFFFu;
    for (bool const left : {false, true}) {
        EXPECT_EQ(blendTone(t, 0.0, left), t & ~k_blend_bits);
        EXPECT_EQ(blendWeightOf(blendTone(t, 0.0, left)), 0.0);
        EXPECT_FALSE(blendLeftOf(blendTone(t, 0.0, left)));
    }
}

TEST(BlendToneTest, WeightOneIsTheFullByteAndOneBack) {
    for (bool const left : {false, true}) {
        std::uint32_t const t = blendTone(0u, 1.0, left);
        EXPECT_EQ((t >> k_tone_blend_shift) & k_tone_blend_mask, k_tone_blend_mask);
        EXPECT_EQ(blendWeightOf(t), 1.0);
        EXPECT_EQ(blendLeftOf(t), left);
    }
}

TEST(BlendToneTest, HalfWeightRoundTripsWithinHalfAStep) {
    EXPECT_NEAR(blendWeightOf(blendTone(0u, 0.5, false)), 0.5, k_half_step);
    EXPECT_NEAR(blendWeightOf(blendTone(0u, 0.5, true)), 0.5, k_half_step);
    EXPECT_TRUE(blendLeftOf(blendTone(0u, 0.5, true)));
    EXPECT_FALSE(blendLeftOf(blendTone(0u, 0.5, false)));
}

TEST(BlendToneTest, WeightsOutsideTheUnitIntervalAreClamped) {
    for (bool const left : {false, true}) {
        EXPECT_EQ(blendTone(0x5Au, -0.3, left), blendTone(0x5Au, 0.0, left));
        EXPECT_EQ(blendTone(0x5Au, -1e9, left), blendTone(0x5Au, 0.0, left));
        EXPECT_EQ(blendTone(0x5Au, 1.7, left), blendTone(0x5Au, 1.0, left));
        EXPECT_EQ(blendTone(0x5Au, 1e9, left), blendTone(0x5Au, 1.0, left));
    }
}

TEST(BlendToneTest, TheZeroToOneByteBoundaryIsAtHalfAStep) {
    double const below = k_half_step * 0.98;
    double const above = k_half_step * 1.02;
    EXPECT_EQ(blendTone(0x3u, below, true), 0x3u);
    EXPECT_FALSE(blendLeftOf(blendTone(0x3u, below, true)));
    EXPECT_EQ(blendWeightOf(blendTone(0x3u, below, false)), 0.0);
    EXPECT_EQ((blendTone(0x3u, above, false) >> k_tone_blend_shift) & k_tone_blend_mask, 1u);
    EXPECT_TRUE(blendLeftOf(blendTone(0x3u, above, true)));
}

TEST(BlendToneTest, LeftWithWeightZeroLeavesTheSideBitClear) {
    EXPECT_EQ(blendTone(0u, 0.0, true) & k_tone_blend_left_bit, 0u);
    EXPECT_EQ(blendTone(k_tone_blend_left_bit, 0.0, true) & k_tone_blend_left_bit, 0u);
}

TEST(BlendToneTest, EveryBitOutsideEightToSixteenIsKept) {
    std::uint32_t const others = ~k_blend_bits;
    for (double const w : {0.0, 0.25, 0.5, 1.0}) {
        for (bool const left : {false, true}) {
            EXPECT_EQ(blendTone(others, w, left) & others, others) << w;
        }
    }
}

TEST(BlendToneTest, ExistingBlendBitsAreOverwrittenNotOred) {
    std::uint32_t const full = 0x000000A5u | k_blend_bits;
    EXPECT_EQ(blendTone(full, 0.0, true), 0xA5u);
    std::uint32_t const quarter = blendTone(0xA5u, 0.25, false);
    EXPECT_EQ(blendTone(full, 0.25, false), quarter);
    EXPECT_FALSE(blendLeftOf(blendTone(full, 0.25, false)));
    EXPECT_NEAR(blendWeightOf(blendTone(full, 0.25, false)), 0.25, k_half_step);
}

TEST(BlendToneTest, EveryWeightRoundTripsWithinHalfAStep) {
    for (int i = -20; i <= 1020; ++i) {
        double const w = i / 1000.0;
        double const clamped = std::clamp(w, 0.0, 1.0);
        for (bool const left : {false, true}) {
            std::uint32_t const t = blendTone(0x87u, w, left);
            EXPECT_NEAR(blendWeightOf(t), clamped, k_half_step + 1e-12) << w;
            EXPECT_GE(blendWeightOf(t), 0.0);
            EXPECT_LE(blendWeightOf(t), 1.0);
            EXPECT_EQ(blendLeftOf(t), left && blendWeightOf(t) > 0.0) << w;
        }
    }
}

TEST(BlendToneTest, IsUsableAtCompileTime) {
    static_assert(blendWeightOf(blendTone(0u, 1.0, true)) == 1.0);
    static_assert(blendLeftOf(blendTone(0u, 1.0, true)));
    static_assert(!blendLeftOf(blendTone(0u, 0.0, true)));
}

}  // namespace
}  // namespace unbound::render3d
