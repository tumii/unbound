#include "src/unbound/shell/connect_progress.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"

namespace unbound {
namespace {

constexpr std::uint16_t k_port = 7777;

// connected: empty for any other field values -- checked at a spread of hellos_sent/
// seconds_waiting combinations, including a seconds_waiting past the 5 s checklist threshold.
TEST(ConnectHintLinesTest, ConnectedIsEmptyRegardlessOfOtherFields) {
    ConnectProgress progress;
    progress.connected = true;
    for (auto const& [hellos, seconds] :
         {std::pair{0U, 0.0}, std::pair{2U, 3.0}, std::pair{50U, 120.0}}) {
        progress.hellos_sent = hellos;
        progress.seconds_waiting = seconds;
        EXPECT_TRUE(connectHintLines(progress, k_port).empty())
            << "hellos_sent=" << hellos << " seconds_waiting=" << seconds;
    }
}

// Below 5 s: one line. From 5 s (inclusive) on: exactly five lines (the waiting line plus the
// four-line checklist). Boundaries: 0, 4.999, 5.0, and a large value well past it.
TEST(ConnectHintLinesTest, LineCountIsOneBelowFiveSecondsAndFiveFromFiveSeconds) {
    ConnectProgress progress;
    progress.connected = false;

    for (double const seconds : {0.0, 4.999}) {
        progress.seconds_waiting = seconds;
        EXPECT_EQ(connectHintLines(progress, k_port).size(), 1U) << "seconds_waiting=" << seconds;
    }
    for (double const seconds : {5.0, 120.0}) {
        progress.seconds_waiting = seconds;
        EXPECT_EQ(connectHintLines(progress, k_port).size(), 5U) << "seconds_waiting=" << seconds;
    }
}

// From 5 s on, the port number appears in one of the checklist lines (the "forwarded on the
// host's router" line) -- the one piece of exact wording the contract asks for.
TEST(ConnectHintLinesTest, PortNumberAppearsInOneOfTheChecklistLines) {
    ConnectProgress progress;
    progress.connected = false;
    progress.seconds_waiting = 6.0;
    std::uint16_t const port = 54321;

    std::vector<std::string> const lines = connectHintLines(progress, port);
    ASSERT_EQ(lines.size(), 5U);
    bool found = false;
    for (std::string const& line : lines) {
        if (line.find("54321") != std::string::npos) found = true;
    }
    EXPECT_TRUE(found) << "no checklist line named the port " << port;
}

// N (the seconds shown in the waiting line) is floor(seconds_waiting), on both sides of the 5 s
// threshold -- not rounded, not the raw fractional value.
TEST(ConnectHintLinesTest, WaitingLineFloorsSecondsWaiting) {
    ConnectProgress progress;
    progress.connected = false;

    for (double const seconds : {0.0, 1.9, 4.999, 7.1}) {
        progress.seconds_waiting = seconds;
        std::vector<std::string> const lines = connectHintLines(progress, k_port);
        ASSERT_FALSE(lines.empty());
        std::string const floored = std::to_string(static_cast<long long>(std::floor(seconds)));
        EXPECT_NE(lines.front().find(floored), std::string::npos)
            << "waiting line \"" << lines.front() << "\" does not show the floored " << floored
            << " for seconds_waiting=" << seconds;
    }
}

}  // namespace
}  // namespace unbound
