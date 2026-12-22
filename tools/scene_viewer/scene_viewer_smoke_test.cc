/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End-to-end smoke test for //tools/scene_viewer:scene_viewer: the binary is spawned directly (no
// shell), matching tools/shaders:embed_test's pattern. This sandbox has no GPU/display, so the
// binary's own documented "no device" exit code (3) is expected here and the test skips rather than
// fails -- see the binary's documented exit-code contract (0 success, 2 bad argument, 3 GPU/window
// failure, 5 trace write failure).

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/hud_layout.hpp"
#include "tools/cpp/runfiles/runfiles.h"

extern char** environ;

namespace {

using bazel::tools::cpp::runfiles::Runfiles;

std::unique_ptr<Runfiles> const& runfiles() {
    std::string error;
    static std::unique_ptr<Runfiles> const k_runfiles(Runfiles::CreateForTest(&error));
    if (k_runfiles == nullptr) {
        ADD_FAILURE() << "Runfiles::CreateForTest failed: " << error;
    }
    return k_runfiles;
}

std::string sceneViewerBinaryPath() {
    if (runfiles() == nullptr) return {};
    std::string const path = runfiles()->Rlocation("unbound/tools/scene_viewer/scene_viewer");
    if (path.empty()) {
        ADD_FAILURE() << "could not resolve runfile for //tools/scene_viewer:scene_viewer";
    }
    return path;
}

// //maps:ubdev_testbed's runfile path -- a `.map.ubd` file rather than a bare map name, since
// scene_viewer's own runtime-path resolution (resolveRuntimePath) is not guaranteed to find
// `maps/ubdev_testbed.map.ubd` relative to whatever cwd this test spawns the child with; `--map`
// accepts either form.
std::string testbedMapPath() {
    if (runfiles() == nullptr) return {};
    std::string const path = runfiles()->Rlocation("unbound/maps/ubdev_testbed.map.ubd");
    if (path.empty()) {
        ADD_FAILURE() << "could not resolve runfile for //maps:ubdev_testbed";
    }
    return path;
}

// Smoke scenario: a real classic map with authored flag stands
// (//maps:dangerous_crossing_t2), and a real hilly map with structures
// (//maps:ubdev_rolling_hills) -- both real .map.ubd runfiles, same resolution rule as
// testbedMapPath() above.
std::string dangerousCrossingT2MapPath() {
    if (runfiles() == nullptr) return {};
    std::string const path = runfiles()->Rlocation("unbound/maps/dangerous_crossing_t2.map.ubd");
    if (path.empty()) {
        ADD_FAILURE() << "could not resolve runfile for //maps:dangerous_crossing_t2";
    }
    return path;
}

std::string rollingHillsMapPath() {
    if (runfiles() == nullptr) return {};
    std::string const path = runfiles()->Rlocation("unbound/maps/ubdev_rolling_hills.map.ubd");
    if (path.empty()) {
        ADD_FAILURE() << "could not resolve runfile for //maps:ubdev_rolling_hills";
    }
    return path;
}

// Runs //tools/scene_viewer:scene_viewer with `args` and returns its exit code. `extra_env`
// entries ("KEY=VALUE") are added to (or override) the current process's environment for the
// child only.
int runSceneViewer(std::vector<std::string> const& args,
                   std::vector<std::string> const& extra_env = {}) {
    std::string const binary = sceneViewerBinaryPath();

    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(binary.c_str()));
    for (auto const& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    std::vector<std::string> env_storage;
    for (char** e = environ; e != nullptr && *e != nullptr; ++e) {
        env_storage.emplace_back(*e);
    }
    for (std::string const& kv : extra_env) {
        env_storage.push_back(kv);
    }
    std::vector<char*> envp;
    for (std::string& kv : env_storage) {
        envp.push_back(kv.data());
    }
    envp.push_back(nullptr);

    pid_t pid = 0;
    int const spawn_rc =
        posix_spawn(&pid, binary.c_str(), nullptr, nullptr, argv.data(), envp.data());
    if (spawn_rc != 0) {
        ADD_FAILURE() << "posix_spawn(" << binary << ") failed: " << spawn_rc;
        return -1;
    }

    int status = 0;
    if (waitpid(pid, &status, 0) != pid) {
        ADD_FAILURE() << "waitpid failed for " << binary;
        return -1;
    }
    if (!WIFEXITED(status)) {
        ADD_FAILURE() << binary << " did not exit normally";
        return -1;
    }
    return WEXITSTATUS(status);
}

// Same as runSceneViewer, but redirects the child's stdout to a temp file and returns its
// contents through `captured_stdout` -- the crosshair smoke scenarios assert on the `[crosshair]
// ...` log lines scene_viewer.cpp prints, which the plain posix_spawn above (no file actions,
// inherits this test binary's own stdout) cannot observe.
int runSceneViewerCapturingStdout(std::vector<std::string> const& args,
                                  std::string* captured_stdout,
                                  std::vector<std::string> const& extra_env = {}) {
    std::string const binary = sceneViewerBinaryPath();
    std::string const capture_path =
        testing::TempDir() + "/scene_viewer_stdout_capture_" +
        std::to_string(reinterpret_cast<std::uintptr_t>(captured_stdout)) + ".log";
    std::filesystem::remove(capture_path);

    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(binary.c_str()));
    for (auto const& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    std::vector<std::string> env_storage;
    for (char** e = environ; e != nullptr && *e != nullptr; ++e) {
        env_storage.emplace_back(*e);
    }
    for (std::string const& kv : extra_env) {
        env_storage.push_back(kv);
    }
    std::vector<char*> envp;
    for (std::string& kv : env_storage) {
        envp.push_back(kv.data());
    }
    envp.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, capture_path.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);

    pid_t pid = 0;
    int const spawn_rc =
        posix_spawn(&pid, binary.c_str(), &actions, nullptr, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&actions);
    if (spawn_rc != 0) {
        ADD_FAILURE() << "posix_spawn(" << binary << ") failed: " << spawn_rc;
        return -1;
    }

    int status = 0;
    if (waitpid(pid, &status, 0) != pid) {
        ADD_FAILURE() << "waitpid failed for " << binary;
        return -1;
    }
    if (captured_stdout != nullptr) {
        std::ifstream capture_file(capture_path, std::ios::binary);
        std::ostringstream text;
        text << capture_file.rdbuf();
        *captured_stdout = text.str();
    }
    if (!WIFEXITED(status)) {
        ADD_FAILURE() << binary << " did not exit normally";
        return -1;
    }
    return WEXITSTATUS(status);
}

}  // namespace

// `--at 0` writes exactly `<out>/0.png` with a non-zero size and the PNG file
// signature. Skipped, not failed, when there is no GPU/display to open a
// window on (exit 3).
TEST(SceneViewerSmokeTest, WritesANonEmptyScreenshotAtTheScriptedTick) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke";
    std::filesystem::remove_all(out_dir);

    int const status = runSceneViewer({"--out", out_dir, "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);

    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);

    unsigned char signature[8] = {};
    std::ifstream(shot, std::ios::binary).read(reinterpret_cast<char*>(signature), 8);
    unsigned char const expected[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    EXPECT_TRUE(std::equal(std::begin(signature), std::end(signature), std::begin(expected)))
        << shot << " does not start with the PNG signature";
}

// Each suit in mesh mode from the side while jetting (orbs, the undersuit without a pack, the stows
// and the utility arm through the app's draw path) exits 0. Same GPU-less skip as above.
TEST(SceneViewerSmokeTest, EverySuitInMeshModeFromTheSideWhileJettingExitsZero) {
    for (char const* suit : {"light", "medium", "heavy"}) {
        SCOPED_TRACE(suit);
        std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_mesh_" + suit;
        std::filesystem::remove_all(out_dir);
        int const status =
            runSceneViewer({"--out", out_dir, "--suit", suit, "--suit-model", "mesh", "--camera",
                            "side", "--do", "0:jet:600@0", "--at", "500"});
        if (status == 3) {
            GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                            "no-device path)";
        }
        EXPECT_EQ(status, 0);
    }
}

// The heavy in mesh mode from first person at self_view high and no each writes its shot and
// exits 0. Same GPU-less skip as above.
TEST(SceneViewerSmokeTest, FirstPersonSelfViewHighAndNoEachWriteAShotAndExitZero) {
    for (char const* level : {"high", "no"}) {
        SCOPED_TRACE(level);
        std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_self_view_" + level;
        std::filesystem::remove_all(out_dir);
        int const status =
            runSceneViewer({"--out", out_dir, "--camera", "first", "--suit", "heavy",
                            "--suit-model", "mesh", "--self-view", level, "--at", "0"});
        if (status == 3) {
            GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                            "no-device path)";
        }
        EXPECT_EQ(status, 0);
        EXPECT_TRUE(std::filesystem::exists(out_dir + "/0.png"));
    }
}

// Two runs of the same script produce byte-identical PNGs -- the determinism the fixed `--at` times
// and tick stepping (no wall clock in the scene) are supposed to buy. Same GPU-less skip as above.
TEST(SceneViewerSmokeTest, TwoRunsOfTheSameScriptAreByteIdentical) {
    std::string const out_a = testing::TempDir() + "/scene_viewer_smoke_a";
    std::string const out_b = testing::TempDir() + "/scene_viewer_smoke_b";
    std::filesystem::remove_all(out_a);
    std::filesystem::remove_all(out_b);

    int const status_a = runSceneViewer({"--out", out_a, "--at", "0"});
    if (status_a == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status_a, 0);
    ASSERT_EQ(runSceneViewer({"--out", out_b, "--at", "0"}), 0);

    std::uintmax_t const size_a = std::filesystem::file_size(out_a + "/0.png");
    std::uintmax_t const size_b = std::filesystem::file_size(out_b + "/0.png");
    ASSERT_EQ(size_a, size_b);

    std::ifstream::pos_type const size = static_cast<std::ifstream::pos_type>(size_a);
    std::vector<char> bytes_a(static_cast<std::size_t>(size));
    std::vector<char> bytes_b(static_cast<std::size_t>(size));
    std::ifstream(out_a + "/0.png", std::ios::binary).read(bytes_a.data(), size);
    std::ifstream(out_b + "/0.png", std::ios::binary).read(bytes_b.data(), size);
    EXPECT_EQ(bytes_a, bytes_b);
}

// Spawns `binary` with stdout and stderr on the given paths and returns its exit code, -1 on a
// spawn or wait failure.
int runRedirected(std::string const& binary, std::vector<std::string> const& args,
                  std::string const& stdout_path, std::string const& stderr_path) {
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(binary.c_str()));
    for (std::string const& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, stdout_path.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, stderr_path.c_str(),
                                     O_WRONLY | O_CREAT | O_TRUNC, 0644);
    pid_t pid = 0;
    int const spawn_rc = posix_spawn(&pid, binary.c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    int status = 0;
    if (spawn_rc != 0 || waitpid(pid, &status, 0) != pid || !WIFEXITED(status)) return -1;
    return WEXITSTATUS(status);
}

std::string fileText(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// The refusal comes before SDL starts, so it runs (and must pass) in this sandbox. The message
// tells it from an ordinary parse error, which exits 2 as well.
TEST(SceneViewerSmokeTest, VerifyDeterminismIsRefusedBeforeAnyGpuIsNeeded) {
    std::string const err = testing::TempDir() + "/scene_viewer_smoke_verify.err";
    EXPECT_EQ(runRedirected(sceneViewerBinaryPath(),
                            {"--out", testing::TempDir() + "/scene_viewer_smoke_verify",
                             "--verify-determinism", "--at", "0"},
                            "/dev/null", err),
              2);
    EXPECT_NE(fileText(err).find("scene_viewer: --verify-determinism needs scene_trace"),
              std::string::npos)
        << fileText(err);
}

// A --bench-from after the run's last tick is refused before the renderer boots, so it runs (and
// must pass) here. With --until 2000 and nothing later, the last tick is at 2000 ms.
TEST(SceneViewerSmokeTest, BenchFromPastTheLastTickExitsTwoNamingTheLastTick) {
    std::string const err = testing::TempDir() + "/scene_viewer_smoke_bench_past.err";
    EXPECT_EQ(runRedirected(sceneViewerBinaryPath(),
                            {"--out", testing::TempDir() + "/scene_viewer_smoke_bench_past",
                             "--until", "2000", "--bench-from", "2010"},
                            "/dev/null", err),
              2);
    EXPECT_NE(fileText(err).find("scene_viewer: --bench-from 2010 is past the last tick (2000 ms)"),
              std::string::npos)
        << fileText(err);
}

// A --bench-from at exactly the last tick is a one-frame window, not past it: the run goes on to
// the renderer. Same GPU-less skip as above.
TEST(SceneViewerSmokeTest, BenchFromAtTheLastTickIsNotRefusedAsPastIt) {
    std::string const err = testing::TempDir() + "/scene_viewer_smoke_bench_last.err";
    int const code = runRedirected(sceneViewerBinaryPath(),
                                   {"--out", testing::TempDir() + "/scene_viewer_smoke_bench_last",
                                    "--until", "2000", "--bench-from", "2000"},
                                   "/dev/null", err);
    EXPECT_EQ(fileText(err).find("is past the last tick"), std::string::npos) << fileText(err);
    if (code == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "\"no device\" exit code)";
    }
    EXPECT_EQ(code, 0) << fileText(err);
}

TEST(SceneViewerSmokeTest, TraceFlagWritesTheTraceFile) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_trace";
    std::filesystem::remove_all(out_dir);
    std::string const trace = out_dir + "/nested/trace.txt";
    int const status = runSceneViewer({"--out", out_dir, "--trace", trace, "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);
    ASSERT_TRUE(std::filesystem::exists(trace));
    EXPECT_GT(std::filesystem::file_size(trace), 0u);
}

TEST(SceneViewerSmokeTest, Backend2dWritesAPng) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_2d";
    std::filesystem::remove_all(out_dir);
    int const status = runSceneViewer({"--out", out_dir, "--backend", "2d", "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);
    ASSERT_TRUE(std::filesystem::exists(out_dir + "/0.png"));
    EXPECT_GT(std::filesystem::file_size(out_dir + "/0.png"), 0u);
}

TEST(SceneViewerSmokeTest, AnOrbitCameraPictureChangesWithItsDistance) {
    std::string pictures[2];
    char const* const distances[2] = {"4000", "40000"};
    for (int i = 0; i < 2; ++i) {
        std::string const out_dir =
            testing::TempDir() + "/scene_viewer_smoke_distance_" + distances[i];
        std::filesystem::remove_all(out_dir);
        int const status = runSceneViewer(
            {"--out", out_dir, "--camera", "front", "--distance", distances[i], "--at", "0"});
        if (status == 3) {
            GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                            "no-device path)";
        }
        ASSERT_EQ(status, 0);
        std::ifstream in(out_dir + "/0.png", std::ios::binary);
        std::ostringstream bytes;
        bytes << in.rdbuf();
        pictures[i] = bytes.str();
        ASSERT_FALSE(pictures[i].empty());
    }
    EXPECT_NE(pictures[0], pictures[1]);
}

// The whole feature through the sandbox-runnable binary: heavy teamless ego on a set slot, a far
// enemy, the top orbit, an aimed laser, knowledge and a stdout trace.
TEST(SceneTraceSmokeTest, TheCombinedScenarioWritesItsTraceToStdout) {
    ASSERT_NE(runfiles(), nullptr);
    std::string const binary = runfiles()->Rlocation("unbound/tools/scene_viewer/scene_trace");
    ASSERT_FALSE(binary.empty());
    std::string const out = testing::TempDir() + "/scene_trace_smoke.out";
    std::string const err = testing::TempDir() + "/scene_trace_smoke.err";
    EXPECT_EQ(runRedirected(binary, {"--out",      testing::TempDir() + "/scene_trace_smoke",
                                     "--map",      "flat",
                                     "--suit",     "heavy",
                                     "--ego-team", "0",
                                     "--slot",     "4",
                                     "--agent",    "suit=light,team=2,x=5000",
                                     "--camera",   "top",
                                     "--do",       "aim_at:1@0",
                                     "--laser",    "--knowledge",
                                     "--trace",    "-",
                                     "--until",    "300"},
                            out, err),
              0)
        << fileText(err);
    std::string const trace = fileText(out);
    EXPECT_EQ(trace.rfind("tick ", 0), 0u) << trace.substr(0, 200);
    EXPECT_NE(trace.find("\nagent 0 "), std::string::npos);
    EXPECT_NE(trace.find("\nagent 1 "), std::string::npos);
    EXPECT_EQ(trace.back(), '\n');
}

// A short trace sits in stdout's buffer, so only a checked flush can see this failure; the
// failed write names the tool and the path on stderr.
TEST(SceneTraceSmokeTest, AShortTraceToAFullStdoutFails) {
    if (!std::filesystem::exists("/dev/full")) {
        GTEST_SKIP() << "no /dev/full here";
    }
    ASSERT_NE(runfiles(), nullptr);
    std::string const binary = runfiles()->Rlocation("unbound/tools/scene_viewer/scene_trace");
    ASSERT_FALSE(binary.empty());
    std::string const err = testing::TempDir() + "/scene_trace_full.err";
    EXPECT_EQ(runRedirected(binary,
                            {"--out", testing::TempDir() + "/scene_trace_full", "--map", "flat",
                             "--trace", "-", "--until", "0"},
                            "/dev/full", err),
              5)
        << fileText(err);
    EXPECT_NE(fileText(err).find("scene_trace: cannot write '-'\n"), std::string::npos)
        << fileText(err);
}

// `--loadout 1` reads row 1 of the `default` loadouts file in UNBOUND_CONFIG_DIR: its protector
// arm item reaches the ego's trace line.
TEST(SceneTraceSmokeTest, LoadoutOneSpawnsTheSavedRowFromThePopulatedLoadoutsFile) {
    ASSERT_NE(runfiles(), nullptr);
    std::string const binary = runfiles()->Rlocation("unbound/tools/scene_viewer/scene_trace");
    ASSERT_FALSE(binary.empty());
    std::filesystem::path const config_dir =
        std::filesystem::path(testing::TempDir()) / "scene_trace_loadout_config";
    std::filesystem::remove_all(config_dir);
    std::filesystem::create_directories(config_dir);
    std::ofstream(config_dir / "default.loadouts.cfg") << "loadout_1_name = Saved\n"
                                                          "loadout_1_suit = heavy\n"
                                                          "loadout_1_melee = buckler\n"
                                                          "loadout_1_weapon_1 = shotgun\n"
                                                          "loadout_1_weapon_2 = disc_launcher_s\n"
                                                          "loadout_1_weapon_3 = chaingun_m\n"
                                                          "loadout_1_weapon_4 = none\n"
                                                          "loadout_1_grenade_chassis = bouncy\n"
                                                          "loadout_1_grenade_payload = explosive\n"
                                                          "loadout_1_arm_item = protector\n"
                                                          "loadout_1_arm_weapon = none\n";
    std::string const out = testing::TempDir() + "/scene_trace_loadout.out";
    std::string const err = testing::TempDir() + "/scene_trace_loadout.err";
    ASSERT_EQ(setenv("UNBOUND_CONFIG_DIR", config_dir.c_str(), 1), 0);
    int const code = runRedirected(binary,
                                   {"--out", testing::TempDir() + "/scene_trace_loadout", "--map",
                                    "flat", "--loadout", "1", "--trace", "-", "--until", "0"},
                                   out, err);
    unsetenv("UNBOUND_CONFIG_DIR");
    ASSERT_EQ(code, 0) << fileText(err);

    std::istringstream trace(fileText(out));
    std::string line;
    while (std::getline(trace, line) && line.rfind("agent 0 ", 0) != 0) {
    }
    ASSERT_EQ(line.rfind("agent 0 ", 0), 0u) << fileText(out).substr(0, 400);
    std::istringstream fields(line);
    std::vector<std::string> tokens;
    for (std::string token; fields >> token;) tokens.push_back(token);
    constexpr std::size_t k_arm_item_token_field = 15;
    ASSERT_GT(tokens.size(), k_arm_item_token_field) << line;
    EXPECT_EQ(tokens[k_arm_item_token_field], "protector") << line;
}

TEST(SceneViewerSmokeTest, UnknownCameraExitsWithArgumentError) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_badarg";
    EXPECT_EQ(runSceneViewer({"--out", out_dir, "--camera", "sideways"}), 2);
}

// An unknown --menu value is a parse error, caught before SDL init (like --camera above) -- no
// GPU/window needed, must not be skipped.
TEST(SceneViewerSmokeTest, UnknownMenuExitsWithArgumentError) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_menu_bogus";
    EXPECT_EQ(runSceneViewer({"--out", out_dir, "--menu", "bogus", "--at", "0"}), 2);
}

// An unreadable --hud file is read (and rejected) before SDL init too -- also GPU-free.
TEST(SceneViewerSmokeTest, NonexistentHudFileExitsWithArgumentError) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_hud_missing";
    std::string const missing_hud = testing::TempDir() + "/scene_viewer_smoke_hud_missing.hud.cfg";
    std::filesystem::remove(missing_hud);
    EXPECT_EQ(runSceneViewer({"--out", out_dir, "--hud", missing_hud, "--at", "0"}), 2);
}

// The map-select scenario, on the real testbed map: bird's-eye camera, spawn zones and the funnel
// column, over the default HUD layout. Needs a
// GPU/display like the other screenshot tests above.
TEST(SceneViewerSmokeTest, HudDefaultAndMapSelectOnTestbedWritesAScreenshot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_map_select";
    std::filesystem::remove_all(out_dir);
    std::string const map_path = testbedMapPath();
    ASSERT_FALSE(map_path.empty());

    int const status = runSceneViewer({"--out", out_dir, "--hud", "default", "--menu", "map-select",
                                       "--map", map_path, "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);

    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);

    unsigned char signature[8] = {};
    std::ifstream(shot, std::ios::binary).read(reinterpret_cast<char*>(signature), 8);
    unsigned char const expected[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    EXPECT_TRUE(std::equal(std::begin(signature), std::end(signature), std::begin(expected)))
        << shot << " does not start with the PNG signature";
}

// The scene viewer renders the right-shoulder third-person port on the testbed map without error.
TEST(SceneViewerSmokeTest, ThirdPersonPortThreeOnTestbedWritesAScreenshot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_third_port";
    std::filesystem::remove_all(out_dir);
    std::string const map_path = testbedMapPath();
    ASSERT_FALSE(map_path.empty());

    int const status = runSceneViewer({"--out", out_dir, "--camera", "third", "--third-port", "3",
                                       "--map", map_path, "--do", "ski:1000@0", "--at", "500"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);
    std::string const shot = out_dir + "/500.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);
}

// A jetting ego renders headless at glow 0 and at the maximum 200, each writing a non-empty PNG of
// the requested size (pixel values are not compared).
TEST(SceneViewerSmokeTest, JettingEgoAtGlowZeroAndMaximumWritesScreenshotsOfTheRequestedSize) {
    std::string const map_path = testbedMapPath();
    ASSERT_FALSE(map_path.empty());
    for (std::string const glow : {"0", "200"}) {
        std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_glow_" + glow;
        std::filesystem::remove_all(out_dir);
        int const status =
            runSceneViewer({"--out", out_dir, "--map", map_path, "--do", "jet:1000@0", "--at",
                            "500", "--size", "640x360", "--glow-percent", glow});
        if (status == 3) {
            GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                            "no-device path)";
        }
        ASSERT_EQ(status, 0) << glow;
        std::string const shot = out_dir + "/500.png";
        ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
        ASSERT_GT(std::filesystem::file_size(shot), 24u);
        // PNG: 8-byte signature, then the IHDR chunk whose data starts with big-endian width and
        // height at byte offsets 16 and 20.
        std::array<unsigned char, 24> header{};
        std::ifstream(shot, std::ios::binary).read(reinterpret_cast<char*>(header.data()), 24);
        auto be32 = [&](int at) {
            return (std::uint32_t{header[at]} << 24) | (std::uint32_t{header[at + 1]} << 16) |
                   (std::uint32_t{header[at + 2]} << 8) | std::uint32_t{header[at + 3]};
        };
        EXPECT_EQ(be32(16), 640u) << glow;
        EXPECT_EQ(be32(20), 360u) << glow;
    }
}

// --third-port without --camera third is an argument error, caught before SDL init.
TEST(SceneViewerSmokeTest, ThirdPortWithoutCameraThirdExitsWithArgumentError) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_third_port_bad";
    EXPECT_EQ(runSceneViewer({"--out", out_dir, "--third-port", "2", "--at", "0"}), 2);
}

// Smoke scenario, first half: the map-select screen over a real classic map with authored flag
// stands (dangerous_crossing_t2) and --flags seeding a carried/home flag pair on top of the map's
// own two stands -- exercises the bird's-eye/3D map-select overview's flag pennants and structure
// footprints together (see overview/overview_structures.hpp, render/minimap_layout.hpp's
// overviewFlagSymbol) end to end through the same entry point the game uses (--menu map-select).
TEST(SceneViewerSmokeTest, MapSelectOnDangerousCrossingT2WithFlagsWritesAScreenshot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_map_select_flags";
    std::filesystem::remove_all(out_dir);
    std::string const map_path = dangerousCrossingT2MapPath();
    ASSERT_FALSE(map_path.empty());

    int const status = runSceneViewer({"--out", out_dir, "--hud", "default", "--menu", "map-select",
                                       "--map", map_path, "--flags", "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);

    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);

    unsigned char signature[8] = {};
    std::ifstream(shot, std::ios::binary).read(reinterpret_cast<char*>(signature), 8);
    unsigned char const expected[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    EXPECT_TRUE(std::equal(std::begin(signature), std::end(signature), std::begin(expected)))
        << shot << " does not start with the PNG signature";
}

// Smoke scenario, second half: the ordinary (non-menu) default HUD over a real hilly map with
// structures (rolling_hills) -- exercises the HUD minimap element's structure-footprint draw
// (render/hud.cpp's drawMinimapElement, overview/overview_structures.hpp) through the same entry
// point the game uses.
TEST(SceneViewerSmokeTest, HudDefaultOnRollingHillsWritesAScreenshot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_rolling_hills";
    std::filesystem::remove_all(out_dir);
    std::string const map_path = rollingHillsMapPath();
    ASSERT_FALSE(map_path.empty());

    int const status =
        runSceneViewer({"--out", out_dir, "--hud", "default", "--map", map_path, "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);

    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);

    unsigned char signature[8] = {};
    std::ifstream(shot, std::ios::binary).read(reinterpret_cast<char*>(signature), 8);
    unsigned char const expected[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    EXPECT_TRUE(std::equal(std::begin(signature), std::end(signature), std::begin(expected)))
        << shot << " does not start with the PNG signature";
}

// --deployables (the protector + mine scene_viewer.cpp seeds near the agent, per
// tools/scene_viewer/scenes/deployables.sh) writes a screenshot like any other scripted scene.
TEST(SceneViewerSmokeTest, DeployablesFlagWritesANonEmptyScreenshot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_deployables";
    std::filesystem::remove_all(out_dir);

    int const status = runSceneViewer({"--out", out_dir, "--deployables", "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);

    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);

    unsigned char signature[8] = {};
    std::ifstream(shot, std::ios::binary).read(reinterpret_cast<char*>(signature), 8);
    unsigned char const expected[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    EXPECT_TRUE(std::equal(std::begin(signature), std::end(signature), std::begin(expected)))
        << shot << " does not start with the PNG signature";
}

// --flags (the stand + carried-flag scene scene_viewer.cpp seeds, per
// tools/scene_viewer/scenes/flag_a_stand_third_person.sh) writes a screenshot like any other
// scripted scene.
TEST(SceneViewerSmokeTest, FlagsFlagWritesANonEmptyScreenshot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_flags";
    std::filesystem::remove_all(out_dir);

    int const status = runSceneViewer({"--out", out_dir, "--flags", "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);

    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);

    unsigned char signature[8] = {};
    std::ifstream(shot, std::ios::binary).read(reinterpret_cast<char*>(signature), 8);
    unsigned char const expected[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    EXPECT_TRUE(std::equal(std::begin(signature), std::end(signature), std::begin(expected)))
        << shot << " does not start with the PNG signature";
}

// Determinism (two runs of a ui_*.sh script are byte-identical), exercised through --hud default
// --menu config the way ui_b_config_menu.sh does, with UNBOUND_CONFIG_DIR pointed at one fresh,
// shared, empty directory for both runs so the config menu's own file listing (openConfigMenu reads
// config_dir) is identical across them.
TEST(SceneViewerSmokeTest, HudDefaultAndConfigMenuAreDeterministicAcrossTwoRuns) {
    std::string const out_a = testing::TempDir() + "/scene_viewer_smoke_menu_a";
    std::string const out_b = testing::TempDir() + "/scene_viewer_smoke_menu_b";
    std::string const config_dir = testing::TempDir() + "/scene_viewer_smoke_menu_config_dir";
    std::filesystem::remove_all(out_a);
    std::filesystem::remove_all(out_b);
    std::filesystem::remove_all(config_dir);
    std::filesystem::create_directories(config_dir);
    std::vector<std::string> const env = {"UNBOUND_CONFIG_DIR=" + config_dir};

    int const status_a =
        runSceneViewer({"--out", out_a, "--hud", "default", "--menu", "config", "--at", "0"}, env);
    if (status_a == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status_a, 0);
    ASSERT_EQ(
        runSceneViewer({"--out", out_b, "--hud", "default", "--menu", "config", "--at", "0"}, env),
        0);

    std::uintmax_t const size_a = std::filesystem::file_size(out_a + "/0.png");
    std::uintmax_t const size_b = std::filesystem::file_size(out_b + "/0.png");
    ASSERT_EQ(size_a, size_b);

    std::ifstream::pos_type const size = static_cast<std::ifstream::pos_type>(size_a);
    std::vector<char> bytes_a(static_cast<std::size_t>(size));
    std::vector<char> bytes_b(static_cast<std::size_t>(size));
    std::ifstream(out_a + "/0.png", std::ios::binary).read(bytes_a.data(), size);
    std::ifstream(out_b + "/0.png", std::ios::binary).read(bytes_b.data(), size);
    EXPECT_EQ(bytes_a, bytes_b);
}

// Crosshair smoke scenario, first half: the default HUD layout's one `crosshair` element resolves
// the shipped default crosshair set with no reported error, for a body actually holding a weapon
// (the light suit's default loadout carries a disc launcher in its small slot; `switch:2@0` selects
// it on tick 0), on the flat test-fixture plane (`--map flat`).
TEST(SceneViewerSmokeTest, HudDefaultOnTheFlatMapWithADiscLauncherLogsNoCrosshairError) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_crosshair_default";
    std::filesystem::remove_all(out_dir);

    std::string captured_stdout;
    int const status = runSceneViewerCapturingStdout(
        {"--out", out_dir, "--map", "flat", "--hud", "default", "--suit", "light", "--camera",
         "first", "--do", "switch:2@0", "--at", "0"},
        &captured_stdout);
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);

    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);
    EXPECT_EQ(captured_stdout.find("[crosshair]"), std::string::npos) << captured_stdout;
}

// Crosshair smoke scenario, second half: a `--hud <file>` whose one `crosshair` element names a
// crosshair file that doesn't exist (unlike "default", which falls back silently to the embedded
// text) logs `[crosshair] cannot read` and the run still exits 0 -- this is a runtime log about the
// CROSSHAIR file the layout names, distinct from NonexistentHudFileExitsWithArgumentError above
// (which is about the `--hud` FILE itself being unreadable, a pre-SDL argument error).
TEST(SceneViewerSmokeTest, HudWithAMissingCrosshairFileLogsCannotReadAndStillExitsZero) {
    std::array<std::string, 64> lines = unbound::render::defaultHudLines();
    std::string const k_default_file_token = "file=default";
    std::string* crosshair_line = nullptr;
    for (std::string& line : lines) {
        if (line.find("type=crosshair") != std::string::npos) crosshair_line = &line;
    }
    ASSERT_NE(crosshair_line, nullptr) << "defaultHudLines() carries a crosshair element";
    std::size_t const pos = crosshair_line->find(k_default_file_token);
    ASSERT_NE(pos, std::string::npos) << *crosshair_line;
    crosshair_line->replace(pos, k_default_file_token.size(), "file=doesnotexist12345");

    std::ostringstream text;
    text << "# scene_viewer_smoke_test: a crosshair element naming a nonexistent file\n";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        text << "hud_element_" << (i + 1) << " = " << lines[i] << "\n";
    }
    std::string const hud_path =
        testing::TempDir() + "/scene_viewer_smoke_missing_crosshair.hud.cfg";
    {
        std::ofstream file(hud_path, std::ios::trunc);
        file << text.str();
    }

    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_crosshair_missing";
    std::filesystem::remove_all(out_dir);

    std::string captured_stdout;
    int const status = runSceneViewerCapturingStdout(
        {"--out", out_dir, "--hud", hud_path, "--at", "0"}, &captured_stdout);
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);
    EXPECT_NE(captured_stdout.find("[crosshair] cannot read"), std::string::npos)
        << captured_stdout;

    std::string const shot = out_dir + "/0.png";
    EXPECT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
}

// The staged shootout intermission end to end: mode, phase, banner, the Tab board and two
// 32-byte names through the binary's own grammar and drawing path.
TEST(SceneViewerSmokeTest, StagedShootoutIntermissionWithBannerAndBoardWritesAShot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_match_modes";
    std::filesystem::remove_all(out_dir);
    std::string const ego_name = "Core_Player_With_A_Long_Name_001";
    std::string const rival_name = "Deep_Player_With_A_Long_Name_001";
    ASSERT_EQ(ego_name.size(), 32u);
    ASSERT_EQ(rival_name.size(), 32u);

    int const status = runSceneViewer(
        {"--out", out_dir, "--match", "--match-mode", "shootout", "--match-phase", "intermission",
         "--match-banner", "round_won", "--scoreboard", "--name", ego_name, "--agent",
         "team=2,x=2000,y=0,name=" + rival_name, "--hud", "default", "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);
    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);
}

// The default spectator HUD over the player fixture and a recording's timeline, following an ego of
// team 2.
TEST(SceneViewerSmokeTest, SpectatorHudForATeamTwoEgoWithRowsAndPlaybackWritesAShot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_spectator_hud";
    std::filesystem::remove_all(out_dir);
    int const status =
        runSceneViewer({"--out", out_dir, "--spectator-hud", "--ego-team", "2", "--spectator-rows",
                        "8", "--playback", "60/300", "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);
    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);
}

// The player HUD as a follow of the ego.
TEST(SceneViewerSmokeTest, PovHudOverTheDefaultLayoutWritesAShot) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_pov_hud";
    std::filesystem::remove_all(out_dir);
    int const status =
        runSceneViewer({"--out", out_dir, "--hud", "default", "--pov-hud", "--at", "0"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);
    std::string const shot = out_dir + "/0.png";
    ASSERT_TRUE(std::filesystem::exists(shot)) << shot << " was not written";
    EXPECT_GT(std::filesystem::file_size(shot), 0u);
}

// Writes a --hud file of the 64 element lines with only the first two set and returns its path.
std::string writeTwoElementHud(std::string const& name, std::string const& first,
                               std::string const& second) {
    std::string path = testing::TempDir() + "/" + name + ".hud.cfg";
    std::ofstream file(path, std::ios::trunc);
    file << "hud_element_1 = " << first << "\nhud_element_2 = " << second << "\n";
    for (int i = 3; i <= 64; ++i) file << "hud_element_" << i << " = \n";
    return path;
}

// Under --pov-hud with a team-2 ego, a `when=follow mirror=follow` panel on the left draws as the
// plain panel on the right does; without --pov-hud it does not draw. A second, plain panel is in
// every layout, so none of them is an empty layout.
TEST(SceneViewerSmokeTest, FollowKeysResolveForTheEgosTeamOnlyUnderPovHud) {
    std::string const plain = "type=panel name=plain anchor=top offset=0,8 size=40,20 bg=#FFFFFFFF";
    std::string const follow_hud = writeTwoElementHud(
        "scene_viewer_smoke_follow", plain,
        "type=panel name=pov when=follow mirror=follow anchor=left offset=44,0 size=300,60 "
        "bg=#FFFFFFFF");
    std::string const right_hud = writeTwoElementHud(
        "scene_viewer_smoke_right", plain,
        "type=panel name=pov anchor=right offset=-44,0 size=300,60 bg=#FFFFFFFF");

    std::array<std::vector<std::string>, 3> const runs = {
        std::vector<std::string>{"--hud", follow_hud, "--pov-hud"},
        std::vector<std::string>{"--hud", right_hud, "--pov-hud"},
        std::vector<std::string>{"--hud", follow_hud}};
    std::array<std::string, 3> pictures;
    for (std::size_t i = 0; i < runs.size(); ++i) {
        std::string const out_dir =
            testing::TempDir() + "/scene_viewer_smoke_follow_" + std::to_string(i);
        std::filesystem::remove_all(out_dir);
        std::vector<std::string> args{"--out", out_dir, "--ego-team", "2", "--at", "0"};
        args.insert(args.end(), runs.at(i).begin(), runs.at(i).end());
        int const status = runSceneViewer(args);
        if (status == 3) {
            GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                            "no-device path)";
        }
        ASSERT_EQ(status, 0) << "run " << i;
        pictures.at(i) = fileText(out_dir + "/0.png");
        ASSERT_FALSE(pictures.at(i).empty()) << "run " << i;
    }
    EXPECT_TRUE(pictures[0] == pictures[1]) << "the follow panel is not mirrored for team 2";
    EXPECT_FALSE(pictures[0] == pictures[2]) << "the follow panel draws without --pov-hud";
}

// A match flag without --match is a parse error, caught before SDL init: never skipped.
TEST(SceneViewerSmokeTest, MatchModeWithoutMatchExitsWithArgumentError) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_match_mode_alone";
    EXPECT_EQ(runSceneViewer({"--out", out_dir, "--match-mode", "shootout", "--at", "0"}), 2);
}

// --bench-frames parses through the real binary: on a GPU machine the run exits 0 and writes its
// capture under <out>/bench/; without one it exits 3 like every other rendering case and skips.
TEST(SceneViewerSmokeTest, BenchFramesWritesTheBenchCapture) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_bench";
    std::filesystem::remove_all(out_dir);
    int const status =
        runSceneViewer({"--out", out_dir, "--bench-frames", "5", "--map", "flat", "--at", "100"});
    if (status == 3) {
        GTEST_SKIP() << "no GPU/display available here: scene_viewer exited 3 (its documented "
                        "no-device path)";
    }
    ASSERT_EQ(status, 0);
    EXPECT_TRUE(std::filesystem::exists(out_dir + "/bench/summary.json"));
    EXPECT_TRUE(std::filesystem::exists(out_dir + "/bench/trace.json"));
}

// A bad --bench-frames is a parse error before SDL starts: never skipped.
TEST(SceneViewerSmokeTest, InvalidBenchFramesExitsWithArgumentError) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_bench_bad";
    EXPECT_EQ(runSceneViewer({"--out", out_dir, "--bench-frames", "0", "--at", "0"}), 2);
}

// ---- scene_trace --expect ----------------------------------------------------------------------

namespace {

std::string sceneTraceBinaryPath() {
    if (runfiles() == nullptr) return {};
    return runfiles()->Rlocation("unbound/tools/scene_viewer/scene_trace");
}

// Writes `text` to a fresh file in the test's temp dir and returns its path.
std::string writeExpectFile(std::string const& name, std::string const& text) {
    std::string const path = testing::TempDir() + "/" + name;
    std::ofstream(path, std::ios::binary) << text;
    return path;
}

// The stderr lines that start with `prefix`.
std::vector<std::string> linesStartingWith(std::string const& text, std::string const& prefix) {
    std::vector<std::string> lines;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.rfind(prefix, 0) == 0) lines.push_back(line);
    }
    return lines;
}

struct ExpectRun {
    int status = -1;
    std::string out;
    std::string err;
};

ExpectRun runSceneTraceExpect(std::string const& name, std::vector<std::string> extra) {
    std::vector<std::string> args{
        "--out", testing::TempDir() + "/" + name, "--map", "flat", "--until", "100"};
    args.insert(args.end(), extra.begin(), extra.end());
    std::string const out = testing::TempDir() + "/" + name + ".out";
    std::string const err = testing::TempDir() + "/" + name + ".err";
    ExpectRun run;
    run.status = runRedirected(sceneTraceBinaryPath(), args, out, err);
    run.out = fileText(out);
    run.err = fileText(err);
    return run;
}

std::string const k_two_passing =
    "#!/usr/bin/env bash\n"
    "# expect: count(death during start..end) == 0\n"
    "# expect: agent0.x@start == agent0.x@start\n";

}  // namespace

TEST(SceneTraceExpectSmokeTest, APassingFileExitsZeroWithOnePassLinePerExpectation) {
    std::string const path = writeExpectFile("expect_pass.sh", k_two_passing);
    ExpectRun const run = runSceneTraceExpect("expect_pass", {"--expect", path});
    EXPECT_EQ(run.status, 0) << run.err;
    EXPECT_EQ(linesStartingWith(run.err, "scene_trace: " + path + ":").size(), 2u) << run.err;
    EXPECT_EQ(linesStartingWith(run.err, "scene_trace: " + path + ":2: pass: ").size(), 1u);
    EXPECT_EQ(linesStartingWith(run.err, "scene_trace: " + path + ":3: pass: ").size(), 1u);
    EXPECT_TRUE(run.out.empty()) << run.out;
}

TEST(SceneTraceExpectSmokeTest, AFailingExpectationExitsSixWithAFailLine) {
    std::string const path = writeExpectFile(
        "expect_fail.sh", k_two_passing + "# expect: count(death during start..end) == 5\n");
    ExpectRun const run = runSceneTraceExpect("expect_fail", {"--expect", path});
    EXPECT_EQ(run.status, 6) << run.err;
    EXPECT_EQ(linesStartingWith(run.err, "scene_trace: " + path + ":4: FAIL: ").size(), 1u)
        << run.err;
}

TEST(SceneTraceExpectSmokeTest, AParseErrorExitsTwoNamingPathAndLine) {
    std::string const path =
        writeExpectFile("expect_parse.sh", k_two_passing + "# expect: robot0.z@10 == 1\n");
    ExpectRun const run = runSceneTraceExpect("expect_parse", {"--expect", path});
    EXPECT_EQ(run.status, 2);
    EXPECT_NE(run.err.find(path + ":4"), std::string::npos) << run.err;
}

TEST(SceneTraceExpectSmokeTest, AnUnreadableExpectFileExitsTwo) {
    ExpectRun const run = runSceneTraceExpect(
        "expect_missing", {"--expect", testing::TempDir() + "/no_such_expect_file.sh"});
    EXPECT_EQ(run.status, 2);
}

TEST(SceneTraceExpectSmokeTest, AnErrorVerdictExitsTwo) {
    std::string const path =
        writeExpectFile("expect_error.sh", k_two_passing + "# expect: agent0.x@60000 == 0\n");
    ExpectRun const run = runSceneTraceExpect("expect_error", {"--expect", path});
    EXPECT_EQ(run.status, 2);
    EXPECT_EQ(linesStartingWith(run.err, "scene_trace: " + path + ":4: ERROR: ").size(), 1u)
        << run.err;
}

TEST(SceneTraceExpectSmokeTest, ATaggedRunEvaluatesUntaggedAndItsTagOnly) {
    std::string const path =
        writeExpectFile("expect_tag.sh", k_two_passing +
                                             "# expect[a]: count(death during start..end) == 0\n"
                                             "# expect[b]: count(death during start..end) == 9\n");
    ExpectRun const run =
        runSceneTraceExpect("expect_tag", {"--expect-tag", "a", "--expect", path});
    EXPECT_EQ(run.status, 0) << run.err;
    EXPECT_EQ(linesStartingWith(run.err, "scene_trace: " + path + ":").size(), 3u) << run.err;
    EXPECT_EQ(linesStartingWith(run.err, "scene_trace: " + path + ":4: pass: ").size(), 1u);
    EXPECT_TRUE(linesStartingWith(run.err, "scene_trace: " + path + ":5:").empty());
}

TEST(SceneTraceExpectSmokeTest, ExpectWithStdoutTraceKeepsTraceAndReportApart) {
    std::string const path = writeExpectFile("expect_stdout.sh", k_two_passing);
    ExpectRun const run = runSceneTraceExpect("expect_stdout", {"--expect", path, "--trace", "-"});
    EXPECT_EQ(run.status, 0) << run.err;
    EXPECT_EQ(run.out.rfind("tick ", 0), 0u) << run.out.substr(0, 200);
    EXPECT_EQ(run.out.find("scene_trace:"), std::string::npos);
    EXPECT_EQ(linesStartingWith(run.err, "scene_trace: " + path + ":").size(), 2u) << run.err;
    EXPECT_EQ(run.err.find("\ntick "), std::string::npos);
}

TEST(SceneViewerSmokeTest, ExpectIsAnArgumentErrorForSceneViewer) {
    std::string const path = writeExpectFile("expect_viewer.sh", k_two_passing);
    EXPECT_EQ(runRedirected(
                  sceneViewerBinaryPath(),
                  {"--out", testing::TempDir() + "/expect_viewer", "--expect", path, "--at", "0"},
                  "/dev/null", "/dev/null"),
              2);
}
