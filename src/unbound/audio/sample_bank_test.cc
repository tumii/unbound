/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sample_bank.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <string_view>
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
    std::ifstream file("sounds/voice/standin/shazbot.wav", std::ios::binary);
    ASSERT_TRUE(file.good()) << "sounds/voice/standin/shazbot.wav missing from the runfiles";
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

TEST(ResampleLinearTest, EqualRatesAreTheIdentity) {
    std::vector<float> const in{0.1F, -0.2F, 0.3F};
    EXPECT_EQ(resampleLinear(in, 44'100, 44'100), in);
}

TEST(ResampleLinearTest, LengthIsTheRoundedRateRatio) {
    std::vector<float> const in(441, 0.25F);
    EXPECT_EQ(resampleLinear(in, 44'100, 48'000).size(), 480U);
    std::vector<float> const back(480, 0.25F);
    EXPECT_EQ(resampleLinear(back, 48'000, 44'100).size(), 441U);
    std::vector<float> const odd(1'000, 0.0F);
    EXPECT_EQ(resampleLinear(odd, 48'000, 44'100).size(),
              static_cast<std::size_t>(std::lround(1'000.0 * 44'100.0 / 48'000.0)));
    EXPECT_EQ(resampleLinear(std::vector<float>{0.5F}, 48'000, 8'000).size(), 1U);
}

TEST(ResampleLinearTest, ConstantStaysConstantAndTheFirstSampleIsKept) {
    std::vector<float> const in(300, 0.375F);
    for (float s : resampleLinear(in, 44'100, 48'000)) EXPECT_FLOAT_EQ(s, 0.375F);
    for (float s : resampleLinear(in, 48'000, 22'050)) EXPECT_FLOAT_EQ(s, 0.375F);
    std::vector<float> const ramp{-0.7F, 0.1F, 0.2F};
    EXPECT_FLOAT_EQ(resampleLinear(ramp, 44'100, 48'000).front(), -0.7F);
}

TEST(ResampleLinearTest, ARampStaysMonotone) {
    std::vector<float> ramp(500);
    for (std::size_t i = 0; i < ramp.size(); ++i) ramp[i] = static_cast<float>(i) / 500.0F;
    for (auto [from, to] : {std::pair{44'100, 48'000}, std::pair{48'000, 44'100}}) {
        std::vector<float> const out = resampleLinear(ramp, from, to);
        for (std::size_t i = 1; i < out.size(); ++i) EXPECT_GE(out[i], out[i - 1]) << i;
    }
}

TEST(ResampleLinearTest, EmptyInGivesEmptyOut) {
    EXPECT_TRUE(resampleLinear(std::vector<float>{}, 44'100, 48'000).empty());
}

}  // namespace
}  // namespace unbound
