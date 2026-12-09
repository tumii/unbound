/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/build_stamp_text.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

#include "unbound/common/file_kinds.hpp"

// buildStampLine: `<version>_<commit>_<os>`, all passed through unchanged. buildStampMapLine: the
// map-stem rule (path separators, ".map.ubd", one leading "ubdev_" or "ubd_" stripped, never cut)
// and the four join cases of stem and mode.

namespace unbound::app {
namespace {

TEST(BuildStampLineTest, JoinsVersionCommitAndOs) {
    EXPECT_EQ(buildStampLine("2650A", "4e086536", "lnx"), "2650A_4e086536_lnx");
    EXPECT_EQ(buildStampLine("2650A", "unknown", "win"), "2650A_unknown_win");
}

TEST(BuildStampLineTest, EmptyPartsAndLongCommitPassThrough) {
    EXPECT_EQ(buildStampLine("", "", ""), "__");
    EXPECT_EQ(buildStampLine("2650A", "0123456789abcdef", "win"), "2650A_0123456789abcdef_win");
}

TEST(BuildStampMapLineTest, DetailExamples) {
    EXPECT_EQ(buildStampMapLine("maps/raindance_t2.map.ubd", "ctf"), "raindance_t2_ctf");
    EXPECT_EQ(buildStampMapLine("maps\\ubd_drop.map.ubd", ""), "drop");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_rock_garden.map.ubd", "roam"), "rock_garden_roam");
    EXPECT_EQ(buildStampMapLine("maps/dangerous_crossing_t1.map.ubd", "duel"),
              "dangerous_crossing_t1_duel");
    EXPECT_EQ(buildStampMapLine("maps/ubd_.map.ubd", ""), "");
    EXPECT_EQ(buildStampMapLine("", "tdm"), "tdm");
    EXPECT_EQ(buildStampMapLine("a.map.ubdx", ""), "a.map.ubdx");
}

TEST(BuildStampMapLineTest, StemIsAfterTheLastSeparator) {
    EXPECT_EQ(buildStampMapLine("a/b/ubd_drop.map.ubd", "m"), "drop_m");
    EXPECT_EQ(buildStampMapLine("a\\b\\ubd_drop.map.ubd", "m"), "drop_m");
    EXPECT_EQ(buildStampMapLine("a\\b/drop", "m"), "drop_m");
    EXPECT_EQ(buildStampMapLine("a/b\\drop", "m"), "drop_m");
    EXPECT_EQ(buildStampMapLine("drop", "m"), "drop_m");
}

TEST(BuildStampMapLineTest, ExtensionAloneIsAnEmptyStem) {
    EXPECT_EQ(buildStampMapLine(".map.ubd", "m"), "m");
    EXPECT_EQ(buildStampMapLine("maps/.map.ubd", ""), "");
}

TEST(BuildStampMapLineTest, PrefixRules) {
    EXPECT_EQ(buildStampMapLine("maps/ubd_drop.map.ubd", "tdm"), "drop_tdm");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_testbed.map.ubd", "roam"), "testbed_roam");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_ubd_a.map.ubd", ""), "ubd_a");
    EXPECT_EQ(buildStampMapLine("maps/xubd_a.map.ubd", "m"), "xubd_a_m");
    EXPECT_EQ(buildStampMapLine("maps/ubdev.map.ubd", ""), "ubdev");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_.map.ubd", "m"), "m");
}

TEST(BuildStampMapLineTest, StemIsNeverCut) {
    EXPECT_EQ(buildStampMapLine("maps/abcdefgh.map.ubd", ""), "abcdefgh");
    EXPECT_EQ(buildStampMapLine("maps/abcdefghi.map.ubd", ""), "abcdefghi");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_rock_garden.map.ubd", ""), "rock_garden");
    EXPECT_EQ(buildStampMapLine("maps/dangerous_crossing_ta.map.ubd", "ctf"),
              "dangerous_crossing_ta_ctf");
}

TEST(BuildStampMapLineTest, FourJoinCasesOfStemAndMode) {
    EXPECT_EQ(buildStampMapLine("drop", "tdm"), "drop_tdm");
    EXPECT_EQ(buildStampMapLine("drop", ""), "drop");
    EXPECT_EQ(buildStampMapLine("", "tdm"), "tdm");
    EXPECT_EQ(buildStampMapLine("", ""), "");
    EXPECT_EQ(buildStampMapLine("drop", "slice_wars"), "drop_slice_wars");
}

// The mapStemOfPath class list (unbound/common/file_kinds_test.cc), built from the suffix.
std::vector<std::string> mapPathClasses() {
    std::string const sfx(k_map_file_suffix);
    return {"maps/ubd_cave" + sfx,
            "maps\\ubd_drop" + sfx,
            "/abs/dir/x" + sfx,
            "ubd_drop",
            "",
            sfx,
            "a" + sfx + "x",
            "x.ubdmap",
            "maps/x.ubdmap",
            "x" + sfx + sfx};
}

// With no mode the line is mapStemOfPath's stem after the documented one-prefix strip.
TEST(BuildStampMapLineTest, StemAgreesWithMapStemOfPath) {
    for (std::string const& p : mapPathClasses()) {
        std::string stem(mapStemOfPath(p));
        if (stem.starts_with("ubdev_")) {
            stem.erase(0, std::string_view("ubdev_").size());
        } else if (stem.starts_with("ubd_")) {
            stem.erase(0, std::string_view("ubd_").size());
        }
        EXPECT_EQ(buildStampMapLine(p, ""), stem) << p;
    }
}

}  // namespace
}  // namespace unbound::app
