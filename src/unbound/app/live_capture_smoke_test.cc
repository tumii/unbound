/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A whole live capture through ffmpeg: two seconds of synthetic frames fed in real time and one
// second of synthetic sound give capture.mp4 with a video and an audio stream, and capture.json.
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/app/live_capture.hpp"
#include "src/unbound/audio/sound_tap.hpp"
#include "src/unbound/render/capture_frame.hpp"

namespace unbound::app {
namespace {

namespace fs = std::filesystem;

constexpr int k_size = 64;
constexpr int k_frames = 120;
constexpr std::int64_t k_frame_ns = 1'000'000'000 / 60 + 1;  // 16'666'667: one slot per frame
constexpr int k_rate = 44'100;
constexpr int k_chunk = 1024;

bool onPath(char const* program) {
    std::string const cmd = std::string("command -v ") + program + " >/dev/null 2>&1";
    return std::system(cmd.c_str()) == 0;
}

std::string run(std::string const& cmd) {
    std::string out;
    FILE* pipe = popen(cmd.c_str(), "r");
    if (pipe == nullptr) {
        return out;
    }
    char buf[256];
    while (fgets(buf, sizeof buf, pipe) != nullptr) {
        out += buf;
    }
    pclose(pipe);
    return out;
}

CaptureFramePtr frame(int i) {
    auto f = std::make_unique<CaptureFrame>();
    f->tag = static_cast<std::uint64_t>(i);
    f->width = k_size;
    f->height = k_size;
    f->bgra = false;
    f->data.assign(static_cast<std::size_t>(k_size * k_size * 4), static_cast<std::uint8_t>(i * 2));
    return f;
}

TEST(LiveCaptureSmokeTest, AWholeCaptureGivesAVideoWithSoundAndItsJson) {
    if (!onPath("ffmpeg") || !onPath("ffprobe")) {
        GTEST_SKIP() << "ffmpeg or ffprobe is not on PATH";
    }
    fs::path const dir = fs::temp_directory_path() / "live_capture_smoke" / "out";
    fs::remove_all(dir.parent_path());

    std::int64_t const t0 = 7'000'000'000;
    {
        LiveCapture capture(dir.string());
        // Paced like a 60 fps game so the writer's queue never fills while ffmpeg starts.
        for (int i = 0; i < k_frames; ++i) {
            std::vector<CaptureFramePtr> frames;
            frames.push_back(frame(i));
            capture.addFrames(std::move(frames), {t0 + (i * k_frame_ns)});
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        capture.addMark({"start", 0});

        std::vector<SoundTapChunk> audio;
        for (int c = 0; c * k_chunk < k_rate; ++c) {
            SoundTapChunk chunk;
            chunk.render_ns =
                t0 + (static_cast<std::int64_t>(c) * k_chunk * 1'000'000'000 / k_rate);
            for (int n = 0; n < k_chunk; ++n) {
                float const v = 0.25F * std::sin(static_cast<float>((c * k_chunk) + n) * 0.06F);
                chunk.samples.push_back(v);
                chunk.samples.push_back(v);
            }
            audio.push_back(std::move(chunk));
        }
        ASSERT_TRUE(capture.finish(0, std::move(audio), t0));
    }

    fs::path const mp4 = dir / "capture.mp4";
    ASSERT_TRUE(fs::exists(mp4));
    std::string const streams =
        run("ffprobe -v error -show_entries stream=codec_type -of csv=p=0 '" + mp4.string() + "'");
    EXPECT_NE(streams.find("video"), std::string::npos) << streams;
    EXPECT_NE(streams.find("audio"), std::string::npos) << streams;

    std::ifstream in(dir / "capture.json");
    ASSERT_TRUE(in.good());
    std::string json((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string compact;
    for (char const c : json) {
        if (c != ' ' && c != '\n' && c != '\t' && c != '\r') {
            compact += c;
        }
    }
    EXPECT_NE(compact.find("\"frames\":120,"), std::string::npos) << json;
    EXPECT_NE(compact.find("\"audio\":true"), std::string::npos) << json;
    fs::remove_all(dir.parent_path());
}

}  // namespace
}  // namespace unbound::app
