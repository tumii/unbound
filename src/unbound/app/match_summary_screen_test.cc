/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/match_summary_screen.hpp"

#include <gtest/gtest.h>

namespace unbound::app {
namespace {

TEST(HighlightHintTextTest, NamesTheSummaryKey) {
    EXPECT_EQ(highlightHintText("N"), "Esc / N / click: back to summary");
}

TEST(HighlightHintTextTest, AReboundLabelAppearsVerbatim) {
    EXPECT_EQ(highlightHintText("Keypad +"), "Esc / Keypad + / click: back to summary");
}

TEST(HighlightHintTextTest, AnEmptyLabelReadsUnbound) {
    EXPECT_EQ(highlightHintText(""), "Esc / unbound / click: back to summary");
}

}  // namespace
}  // namespace unbound::app
