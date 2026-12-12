/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/lead_shedding.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_tick = k_physics_tick_ns;
constexpr std::int64_t k_good_headroom = k_lead_shed_min_headroom_ticks;
constexpr std::int64_t k_good_slack = k_lead_shed_min_slack_ticks;

TickPoint tickAt(std::int64_t n) { return tickFromNanos(n * k_tick); }

void observeGood(LeadShedder& s, std::int64_t n) {
    s.observe(tickAt(n), k_good_headroom, k_good_slack);
}

/// Good samples every 5 ticks from `first` through `first + k_lead_shed_window_ticks`; returns
/// sheds() before the last one.
bool armFrom(LeadShedder& s, std::int64_t first) {
    for (std::int64_t n = first; n <= first + k_lead_shed_window_ticks - 5; n += 5) {
        observeGood(s, n);
    }
    bool const before = s.sheds();
    observeGood(s, first + k_lead_shed_window_ticks);
    return before;
}

// --- leadHeadroomTicks ---

TEST(LeadHeadroomTicks, WholeTicksAboveTheFloorGiveTheirCount) {
    TickPoint const snap = tickAt(1000);
    for (std::int64_t const stamp : {std::int64_t{0}, std::int64_t{8}}) {
        for (std::int64_t const k :
             {std::int64_t{-3}, std::int64_t{0}, std::int64_t{1}, std::int64_t{22}}) {
            EXPECT_EQ(
                leadHeadroomTicks(tickFromNanos(toNanos(snap) + (stamp + k) * k_tick), snap, stamp),
                k)
                << "stamp " << stamp << " k " << k;
        }
    }
}

TEST(LeadHeadroomTicks, NonWholeDifferenceRoundsTowardTheEarlierTick) {
    TickPoint const snap = tickAt(1000);
    for (std::int64_t const stamp : {std::int64_t{0}, std::int64_t{8}}) {
        auto const at = [&](std::int64_t ns) { return tickFromNanos(toNanos(snap) + ns); };
        EXPECT_EQ(leadHeadroomTicks(at((stamp + 1) * k_tick - 1), snap, stamp), 0);
        EXPECT_EQ(leadHeadroomTicks(at((stamp + 1) * k_tick + 1), snap, stamp), 1);
        EXPECT_EQ(leadHeadroomTicks(at(stamp * k_tick - 1), snap, stamp), -1);
    }
}

TEST(LeadHeadroomTicks, TargetBeforeTheSnapshotIsNegativeMinusTheStamp) {
    TickPoint const snap = tickAt(1000);
    for (std::int64_t const stamp : {std::int64_t{0}, std::int64_t{8}}) {
        EXPECT_EQ(leadHeadroomTicks(tickAt(997), snap, stamp), -3 - stamp);
        // 3 ticks and 1 ns before: floors to −4 ticks.
        EXPECT_EQ(leadHeadroomTicks(tickFromNanos(toNanos(tickAt(997)) - 1), snap, stamp),
                  -4 - stamp);
    }
}

// --- LeadShedder ---

TEST(LeadShedder, FreshAndResetDoNotShedAndHaveNoMinima) {
    LeadShedder s;
    EXPECT_FALSE(s.sheds());
    EXPECT_EQ(s.minHeadroomTicks(), std::nullopt);
    EXPECT_EQ(s.minUplinkSlackTicks(), std::nullopt);

    armFrom(s, 0);
    ASSERT_TRUE(s.sheds());
    s.reset();
    EXPECT_FALSE(s.sheds());
    EXPECT_EQ(s.minHeadroomTicks(), std::nullopt);
    EXPECT_EQ(s.minUplinkSlackTicks(), std::nullopt);
}

TEST(LeadShedder, ArmsOnceAFullWindowHasBeenObserved) {
    LeadShedder s;
    EXPECT_FALSE(armFrom(s, 0));
    EXPECT_TRUE(s.sheds());
}

TEST(LeadShedder, ResetRestartsTheArmingFromAnyTick) {
    for (std::int64_t const start :
         {std::int64_t{0}, std::int64_t{100}, std::int64_t{1000}, std::int64_t{-50}}) {
        LeadShedder s;
        armFrom(s, 0);
        ASSERT_TRUE(s.sheds());
        s.reset();
        EXPECT_FALSE(armFrom(s, start)) << start;
        EXPECT_TRUE(s.sheds()) << start;
    }
}

TEST(LeadShedder, HeadroomBelowTheBoundBlocksShedding) {
    LeadShedder s;
    for (std::int64_t n = 0; n < k_lead_shed_window_ticks; n += 5) {
        s.observe(tickAt(n), n == 50 ? k_good_headroom - 1 : k_good_headroom, k_good_slack);
    }
    observeGood(s, k_lead_shed_window_ticks);
    EXPECT_FALSE(s.sheds());
}

TEST(LeadShedder, SlackBelowTheBoundBlocksShedding) {
    LeadShedder s;
    for (std::int64_t n = 0; n < k_lead_shed_window_ticks; n += 5) {
        s.observe(tickAt(n), k_good_headroom, n == 50 ? k_good_slack - 1 : k_good_slack);
    }
    observeGood(s, k_lead_shed_window_ticks);
    EXPECT_FALSE(s.sheds());
}

TEST(LeadShedder, MissingSlackReportBlocksShedding) {
    LeadShedder s;
    for (std::int64_t n = 0; n < k_lead_shed_window_ticks; n += 5) {
        s.observe(tickAt(n), k_good_headroom,
                  n == 50 ? std::nullopt : std::optional<std::int64_t>{k_good_slack});
    }
    observeGood(s, k_lead_shed_window_ticks);
    EXPECT_FALSE(s.sheds());
}

TEST(LeadShedder, BadSampleBlocksUntilItLeavesTheWindow) {
    LeadShedder s;
    armFrom(s, 0);
    ASSERT_TRUE(s.sheds());
    std::int64_t const t = k_lead_shed_window_ticks + 5;
    s.observe(tickAt(t), k_good_headroom - 1, k_good_slack - 1);
    EXPECT_FALSE(s.sheds());
    EXPECT_EQ(s.minHeadroomTicks(), k_good_headroom - 1);
    EXPECT_EQ(s.minUplinkSlackTicks(), k_good_slack - 1);
    for (std::int64_t n = t + 5; n < t + k_lead_shed_window_ticks; n += 5) {
        observeGood(s, n);
        EXPECT_FALSE(s.sheds()) << n;
        EXPECT_EQ(s.minHeadroomTicks(), k_good_headroom - 1) << n;
        EXPECT_EQ(s.minUplinkSlackTicks(), k_good_slack - 1) << n;
    }
    observeGood(s, t + k_lead_shed_window_ticks);
    EXPECT_TRUE(s.sheds());
    EXPECT_EQ(s.minHeadroomTicks(), k_good_headroom);
    EXPECT_EQ(s.minUplinkSlackTicks(), k_good_slack);
}

TEST(LeadShedder, NewestTickJustBelowExpiryStillKeepsTheBadSample) {
    LeadShedder s;
    armFrom(s, 0);
    std::int64_t const t = k_lead_shed_window_ticks + 5;
    s.observe(tickAt(t), k_good_headroom - 1, k_good_slack);
    s.observe(tickFromNanos(toNanos(tickAt(t + k_lead_shed_window_ticks)) - 1), k_good_headroom,
              k_good_slack);
    EXPECT_FALSE(s.sheds());
    EXPECT_EQ(s.minHeadroomTicks(), k_good_headroom - 1);
}

TEST(LeadShedder, IgnoredSamplesChangeNothing) {
    LeadShedder s;
    armFrom(s, 0);
    ASSERT_TRUE(s.sheds());
    std::int64_t const newest = k_lead_shed_window_ticks;
    // A bad sample at an old or equal tick does not stop shedding nor move the minima.
    s.observe(tickAt(newest - 5), k_good_headroom - 1, std::nullopt);
    s.observe(tickAt(newest), k_good_headroom - 1, k_good_slack - 1);
    EXPECT_TRUE(s.sheds());
    EXPECT_EQ(s.minHeadroomTicks(), k_good_headroom);
    EXPECT_EQ(s.minUplinkSlackTicks(), k_good_slack);
}

TEST(LeadShedder, ReobservingTheSameTickDoesNotRefreshStaleness) {
    LeadShedder s;
    armFrom(s, 0);
    for (std::int64_t i = 0; i < k_lead_shed_stale_loops; ++i) {
        s.advanceLoop();
    }
    ASSERT_TRUE(s.sheds());
    s.advanceLoop();
    ASSERT_FALSE(s.sheds());
    observeGood(s, k_lead_shed_window_ticks);
    EXPECT_FALSE(s.sheds());
    // Not refreshed earlier either: an ignored sample leaves the count where it was.
    LeadShedder r;
    armFrom(r, 0);
    for (std::int64_t i = 0; i < k_lead_shed_stale_loops; ++i) {
        r.advanceLoop();
    }
    observeGood(r, k_lead_shed_window_ticks);
    r.advanceLoop();
    EXPECT_FALSE(r.sheds());
}

TEST(LeadShedder, StopsAfterStaleLoopsAndResumesOnANewSample) {
    LeadShedder s;
    armFrom(s, 0);
    for (std::int64_t i = 0; i < k_lead_shed_stale_loops; ++i) {
        s.advanceLoop();
        EXPECT_TRUE(s.sheds()) << i;
    }
    s.advanceLoop();
    EXPECT_FALSE(s.sheds());
    observeGood(s, k_lead_shed_window_ticks + 5);
    EXPECT_TRUE(s.sheds());
}

TEST(LeadShedder, MinimaAreTheSmallestKeptValues) {
    LeadShedder s;
    s.observe(tickAt(0), 4, std::nullopt);
    EXPECT_EQ(s.minHeadroomTicks(), 4);
    EXPECT_EQ(s.minUplinkSlackTicks(), std::nullopt);
    s.observe(tickAt(5), 2, std::nullopt);
    EXPECT_EQ(s.minHeadroomTicks(), 2);
    EXPECT_EQ(s.minUplinkSlackTicks(), std::nullopt);
    s.observe(tickAt(10), 7, 9);
    s.observe(tickAt(15), 3, 6);
    s.observe(tickAt(20), 5, std::nullopt);
    EXPECT_EQ(s.minHeadroomTicks(), 2);
    EXPECT_EQ(s.minUplinkSlackTicks(), 6);
}

TEST(LeadShedder, AcceptsANarrowOptionalReport) {
    LeadShedder s;
    for (std::int64_t n = 0; n <= k_lead_shed_window_ticks; n += 5) {
        std::optional<std::int8_t> const report{static_cast<std::int8_t>(k_good_slack)};
        s.observe(tickAt(n), k_good_headroom, report);
    }
    EXPECT_TRUE(s.sheds());
    EXPECT_EQ(s.minUplinkSlackTicks(), k_good_slack);
}

}  // namespace
}  // namespace unbound
