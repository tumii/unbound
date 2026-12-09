/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/map_catalog.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "unbound/common/file_kinds.hpp"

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

TEST_F(TempMapDir, DiscoversRegularUbdmapFilesSortedAndDeduplicated) {
    touchFile("b.map.ubd");
    touchFile("a.map.ubd");
    std::string const duplicate_stem_file = "a.map.ubd";
    std::string const wrong_extension_file = "c.txt";
    std::string const directory_not_a_regular_file = "d.map.ubd";
    touchFile(duplicate_stem_file);
    touchFile(wrong_extension_file);
    touchDir(directory_not_a_regular_file);

    EXPECT_EQ(discoverMapNames(dir()), (std::vector<std::string>{"a", "b"}));
}

TEST_F(TempMapDir, OnlyRegularFilesEndingInTheMapSuffixWithAStemAreListed) {
    std::string const sfx(k_map_file_suffix);
    touchFile("a" + sfx);
    touchFile("b.ubdmap");
    touchFile(sfx);
    touchDir("c" + sfx);
    touchFile("d" + sfx + ".bak");

    EXPECT_EQ(discoverMapNames(dir()), (std::vector<std::string>{"a"}));
}

TEST_F(TempMapDir, MissingDirectoryYieldsAnEmptyList) {
    EXPECT_TRUE(discoverMapNames(dir() + "/does_not_exist").empty());
}

using Names = std::vector<std::string>;

// --- parseInternalMapList -------------------------------------------------------------------

TEST(ParseInternalMapListTest, EmptyTextGivesNoStems) {
    EXPECT_TRUE(parseInternalMapList("").empty());
}

TEST(ParseInternalMapListTest, ASingleStemWithoutATrailingNewlineIsRead) {
    EXPECT_EQ(parseInternalMapList("testbed"), (Names{"testbed"}));
}

TEST(ParseInternalMapListTest, CommentOnlyLinesGiveNoStems) {
    EXPECT_TRUE(parseInternalMapList("# header\n  # indented\n#\n").empty());
}

TEST(ParseInternalMapListTest, ATrailingCommentIsStripped) {
    EXPECT_EQ(parseInternalMapList("cave # stress map\ntutorial#x\n"), (Names{"cave", "tutorial"}));
}

TEST(ParseInternalMapListTest, LeadingAndTrailingSpacesAndTabsAreTrimmed) {
    EXPECT_EQ(parseInternalMapList(" \tcave\t \n\t testbed  \n"), (Names{"cave", "testbed"}));
}

TEST(ParseInternalMapListTest, CrlfLineEndsLeaveNoCarriageReturn) {
    EXPECT_EQ(parseInternalMapList("cave\r\ntestbed\r\n"), (Names{"cave", "testbed"}));
}

TEST(ParseInternalMapListTest, BlankLinesAreSkipped) {
    EXPECT_EQ(parseInternalMapList("\n\ncave\n \t\n\ntestbed\n\n"), (Names{"cave", "testbed"}));
}

TEST(ParseInternalMapListTest, DuplicatesKeepTheFirstPosition) {
    EXPECT_EQ(parseInternalMapList("b\na\nb\nc\na\n"), (Names{"b", "a", "c"}));
}

TEST(ParseInternalMapListTest, AnInnerSpaceIsKeptWhole) {
    EXPECT_EQ(parseInternalMapList("  my map  # note\n"), (Names{"my map"}));
}

// --- makeMapCatalog -------------------------------------------------------------------------

bool isSubsequence(Names const& sub, Names const& seq) {
    std::size_t i = 0;
    for (std::string const& s : seq) {
        if (i < sub.size() && sub[i] == s) ++i;
    }
    return i == sub.size();
}

TEST(MakeMapCatalogTest, AllIsSortedAndUnique) {
    Names const internal;
    MapCatalog const c = makeMapCatalog({"c", "a", "b", "a", "c"}, internal);
    EXPECT_EQ(c.all, (Names{"a", "b", "c"}));
}

TEST(MakeMapCatalogTest, ListedIsAllWithoutTheInternalNames) {
    Names const internal{"b", "d"};
    MapCatalog const c = makeMapCatalog({"d", "a", "c", "b"}, internal);
    EXPECT_EQ(c.all, (Names{"a", "b", "c", "d"}));
    EXPECT_EQ(c.listed, (Names{"a", "c"}));
    EXPECT_TRUE(isSubsequence(c.listed, c.all));
}

TEST(MakeMapCatalogTest, AnInternalNameThatIsNoMapChangesNothing) {
    Names const none;
    Names const stray{"zzz", "A"};
    MapCatalog const base = makeMapCatalog({"b", "a"}, none);
    MapCatalog const c = makeMapCatalog({"b", "a"}, stray);
    EXPECT_EQ(c.all, base.all);
    EXPECT_EQ(c.listed, base.listed);
}

TEST(MakeMapCatalogTest, AnEmptyInternalListListsEverything) {
    Names const none;
    MapCatalog const c = makeMapCatalog({"b", "a", "b"}, none);
    EXPECT_EQ(c.listed, c.all);
}

TEST(MakeMapCatalogTest, EveryNameInternalListsNothing) {
    Names const internal{"a", "b"};
    MapCatalog const c = makeMapCatalog({"b", "a"}, internal);
    EXPECT_TRUE(c.listed.empty());
    EXPECT_EQ(c.all, (Names{"a", "b"}));
}

// --- discoverMapCatalog ---------------------------------------------------------------------

TEST_F(TempMapDir, CatalogueTakesTheManifestsStemsOutOfTheListedMaps) {
    touchFile("a.map.ubd");
    touchFile("b.map.ubd");
    touchFile("c.map.ubd");
    std::ofstream(dir() + "/" + std::string(k_internal_maps_file_name)) << "# internal\nb\n";
    MapCatalog const c = discoverMapCatalog(dir());
    EXPECT_EQ(c.all, (Names{"a", "b", "c"}));
    EXPECT_EQ(c.listed, (Names{"a", "c"}));
}

TEST_F(TempMapDir, WithoutAManifestEveryMapIsListed) {
    touchFile("a.map.ubd");
    touchFile("b.map.ubd");
    MapCatalog const c = discoverMapCatalog(dir());
    EXPECT_EQ(c.all, (Names{"a", "b"}));
    EXPECT_EQ(c.listed, c.all);
}

TEST_F(TempMapDir, AManifestThatIsADirectoryCountsAsMissing) {
    touchFile("a.map.ubd");
    touchDir(std::string(k_internal_maps_file_name));
    MapCatalog const c = discoverMapCatalog(dir());
    EXPECT_EQ(c.all, (Names{"a"}));
    EXPECT_EQ(c.listed, c.all);
}

TEST_F(TempMapDir, AMissingMapsDirectoryGivesAnEmptyCatalogue) {
    MapCatalog const c = discoverMapCatalog(dir() + "/does_not_exist");
    EXPECT_TRUE(c.all.empty());
    EXPECT_TRUE(c.listed.empty());
}

// --- the shipped manifest -------------------------------------------------------------------

TEST_F(TempMapDir, TheCatalogueKnowsEachReadableMapsFlagModes) {
    GameMap two_flag;
    two_flag.flag_modes = MapFlagModes{.one_flag = false, .two_flag = true};
    saveMap(two_flag, dir() + "/ctf" + std::string(k_map_file_suffix));
    saveMap(GameMap{}, dir() + "/plain" + std::string(k_map_file_suffix));
    touchFile("broken" + std::string(k_map_file_suffix));

    MapCatalog const catalog = discoverMapCatalog(dir());
    EXPECT_EQ(catalog.all, (Names{"broken", "ctf", "plain"}));
    ASSERT_TRUE(catalog.flag_modes.contains("ctf"));
    EXPECT_EQ(catalog.flag_modes.at("ctf"), two_flag.flag_modes);
    ASSERT_TRUE(catalog.flag_modes.contains("plain"));
    EXPECT_EQ(catalog.flag_modes.at("plain"), MapFlagModes{});
    EXPECT_FALSE(catalog.flag_modes.contains("broken")) << "an unreadable head is unknown";
}

TEST(ShippedInternalMapsTest, EveryManifestStemNamesABakedMap) {
    std::ifstream in("maps/" + std::string(k_internal_maps_file_name));
    ASSERT_TRUE(in) << "maps/internal_maps.txt is not in the runfiles";
    std::stringstream text;
    text << in.rdbuf();
    Names const baked = discoverMapNames("maps");
    ASSERT_FALSE(baked.empty());
    for (std::string const& stem : parseInternalMapList(text.str())) {
        EXPECT_TRUE(std::find(baked.begin(), baked.end(), stem) != baked.end())
            << stem << " names no baked map";
    }
}

TEST(ShippedInternalMapsTest, ListedCatalogueHasNoDevMapAndNoTutorial) {
    MapCatalog const catalog = discoverMapCatalog("maps");
    ASSERT_FALSE(catalog.listed.empty());
    for (std::string const& stem : catalog.listed) {
        EXPECT_FALSE(stem.starts_with("ubdev_")) << stem << " is a dev map but listed";
        EXPECT_NE(stem, "ubd_tutorial");
    }
}

}  // namespace
}  // namespace unbound
