/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/replay_capture.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "src/unbound/config/config_section.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "unbound/common/playback_speed.hpp"

namespace unbound::app {
namespace {

namespace fs = std::filesystem;

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_start = 1000 * k_ms;
constexpr std::int64_t k_end = 5000 * k_ms;

CaptureParse parse(std::vector<std::string> extra) {
    std::vector<std::string> args{"--capture", "d"};
    args.insert(args.end(), extra.begin(), extra.end());
    return parseCaptureOptions(args, k_start, k_end);
}

// The flag's value is accepted (options set, no error).
void expectAccepted(std::string const& flag, std::string const& value) {
    CaptureParse const p = parse({flag, value});
    EXPECT_TRUE(p.error.empty()) << flag << " " << value << ": " << p.error;
    EXPECT_TRUE(p.options.has_value()) << flag << " " << value;
}

// The flag's value is rejected with the documented message.
void expectInvalid(std::string const& flag, std::string const& value) {
    CaptureParse const p = parse({flag, value});
    EXPECT_FALSE(p.options.has_value()) << flag << " " << value;
    EXPECT_EQ(p.error, "invalid " + flag + " '" + value + "'");
}

TEST(ParseCaptureOptionsTest, OnlyTheDirectoryGivesEveryDefaultOverTheWholeReplay) {
    CaptureParse const p = parse({});
    ASSERT_TRUE(p.options.has_value()) << p.error;
    EXPECT_TRUE(p.error.empty());
    CaptureOptions const& o = *p.options;
    CaptureOptions const defaults{};
    EXPECT_EQ(o.dir, "d");
    EXPECT_EQ(o.fps, defaults.fps);
    EXPECT_EQ(o.width, defaults.width);
    EXPECT_EQ(o.height, defaults.height);
    EXPECT_EQ(o.from_ns, k_start);
    EXPECT_EQ(o.to_ns, k_end);
    EXPECT_EQ(o.speed_percent, defaults.speed_percent);
    EXPECT_EQ(o.hud_set, defaults.hud_set);
    EXPECT_EQ(o.third_person, defaults.third_person);
}

TEST(ParseCaptureOptionsTest, AnEmptyDirectoryIsInvalid) {
    CaptureParse const p = parseCaptureOptions({"--capture", ""}, k_start, k_end);
    EXPECT_FALSE(p.options.has_value());
    EXPECT_EQ(p.error, "invalid --capture ''");
}

TEST(ParseCaptureOptionsTest, FpsAcceptsDivisorsOfTheSampleRateInRange) {
    for (std::string const v : {"1", "60", "240"}) expectAccepted("--capture-fps", v);
    EXPECT_EQ(parse({"--capture-fps", "240"}).options->fps, 240);
    for (std::string const v : {"0", "241", "7", "-60", "+60", " 60", "60.0", "abc", ""}) {
        expectInvalid("--capture-fps", v);
    }
}

TEST(ParseCaptureOptionsTest, SizeAcceptsEvenDimensionsWithinTheBounds) {
    for (std::string const v : {"64x64", "7680x4320", "1920x1080"}) {
        expectAccepted("--capture-size", v);
    }
    CaptureParse const p = parse({"--capture-size", "7680x4320"});
    ASSERT_TRUE(p.options.has_value());
    EXPECT_EQ(p.options->width, 7680);
    EXPECT_EQ(p.options->height, 4320);
    for (std::string const v :
         {"63x64", "1921x1080", "7682x4320", "64x4322", "62x64", "1920", "1920x", "x1080"}) {
        expectInvalid("--capture-size", v);
    }
}

TEST(ParseCaptureOptionsTest, SpeedAcceptsStepMultiplesUpToTheMaximum) {
    for (int const v : {k_playback_speed_step_percent, k_playback_speed_max_percent, 25}) {
        expectAccepted("--capture-speed", std::to_string(v));
    }
    EXPECT_EQ(parse({"--capture-speed", "25"}).options->speed_percent, 25);
    for (int const v : {k_playback_speed_step_percent - 1,
                        k_playback_speed_max_percent + k_playback_speed_step_percent,
                        k_playback_speed_step_percent + 2, -100, 0}) {
        expectInvalid("--capture-speed", std::to_string(v));
    }
}

TEST(ParseCaptureOptionsTest, HudAcceptsAValidConfigName) {
    expectAccepted("--capture-hud", "video");
    EXPECT_EQ(parse({"--capture-hud", "clean_2"}).options->hud_set, "clean_2");
    expectInvalid("--capture-hud", "Bad");
    expectInvalid("--capture-hud", "");
}

TEST(ParseCaptureOptionsTest, ViewIsFirstOrThird) {
    ASSERT_TRUE(parse({"--capture-view", "first"}).options.has_value());
    EXPECT_FALSE(parse({"--capture-view", "first"}).options->third_person);
    ASSERT_TRUE(parse({"--capture-view", "third"}).options.has_value());
    EXPECT_TRUE(parse({"--capture-view", "third"}).options->third_person);
    expectInvalid("--capture-view", "side");
}

TEST(ParseCaptureOptionsTest, FromAndToMustBeDecimalIntegers) {
    expectInvalid("--capture-from", "1.5");
    expectInvalid("--capture-to", "abc");
    expectInvalid("--capture-to", "+3000");
}

TEST(ParseCaptureOptionsTest, AValidSubSpanIsConvertedToNanoseconds) {
    CaptureParse const p = parse({"--capture-from", "2000", "--capture-to", "3000"});
    ASSERT_TRUE(p.options.has_value()) << p.error;
    EXPECT_EQ(p.options->from_ns, 2000 * k_ms);
    EXPECT_EQ(p.options->to_ns, 3000 * k_ms);
}

TEST(ParseCaptureOptionsTest, TheWholeReplayGivenExplicitlyIsValid) {
    CaptureParse const p = parse({"--capture-from", "1000", "--capture-to", "5000"});
    ASSERT_TRUE(p.options.has_value()) << p.error;
    EXPECT_EQ(p.options->from_ns, k_start);
    EXPECT_EQ(p.options->to_ns, k_end);
}

TEST(ParseCaptureOptionsTest, AnEmptyOrOutsideSpanIsRejectedWithBothSpans) {
    auto const message = [](std::string const& from, std::string const& to) {
        return "capture span " + from + ".." + to +
               " ms is empty or outside the replay's 1000..5000 ms";
    };
    EXPECT_EQ(parse({"--capture-from", "2000", "--capture-to", "2000"}).error,
              message("2000", "2000"));
    EXPECT_EQ(parse({"--capture-from", "999"}).error, message("999", "5000"));
    EXPECT_EQ(parse({"--capture-to", "5001"}).error, message("1000", "5001"));
    EXPECT_EQ(parse({"--capture-from", "3000", "--capture-to", "2000"}).error,
              message("3000", "2000"));
    EXPECT_FALSE(parse({"--capture-from", "999"}).options.has_value());
}

TEST(ParseCaptureOptionsTest, AnUnknownCaptureFlagIsNamed) {
    CaptureParse const p = parse({"--capture-foo", "1"});
    EXPECT_FALSE(p.options.has_value());
    EXPECT_EQ(p.error, "unknown capture flag '--capture-foo'");
}

TEST(ParseCaptureOptionsTest, ATrailingFlagNeedsAValue) {
    CaptureParse const p = parseCaptureOptions({"--capture", "d", "--capture-fps"}, k_start, k_end);
    EXPECT_FALSE(p.options.has_value());
    EXPECT_EQ(p.error, "--capture-fps needs a value");
}

TEST(ParseCaptureOptionsTest, FlagsWithoutCaptureNeedTheDirectory) {
    CaptureParse const p = parseCaptureOptions({"--capture-fps", "30"}, k_start, k_end);
    EXPECT_FALSE(p.options.has_value());
    EXPECT_EQ(p.error, "capture flags need --capture DIR");
}

TEST(ParseCaptureOptionsTest, TheFirstBadFlagInArgvOrderIsReported) {
    EXPECT_EQ(parse({"--capture-speed", "7", "--capture-fps", "0"}).error,
              "invalid --capture-speed '7'");
    EXPECT_EQ(parse({"--capture-fps", "0", "--capture-speed", "7"}).error,
              "invalid --capture-fps '0'");
}

TEST(ParseCaptureOptionsTest, ALaterRepeatOfAFlagWins) {
    CaptureParse const p = parse({"--capture-fps", "30", "--capture-fps", "60", "--capture-view",
                                  "third", "--capture-view", "first"});
    ASSERT_TRUE(p.options.has_value()) << p.error;
    EXPECT_EQ(p.options->fps, 60);
    EXPECT_FALSE(p.options->third_person);
    CaptureParse const dir =
        parseCaptureOptions({"--capture", "a", "--capture", "b"}, k_start, k_end);
    ASSERT_TRUE(dir.options.has_value()) << dir.error;
    EXPECT_EQ(dir.options->dir, "b");
}

// The largest |ms| whose ns value fits int64.
constexpr std::int64_t k_max_ms = INT64_MAX / k_ms;

TEST(ParseCaptureOptionsTest, FromAndToAcceptMillisecondsUpToTheInt64NanosecondLimit) {
    // At the limit the value parses, so the failure is the span check, not the value.
    std::string const max = std::to_string(k_max_ms);
    std::string const min = std::to_string(-k_max_ms);
    EXPECT_EQ(parse({"--capture-from", max}).error,
              "capture span " + max + "..5000 ms is empty or outside the replay's 1000..5000 ms");
    EXPECT_EQ(parse({"--capture-to", max}).error,
              "capture span 1000.." + max + " ms is empty or outside the replay's 1000..5000 ms");
    EXPECT_EQ(parse({"--capture-from", min}).error,
              "capture span " + min + "..5000 ms is empty or outside the replay's 1000..5000 ms");
    EXPECT_EQ(parse({"--capture-to", min}).error,
              "capture span 1000.." + min + " ms is empty or outside the replay's 1000..5000 ms");
}

TEST(ParseCaptureOptionsTest, FromAndToRejectMillisecondsBeyondTheInt64NanosecondLimit) {
    for (std::string const flag : {"--capture-from", "--capture-to"}) {
        expectInvalid(flag, std::to_string(k_max_ms + 1));
        expectInvalid(flag, std::to_string(-k_max_ms - 1));
        expectInvalid(flag, "99999999999999999999");
    }
}

TEST(ParseCaptureOptionsTest, ALaterRepeatDoesNotExcuseAnEarlierBadValue) {
    CaptureParse const p = parse({"--capture-from", "x", "--capture-from", "2000"});
    EXPECT_FALSE(p.options.has_value());
    EXPECT_EQ(p.error, "invalid --capture-from 'x'");
    EXPECT_EQ(parse({"--capture-fps", "7", "--capture-fps", "30"}).error,
              "invalid --capture-fps '7'");
}

TEST(ParseCaptureOptionsTest, ABadRepeatAfterAGoodValueFails) {
    CaptureParse const p = parse({"--capture-to", "3000", "--capture-to", "y"});
    EXPECT_FALSE(p.options.has_value());
    EXPECT_EQ(p.error, "invalid --capture-to 'y'");
}

TEST(ParseCaptureOptionsTest, TwoGoodSpanValuesTakeTheLast) {
    CaptureParse const p = parse({"--capture-from", "1500", "--capture-from", "2000",
                                  "--capture-to", "4500", "--capture-to", "3000"});
    ASSERT_TRUE(p.options.has_value()) << p.error;
    EXPECT_EQ(p.options->from_ns, 2000 * k_ms);
    EXPECT_EQ(p.options->to_ns, 3000 * k_ms);
}

CaptureOptions options(int fps, int speed, std::int64_t from_ns, std::int64_t to_ns) {
    CaptureOptions o;
    o.dir = "d";
    o.fps = fps;
    o.speed_percent = speed;
    o.from_ns = from_ns;
    o.to_ns = to_ns;
    return o;
}

TEST(CaptureFrameArithmeticTest, VideoTimeIsExactAtSixtyFps) {
    EXPECT_EQ(captureVideoNs(0, 60), 0);
    EXPECT_EQ(captureVideoNs(3, 60), 50'000'000);
    for (int const fps : {1, 24, 30, 60, 240}) EXPECT_EQ(captureVideoNs(fps, fps), 1'000'000'000);
}

TEST(CaptureFrameArithmeticTest, RecordingTimeScalesTheVideoTimeBySpeed) {
    CaptureOptions const quarter = options(60, 25, k_start, k_end);
    EXPECT_EQ(captureRecordingNs(quarter, 0), k_start);
    EXPECT_EQ(captureRecordingNs(quarter, 60), k_start + 250 * k_ms);
    CaptureOptions const quadruple = options(60, 400, k_start, k_end);
    EXPECT_EQ(captureRecordingNs(quadruple, 60), k_start + 4000 * k_ms);
}

TEST(CaptureFrameArithmeticTest, FrameCountIsTheLastFrameAtOrBeforeTheEndPlusOne) {
    for (int const fps : {1, 30, 60, 240}) {
        for (int const speed : {5, 25, 100, 135, 400}) {
            for (std::int64_t const span :
                 {std::int64_t{1}, std::int64_t{16'666'666}, 1000 * k_ms, 3999 * k_ms}) {
                CaptureOptions const o = options(fps, speed, k_start, k_start + span);
                std::int64_t const n = captureFrameCount(o);
                ASSERT_GE(n, 1);
                EXPECT_LE(captureRecordingNs(o, n - 1), o.to_ns)
                    << fps << " fps " << speed << " % span " << span;
                EXPECT_GT(captureRecordingNs(o, n), o.to_ns)
                    << fps << " fps " << speed << " % span " << span;
            }
        }
    }
}

TEST(CaptureFrameArithmeticTest, SampleIndexIsExactForEveryDivisorFps) {
    for (int fps = 1; fps <= 240; ++fps) {
        if (k_capture_sample_rate % fps != 0) continue;
        std::int64_t const per_frame = k_capture_sample_rate / fps;
        for (std::int64_t f = 0; f <= 2 * fps; ++f) {
            EXPECT_EQ(captureSampleIndex(f, fps), f * per_frame) << fps << " fps frame " << f;
        }
        EXPECT_EQ(captureSampleIndex(fps, fps), k_capture_sample_rate);
    }
}

TEST(CaptureFrameArithmeticTest, FramePathIsZeroPaddedToSixDigits) {
    EXPECT_EQ(captureFramePath("out", 0), "out/frame_000000.png");
    EXPECT_EQ(captureFramePath("out", 42), "out/frame_000042.png");
    EXPECT_EQ(captureFramePath("out", 999999), "out/frame_999999.png");
    EXPECT_EQ(captureFramePath("out", 1000000), "out/frame_1000000.png");
}

TEST(CaptureFrameArithmeticTest, EpochBaseIsPositive) { EXPECT_GT(k_capture_epoch_base_ns, 0); }

fs::path freshDir(std::string const& name) {
    fs::path const dir = fs::path(::testing::TempDir()) / "replay_capture_test" / name;
    fs::remove_all(dir);
    return dir;
}

void writeText(fs::path const& path, std::string const& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

TEST(CaptureDirErrorTest, AMissingPathIsAcceptedAndNotCreated) {
    fs::path const dir = freshDir("missing");
    EXPECT_EQ(captureDirError(dir.string()), std::nullopt);
    EXPECT_FALSE(fs::exists(dir));
}

TEST(CaptureDirErrorTest, AnEmptyDirectoryIsAccepted) {
    fs::path const dir = freshDir("empty");
    fs::create_directories(dir);
    EXPECT_EQ(captureDirError(dir.string()), std::nullopt);
}

TEST(CaptureDirErrorTest, ADirectoryWithAFileIsRejected) {
    fs::path const dir = freshDir("one_file");
    fs::create_directories(dir);
    writeText(dir / "x.txt", "x");
    EXPECT_EQ(captureDirError(dir.string()),
              "--capture: '" + dir.string() + "' is not an empty directory");
}

TEST(CaptureDirErrorTest, APlainFileIsRejected) {
    fs::path const parent = freshDir("plain");
    fs::create_directories(parent);
    fs::path const file = parent / "file";
    writeText(file, "x");
    EXPECT_EQ(captureDirError(file.string()),
              "--capture: '" + file.string() + "' is not an empty directory");
}

TEST(CaptureDirErrorTest, AnUninspectablePathNamesTheSystemError) {
#ifdef _WIN32
    GTEST_SKIP() << "POSIX directory permissions";
#else
    if (::geteuid() == 0) GTEST_SKIP() << "root ignores directory permissions";
#endif
    fs::path const parent = freshDir("locked");
    fs::create_directories(parent);
    fs::path const dir = parent / "out";
    fs::permissions(parent, fs::perms::none);
    std::optional<std::string> const error = captureDirError(dir.string());
    fs::permissions(parent, fs::perms::owner_all);
    ASSERT_TRUE(error.has_value());
    std::string const prefix = "--capture: cannot inspect '" + dir.string() + "': ";
    EXPECT_EQ(error->substr(0, prefix.size()), prefix);
    EXPECT_GT(error->size(), prefix.size()) << "no system message";
    EXPECT_FALSE(fs::exists(dir));
}

constexpr char const* k_hud_element_1 = "type=score name=score anchor=top offset=0,12 size=520,40";

TEST(ApplyCaptureHudTest, ReplacesEveryHudFieldAndKeepsTheRest) {
    fs::path const dir = freshDir("hud_ok");
    fs::create_directories(dir);
    writeText(dir / "video.hud.cfg", std::string("spectator_element_1 = ") + k_hud_element_1 +
                                         "\nspectator_element_2 =\n");
    GameConfig config;
    config.player_name = "zed";
    config.spectator_element_3 = "type=score name=score anchor=top offset=0,99 size=10,10";
    EXPECT_EQ(applyCaptureHud(dir.string(), "video", &config), std::nullopt);

    EXPECT_EQ(config.spectator_element_1, k_hud_element_1);
    EXPECT_EQ(config.spectator_element_2, "");
    GameConfig expected;
    expected.spectator_element_1 = k_hud_element_1;
    expected.spectator_element_2 = "";
    EXPECT_EQ(serializeGameConfigDomain(ConfigSection::k_hud, config),
              serializeGameConfigDomain(ConfigSection::k_hud, expected))
        << "a hud field the file omits becomes the schema default";
    EXPECT_EQ(config.player_name, "zed");
}

TEST(ApplyCaptureHudTest, AMissingFileIsReportedAndChangesNothing) {
    fs::path const dir = freshDir("hud_missing");
    fs::create_directories(dir);
    GameConfig config;
    config.spectator_element_2 = "";
    std::string const before = serializeGameConfig(config);
    EXPECT_EQ(applyCaptureHud(dir.string(), "video", &config),
              "--capture-hud: cannot read " + (dir / "video.hud.cfg").string());
    EXPECT_EQ(serializeGameConfig(config), before);
}

TEST(ApplyCaptureHudTest, ADirectoryInPlaceOfTheFileIsReportedAndChangesNothing) {
    fs::path const dir = freshDir("hud_is_dir");
    fs::create_directories(dir / "video.hud.cfg");
    GameConfig config;
    config.spectator_element_2 = "";
    std::string const before = serializeGameConfig(config);
    EXPECT_EQ(applyCaptureHud(dir.string(), "video", &config),
              "--capture-hud: cannot read " + (dir / "video.hud.cfg").string());
    EXPECT_EQ(serializeGameConfig(config), before);
}

TEST(ApplyCaptureHudTest, AnotherDomainsKeyIsAParseErrorAndChangesNothing) {
    fs::path const dir = freshDir("hud_foreign");
    fs::create_directories(dir);
    writeText(dir / "video.hud.cfg", "spectator_element_2 =\nplayer_name = x\n");
    GameConfig config;
    config.player_name = "zed";
    std::string const before = serializeGameConfig(config);
    std::optional<std::string> const error = applyCaptureHud(dir.string(), "video", &config);
    ASSERT_TRUE(error.has_value());
    std::string const prefix = "--capture-hud: " + (dir / "video.hud.cfg").string() + ": ";
    EXPECT_EQ(error->substr(0, prefix.size()), prefix);
    EXPECT_GT(error->size(), prefix.size());
    EXPECT_EQ(serializeGameConfig(config), before);
}

// --capture-track and loadCaptureTrack.

TEST(ParseCaptureOptionsTest, CaptureTrackIsReadIntoTrackPathAndEmptyByDefault) {
    CaptureParse const none = parse({});
    ASSERT_TRUE(none.options.has_value()) << none.error;
    EXPECT_TRUE(none.options->track_path.empty());
    CaptureParse const p = parse({"--capture-track", "shots/a.track"});
    ASSERT_TRUE(p.options.has_value()) << p.error;
    EXPECT_EQ(p.options->track_path, "shots/a.track");
}

TEST(ParseCaptureOptionsTest, CaptureTrackRejectsAnEmptyValueAndNeedsOne) {
    expectInvalid("--capture-track", "");
    CaptureParse const p = parse({"--capture-track"});
    EXPECT_FALSE(p.options.has_value());
    EXPECT_EQ(p.error, "--capture-track needs a value");
}

TEST(ParseCaptureOptionsTest, ALaterCaptureTrackWins) {
    CaptureParse const p = parse({"--capture-track", "a", "--capture-track", "b"});
    ASSERT_TRUE(p.options.has_value()) << p.error;
    EXPECT_EQ(p.options->track_path, "b");
}

TEST(LoadCaptureTrackTest, AMissingFileCannotBeRead) {
    fs::path const dir = freshDir("track_missing");
    std::string const path = (dir / "nope.track").string();
    CaptureTrackLoad const l = loadCaptureTrack(path);
    EXPECT_EQ(l.track, nullptr);
    EXPECT_EQ(l.error, "--capture-track: cannot read " + path);
}

TEST(LoadCaptureTrackTest, ADirectoryCannotBeRead) {
    fs::path const dir = freshDir("track_dir");
    fs::create_directories(dir);
    CaptureTrackLoad const l = loadCaptureTrack(dir.string());
    EXPECT_EQ(l.track, nullptr);
    EXPECT_EQ(l.error, "--capture-track: cannot read " + dir.string());
}

TEST(LoadCaptureTrackTest, ALineErrorNamesPathLineAndTheParsersMessage) {
    fs::path const dir = freshDir("track_line_error");
    fs::create_directories(dir);
    fs::path const file = dir / "bad.track";
    std::string const text = "# shot\npose @0 eye 0,0,0 at 1,0,0\ncamera @100\n";
    writeText(file, text);
    shell::CameraTrackParse const parsed = shell::parseCameraTrack(text);
    ASSERT_GT(parsed.line, 0);
    CaptureTrackLoad const l = loadCaptureTrack(file.string());
    EXPECT_EQ(l.track, nullptr);
    EXPECT_EQ(l.error, "--capture-track: " + file.string() + ":" + std::to_string(parsed.line) +
                           ": " + parsed.error);
}

TEST(LoadCaptureTrackTest, AWholeFileErrorNamesPathAndTheParsersMessage) {
    fs::path const dir = freshDir("track_file_error");
    fs::create_directories(dir);
    fs::path const file = dir / "empty.track";
    writeText(file, "# nothing yet\n");
    shell::CameraTrackParse const parsed = shell::parseCameraTrack("# nothing yet\n");
    ASSERT_EQ(parsed.line, 0);
    CaptureTrackLoad const l = loadCaptureTrack(file.string());
    EXPECT_EQ(l.track, nullptr);
    EXPECT_EQ(l.error, "--capture-track: " + file.string() + ": " + parsed.error);
}

TEST(LoadCaptureTrackTest, AValidFileGivesTheParsedTrack) {
    fs::path const dir = freshDir("track_ok");
    fs::create_directories(dir);
    fs::path const file = dir / "ok.track";
    writeText(file, "pose @0 eye 0,0,0 at 1000,0,0 fov 60\npov @500\n");
    CaptureTrackLoad const l = loadCaptureTrack(file.string());
    EXPECT_TRUE(l.error.empty()) << l.error;
    ASSERT_NE(l.track, nullptr);
    ASSERT_EQ(l.track->keys.size(), 2U);
    EXPECT_EQ(l.track->keys[0].rig, shell::TrackRig::k_pose);
    EXPECT_EQ(l.track->keys[0].fov_deg, std::optional<double>{60.0});
    EXPECT_EQ(l.track->keys[1].rig, shell::TrackRig::k_pov);
}

TEST(LoadTrackFileTest, AnUnreadablePathIsPrefixedWithTheGivenFlag) {
    fs::path const dir = freshDir("load_track_missing");
    std::string const path = (dir / "nope.track").string();
    CaptureTrackLoad const l = loadTrackFile(path, "--camera-track");
    EXPECT_EQ(l.track, nullptr);
    EXPECT_EQ(l.error, "--camera-track: cannot read " + path);
}

TEST(LoadTrackFileTest, ADirectoryIsPrefixedWithTheGivenFlag) {
    fs::path const dir = freshDir("load_track_dir");
    fs::create_directories(dir);
    CaptureTrackLoad const l = loadTrackFile(dir.string(), "--x");
    EXPECT_EQ(l.track, nullptr);
    EXPECT_EQ(l.error, "--x: cannot read " + dir.string());
}

TEST(LoadTrackFileTest, ALineErrorIsPrefixedWithTheGivenFlag) {
    fs::path const dir = freshDir("load_track_line_error");
    fs::create_directories(dir);
    fs::path const file = dir / "bad.track";
    std::string const text = "pose @0 eye 0,0,0 at 1,0,0\nspeed @100 33\n";
    writeText(file, text);
    shell::CameraTrackParse const parsed = shell::parseCameraTrack(text);
    ASSERT_GT(parsed.line, 0);
    CaptureTrackLoad const l = loadTrackFile(file.string(), "--camera-track");
    EXPECT_EQ(l.track, nullptr);
    EXPECT_EQ(l.error, "--camera-track: " + file.string() + ":" + std::to_string(parsed.line) +
                           ": " + parsed.error);
}

TEST(LoadTrackFileTest, AWholeFileErrorIsPrefixedWithTheGivenFlag) {
    fs::path const dir = freshDir("load_track_file_error");
    fs::create_directories(dir);
    fs::path const file = dir / "speed_only.track";
    std::string const text = "speed @0 50\n";
    writeText(file, text);
    shell::CameraTrackParse const parsed = shell::parseCameraTrack(text);
    ASSERT_EQ(parsed.line, 0);
    CaptureTrackLoad const l = loadTrackFile(file.string(), "--camera-track");
    EXPECT_EQ(l.track, nullptr);
    EXPECT_EQ(l.error, "--camera-track: " + file.string() + ": " + parsed.error);
}

TEST(LoadTrackFileTest, AValidFileGivesTheSameTrackAsLoadCaptureTrack) {
    fs::path const dir = freshDir("load_track_ok");
    fs::create_directories(dir);
    fs::path const file = dir / "ok.track";
    writeText(file, "pose @0 eye 0,0,0 at 1000,0,0 fov 60\nspeed @200 25 ramp 100\npov @500\n");
    CaptureTrackLoad const l = loadTrackFile(file.string(), "--camera-track");
    CaptureTrackLoad const c = loadCaptureTrack(file.string());
    EXPECT_TRUE(l.error.empty()) << l.error;
    ASSERT_NE(l.track, nullptr);
    ASSERT_NE(c.track, nullptr);
    ASSERT_EQ(l.track->keys.size(), c.track->keys.size());
    for (std::size_t i = 0; i < l.track->keys.size(); ++i) {
        EXPECT_EQ(l.track->keys[i].rig, c.track->keys[i].rig) << i;
        EXPECT_EQ(l.track->keys[i].at_ns, c.track->keys[i].at_ns) << i;
    }
    ASSERT_EQ(l.track->speed_keys.size(), 1U);
    EXPECT_EQ(c.track->speed_keys.size(), 1U);
}

}  // namespace
}  // namespace unbound::app
