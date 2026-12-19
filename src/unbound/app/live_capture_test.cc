/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The pure parts of a live capture: slots, pacing, audio alignment, ffmpeg argv, capture.json and
// the output directory check.
#include "src/unbound/app/live_capture.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_player.hpp"
#include "src/unbound/audio/sound_tap.hpp"

namespace unbound::app {
namespace {

namespace fs = std::filesystem;

constexpr std::int64_t k_t0 = 5'000'000'000;

TEST(LiveCaptureSlotTest, TheFirstStampIsSlotZero) { EXPECT_EQ(liveCaptureSlot(k_t0, k_t0), 0); }

TEST(LiveCaptureSlotTest, TheSlotTurnsOverHalfAPeriodAfterItsStart) {
    EXPECT_EQ(liveCaptureSlot(k_t0 + 8'333'332, k_t0), 0);
    EXPECT_EQ(liveCaptureSlot(k_t0 + 8'333'333, k_t0), 1);
}

TEST(LiveCaptureSlotTest, TheMiddleOfSlotKIsSlotK) {
    constexpr std::int64_t k_period = 16'666'666;
    EXPECT_EQ(liveCaptureSlot(k_t0 + (7 * k_period), k_t0), 7);
    EXPECT_EQ(liveCaptureSlot(k_t0 + (7 * k_period) + 8'333'332, k_t0), 7);
    EXPECT_EQ(liveCaptureSlot(k_t0 + (7 * k_period) + 8'333'333, k_t0), 8);
}

TEST(LiveCaptureSlotTest, StampsOneDisplayPeriodApartGetConsecutiveSlots) {
    for (std::int64_t i = 0; i < 600; ++i) {
        ASSERT_EQ(liveCaptureSlot(k_t0 + (i * 16'666'667), k_t0), i) << i;
    }
}

TEST(LiveCaptureSlotTest, OneSecondIsSixtySlots) {
    EXPECT_EQ(liveCaptureSlot(k_t0 + 1'000'000'000, k_t0), 60);
}

TEST(LiveCapturePacerTest, ConsecutiveSlotsWriteEachFrameOnce) {
    LiveCapturePacer p;
    EXPECT_EQ(p.arrive(0), 0);
    EXPECT_EQ(p.arrive(1), 1);
    EXPECT_EQ(p.arrive(2), 1);
    EXPECT_EQ(p.arrive(3), 1);
    EXPECT_EQ(p.finish(), 1);
    EXPECT_EQ(p.written(), 4);
    EXPECT_EQ(p.repeated(), 0);
}

TEST(LiveCapturePacerTest, ASameSlotFrameReplacesThePendingOne) {
    LiveCapturePacer p;
    EXPECT_EQ(p.arrive(0), 0);
    EXPECT_EQ(p.arrive(0), 0);
    EXPECT_EQ(p.arrive(1), 1);
    EXPECT_EQ(p.finish(), 1);
    EXPECT_EQ(p.written(), 2);
    EXPECT_EQ(p.repeated(), 0);
}

TEST(LiveCapturePacerTest, AGapRepeatsThePendingFrame) {
    LiveCapturePacer p;
    EXPECT_EQ(p.arrive(0), 0);
    EXPECT_EQ(p.arrive(3), 3);
    EXPECT_EQ(p.finish(), 1);
    EXPECT_EQ(p.written(), 4);
    EXPECT_EQ(p.repeated(), 2);
}

TEST(LiveCapturePacerTest, OneFrameIsWrittenOnceAtTheEnd) {
    LiveCapturePacer p;
    EXPECT_EQ(p.arrive(0), 0);
    EXPECT_EQ(p.written(), 0);
    EXPECT_EQ(p.finish(), 1);
    EXPECT_EQ(p.written(), 1);
    EXPECT_EQ(p.repeated(), 0);
}

TEST(LiveCapturePacerTest, FinishWithoutAPendingFrameWritesNothing) {
    LiveCapturePacer empty;
    EXPECT_EQ(empty.finish(), 0);
    LiveCapturePacer done;
    (void)done.arrive(0);
    EXPECT_EQ(done.finish(), 1);
    EXPECT_EQ(done.finish(), 0);
    EXPECT_EQ(done.written(), 1);
}

std::size_t stereoFramesFor(std::int64_t video_frames) {
    return static_cast<std::size_t>(video_frames * k_sound_sample_rate / 60);
}

// A ramp of distinct non-zero samples, `stereo_frames` long.
std::vector<float> ramp(std::size_t stereo_frames) {
    std::vector<float> s(stereo_frames * 2);
    for (std::size_t i = 0; i < s.size(); ++i) {
        s[i] = static_cast<float>(i + 1) / static_cast<float>(s.size() + 1);
    }
    return s;
}

TEST(AlignLiveCaptureAudioTest, NoChunksGiveSilenceOfTheVideosLength) {
    std::vector<float> const out = alignLiveCaptureAudio({}, k_t0, 60);
    ASSERT_EQ(out.size(), stereoFramesFor(60) * 2);
    for (float const s : out) {
        EXPECT_EQ(s, 0.0F);
    }
}

TEST(AlignLiveCaptureAudioTest, TheLengthFollowsTheVideoFrameCount) {
    std::vector<SoundTapChunk> const chunks{{k_t0, ramp(2000)}};
    for (std::int64_t const frames : {std::int64_t{1}, std::int64_t{60}, std::int64_t{61}}) {
        EXPECT_EQ(alignLiveCaptureAudio(chunks, k_t0, frames).size(), stereoFramesFor(frames) * 2)
            << frames << " frames";
    }
    EXPECT_TRUE(alignLiveCaptureAudio(chunks, k_t0, 0).empty());
}

TEST(AlignLiveCaptureAudioTest, ALateFirstChunkGetsLeadingSilence) {
    std::vector<float> const a = ramp(300);
    std::vector<float> const b = ramp(500);
    std::vector<SoundTapChunk> const chunks{{k_t0 + 10'000'000, a}, {k_t0 + 999'000'000, b}};
    std::size_t const b_start = 44056 * 2;
    std::vector<float> const out = alignLiveCaptureAudio(chunks, k_t0, 120);
    ASSERT_EQ(out.size(), stereoFramesFor(120) * 2);
    for (std::size_t i = 0; i < 441 * 2; ++i) {
        ASSERT_EQ(out[i], 0.0F) << i;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        ASSERT_EQ(out[(441 * 2) + i], a[i]) << i;
    }
    for (std::size_t i = (441 * 2) + a.size(); i < b_start; ++i) {
        ASSERT_EQ(out[i], 0.0F) << i;
    }
    for (std::size_t i = 0; i < b.size(); ++i) {
        ASSERT_EQ(out[b_start + i], b[i]) << i;
    }
    for (std::size_t i = b_start + b.size(); i < out.size(); ++i) {
        ASSERT_EQ(out[i], 0.0F) << i;
    }
}

TEST(AlignLiveCaptureAudioTest, AnEarlyFirstChunkLosesItsLeadingFrames) {
    std::vector<float> const a = ramp(1000);
    std::vector<SoundTapChunk> const chunks{{k_t0 - 10'000'000, a}};
    std::vector<float> const out = alignLiveCaptureAudio(chunks, k_t0, 1);
    ASSERT_EQ(out.size(), stereoFramesFor(1) * 2);
    std::size_t const left = a.size() - (441 * 2);  // shorter than the output: padded
    ASSERT_LT(left, out.size());
    for (std::size_t i = 0; i < left; ++i) {
        ASSERT_EQ(out[i], a[(441 * 2) + i]) << i;
    }
    for (std::size_t i = left; i < out.size(); ++i) {
        ASSERT_EQ(out[i], 0.0F) << i;
    }
}

TEST(AlignLiveCaptureAudioTest, ALongStreamIsCutToTheVideo) {
    std::vector<float> const a = ramp(5000);
    std::vector<float> const out = alignLiveCaptureAudio({{{k_t0, a}}}, k_t0, 1);
    ASSERT_EQ(out.size(), stereoFramesFor(1) * 2);
    for (std::size_t i = 0; i < out.size(); ++i) {
        ASSERT_EQ(out[i], a[i]) << i;
    }
}

// The stamp that lands exactly on stereo frame `f` after t0.
std::int64_t stampAtFrame(std::int64_t f) {
    return k_t0 + (((f * 1'000'000'000) + (k_sound_sample_rate / 2)) / k_sound_sample_rate);
}

TEST(AlignLiveCaptureAudioTest, ContiguousStampsEqualOneConcatenatedChunk) {
    std::vector<float> const all = ramp(441 * 4);
    std::vector<SoundTapChunk> split;
    for (std::size_t c = 0; c < 4; ++c) {
        auto const from = all.begin() + static_cast<std::ptrdiff_t>(c * 441 * 2);
        split.push_back({k_t0 + (static_cast<std::int64_t>(c) * k_sound_chunk_ns),
                         std::vector<float>(from, from + (441 * 2))});
    }
    std::vector<SoundTapChunk> const whole{{k_t0, all}};
    EXPECT_EQ(alignLiveCaptureAudio(split, k_t0, 12), alignLiveCaptureAudio(whole, k_t0, 12));
}

TEST(AlignLiveCaptureAudioTest, AStampAtTheResyncLimitIsPlacedContiguously) {
    std::vector<float> const a = ramp(300);
    std::vector<float> const b = ramp(200);
    std::vector<SoundTapChunk> const chunks{
        {k_t0, a}, {stampAtFrame(300 + k_live_capture_audio_resync_frames), b}};
    std::vector<float> const out = alignLiveCaptureAudio(chunks, k_t0, 60);
    for (std::size_t i = 0; i < a.size(); ++i) {
        ASSERT_EQ(out[i], a[i]) << i;
    }
    for (std::size_t i = 0; i < b.size(); ++i) {
        ASSERT_EQ(out[a.size() + i], b[i]) << i;
    }
    for (std::size_t i = a.size() + b.size(); i < out.size(); ++i) {
        ASSERT_EQ(out[i], 0.0F) << i;
    }
}

TEST(AlignLiveCaptureAudioTest, AStampOneFramePastTheResyncLimitStartsAtItsStamp) {
    std::vector<float> const a = ramp(300);
    std::vector<float> const b = ramp(200);
    std::int64_t const s = 300 + k_live_capture_audio_resync_frames + 1;
    std::vector<SoundTapChunk> const chunks{{k_t0, a}, {stampAtFrame(s), b}};
    std::vector<float> const out = alignLiveCaptureAudio(chunks, k_t0, 60);
    auto const b_start = static_cast<std::size_t>(s) * 2;
    for (std::size_t i = 0; i < a.size(); ++i) {
        ASSERT_EQ(out[i], a[i]) << i;
    }
    for (std::size_t i = a.size(); i < b_start; ++i) {
        ASSERT_EQ(out[i], 0.0F) << i;
    }
    for (std::size_t i = 0; i < b.size(); ++i) {
        ASSERT_EQ(out[b_start + i], b[i]) << i;
    }
}

TEST(AlignLiveCaptureAudioTest, AStampBehindThePreviousEndIsPlacedContiguously) {
    std::vector<float> const a = ramp(300);
    std::vector<float> const b = ramp(200);
    std::vector<SoundTapChunk> const chunks{{stampAtFrame(100), a}, {k_t0, b}};
    std::vector<float> const out = alignLiveCaptureAudio(chunks, k_t0, 60);
    for (std::size_t i = 0; i < 100 * 2; ++i) {
        ASSERT_EQ(out[i], 0.0F) << i;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        ASSERT_EQ(out[(100 * 2) + i], a[i]) << i;
    }
    for (std::size_t i = 0; i < b.size(); ++i) {
        ASSERT_EQ(out[(100 * 2) + a.size() + i], b[i]) << i;
    }
}

TEST(LiveCaptureArgsTest, VideoArgsForBgra) {
    std::vector<std::string> const expected{
        "ffmpeg",    "-hide_banner", "-loglevel", "error",       "-y",        "-f",
        "rawvideo",  "-pix_fmt",     "bgra",      "-video_size", "1920x1080", "-framerate",
        "60",        "-i",           "-",         "-c:v",        "libx264",   "-preset",
        "ultrafast", "-crf",         "12",        "-pix_fmt",    "yuv420p",   "out/demo/video.mkv"};
    EXPECT_EQ(liveCaptureVideoArgs("out/demo", 1920, 1080, true), expected);
}

TEST(LiveCaptureArgsTest, VideoArgsForRgba) {
    std::vector<std::string> const expected{
        "ffmpeg",    "-hide_banner", "-loglevel", "error",       "-y",      "-f",
        "rawvideo",  "-pix_fmt",     "rgba",      "-video_size", "64x48",   "-framerate",
        "60",        "-i",           "-",         "-c:v",        "libx264", "-preset",
        "ultrafast", "-crf",         "12",        "-pix_fmt",    "yuv420p", "cap/video.mkv"};
    EXPECT_EQ(liveCaptureVideoArgs("cap", 64, 48, false), expected);
}

TEST(LiveCaptureArgsTest, MuxArgs) {
    std::vector<std::string> const expected{"ffmpeg",
                                            "-hide_banner",
                                            "-loglevel",
                                            "error",
                                            "-y",
                                            "-i",
                                            "out/demo/video.mkv",
                                            "-i",
                                            "out/demo/audio.wav",
                                            "-map",
                                            "0:v",
                                            "-map",
                                            "1:a",
                                            "-c:v",
                                            "copy",
                                            "-c:a",
                                            "aac",
                                            "-b:a",
                                            "192k",
                                            "out/demo/capture.mp4"};
    EXPECT_EQ(liveCaptureMuxArgs("out/demo"), expected);
}

// The JSON with whitespace outside strings removed, so the checks do not depend on layout.
std::string compact(std::string const& json) {
    std::string out;
    bool in_string = false;
    bool escaped = false;
    for (char const c : json) {
        if (in_string) {
            out += c;
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_string = false;
            }
        } else if (c == '"') {
            in_string = true;
            out += c;
        } else if (c != ' ' && c != '\n' && c != '\t' && c != '\r') {
            out += c;
        }
    }
    return out;
}

LiveCaptureSummary twoMarkSummary() {
    LiveCaptureSummary s;
    s.width = 64;
    s.height = 48;
    s.frames = 100;
    s.repeated = 3;
    s.dropped = 2;
    s.unread = 1;
    s.audio = true;
    s.t0_ns = k_t0;
    s.script_start_epoch_ns = k_t0 + 1'500'000;  // 1.5 ms after t0
    s.marks = {{"first", 0}, {"second", 2000}};
    return s;
}

TEST(LiveCaptureJsonTest, KeysComeInTheDocumentedOrderWithTheirValues) {
    std::string const j = compact(liveCaptureJson(twoMarkSummary()));
    std::vector<std::string> const parts{"{\"fps\":60",     ",\"width\":64",      ",\"height\":48",
                                         ",\"frames\":100", ",\"repeated\":3",    ",\"dropped\":2",
                                         ",\"unread\":1",   ",\"video_ms\":1666", ",\"audio\":true",
                                         ",\"marks\":["};
    std::size_t at = 0;
    for (std::string const& p : parts) {
        std::size_t const found = j.find(p, at);
        ASSERT_NE(found, std::string::npos) << p << " in " << j;
        EXPECT_EQ(found, at) << p << " in " << j;
        at = found + p.size();
    }
    EXPECT_EQ(j.back(), '}');
}

TEST(LiveCaptureJsonTest, MarksKeepOrderAndShiftByTheScriptStartRoundedDown) {
    std::string const j = compact(liveCaptureJson(twoMarkSummary()));
    std::string const first = "{\"text\":\"first\",\"script_ms\":0,\"video_ms\":1}";
    std::string const second = "{\"text\":\"second\",\"script_ms\":2000,\"video_ms\":2001}";
    EXPECT_NE(j.find("\"marks\":[" + first + "," + second + "]"), std::string::npos) << j;
}

TEST(LiveCaptureJsonTest, AScriptStartBeforeT0RoundsMarksDown) {
    LiveCaptureSummary s = twoMarkSummary();
    s.script_start_epoch_ns = k_t0 - 1'500'000;
    s.marks = {{"m", 10}};
    std::string const j = compact(liveCaptureJson(s));
    EXPECT_NE(j.find("{\"text\":\"m\",\"script_ms\":10,\"video_ms\":8}"), std::string::npos) << j;
}

TEST(LiveCaptureJsonTest, AudioFalseAndNoMarks) {
    LiveCaptureSummary s = twoMarkSummary();
    s.audio = false;
    s.marks.clear();
    std::string const j = compact(liveCaptureJson(s));
    EXPECT_NE(j.find(",\"audio\":false,\"marks\":[]}"), std::string::npos) << j;
}

TEST(LiveCaptureJsonTest, MarkTextIsEscaped) {
    LiveCaptureSummary s = twoMarkSummary();
    s.marks = {{std::string("a\"b\\c\x01"
                            "d"),
                0}};
    std::string const j = liveCaptureJson(s);
    EXPECT_NE(j.find(R"("a\"b\\c\u0001d")"), std::string::npos) << j;
}

class LiveCaptureDirErrorTest : public ::testing::Test {
   protected:
    void SetUp() override {
        m_root = fs::temp_directory_path() /
                 ("live_capture_dir_" +
                  std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        fs::remove_all(m_root);
        fs::create_directories(m_root);
    }
    void TearDown() override { fs::remove_all(m_root); }

    fs::path m_root;
};

TEST_F(LiveCaptureDirErrorTest, AMissingDirIsFine) {
    EXPECT_EQ(liveCaptureDirError((m_root / "missing" / "deeper").string()), std::nullopt);
}

TEST_F(LiveCaptureDirErrorTest, AnEmptyDirIsFine) {
    EXPECT_EQ(liveCaptureDirError(m_root.string()), std::nullopt);
}

TEST_F(LiveCaptureDirErrorTest, ANonEmptyDirIsRefused) {
    std::ofstream(m_root / "old.txt") << "x";
    std::string const dir = m_root.string();
    EXPECT_EQ(liveCaptureDirError(dir),
              std::optional<std::string>{"--ui-capture: '" + dir + "' is not an empty directory"});
}

TEST_F(LiveCaptureDirErrorTest, APlainFileIsRefused) {
    std::string const file = (m_root / "plain").string();
    std::ofstream(file) << "x";
    EXPECT_EQ(liveCaptureDirError(file),
              std::optional<std::string>{"--ui-capture: '" + file + "' is not an empty directory"});
}

}  // namespace
}  // namespace unbound::app
