/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/client/input_uplink.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/client/input_lead.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/late_window.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_tick = k_physics_tick_ns;
constexpr std::int64_t k_window = k_action_late_window_ticks;

RoundTripNs rt(double srtt_ns, double rttvar_ns) { return RoundTripNs{srtt_ns, rttvar_ns}; }

TickPoint atTicks(std::int64_t ticks) { return tickFromNanos(ticks * k_tick); }

AgentAction action(std::uint64_t seq, std::int64_t tick) {
    AgentAction a;
    a.seq = seq;
    a.tick = atTicks(tick);
    return a;
}

std::vector<std::uint64_t> heldSeqs(ActionOutbox const& outbox) {
    std::vector<std::uint64_t> seqs;
    for (AgentAction const& a : outbox.held()) seqs.push_back(a.seq);
    return seqs;
}

// --- inputRedundancyTicks ---

TEST(InputRedundancyTicks, NoRoundTripCarriesTheMaximum) {
    EXPECT_EQ(inputRedundancyTicks(std::nullopt), k_max_input_redundancy_ticks);
}

TEST(InputRedundancyTicks, DocumentedRows) {
    EXPECT_EQ(inputRedundancyTicks(rt(0.0, 0.0)), 4);
    EXPECT_EQ(inputRedundancyTicks(rt(0.0, 10.0 * k_ms)), 4);
    EXPECT_EQ(inputRedundancyTicks(rt(0.0, 10.0 * k_ms + 1)), 5);
    EXPECT_EQ(inputRedundancyTicks(rt(0.0, 25.0 * k_ms + 1)), 8);
    EXPECT_EQ(inputRedundancyTicks(rt(0.0, 1e18)), 8);
}

TEST(InputRedundancyTicks, IsTheLeadMarginPlusTwoWithinTheBandAndNonDecreasing) {
    std::int64_t prev = inputRedundancyTicks(rt(0.0, 0.0));
    for (std::int64_t v = 0; v <= 50 * k_tick; v += k_tick / 7 + 1) {
        RoundTripNs const r = rt(0.0, static_cast<double>(v));
        std::int64_t const n = inputRedundancyTicks(r);
        EXPECT_EQ(n, leadMarginTicks(r) + 2) << v;
        EXPECT_GE(n, k_min_lead_margin_ticks + 2) << v;
        EXPECT_LE(n, k_max_lead_margin_ticks + 2) << v;
        EXPECT_LE(n, k_max_input_redundancy_ticks) << v;
        EXPECT_GE(n, prev) << v;
        prev = n;
    }
}

TEST(InputRedundancyTicks, SrttHasNoEffect) {
    for (double const v : {0.0, 10.0 * k_ms + 1, 17.0 * k_ms, 1e18}) {
        std::int64_t const base = inputRedundancyTicks(rt(0.0, v));
        for (double const s : {1.0, 50.0 * k_ms, 400.0 * k_ms, 1e15}) {
            EXPECT_EQ(inputRedundancyTicks(rt(s, v)), base) << s << " " << v;
        }
    }
}

// --- ActionOutbox ---

TEST(ActionOutbox, StartsEmpty) { EXPECT_TRUE(ActionOutbox{}.held().empty()); }

TEST(ActionOutbox, AddKeepsOrderAcrossSeveralAdds) {
    ActionOutbox outbox;
    std::vector<AgentAction> const a{action(1, 10), action(2, 10)};
    std::vector<AgentAction> const b{action(3, 11)};
    std::vector<AgentAction> const c{action(4, 13), action(5, 13), action(6, 13)};
    outbox.add(a);
    outbox.add(b);
    outbox.add(c);
    EXPECT_EQ(heldSeqs(outbox), (std::vector<std::uint64_t>{1, 2, 3, 4, 5, 6}));
    EXPECT_EQ(outbox.held()[3].tick, atTicks(13));
}

TEST(ActionOutbox, EmptyAddChangesNothing) {
    ActionOutbox outbox;
    outbox.add({});
    EXPECT_TRUE(outbox.held().empty());
    std::vector<AgentAction> const a{action(1, 10), action(2, 11)};
    outbox.add(a);
    outbox.add({});
    EXPECT_EQ(heldSeqs(outbox), (std::vector<std::uint64_t>{1, 2}));
}

class ActionOutboxHeld : public ::testing::Test {
   protected:
    void SetUp() override {
        std::vector<AgentAction> const first{action(5, 100), action(6, 100)};
        std::vector<AgentAction> const second{action(7, 101)};
        std::vector<AgentAction> const third{action(9, 104), action(10, 104)};
        m_outbox.add(first);
        m_outbox.add(second);
        m_outbox.add(third);
    }
    ActionOutbox m_outbox;
};

TEST_F(ActionOutboxHeld, AcknowledgeBelowEverySeqDropsNothing) {
    m_outbox.acknowledge(0);
    m_outbox.acknowledge(4);
    EXPECT_EQ(heldSeqs(m_outbox), (std::vector<std::uint64_t>{5, 6, 7, 9, 10}));
}

TEST_F(ActionOutboxHeld, AcknowledgeAMiddleSeqDropsItAndAllLower) {
    m_outbox.acknowledge(7);
    EXPECT_EQ(heldSeqs(m_outbox), (std::vector<std::uint64_t>{9, 10}));
}

TEST_F(ActionOutboxHeld, AcknowledgeBetweenSeqsDropsOnlyLower) {
    m_outbox.acknowledge(8);
    EXPECT_EQ(heldSeqs(m_outbox), (std::vector<std::uint64_t>{9, 10}));
}

TEST_F(ActionOutboxHeld, EveryActionReceivedEmpties) {
    m_outbox.acknowledge(k_every_action_received);
    EXPECT_TRUE(m_outbox.held().empty());
}

TEST_F(ActionOutboxHeld, OlderAcknowledgeAfterAHigherOneDropsNothingMore) {
    m_outbox.acknowledge(6);
    m_outbox.acknowledge(5);
    m_outbox.acknowledge(0);
    EXPECT_EQ(heldSeqs(m_outbox), (std::vector<std::uint64_t>{7, 9, 10}));
}

TEST_F(ActionOutboxHeld, ExpireFollowsThePredicateBoundary) {
    // The tick-100 actions sit exactly at the window's edge, the tick-101 one a tick inside.
    TickPoint const s = atTicks(100 + k_window);
    ASSERT_TRUE(actionPastLateWindow(atTicks(100), s));
    ASSERT_FALSE(actionPastLateWindow(atTicks(101), s));
    m_outbox.expire(s);
    EXPECT_EQ(heldSeqs(m_outbox), (std::vector<std::uint64_t>{7, 9, 10}));
}

TEST_F(ActionOutboxHeld, ExpireDropsExactlyThePastOnes) {
    TickPoint const s = atTicks(103 + k_window);
    m_outbox.expire(s);
    for (AgentAction const& a : m_outbox.held()) EXPECT_FALSE(actionPastLateWindow(a.tick, s));
    EXPECT_EQ(heldSeqs(m_outbox), (std::vector<std::uint64_t>{9, 10}));
}

TEST_F(ActionOutboxHeld, ExpireBeforeAnyIsPastKeepsAll) {
    m_outbox.expire(atTicks(99 + k_window));
    m_outbox.expire(atTicks(0));
    EXPECT_EQ(heldSeqs(m_outbox), (std::vector<std::uint64_t>{5, 6, 7, 9, 10}));
}

TEST_F(ActionOutboxHeld, ExpireFarLaterEmpties) {
    m_outbox.expire(atTicks(10'000));
    EXPECT_TRUE(m_outbox.held().empty());
}

TEST_F(ActionOutboxHeld, ClearEmpties) {
    m_outbox.clear();
    EXPECT_TRUE(m_outbox.held().empty());
}

TEST_F(ActionOutboxHeld, AddAfterClearAcceptsAnySeqAboveTheCleared) {
    m_outbox.clear();
    std::vector<AgentAction> const next{action(11, 105), action(40, 105)};
    m_outbox.add(next);
    EXPECT_EQ(heldSeqs(m_outbox), (std::vector<std::uint64_t>{11, 40}));
}

TEST(ActionOutbox, AddingPastCapacityKeepsTheNewest) {
    ActionOutbox outbox;
    std::size_t const extra = 37;
    std::size_t const total = k_action_outbox_capacity + extra;
    std::uint64_t seq = 1;
    std::int64_t tick = 1;
    while (seq <= total) {
        // Batches of three, so one add can push several out at once.
        std::vector<AgentAction> batch;
        for (int i = 0; i < 3 && seq <= total; ++i) batch.push_back(action(seq++, tick));
        outbox.add(batch);
        ++tick;
        EXPECT_LE(outbox.held().size(), k_action_outbox_capacity);
    }
    ASSERT_EQ(outbox.held().size(), k_action_outbox_capacity);
    EXPECT_EQ(outbox.held().front().seq, extra + 1);
    EXPECT_EQ(outbox.held().back().seq, total);
    for (std::size_t i = 1; i < outbox.held().size(); ++i) {
        EXPECT_EQ(outbox.held()[i].seq, outbox.held()[i - 1].seq + 1);
    }
}

}  // namespace
}  // namespace unbound
