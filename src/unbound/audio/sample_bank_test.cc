/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sample_bank.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

void put(Bytes& b, std::string_view tag) {
    for (char c : tag) b.push_back(static_cast<std::byte>(c));
}
void put16(Bytes& b, std::uint16_t v) {
    b.push_back(static_cast<std::byte>(v & 0xFFU));
    b.push_back(static_cast<std::byte>(v >> 8U));
}
void put32(Bytes& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::byte>((v >> (8U * i)) & 0xFFU));
}

struct Fmt {
    std::uint16_t tag = 1;
    std::uint16_t channels = 1;
    std::uint32_t rate = 44'100;
    std::uint16_t bits = 16;
};

Bytes fmtChunk(Fmt f) {
    Bytes b;
    put(b, "fmt ");
    put32(b, 16);
    put16(b, f.tag);
    put16(b, f.channels);
    put32(b, f.rate);
    put32(b, f.rate * f.channels * f.bits / 8);
    put16(b, static_cast<std::uint16_t>(f.channels * f.bits / 8));
    put16(b, f.bits);
    return b;
}

Bytes dataChunk(std::vector<std::int16_t> const& samples) {
    Bytes b;
    put(b, "data");
    put32(b, static_cast<std::uint32_t>(samples.size() * 2));
    for (std::int16_t s : samples) put16(b, static_cast<std::uint16_t>(s));
    return b;
}

Bytes chunk(std::string_view id, std::size_t size) {
    Bytes b;
    put(b, id);
    put32(b, static_cast<std::uint32_t>(size));
    for (std::size_t i = 0; i < size; ++i) b.push_back(std::byte{0x5A});
    if (size % 2 == 1) b.push_back(std::byte{0});
    return b;
}

Bytes wav(std::vector<Bytes> const& chunks, std::string_view riff = "RIFF",
          std::string_view wave = "WAVE") {
    Bytes body;
    for (Bytes const& c : chunks) body.insert(body.end(), c.begin(), c.end());
    Bytes b;
    put(b, riff);
    put32(b, static_cast<std::uint32_t>(body.size() + 4));
    put(b, wave);
    b.insert(b.end(), body.begin(), body.end());
    return b;
}

std::optional<PcmClip> decode(Bytes const& b) { return decodeWav(b); }

TEST(DecodeWavTest, DecodesMonoPcm16AtItsRateScaledBy32768) {
    for (std::uint32_t rate : {44'100U, 22'050U}) {
        std::optional<PcmClip> const clip =
            decode(wav({fmtChunk({.rate = rate}), dataChunk({-32768, 16384, 0, 32767})}));
        ASSERT_TRUE(clip.has_value()) << rate;
        EXPECT_EQ(clip->sample_rate, static_cast<int>(rate));
        ASSERT_EQ(clip->samples.size(), 4U);
        EXPECT_FLOAT_EQ(clip->samples[0], -1.0F);
        EXPECT_FLOAT_EQ(clip->samples[1], 0.5F);
        EXPECT_FLOAT_EQ(clip->samples[2], 0.0F);
        EXPECT_FLOAT_EQ(clip->samples[3], 32767.0F / 32768.0F);
    }
}

TEST(DecodeWavTest, SkipsUnknownChunksIncludingAnOddSizedOneWithItsPad) {
    std::optional<PcmClip> const clip =
        decode(wav({chunk("LIST", 4), fmtChunk({}), chunk("junk", 3), dataChunk({16384, -16384})}));
    ASSERT_TRUE(clip.has_value());
    ASSERT_EQ(clip->samples.size(), 2U);
    EXPECT_FLOAT_EQ(clip->samples[0], 0.5F);
    EXPECT_FLOAT_EQ(clip->samples[1], -0.5F);
}

TEST(DecodeWavTest, AnEmptyDataChunkGivesNoSamples) {
    std::optional<PcmClip> const clip = decode(wav({fmtChunk({}), dataChunk({})}));
    ASSERT_TRUE(clip.has_value());
    EXPECT_TRUE(clip->samples.empty());
}

TEST(DecodeWavTest, RejectsABadHeader) {
    EXPECT_FALSE(decode(Bytes{}).has_value());
    Bytes const good = wav({fmtChunk({}), dataChunk({1})});
    EXPECT_FALSE(decode(Bytes(good.begin(), good.begin() + 11)).has_value());
    EXPECT_FALSE(decode(wav({fmtChunk({}), dataChunk({1})}, "RIFX")).has_value());
    EXPECT_FALSE(decode(wav({fmtChunk({}), dataChunk({1})}, "RIFF", "WAVX")).has_value());
}

TEST(DecodeWavTest, RejectsMissingOrMisorderedChunks) {
    EXPECT_FALSE(decode(wav({dataChunk({1})})).has_value());
    EXPECT_FALSE(decode(wav({fmtChunk({})})).has_value());
    EXPECT_FALSE(decode(wav({dataChunk({1}), fmtChunk({})})).has_value());
}

TEST(DecodeWavTest, RejectsAnotherFormat) {
    EXPECT_FALSE(decode(wav({fmtChunk({.tag = 3}), dataChunk({1})})).has_value());
    EXPECT_FALSE(decode(wav({fmtChunk({.channels = 2}), dataChunk({1, 2})})).has_value());
    EXPECT_FALSE(decode(wav({fmtChunk({.bits = 8}), dataChunk({1})})).has_value());
    EXPECT_FALSE(decode(wav({fmtChunk({.bits = 24}), dataChunk({1, 2, 3})})).has_value());
    EXPECT_FALSE(decode(wav({fmtChunk({.rate = 0}), dataChunk({1})})).has_value());
    EXPECT_FALSE(decode(wav({fmtChunk({.rate = 0x80000000U}), dataChunk({1})})).has_value())
        << "a rate above INT_MAX";
    EXPECT_TRUE(decode(wav({fmtChunk({.rate = 0x7FFFFFFFU}), dataChunk({1})})).has_value())
        << "INT_MAX itself is a valid rate";
}

TEST(DecodeWavTest, AcceptsTheShippedVoiceSample) {
    std::ifstream file("sounds/voice/standin_deep/shazbot.wav", std::ios::binary);
    ASSERT_TRUE(file.good()) << "sounds/voice/standin_deep/shazbot.wav missing from the runfiles";
    std::vector<char> const raw{std::istreambuf_iterator<char>(file),
                                std::istreambuf_iterator<char>()};
    Bytes bytes(raw.size());
    std::memcpy(bytes.data(), raw.data(), raw.size());
    std::optional<PcmClip> const clip = decode(bytes);
    ASSERT_TRUE(clip.has_value());
    EXPECT_GT(clip->sample_rate, 0);
    EXPECT_FALSE(clip->samples.empty());
}

TEST(DecodeWavTest, RejectsAChunkRunningPastTheEnd) {
    Bytes b = wav({fmtChunk({}), dataChunk({1, 2, 3, 4})});
    b.resize(b.size() - 2);
    EXPECT_FALSE(decode(b).has_value());
    Bytes c = wav({chunk("LIST", 4), fmtChunk({}), dataChunk({1})});
    c[12 + 4] = std::byte{0xFF};  // the LIST chunk's size now runs far past the end
    EXPECT_FALSE(decode(c).has_value());
}

TEST(DecodeWavTest, RejectsAnOddDataSize) {
    Bytes data;
    put(data, "data");
    put32(data, 3);
    put16(data, 1);
    data.push_back(std::byte{0});
    data.push_back(std::byte{0});  // pad
    EXPECT_FALSE(decode(wav({fmtChunk({}), data})).has_value());
}

constexpr double k_pi = 3.14159265358979323846;

std::vector<float> sine(std::size_t n, double freq, int rate, double amplitude) {
    std::vector<float> out(n);
    for (std::size_t i = 0; i < n; ++i)
        out[i] = static_cast<float>(amplitude *
                                    std::sin(2.0 * k_pi * freq * static_cast<double>(i) / rate));
    return out;
}

double rms(std::span<float const> s) {
    double sum = 0.0;
    for (float v : s) sum += static_cast<double>(v) * v;
    return std::sqrt(sum / static_cast<double>(s.size()));
}

/// The samples of `out` more than `margin` output samples from either end.
std::span<float const> interior(std::vector<float> const& out, std::size_t margin) {
    return std::span<float const>(out).subspan(margin, out.size() - 2 * margin);
}

/// Output samples covering 64 * s input samples at the given rates, rounded up, plus slack.
std::size_t endMargin(int from, int to) {
    double const s = std::max(1.0, static_cast<double>(from) / to);
    return static_cast<std::size_t>(std::ceil(64.0 * s * to / from)) + 8;
}

TEST(ResampleBandLimitedTest, EqualRatesAreTheIdentityAtAnyLength) {
    std::vector<float> const empty;
    EXPECT_TRUE(resampleBandLimited(empty, 44'100, 44'100).empty());
    std::vector<float> const one{0.4F};
    EXPECT_EQ(resampleBandLimited(one, 24'000, 24'000), one);
    std::vector<float> const in{0.1F, -0.2F, 0.3F, 0.9F, -1.0F};
    EXPECT_EQ(resampleBandLimited(in, 44'100, 44'100), in);
    std::vector<float> const long_in = sine(1'000, 3'000.0, 22'050, 0.7);
    EXPECT_EQ(resampleBandLimited(long_in, 22'050, 22'050), long_in);
}

TEST(ResampleBandLimitedTest, EmptyInGivesEmptyOutAtDifferentRates) {
    std::vector<float> const empty;
    EXPECT_TRUE(resampleBandLimited(empty, 24'000, 44'100).empty());
    EXPECT_TRUE(resampleBandLimited(empty, 44'100, 22'050).empty());
}

TEST(ResampleBandLimitedTest, LengthIsTheRoundedRateRatio) {
    struct Case {
        std::size_t n;
        int from;
        int to;
    };
    for (Case c : {Case{47, 24'000, 44'100}, Case{441, 44'100, 48'000}, Case{480, 48'000, 44'100},
                   Case{1'000, 48'000, 44'100}, Case{999, 44'100, 22'050},
                   Case{333, 22'050, 44'100}, Case{1'001, 24'000, 48'000}}) {
        std::vector<float> const in(c.n, 0.25F);
        auto const expected = static_cast<std::size_t>(
            std::lround(static_cast<double>(c.n) * c.to / static_cast<double>(c.from)));
        EXPECT_EQ(resampleBandLimited(in, c.from, c.to).size(), expected)
            << c.n << " " << c.from << "->" << c.to;
    }
}

TEST(ResampleBandLimitedTest, OneInputSampleGivesAtLeastOneOutput) {
    std::vector<float> const one{0.5F};
    EXPECT_GE(resampleBandLimited(one, 48'000, 8'000).size(), 1U);
    EXPECT_GE(resampleBandLimited(one, 44'100, 22'050).size(), 1U);
    EXPECT_GE(resampleBandLimited(one, 22'050, 44'100).size(), 1U);
}

TEST(ResampleBandLimitedTest, AConstantStaysConstantAtEveryOutputIncludingTheEnds) {
    for (float level : {0.3F, -0.75F}) {
        std::vector<float> const in(500, level);
        for (auto [from, to] : {std::pair{24'000, 44'100}, std::pair{22'050, 44'100},
                                std::pair{44'100, 22'050}, std::pair{48'000, 44'100}}) {
            std::vector<float> const out = resampleBandLimited(in, from, to);
            ASSERT_FALSE(out.empty());
            for (std::size_t i = 0; i < out.size(); ++i)
                ASSERT_NEAR(out[i], level, 1e-6) << from << "->" << to << " at " << i;
        }
    }
}

TEST(ResampleBandLimitedTest, APassbandSineKeepsItsFrequencyAndAmplitude) {
    constexpr double k_amplitude = 0.5;
    for (auto [from, to] : {std::pair{24'000, 44'100}, std::pair{22'050, 44'100},
                            std::pair{24'000, 48'000}, std::pair{44'100, 22'050}}) {
        double const freq = 0.4 * std::min(from, to);
        std::vector<float> const out = resampleBandLimited(
            sine(static_cast<std::size_t>(from), freq, from, k_amplitude), from, to);
        std::size_t const margin = endMargin(from, to);
        std::span<float const> const mid = interior(out, margin);
        EXPECT_NEAR(rms(mid) * std::sqrt(2.0), k_amplitude, k_amplitude * 1e-3)
            << from << "->" << to;
        // Frequency: the interior projects onto a sine of `freq` at the output rate with the
        // full amplitude (a shifted frequency would decorrelate over the many periods).
        double re = 0.0;
        double im = 0.0;
        for (std::size_t k = 0; k < mid.size(); ++k) {
            double const phase = 2.0 * k_pi * freq * static_cast<double>(k + margin) / to;
            re += mid[k] * std::sin(phase);
            im += mid[k] * std::cos(phase);
        }
        double const projected = 2.0 * std::hypot(re, im) / static_cast<double>(mid.size());
        EXPECT_NEAR(projected, k_amplitude, k_amplitude * 1e-2) << from << "->" << to;
    }
}

TEST(ResampleBandLimitedTest, UpsamplingLeavesNoImageAboveTheSourceNyquist) {
    constexpr int k_from = 24'000;
    constexpr int k_to = 44'100;
    std::vector<float> const out =
        resampleBandLimited(sine(k_from, 9'600.0, k_from, 0.5), k_from, k_to);
    // A Blackman-Harris-windowed DFT of an interior stretch of the output.
    constexpr std::size_t k_n = 4'096;
    ASSERT_GT(out.size(), k_n + 2 * endMargin(k_from, k_to));
    std::size_t const start = (out.size() - k_n) / 2;
    std::vector<double> x(k_n);
    for (std::size_t i = 0; i < k_n; ++i) {
        double const u = 2.0 * k_pi * static_cast<double>(i) / (k_n - 1);
        double const w =
            0.35875 - 0.48829 * std::cos(u) + 0.14128 * std::cos(2 * u) - 0.01168 * std::cos(3 * u);
        x[i] = w * out[start + i];
    }
    double total = 0.0;
    double above = 0.0;
    for (std::size_t bin = 0; bin <= k_n / 2; ++bin) {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t i = 0; i < k_n; ++i) {
            double const phase = 2.0 * k_pi * static_cast<double>(bin * i % k_n) / k_n;
            re += x[i] * std::cos(phase);
            im -= x[i] * std::sin(phase);
        }
        double const energy = re * re + im * im;
        total += energy;
        if (static_cast<double>(bin) * k_to / k_n > k_from / 2.0) above += energy;
    }
    ASSERT_GT(total, 0.0);
    EXPECT_LT(10.0 * std::log10(above / total), -80.0);
}

TEST(ResampleBandLimitedTest, DownsamplingRejectsASineAboveTheTargetBand) {
    constexpr int k_from = 44'100;
    constexpr int k_to = 22'050;
    std::vector<float> const in = sine(k_from, 0.55 * k_to, k_from, 0.5);
    std::vector<float> const out = resampleBandLimited(in, k_from, k_to);
    double const ratio = rms(interior(out, endMargin(k_from, k_to))) / rms(in);
    EXPECT_LT(20.0 * std::log10(ratio), -60.0);
}

}  // namespace
}  // namespace unbound
