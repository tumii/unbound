/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/beam_shots.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace unbound {
namespace {

constexpr std::uint64_t k_owner = 3;
constexpr std::uint64_t k_other_owner = 4;
constexpr std::uint64_t k_shot = 100;
constexpr std::int64_t k_fire_tick = 1000;
constexpr double k_ping_ms = 20.0;  // the first range
constexpr std::int64_t k_settle = k_beam_settle_ticks;

/// \brief A tally with `bin` as its first range and nothing else.
BeamTally firstBin(BeamBin bin) {
    BeamTally tally;
    tally.bins.front() = bin;
    return tally;
}

/// \brief The tally after one shot fired with `ping_ms` that nobody saw hit.
BeamTally tallyOfOneMiss(double ping_ms) {
    BeamShotLedger ledger;
    ledger.fired(k_owner, k_shot, ping_ms, k_fire_tick);
    ledger.settle(k_fire_tick + k_settle);
    return ledger.tally();
}

TEST(BeamShotLedgerTest, AShotBothSidesSawHitCountsAsBothInEitherOrder) {
    for (bool const report_first : {true, false}) {
        SCOPED_TRACE(report_first ? "report first" : "fire first");
        BeamShotLedger ledger;
        if (report_first) ledger.clientHit(k_owner, k_shot, k_fire_tick - 5);
        ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
        ledger.serverHit(k_owner, k_shot);
        if (!report_first) ledger.clientHit(k_owner, k_shot, k_fire_tick + 5);
        ledger.settle(k_fire_tick + k_settle);
        EXPECT_EQ(ledger.tally(), firstBin({.both = 1}));
    }
}

TEST(BeamShotLedgerTest, AShotOnlyTheClientSawHitCountsAsClientOnlyInEitherOrder) {
    for (bool const report_first : {true, false}) {
        SCOPED_TRACE(report_first ? "report first" : "fire first");
        BeamShotLedger ledger;
        if (report_first) ledger.clientHit(k_owner, k_shot, k_fire_tick - 5);
        ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
        if (!report_first) ledger.clientHit(k_owner, k_shot, k_fire_tick + 5);
        ledger.settle(k_fire_tick + k_settle);
        EXPECT_EQ(ledger.tally(), firstBin({.client_only = 1}));
    }
}

TEST(BeamShotLedgerTest, AShotWithoutAReportCountsAsServerOnlyOrNeither) {
    BeamShotLedger ledger;
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.serverHit(k_owner, k_shot);
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.server_only = 1}));
    EXPECT_EQ(tallyOfOneMiss(k_ping_ms), firstBin({.neither = 1}));
}

TEST(BeamShotLedgerTest, APingRangeIncludesItsLowerLimitAndExcludesItsUpperOne) {
    for (std::size_t i = 0; i < k_beam_ping_edges_ms.size(); ++i) {
        SCOPED_TRACE(k_beam_ping_edges_ms[i]);
        EXPECT_EQ(tallyOfOneMiss(k_beam_ping_edges_ms[i] - 1.0).bins[i].neither, 1U);
        EXPECT_EQ(tallyOfOneMiss(k_beam_ping_edges_ms[i] - 0.001).bins[i].neither, 1U);
        EXPECT_EQ(tallyOfOneMiss(k_beam_ping_edges_ms[i]).bins[i + 1].neither, 1U);
    }
    EXPECT_EQ(tallyOfOneMiss(0.0).bins.front().neither, 1U);
    EXPECT_EQ(tallyOfOneMiss(1e6).bins.back().neither, 1U);
}

TEST(BeamShotLedgerTest, AShotIsJudgedTheSettleTimeAfterItsFireNotAfterAnEarlierReport) {
    BeamShotLedger ledger;
    ledger.clientHit(k_owner, k_shot, k_fire_tick - 50);
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.settle(k_fire_tick - 50 + k_settle);
    EXPECT_EQ(ledger.tally(), BeamTally{});
    ledger.settle(k_fire_tick + k_settle - 1);
    EXPECT_EQ(ledger.tally(), BeamTally{});
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.client_only = 1}));
}

TEST(BeamShotLedgerTest, AJudgedShotIsCountedOnce) {
    BeamShotLedger ledger;
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.settle(k_fire_tick + k_settle);
    ledger.settle(k_fire_tick + k_settle);
    ledger.settle(k_fire_tick + 3 * k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.neither = 1}));
}

TEST(BeamShotLedgerTest, ARepeatedFireOfAnOpenShotChangesNothing) {
    BeamShotLedger ledger;
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.serverHit(k_owner, k_shot);
    ledger.fired(k_owner, k_shot, 1e6, k_fire_tick + 50);
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.server_only = 1}));
    ledger.settle(k_fire_tick + 3 * k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.server_only = 1}));
}

TEST(BeamShotLedgerTest, AReportWithoutAFireCountsAsRefusedAndInNoRange) {
    BeamShotLedger ledger;
    ledger.clientHit(k_owner, k_shot, k_fire_tick);
    ledger.settle(k_fire_tick + k_settle - 1);
    EXPECT_EQ(ledger.tally(), BeamTally{});
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally(), BeamTally{.refused = 1});
    ledger.settle(k_fire_tick + 3 * k_settle);
    EXPECT_EQ(ledger.tally(), BeamTally{.refused = 1});
}

TEST(BeamShotLedgerTest, AShotFiredTheSettleTimeAfterItsReportPairsWithItBeforeThatTicksSettle) {
    BeamShotLedger ledger;
    ledger.clientHit(k_owner, k_shot, k_fire_tick - k_settle);
    ledger.settle(k_fire_tick - 1);
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.settle(k_fire_tick);
    EXPECT_EQ(ledger.tally(), BeamTally{});
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.client_only = 1}));
}

TEST(BeamShotLedgerTest, AShotFiredAfterItsReportWasRefusedCountsWithoutTheReport) {
    BeamShotLedger ledger;
    ledger.clientHit(k_owner, k_shot, k_fire_tick - k_settle);
    ledger.settle(k_fire_tick);
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick + 1);
    ledger.settle(k_fire_tick + 1 + k_settle);
    BeamTally want = firstBin({.neither = 1});
    want.refused = 1;
    EXPECT_EQ(ledger.tally(), want);
}

TEST(BeamShotLedgerTest, AReportInTheTickBeforeItsShotIsJudgedCountsBeforeOrAfterSettle) {
    for (bool const settle_first : {true, false}) {
        SCOPED_TRACE(settle_first ? "settle first" : "report first");
        BeamShotLedger ledger;
        ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
        std::int64_t const last = k_fire_tick + k_settle - 1;
        if (settle_first) ledger.settle(last);
        ledger.clientHit(k_owner, k_shot, last);
        ledger.clientHit(k_owner, k_shot + 1, last);
        if (!settle_first) ledger.settle(last);
        EXPECT_EQ(ledger.tally(), BeamTally{});
        ledger.settle(last + 1);
        EXPECT_EQ(ledger.tally(), firstBin({.client_only = 1}));
        ledger.settle(last + k_settle);
        BeamTally want = firstBin({.client_only = 1});
        want.refused = 1;
        EXPECT_EQ(ledger.tally(), want);
    }
}

TEST(BeamShotLedgerTest, ARepeatedReportChangesNothing) {
    BeamShotLedger ledger;
    constexpr std::uint64_t k_unfired = k_shot + 1;
    ledger.clientHit(k_owner, k_shot, k_fire_tick);
    ledger.clientHit(k_owner, k_shot, k_fire_tick);
    ledger.clientHit(k_owner, k_unfired, k_fire_tick);
    ledger.clientHit(k_owner, k_unfired, k_fire_tick + 50);
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.clientHit(k_owner, k_shot, k_fire_tick + 50);
    ledger.settle(k_fire_tick + k_settle);
    BeamTally want = firstBin({.client_only = 1});
    want.refused = 1;
    EXPECT_EQ(ledger.tally(), want);
    ledger.settle(k_fire_tick + 3 * k_settle);
    EXPECT_EQ(ledger.tally(), want);
}

TEST(BeamShotLedgerTest, AReportForAJudgedShotCountsAsRefused) {
    BeamShotLedger ledger;
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    std::int64_t const judged = k_fire_tick + k_settle;
    ledger.settle(judged);
    ledger.clientHit(k_owner, k_shot, judged);
    ledger.settle(judged + k_settle);
    BeamTally want = firstBin({.neither = 1});
    want.refused = 1;
    EXPECT_EQ(ledger.tally(), want);
}

TEST(BeamShotLedgerTest, AServerHitWithoutAFireIsIgnored) {
    BeamShotLedger ledger;
    ledger.serverHit(k_owner, k_shot);
    ledger.settle(k_fire_tick);
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.neither = 1}));
}

TEST(BeamShotLedgerTest, AShotWithAnUnknownPingIsNotCountedNorIsItsReport) {
    BeamShotLedger ledger;
    ledger.fired(k_owner, k_shot, std::nullopt, k_fire_tick);
    ledger.serverHit(k_owner, k_shot);
    ledger.clientHit(k_owner, k_shot, k_fire_tick);
    ledger.settle(k_fire_tick + k_settle);
    ledger.settle(k_fire_tick + 3 * k_settle);
    EXPECT_EQ(ledger.tally(), BeamTally{});
}

TEST(BeamShotLedgerTest, OneProjectileIdUnderTwoOwnersIsTwoShots) {
    BeamShotLedger ledger;
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.fired(k_other_owner, k_shot, k_ping_ms, k_fire_tick);
    ledger.serverHit(k_owner, k_shot);
    ledger.clientHit(k_other_owner, k_shot, k_fire_tick);
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.client_only = 1, .server_only = 1}));
}

TEST(BeamShotLedgerTest, UnfiredReportsPastTheLimitOfOneOwnerAreDropped) {
    BeamShotLedger ledger;
    std::uint64_t const sent = k_beam_unfired_reports_per_owner + 5;
    for (std::uint64_t i = 0; i < sent; ++i) ledger.clientHit(k_owner, k_shot + i, k_fire_tick);
    ledger.clientHit(k_other_owner, k_shot, k_fire_tick);
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally(), BeamTally{.refused = k_beam_unfired_reports_per_owner + 1});
}

TEST(BeamShotLedgerTest, AReportForAFiredShotIsTakenPastTheLimitOfUnfiredOnes) {
    BeamShotLedger ledger;
    ledger.fired(k_owner, k_shot, k_ping_ms, k_fire_tick);
    for (std::uint64_t i = 1; i <= k_beam_unfired_reports_per_owner; ++i) {
        ledger.clientHit(k_owner, k_shot + i, k_fire_tick);
    }
    ledger.clientHit(k_owner, k_shot, k_fire_tick);
    ledger.settle(k_fire_tick + k_settle);
    EXPECT_EQ(ledger.tally().bins.front(), (BeamBin{.client_only = 1}));
}

/// \brief A ledger with one judged miss, and an open shot and an open report of each owner.
BeamShotLedger ledgerWithOpenShots() {
    BeamShotLedger ledger;
    ledger.fired(k_owner, 1, k_ping_ms, 0);
    ledger.settle(k_settle);
    for (std::uint64_t const owner : {k_owner, k_other_owner}) {
        ledger.fired(owner, 2, k_ping_ms, k_settle);
        ledger.serverHit(owner, 2);
        ledger.clientHit(owner, 3, k_settle);
    }
    return ledger;
}

TEST(BeamShotLedgerTest, ForgetDropsTheOpenShotsOfOneOwnerOnly) {
    BeamShotLedger ledger = ledgerWithOpenShots();
    ledger.forget(k_owner);
    EXPECT_EQ(ledger.tally(), firstBin({.neither = 1}));
    ledger.settle(3 * k_settle);
    BeamTally want = firstBin({.server_only = 1, .neither = 1});
    want.refused = 1;
    EXPECT_EQ(ledger.tally(), want);
}

TEST(BeamShotLedgerTest, ClearOpenDropsEveryOpenShotAndKeepsTheTally) {
    BeamShotLedger ledger = ledgerWithOpenShots();
    ledger.clearOpen();
    EXPECT_EQ(ledger.tally(), firstBin({.neither = 1}));
    ledger.settle(3 * k_settle);
    EXPECT_EQ(ledger.tally(), firstBin({.neither = 1}));
}

TEST(BeamTallyLineTest, EveryCountStandsAtItsPlace) {
    BeamTally tally;
    std::uint64_t next = 101;
    for (BeamBin& bin : tally.bins) {
        bin.both = next++;
        bin.client_only = next++;
        bin.server_only = next++;
        bin.neither = next++;
    }
    tally.refused = next;
    EXPECT_EQ(beamTallyLine(tally),
              "beam shots by ping, both/client only/server only/neither: "
              "<50ms 101/102/103/104, 50-99ms 105/106/107/108, 100-149ms 109/110/111/112, "
              "150-199ms 113/114/115/116, >=200ms 117/118/119/120; refused 121");
}

TEST(BeamTallyLineTest, TheRangeNamesFollowThePingLimits) {
    std::string const line = beamTallyLine(BeamTally{});
    auto const ms = [](double limit) { return std::to_string(static_cast<int>(limit)); };
    EXPECT_NE(line.find(" <" + ms(k_beam_ping_edges_ms.front()) + "ms "), std::string::npos);
    for (std::size_t i = 1; i < k_beam_ping_edges_ms.size(); ++i) {
        std::string const name =
            ms(k_beam_ping_edges_ms[i - 1]) + "-" + ms(k_beam_ping_edges_ms[i] - 1.0) + "ms";
        EXPECT_NE(line.find(" " + name + " "), std::string::npos) << name;
    }
    EXPECT_NE(line.find(" >=" + ms(k_beam_ping_edges_ms.back()) + "ms "), std::string::npos);
}

}  // namespace
}  // namespace unbound
