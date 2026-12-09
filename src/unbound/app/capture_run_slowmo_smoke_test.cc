/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped slow-motion example track: its keys, and a whole capture driven by its speed keys
// over a replay that spans both of its ramps.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "src/unbound/app/capture_run.hpp"
#include "src/unbound/app/replay_capture.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/render/screenshot.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/time_remap.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/state/world.hpp"

namespace unbound::app {
namespace {

namespace fs = std::filesystem;

constexpr char const* k_track_path = "tools/capture/examples/demo_b_slowmo.track.ubd";
constexpr std::int64_t k_s = 1'000'000'000;
constexpr std::uint64_t k_viewer_id = 1;

replay::Record rec(replay::RecordKind kind, std::int64_t time_ns, std::vector<std::byte> payload) {
    return replay::Record{kind, NanosecondI64{time_ns * ns}, std::move(payload)};
}

// World keys a second apart over [0 s, 2 s], agent 1 (the viewer) jetting along +x.
replay::DecodedReplay twoSecondFile() {
    constexpr SnapshotSections k_sections = SnapshotSections::k_full | SnapshotSections::k_loadouts;
    std::vector<std::byte> bytes = replay::encodeHeader(
        replay::Header{replay::Role::k_server, replay::Fidelity::k_low, "flat", 0});
    for (std::int64_t n = 0; n <= 2; ++n) {
        WorldState w;
        w.tick = tickFromNanos(n * k_s);
        PlayerState mover = makeAgent(static_cast<double>(n) * 1000.0, 5000.0, k_viewer_id);
        mover.live.body.jetting = true;
        w.agents = {mover, makeAgent(-3000.0, 5000.0, 2)};
        std::vector<std::byte> viewer(8);
        viewer[0] = static_cast<std::byte>(k_viewer_id);
        for (replay::Record const& r :
             {rec(replay::RecordKind::k_world_key, n * k_s, serializeWorldState(w, k_sections)),
              rec(replay::RecordKind::k_viewer, n * k_s, viewer)}) {
            std::vector<std::byte> const one = replay::encodeRecord(r);
            bytes.insert(bytes.end(), one.begin(), one.end());
        }
    }
    return replay::decodeReplay(bytes);
}

shell::CameraTrack loadExample() {
    CaptureTrackLoad const l = loadCaptureTrack(k_track_path);
    EXPECT_TRUE(l.error.empty()) << l.error;
    EXPECT_NE(l.track, nullptr);
    return l.track ? *l.track : shell::CameraTrack{};
}

TEST(SlowmoTrackSmokeTest, TheExampleHasCameraKeysAndASlowDownThenARecovery) {
    shell::CameraTrack const t = loadExample();
    EXPECT_FALSE(t.keys.empty());
    ASSERT_GE(t.speed_keys.size(), 2U);
    EXPECT_LT(t.speed_keys.front().percent, 100);
    EXPECT_EQ(t.speed_keys.back().percent, 100);
    for (std::size_t i = 0; i < t.speed_keys.size(); ++i) {
        EXPECT_GT(t.speed_keys[i].ramp_ns, 0) << i;
        if (i > 0) EXPECT_LT(t.speed_keys[i - 1].at_ns, t.speed_keys[i].at_ns) << i;
    }
}

TEST(SlowmoTrackSmokeTest, ACaptureWithTheExamplesSpeedKeysRunsToTheRemappedCount) {
    shell::CameraTrack const t = loadExample();
    ASSERT_EQ(t.speed_keys.size(), 2U);
    replay::DecodedReplay const file = twoSecondFile();
    replay::ReplayReader reader(file);
    // Both ramps lie inside the replay.
    ASSERT_LT(toNanos(reader.start()), t.speed_keys[0].at_ns);
    ASSERT_LT(t.speed_keys[1].at_ns + t.speed_keys[1].ramp_ns, toNanos(reader.end()));

    fs::path const dir = fs::path(::testing::TempDir()) / "capture_run_slowmo_smoke";
    fs::remove_all(dir);
    fs::create_directories(dir);
    CaptureParse const p = parseCaptureOptions(
        {"--capture", dir.string(), "--capture-size", "64x64", "--capture-fps", "30"},
        toNanos(reader.start()), toNanos(reader.end()));
    ASSERT_TRUE(p.options.has_value()) << p.error;
    CaptureOptions const options = *p.options;
    VoiceSampleBank const bank{};
    CaptureRun run(options, replay::ReplayReader(file), "cap.replay.ubd", bank, SoundKindVolumes{},
                   1.0F, t.speed_keys);

    replay::TimeRemap const remap(t.speed_keys, options.from_ns, options.speed_percent);
    std::int64_t expected = 0;
    while (remap.recordingNsAt(captureVideoNs(expected, options.fps)) <= options.to_ns) ++expected;
    EXPECT_EQ(run.frameCount(), std::max<std::int64_t>(expected, 1));
    EXPECT_GT(run.frameCount(), captureFrameCount(options)) << "slow motion lengthens the video";

    SnapshotBuffer<SessionView> views;
    SoundQueue sounds;
    SoundSceneQueue scenes;
    ListenerPose const listener;
    ScreenshotPixels const pixels{std::vector<std::uint8_t>(64 * 64 * 4, 128), 64, 64};
    std::int64_t frames = 0;
    std::int64_t last_position = 0;
    while (!run.done()) {
        ASSERT_LT(frames, run.frameCount()) << "the capture did not end after its last frame";
        if (run.beginFrame(&views, &sounds, &scenes, listener).warmup) {
            ASSERT_TRUE(run.endFrame(&pixels, &views, &sounds, &scenes, listener));
            continue;
        }
        std::int64_t const position = views.readShared()->replay_playback.position_ns;
        if (frames > 0) EXPECT_GE(position, last_position) << "frame " << frames;
        last_position = position;
        ASSERT_TRUE(run.endFrame(&pixels, &views, &sounds, &scenes, listener)) << run.error();
        ++frames;
    }
    EXPECT_EQ(frames, run.frameCount());
    EXPECT_TRUE(run.error().empty());
    EXPECT_TRUE(fs::exists(dir / "audio.wav"));
    std::int64_t pngs = 0;
    for (fs::directory_entry const& e : fs::directory_iterator(dir)) {
        if (e.path().extension() == ".png") ++pngs;
    }
    EXPECT_EQ(pngs, run.frameCount()) << "the warm-ups wrote no frame of their own";
}

}  // namespace
}  // namespace unbound::app
