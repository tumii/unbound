/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/capture_audio.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound::app {
namespace {

namespace fs = std::filesystem;

constexpr int k_rate = 48000;
constexpr std::int64_t k_now = 5'000'000'000;

// A chaingun shot fired at the listener's own position, played at `play_at_ns`.
SoundEvent shotAt(std::int64_t play_at_ns) {
    SoundEvent e;
    e.kind = SoundKind::k_fire;
    e.weapon = weapon::WeaponType::k_chaingun_s;
    e.source_id = 1;
    e.play_at_ns = play_at_ns;
    return e;
}

ListenerPose listener() {
    ListenerPose pose;
    pose.agent_id = 1;
    return pose;
}

TEST(CaptureAudioTest, AnEmptyQueueRendersSilence) {
    VoiceBanks const bank{};
    CaptureAudio audio(k_rate, bank, SoundKindVolumes{}, 1.0F);
    SoundQueue queue;
    audio.render(&queue, listener(), SoundScene{}, k_now, 1234);
    ASSERT_EQ(audio.interleaved().size(), 2u * 1234u);
    for (float const v : audio.interleaved()) EXPECT_EQ(v, 0.0F);
}

TEST(CaptureAudioTest, ZeroSamplesAppendNothingButDrainTheQueue) {
    VoiceBanks const bank{};
    CaptureAudio audio(k_rate, bank, SoundKindVolumes{}, 1.0F);
    SoundQueue queue;
    queue.push(shotAt(k_now));
    audio.render(&queue, listener(), SoundScene{}, k_now, 0);
    EXPECT_TRUE(audio.interleaved().empty());
    EXPECT_TRUE(queue.drain().empty());
}

TEST(CaptureAudioTest, ASoundStartsAtItsPlayTimeOnTheVirtualClock) {
    VoiceBanks const bank{};
    CaptureAudio audio(k_rate, bank, SoundKindVolumes{}, 1.0F);
    SoundQueue queue;
    queue.push(shotAt(k_now + 100'000'000));
    int const frames = k_rate / 2;
    audio.render(&queue, listener(), SoundScene{}, k_now, frames);
    std::vector<float> const& out = audio.interleaved();
    ASSERT_EQ(out.size(), 2u * static_cast<std::size_t>(frames));
    std::size_t const onset = k_rate / 10;
    std::size_t const piece = k_rate / 100;
    for (std::size_t i = 0; i < 2 * (onset - piece); ++i) {
        ASSERT_EQ(out[i], 0.0F) << "sound before its play time at frame " << i / 2;
    }
    bool heard = false;
    for (std::size_t i = 2 * onset; i < out.size(); ++i) heard = heard || out[i] != 0.0F;
    EXPECT_TRUE(heard);
}

TEST(CaptureAudioTest, ZeroMasterGainIsSilent) {
    VoiceBanks const bank{};
    CaptureAudio audio(k_rate, bank, SoundKindVolumes{}, 0.0F);
    SoundQueue queue;
    queue.push(shotAt(k_now));
    audio.render(&queue, listener(), SoundScene{}, k_now, k_rate / 2);
    for (float const v : audio.interleaved()) ASSERT_EQ(v, 0.0F);
}

TEST(CaptureAudioTest, EveryValueIsClippedToUnitRange) {
    VoiceBanks const bank{};
    CaptureAudio audio(k_rate, bank, SoundKindVolumes{}, 1000.0F);
    SoundQueue queue;
    queue.push(shotAt(k_now));
    audio.render(&queue, listener(), SoundScene{}, k_now, k_rate / 2);
    bool heard = false;
    for (float const v : audio.interleaved()) {
        ASSERT_GE(v, -1.0F);
        ASSERT_LE(v, 1.0F);
        heard = heard || v != 0.0F;
    }
    EXPECT_TRUE(heard);
}

TEST(CaptureAudioTest, RenderCallsAppendInOrder) {
    VoiceBanks const bank{};
    CaptureAudio audio(k_rate, bank, SoundKindVolumes{}, 1.0F);
    SoundQueue queue;
    audio.render(&queue, listener(), SoundScene{}, k_now, 100);
    audio.render(&queue, listener(), SoundScene{}, k_now + 1'000'000, 300);
    EXPECT_EQ(audio.interleaved().size(), 2u * 400u);
}

TEST(CaptureAudioTest, AVoiceLineInBankOneIsHeardFromBankOne) {
    VoiceBanks banks{};
    banks[1][static_cast<std::size_t>(VoiceLineId::k_shazbot)] =
        PcmClip{.sample_rate = k_rate, .samples = std::vector<float>(4'800, 0.5F)};
    CaptureAudio audio(k_rate, banks, SoundKindVolumes{}, 1.0F);
    SoundQueue queue;
    SoundEvent e;
    e.kind = SoundKind::k_voice_line;
    e.source_id = 2;
    e.play_at_ns = k_now;
    e.voice_line = VoiceLineId::k_shazbot;
    e.voice_placement = VoicePlacement::k_radio;
    e.voice_bank = 1;
    queue.push(e);
    audio.render(&queue, listener(), SoundScene{}, k_now, k_rate / 20);
    bool heard = false;
    for (float v : audio.interleaved()) heard = heard || v != 0.0F;
    EXPECT_TRUE(heard);
}

TEST(CaptureAudioTest, AVoiceLineInBankOneIsSilentWhenOnlyBankZeroHoldsIt) {
    VoiceBanks banks{};
    banks[0][static_cast<std::size_t>(VoiceLineId::k_shazbot)] =
        PcmClip{.sample_rate = k_rate, .samples = std::vector<float>(4'800, 0.5F)};
    CaptureAudio audio(k_rate, banks, SoundKindVolumes{}, 1.0F);
    SoundQueue queue;
    SoundEvent e;
    e.kind = SoundKind::k_voice_line;
    e.source_id = 2;
    e.play_at_ns = k_now;
    e.voice_line = VoiceLineId::k_shazbot;
    e.voice_placement = VoicePlacement::k_radio;
    e.voice_bank = 1;
    queue.push(e);
    audio.render(&queue, listener(), SoundScene{}, k_now, k_rate / 20);
    for (float v : audio.interleaved()) ASSERT_EQ(v, 0.0F);
}

std::uint32_t u32At(std::vector<std::uint8_t> const& b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at]) | (static_cast<std::uint32_t>(b[at + 1]) << 8) |
           (static_cast<std::uint32_t>(b[at + 2]) << 16) |
           (static_cast<std::uint32_t>(b[at + 3]) << 24);
}

std::uint16_t u16At(std::vector<std::uint8_t> const& b, std::size_t at) {
    return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8));
}

std::string tagAt(std::vector<std::uint8_t> const& b, std::size_t at) {
    return std::string(b.begin() + static_cast<std::ptrdiff_t>(at),
                       b.begin() + static_cast<std::ptrdiff_t>(at + 4));
}

void expectHeader(std::vector<std::uint8_t> const& b, int rate, std::uint32_t data_bytes) {
    ASSERT_GE(b.size(), 44u);
    EXPECT_EQ(tagAt(b, 0), "RIFF");
    EXPECT_EQ(u32At(b, 4), 36 + data_bytes);
    EXPECT_EQ(tagAt(b, 8), "WAVE");
    EXPECT_EQ(tagAt(b, 12), "fmt ");
    EXPECT_EQ(u32At(b, 16), 16u);
    EXPECT_EQ(u16At(b, 20), 1u);
    EXPECT_EQ(u16At(b, 22), 2u);
    EXPECT_EQ(u32At(b, 24), static_cast<std::uint32_t>(rate));
    EXPECT_EQ(u32At(b, 28), static_cast<std::uint32_t>(rate) * 4);
    EXPECT_EQ(u16At(b, 32), 4u);
    EXPECT_EQ(u16At(b, 34), 16u);
    EXPECT_EQ(tagAt(b, 36), "data");
    EXPECT_EQ(u32At(b, 40), data_bytes);
}

TEST(EncodeWavPcm16Test, HeaderFieldsAreAsDocumentedForBothRates) {
    std::vector<float> const values(10, 0.0F);
    for (int const rate : {48000, 44100}) {
        std::vector<std::uint8_t> const bytes = encodeWavPcm16(values, rate);
        expectHeader(bytes, rate, 20);
    }
    expectHeader(encodeWavPcm16({}, 48000), 48000, 0);
}

TEST(EncodeWavPcm16Test, SizeIsHeaderPlusTwoBytesPerValue) {
    for (std::size_t const n : {0u, 2u, 96u, 4802u}) {
        std::vector<float> const values(n, 0.25F);
        EXPECT_EQ(encodeWavPcm16(values, 48000).size(), 44 + 2 * n);
    }
}

TEST(EncodeWavPcm16Test, SamplesAreScaledAndClamped) {
    std::vector<float> const values{-1.0F, 0.0F, 1.0F, 2.0F, -2.0F, 0.5F};
    std::vector<std::uint8_t> const bytes = encodeWavPcm16(values, 48000);
    ASSERT_EQ(bytes.size(), 44u + 12u);
    auto const sample = [&](std::size_t i) {
        return static_cast<std::int16_t>(u16At(bytes, 44 + 2 * i));
    };
    EXPECT_EQ(sample(0), -32767);
    EXPECT_EQ(sample(1), 0);
    EXPECT_EQ(sample(2), 32767);
    EXPECT_EQ(sample(3), 32767);
    EXPECT_EQ(sample(4), -32767);
    EXPECT_EQ(sample(5), 16384);  // lround(0.5 * 32767) rounds half away from zero
}

fs::path freshDir(std::string const& name) {
    fs::path const dir = fs::path(::testing::TempDir()) / "capture_audio_test" / name;
    fs::remove_all(dir);
    return dir;
}

TEST(WriteWavFileTest, WritesTheEncodedBytes) {
    fs::path const dir = freshDir("ok");
    fs::create_directories(dir);
    std::vector<float> const values(100, 0.5F);
    fs::path const path = dir / "audio.wav";
    ASSERT_TRUE(writeWavFile(path.string(), values, 48000));
    EXPECT_EQ(fs::file_size(path), encodeWavPcm16(values, 48000).size());
    // Replacing a longer file leaves exactly the new bytes.
    ASSERT_TRUE(writeWavFile(path.string(), std::vector<float>(4, 0.0F), 48000));
    EXPECT_EQ(fs::file_size(path), 44u + 8u);
}

TEST(WriteWavFileTest, AMissingParentDirectoryFails) {
    fs::path const dir = freshDir("missing");
    EXPECT_FALSE(writeWavFile((dir / "audio.wav").string(), std::vector<float>(4, 0.0F), 48000));
    EXPECT_FALSE(fs::exists(dir));
}

}  // namespace
}  // namespace unbound::app
