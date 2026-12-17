/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/synth.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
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

/// A single layer at unit recipe and layer gain, no attack, a long flat hold.
SynthRecipe flatRecipe(SynthLayer layer) {
    SynthRecipe recipe;
    recipe.gain = 1.0;
    recipe.layers.push_back(layer);
    return recipe;
}

SynthLayer flatLayer(Waveform wave, double hz) {
    return SynthLayer{.wave = wave,
                      .start_hz = hz,
                      .end_hz = hz,
                      .attack_ms = 0.0,
                      .hold_ms = 1'000.0,
                      .decay_ms = 500.0};
}

std::size_t at(double ms, int rate = k_rate) {
    return static_cast<std::size_t>(ms * rate / 1'000.0);
}

/// Goertzel magnitude of `hz` over [begin, begin + count).
double goertzel(std::vector<float> const& pcm, std::size_t begin, std::size_t count, double hz,
                int rate = k_rate) {
    double const w = 2.0 * std::numbers::pi * hz / rate;
    double const coeff = 2.0 * std::cos(w);
    double s1 = 0.0;
    double s2 = 0.0;
    for (std::size_t i = begin; i < begin + count; ++i) {
        double const s0 = pcm[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2));
}

/// Samples in a whole number of periods of `hz` closest to `ms`.
std::size_t wholePeriods(double hz, double ms, int rate = k_rate) {
    double const periods = std::round(hz * ms / 1'000.0);
    return static_cast<std::size_t>(std::round(periods * rate / hz));
}

double harmonicRatio(std::vector<float> const& pcm, std::size_t begin, double fundamental_hz,
                     double harmonic_hz, double window_ms = 100.0, int rate = k_rate) {
    std::size_t const n = wholePeriods(fundamental_hz, window_ms, rate);
    return goertzel(pcm, begin, n, harmonic_hz, rate) /
           goertzel(pcm, begin, n, fundamental_hz, rate);
}

double rms(std::vector<float> const& pcm, std::size_t begin, std::size_t end) {
    double sum = 0.0;
    for (std::size_t i = begin; i < end; ++i) sum += static_cast<double>(pcm[i]) * pcm[i];
    return std::sqrt(sum / static_cast<double>(end - begin));
}

/// Fundamental by the autocorrelation peak over lags in [0.5, 1.5] periods of `expected_hz`,
/// refined by a parabola through the peak and its neighbours.
double autocorrelationHz(std::vector<float> const& pcm, std::size_t begin, double expected_hz,
                         int rate = k_rate) {
    double const period = rate / expected_hz;
    auto const lo = static_cast<std::size_t>(std::floor(0.5 * period));
    auto const hi = static_cast<std::size_t>(std::ceil(1.5 * period));
    std::size_t const n = std::max<std::size_t>(at(100.0, rate), 4 * hi);
    auto corr = [&](std::size_t lag) {
        double sum = 0.0;
        for (std::size_t i = begin; i < begin + n; ++i)
            sum += static_cast<double>(pcm[i]) * pcm[i + lag];
        return sum;
    };
    std::size_t best = lo;
    double best_value = corr(lo);
    for (std::size_t lag = lo + 1; lag <= hi; ++lag) {
        double const value = corr(lag);
        if (value > best_value) {
            best_value = value;
            best = lag;
        }
    }
    double const left = corr(best - 1);
    double const right = corr(best + 1);
    double const denom = left - 2.0 * best_value + right;
    double const shift = denom != 0.0 ? 0.5 * (left - right) / denom : 0.0;
    return rate / (static_cast<double>(best) + shift);
}

TEST(RecipeDurationTest, IsTheLongestLayer) {
    SynthRecipe recipe = twoLayerRecipe();
    EXPECT_EQ(recipeDurationNs(recipe), 155'000'000);
    recipe.layers[0].hold_ms = 500.0;
    EXPECT_EQ(recipeDurationNs(recipe), 561'000'000);
}

TEST(RecipeDurationTest, NoLayersIsZero) { EXPECT_EQ(recipeDurationNs(SynthRecipe{}), 0); }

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

TEST(RenderRecipeTest, ZeroedNewFieldsRenderLikeTheOldFieldsAlone) {
    SynthRecipe const old_style = twoLayerRecipe();
    SynthRecipe explicit_defaults = old_style;
    for (SynthLayer& layer : explicit_defaults.layers) {
        layer.drive = 0.0;
        layer.vibrato_hz = 0.0;
        layer.vibrato_cents = 0.0;
        layer.filter_end_hz = 0.0;
        layer.filter_sweep_ms = 0.0;
    }
    EXPECT_EQ(renderRecipe(explicit_defaults, k_rate), renderRecipe(old_style, k_rate));
    EXPECT_EQ(renderRecipe(old_style, k_rate), renderRecipe(old_style, k_rate));
}

TEST(RenderRecipeTest, EightLayersAreAccepted) {
    SynthRecipe recipe;
    for (std::size_t i = 0; i < k_max_synth_layers; ++i)
        recipe.layers.push_back(SynthLayer{.start_hz = 100.0 * static_cast<double>(i + 1),
                                           .end_hz = 100.0 * static_cast<double>(i + 1)});
    ASSERT_EQ(recipe.layers.size(), 8U);
    std::vector<float> const pcm = renderRecipe(recipe, k_rate);
    EXPECT_EQ(pcm.size(), expectedSamples(recipeDurationNs(recipe)));
    EXPECT_TRUE(std::ranges::any_of(pcm, [](float s) { return s != 0.0F; }));
}

TEST(DriveTest, NonPositiveDriveIsOff) {
    SynthLayer layer = flatLayer(Waveform::k_sine, 220.0);
    std::vector<float> const off = renderRecipe(flatRecipe(layer), k_rate);
    layer.drive = -1.0;
    EXPECT_EQ(renderRecipe(flatRecipe(layer), k_rate), off);
}

TEST(DriveTest, ThirdHarmonicGrowsWithDriveAndSecondStaysAbsent) {
    double previous = -1.0;
    for (double const drive : {0.0, 1.0, 4.0, 16.0}) {
        SynthLayer layer = flatLayer(Waveform::k_sine, 220.0);
        layer.drive = drive;
        std::vector<float> const pcm = renderRecipe(flatRecipe(layer), k_rate);
        double const third = harmonicRatio(pcm, at(50.0), 220.0, 660.0);
        double const second = harmonicRatio(pcm, at(50.0), 220.0, 440.0);
        EXPECT_GT(third, previous) << "drive " << drive;
        EXPECT_LT(second, 0.01) << "drive " << drive;
        previous = third;
    }
}

TEST(DriveTest, DrivenUnitSineStaysWithinUnitBeforeTheClamp) {
    for (double const drive : {0.5, 1.0, 16.0, 100.0}) {
        SynthLayer layer = flatLayer(Waveform::k_sine, 220.0);
        layer.drive = drive;
        SynthRecipe recipe = flatRecipe(layer);
        recipe.gain = 0.5;
        for (float const s : renderRecipe(recipe, k_rate)) {
            ASSERT_LE(s, 0.5F) << "drive " << drive;
            ASSERT_GE(s, -0.5F) << "drive " << drive;
        }
    }
}

TEST(DriveTest, DriveAppliesBeforeTheFilter) {
    SynthLayer layer = flatLayer(Waveform::k_sine, 220.0);
    layer.drive = 16.0;
    double const unfiltered =
        harmonicRatio(renderRecipe(flatRecipe(layer), k_rate), at(50.0), 220.0, 660.0);
    layer.filter = FilterKind::k_lowpass;
    layer.filter_hz = 300.0;
    double const filtered =
        harmonicRatio(renderRecipe(flatRecipe(layer), k_rate), at(50.0), 220.0, 660.0);
    EXPECT_LT(filtered, unfiltered);
}

TEST(VibratoTest, OffWhenEitherFieldIsZero) {
    SynthLayer layer = flatLayer(Waveform::k_sine, 440.0);
    std::vector<float> const plain = renderRecipe(flatRecipe(layer), k_rate);
    layer.vibrato_hz = 5.0;
    EXPECT_EQ(renderRecipe(flatRecipe(layer), k_rate), plain);
    layer.vibrato_hz = 0.0;
    layer.vibrato_cents = 50.0;
    EXPECT_EQ(renderRecipe(flatRecipe(layer), k_rate), plain);
}

TEST(VibratoTest, ZeroCrossingFrequenciesStayInsideAndSpanTheBand) {
    SynthLayer layer = flatLayer(Waveform::k_sine, 440.0);
    layer.vibrato_hz = 5.0;
    layer.vibrato_cents = 50.0;
    std::vector<float> const pcm = renderRecipe(flatRecipe(layer), k_rate);
    double const lo = 440.0 * std::pow(2.0, -50.0 / 1'200.0);
    double const hi = 440.0 * std::pow(2.0, 50.0 / 1'200.0);
    std::vector<double> crossings;
    for (std::size_t i = 1; i < at(1'000.0); ++i) {
        if (pcm[i - 1] < 0.0F && pcm[i] >= 0.0F) {
            double const frac = pcm[i - 1] / (pcm[i - 1] - pcm[i]);
            crossings.push_back(static_cast<double>(i - 1) + frac);
        }
    }
    ASSERT_GT(crossings.size(), 400U);
    double min_hz = 1e9;
    double max_hz = 0.0;
    for (std::size_t i = 1; i < crossings.size(); ++i) {
        double const hz = k_rate / (crossings[i] - crossings[i - 1]);
        EXPECT_GE(hz, lo * 0.99);
        EXPECT_LE(hz, hi * 1.01);
        min_hz = std::min(min_hz, hz);
        max_hz = std::max(max_hz, hz);
    }
    EXPECT_GT(max_hz - min_hz, 0.5 * (hi - lo));
}

TEST(VibratoTest, NoiseIgnoresVibrato) {
    SynthLayer layer = flatLayer(Waveform::k_noise, 2'000.0);
    layer.filter = FilterKind::k_bandpass;
    std::vector<float> const plain = renderRecipe(flatRecipe(layer), k_rate);
    layer.vibrato_hz = 5.0;
    layer.vibrato_cents = 50.0;
    EXPECT_EQ(renderRecipe(flatRecipe(layer), k_rate), plain);
}

TEST(FilterGlideTest, ZeroEndKeepsTheFixedCutoff) {
    SynthLayer layer = flatLayer(Waveform::k_saw, 110.0);
    layer.filter = FilterKind::k_lowpass;
    layer.filter_hz = 800.0;
    std::vector<float> const fixed = renderRecipe(flatRecipe(layer), k_rate);
    layer.filter_sweep_ms = 200.0;
    EXPECT_EQ(renderRecipe(flatRecipe(layer), k_rate), fixed);
}

TEST(FilterGlideTest, FallingLowpassDarkensTheSaw) {
    SynthLayer layer = flatLayer(Waveform::k_saw, 110.0);
    layer.filter = FilterKind::k_lowpass;
    layer.filter_hz = 4'000.0;
    layer.filter_end_hz = 300.0;
    layer.filter_sweep_ms = 200.0;
    std::vector<float> const pcm = renderRecipe(flatRecipe(layer), k_rate);
    double const early = harmonicRatio(pcm, 0, 110.0, 2'200.0, 20.0);
    double const late = harmonicRatio(pcm, at(250.0), 110.0, 2'200.0, 20.0);
    EXPECT_GE(20.0 * std::log10(early / late), 20.0);
}

TEST(FilterGlideTest, ZeroSweepIsTheEndCutoffThroughout) {
    SynthLayer layer = flatLayer(Waveform::k_saw, 110.0);
    layer.filter = FilterKind::k_lowpass;
    layer.filter_hz = 300.0;
    std::vector<float> const fixed = renderRecipe(flatRecipe(layer), k_rate);
    layer.filter_hz = 4'000.0;
    layer.filter_end_hz = 300.0;
    layer.filter_sweep_ms = 0.0;
    EXPECT_EQ(renderRecipe(flatRecipe(layer), k_rate), fixed);
}

TEST(FilterGlideTest, NoiseIgnoresTheFilterGlide) {
    SynthLayer layer = flatLayer(Waveform::k_noise, 2'000.0);
    layer.filter = FilterKind::k_lowpass;
    std::vector<float> const plain = renderRecipe(flatRecipe(layer), k_rate);
    layer.filter_end_hz = 300.0;
    layer.filter_sweep_ms = 100.0;
    EXPECT_EQ(renderRecipe(flatRecipe(layer), k_rate), plain);
}

struct PluckPitchCase {
    double hz;
    int rate;
};

TEST(PluckTest, FundamentalIsWithinOnePercentAcrossTheRange) {
    for (PluckPitchCase const c :
         {PluckPitchCase{41.2, 48'000}, PluckPitchCase{110.0, 48'000},
          PluckPitchCase{440.0, 48'000}, PluckPitchCase{1'046.5, 48'000},
          PluckPitchCase{2'000.0, 48'000}, PluckPitchCase{440.0, 44'100}}) {
        for (double const damping : {0.0, 0.5, 1.0}) {
            SynthLayer layer = flatLayer(Waveform::k_pluck, c.hz);
            layer.pluck_damping = damping;
            std::vector<float> const pcm = renderRecipe(flatRecipe(layer), c.rate);
            double const measured = autocorrelationHz(pcm, at(50.0, c.rate), c.hz, c.rate);
            EXPECT_NEAR(measured, c.hz, 0.01 * c.hz)
                << c.hz << " Hz at " << c.rate << ", damping " << damping;
        }
    }
}

TEST(PluckTest, RendersAreDeterministicAndLayerIndicesDiffer) {
    SynthRecipe recipe = flatRecipe(flatLayer(Waveform::k_pluck, 220.0));
    EXPECT_EQ(renderRecipe(recipe, k_rate), renderRecipe(recipe, k_rate));

    SynthLayer silent = flatLayer(Waveform::k_pluck, 220.0);
    silent.gain = 0.0;
    SynthRecipe first = flatRecipe(flatLayer(Waveform::k_pluck, 220.0));
    first.layers.push_back(silent);
    SynthRecipe second = flatRecipe(silent);
    second.layers.push_back(flatLayer(Waveform::k_pluck, 220.0));
    std::vector<float> const a = renderRecipe(first, k_rate);
    std::vector<float> const b = renderRecipe(second, k_rate);
    ASSERT_TRUE(std::ranges::any_of(a, [](float s) { return s != 0.0F; }));
    EXPECT_NE(a, b);
}

TEST(PluckTest, FullDampingIsQuieterLateThanNone) {
    auto late_rms = [](double damping) {
        SynthLayer layer = flatLayer(Waveform::k_pluck, 440.0);
        layer.pluck_damping = damping;
        std::vector<float> const pcm = renderRecipe(flatRecipe(layer), k_rate);
        return rms(pcm, at(400.0), at(500.0));
    };
    EXPECT_LT(late_rms(1.0), late_rms(0.0));
}

TEST(PluckTest, SustainedStringHasNoDcOffset) {
    for (double const damping : {0.0, 1.0}) {
        SynthLayer layer = flatLayer(Waveform::k_pluck, 220.0);
        layer.pluck_damping = damping;
        std::vector<float> const pcm = renderRecipe(flatRecipe(layer), k_rate);
        std::size_t const begin = at(100.0);
        std::size_t const n = wholePeriods(220.0, 200.0);
        double sum = 0.0;
        for (std::size_t i = begin; i < begin + n; ++i) sum += pcm[i];
        double const mean = sum / static_cast<double>(n);
        EXPECT_LT(std::abs(mean), 0.02 * rms(pcm, begin, begin + n)) << "damping " << damping;
    }
}

TEST(PluckTest, BrightnessFallsOverTimeAtFullDamping) {
    SynthLayer layer = flatLayer(Waveform::k_pluck, 440.0);
    layer.pluck_damping = 1.0;
    std::vector<float> const pcm = renderRecipe(flatRecipe(layer), k_rate);
    double const early = harmonicRatio(pcm, at(20.0), 440.0, 1'320.0, 20.0);
    double const late = harmonicRatio(pcm, at(400.0), 440.0, 1'320.0, 20.0);
    EXPECT_LT(late, early);
}

TEST(PluckTest, StartsAtZeroWithAnAttackAndIsSilentBeforeItsDelay) {
    SynthLayer layer = flatLayer(Waveform::k_pluck, 440.0);
    layer.attack_ms = 3.0;
    std::vector<float> const attacked = renderRecipe(flatRecipe(layer), k_rate);
    ASSERT_FALSE(attacked.empty());
    EXPECT_EQ(attacked[0], 0.0F);

    layer.attack_ms = 0.0;
    layer.delay_ms = 20.0;
    std::vector<float> const delayed = renderRecipe(flatRecipe(layer), k_rate);
    for (std::size_t i = 0; i < at(20.0); ++i) ASSERT_EQ(delayed[i], 0.0F) << i;
    EXPECT_TRUE(std::any_of(delayed.begin() + static_cast<std::ptrdiff_t>(at(20.0)), delayed.end(),
                            [](float s) { return s != 0.0F; }));
}

TEST(PluckTest, FmIndexIsIgnored) {
    SynthLayer layer = flatLayer(Waveform::k_pluck, 440.0);
    layer.fm_ratio = 2.0;
    std::vector<float> const plain = renderRecipe(flatRecipe(layer), k_rate);
    layer.fm_index = 3.0;
    EXPECT_EQ(renderRecipe(flatRecipe(layer), k_rate), plain);
}

TEST(PluckTest, GlideEndsAtTheEndPitch) {
    SynthLayer layer = flatLayer(Waveform::k_pluck, 220.0);
    layer.end_hz = 440.0;
    layer.sweep_ms = 100.0;
    std::vector<float> const pcm = renderRecipe(flatRecipe(layer), k_rate);
    EXPECT_NEAR(autocorrelationHz(pcm, at(200.0), 440.0), 440.0, 4.4);
}

TEST(SynthInstrumentsSmokeTest, EightLayerRecipeWithEveryNewFieldRendersInRange) {
    SynthRecipe recipe;
    recipe.gain = 0.4;
    recipe.layers.push_back(SynthLayer{.wave = Waveform::k_pluck,
                                       .start_hz = 220.0,
                                       .end_hz = 220.0,
                                       .filter = FilterKind::k_lowpass,
                                       .filter_hz = 4'000.0,
                                       .attack_ms = 1.0,
                                       .decay_ms = 400.0,
                                       .drive = 2.0,
                                       .vibrato_hz = 5.0,
                                       .vibrato_cents = 20.0,
                                       .filter_end_hz = 500.0,
                                       .filter_sweep_ms = 200.0,
                                       .pluck_damping = 0.7});
    recipe.layers.push_back(SynthLayer{.wave = Waveform::k_pluck,
                                       .start_hz = 330.0,
                                       .end_hz = 330.0,
                                       .attack_ms = 1.0,
                                       .decay_ms = 300.0,
                                       .gain = 0.6,
                                       .pluck_damping = 0.3});
    recipe.layers.push_back(SynthLayer{.wave = Waveform::k_noise,
                                       .start_hz = 4'000.0,
                                       .end_hz = 4'000.0,
                                       .filter = FilterKind::k_bandpass,
                                       .attack_ms = 0.5,
                                       .decay_ms = 15.0});
    recipe.layers.push_back(
        SynthLayer{.start_hz = 55.0, .end_hz = 55.0, .attack_ms = 5.0, .decay_ms = 300.0});
    for (SynthLayer const& old : twoLayerRecipe().layers) recipe.layers.push_back(old);
    for (SynthLayer const& old : twoLayerRecipe().layers) recipe.layers.push_back(old);
    ASSERT_EQ(recipe.layers.size(), k_max_synth_layers);

    std::vector<float> const pcm = renderRecipe(recipe, k_rate);
    EXPECT_EQ(pcm.size(), expectedSamples(recipeDurationNs(recipe)));
    EXPECT_TRUE(std::ranges::any_of(pcm, [](float s) { return s != 0.0F; }));
    for (float const s : pcm) {
        ASSERT_GE(s, -1.0F);
        ASSERT_LE(s, 1.0F);
    }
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
