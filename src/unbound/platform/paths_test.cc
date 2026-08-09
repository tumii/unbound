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
    first.writeFile("maps/shared.fpsmap");
    second.writeFile("maps/shared.fpsmap");

    EXPECT_EQ(unbound::platform::resolveUnder({first.root(), second.root()}, "maps/shared.fpsmap"),
              (std::filesystem::path(first.root()) / "maps/shared.fpsmap").string());
}

TEST(PathsTest, FallsThroughToALaterRootWhenTheFirstLacksIt) {
    TempTree const first("first");
    TempTree const second("second");
    second.writeFile("maps/only_later.fpsmap");

    EXPECT_EQ(
        unbound::platform::resolveUnder({first.root(), second.root()}, "maps/only_later.fpsmap"),
        (std::filesystem::path(second.root()) / "maps/only_later.fpsmap").string());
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
    tree.writeFile("maps/decoy.fpsmap");
    EXPECT_EQ(unbound::platform::resolveUnder({tree.root()}, "/opt/unbound/maps/decoy.fpsmap"),
              "/opt/unbound/maps/decoy.fpsmap");
}

// The shipped order: beside the executable first, then the working directory
// (which is what keeps a repo-root `./play` finding the checked-in maps/).
TEST(PathsTest, SearchRootsPutTheExecutableDirAheadOfTheWorkingDir) {
    std::vector<std::string> const roots = unbound::platform::runtimeSearchRoots();
    ASSERT_GE(roots.size(), 2u);
    EXPECT_EQ(roots[0], unbound::platform::executableDir());
    EXPECT_EQ(roots[1], ".");
}

TEST(PathsTest, ExecutableDirIsTheDirectoryOfAnExistingExecutable) {
    std::string const exe = unbound::platform::executablePath();
    ASSERT_FALSE(exe.empty());
    EXPECT_TRUE(std::filesystem::exists(exe));
    EXPECT_EQ(unbound::platform::executableDir(),
              std::filesystem::path(exe).parent_path().string());
}

}  // namespace
