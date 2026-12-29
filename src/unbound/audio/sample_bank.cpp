/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sample_bank.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>
#include <vector>

namespace unbound {

namespace {

constexpr std::size_t k_riff_header_bytes = 12;
constexpr std::size_t k_chunk_header_bytes = 8;
constexpr std::size_t k_fmt_min_bytes = 16;
constexpr std::uint16_t k_format_pcm = 1;
constexpr std::uint16_t k_bits_per_sample = 16;
constexpr float k_int16_scale = 32768.0F;

constexpr double k_resample_cutoff = 0.45;
constexpr int k_resample_half_width = 32;
constexpr double k_resample_kaiser_beta = 8.0;
constexpr int k_resample_table_per_unit = 512;

/// \brief The resampling kernel g(t) sampled at t = k / k_resample_table_per_unit, k = 0 to
///   k_resample_half_width * k_resample_table_per_unit inclusive.
/// \detail g(t) = sinc(2 * cutoff * t) * Kaiser(t / half_width); the entry at the half width is
///   the window's edge value.
std::vector<double> resampleKernelTable() {
    constexpr double k_pi = 3.14159265358979323846;
    double const norm = std::cyl_bessel_i(0.0, k_resample_kaiser_beta);
    std::size_t const entries =
        static_cast<std::size_t>(k_resample_half_width) * k_resample_table_per_unit + 1;
    std::vector<double> table(entries);
    for (std::size_t k = 0; k < entries; ++k) {
        double const t = static_cast<double>(k) / k_resample_table_per_unit;
        double const u = 2.0 * k_resample_cutoff * t;
        double const sinc = u == 0.0 ? 1.0 : std::sin(k_pi * u) / (k_pi * u);
        double const w = t / k_resample_half_width;
        double const window =
            std::cyl_bessel_i(0.0, k_resample_kaiser_beta * std::sqrt(std::max(0.0, 1.0 - w * w))) /
            norm;
        table[k] = sinc * window;
    }
    return table;
}

/// \brief Whether the four bytes at `at` spell `tag`.
/// \pre at + 4 <= bytes.size(); tag.size() == 4.
bool tagIs(std::span<std::byte const> bytes, std::size_t at, std::string_view tag) {
    for (std::size_t i = 0; i < 4; ++i) {
        if (static_cast<char>(bytes[at + i]) != tag[i]) return false;
    }
    return true;
}

/// \brief The little-endian 16-bit value at `at`.
/// \pre at + 2 <= bytes.size().
std::uint16_t readU16(std::span<std::byte const> bytes, std::size_t at) {
    return static_cast<std::uint16_t>(std::to_integer<std::uint16_t>(bytes[at]) |
                                      (std::to_integer<std::uint16_t>(bytes[at + 1]) << 8U));
}

/// \brief The little-endian 32-bit value at `at`.
/// \pre at + 4 <= bytes.size().
std::uint32_t readU32(std::span<std::byte const> bytes, std::size_t at) {
    return std::to_integer<std::uint32_t>(bytes[at]) |
           (std::to_integer<std::uint32_t>(bytes[at + 1]) << 8U) |
           (std::to_integer<std::uint32_t>(bytes[at + 2]) << 16U) |
           (std::to_integer<std::uint32_t>(bytes[at + 3]) << 24U);
}

}  // namespace

std::optional<PcmClip> decodeWav(std::span<std::byte const> bytes) {
    if (bytes.size() < k_riff_header_bytes || !tagIs(bytes, 0, "RIFF") ||
        !tagIs(bytes, 8, "WAVE")) {
        return std::nullopt;
    }
    std::optional<int> sample_rate;
    std::size_t at = k_riff_header_bytes;
    while (at + k_chunk_header_bytes <= bytes.size()) {
        std::size_t const size = readU32(bytes, at + 4);
        std::size_t const payload = at + k_chunk_header_bytes;
        if (size > bytes.size() - payload) return std::nullopt;
        if (tagIs(bytes, at, "fmt ")) {
            if (size < k_fmt_min_bytes) return std::nullopt;
            std::uint16_t const format = readU16(bytes, payload);
            std::uint16_t const channels = readU16(bytes, payload + 2);
            std::uint32_t const rate = readU32(bytes, payload + 4);
            std::uint16_t const bits = readU16(bytes, payload + 14);
            if (format != k_format_pcm || channels != 1 || rate == 0 ||
                rate > static_cast<std::uint32_t>(std::numeric_limits<int>::max()) ||
                bits != k_bits_per_sample) {
                return std::nullopt;
            }
            sample_rate = static_cast<int>(rate);
        } else if (tagIs(bytes, at, "data")) {
            if (!sample_rate.has_value() || size % 2 != 0) return std::nullopt;
            PcmClip clip;
            clip.sample_rate = *sample_rate;
            clip.samples.reserve(size / 2);
            for (std::size_t i = 0; i < size; i += 2) {
                auto const value = static_cast<std::int16_t>(readU16(bytes, payload + i));
                clip.samples.push_back(static_cast<float>(value) / k_int16_scale);
            }
            return clip;
        }
        at = payload + size + (size % 2);
    }
    return std::nullopt;
}

std::vector<float> resampleBandLimited(std::span<float const> samples, int from_rate, int to_rate) {
    if (from_rate == to_rate) return {samples.begin(), samples.end()};
    if (samples.empty()) return {};
    double const ratio = static_cast<double>(from_rate) / static_cast<double>(to_rate);
    double const scale = std::max(1.0, ratio);
    auto const count = std::max<std::size_t>(
        1, static_cast<std::size_t>(
               std::llround(static_cast<double>(samples.size()) * static_cast<double>(to_rate) /
                            static_cast<double>(from_rate))));
    static std::vector<double> const k_table = resampleKernelTable();
    auto const last = static_cast<std::int64_t>(samples.size()) - 1;
    double const reach = k_resample_half_width * scale;
    std::vector<float> out(count);
    for (std::size_t i = 0; i < count; ++i) {
        double const position = static_cast<double>(i) * ratio;
        auto const first = static_cast<std::int64_t>(std::floor(position - reach)) + 1;
        auto const stop = static_cast<std::int64_t>(std::ceil(position + reach));
        double weight_sum = 0.0;
        double value_sum = 0.0;
        for (std::int64_t j = first; j < stop; ++j) {
            double const t = std::abs(position - static_cast<double>(j)) / scale;
            if (t >= k_resample_half_width) continue;
            double const at = t * k_resample_table_per_unit;
            auto const entry = static_cast<std::size_t>(at);
            double const fraction = at - static_cast<double>(entry);
            double const weight = k_table[entry] + (k_table[entry + 1] - k_table[entry]) * fraction;
            weight_sum += weight;
            value_sum +=
                weight * samples[static_cast<std::size_t>(std::clamp<std::int64_t>(j, 0, last))];
        }
        out[i] = static_cast<float>(value_sum / weight_sum);
    }
    return out;
}

}  // namespace unbound
