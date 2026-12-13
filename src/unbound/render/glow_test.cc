/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/glow.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "src/unbound/render/glow_tuning.hpp"

// Test contract for render/glow.hpp: the glow levels' peaks, the per-draw glow for a nominal alpha,
// the glow_percent strength and the bloom chain's level sizes. The k_ constants are named, never
// their values asserted.
namespace unbound::render {
namespace {

constexpr GlowLevel k_glowing_levels[] = {GlowLevel::k_faint, GlowLevel::k_bright,
                                          GlowLevel::k_flash};

int ceilHalf(int v) { return (v + 1) / 2; }

// --------------------------------------------------------------------------
// glowPeak
// --------------------------------------------------------------------------

TEST(GlowPeakTest, NoneIsZero) { EXPECT_EQ(glowPeak(GlowLevel::k_none), 0.0f); }

TEST(GlowPeakTest, LevelsAreStrictlyIncreasing) {
    EXPECT_LT(glowPeak(GlowLevel::k_none), glowPeak(GlowLevel::k_faint));
    EXPECT_LT(glowPeak(GlowLevel::k_faint), glowPeak(GlowLevel::k_bright));
    EXPECT_LT(glowPeak(GlowLevel::k_bright), glowPeak(GlowLevel::k_flash));
}

TEST(GlowPeakTest, EveryGlowingLevelIsAboveTheBloomThreshold) {
    for (GlowLevel const level : k_glowing_levels) {
        EXPECT_GT(glowPeak(level), k_bloom_threshold) << static_cast<int>(level);
    }
}

TEST(GlowPeakTest, IdleThrusterOutletGlowsLessThanAFiringOne) {
    EXPECT_LT(k_glow_peak_thruster_dish_idle, glowPeak(k_glow_thruster_outlet_firing));
    EXPECT_LT(k_glow_peak_thruster_dish_idle, k_bloom_threshold);
}

// The shield flash shell and overcharge rim glow with a rim falloff, which EntityRenderer applies
// only for a positive rim exponent.
TEST(GlowTuningTest, RimExponentEnablesTheFalloff) { EXPECT_GT(k_glow_rim_exponent, 0.0f); }

// --------------------------------------------------------------------------
// glowForAlpha
// --------------------------------------------------------------------------

TEST(GlowForAlphaTest, AlphaTimesGlowIsThePeakOverTheUnitInterval) {
    for (GlowLevel const level : k_glowing_levels) {
        for (float const alpha : {0.05f, 0.25f, 0.5f, 0.75f, 0.99f, 1.0f}) {
            EXPECT_NEAR(alpha * glowForAlpha(level, alpha), glowPeak(level),
                        1e-5f * glowPeak(level))
                << static_cast<int>(level) << " alpha " << alpha;
        }
    }
}

TEST(GlowForAlphaTest, AlphaOneGivesThePeak) {
    for (GlowLevel const level : k_glowing_levels) {
        EXPECT_FLOAT_EQ(glowForAlpha(level, 1.0f), glowPeak(level));
    }
}

TEST(GlowForAlphaTest, NoneIsZeroForEveryAlpha) {
    for (float const alpha :
         {-1.0f, 0.0f, 1e-6f, 0.5f, 1.0f, 1.5f, std::numeric_limits<float>::quiet_NaN()}) {
        EXPECT_EQ(glowForAlpha(GlowLevel::k_none, alpha), 0.0f) << alpha;
    }
}

TEST(GlowForAlphaTest, NonPositiveOrNanAlphaIsZero) {
    for (GlowLevel const level : k_glowing_levels) {
        EXPECT_EQ(glowForAlpha(level, 0.0f), 0.0f);
        EXPECT_EQ(glowForAlpha(level, -0.5f), 0.0f);
        EXPECT_EQ(glowForAlpha(level, std::numeric_limits<float>::quiet_NaN()), 0.0f);
    }
}

TEST(GlowForAlphaTest, AlphaAboveOneIsTreatedAsOne) {
    for (GlowLevel const level : k_glowing_levels) {
        EXPECT_FLOAT_EQ(glowForAlpha(level, 1.5f), glowForAlpha(level, 1.0f));
    }
}

TEST(GlowForAlphaTest, TinyPositiveAlphaGivesALargeFiniteValue) {
    for (GlowLevel const level : k_glowing_levels) {
        float const g = glowForAlpha(level, 1e-6f);
        EXPECT_TRUE(std::isfinite(g));
        EXPECT_GT(g, glowForAlpha(level, 0.01f));
    }
}

// The cap: every positive alpha, subnormals included, gives a finite value, and the smallest
// ones still glow at least as much as any larger alpha.
TEST(GlowForAlphaTest, SubnormalAndSmallestPositiveAlphasStayFinite) {
    for (GlowLevel const level : k_glowing_levels) {
        for (float const alpha :
             {std::numeric_limits<float>::denorm_min(), std::numeric_limits<float>::min() / 4.0f,
              std::numeric_limits<float>::min()}) {
            float const g = glowForAlpha(level, alpha);
            EXPECT_TRUE(std::isfinite(g)) << alpha;
            EXPECT_GE(g, glowForAlpha(level, 1e-6f)) << alpha;
        }
    }
}

TEST(GlowForAlphaTest, NonIncreasingOverTheUnitInterval) {
    for (GlowLevel const level : k_glowing_levels) {
        float prev = glowForAlpha(level, 0.01f);
        for (int i = 2; i <= 100; ++i) {
            float const g = glowForAlpha(level, static_cast<float>(i) / 100.0f);
            EXPECT_LE(g, prev) << static_cast<int>(level) << " step " << i;
            prev = g;
        }
    }
}

// --------------------------------------------------------------------------
// glowStrength
// --------------------------------------------------------------------------

TEST(GlowStrengthTest, ZeroIsOffAndHundredIsOne) {
    EXPECT_EQ(glowStrength(0), 0.0f);
    EXPECT_FLOAT_EQ(glowStrength(100), 1.0f);
}

TEST(GlowStrengthTest, MaximumIsMaxOverHundred) {
    EXPECT_FLOAT_EQ(glowStrength(k_glow_percent_max),
                    static_cast<float>(k_glow_percent_max) / 100.0f);
}

TEST(GlowStrengthTest, OutOfRangeClampsToTheBounds) {
    EXPECT_EQ(glowStrength(-5), 0.0f);
    EXPECT_FLOAT_EQ(glowStrength(k_glow_percent_max + 1), glowStrength(k_glow_percent_max));
}

TEST(GlowStrengthTest, NonDecreasingAcrossAndBeyondTheRange) {
    float prev = glowStrength(-10);
    for (int p = -9; p <= k_glow_percent_max + 10; ++p) {
        float const s = glowStrength(p);
        EXPECT_GE(s, prev) << p;
        prev = s;
    }
}

// --------------------------------------------------------------------------
// bloomMipChain
// --------------------------------------------------------------------------

TEST(BloomMipChainTest, EmptyForZeroOrNegativeSizes) {
    EXPECT_TRUE(bloomMipChain(0, 720).empty());
    EXPECT_TRUE(bloomMipChain(1280, 0).empty());
    EXPECT_TRUE(bloomMipChain(-1, 5).empty());
}

// The empty boundary: a quarter of 4m - 4 is m - 1 (empty), a quarter of 4m - 3 is m (one level).
TEST(BloomMipChainTest, EmptyJustBelowTheQuarterBoundaryAndOneLevelAtIt) {
    int const m = k_bloom_min_mip_side_px;
    EXPECT_TRUE(bloomMipChain(4 * m - 4, 4 * m - 4).empty());
    std::vector<BloomMipSize> const chain = bloomMipChain(4 * m - 3, 4 * m - 3);
    ASSERT_EQ(chain.size(), 1U);
    EXPECT_EQ(chain.front(), (BloomMipSize{m, m}));
}

TEST(BloomMipChainTest, LevelZeroIsTheCeilQuarterOfOddSides) {
    std::vector<BloomMipSize> const chain = bloomMipChain(1281, 721);
    ASSERT_FALSE(chain.empty());
    EXPECT_EQ(chain.front(), (BloomMipSize{ceilHalf(ceilHalf(1281)), ceilHalf(ceilHalf(721))}));
}

// Every property of the \detail for a spread of sizes: tiny, small, large, odd, non-square.
TEST(BloomMipChainTest, LevelsHalveRespectTheMinimumAndStopForTheDocumentedReason) {
    int const m = k_bloom_min_mip_side_px;
    int const sizes[][2] = {{1280, 720}, {1920, 1080},   {1281, 721},     {100, 60},
                            {37, 300},   {4 * m, 4 * m}, {4 * m + 1, 97}, {3000, 8 * m + 3}};
    for (auto const& wh : sizes) {
        std::vector<BloomMipSize> const chain = bloomMipChain(wh[0], wh[1]);
        SCOPED_TRACE(testing::Message() << wh[0] << "x" << wh[1]);
        ASSERT_FALSE(chain.empty());
        EXPECT_LE(static_cast<int>(chain.size()), k_bloom_max_mips);
        EXPECT_EQ(chain.front(),
                  (BloomMipSize{ceilHalf(ceilHalf(wh[0])), ceilHalf(ceilHalf(wh[1]))}));
        for (std::size_t i = 0; i < chain.size(); ++i) {
            EXPECT_GE(chain[i].width, k_bloom_min_mip_side_px) << i;
            EXPECT_GE(chain[i].height, k_bloom_min_mip_side_px) << i;
            if (i > 0) {
                EXPECT_EQ(chain[i], (BloomMipSize{ceilHalf(chain[i - 1].width),
                                                  ceilHalf(chain[i - 1].height)}))
                    << i;
            }
        }
        if (static_cast<int>(chain.size()) < k_bloom_max_mips) {
            BloomMipSize const& last = chain.back();
            EXPECT_LT(ceilHalf(std::min(last.width, last.height)), k_bloom_min_mip_side_px);
        }
    }
}

TEST(BloomMipChainTest, ShorterSideAtTheDocumentedBoundGetsTheFullChain) {
    int const bound = k_bloom_min_mip_side_px << (k_bloom_max_mips + 1);
    EXPECT_EQ(static_cast<int>(bloomMipChain(bound, bound).size()), k_bloom_max_mips);
    EXPECT_EQ(static_cast<int>(bloomMipChain(1280, 720).size()), k_bloom_max_mips);
    EXPECT_EQ(static_cast<int>(bloomMipChain(1920, 1080).size()), k_bloom_max_mips);
}

// The last level is the quarter of each side halved k_bloom_max_mips - 1 more times (ceil each
// step), so the halo's reach is the same fraction of 720p and 1080p.
TEST(BloomMipChainTest, LastLevelOfCommonWindowsIsTheQuarterHalvedToTheEnd) {
    for (auto const& wh : {std::pair{1280, 720}, std::pair{1920, 1080}}) {
        SCOPED_TRACE(testing::Message() << wh.first << "x" << wh.second);
        std::vector<BloomMipSize> const chain = bloomMipChain(wh.first, wh.second);
        ASSERT_EQ(static_cast<int>(chain.size()), k_bloom_max_mips);
        int w = ceilHalf(ceilHalf(wh.first));
        int h = ceilHalf(ceilHalf(wh.second));
        for (int i = 1; i < k_bloom_max_mips; ++i) {
            w = ceilHalf(w);
            h = ceilHalf(h);
        }
        EXPECT_EQ(chain.back(), (BloomMipSize{w, h}));
    }
}

TEST(GlowTuningTest, TheBucklerRimIsThinnerThanTheShieldRimAndNeverBlooms) {
    EXPECT_GT(k_glow_buckler_rim_exponent, k_glow_rim_exponent);
    EXPECT_GT(k_glow_peak_buckler_rim, 0.0f);
    EXPECT_LT(k_glow_peak_buckler_rim, k_bloom_threshold);
}

}  // namespace
}  // namespace unbound::render
