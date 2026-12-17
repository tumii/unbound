/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound {

/// \brief The oscillator shape of one synth layer. k_pluck: a plucked string (see SynthLayer).
enum class Waveform : std::uint8_t { k_sine, k_triangle, k_square, k_saw, k_noise, k_pluck };

/// \brief The state-variable filter mode of one synth layer.
enum class FilterKind : std::uint8_t { k_none, k_lowpass, k_bandpass, k_highpass };

/// \brief One layer: an oscillator gliding exponentially from start_hz to end_hz over sweep_ms
///   (end_hz after; sweep_ms 0 = end_hz throughout), with pitch vibrato of vibrato_cents at
///   vibrato_hz (off when either is 0; ignored for k_noise), optionally phase-modulated by a sine
///   at fm_ratio x the oscillator frequency with depth fm_index rad (0 = off; ignored for k_noise
///   and k_pluck), through a tanh drive (drive > 0: s -> tanh(drive s) / tanh(drive); drive <= 0
///   off), then a state-variable filter at filter_hz / filter_q (for k_noise the cutoff follows
///   the start_hz -> end_hz glide and filter_hz, filter_end_hz and filter_sweep_ms are ignored;
///   for every other wave with filter_end_hz > 0 the cutoff glides exponentially from filter_hz
///   to filter_end_hz over filter_sweep_ms, filter_end_hz after; filter_end_hz <= 0 keeps
///   filter_hz), under an envelope that waits delay_ms, rises linearly over attack_ms, holds
///   hold_ms, decays exponentially to -60 dB over decay_ms and is exactly 0 after; tremolo
///   multiplies by 1 - depth * (0.5 - 0.5 cos(2 pi tremolo_hz t)); times `gain`.
/// \detail The glide, the vibrato, the oscillator phase, the string and the tremolo run on the
///   layer's own clock, which starts after delay_ms. k_pluck is a Karplus-Strong string: its
///   delay line starts as one period (at the frequency at t = 0, at least 20 Hz) of the layer's
///   deterministic noise with its mean removed, and each sample is the line read at one period (the
///   current frequency, at least 20 Hz) through a two-tap averaging loop filter whose weight on the
///   older tap is 0.5 x clamp(pluck_damping, 0, 1); 1 is the classic string whose high partials
///   fade first, 0 has no loop-filter loss (a note rings longer), though the fractional-delay read
///   still damps high partials (most where the period's fractional part is near half a sample). Its
///   fundamental is within 1 % of the layer's frequency for frequencies in [40, 2000] Hz at sample
///   rates 44100 and 48000.
struct SynthLayer {
    Waveform wave = Waveform::k_sine;
    double start_hz = 440.0;
    double end_hz = 440.0;
    double sweep_ms = 0.0;
    double fm_ratio = 0.0;
    double fm_index = 0.0;
    FilterKind filter = FilterKind::k_none;
    double filter_hz = 1000.0;
    double filter_q = 0.707;
    double delay_ms = 0.0;
    double attack_ms = 2.0;
    double hold_ms = 0.0;
    double decay_ms = 100.0;
    double tremolo_hz = 0.0;
    double tremolo_depth = 0.0;
    double gain = 1.0;
    double drive = 0.0;
    double vibrato_hz = 0.0;
    double vibrato_cents = 0.0;
    double filter_end_hz = 0.0;
    double filter_sweep_ms = 0.0;
    double pluck_damping = 1.0;
    bool operator==(SynthLayer const&) const = default;
};

/// \brief A topology-preserving state-variable filter: one per filtered signal, carrying its two
///   integrator states between samples (zero by default).
struct SvfFilter {
    double ic1 = 0.0;
    double ic2 = 0.0;
    /// \brief The next sample of `input` through the filter in `mode` at `cutoff_hz` (clamped to
    ///   [20 Hz, 0.45 * sample_rate]) and resonance `q` (at least 0.05); k_none returns `input`
    ///   unchanged (the state still advances). A low-pass passes a constant input through
    ///   unchanged once settled.
    /// \pre sample_rate > 0.
    double process(FilterKind mode, double input, double cutoff_hz, double q, int sample_rate);
};

/// \brief The most layers one recipe may hold.
inline constexpr std::size_t k_max_synth_layers = 8;

/// \brief A cue: its layers (at most k_max_synth_layers), an overall gain, and `nominal_hz`, the
///   perceived pitch the cue relations (size, remote, load, duo) are stated over.
struct SynthRecipe {
    std::vector<SynthLayer> layers;
    double gain = 0.25;
    double nominal_hz = 0.0;
    bool operator==(SynthRecipe const&) const = default;
};

/// \brief The recipe's length: max over layers of delay + attack + hold + decay (ms), rounded to
///   ns; 0 without layers. Pure.
[[nodiscard]] std::int64_t recipeDurationNs(SynthRecipe const& recipe);

/// \brief Mono float PCM of `recipe` at `sample_rate`: ceil(recipeDurationNs * sample_rate / 1e9)
///   samples (empty without layers), the layers summed, times recipe.gain, clamped to [-1, 1].
/// \detail Deterministic: noise (and a string's initial line) is a fixed-seed LCG per layer
///   index, so equal recipes render identical PCM. Sample i is taken at t = i / sample_rate. A
///   layer with attack_ms > 0 starts at 0 (no click). Filter cutoffs are clamped to
///   [20 Hz, 0.45 * sample_rate]; a non-positive start_hz or end_hz counts as 1 Hz. A layer whose
///   drive, vibrato_hz, vibrato_cents and filter_end_hz are 0 and whose wave is not k_pluck
///   renders exactly as it did before these fields existed (its other fields alone decide its
///   samples).
/// \pre sample_rate > 0; recipe.layers.size() <= k_max_synth_layers.
[[nodiscard]] std::vector<float> renderRecipe(SynthRecipe const& recipe, int sample_rate);

}  // namespace unbound
