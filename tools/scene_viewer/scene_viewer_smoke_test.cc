// End-to-end smoke test for //tools/scene_viewer:scene_viewer (PLAN-weapon-models.md's
// Phase A Test contract): the binary is spawned directly (no shell), matching
// tools/shaders:embed_test's pattern. This sandbox has no GPU/display, so the
// binary's own documented "no device" exit code (3) is expected here and the
// test skips rather than fails -- see the binary's documented exit-code
// contract (0 success, 2 bad argument, 3 GPU/window failure) in
// PLAN-weapon-models.md's Phase A design section.

#include <spawn.h>
#include <sys/wait.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "tools/cpp/runfiles/runfiles.h"

extern char** environ;

namespace {

using bazel::tools::cpp::runfiles::Runfiles;

std::string sceneViewerBinaryPath() {
    std::string error;
    static std::unique_ptr<Runfiles> const k_runfiles(Runfiles::CreateForTest(&error));
    if (k_runfiles == nullptr) {
        ADD_FAILURE() << "Runfiles::CreateForTest failed: " << error;
        return {};
    }
    std::string const path = k_runfiles->Rlocation("unbound/tools/scene_viewer/scene_viewer");
    if (path.empty()) {
        ADD_FAILURE() << "could not resolve runfile for //tools/scene_viewer:scene_viewer";
    }
    return path;
}

// Runs //tools/scene_viewer:scene_viewer with `args` and returns its exit code.
int runSceneViewer(std::vector<std::string> const& args) {
    std::string const binary = sceneViewerBinaryPath();

    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(binary.c_str()));
    for (auto const& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    pid_t pid = 0;
    int const spawn_rc = posix_spawn(&pid, binary.c_str(), nullptr, nullptr, argv.data(), environ);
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

// Acceptance criteria A: "two runs of the same script produce byte-identical
// PNGs" -- the determinism the fixed `--at` times and tick stepping (no wall
// clock in the scene) are supposed to buy. Same GPU-less skip as above.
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

// A bad argument exits 2 and names the offending flag -- this path needs no
// GPU/window, so it runs (and must pass) even in this sandbox.
TEST(SceneViewerSmokeTest, UnknownCameraExitsWithArgumentError) {
    std::string const out_dir = testing::TempDir() + "/scene_viewer_smoke_badarg";
    EXPECT_EQ(runSceneViewer({"--out", out_dir, "--camera", "sideways"}), 2);
}
