#include "src/unbound/world/map_catalog.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace unbound {
namespace {

std::string tempRoot() {
    char const* tmp = std::getenv("TEST_TMPDIR");
    if (tmp == nullptr) tmp = std::getenv("TMPDIR");
    return std::string(tmp != nullptr ? tmp : "/tmp") + "/map_catalog_test";
}

// A fresh scratch directory, removed at the end of the test binary's own
// setup/teardown so a parallel run of this same test never collides with
// itself.
class TempMapDir : public ::testing::Test {
   protected:
    void SetUp() override {
        std::error_code ec;
        std::filesystem::remove_all(dir(), ec);
        std::filesystem::create_directories(dir());
    }
    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(dir(), ec);
    }
    std::string dir() const { return tempRoot(); }
    void touchFile(std::string const& name) const { std::ofstream(dir() + "/" + name) << "x"; }
    void touchDir(std::string const& name) const {
        std::filesystem::create_directories(dir() + "/" + name);
    }
};

TEST_F(TempMapDir, DiscoversRegularFpsmapFilesSortedAndDeduplicated) {
    touchFile("b.fpsmap");
    touchFile("a.fpsmap");
    touchFile("a.fpsmap");  // same stem again -- must not appear twice
    touchFile("c.txt");     // wrong extension -- skipped
    touchDir("d.fpsmap");   // a directory, not a regular file -- skipped

    EXPECT_EQ(discoverMapNames(dir()), (std::vector<std::string>{"a", "b"}));
}

TEST_F(TempMapDir, MissingDirectoryYieldsAnEmptyList) {
    EXPECT_TRUE(discoverMapNames(dir() + "/does_not_exist").empty());
}

}  // namespace
}  // namespace unbound
