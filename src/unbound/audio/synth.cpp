/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/synth.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound {

namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_two_pi = 2.0 * k_pi;
constexpr double k_minus_60_db = -6.907755278982137;
constexpr double k_min_hz = 1.0;
constexpr double k_min_cutoff_hz = 20.0;
constexpr double k_max_cutoff_share = 0.45;
constexpr double k_min_string_hz = 20.0;
constexpr std::uint32_t k_noise_seed = 0x1234567u;
constexpr std::uint32_t k_noise_seed_step = 0x9E3779B9u;

/// \brief The next sample of a deterministic LCG noise source in [-1, 1].
double nextNoise(std::uint32_t* state) {
    *state = *state * 1664525u + 1013904223u;
    return static_cast<double>(*state >> 8) / static_cast<double>(0xFFFFFF) * 2.0 - 1.0;
}

/// \brief The layer's oscillator frequency `t_ms` into its own clock (exponential glide).
double glideHz(SynthLayer const& layer, double t_ms) {
    double const start = std::max(k_min_hz, layer.start_hz);
    double const end = std::max(k_min_hz, layer.end_hz);
    if (layer.sweep_ms <= 0.0 || t_ms >= layer.sweep_ms) return end;
    return start * std::pow(end / start, std::max(0.0, t_ms) / layer.sweep_ms);
}

/// \brief The layer's tonal filter cutoff `t_ms` into its own clock: filter_hz, or with
///   filter_end_hz > 0 the exponential glide from filter_hz to filter_end_hz over filter_sweep_ms
///   (filter_end_hz after; filter_sweep_ms <= 0 = filter_end_hz throughout).
double filterCutoffHz(SynthLayer const& layer, double t_ms) {
    if (layer.filter_end_hz <= 0.0) return layer.filter_hz;
    if (layer.filter_sweep_ms <= 0.0 || t_ms >= layer.filter_sweep_ms) return layer.filter_end_hz;
    double const start = std::max(k_min_hz, layer.filter_hz);
    return start *
           std::pow(layer.filter_end_hz / start, std::max(0.0, t_ms) / layer.filter_sweep_ms);
}

/// \brief A Karplus-Strong string: a ring buffer of past outputs, newest at `write - 1`.
struct PluckString {
    std::vector<double> line;
    std::size_t write = 0;
    bool started = false;
};

/// \brief Fills the string's line with one period (at `start_hz`, at least 20 Hz) of noise from
///   `noise_state`, less the mean of its newest ceil(sample_rate / hz) samples (the span the loop
///   reads, so the string carries no DC), the older samples zero; the line holds the lowest
///   supported period.
void startString(PluckString* string, double start_hz, int sample_rate,
                 std::uint32_t* noise_state) {
    double const sr = static_cast<double>(sample_rate);
    auto const capacity = static_cast<std::size_t>(std::ceil(sr / k_min_string_hz)) + 2;
    auto const period =
        static_cast<std::size_t>(std::ceil(sr / std::max(k_min_string_hz, start_hz))) + 2;
    string->line.assign(capacity, 0.0);
    for (std::size_t k = 0; k < period; ++k) string->line[k] = nextNoise(noise_state);
    std::size_t const read_span = period - 2;
    double sum = 0.0;
    for (std::size_t k = 2; k < period; ++k) sum += string->line[k];
    double const mean = sum / static_cast<double>(read_span);
    for (std::size_t k = 0; k < period; ++k) string->line[k] -= mean;
    string->write = period % capacity;
    string->started = true;
}

/// \brief The string's past output `delay` samples back (>= 1), linearly interpolated.
double readString(PluckString const& string, double delay) {
    std::size_t const size = string.line.size();
    auto const whole = static_cast<std::size_t>(delay);
    double const frac = delay - static_cast<double>(whole);
    double const near = string.line[(string.write + size - whole) % size];
    double const far = string.line[(string.write + size - whole - 1) % size];
    return near + (far - near) * frac;
}

/// \brief The string's next output at `hz`: the line read one period back through the two-tap
///   loop filter weighted `damping` on the older tap, written back into the line.
/// \detail The loop filter delays by `older_weight` samples, so the read delay is one period less
///   that, which keeps the loop length at sample_rate / hz.
double stepString(PluckString* string, double hz, double damping, int sample_rate) {
    double const older_weight = 0.5 * std::clamp(damping, 0.0, 1.0);
    double const delay = std::max(
        1.0, static_cast<double>(sample_rate) / std::max(k_min_string_hz, hz) - older_weight);
    double const out = (1.0 - older_weight) * readString(*string, delay) +
                       older_weight * readString(*string, delay + 1.0);
    string->line[string->write] = out;
    string->write = (string->write + 1) % string->line.size();
    return out;
}

/// \brief The layer's envelope `t_ms` into its own clock (after its delay).
double envelope(SynthLayer const& layer, double t_ms) {
    if (t_ms < 0.0) return 0.0;
    if (t_ms < layer.attack_ms) return t_ms / layer.attack_ms;
    double const after_attack = t_ms - std::max(0.0, layer.attack_ms);
    if (after_attack < layer.hold_ms) return 1.0;
    double const into_decay = after_attack - std::max(0.0, layer.hold_ms);
    if (layer.decay_ms <= 0.0 || into_decay >= layer.decay_ms) return 0.0;
    return std::exp(k_minus_60_db * into_decay / layer.decay_ms);
}

/// \brief The raw oscillator value at `phase` (radians, wrapped to [0, 2 pi)).
double oscillator(Waveform wave, double phase, std::uint32_t* noise_state) {
    double const unit = phase / k_two_pi;
    switch (wave) {
        case Waveform::k_sine:
            return std::sin(phase);
        case Waveform::k_triangle:
            return 1.0 - 4.0 * std::abs(unit - 0.5);
        case Waveform::k_square:
            return unit < 0.5 ? 1.0 : -1.0;
        case Waveform::k_saw:
            return 2.0 * unit - 1.0;
        case Waveform::k_noise:
            return nextNoise(noise_state);
        case Waveform::k_pluck:
            return 0.0;
    }
    return 0.0;
}

}  // namespace

double SvfFilter::process(FilterKind mode, double input, double cutoff_hz, double q,
                          int sample_rate) {
    double const fc = std::clamp(cutoff_hz, k_min_cutoff_hz,
                                 k_max_cutoff_share * static_cast<double>(sample_rate));
    double const g = std::tan(k_pi * fc / static_cast<double>(sample_rate));
    double const k = 1.0 / std::max(0.05, q);
    double const a1 = 1.0 / (1.0 + g * (g + k));
    double const a2 = g * a1;
    double const a3 = g * a2;
    double const v3 = input - ic2;
    double const v1 = a1 * ic1 + a2 * v3;
    double const v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0 * v1 - ic1;
    ic2 = 2.0 * v2 - ic2;
    switch (mode) {
        case FilterKind::k_lowpass:
            return v2;
        case FilterKind::k_bandpass:
            return v1;
        case FilterKind::k_highpass:
            return input - k * v1 - v2;
        case FilterKind::k_none:
            return input;
    }
    return input;
}

std::int64_t recipeDurationNs(SynthRecipe const& recipe) {
    double longest_ms = 0.0;
    for (SynthLayer const& layer : recipe.layers) {
        double const ms = std::max(0.0, layer.delay_ms) + std::max(0.0, layer.attack_ms) +
                          std::max(0.0, layer.hold_ms) + std::max(0.0, layer.decay_ms);
        longest_ms = std::max(longest_ms, ms);
    }
    return std::llround(longest_ms * 1e6);
}

std::vector<float> renderRecipe(SynthRecipe const& recipe, int sample_rate) {
    if (recipe.layers.empty()) return {};
    std::int64_t const duration_ns = recipeDurationNs(recipe);
    auto const count =
        static_cast<std::size_t>(std::ceil(static_cast<double>(duration_ns) * sample_rate / 1e9));
    std::vector<double> mix(count, 0.0);
    double const dt_ms = 1000.0 / static_cast<double>(sample_rate);
    for (std::size_t index = 0; index < recipe.layers.size(); ++index) {
        SynthLayer const& layer = recipe.layers[index];
        std::uint32_t noise_state =
            k_noise_seed + static_cast<std::uint32_t>(index) * k_noise_seed_step;
        SvfFilter filter;
        double phase = 0.0;
        double fm_phase = 0.0;
        PluckString string;
        for (std::size_t i = 0; i < count; ++i) {
            double const t_ms = static_cast<double>(i) * dt_ms - layer.delay_ms;
            if (t_ms < 0.0) continue;
            double const env = envelope(layer, t_ms);
            double hz = glideHz(layer, t_ms);
            if (layer.vibrato_hz > 0.0 && layer.vibrato_cents != 0.0 &&
                layer.wave != Waveform::k_noise) {
                hz *= std::pow(2.0, layer.vibrato_cents / 1200.0 *
                                        std::sin(k_two_pi * layer.vibrato_hz * t_ms / 1000.0));
            }
            double modulated = phase;
            if (layer.fm_index != 0.0) modulated += layer.fm_index * std::sin(fm_phase);
            modulated = std::fmod(modulated, k_two_pi);
            if (modulated < 0.0) modulated += k_two_pi;
            double sample = 0.0;
            if (layer.wave == Waveform::k_pluck) {
                if (!string.started) startString(&string, hz, sample_rate, &noise_state);
                sample = stepString(&string, hz, layer.pluck_damping, sample_rate);
            } else {
                sample = oscillator(layer.wave, modulated, &noise_state);
            }
            if (layer.drive > 0.0)
                sample = std::tanh(layer.drive * sample) / std::tanh(layer.drive);
            if (layer.filter != FilterKind::k_none) {
                double const cutoff =
                    layer.wave == Waveform::k_noise ? hz : filterCutoffHz(layer, t_ms);
                sample = filter.process(layer.filter, sample, cutoff, layer.filter_q, sample_rate);
            }
            double tremolo = 1.0;
            if (layer.tremolo_depth != 0.0) {
                tremolo =
                    1.0 - layer.tremolo_depth *
                              (0.5 - 0.5 * std::cos(k_two_pi * layer.tremolo_hz * t_ms / 1000.0));
            }
            mix[i] += sample * env * tremolo * layer.gain;
            phase = std::fmod(phase + k_two_pi * hz / sample_rate, k_two_pi);
            fm_phase = std::fmod(fm_phase + k_two_pi * hz * layer.fm_ratio / sample_rate, k_two_pi);
        }
    }
    std::vector<float> pcm(count);
    for (std::size_t i = 0; i < count; ++i) {
        pcm[i] = static_cast<float>(std::clamp(mix[i] * recipe.gain, -1.0, 1.0));
    }
    return pcm;
}

}  // namespace unbound
