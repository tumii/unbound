#include "src/unbound/app/build_stamp_text.hpp"

#include <gtest/gtest.h>

// buildStampLine: the map-stem rule (path separators, ".ubdmap", one leading "ubdev_" or "ubd_"
// stripped, first-5-plus-last-3 cut for stems over 8 bytes), the four join cases of stem and
// mode, and commit/os/mode passing through unchanged.

namespace unbound::app {
namespace {

TEST(BuildStampLineTest, DetailExamples) {
    EXPECT_EQ(buildStampLine("4e086536", "lnx", "maps/raindance.ubdmap", "ctf"),
              "4e086536_lnx raindnce_ctf");
    EXPECT_EQ(buildStampLine("4e086536", "lnx", "maps/raindance_t2.ubdmap", "ctf"),
              "4e086536_lnx raind_t2_ctf");
    EXPECT_EQ(buildStampLine("4e086536", "win", "maps\\ubd_drop.ubdmap", ""), "4e086536_win drop");
    EXPECT_EQ(buildStampLine("4e086536", "lnx", "", "tdm"), "4e086536_lnx tdm");
    EXPECT_EQ(buildStampLine("4e086536", "lnx", "", ""), "4e086536_lnx");
}

TEST(BuildStampLineTest, StemIsAfterTheLastSlash) {
    EXPECT_EQ(buildStampLine("c", "o", "a/b/ubd_drop.ubdmap", "m"), "c_o drop_m");
}

TEST(BuildStampLineTest, StemIsAfterTheLastBackslash) {
    EXPECT_EQ(buildStampLine("c", "o", "a\\b\\ubd_drop.ubdmap", "m"), "c_o drop_m");
}

TEST(BuildStampLineTest, StemIsAfterTheLastOfMixedSeparators) {
    EXPECT_EQ(buildStampLine("c", "o", "a\\b/drop", "m"), "c_o drop_m");
    EXPECT_EQ(buildStampLine("c", "o", "a/b\\drop", "m"), "c_o drop_m");
}

TEST(BuildStampLineTest, BareStemWithAndWithoutExtension) {
    EXPECT_EQ(buildStampLine("c", "o", "drop", "m"), "c_o drop_m");
    EXPECT_EQ(buildStampLine("c", "o", "ubd_drop.ubdmap", "m"), "c_o drop_m");
}

TEST(BuildStampLineTest, ExtensionAloneIsAnEmptyStem) {
    EXPECT_EQ(buildStampLine("c", "o", ".ubdmap", "m"), "c_o m");
    EXPECT_EQ(buildStampLine("c", "o", "maps/.ubdmap", ""), "c_o");
}

TEST(BuildStampLineTest, OnlyATrailingExtensionIsRemoved) {
    EXPECT_EQ(buildStampLine("c", "o", "a.ubdmapx", ""), "c_o a.ubdapx");
}

TEST(BuildStampLineTest, LeadingUbdPrefixIsStripped) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubd_drop.ubdmap", "tdm"), "c_o drop_tdm");
}

TEST(BuildStampLineTest, LeadingUbdevPrefixIsStripped) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubdev_testbed.ubdmap", "roam"), "c_o testbed_roam");
}

TEST(BuildStampLineTest, OnlyOnePrefixIsStripped) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubdev_ubd_a.ubdmap", ""), "c_o ubd_a");
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubd_ubd_a.ubdmap", ""), "c_o ubd_a");
}

TEST(BuildStampLineTest, ClassicStemWithoutPrefixIsKept) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/t1_raind.ubdmap", ""), "c_o t1_raind");
}

TEST(BuildStampLineTest, PrefixLaterInTheStemIsKept) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/xubd_a.ubdmap", "m"), "c_o xubd_a_m");
}

TEST(BuildStampLineTest, StemThatIsOnlyAPrefixBecomesEmpty) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubd_.ubdmap", ""), "c_o");
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubdev_.ubdmap", "m"), "c_o m");
}

TEST(BuildStampLineTest, UbdevWithoutUnderscoreIsKept) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubdev.ubdmap", ""), "c_o ubdev");
}

TEST(BuildStampLineTest, PrefixIsStrippedOnBackslashPaths) {
    EXPECT_EQ(buildStampLine("c", "o", "maps\\ubdev_testbed.ubdmap", ""), "c_o testbed");
}

TEST(BuildStampLineTest, StrippedStemLengthBoundaries) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubd_abcdefgh.ubdmap", ""), "c_o abcdefgh");
    EXPECT_EQ(buildStampLine("c", "o", "maps/ubdev_abcdefghi.ubdmap", ""), "c_o abcdeghi");
}

TEST(BuildStampLineTest, StemLengthBoundaries) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/abcdefg.ubdmap", ""), "c_o abcdefg");
    EXPECT_EQ(buildStampLine("c", "o", "maps/abcdefgh.ubdmap", ""), "c_o abcdefgh");
    EXPECT_EQ(buildStampLine("c", "o", "maps/abcdefghi.ubdmap", ""), "c_o abcdeghi");
}

TEST(BuildStampLineTest, OneByteStemIsKept) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/x.ubdmap", "m"), "c_o x_m");
}

TEST(BuildStampLineTest, LongStemKeepsFirstFiveAndLastThree) {
    EXPECT_EQ(buildStampLine("c", "o", "maps/dangerous_crossing_ta.ubdmap", "ctf"),
              "c_o dange_ta_ctf");
    EXPECT_EQ(buildStampLine("c", "o", "maps\\dangerous_crossing_ta", ""), "c_o dange_ta");
}

TEST(BuildStampLineTest, ExtensionIsRemovedBeforeTheCut) {
    EXPECT_EQ(buildStampLine("c", "o", "abcdefg.ubdmap", ""), "c_o abcdefg");
}

TEST(BuildStampLineTest, FourJoinCasesOfStemAndMode) {
    EXPECT_EQ(buildStampLine("c", "o", "drop", "tdm"), "c_o drop_tdm");
    EXPECT_EQ(buildStampLine("c", "o", "drop", ""), "c_o drop");
    EXPECT_EQ(buildStampLine("c", "o", "", "tdm"), "c_o tdm");
    EXPECT_EQ(buildStampLine("c", "o", "", ""), "c_o");
}

TEST(BuildStampLineTest, CommitOsAndModePassThroughUncut) {
    EXPECT_EQ(buildStampLine("unknown", "lnx", "drop", "roughball"), "unknown_lnx drop_roughball");
    EXPECT_EQ(buildStampLine("0123456789abcdef", "win", "", "slice_wars"),
              "0123456789abcdef_win slice_wars");
    EXPECT_EQ(buildStampLine("", "", "", ""), "_");
}

}  // namespace
}  // namespace unbound::app
