/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Acceptance smoke for `--route-agent`: the scene_replay binary runs each searched route under
// routes/ as agent 0 on its map in ctf, alone, for 100 s, and its digest shows the runner grab the
// enemy flag and then capture it.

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
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "tools/cpp/runfiles/runfiles.h"

extern char** environ;

namespace unbound::tools {
namespace {

using bazel::tools::cpp::runfiles::Runfiles;

std::string runfile(std::string const& path) {
    std::string error;
    std::unique_ptr<Runfiles> const runfiles(Runfiles::CreateForTest(&error));
    if (runfiles == nullptr) {
        ADD_FAILURE() << "Runfiles::CreateForTest failed: " << error;
        return {};
    }
    return runfiles->Rlocation("unbound/" + path);
}

std::string readText(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    return {(std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()};
}

// Runs the binary with `args`, stdout and stderr into files; returns the exit code or -1.
int runBinary(std::vector<std::string> const& args, std::filesystem::path const& stdout_path,
              std::filesystem::path const& stderr_path) {
    std::string const binary = runfile("tools/scene_replay/scene_replay");
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(binary.c_str()));
    for (std::string const& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    std::string const out = stdout_path.string();
    std::string const err = stderr_path.string();
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, out.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, err.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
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

// The index of the first digest `flag` line of `kind` by a runner of `team` carrying the other
// team's flag, or nullopt.
std::optional<std::size_t> flagLine(std::vector<std::string> const& lines, std::string const& kind,
                                    int team) {
    std::string const who =
        "flag_team=" + std::to_string(3 - team) + " agent_team=" + std::to_string(team);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::string const& line = lines[i];
        if (line.rfind("flag ", 0) == 0 && line.find("kind=" + kind + " ") != std::string::npos &&
            line.find(who) != std::string::npos) {
            return i;
        }
    }
    return std::nullopt;
}

void expectRouteCaptures(std::string const& stem) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / ("route_smoke_" + stem);
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::string const route_path = runfile("routes/" + stem + ".json");
    route::RouteParse const parse = route::parseRouteJson(readText(route_path));
    ASSERT_TRUE(parse.route.has_value()) << stem << ": " << parse.error;
    int const team = parse.route->team;

    std::filesystem::path const out = dir / (stem + ".replay.ubd");
    int const code = runBinary(
        {"--out", out.string(), "--map", parse.route->map_name, "--mode", "ctf", "--route-agent",
         "0=" + route_path, "--viewer", "0", "--until", "100000", "--digest", "-"},
        dir / "stdout.txt", dir / "stderr.txt");
    ASSERT_EQ(code, 0) << stem << ": " << readText(dir / "stderr.txt");
    EXPECT_TRUE(std::filesystem::exists(out)) << stem;

    std::vector<std::string> lines;
    std::istringstream in(readText(dir / "stdout.txt"));
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    std::optional<std::size_t> const grab = flagLine(lines, "grabbed", team);
    std::optional<std::size_t> const capture = flagLine(lines, "captured", team);
    ASSERT_TRUE(grab.has_value()) << stem << ": no grab in the digest";
    ASSERT_TRUE(capture.has_value()) << stem << ": no capture in the digest";
    EXPECT_LT(*grab, *capture) << stem;
}

// ISSUE 26-12-16-03 route search finds routes that do not resemble real play
TEST(SceneReplayRouteSmoke, DISABLED_KatabaticRouteGrabsAndCaptures) {
    expectRouteCaptures("katabatic_ta");
}

// ISSUE 26-12-16-03 route search finds routes that do not resemble real play
TEST(SceneReplayRouteSmoke, DISABLED_RaindanceRouteGrabsAndCaptures) {
    expectRouteCaptures("raindance_t1");
}

// ISSUE 26-12-16-03 route search finds routes that do not resemble real play
TEST(SceneReplayRouteSmoke, DISABLED_DangerousCrossingRouteGrabsAndCaptures) {
    expectRouteCaptures("dangerous_crossing_t2");
}

}  // namespace
}  // namespace unbound::tools
