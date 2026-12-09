/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/file_kinds.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

// mapFilePath's classes (empty, stem, suffixed path, suffix alone, other suffixes) and its
// idempotence; mapStemOfPath's classes and the stem round trip. Expectations are built from
// k_map_file_suffix, never from the literal suffix.

namespace unbound {
namespace {

std::string suffix() { return std::string(k_map_file_suffix); }

std::string catalogue(std::string const& stem) { return "maps/" + stem + suffix(); }

// -- mapFilePath ---------------------------------------------------------------

TEST(MapFilePathTest, EmptyGivesEmpty) { EXPECT_EQ(mapFilePath(""), ""); }

TEST(MapFilePathTest, ABareStemNamesTheCatalogueFile) {
    EXPECT_EQ(mapFilePath("ubd_drop"), catalogue("ubd_drop"));
}

TEST(MapFilePathTest, ARelativePathWithTheSuffixIsUnchanged) {
    std::string const path = "maps/ubd_drop" + suffix();
    EXPECT_EQ(mapFilePath(path), path);
}

TEST(MapFilePathTest, AnAbsolutePathWithTheSuffixIsUnchanged) {
    std::string const path = "/x/y" + suffix();
    EXPECT_EQ(mapFilePath(path), path);
}

TEST(MapFilePathTest, TheSuffixAloneIsUnchanged) { EXPECT_EQ(mapFilePath(suffix()), suffix()); }

TEST(MapFilePathTest, AnOldSuffixIsNoSpecialCase) {
    EXPECT_EQ(mapFilePath("maps/x.ubdmap"), catalogue("maps/x.ubdmap"));
}

TEST(MapFilePathTest, TheSuffixInTheMiddleIsAStem) {
    std::string const value = "a" + suffix() + "x";
    EXPECT_EQ(mapFilePath(value), catalogue(value));
}

std::vector<std::string> classInputs() {
    return {"",
            "ubd_drop",
            "maps/ubd_drop" + suffix(),
            "/x/y" + suffix(),
            suffix(),
            "maps/x.ubdmap",
            "a" + suffix() + "x",
            "maps\\x" + suffix(),
            "x" + suffix() + suffix()};
}

TEST(MapFilePathTest, IsIdempotent) {
    for (std::string const& v : classInputs()) {
        std::string const once = mapFilePath(v);
        EXPECT_EQ(mapFilePath(once), once) << v;
    }
}

// -- mapStemOfPath -------------------------------------------------------------

TEST(MapStemOfPathTest, ASlashDirectoryIsCut) {
    EXPECT_EQ(mapStemOfPath("maps/ubd_cave" + suffix()), "ubd_cave");
}

TEST(MapStemOfPathTest, ABackslashDirectoryIsCut) {
    EXPECT_EQ(mapStemOfPath("maps\\ubd_drop" + suffix()), "ubd_drop");
}

TEST(MapStemOfPathTest, AnAbsolutePathKeepsOnlyTheLastName) {
    EXPECT_EQ(mapStemOfPath("/abs/dir/x" + suffix()), "x");
}

TEST(MapStemOfPathTest, ABareStemIsUnchanged) { EXPECT_EQ(mapStemOfPath("ubd_drop"), "ubd_drop"); }

TEST(MapStemOfPathTest, EmptyGivesEmpty) { EXPECT_EQ(mapStemOfPath(""), ""); }

TEST(MapStemOfPathTest, TheSuffixAloneGivesEmpty) { EXPECT_EQ(mapStemOfPath(suffix()), ""); }

TEST(MapStemOfPathTest, TheSuffixInTheMiddleIsKept) {
    std::string const value = "a" + suffix() + "x";
    EXPECT_EQ(mapStemOfPath(value), value);
}

TEST(MapStemOfPathTest, AnOldSuffixIsKept) {
    EXPECT_EQ(mapStemOfPath("x.ubdmap"), "x.ubdmap");
    EXPECT_EQ(mapStemOfPath("maps/x.ubdmap"), "x.ubdmap");
}

TEST(MapStemOfPathTest, OnlyOneTrailingSuffixIsRemoved) {
    EXPECT_EQ(mapStemOfPath("x" + suffix() + suffix()), "x" + suffix());
}

TEST(MapStemOfPathTest, IsTheStemMapFilePathWasGiven) {
    for (std::string const s : {"ubd_drop", "raindance_t2", "a", "ubdev_rock_garden", "x_1_2"}) {
        EXPECT_EQ(mapStemOfPath(mapFilePath(s)), s);
    }
}

}  // namespace
}  // namespace unbound
