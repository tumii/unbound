/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/capture_run.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/app/replay_capture.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/render/screenshot.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/time_remap.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/world.hpp"

// One offline capture end to end over a replay of about one second built record by record, with
// fake RGBA screenshots standing in for the renderer.
namespace unbound::app {
namespace {

namespace fs = std::filesystem;

constexpr std::int64_t k_s = 1'000'000'000;
constexpr std::int64_t k_t0 = 1 * k_s;
constexpr std::uint64_t k_viewer_id = 1;

replay::Record rec(replay::RecordKind kind, std::int64_t time_ns, std::vector<std::byte> payload) {
    return replay::Record{kind, NanosecondI64{time_ns * ns}, std::move(payload)};
}

WorldState world(std::int64_t second) {
    WorldState w;
    w.tick = tickFromNanos(second * k_s);
    PlayerState mover = makeAgent(static_cast<double>(second) * 1000.0, 5000.0, k_viewer_id);
    mover.live.body.jetting = true;
    w.agents = {mover, makeAgent(-3000.0, 5000.0, 2)};
    return w;
}

// Keys at k_t0 and k_t0 + 1 s, a chaingun shot between them.
replay::DecodedReplay oneSecondFile() {
    constexpr SnapshotSections k_sections = SnapshotSections::k_full | SnapshotSections::k_loadouts;
    std::vector<replay::Record> records;
    for (std::int64_t n = 0; n <= 1; ++n) {
        std::int64_t const t = k_t0 + (n * k_s);
        records.push_back(
            rec(replay::RecordKind::k_world_key, t, serializeWorldState(world(n), k_sections)));
        std::vector<std::byte> viewer(8);
        viewer[0] = static_cast<std::byte>(k_viewer_id);
        records.push_back(rec(replay::RecordKind::k_viewer, t, viewer));
        if (n == 0) {
            std::int64_t const at = t + (k_s / 3);
            NetGameEvent e;
            e.kind = NetEventKind::k_fire;
            e.tick = tickFromNanos(at - k_t0);
            e.owner = k_viewer_id;
            e.projectile_id = 7;
            e.weapon = weapon::WeaponType::k_chaingun_s;
            records.push_back(rec(replay::RecordKind::k_message, at, encodeGameEvents({e})));
        }
    }
    std::vector<std::byte> bytes = replay::encodeHeader(
        replay::Header{replay::Role::k_server, replay::Fidelity::k_low, "flat", 0});
    for (replay::Record const& r : records) {
        std::vector<std::byte> const one = replay::encodeRecord(r);
        bytes.insert(bytes.end(), one.begin(), one.end());
    }
    return replay::decodeReplay(bytes);
}

fs::path freshDir(std::string const& name) {
    fs::path const dir = fs::path(::testing::TempDir()) / "capture_run_test" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

ScreenshotPixels shot(int w, int h) {
    return ScreenshotPixels{std::vector<std::uint8_t>(static_cast<std::size_t>(w) * h * 4, 128), w,
                            h};
}

struct Fixture {
    replay::DecodedReplay file = oneSecondFile();
    fs::path dir;
    CaptureOptions options;
    VoiceSampleBank bank{};
    SnapshotBuffer<SessionView> views;
    SoundQueue sounds;
    SoundSceneQueue scenes;
    ListenerPose listener;

    explicit Fixture(std::string const& name) : dir(freshDir(name)) {
        replay::ReplayReader reader(file);
        CaptureParse const p = parseCaptureOptions(
            {"--capture", dir.string(), "--capture-size", "64x64", "--capture-fps", "30"},
            toNanos(reader.start()), toNanos(reader.end()));
        EXPECT_TRUE(p.options.has_value()) << p.error;
        options = p.options.value_or(CaptureOptions{});
    }

    [[nodiscard]] CaptureRun run() const {
        return CaptureRun(options, replay::ReplayReader(file), "cap.replay.ubd", bank,
                          SoundKindVolumes{}, 1.0F);
    }
};

std::size_t pngCount(fs::path const& dir) {
    std::size_t n = 0;
    for (fs::directory_entry const& e : fs::directory_iterator(dir)) {
        if (e.path().extension() == ".png") ++n;
    }
    return n;
}

TEST(CaptureRunTest, ACaptureWritesEveryFrameAndTheAudio) {
    Fixture fx("whole");
    CaptureRun run = fx.run();
    EXPECT_EQ(run.frameCount(), captureFrameCount(fx.options));
    ASSERT_GT(run.frameCount(), 1);
    EXPECT_FALSE(run.done());
    ScreenshotPixels const pixels = shot(64, 64);
    std::int64_t frames = 0;
    while (!run.done()) {
        ASSERT_LT(frames, run.frameCount()) << "the capture did not end after its last frame";
        CaptureFrame const frame = run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener);
        if (frame.warmup) {
            ASSERT_TRUE(run.endFrame(&pixels, &fx.views, &fx.sounds, &fx.scenes, fx.listener));
            continue;
        }
        EXPECT_EQ(frame.index, frames);
        EXPECT_EQ(frame.now_ns, captureVideoNs(frames, fx.options.fps));
        EXPECT_EQ(frame.epoch_now_ns, k_capture_epoch_base_ns + frame.now_ns);
        EXPECT_GE(frame.sub_tick, 0.0);
        EXPECT_LE(frame.sub_tick, 1.0);
        ASSERT_TRUE(run.endFrame(&pixels, &fx.views, &fx.sounds, &fx.scenes, fx.listener))
            << run.error();
        ++frames;
    }
    EXPECT_EQ(frames, run.frameCount());
    EXPECT_TRUE(run.error().empty());
    EXPECT_EQ(pngCount(fx.dir), static_cast<std::size_t>(run.frameCount()));
    for (std::int64_t f = 0; f < run.frameCount(); ++f) {
        EXPECT_TRUE(fs::exists(captureFramePath(fx.dir.string(), f))) << f;
    }
    fs::path const wav = fx.dir / "audio.wav";
    ASSERT_TRUE(fs::exists(wav));
    EXPECT_EQ(fs::file_size(wav), 44u + (4u * static_cast<std::uintmax_t>(captureSampleIndex(
                                                  run.frameCount(), fx.options.fps))));
    EXPECT_EQ(run.summary(), "capture: " + std::to_string(run.frameCount()) +
                                 " frames at 30 fps (" +
                                 std::to_string(captureVideoNs(run.frameCount(), 30) / 1'000'000) +
                                 " ms of video) and audio.wav in " + fx.dir.string());
}

// Runs `run`'s k_capture_warmup_frames leading warm-up frames, which write nothing.
void skipWarmups(CaptureRun& run, Fixture& fx) {
    for (int i = 0; i < k_capture_warmup_frames; ++i) {
        (void)run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener);
        ASSERT_TRUE(run.endFrame(nullptr, &fx.views, &fx.sounds, &fx.scenes, fx.listener));
    }
}

TEST(CaptureRunTest, AShotOfTheWrongSizeFailsTheCapture) {
    Fixture fx("wrong_size");
    CaptureRun run = fx.run();
    skipWarmups(run, fx);
    ScreenshotPixels const small = shot(32, 32);
    (void)run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener);
    EXPECT_FALSE(run.endFrame(&small, &fx.views, &fx.sounds, &fx.scenes, fx.listener));
    EXPECT_EQ(run.error(), "capture: frame 0 is 32x32, not 64x64");
    EXPECT_TRUE(run.done());
    EXPECT_EQ(pngCount(fx.dir), 0u);
    EXPECT_FALSE(fs::exists(fx.dir / "audio.wav"));
}

TEST(CaptureRunTest, AMissingShotFailsTheCapture) {
    Fixture fx("null_shot");
    CaptureRun run = fx.run();
    skipWarmups(run, fx);
    ScreenshotPixels const pixels = shot(64, 64);
    (void)run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener);
    ASSERT_TRUE(run.endFrame(&pixels, &fx.views, &fx.sounds, &fx.scenes, fx.listener));
    (void)run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener);
    EXPECT_FALSE(run.endFrame(nullptr, &fx.views, &fx.sounds, &fx.scenes, fx.listener));
    EXPECT_EQ(run.error(), "capture: frame 1 has no screenshot");
    EXPECT_TRUE(run.done());
    EXPECT_EQ(pngCount(fx.dir), 1u);
}

TEST(CaptureRunTest, AFrameThatCannotBeWrittenFailsTheCapture) {
    // saveScreenshotTo recreates a missing directory, so a plain file takes the directory's place.
    Fixture fx("dir_is_a_file");
    CaptureRun run = fx.run();
    fs::remove_all(fx.dir);
    std::ofstream(fx.dir) << "x";
    skipWarmups(run, fx);
    ScreenshotPixels const pixels = shot(64, 64);
    (void)run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener);
    EXPECT_FALSE(run.endFrame(&pixels, &fx.views, &fx.sounds, &fx.scenes, fx.listener));
    EXPECT_EQ(run.error(), "capture: cannot write " + captureFramePath(fx.dir.string(), 0));
    EXPECT_TRUE(run.done());
}

TEST(CaptureRunWarmupTest, TheLeadingWarmupsWriteNothingAndFrameZeroFollows) {
    Fixture fx("warmups");
    CaptureRun run = fx.run();
    ScreenshotPixels const pixels = shot(64, 64);
    for (int i = 0; i < k_capture_warmup_frames; ++i) {
        CaptureFrame const frame = run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener);
        EXPECT_TRUE(frame.warmup) << i;
        EXPECT_EQ(frame.index, 0) << i;
        EXPECT_EQ(frame.now_ns, captureVideoNs(0, fx.options.fps)) << i;
        EXPECT_EQ(frame.epoch_now_ns, k_capture_epoch_base_ns + frame.now_ns) << i;
        EXPECT_GE(frame.sub_tick, 0.0);
        EXPECT_LE(frame.sub_tick, 1.0);
        ASSERT_TRUE(run.endFrame(&pixels, &fx.views, &fx.sounds, &fx.scenes, fx.listener)) << i;
        EXPECT_FALSE(run.done()) << i;
        EXPECT_TRUE(fs::is_empty(fx.dir)) << "warm-up " << i << " wrote a file";
    }
    CaptureFrame const first = run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener);
    EXPECT_FALSE(first.warmup);
    EXPECT_EQ(first.index, 0);
    ASSERT_TRUE(run.endFrame(&pixels, &fx.views, &fx.sounds, &fx.scenes, fx.listener))
        << run.error();
    EXPECT_TRUE(fs::exists(captureFramePath(fx.dir.string(), 0)));
    EXPECT_EQ(pngCount(fx.dir), 1u);
}

TEST(CaptureRunWarmupTest, ANullShotOnAWarmupIsAccepted) {
    Fixture fx("warmup_null");
    CaptureRun run = fx.run();
    for (int i = 0; i < k_capture_warmup_frames; ++i) {
        ASSERT_TRUE(run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener).warmup);
        EXPECT_TRUE(run.endFrame(nullptr, &fx.views, &fx.sounds, &fx.scenes, fx.listener)) << i;
        EXPECT_TRUE(run.error().empty()) << run.error();
        EXPECT_FALSE(run.done());
    }
}

TEST(CaptureRunWarmupTest, ANullShotOnFrameZeroStillFails) {
    Fixture fx("frame0_null");
    CaptureRun run = fx.run();
    skipWarmups(run, fx);
    ASSERT_FALSE(run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener).warmup);
    EXPECT_FALSE(run.endFrame(nullptr, &fx.views, &fx.sounds, &fx.scenes, fx.listener));
    EXPECT_EQ(run.error(), "capture: frame 0 has no screenshot");
    EXPECT_TRUE(run.done());
    EXPECT_EQ(pngCount(fx.dir), 0u);
}

TEST(CaptureRunWarmupTest, WarmupsAddNoFrameAndNoAudio) {
    Fixture fx("warmup_counts");
    CaptureRun run = fx.run();
    ScreenshotPixels const pixels = shot(64, 64);
    std::int64_t written = 0;
    int warmups = 0;
    while (!run.done()) {
        ASSERT_LT(written, run.frameCount() + 1);
        bool const warmup = run.beginFrame(&fx.views, &fx.sounds, &fx.scenes, fx.listener).warmup;
        ASSERT_TRUE(run.endFrame(&pixels, &fx.views, &fx.sounds, &fx.scenes, fx.listener))
            << run.error();
        if (warmup) {
            EXPECT_EQ(written, 0) << "a warm-up after frame 0";
            ++warmups;
        } else {
            ++written;
        }
    }
    EXPECT_EQ(warmups, k_capture_warmup_frames);
    EXPECT_EQ(written, run.frameCount());
    EXPECT_EQ(pngCount(fx.dir), static_cast<std::size_t>(run.frameCount()));
    EXPECT_EQ(fs::file_size(fx.dir / "audio.wav"),
              44u + (4u * static_cast<std::uintmax_t>(
                              captureSampleIndex(run.frameCount(), fx.options.fps))));
}

// Options over oneSecondFile at 30 fps and `speed` percent.
CaptureOptions optionsAt(replay::DecodedReplay const& file, std::string const& dir, int speed) {
    replay::ReplayReader reader(file);
    CaptureParse const p =
        parseCaptureOptions({"--capture", dir, "--capture-size", "64x64", "--capture-fps", "30",
                             "--capture-speed", std::to_string(speed)},
                            toNanos(reader.start()), toNanos(reader.end()));
    EXPECT_TRUE(p.options.has_value()) << p.error;
    return p.options.value_or(CaptureOptions{});
}

CaptureRun runWith(Fixture const& fx, CaptureOptions const& options,
                   std::vector<replay::SpeedKey> keys) {
    return CaptureRun(options, replay::ReplayReader(fx.file), "cap.replay.ubd", fx.bank,
                      SoundKindVolumes{}, 1.0F, std::move(keys));
}

TEST(CaptureRunSpeedTest, WithoutSpeedKeysFramesMatchTheConstantSpeedArithmetic) {
    Fixture fx("no_keys");
    for (int const speed : {25, 100, 400}) {
        CaptureOptions const options = optionsAt(fx.file, fx.dir.string(), speed);
        CaptureRun const run = runWith(fx, options, {});
        EXPECT_EQ(run.frameCount(), captureFrameCount(options)) << speed << " %";
        for (std::int64_t f = 0; f < run.frameCount(); ++f) {
            ASSERT_EQ(run.recordingNs(f), captureRecordingNs(options, f)) << speed << " % " << f;
        }
    }
}

// A slow-down to 25 % over 200 ms, a third of the way in.
std::vector<replay::SpeedKey> slowKeys(CaptureOptions const& o) {
    return {replay::SpeedKey{o.from_ns + ((o.to_ns - o.from_ns) / 3), 25, 200'000'000}};
}

// A speed-up to 400 % over 200 ms, a third of the way in.
std::vector<replay::SpeedKey> fastKeys(CaptureOptions const& o) {
    return {replay::SpeedKey{o.from_ns + ((o.to_ns - o.from_ns) / 3), 400, 200'000'000}};
}

void expectFollowsTheRemap(CaptureRun const& run, CaptureOptions const& o,
                           std::vector<replay::SpeedKey> const& keys) {
    replay::TimeRemap const remap(keys, o.from_ns, o.speed_percent);
    ASSERT_GE(run.frameCount(), 1);
    for (std::int64_t f = 0; f <= run.frameCount(); ++f) {
        ASSERT_EQ(run.recordingNs(f), remap.recordingNsAt(captureVideoNs(f, o.fps))) << f;
    }
    EXPECT_LE(run.recordingNs(run.frameCount() - 1), o.to_ns);
    EXPECT_GT(run.recordingNs(run.frameCount()), o.to_ns);
}

TEST(CaptureRunSpeedTest, WithSpeedKeysFramesFollowTheRemapAndCountUpToTheEnd) {
    Fixture fx("keys");
    CaptureOptions const options = optionsAt(fx.file, fx.dir.string(), 100);
    for (std::vector<replay::SpeedKey> const& keys : {slowKeys(options), fastKeys(options)}) {
        expectFollowsTheRemap(runWith(fx, options, keys), options, keys);
    }
}

TEST(CaptureRunSpeedTest, ASlowDownLengthensTheVideoAndASpeedUpShortensIt) {
    Fixture fx("lengths");
    CaptureOptions const options = optionsAt(fx.file, fx.dir.string(), 100);
    std::int64_t const constant = runWith(fx, options, {}).frameCount();
    EXPECT_GT(runWith(fx, options, slowKeys(options)).frameCount(), constant);
    EXPECT_LT(runWith(fx, options, fastKeys(options)).frameCount(), constant);
}

}  // namespace
}  // namespace unbound::app
