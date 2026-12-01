/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/window_mode.hpp"

#include <optional>
#include <string_view>

#include "gtest/gtest.h"

// The window's display mode enum + config token parsing/cycling.
// Pure, header-only leaf: every function is tested
// directly, no SDL involved.
namespace unbound {
namespace {

TEST(WindowModeTokenTest, RoundTripsForAllThreeModes) {
    for (WindowMode const mode :
         {WindowMode::k_borderless, WindowMode::k_fullscreen, WindowMode::k_windowed}) {
        std::string_view const token = windowModeToken(mode);
        std::optional<WindowMode> const round = windowModeFromToken(token);
        ASSERT_TRUE(round.has_value()) << token;
        EXPECT_EQ(*round, mode) << token;
    }
}

TEST(WindowModeTokenTest, TokensAreTheDocumentedWords) {
    EXPECT_EQ(windowModeToken(WindowMode::k_borderless), "borderless");
    EXPECT_EQ(windowModeToken(WindowMode::k_fullscreen), "fullscreen");
    EXPECT_EQ(windowModeToken(WindowMode::k_windowed), "windowed");
    EXPECT_EQ(windowModeFromToken("borderless"), WindowMode::k_borderless);
    EXPECT_EQ(windowModeFromToken("fullscreen"), WindowMode::k_fullscreen);
    EXPECT_EQ(windowModeFromToken("windowed"), WindowMode::k_windowed);
}

TEST(WindowModeTokenTest, RejectsEmptyWrongCaseAbbreviatedAndTrailingSpace) {
    EXPECT_FALSE(windowModeFromToken("").has_value());
    EXPECT_FALSE(windowModeFromToken("Borderless").has_value());   // case-sensitive
    EXPECT_FALSE(windowModeFromToken("full").has_value());         // abbreviated
    EXPECT_FALSE(windowModeFromToken("borderless ").has_value());  // trailing space, not trimmed
}

TEST(NextWindowModeTest, EachModesSuccessorIsAsStated) {
    EXPECT_EQ(nextWindowMode(WindowMode::k_borderless), WindowMode::k_fullscreen);
    EXPECT_EQ(nextWindowMode(WindowMode::k_fullscreen), WindowMode::k_windowed);
    EXPECT_EQ(nextWindowMode(WindowMode::k_windowed), WindowMode::k_borderless);
}

TEST(NextWindowModeTest, ThreeApplicationsReturnToTheStart) {
    for (WindowMode const start :
         {WindowMode::k_borderless, WindowMode::k_fullscreen, WindowMode::k_windowed}) {
        WindowMode mode = start;
        mode = nextWindowMode(mode);
        mode = nextWindowMode(mode);
        mode = nextWindowMode(mode);
        EXPECT_EQ(mode, start);
    }
}

}  // namespace
}  // namespace unbound
