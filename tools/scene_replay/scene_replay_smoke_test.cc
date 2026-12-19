/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End-to-end smoke for //tools/scene_replay:scene_replay: the binary is spawned with the demo
// scene's arguments (tools/scene_replay/scenes/demo_a_crossfire.sh) and its file and stdout trace
// are checked against the library run of the same arguments.

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/summary.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/cpp/runfiles/runfiles.h"
#include "tools/scene_replay/scene_replay_args.hpp"
#include "tools/scene_replay/scene_replay_run.hpp"
#include "tools/scene_viewer/scene_map.hpp"
#include "tools/scene_viewer/scene_runner.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/voice_line.hpp"

extern char** environ;

namespace unbound::tools {
namespace {

using bazel::tools::cpp::runfiles::Runfiles;

std::string binaryPath() {
    std::string error;
    std::unique_ptr<Runfiles> const runfiles(Runfiles::CreateForTest(&error));
    if (runfiles == nullptr) {
        ADD_FAILURE() << "Runfiles::CreateForTest failed: " << error;
        return {};
    }
    return runfiles->Rlocation("unbound/tools/scene_replay/scene_replay");
}

std::string readText(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    return {(std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()};
}

// Runs the binary with `args`, its stdout into `stdout_path`; returns the exit code or -1.
// With `stderr_path`, its stderr goes there too.
int runBinary(std::vector<std::string> const& args, std::filesystem::path const& stdout_path,
              std::filesystem::path const& stderr_path = {}) {
    std::string const binary = binaryPath();
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(binary.c_str()));
    for (std::string const& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    std::string const out = stdout_path.string();
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, out.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
    std::string const err = stderr_path.string();
    if (!err.empty()) {
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, err.c_str(),
                                         O_WRONLY | O_CREAT | O_TRUNC, 0644);
    }
    pid_t pid = 0;
    int const rc = posix_spawn(&pid, binary.c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (rc != 0) {
        ADD_FAILURE() << "posix_spawn(" << binary << ") failed: " << rc;
        return -1;
    }
    int status = 0;
    if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status)) {
        ADD_FAILURE() << binary << " did not exit normally";
        return -1;
    }
    return WEXITSTATUS(status);
}

TEST(SceneReplaySmoke, BadArgumentExitsTwoWithTheErrorOnStderr) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_smoke_bad";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::filesystem::path const out = dir / "x.txt";
    EXPECT_EQ(runBinary({"--out", out.string(), "--map", "t2_katabatic"}, dir / "stdout.txt",
                        dir / "stderr.txt"),
              2);
    EXPECT_NE(readText(dir / "stderr.txt").find("--out must end in .replay.ubd"), std::string::npos)
        << readText(dir / "stderr.txt");
    EXPECT_FALSE(std::filesystem::exists(out));
}

TEST(SceneReplaySmoke, DemoSceneWritesADecodableFileAndTheLibraryTrace) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_smoke";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::filesystem::path const out = dir / "demo.replay.ubd";
    std::vector<std::string> const args = {
        "--out",      out.string(),
        "--mode",     "ctf",
        "--viewer",   "0",
        "--map",      "t2_katabatic",
        "--spawn-xy", "0,0",
        "--suit",     "light",
        "--ego-team", "1",
        "--weapons",  "sword,pistol,chaingun_s",
        "--name",     "Alpha",
        "--agent",    "suit=medium,team=2,x=6000,y=0,name=Bravo",
        "--do",       "0:aim_at:1@0,0:switch:2@0,0:fire_hold:6000@50,1:move:l:3000@0",
        "--until",    "7000",
        "--trace",    "-"};

    std::filesystem::path const stdout_path = dir / "stdout.txt";
    ASSERT_EQ(runBinary(args, stdout_path), 0);
    ASSERT_TRUE(std::filesystem::exists(out));
    std::string const file = readText(out);
    std::vector<std::byte> bytes(file.size());
    for (std::size_t i = 0; i < file.size(); ++i) bytes[i] = static_cast<std::byte>(file[i]);
    EXPECT_NO_THROW((void)replay::summarize(bytes));

    std::vector<std::string_view> const views(args.begin(), args.end());
    auto const parsed = parseSceneReplayArgs(views);
    ASSERT_TRUE(std::holds_alternative<SceneReplayArgs>(parsed));
    SceneReplayArgs const& scene = std::get<SceneReplayArgs>(parsed);
    installLoadoutChoices();
    GameMap const map = resolveSceneMap(scene.script.map_name);
    GameConfig const config = loadSceneConfig(scene.script);
    std::filesystem::path const work = dir / "library";
    std::filesystem::create_directories(work);
    SceneReplayResult const library = runSceneReplay(scene, map, config, work, {});

    std::string const got = readText(stdout_path);
    bool const prefix = got.compare(0, library.trace.size(), library.trace) == 0;
    EXPECT_TRUE(got == library.trace)
        << "stdout (" << got.size() << " bytes) differs from the library trace ("
        << library.trace.size() << " bytes); "
        << (prefix ? "stdout = trace + '" + got.substr(library.trace.size()) + "'"
                   : std::string("stdout does not start with the trace"));
}

// A short scene for the --digest cases; `digest` is the path given to --digest.
std::vector<std::string> digestArgs(std::filesystem::path const& out, std::string const& digest) {
    return {"--out",      out.string(), "--map",    "t2_katabatic",
            "--spawn-xy", "0,0",        "--suit",   "light",
            "--ego-team", "1",          "--agent",  "suit=medium,team=2,x=6000,y=0",
            "--until",    "300",        "--digest", digest};
}

TEST(SceneReplaySmoke, DigestFileIsTheLibraryDigest) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_smoke_digest";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::filesystem::path const digest = dir / "digest.txt";
    std::vector<std::string> const args = digestArgs(dir / "d.replay.ubd", digest.string());
    ASSERT_EQ(runBinary(args, dir / "stdout.txt"), 0);
    ASSERT_TRUE(std::filesystem::exists(digest));

    std::vector<std::string_view> const views(args.begin(), args.end());
    auto const parsed = parseSceneReplayArgs(views);
    ASSERT_TRUE(std::holds_alternative<SceneReplayArgs>(parsed));
    SceneReplayArgs const& scene = std::get<SceneReplayArgs>(parsed);
    installLoadoutChoices();
    GameMap const map = resolveSceneMap(scene.script.map_name);
    GameConfig const config = loadSceneConfig(scene.script);
    std::filesystem::path const work = dir / "library";
    std::filesystem::create_directories(work);
    SceneReplayResult const library = runSceneReplay(scene, map, config, work, {});
    ASSERT_FALSE(library.digest.empty());
    EXPECT_EQ(readText(digest), library.digest);
}

TEST(SceneReplaySmoke, UnwritableDigestPathExitsFive) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_smoke_digest_bad";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    // An existing directory cannot be opened as a file (missing parents would be created).
    std::filesystem::path const digest = dir / "a_directory";
    std::filesystem::create_directories(digest);
    EXPECT_EQ(runBinary(digestArgs(dir / "d.replay.ubd", digest.string()), dir / "stdout.txt",
                        dir / "stderr.txt"),
              5);
}
// The long --stats form (damage taken and top speed) on a tdm scene runs to exit 0.
TEST(SceneReplaySmoke, FiveFieldStatsOnATdmSceneExitsZero) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_smoke_stats5";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::vector<std::string> const args = {"--out",      (dir / "a.replay.ubd").string(),
                                           "--map",      "ubd_drop",
                                           "--mode",     "tdm",
                                           "--spawn-xy", "0,0",
                                           "--ego-team", "1",
                                           "--agent",    "suit=medium,team=2,x=6000,y=0",
                                           "--stats",    "1=9:4:2150:1800:61000",
                                           "--until",    "300"};
    EXPECT_EQ(runBinary(args, dir / "stdout.txt", dir / "stderr.txt"), 0)
        << readText(dir / "stderr.txt");
}

// A --place of agent 1 on a ctf scene runs to exit 0.
TEST(SceneReplaySmoke, PlaceOnACtfSceneExitsZero) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_smoke_place";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::vector<std::string> const args = {"--out",      (dir / "p.replay.ubd").string(),
                                           "--map",      "katabatic_ta",
                                           "--mode",     "ctf",
                                           "--spawn-xy", "0,0",
                                           "--ego-team", "1",
                                           "--agent",    "suit=medium,team=2,x=6000,y=0",
                                           "--place",    "1=6000,4000,80000,90,0,150@200",
                                           "--until",    "500"};
    EXPECT_EQ(runBinary(args, dir / "stdout.txt", dir / "stderr.txt"), 0)
        << readText(dir / "stderr.txt");
}

// The ftdm acceptance scene: five agents a team on ubd_drop, staged team scores and agent 1's
// stats; the file's stats at recording time 0 show the staged scoreboard.
TEST(SceneReplaySmoke, FtdmStagedScoreboardIsInTheFileAtTimeZero) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_smoke_ftdm";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::filesystem::path const out = dir / "a.replay.ubd";
    std::vector<std::string> args = {
        "--out",        out.string(), "--map",      "ubd_drop",   "--mode",       "ftdm",
        "--spawn-xy",   "0,0",        "--ego-team", "1",          "--team-score", "1=33",
        "--team-score", "2=31",       "--stats",    "1=9:4:2150", "--until",      "300"};
    for (int i = 1; i < 10; ++i) {
        int const team = i % 2 == 1 ? 2 : 1;
        args.emplace_back("--agent");
        args.emplace_back("suit=medium,team=" + std::to_string(team) +
                          ",x=" + std::to_string(-12000 + i * 3000) +
                          ",y=" + std::to_string(team == 1 ? -4000 : 4000));
    }
    ASSERT_EQ(runBinary(args, dir / "stdout.txt", dir / "stderr.txt"), 0)
        << readText(dir / "stderr.txt");

    std::string const file = readText(out);
    std::vector<std::byte> bytes(file.size());
    for (std::size_t i = 0; i < file.size(); ++i) bytes[i] = static_cast<std::byte>(file[i]);
    replay::DecodedReplay decoded = replay::decodeReplay(bytes);
    std::optional<NanosecondI64> first_stats;
    for (replay::Record const& r : decoded.records) {
        if (r.kind == replay::RecordKind::k_message &&
            messageType(r.payload) == MessageType::k_stats) {
            first_stats = r.time;
            break;
        }
    }
    replay::ReplayReader reader(std::move(decoded));
    ASSERT_TRUE(first_stats.has_value());
    EXPECT_EQ(*first_stats, reader.start());

    std::vector<ScoreEntryData> rows;
    std::optional<MatchStateData> match;
    for (std::vector<std::byte> const& dg : reader.convergentAt(reader.start())) {
        if (messageType(dg) == MessageType::k_stats) rows = decodeStats(dg);
        if (messageType(dg) == MessageType::k_match_state) match = decodeMatchState(dg);
    }
    bool found = false;
    for (ScoreEntryData const& row : rows) {
        if (row.agent_id != 1) continue;
        found = true;
        EXPECT_EQ(row.kills, 9);
        EXPECT_EQ(row.deaths, 4);
        EXPECT_EQ(row.damage_dealt, 2150);
    }
    EXPECT_TRUE(found) << "no stats row for agent 1";
    ASSERT_TRUE(match.has_value());
    EXPECT_EQ(match->team_scores[1], 33);
    EXPECT_EQ(match->team_scores[2], 31);
}

// The voice acceptance command: agent 1, a capper, says "VR4" at 500 ms; the file holds that one
// k_voice_line and the trace prints `voice 1 VR4` under scene tick 50's header.
TEST(SceneReplaySmoke, ScriptedVoiceCallIsInTheFileAndTheTrace) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "scene_replay_smoke_voice";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::filesystem::path const out = dir / "v.replay.ubd";
    std::vector<std::string> const args = {
        "--out",      out.string(), "--map",      "katabatic_ta",
        "--mode",     "ctf",        "--spawn-xy", "0,0",
        "--ego-team", "1",          "--agent",    "suit=medium,team=2,x=6000,y=0",
        "--role",     "1=capper",   "--voice",    "1=VR4@500",
        "--until",    "1000",       "--trace",    "-"};
    ASSERT_EQ(runBinary(args, dir / "stdout.txt", dir / "stderr.txt"), 0)
        << readText(dir / "stderr.txt");

    std::string const file = readText(out);
    std::vector<std::byte> bytes(file.size());
    for (std::size_t i = 0; i < file.size(); ++i) bytes[i] = static_cast<std::byte>(file[i]);
    std::vector<VoiceDelivery> lines;
    for (replay::Record const& r : replay::decodeReplay(bytes).records) {
        if (r.kind == replay::RecordKind::k_message &&
            messageType(r.payload) == MessageType::k_voice_line) {
            lines.push_back(decodeVoiceLine(r.payload));
        }
    }
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_EQ(lines[0].speaker, 1U);
    EXPECT_EQ(lines[0].call.line, VoiceLineId::k_grab_time);
    EXPECT_EQ(lines[0].call.time_step, 4);

    std::int64_t tick = -1;
    std::int64_t voice_tick = -1;
    std::istringstream trace(readText(dir / "stdout.txt"));
    for (std::string line; std::getline(trace, line);) {
        if (line.rfind("tick ", 0) == 0) ++tick;
        if (line == "voice 1 VR4") voice_tick = tick;
    }
    EXPECT_EQ(voice_tick, 500 / k_scene_tick_ms);
}

}  // namespace
}  // namespace unbound::tools
