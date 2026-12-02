/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sample_bank.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

namespace unbound {

namespace {

constexpr std::size_t k_riff_header_bytes = 12;
constexpr std::size_t k_chunk_header_bytes = 8;
constexpr std::size_t k_fmt_min_bytes = 16;
constexpr std::uint16_t k_format_pcm = 1;
constexpr std::uint16_t k_bits_per_sample = 16;
constexpr float k_int16_scale = 32768.0F;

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

std::vector<float> resampleLinear(std::span<float const> samples, int from_rate, int to_rate) {
    if (from_rate == to_rate) return {samples.begin(), samples.end()};
    if (samples.empty()) return {};
    double const ratio = static_cast<double>(from_rate) / static_cast<double>(to_rate);
    auto const count = std::max<std::size_t>(
        1, static_cast<std::size_t>(
               std::llround(static_cast<double>(samples.size()) * static_cast<double>(to_rate) /
                            static_cast<double>(from_rate))));
    std::size_t const last = samples.size() - 1;
    std::vector<float> out(count);
    for (std::size_t i = 0; i < count; ++i) {
        double const position = std::min(static_cast<double>(i) * ratio, static_cast<double>(last));
        auto const below = static_cast<std::size_t>(position);
        std::size_t const above = std::min(below + 1, last);
        double const fraction = position - static_cast<double>(below);
        double const from = samples[below];
        out[i] = static_cast<float>(from + (static_cast<double>(samples[above]) - from) * fraction);
    }
    return out;
}

}  // namespace unbound
