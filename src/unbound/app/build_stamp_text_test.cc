/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/build_stamp_text.hpp"

#include <gtest/gtest.h>

// buildStampLine: `<commit>_<os>`, both passed through unchanged. buildStampMapLine: the map-stem
// rule (path separators, ".ubdmap", one leading "ubdev_" or "ubd_" stripped, never cut) and the
// four join cases of stem and mode.

namespace unbound::app {
namespace {

TEST(BuildStampLineTest, JoinsCommitAndOs) {
    EXPECT_EQ(buildStampLine("4e086536", "lnx"), "4e086536_lnx");
    EXPECT_EQ(buildStampLine("unknown", "win"), "unknown_win");
}

TEST(BuildStampLineTest, EmptyPartsAndLongCommitPassThrough) {
    EXPECT_EQ(buildStampLine("", ""), "_");
    EXPECT_EQ(buildStampLine("0123456789abcdef", "win"), "0123456789abcdef_win");
}

TEST(BuildStampMapLineTest, DetailExamples) {
    EXPECT_EQ(buildStampMapLine("maps/raindance_t2.ubdmap", "ctf"), "raindance_t2_ctf");
    EXPECT_EQ(buildStampMapLine("maps\\ubd_drop.ubdmap", ""), "drop");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_rock_garden.ubdmap", "roam"), "rock_garden_roam");
    EXPECT_EQ(buildStampMapLine("maps/dangerous_crossing_t1.ubdmap", "duel"),
              "dangerous_crossing_t1_duel");
    EXPECT_EQ(buildStampMapLine("maps/ubd_.ubdmap", ""), "");
    EXPECT_EQ(buildStampMapLine("", "tdm"), "tdm");
    EXPECT_EQ(buildStampMapLine("a.ubdmapx", ""), "a.ubdmapx");
}

TEST(BuildStampMapLineTest, StemIsAfterTheLastSeparator) {
    EXPECT_EQ(buildStampMapLine("a/b/ubd_drop.ubdmap", "m"), "drop_m");
    EXPECT_EQ(buildStampMapLine("a\\b\\ubd_drop.ubdmap", "m"), "drop_m");
    EXPECT_EQ(buildStampMapLine("a\\b/drop", "m"), "drop_m");
    EXPECT_EQ(buildStampMapLine("a/b\\drop", "m"), "drop_m");
    EXPECT_EQ(buildStampMapLine("drop", "m"), "drop_m");
}

TEST(BuildStampMapLineTest, ExtensionAloneIsAnEmptyStem) {
    EXPECT_EQ(buildStampMapLine(".ubdmap", "m"), "m");
    EXPECT_EQ(buildStampMapLine("maps/.ubdmap", ""), "");
}

TEST(BuildStampMapLineTest, PrefixRules) {
    EXPECT_EQ(buildStampMapLine("maps/ubd_drop.ubdmap", "tdm"), "drop_tdm");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_testbed.ubdmap", "roam"), "testbed_roam");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_ubd_a.ubdmap", ""), "ubd_a");
    EXPECT_EQ(buildStampMapLine("maps/xubd_a.ubdmap", "m"), "xubd_a_m");
    EXPECT_EQ(buildStampMapLine("maps/ubdev.ubdmap", ""), "ubdev");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_.ubdmap", "m"), "m");
}

TEST(BuildStampMapLineTest, StemIsNeverCut) {
    EXPECT_EQ(buildStampMapLine("maps/abcdefgh.ubdmap", ""), "abcdefgh");
    EXPECT_EQ(buildStampMapLine("maps/abcdefghi.ubdmap", ""), "abcdefghi");
    EXPECT_EQ(buildStampMapLine("maps/ubdev_rock_garden.ubdmap", ""), "rock_garden");
    EXPECT_EQ(buildStampMapLine("maps/dangerous_crossing_ta.ubdmap", "ctf"),
              "dangerous_crossing_ta_ctf");
}

TEST(BuildStampMapLineTest, FourJoinCasesOfStemAndMode) {
    EXPECT_EQ(buildStampMapLine("drop", "tdm"), "drop_tdm");
    EXPECT_EQ(buildStampMapLine("drop", ""), "drop");
    EXPECT_EQ(buildStampMapLine("", "tdm"), "tdm");
    EXPECT_EQ(buildStampMapLine("", ""), "");
    EXPECT_EQ(buildStampMapLine("drop", "slice_wars"), "drop_slice_wars");
}

}  // namespace
}  // namespace unbound::app
