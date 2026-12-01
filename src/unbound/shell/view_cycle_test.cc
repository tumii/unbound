/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/view_cycle.hpp"

#include <gtest/gtest.h>

#include <array>

namespace unbound::app {
namespace {

using Enabled = std::array<bool, k_third_person_port_count>;

constexpr Enabled k_all{true, true, true};
constexpr Enabled k_none{false, false, false};

TEST(NextMouselookViewTest, FromFirstPersonGoesToTheLowestEnabledPort) {
    EXPECT_EQ(nextMouselookView(0, k_all), 1);
    EXPECT_EQ(nextMouselookView(0, Enabled{false, true, true}), 2);
    EXPECT_EQ(nextMouselookView(0, Enabled{false, false, true}), 3);
}

TEST(NextMouselookViewTest, FromFirstPersonWithNoPortEnabledStaysInFirstPerson) {
    EXPECT_EQ(nextMouselookView(0, k_none), 0);
}

TEST(NextMouselookViewTest, FromAPortGoesToTheNextEnabledPortAbove) {
    EXPECT_EQ(nextMouselookView(1, k_all), 2);
    EXPECT_EQ(nextMouselookView(2, k_all), 3);
}

TEST(NextMouselookViewTest, FromAPortSkipsADisabledNextPort) {
    EXPECT_EQ(nextMouselookView(1, Enabled{true, false, true}), 3);
}

TEST(NextMouselookViewTest, FromAPortWithNoEnabledPortAboveReturnsToFirstPerson) {
    EXPECT_EQ(nextMouselookView(3, k_all), 0);
    EXPECT_EQ(nextMouselookView(2, Enabled{true, true, false}), 0);
}

TEST(NextMouselookViewTest, ADisabledCurrentPortContinuesFromItsPosition) {
    EXPECT_EQ(nextMouselookView(2, Enabled{true, false, true}), 3);
    EXPECT_EQ(nextMouselookView(1, Enabled{false, false, true}), 3);
    EXPECT_EQ(nextMouselookView(3, k_none), 0);
}

// Acceptance criterion 1: repeated Z walks first -> each enabled port in order -> first.
TEST(NextMouselookViewTest, RepeatedCyclingVisitsEnabledPortsInOrderAndReturns) {
    int view = 0;
    view = nextMouselookView(view, Enabled{true, false, true});
    EXPECT_EQ(view, 1);
    view = nextMouselookView(view, Enabled{true, false, true});
    EXPECT_EQ(view, 3);
    view = nextMouselookView(view, Enabled{true, false, true});
    EXPECT_EQ(view, 0);
}

TEST(LaunchThirdPortTest, IsTheLowestEnabledPortOrOneWhenNoneIsEnabled) {
    EXPECT_EQ(launchThirdPort(k_all), 1);
    EXPECT_EQ(launchThirdPort(Enabled{false, false, true}), 3);
    EXPECT_EQ(launchThirdPort(k_none), 1);
}

}  // namespace
}  // namespace unbound::app
