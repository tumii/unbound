/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/voice_samples.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/game/voice_line.hpp"

namespace unbound::app {
namespace {

namespace fs = std::filesystem;

constexpr auto k_shazbot = static_cast<std::size_t>(VoiceLineId::k_shazbot);

void put32(std::string& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<char>((v >> (8U * i)) & 0xFFU));
}
void put16(std::string& b, std::uint16_t v) {
    b.push_back(static_cast<char>(v & 0xFFU));
    b.push_back(static_cast<char>(v >> 8U));
}

// A minimal mono PCM16 WAV of `samples` at 22050 Hz.
std::string monoWav(std::vector<std::int16_t> const& samples) {
    std::string b = "RIFF";
    put32(b, static_cast<std::uint32_t>(36 + samples.size() * 2));
    b += "WAVEfmt ";
    put32(b, 16);
    put16(b, 1);
    put16(b, 1);
    put32(b, 22'050);
    put32(b, 22'050 * 2);
    put16(b, 2);
    put16(b, 16);
    b += "data";
    put32(b, static_cast<std::uint32_t>(samples.size() * 2));
    for (std::int16_t s : samples) put16(b, static_cast<std::uint16_t>(s));
    return b;
}

fs::path freshDir(std::string const& name) {
    fs::path const dir = fs::path(::testing::TempDir()) / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

void writeSample(fs::path const& dir, std::string const& bytes) {
    fs::path const file =
        dir / std::string(voiceLineDescription(VoiceLineId::k_shazbot).sample_file);
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << bytes;
}

TEST(LoadVoiceSamplesTest, AValidWavFillsItsLinesEntry) {
    fs::path const dir = freshDir("voice_samples_valid");
    writeSample(dir, monoWav({16384, -16384, 0}));
    VoiceSampleBank const bank = loadVoiceSamples(dir);
    ASSERT_TRUE(bank[k_shazbot].has_value());
    EXPECT_EQ(bank[k_shazbot]->sample_rate, 22'050);
    EXPECT_EQ(bank[k_shazbot]->samples.size(), 3U);
}

TEST(LoadVoiceSamplesTest, AMissingFileLeavesTheEntryEmpty) {
    VoiceSampleBank const bank = loadVoiceSamples(freshDir("voice_samples_missing"));
    EXPECT_FALSE(bank[k_shazbot].has_value());
}

TEST(LoadVoiceSamplesTest, AGarbageFileLeavesTheEntryEmpty) {
    fs::path const dir = freshDir("voice_samples_garbage");
    writeSample(dir, "this is not a wave file at all");
    EXPECT_FALSE(loadVoiceSamples(dir)[k_shazbot].has_value());
}

TEST(LoadVoiceSamplesTest, OnlyShazbotsEntryHasAClipWhenOnlyItsFileExists) {
    fs::path const dir = freshDir("voice_samples_only_shazbot");
    writeSample(dir, monoWav({16384, -16384, 0}));
    ASSERT_TRUE(fs::exists(dir / "shazbot.wav"));
    VoiceSampleBank const bank = loadVoiceSamples(dir);
    ASSERT_EQ(bank.size(), static_cast<std::size_t>(VoiceLineId::k_count));
    for (std::size_t i = 0; i < bank.size(); ++i) {
        EXPECT_EQ(bank[i].has_value(), i == k_shazbot) << i;
    }
}

TEST(LoadVoiceSamplesTest, ANonexistentPackDirLeavesEveryEntryEmpty) {
    fs::path const dir = freshDir("voice_samples_absent") / "no_such_pack";
    ASSERT_FALSE(fs::exists(dir));
    VoiceSampleBank const bank = loadVoiceSamples(dir);
    ASSERT_EQ(bank.size(), static_cast<std::size_t>(VoiceLineId::k_count));
    for (std::size_t i = 0; i < bank.size(); ++i) EXPECT_FALSE(bank[i].has_value()) << i;
}

TEST(LoadVoiceSamplesTest, TheShippedDefaultPackFillsEveryLine) {
    fs::path const pack = fs::path("sounds") / "voice" / std::string(k_default_voice_pack);
    ASSERT_TRUE(fs::is_directory(pack)) << pack << " missing from the runfiles";
    VoiceSampleBank const bank = loadVoiceSamples(pack);
    ASSERT_EQ(bank.size(), static_cast<std::size_t>(VoiceLineId::k_count));
    for (std::size_t i = 0; i < bank.size(); ++i) {
        ASSERT_TRUE(bank[i].has_value()) << i;
        EXPECT_GT(bank[i]->sample_rate, 0) << i;
        EXPECT_FALSE(bank[i]->samples.empty()) << i;
    }
}

}  // namespace
}  // namespace unbound::app
