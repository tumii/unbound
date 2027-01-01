/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/cli_args.hpp"

#include <fcntl.h>
#include <gtest/gtest.h>

#ifdef _WIN32
#include <io.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#endif

#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace {

// parseNetConfig takes the C main() signature, so a test has to hand it
// writable argv storage; argv[0] is the program name and is never parsed.
unbound::app::NetConfig parse(std::vector<std::string> args, std::uint16_t default_port = 7777) {
    std::vector<std::string> owned{"unbound-client"};
    owned.insert(owned.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& arg : owned) argv.push_back(arg.data());
    return unbound::app::parseNetConfig(static_cast<int>(argv.size()), argv.data(), default_port);
}

TEST(CliArgsTest, NoArgumentsIsLocalPlayAtTheDefaultPort) {
    unbound::app::NetConfig const config = parse({}, 4242);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_local);
    EXPECT_EQ(config.port, 4242);
    EXPECT_FALSE(config.configure_first);
    EXPECT_TRUE(config.config_dir.empty());
    EXPECT_FALSE(config.config_name.has_value());
    EXPECT_FALSE(config.tutorial);
}

TEST(CliArgsTest, ModeFlagsSelectTheirRole) {
    EXPECT_EQ(parse({"--host"}).mode, unbound::app::NetMode::k_host);
    EXPECT_EQ(parse({"--serve"}).mode, unbound::app::NetMode::k_serve);
    EXPECT_EQ(parse({"--connect", "10.0.0.4"}).mode, unbound::app::NetMode::k_client);
    EXPECT_TRUE(parse({"--configure"}).configure_first);
}

TEST(CliArgsTest, ConnectTakesTheAddressAndPortSeparately) {
    unbound::app::NetConfig const config = parse({"--connect", "10.0.0.4", "--port", "7000"});
    EXPECT_EQ(config.host_address, "10.0.0.4");
    EXPECT_EQ(config.port, 7000);
}

TEST(CliArgsTest, ReplayTakesTheFileAndIsAnExplicitMode) {
    unbound::app::NetConfig const config = parse({"--replay", "runs/a.replay.ubd"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_replay);
    EXPECT_EQ(config.replay_path, "runs/a.replay.ubd");
    EXPECT_TRUE(config.explicit_mode);
    EXPECT_TRUE(parse({}).replay_path.empty());
}

TEST(CliArgsTest, ATrailingReplaySetsTheModeWithNoPath) {
    unbound::app::NetConfig const config = parse({"--replay"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_replay);
    EXPECT_TRUE(config.replay_path.empty());
    EXPECT_TRUE(config.explicit_mode);
}

// --model-shot ends the scan: every later entry, flag-like or not, is copied verbatim.
TEST(CliArgsTest, ModelShotCopiesEveryLaterEntryVerbatim) {
    unbound::app::NetConfig const config = parse(
        {"--config-dir", "/c", "--model-shot", "--suit", "heavy", "--host", "--out", "x.png"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_model_shot);
    EXPECT_TRUE(config.explicit_mode);
    EXPECT_EQ(config.config_dir, "/c");
    EXPECT_EQ(config.model_shot_args,
              (std::vector<std::string>{"--suit", "heavy", "--host", "--out", "x.png"}));
    EXPECT_TRUE(parse({}).model_shot_args.empty());
}

TEST(CliArgsTest, ATrailingModelShotSetsTheModeWithNoArgs) {
    unbound::app::NetConfig const config = parse({"--model-shot"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_model_shot);
    EXPECT_TRUE(config.model_shot_args.empty());
}

// --model-view ends the scan exactly as --model-shot does.
TEST(CliArgsTest, ModelViewCopiesEveryLaterEntryVerbatim) {
    unbound::app::NetConfig const config =
        parse({"--config-dir", "/c", "--model-view", "--panel-port", "9", "--host", "--model-shot",
               "--ready-file", "r"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_model_view);
    EXPECT_TRUE(config.explicit_mode);
    EXPECT_EQ(config.config_dir, "/c");
    EXPECT_EQ(config.model_view_args,
              (std::vector<std::string>{"--panel-port", "9", "--host", "--model-shot",
                                        "--ready-file", "r"}));
    EXPECT_TRUE(config.model_shot_args.empty());
    EXPECT_TRUE(parse({}).model_view_args.empty());
    EXPECT_TRUE(parse({"--model-shot", "--model-view"}).model_view_args.empty());
}

TEST(CliArgsTest, ATrailingModelViewSetsTheModeWithNoArgs) {
    unbound::app::NetConfig const config = parse({"--model-view"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_model_view);
    EXPECT_TRUE(config.explicit_mode);
    EXPECT_TRUE(config.model_view_args.empty());
}

// Both binaries read these off the same parse, so they must survive it intact.
TEST(CliArgsTest, ConfigSelectionFlagsAreCarriedThrough) {
    unbound::app::NetConfig const config =
        parse({"--config-dir", "/srv/unbound/configs", "--config", "duel"});
    EXPECT_EQ(config.config_dir, "/srv/unbound/configs");
    ASSERT_TRUE(config.config_name.has_value());
    EXPECT_EQ(*config.config_name, "duel");
}

// A flag whose value is missing must not read past argv's end.
TEST(CliArgsTest, TrailingValuelessFlagsLeaveTheDefaults) {
    unbound::app::NetConfig const config = parse({"--connect"}, 7777);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_client);
    EXPECT_EQ(config.host_address, "127.0.0.1");
    EXPECT_EQ(parse({"--port"}, 7777).port, 7777);
    EXPECT_TRUE(parse({"--config-dir"}).config_dir.empty());
    EXPECT_FALSE(parse({"--config"}).config_name.has_value());
}

TEST(CliArgsTest, UnknownArgumentsAreIgnoredRatherThanFatal) {
    unbound::app::NetConfig const config = parse({"--wat", "--host"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_host);
}

// The last mode flag wins -- the launcher never emits two, but a hand-typed
// command line should not land somewhere surprising.
TEST(CliArgsTest, TheLastModeFlagWins) {
    EXPECT_EQ(parse({"--host", "--serve"}).mode, unbound::app::NetMode::k_serve);
}

// -- --tutorial: parsed unconditionally, even alongside an incompatible
// mode flag -- main.cpp, not the parser, is what restricts it to local play. --------------

TEST(CliArgsTest, TutorialFlagAloneIsParsedTrue) {
    unbound::app::NetConfig const config = parse({"--tutorial"});
    EXPECT_TRUE(config.tutorial);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_local);
}

TEST(CliArgsTest, TutorialFlagStillParsesTrueAlongsideHost) {
    unbound::app::NetConfig const config = parse({"--tutorial", "--host"});
    EXPECT_TRUE(config.tutorial);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_host);
}

// Unrelated flags are untouched by --tutorial's presence.
TEST(CliArgsTest, TutorialFlagDoesNotDisturbUnrelatedFlags) {
    unbound::app::NetConfig const config =
        parse({"--tutorial", "--connect", "10.0.0.4", "--port", "7000"});
    EXPECT_TRUE(config.tutorial);
    EXPECT_EQ(config.host_address, "10.0.0.4");
    EXPECT_EQ(config.port, 7000);
}

// -- explicit_mode, --play, applyPortableDefaults. -------------------

// --map-editor is --configure on the editor page: the three documented fields move, the mode does
// not.
TEST(CliArgsTest, MapEditorFlagOpensThePanelOnTheEditorPage) {
    unbound::app::NetConfig const config = parse({"--map-editor"});
    EXPECT_TRUE(config.map_editor);
    EXPECT_TRUE(config.configure_first);
    EXPECT_TRUE(config.explicit_mode);
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_local);
}

TEST(CliArgsTest, MapEditorIsFalseWithoutItsFlag) {
    EXPECT_FALSE(parse({}).map_editor);
    EXPECT_FALSE(parse({"--configure"}).map_editor);
    EXPECT_FALSE(parse({"--host"}).map_editor);
}

// The panel a bare launch falls back to is the plain one, and an asked-for editor page survives
// both guards.
TEST(CliArgsTest, LaunchGuardsKeepMapEditorAsParsed) {
    for (std::vector<std::string> const& args :
         std::vector<std::vector<std::string>>{{}, {"--configure"}, {"--map-editor"}}) {
        unbound::app::NetConfig const parsed = parse(args);
        for (bool const flag : {false, true}) {
            EXPECT_EQ(unbound::app::applyPortableDefaults(parsed, flag).map_editor,
                      parsed.map_editor);
            EXPECT_EQ(unbound::app::applyFirstStartGuard(parsed, flag).map_editor,
                      parsed.map_editor);
        }
    }
}

// Each "what to do" flag of parseNetConfig's Doxygen list sets explicit_mode on its own (--replay
// and --model-shot have their own tests above).
TEST(CliArgsTest, EachModeFlagAloneSetsExplicitMode) {
    EXPECT_TRUE(parse({"--host"}).explicit_mode);
    EXPECT_TRUE(parse({"--connect", "10.0.0.4"}).explicit_mode);
    EXPECT_TRUE(parse({"--serve"}).explicit_mode);
    EXPECT_TRUE(parse({"--configure"}).explicit_mode);
    EXPECT_TRUE(parse({"--map-editor"}).explicit_mode);
    EXPECT_TRUE(parse({"--tutorial"}).explicit_mode);
    EXPECT_TRUE(parse({"--play"}).explicit_mode);
}

// A bare launch, and option-only launches (--port, --config-dir, --config alone), leave
// explicit_mode false -- those flags carry a value but do not say what to do.
TEST(CliArgsTest, BareLaunchAndOptionOnlyFlagsLeaveExplicitModeFalse) {
    EXPECT_FALSE(parse({}).explicit_mode);
    EXPECT_FALSE(parse({"--port", "7788"}).explicit_mode);
    EXPECT_FALSE(parse({"--config-dir", "/srv/unbound/configs"}).explicit_mode);
    EXPECT_FALSE(parse({"--config", "duel"}).explicit_mode);
}

// explicit_mode is set by the mode flag simply appearing, independent of whether it also
// consumed a following value -- a trailing --connect with nothing after it still leaves the
// mode at k_client (TrailingValuelessFlagsLeaveTheDefaults) and must still mark the launch
// explicit.
TEST(CliArgsTest, TrailingValuelessModeFlagStillSetsExplicitMode) {
    EXPECT_TRUE(parse({"--connect"}).explicit_mode);
}

// explicit_mode still ends up true when a mode flag is combined with an option-only flag.
TEST(CliArgsTest, ModeFlagCombinedWithOptionOnlyFlagIsStillExplicit) {
    EXPECT_TRUE(parse({"--port", "7788", "--host"}).explicit_mode);
    EXPECT_TRUE(parse({"--config", "duel", "--play"}).explicit_mode);
}

// --play selects nothing beyond the k_local default: mode stays k_local and configure_first
// stays false, only explicit_mode moves.
TEST(CliArgsTest, PlayFlagLeavesModeLocalAndConfigureFirstFalse) {
    unbound::app::NetConfig const config = parse({"--play"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_local);
    EXPECT_FALSE(config.configure_first);
    EXPECT_TRUE(config.explicit_mode);
}

// applyPortableDefaults: four classes (marker x explicit). Only marker present and NOT
// explicit changes anything, and then only configure_first.
TEST(CliArgsTest, ApplyPortableDefaultsSetsConfigureFirstOnlyWhenMarkerAndNotExplicit) {
    unbound::app::NetConfig bare = parse({});
    ASSERT_FALSE(bare.explicit_mode);
    ASSERT_FALSE(bare.configure_first);

    unbound::app::NetConfig const no_marker = unbound::app::applyPortableDefaults(bare, false);
    EXPECT_FALSE(no_marker.configure_first);
    EXPECT_EQ(no_marker.mode, unbound::app::NetMode::k_local);

    unbound::app::NetConfig const with_marker = unbound::app::applyPortableDefaults(bare, true);
    EXPECT_TRUE(with_marker.configure_first);
    EXPECT_EQ(with_marker.mode, unbound::app::NetMode::k_local);
    // Nothing besides configure_first moves.
    EXPECT_EQ(with_marker.host_address, bare.host_address);
    EXPECT_EQ(with_marker.port, bare.port);
    EXPECT_EQ(with_marker.tutorial, bare.tutorial);
    EXPECT_EQ(with_marker.config_dir, bare.config_dir);
    EXPECT_EQ(with_marker.config_name, bare.config_name);
    EXPECT_EQ(with_marker.explicit_mode, bare.explicit_mode);
}

// Any explicit launch (marker or not) is returned unchanged -- the marker only affects a bare
// launch.
TEST(CliArgsTest, ApplyPortableDefaultsLeavesExplicitLaunchesUnchanged) {
    unbound::app::NetConfig const explicit_play = parse({"--play"});
    ASSERT_TRUE(explicit_play.explicit_mode);

    unbound::app::NetConfig const without_marker =
        unbound::app::applyPortableDefaults(explicit_play, false);
    EXPECT_EQ(without_marker.configure_first, explicit_play.configure_first);
    EXPECT_EQ(without_marker.mode, explicit_play.mode);

    unbound::app::NetConfig const with_marker =
        unbound::app::applyPortableDefaults(explicit_play, true);
    EXPECT_EQ(with_marker.configure_first, explicit_play.configure_first);
    EXPECT_EQ(with_marker.mode, explicit_play.mode);
}

// No marker and not explicit: unchanged (the fourth class, both false).
TEST(CliArgsTest, ApplyPortableDefaultsIsANoOpWithNoMarkerAndNoExplicitFlag) {
    unbound::app::NetConfig const bare = parse({});
    unbound::app::NetConfig const result = unbound::app::applyPortableDefaults(bare, false);
    EXPECT_EQ(result.configure_first, bare.configure_first);
    EXPECT_EQ(result.mode, bare.mode);
    EXPECT_EQ(result.explicit_mode, bare.explicit_mode);
}

// -- applyFirstStartGuard. ---------------------------------------------------------------------

void expectSameNetConfig(unbound::app::NetConfig const& a, unbound::app::NetConfig const& b) {
    EXPECT_EQ(a.mode, b.mode);
    EXPECT_EQ(a.host_address, b.host_address);
    EXPECT_EQ(a.port, b.port);
    EXPECT_EQ(a.configure_first, b.configure_first);
    EXPECT_EQ(a.map_editor, b.map_editor);
    EXPECT_EQ(a.tutorial, b.tutorial);
    EXPECT_EQ(a.config_dir, b.config_dir);
    EXPECT_EQ(a.config_name, b.config_name);
    EXPECT_EQ(a.replay_path, b.replay_path);
    EXPECT_EQ(a.explicit_mode, b.explicit_mode);
}

TEST(CliArgsTest, FirstStartGuardOnABareLaunchSetsOnlyConfigureFirst) {
    unbound::app::NetConfig const bare = parse({"--config-dir", "/tmp/ub"});
    ASSERT_FALSE(bare.explicit_mode);
    unbound::app::NetConfig const guarded = unbound::app::applyFirstStartGuard(bare, true);
    EXPECT_TRUE(guarded.configure_first);
    unbound::app::NetConfig expected = bare;
    expected.configure_first = true;
    expectSameNetConfig(guarded, expected);
}

TEST(CliArgsTest, FirstStartGuardWithoutSetupNeededIsANoOp) {
    unbound::app::NetConfig const bare = parse({});
    expectSameNetConfig(unbound::app::applyFirstStartGuard(bare, false), bare);
    unbound::app::NetConfig const host = parse({"--host"});
    expectSameNetConfig(unbound::app::applyFirstStartGuard(host, false), host);
}

TEST(CliArgsTest, FirstStartGuardLeavesEveryExplicitLaunchUnchanged) {
    for (std::vector<std::string> const& args :
         std::vector<std::vector<std::string>>{{"--host"},
                                               {"--connect", "10.0.0.4"},
                                               {"--serve"},
                                               {"--play"},
                                               {"--tutorial"},
                                               {"--replay", "x.replay"},
                                               {"--configure"},
                                               {"--map-editor"}}) {
        unbound::app::NetConfig const parsed = parse(args);
        ASSERT_TRUE(parsed.explicit_mode) << args.front();
        expectSameNetConfig(unbound::app::applyFirstStartGuard(parsed, true), parsed);
    }
}

TEST(CliArgsTest, FirstStartGuardComposesWithPortableDefaultsInEitherOrder) {
    for (std::vector<std::string> const& args :
         std::vector<std::vector<std::string>>{{}, {"--play"}, {"--port", "7788"}}) {
        for (bool const marker : {false, true}) {
            for (bool const needed : {false, true}) {
                unbound::app::NetConfig const parsed = parse(args);
                unbound::app::NetConfig const a = unbound::app::applyFirstStartGuard(
                    unbound::app::applyPortableDefaults(parsed, marker), needed);
                unbound::app::NetConfig const b = unbound::app::applyPortableDefaults(
                    unbound::app::applyFirstStartGuard(parsed, needed), marker);
                expectSameNetConfig(a, b);
            }
        }
    }
}

TEST(CliArgsTest, ProfileOutTakesTheDirectory) {
    EXPECT_EQ(parse({"--profile-out", "runs/p"}).profile_out, "runs/p");
    EXPECT_TRUE(parse({}).profile_out.empty());
}

TEST(CliArgsTest, TrailingProfileOutLeavesItEmpty) {
    EXPECT_TRUE(parse({"--profile-out"}).profile_out.empty());
}

TEST(CliArgsTest, ProfileSecondsAcceptsOneToADay) {
    EXPECT_EQ(parse({"--profile-seconds", "1"}).profile_seconds, 1);
    EXPECT_EQ(parse({"--profile-seconds", "86400"}).profile_seconds, 86400);
    EXPECT_FALSE(parse({}).profile_seconds.has_value());
}

TEST(CliArgsTest, ProfileSecondsRejectsEverythingElse) {
    for (char const* bad : {"0", "-1", "1.5", "abc", "86401"}) {
        EXPECT_FALSE(parse({"--profile-seconds", bad}).profile_seconds.has_value()) << bad;
    }
    EXPECT_FALSE(parse({"--profile-seconds"}).profile_seconds.has_value());
}

TEST(CliArgsTest, ProfileFlagsAreNotAnExplicitMode) {
    EXPECT_FALSE(parse({"--profile-out", "p", "--profile-seconds", "5"}).explicit_mode);
}

TEST(CliArgsTest, LaterProfileFlagsWin) {
    unbound::app::NetConfig const config =
        parse({"--profile-out", "a", "--profile-out", "b", "--profile-seconds", "3",
               "--profile-seconds", "7"});
    EXPECT_EQ(config.profile_out, "b");
    EXPECT_EQ(config.profile_seconds, 7);
    unbound::app::NetConfig const reset = parse({"--profile-out", "a", "--profile-seconds", "3",
                                                 "--profile-seconds", "abc", "--profile-out"});
    EXPECT_TRUE(reset.profile_out.empty());
    EXPECT_FALSE(reset.profile_seconds.has_value());
}

TEST(CliArgsTest, ProfileFlagsCombineWithReplayInEitherOrder) {
    for (std::vector<std::string> const& args : std::vector<std::vector<std::string>>{
             {"--profile-out", "p", "--profile-seconds", "9", "--replay", "r.replay.ubd"},
             {"--replay", "r.replay.ubd", "--profile-out", "p", "--profile-seconds", "9"}}) {
        unbound::app::NetConfig const config = parse(args);
        EXPECT_EQ(config.mode, unbound::app::NetMode::k_replay);
        EXPECT_EQ(config.replay_path, "r.replay.ubd");
        EXPECT_EQ(config.profile_out, "p");
        EXPECT_EQ(config.profile_seconds, 9);
        EXPECT_TRUE(config.explicit_mode);
    }
}

#ifdef _WIN32
int dupFd(int fd) { return _dup(fd); }
int dup2Fd(int from, int to) { return _dup2(from, to); }
int openForWrite(char const* path) {
    return _open(path, _O_WRONLY | _O_CREAT | _O_TRUNC, _S_IREAD | _S_IWRITE);
}
int closeFd(int fd) { return _close(fd); }
#else
int dupFd(int fd) { return dup(fd); }
int dup2Fd(int from, int to) { return dup2(from, to); }
int openForWrite(char const* path) { return open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600); }
int closeFd(int fd) { return close(fd); }
#endif

// Everything written to file descriptor 1 while `body` runs. A failed dup, open or dup2 fails the
// test (descriptor 1 left as it was) instead of returning an empty capture.
std::string stdoutOf(std::function<void()> const& body) {
    std::string const path = ::testing::TempDir() + "/cli_args_test_stdout.txt";
    std::cout.flush();
    std::fflush(stdout);
    int const saved = dupFd(1);
    if (saved < 0) {
        ADD_FAILURE() << "stdoutOf: dup(1) failed";
        return {};
    }
    int const fd = openForWrite(path.c_str());
    if (fd < 0) {
        closeFd(saved);
        ADD_FAILURE() << "stdoutOf: cannot open " << path;
        return {};
    }
    if (dup2Fd(fd, 1) < 0) {
        closeFd(fd);
        closeFd(saved);
        ADD_FAILURE() << "stdoutOf: dup2 onto descriptor 1 failed";
        return {};
    }
    closeFd(fd);
    body();
    std::cout.flush();
    std::fflush(stdout);
    bool const restored = dup2Fd(saved, 1) >= 0;
    closeFd(saved);
    if (!restored) {
        ADD_FAILURE() << "stdoutOf: restoring descriptor 1 failed";
        return {};
    }
    std::ifstream in(path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

TEST(CliArgsTest, CaptureFlagsAreCollectedWithTheirValuesSilently) {
    unbound::app::NetConfig const bare = parse({});
    unbound::app::NetConfig config;
    std::string const printed =
        stdoutOf([&] { config = parse({"--capture", "out", "--capture-fps", "30"}); });
    ASSERT_FALSE(stdoutOf([] { (void)parse({"--wat"}); }).empty())
        << "an unknown flag warns on stdout, so silence is observable";
    EXPECT_EQ(config.capture_args,
              (std::vector<std::string>{"--capture", "out", "--capture-fps", "30"}));
    EXPECT_EQ(printed.find("capture"), std::string::npos) << printed;
    EXPECT_EQ(config.explicit_mode, bare.explicit_mode);
    EXPECT_EQ(config.mode, bare.mode);
}

TEST(CliArgsTest, ATrailingCaptureFlagIsAppendedAlone) {
    EXPECT_EQ(parse({"--capture", "out", "--capture-fps"}).capture_args,
              (std::vector<std::string>{"--capture", "out", "--capture-fps"}));
}

TEST(CliArgsTest, ACaptureFlagTakesTheNextEntryWhateverItIs) {
    unbound::app::NetConfig const config = parse({"--capture", "--host"});
    EXPECT_EQ(config.capture_args, (std::vector<std::string>{"--capture", "--host"}));
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_local);
}

TEST(CliArgsTest, CaptureFlagsLeaveTheOtherFlagsParsingAsBefore) {
    unbound::app::NetConfig const config =
        parse({"--replay", "a.replay.ubd", "--capture-speed", "25", "--port", "9000",
               "--capture-unknown", "x"});
    EXPECT_EQ(config.mode, unbound::app::NetMode::k_replay);
    EXPECT_EQ(config.port, 9000);
    EXPECT_EQ(config.capture_args,
              (std::vector<std::string>{"--capture-speed", "25", "--capture-unknown", "x"}));
    EXPECT_TRUE(parse({"--host"}).capture_args.empty());
}

TEST(CliArgsTest, CameraTrackTakesTheFollowingEntry) {
    EXPECT_EQ(
        parse({"--replay", "r.replay.ubd", "--camera-track", "a.track.ubd"}).camera_track_path,
        std::optional<std::string>{"a.track.ubd"});
}

TEST(CliArgsTest, ATrailingCameraTrackStoresAnEmptyPath) {
    EXPECT_EQ(parse({"--camera-track"}).camera_track_path, std::optional<std::string>{""});
}

TEST(CliArgsTest, AnAbsentCameraTrackIsNullopt) {
    EXPECT_FALSE(parse({}).camera_track_path.has_value());
    EXPECT_FALSE(parse({"--replay", "r.replay.ubd"}).camera_track_path.has_value());
}

TEST(CliArgsTest, CameraTrackLeavesTheModeAndExplicitModeAlone) {
    unbound::app::NetConfig const alone = parse({"--camera-track", "a.track.ubd"});
    unbound::app::NetConfig const none = parse({});
    EXPECT_EQ(alone.mode, none.mode);
    EXPECT_EQ(alone.explicit_mode, none.explicit_mode);
    EXPECT_TRUE(alone.capture_args.empty());
    unbound::app::NetConfig const replay =
        parse({"--replay", "r.replay.ubd", "--camera-track", "a"});
    EXPECT_EQ(replay.mode, unbound::app::NetMode::k_replay);
    EXPECT_EQ(replay.replay_path, "r.replay.ubd");
    EXPECT_TRUE(replay.explicit_mode);
}

TEST(CommandLineTextTest, NamesTheProgramThenEveryArgumentAfterArgvZero) {
    std::vector<std::string> owned{"/opt/unbound/unbound-client", "--serve", "--profile-out",
                                   "out dir"};
    std::vector<char*> argv;
    for (std::string& arg : owned) argv.push_back(arg.data());
    EXPECT_EQ(unbound::app::commandLineText("play", static_cast<int>(argv.size()), argv.data()),
              "play --serve --profile-out out dir");
    EXPECT_EQ(unbound::app::commandLineText("play", 1, argv.data()), "play");
}

TEST(CliArgsTest, UiScriptTakesTheFollowingEntry) {
    EXPECT_EQ(parse({"--ui-script", "demo.uis"}).ui_script_path,
              std::optional<std::string>{"demo.uis"});
}

TEST(CliArgsTest, ATrailingUiScriptStoresAnEmptyPath) {
    EXPECT_EQ(parse({"--ui-script"}).ui_script_path, std::optional<std::string>{""});
}

TEST(CliArgsTest, AnAbsentUiScriptIsNullopt) {
    EXPECT_FALSE(parse({}).ui_script_path.has_value());
    EXPECT_FALSE(parse({"--host"}).ui_script_path.has_value());
}

TEST(CliArgsTest, UiScriptLeavesTheModeAndExplicitModeAlone) {
    unbound::app::NetConfig const alone = parse({"--ui-script", "demo.uis"});
    unbound::app::NetConfig const none = parse({});
    EXPECT_EQ(alone.mode, none.mode);
    EXPECT_EQ(alone.explicit_mode, none.explicit_mode);
    EXPECT_FALSE(alone.explicit_mode);
    unbound::app::NetConfig const host =
        parse({"--host", "--ui-script", "demo.uis", "--port", "9000"});
    EXPECT_EQ(host.mode, unbound::app::NetMode::k_host);
    EXPECT_TRUE(host.explicit_mode);
    EXPECT_EQ(host.port, 9000);
    EXPECT_EQ(host.ui_script_path, std::optional<std::string>{"demo.uis"});
}

TEST(CliArgsTest, ALaterUiScriptWins) {
    EXPECT_EQ(parse({"--ui-script", "a.uis", "--ui-script", "b.uis"}).ui_script_path,
              std::optional<std::string>{"b.uis"});
}

TEST(CliArgsTest, UiCaptureTakesTheFollowingEntry) {
    EXPECT_EQ(parse({"--ui-capture", "out/demo"}).ui_capture_dir,
              std::optional<std::string>{"out/demo"});
}

TEST(CliArgsTest, ATrailingUiCaptureStoresAnEmptyDir) {
    EXPECT_EQ(parse({"--ui-capture"}).ui_capture_dir, std::optional<std::string>{""});
}

TEST(CliArgsTest, AnAbsentUiCaptureIsNullopt) {
    EXPECT_FALSE(parse({}).ui_capture_dir.has_value());
    EXPECT_FALSE(parse({"--ui-script", "demo.uis"}).ui_capture_dir.has_value());
}

TEST(CliArgsTest, UiCaptureSetsNoOtherField) {
    unbound::app::NetConfig const alone = parse({"--ui-capture", "out"});
    unbound::app::NetConfig const none = parse({});
    EXPECT_EQ(alone.mode, none.mode);
    EXPECT_FALSE(alone.explicit_mode);
    EXPECT_EQ(alone.ui_script_path, none.ui_script_path);
    unbound::app::NetConfig const both =
        parse({"--ui-script", "demo.uis", "--ui-capture", "out", "--port", "9000"});
    EXPECT_EQ(both.ui_script_path, std::optional<std::string>{"demo.uis"});
    EXPECT_EQ(both.ui_capture_dir, std::optional<std::string>{"out"});
    EXPECT_EQ(both.port, 9000);
}

TEST(CliArgsTest, ALaterUiCaptureWins) {
    EXPECT_EQ(parse({"--ui-capture", "a", "--ui-capture", "b"}).ui_capture_dir,
              std::optional<std::string>{"b"});
}

}  // namespace
