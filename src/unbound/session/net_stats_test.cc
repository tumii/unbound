/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/net_stats.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>

#include "src/unbound/server/game_host.hpp"
#include "unbound/common/game_version.hpp"

namespace unbound {
namespace {

NetWindowStats sample() {
    NetWindowStats s;
    s.seconds = 10.0;
    s.bytes_in = 25'000;
    s.bytes_out = 123'000;
    s.peers = 4;
    s.admitted = 2;
    s.admit_drops = 7;
    s.send_failures = 1;
    return s;
}

TEST(NetStatsLineTest, WithoutRefusalsEndsAtTheRefusedCount) {
    EXPECT_EQ(netStatsLine(sample()),
              "net in=2.5kB/s out=12.3kB/s peers=4 admitted=2 admit_drops=7 send_failures=1 "
              "version_refused=0");
}

TEST(NetStatsLineTest, RefusalsWithAVersionNameTheLastOne) {
    NetWindowStats s = sample();
    GameVersion const v{26, 49, 'B'};
    s.refusals = VersionRefusals{3, v};
    EXPECT_EQ(netStatsLine(s),
              "net in=2.5kB/s out=12.3kB/s peers=4 admitted=2 admit_drops=7 send_failures=1 "
              "version_refused=3 (last " +
                  formatGameVersion(v) + ")");
}

TEST(NetStatsLineTest, RefusalsWithoutAVersionSayLastNone) {
    NetWindowStats s = sample();
    s.refusals = VersionRefusals{5, std::nullopt};
    EXPECT_EQ(netStatsLine(s),
              "net in=2.5kB/s out=12.3kB/s peers=4 admitted=2 admit_drops=7 send_failures=1 "
              "version_refused=5 (last none)");
}

TEST(NetStatsLineTest, TheRatesScaleWithTheWindowLength) {
    NetWindowStats s = sample();
    s.seconds = 2.0;
    EXPECT_EQ(netStatsLine(s),
              "net in=12.5kB/s out=61.5kB/s peers=4 admitted=2 admit_drops=7 send_failures=1 "
              "version_refused=0");
}

TEST(NetStatsLineTest, AnEmptyWindowPrintsZeroRates) {
    NetWindowStats s;
    s.seconds = 10.0;
    EXPECT_EQ(netStatsLine(s),
              "net in=0.0kB/s out=0.0kB/s peers=0 admitted=0 admit_drops=0 send_failures=0 "
              "version_refused=0");
}

}  // namespace
}  // namespace unbound
