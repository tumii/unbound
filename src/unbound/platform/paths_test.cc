/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/platform/paths.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "src/unbound/platform/process.hpp"

namespace {

// A scratch tree under the test's own tmpdir, removed on destruction.
class TempTree {
   public:
    explicit TempTree(std::string const& name) {
        char const* base = std::getenv("TEST_TMPDIR");
        m_root = std::filesystem::path(base != nullptr ? base : ".") / name;
        std::filesystem::remove_all(m_root);
        std::filesystem::create_directories(m_root);
    }
    ~TempTree() { std::filesystem::remove_all(m_root); }
    TempTree(TempTree const&) = delete;
    TempTree& operator=(TempTree const&) = delete;

    [[nodiscard]] std::string root() const { return m_root.string(); }

    void writeFile(std::string const& relative) const {
        std::filesystem::path const path = m_root / relative;
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path) << "x";
    }

   private:
    std::filesystem::path m_root;
};

TEST(PathsTest, EarlierRootWinsOverLaterOne) {
    TempTree const first("first");
    TempTree const second("second");
    first.writeFile("maps/shared.map.ubd");
    second.writeFile("maps/shared.map.ubd");

    EXPECT_EQ(unbound::platform::resolveUnder({first.root(), second.root()}, "maps/shared.map.ubd"),
              (std::filesystem::path(first.root()) / "maps/shared.map.ubd").string());
}

TEST(PathsTest, FallsThroughToALaterRootWhenTheFirstLacksIt) {
    TempTree const first("first");
    TempTree const second("second");
    second.writeFile("maps/only_later.map.ubd");

    EXPECT_EQ(
        unbound::platform::resolveUnder({first.root(), second.root()}, "maps/only_later.map.ubd"),
        (std::filesystem::path(second.root()) / "maps/only_later.map.ubd").string());
}

TEST(PathsTest, ResolvesDirectoriesTheSameWayAsFiles) {
    TempTree const tree("dirs");
    tree.writeFile("configs/active.cfg");

    EXPECT_EQ(unbound::platform::resolveUnder({tree.root()}, "configs"),
              (std::filesystem::path(tree.root()) / "configs").string());
}

// A caller that CREATES the path (first-run config seeding) must land in the
// working directory, not under some root that happens not to exist.
TEST(PathsTest, UnmatchedPathIsReturnedUnchanged) {
    TempTree const tree("empty");
    EXPECT_EQ(unbound::platform::resolveUnder({tree.root()}, "configs"), "configs");
}

TEST(PathsTest, AbsolutePathIsNeverSearched) {
    TempTree const tree("absolute");
    tree.writeFile("maps/decoy.map.ubd");
    EXPECT_EQ(unbound::platform::resolveUnder({tree.root()}, "/opt/unbound/maps/decoy.map.ubd"),
              "/opt/unbound/maps/decoy.map.ubd");
}

// The shipped order: beside the executable, then the bazel runfiles tree,
// then the working directory (which is what keeps a repo-root `./play`
// finding a checked-in maps/ when nothing was baked, without a stale
// hand-copied maps/*.map.ubd ever shadowing a fresh runfiles bake).
TEST(PathsTest, SearchRootsPutTheExecutableDirAndRunfilesAheadOfTheWorkingDir) {
    std::vector<std::string> const roots = unbound::platform::runtimeSearchRoots();
    ASSERT_GE(roots.size(), 3u);
    EXPECT_EQ(roots[0], unbound::platform::executableDir());
    EXPECT_FALSE(roots[1].empty());
    EXPECT_EQ(roots[2], ".");
}

// `bazel test` always sets $RUNFILES_DIR for the test binary itself, so this
// is the path exercised on every CI run; the direct-invocation fallback below
// covers the branch bazel does not exercise for us.
TEST(PathsTest, RunfilesRootHonoursRunfilesDirEnvWhenSet) {
    char const* const env = std::getenv("RUNFILES_DIR");
    ASSERT_NE(env, nullptr) << "bazel test is expected to set RUNFILES_DIR";
    std::vector<std::string> const roots = unbound::platform::runtimeSearchRoots();
    ASSERT_GE(roots.size(), 3u);
    EXPECT_EQ(roots[1], (std::filesystem::path(env) / "_main").string());
}

// With $RUNFILES_DIR unset, the runfiles root falls back to a path derived
// from the executable itself -- the layout of a directly-invoked binary
// (e.g. via the `./play` symlink) rather than one launched by `bazel test`.
TEST(PathsTest, RunfilesRootFallsBackToExecutablePathWhenEnvUnset) {
    std::string const saved =
        std::getenv("RUNFILES_DIR") != nullptr ? std::getenv("RUNFILES_DIR") : "";
    unsetenv("RUNFILES_DIR");
    std::vector<std::string> const roots = unbound::platform::runtimeSearchRoots();
    setenv("RUNFILES_DIR", saved.c_str(), 1);
    ASSERT_GE(roots.size(), 3u);
    EXPECT_EQ(roots[1], unbound::platform::executablePath() + ".runfiles/_main");
}

TEST(PathsTest, ExecutableDirIsTheDirectoryOfAnExistingExecutable) {
    std::string const exe = unbound::platform::executablePath();
    ASSERT_FALSE(exe.empty());
    EXPECT_TRUE(std::filesystem::exists(exe));
    EXPECT_EQ(unbound::platform::executableDir(),
              std::filesystem::path(exe).parent_path().string());
}

}  // namespace
