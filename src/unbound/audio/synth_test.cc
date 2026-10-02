#include "src/unbound/audio/synth.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"

namespace unbound {
namespace {

constexpr int k_rate = 48'000;

SynthRecipe twoLayerRecipe() {
    SynthRecipe recipe;
    recipe.gain = 0.5;
    recipe.layers.push_back(SynthLayer{.wave = Waveform::k_noise,
                                       .start_hz = 2'000.0,
                                       .end_hz = 300.0,
                                       .sweep_ms = 40.0,
                                       .filter = FilterKind::k_bandpass,
                                       .attack_ms = 1.0,
                                       .decay_ms = 60.0});
    recipe.layers.push_back(SynthLayer{.wave = Waveform::k_saw,
                                       .start_hz = 220.0,
                                       .end_hz = 110.0,
                                       .sweep_ms = 80.0,
                                       .fm_ratio = 2.0,
                                       .fm_index = 1.5,
                                       .filter = FilterKind::k_lowpass,
                                       .delay_ms = 10.0,
                                       .attack_ms = 5.0,
                                       .hold_ms = 20.0,
                                       .decay_ms = 120.0,
                                       .tremolo_hz = 12.0,
                                       .tremolo_depth = 0.5});
    return recipe;
}

std::size_t expectedSamples(std::int64_t duration_ns) {
    return static_cast<std::size_t>(
        std::ceil(static_cast<double>(duration_ns) * k_rate / 1'000'000'000.0));
}

TEST(RecipeDurationTest, IsTheLongestLayer) {
    SynthRecipe recipe = twoLayerRecipe();
    // Layer 1: 10 + 5 + 20 + 120 ms; layer 0: 1 + 60 ms.
    EXPECT_EQ(recipeDurationNs(recipe), 155'000'000);
    recipe.layers[0].hold_ms = 500.0;
    EXPECT_EQ(recipeDurationNs(recipe), 561'000'000);
}

TEST(RecipeDurationTest, NoLayersIsZero) { EXPECT_EQ(recipeDurationNs(SynthRecipe{}), 0); }

TEST(RenderRecipeTest, IsDeterministic) {
    EXPECT_EQ(renderRecipe(twoLayerRecipe(), k_rate), renderRecipe(twoLayerRecipe(), k_rate));
}

TEST(RenderRecipeTest, LengthMatchesTheDuration) {
    SynthRecipe const recipe = twoLayerRecipe();
    EXPECT_EQ(renderRecipe(recipe, k_rate).size(), expectedSamples(recipeDurationNs(recipe)));
}

TEST(RenderRecipeTest, NoLayersIsEmpty) {
    EXPECT_TRUE(renderRecipe(SynthRecipe{}, k_rate).empty());
}

TEST(RenderRecipeTest, ZeroRecipeGainIsSilent) {
    SynthRecipe recipe = twoLayerRecipe();
    recipe.gain = 0.0;
    std::vector<float> const pcm = renderRecipe(recipe, k_rate);
    ASSERT_FALSE(pcm.empty());
    for (float const s : pcm) EXPECT_EQ(s, 0.0F);
}

TEST(RenderRecipeTest, EverySampleWithinUnitRangeEvenWhenOverdriven) {
    SynthRecipe recipe = twoLayerRecipe();
    recipe.gain = 50.0;
    std::vector<float> const pcm = renderRecipe(recipe, k_rate);
    bool any_nonzero = false;
    for (float const s : pcm) {
        EXPECT_GE(s, -1.0F);
        EXPECT_LE(s, 1.0F);
        any_nonzero = any_nonzero || s != 0.0F;
    }
    EXPECT_TRUE(any_nonzero);
}

TEST(RenderRecipeTest, FirstSampleIsZeroWithAnAttack) {
    SynthRecipe recipe;
    recipe.layers.push_back(SynthLayer{.wave = Waveform::k_square, .attack_ms = 3.0});
    std::vector<float> const pcm = renderRecipe(recipe, k_rate);
    ASSERT_FALSE(pcm.empty());
    EXPECT_EQ(pcm[0], 0.0F);
}

TEST(RenderRecipeTest, ALayerIsSilentAfterItsEnd) {
    // A short audible layer next to a long silent one: past the short layer's end, all zero.
    SynthRecipe recipe;
    recipe.gain = 1.0;
    recipe.layers.push_back(
        SynthLayer{.wave = Waveform::k_square, .attack_ms = 1.0, .hold_ms = 5.0, .decay_ms = 10.0});
    recipe.layers.push_back(SynthLayer{.decay_ms = 100.0, .gain = 0.0});
    std::vector<float> const pcm = renderRecipe(recipe, k_rate);
    std::size_t const end = expectedSamples(16'000'000);
    ASSERT_GT(pcm.size(), end + 10);
    bool audible_before = false;
    for (std::size_t i = 0; i < end; ++i) audible_before = audible_before || pcm[i] != 0.0F;
    EXPECT_TRUE(audible_before);
    for (std::size_t i = end + 1; i < pcm.size(); ++i) EXPECT_EQ(pcm[i], 0.0F) << i;
}

TEST(SvfFilterTest, NoneReturnsTheInput) {
    SvfFilter filter;
    EXPECT_DOUBLE_EQ(filter.process(FilterKind::k_none, 0.3, 1'000.0, 0.7, k_rate), 0.3);
    EXPECT_DOUBLE_EQ(filter.process(FilterKind::k_none, -0.8, 1'000.0, 0.7, k_rate), -0.8);
}

TEST(SvfFilterTest, LowpassPassesAConstantOnceSettled) {
    SvfFilter filter;
    double out = 0.0;
    for (int i = 0; i < k_rate; ++i)
        out = filter.process(FilterKind::k_lowpass, 0.5, 1'000.0, 0.7, k_rate);
    EXPECT_NEAR(out, 0.5, 1e-6);
}

}  // namespace
}  // namespace unbound
