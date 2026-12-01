/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound {

/// \brief The oscillator shape of one synth layer.
enum class Waveform : std::uint8_t { k_sine, k_triangle, k_square, k_saw, k_noise };

/// \brief The state-variable filter mode of one synth layer.
enum class FilterKind : std::uint8_t { k_none, k_lowpass, k_bandpass, k_highpass };

/// \brief One layer: an oscillator gliding exponentially from start_hz to end_hz over sweep_ms
///   (end_hz after; sweep_ms 0 = end_hz throughout), optionally phase-modulated by a sine at
///   fm_ratio x the oscillator frequency with depth fm_index rad (0 = off), through a
///   state-variable filter at filter_hz / filter_q (for k_noise with a filter, the cutoff follows
///   the start_hz -> end_hz glide and filter_hz is ignored), under an envelope that waits
///   delay_ms, rises linearly over attack_ms, holds hold_ms, decays exponentially to -60 dB over
///   decay_ms and is exactly 0 after; tremolo multiplies by 1 - depth * (0.5 - 0.5 cos(2 pi
///   tremolo_hz t)); times `gain`.
/// \detail The glide, the oscillator phase and the tremolo run on the layer's own clock, which
///   starts after delay_ms.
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
inline constexpr std::size_t k_max_synth_layers = 6;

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
/// \detail Deterministic: noise is a fixed-seed LCG per layer index, so equal recipes render
///   identical PCM. Sample i is taken at t = i / sample_rate. A layer with attack_ms > 0 starts at
///   0 (no click). Filter cutoffs are clamped to [20 Hz, 0.45 * sample_rate]; a non-positive
///   start_hz or end_hz counts as 1 Hz.
/// \pre sample_rate > 0; recipe.layers.size() <= k_max_synth_layers.
[[nodiscard]] std::vector<float> renderRecipe(SynthRecipe const& recipe, int sample_rate);

}  // namespace unbound
