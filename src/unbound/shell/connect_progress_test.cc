/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/connect_progress.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/game_version.hpp"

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

// k_none: the title is the connecting line naming host and port, connected or not.
TEST(ConnectBoxTitleTest, NoRefusalTitleIsTheConnectingLine) {
    ConnectProgress progress;
    for (bool const connected : {false, true}) {
        progress.connected = connected;
        EXPECT_EQ(connectBoxTitle(progress, "example.org", k_port),
                  "Connecting to example.org:7777 ...");
    }
}

// Each refusal crossed with connected/not connected: the refused/ended title and exactly the
// refusal's two lines, whatever seconds_waiting holds.
TEST(ConnectBoxTitleTest, RefusalGivesItsTitleAndExactlyTwoLines) {
    struct Case {
        ConnectRefusal refusal;
        char const* reason;
    };
    for (Case const c : {Case{ConnectRefusal::k_server_full, "the server is full"},
                         Case{ConnectRefusal::k_kicked, "you were kicked"}}) {
        for (bool const connected : {false, true}) {
            for (double const seconds : {0.0, 4.0, 5.0, 120.0}) {
                ConnectProgress progress;
                progress.refusal = c.refusal;
                progress.connected = connected;
                progress.seconds_waiting = seconds;
                progress.hellos_sent = 9;
                EXPECT_EQ(connectBoxTitle(progress, "h", 4242),
                          connected ? "h:4242 ended the session" : "h:4242 refused the join");
                std::vector<std::string> const lines = connectHintLines(progress, 4242);
                ASSERT_EQ(lines.size(), 2U) << "connected=" << connected << " s=" << seconds;
                EXPECT_EQ(lines[0], c.reason);
                EXPECT_EQ(lines[1], "close the window to quit");
            }
        }
    }
}

// k_none keeps the waiting classes; the port sits in the second checklist entry (index 2 of the
// five: the waiting line, then "host running", then "port forwarded").
TEST(ConnectHintLinesTest, NoRefusalPortIsInTheForwardingLine) {
    ConnectProgress progress;
    progress.refusal = ConnectRefusal::k_none;
    progress.seconds_waiting = 5.0;
    std::vector<std::string> const lines = connectHintLines(progress, 54321);
    ASSERT_EQ(lines.size(), 5U);
    EXPECT_NE(lines[2].find("54321"), std::string::npos) << lines[2];
}

// "Another version": the table's second-newest row, a real release that is not this build's.
GameVersion anotherVersion() { return k_game_versions.end()[-2].version; }

TEST(VersionMismatchTextTest, OwnVersionNamesItOnBothSides) {
    std::string const v = formatGameVersion(k_game_version);
    EXPECT_EQ(versionMismatchText(k_game_version), "server is " + v + ", you are " + v);
}

TEST(VersionMismatchTextTest, AnotherVersionIsTheServerSideAndOwnIsTheClientSide) {
    EXPECT_EQ(versionMismatchText(anotherVersion()),
              "server is " + formatGameVersion(anotherVersion()) + ", you are " +
                  formatGameVersion(k_game_version));
}

// k_version_mismatch: exactly the mismatch text and the quit line, whatever connected and
// seconds_waiting hold; the title follows connected like the other refusals.
TEST(ConnectHintLinesTest, VersionMismatchGivesTheMismatchTextThenTheQuitLine) {
    for (bool const connected : {false, true}) {
        for (double const seconds : {0.0, 4.9, 100.0}) {
            ConnectProgress progress;
            progress.refusal = ConnectRefusal::k_version_mismatch;
            progress.server_version = anotherVersion();
            progress.connected = connected;
            progress.seconds_waiting = seconds;
            std::vector<std::string> const lines = connectHintLines(progress, k_port);
            ASSERT_EQ(lines.size(), 2U) << "connected=" << connected << " s=" << seconds;
            EXPECT_EQ(lines[0], versionMismatchText(anotherVersion()));
            EXPECT_EQ(lines[1], "close the window to quit");
        }
    }
}

TEST(ConnectBoxTitleTest, VersionMismatchTitleFollowsConnected) {
    ConnectProgress progress;
    progress.refusal = ConnectRefusal::k_version_mismatch;
    progress.server_version = anotherVersion();
    progress.connected = false;
    EXPECT_EQ(connectBoxTitle(progress, "h", 4242), "h:4242 refused the join");
    progress.connected = true;
    EXPECT_EQ(connectBoxTitle(progress, "h", 4242), "h:4242 ended the session");
}

// server_version is meaningful only with k_version_mismatch: with k_none it changes no line.
TEST(ConnectHintLinesTest, NoRefusalIgnoresServerVersion) {
    for (bool const connected : {false, true}) {
        for (double const seconds : {0.0, 4.9, 100.0}) {
            ConnectProgress plain;
            plain.connected = connected;
            plain.seconds_waiting = seconds;
            ConnectProgress versioned = plain;
            versioned.server_version = anotherVersion();
            EXPECT_EQ(connectHintLines(versioned, k_port), connectHintLines(plain, k_port));
            EXPECT_EQ(connectBoxTitle(versioned, "h", k_port), connectBoxTitle(plain, "h", k_port));
        }
    }
}

TEST(MapMissingTextTest, APathAndABareStemNameTheSameMap) {
    std::string const expected = "cannot load the server's map \"ubd_drop\"";
    EXPECT_EQ(mapMissingText("maps/ubd_drop.map.ubd"), expected);
    EXPECT_EQ(mapMissingText("ubd_drop"), expected);
}

// k_map_missing: the client left by itself, so the title is the same connected or not, and the two
// lines are the map's text and the quit line whatever the other fields hold.
TEST(ConnectBoxTitleTest, MissingMapGivesItsTitleAndExactlyTwoLines) {
    for (bool const connected : {false, true}) {
        for (double const seconds : {0.0, 4.9, 5.0, 100.0}) {
            ConnectProgress progress;
            progress.refusal = ConnectRefusal::k_map_missing;
            progress.missing_map = "maps/ubd_drop.map.ubd";
            progress.connected = connected;
            progress.seconds_waiting = seconds;
            progress.hellos_sent = 9;
            EXPECT_EQ(connectBoxTitle(progress, "h", 4242), "left h:4242");
            std::vector<std::string> const lines = connectHintLines(progress, 4242);
            ASSERT_EQ(lines.size(), 2U) << "connected=" << connected << " s=" << seconds;
            EXPECT_EQ(lines[0], mapMissingText(progress.missing_map));
            EXPECT_EQ(lines[1], "close the window to quit");
        }
    }
}

}  // namespace
}  // namespace unbound
