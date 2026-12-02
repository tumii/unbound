/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/physics/authored_actions.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

// authored_actions.hpp: withEnergy and the AuthoredActions ledger, from the header alone.
namespace unbound {
namespace {

constexpr std::int64_t k_tick_ns = 10'000'000;
constexpr std::uint64_t k_agent = 7;
TickPoint const k_now = tickFromNanos(100 * k_tick_ns);

TickPoint ticksBefore(std::int64_t n) { return k_now - n * k_tick_ns * ns; }

AgentAction action(ActionKind kind, TickPoint tick, std::uint64_t seq) {
    AgentAction a;
    a.kind = kind;
    a.tick = tick;
    a.seq = seq;
    return a;
}

std::vector<std::uint64_t> seqs(std::vector<AgentAction const*> const& actions) {
    std::vector<std::uint64_t> out;
    for (AgentAction const* a : actions) out.push_back(a->seq);
    return out;
}

TEST(WithEnergyTest, ReplacesOnlyTheEnergy) {
    PlayerState state;
    state.live.vitals.energy = 900;
    state.live.vitals.armor = 321;
    PlayerState const out = withEnergy(state, 12);
    EXPECT_EQ(out.live.vitals.energy, 12);
    EXPECT_EQ(out.live.vitals.armor, 321);
}

TEST(AuthoredActionsLedgerTest, NullListIsInert) {
    AuthoredActions ledger(nullptr, k_now, k_agent);
    EXPECT_FALSE(ledger.applying());
    EXPECT_TRUE(ledger.takeLate(ActionKind::k_dash).empty());
    EXPECT_TRUE(ledger.takeLate(ActionKind::k_dash, ActionKind::k_jump).empty());
    EXPECT_EQ(ledger.takeInTime(ActionKind::k_dash), nullptr);
    EXPECT_FALSE(ledger.admit(nullptr, true));
    EXPECT_TRUE(ledger.performed().empty());
    EXPECT_TRUE(ledger.refuseRest().empty());
}

TEST(AuthoredActionsLedgerTest, AnEmptyListIsApplyingAndHoldsNothing) {
    std::vector<AgentAction> const empty;
    AuthoredActions ledger(&empty, k_now, k_agent);
    EXPECT_TRUE(ledger.applying());
    EXPECT_TRUE(ledger.takeLate(ActionKind::k_dash, ActionKind::k_jump).empty());
    EXPECT_EQ(ledger.takeInTime(ActionKind::k_dash), nullptr);
    EXPECT_TRUE(ledger.refuseRest().empty());
}

TEST(AuthoredActionsLedgerTest, AListIsApplying) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, k_now, 1)};
    AuthoredActions ledger(&list, k_now, k_agent);
    EXPECT_TRUE(ledger.applying());
}

TEST(AuthoredActionsLedgerTest, TakeLateOrdersByTickThenListOrderAndSkipsOtherKindsAndInTime) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, ticksBefore(1), 1),
                                           action(ActionKind::k_jump, ticksBefore(2), 2),
                                           action(ActionKind::k_dash, ticksBefore(3), 3),
                                           action(ActionKind::k_dash, ticksBefore(1), 4),
                                           action(ActionKind::k_dash, k_now, 5)};
    AuthoredActions ledger(&list, k_now, k_agent);
    EXPECT_EQ(seqs(ledger.takeLate(ActionKind::k_dash)), (std::vector<std::uint64_t>{3, 1, 4}));
}

TEST(AuthoredActionsLedgerTest, TakeLateNeverReturnsAnActionTwice) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, ticksBefore(1), 1),
                                           action(ActionKind::k_jump, ticksBefore(2), 2)};
    AuthoredActions ledger(&list, k_now, k_agent);
    EXPECT_EQ(seqs(ledger.takeLate(ActionKind::k_dash)), (std::vector<std::uint64_t>{1}));
    EXPECT_TRUE(ledger.takeLate(ActionKind::k_dash).empty());
    EXPECT_EQ(seqs(ledger.takeLate(ActionKind::k_dash, ActionKind::k_jump)),
              (std::vector<std::uint64_t>{2}));
}

TEST(AuthoredActionsLedgerTest, TakeLateOfTwoKindsMergesThemByTick) {
    std::vector<AgentAction> const list = {action(ActionKind::k_grapple_cut, ticksBefore(1), 1),
                                           action(ActionKind::k_grapple_cast, ticksBefore(3), 2),
                                           action(ActionKind::k_fire, ticksBefore(2), 3),
                                           action(ActionKind::k_grapple_cut, ticksBefore(2), 4)};
    AuthoredActions ledger(&list, k_now, k_agent);
    EXPECT_EQ(seqs(ledger.takeLate(ActionKind::k_grapple_cast, ActionKind::k_grapple_cut)),
              (std::vector<std::uint64_t>{2, 4, 1}));
}

TEST(AuthoredActionsLedgerTest, TakeInTimeReturnsTheFirstOfItsKindOnce) {
    std::vector<AgentAction> const list = {
        action(ActionKind::k_dash, ticksBefore(1), 1), action(ActionKind::k_jump, k_now, 2),
        action(ActionKind::k_dash, k_now, 3), action(ActionKind::k_dash, k_now, 4)};
    AuthoredActions ledger(&list, k_now, k_agent);
    AgentAction const* first = ledger.takeInTime(ActionKind::k_dash);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(first->seq, 3U);
    AgentAction const* second = ledger.takeInTime(ActionKind::k_dash);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(second->seq, 4U);
    EXPECT_EQ(ledger.takeInTime(ActionKind::k_dash), nullptr);
    EXPECT_EQ(ledger.takeInTime(ActionKind::k_fire), nullptr);
}

TEST(AuthoredActionsLedgerTest, AdmitRecordsPerformedInAdmissionOrderAndRefusals) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, ticksBefore(2), 1),
                                           action(ActionKind::k_dash, ticksBefore(1), 2),
                                           action(ActionKind::k_jump, k_now, 3)};
    AuthoredActions ledger(&list, k_now, k_agent);
    AgentAction const* jump = ledger.takeInTime(ActionKind::k_jump);
    std::vector<AgentAction const*> const dashes = ledger.takeLate(ActionKind::k_dash);
    ASSERT_EQ(dashes.size(), 2U);
    EXPECT_TRUE(ledger.admit(jump, true));
    EXPECT_FALSE(ledger.admit(dashes[0], false));
    EXPECT_TRUE(ledger.admit(dashes[1], true));
    ASSERT_EQ(ledger.performed().size(), 2U);
    EXPECT_EQ(ledger.performed()[0].seq, 3U);
    EXPECT_EQ(ledger.performed()[1].seq, 2U);
    std::vector<RejectedAction> const refused = ledger.refuseRest();
    ASSERT_EQ(refused.size(), 1U);
    EXPECT_EQ(refused[0].seq, 1U);
    EXPECT_EQ(refused[0].agent_id, k_agent);
    EXPECT_EQ(refused[0].reason, ActionRejectReason::k_gate_closed);
}

TEST(AuthoredActionsLedgerTest, RefuseRestRefusesEveryUntakenAfterTheAdmissionRefusals) {
    std::vector<AgentAction> const list = {
        action(ActionKind::k_fire, k_now, 1), action(ActionKind::k_dash, k_now, 2),
        action(ActionKind::k_jump, ticksBefore(1), 3), action(ActionKind::k_dash, k_now, 4)};
    AuthoredActions ledger(&list, k_now, k_agent);
    ledger.admit(ledger.takeInTime(ActionKind::k_dash), false);
    std::vector<RejectedAction> const refused = ledger.refuseRest();
    ASSERT_EQ(refused.size(), 4U);
    EXPECT_EQ(refused[0].seq, 2U);
    EXPECT_EQ(refused[1].seq, 1U);
    EXPECT_EQ(refused[2].seq, 3U);
    EXPECT_EQ(refused[3].seq, 4U);
    for (RejectedAction const& r : refused) {
        EXPECT_EQ(r.reason, ActionRejectReason::k_gate_closed);
        EXPECT_EQ(r.agent_id, k_agent);
    }
    EXPECT_TRUE(ledger.performed().empty());
}

TEST(AuthoredActionsLedgerTest, LateAndLagOf) {
    AgentAction const late = action(ActionKind::k_dash, ticksBefore(3), 1);
    AgentAction const in_time = action(ActionKind::k_dash, k_now, 2);
    std::vector<AgentAction> const list = {late, in_time};
    AuthoredActions ledger(&list, k_now, k_agent);
    EXPECT_TRUE(ledger.late(late));
    EXPECT_FALSE(ledger.late(in_time));
    EXPECT_EQ(ledger.lagOf(&late), k_now - late.tick);
    EXPECT_EQ(ledger.lagOf(&in_time), 0 * ns);
    EXPECT_EQ(ledger.lagOf(nullptr), 0 * ns);
}

TEST(AuthoredActionsForLateTest, AppliesInTickOrderAndEachGateSeesEarlierApplies) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, ticksBefore(1), 1),
                                           action(ActionKind::k_dash, ticksBefore(3), 2),
                                           action(ActionKind::k_dash, ticksBefore(1), 3),
                                           action(ActionKind::k_dash, ticksBefore(2), 4)};
    AuthoredActions ledger(&list, k_now, k_agent);
    int applied = 0;
    std::vector<int> seen_by_gate;
    std::vector<std::uint64_t> gated;
    std::vector<std::uint64_t> order;
    int const admitted = ledger.forLate(
        ActionKind::k_dash,
        [&](AgentAction const& a) {
            gated.push_back(a.seq);
            seen_by_gate.push_back(applied);
            return a.seq != 4;
        },
        [&](AgentAction const& a) {
            ++applied;
            order.push_back(a.seq);
        });
    EXPECT_EQ(gated, (std::vector<std::uint64_t>{2, 4, 1, 3}));
    EXPECT_EQ(seen_by_gate, (std::vector<int>{0, 1, 1, 2}));
    EXPECT_EQ(order, (std::vector<std::uint64_t>{2, 1, 3}));
    EXPECT_EQ(admitted, 3);
    ASSERT_EQ(ledger.performed().size(), 3U);
    EXPECT_EQ(ledger.performed()[0].seq, 2U);
    EXPECT_EQ(ledger.performed()[1].seq, 1U);
    EXPECT_EQ(ledger.performed()[2].seq, 3U);
    std::vector<RejectedAction> const refused = ledger.refuseRest();
    ASSERT_EQ(refused.size(), 1U);
    EXPECT_EQ(refused[0].seq, 4U);
    EXPECT_EQ(refused[0].agent_id, k_agent);
    EXPECT_EQ(refused[0].reason, ActionRejectReason::k_gate_closed);
}

TEST(AuthoredActionsForLateTest, LeavesInTimeActionsAndOtherKindsUntaken) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, ticksBefore(1), 1),
                                           action(ActionKind::k_dash, k_now, 2),
                                           action(ActionKind::k_jump, ticksBefore(1), 3)};
    AuthoredActions ledger(&list, k_now, k_agent);
    std::vector<std::uint64_t> gated;
    EXPECT_EQ(ledger.forLate(
                  ActionKind::k_dash,
                  [&](AgentAction const& a) {
                      gated.push_back(a.seq);
                      return true;
                  },
                  [](AgentAction const&) {}),
              1);
    EXPECT_EQ(gated, (std::vector<std::uint64_t>{1}));
    AgentAction const* in_time = ledger.takeInTime(ActionKind::k_dash);
    ASSERT_NE(in_time, nullptr);
    EXPECT_EQ(in_time->seq, 2U);
    EXPECT_EQ(seqs(ledger.takeLate(ActionKind::k_jump)), (std::vector<std::uint64_t>{3}));
}

TEST(AuthoredActionsForLateTest, NoLateActionOrAnEmptyListCallsNothingAndReturnsZero) {
    std::vector<AgentAction> const empty;
    std::vector<AgentAction> const only_in_time = {action(ActionKind::k_dash, k_now, 1)};
    for (std::vector<AgentAction> const* list : {&empty, &only_in_time}) {
        AuthoredActions ledger(list, k_now, k_agent);
        int calls = 0;
        EXPECT_EQ(ledger.forLate(
                      ActionKind::k_dash,
                      [&](AgentAction const&) {
                          ++calls;
                          return true;
                      },
                      [&](AgentAction const&) { ++calls; }),
                  0);
        EXPECT_EQ(calls, 0);
        EXPECT_TRUE(ledger.performed().empty());
    }
}

TEST(AuthoredActionsForLateTest, DecidingStepCallsNothingAndReturnsZero) {
    AuthoredActions ledger(nullptr, k_now, k_agent);
    int calls = 0;
    EXPECT_EQ(ledger.forLate(
                  ActionKind::k_dash,
                  [&](AgentAction const&) {
                      ++calls;
                      return true;
                  },
                  [&](AgentAction const&) { ++calls; }),
              0);
    EXPECT_EQ(calls, 0);
    EXPECT_TRUE(ledger.performed().empty());
    EXPECT_TRUE(ledger.refuseRest().empty());
}

TEST(AuthoredActionsForInTimeTest, NoInTimeActionReturnsFalseRecordsAndCallsNothing) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, ticksBefore(1), 1),
                                           action(ActionKind::k_jump, k_now, 2)};
    AuthoredActions ledger(&list, k_now, k_agent);
    int calls = 0;
    EXPECT_FALSE(ledger.forInTime(
        ActionKind::k_dash,
        [&](AgentAction const&) {
            ++calls;
            return true;
        },
        [&](AgentAction const&) { ++calls; }));
    EXPECT_EQ(calls, 0);
    EXPECT_TRUE(ledger.performed().empty());
    // Nothing was refused by forInTime: only the two untaken actions, in list order.
    std::vector<RejectedAction> const refused = ledger.refuseRest();
    ASSERT_EQ(refused.size(), 2U);
    EXPECT_EQ(refused[0].seq, 1U);
    EXPECT_EQ(refused[1].seq, 2U);
}

TEST(AuthoredActionsForInTimeTest, EmptyListAndDecidingStepReturnFalseAndCallNothing) {
    std::vector<AgentAction> const empty;
    for (std::vector<AgentAction> const* list : {&empty, static_cast<decltype(&empty)>(nullptr)}) {
        AuthoredActions ledger(list, k_now, k_agent);
        int calls = 0;
        EXPECT_FALSE(ledger.forInTime(
            ActionKind::k_dash,
            [&](AgentAction const&) {
                ++calls;
                return true;
            },
            [&](AgentAction const&) { ++calls; }));
        EXPECT_EQ(calls, 0);
        EXPECT_TRUE(ledger.performed().empty());
        EXPECT_TRUE(ledger.refuseRest().empty());
    }
}

TEST(AuthoredActionsForInTimeTest, AdmittedActionIsAppliedAndASecondStaysUntaken) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, k_now, 1),
                                           action(ActionKind::k_dash, k_now, 2)};
    AuthoredActions ledger(&list, k_now, k_agent);
    std::vector<std::uint64_t> applied;
    EXPECT_TRUE(ledger.forInTime(
        ActionKind::k_dash, [](AgentAction const&) { return true; },
        [&](AgentAction const& a) { applied.push_back(a.seq); }));
    EXPECT_EQ(applied, (std::vector<std::uint64_t>{1}));
    ASSERT_EQ(ledger.performed().size(), 1U);
    EXPECT_EQ(ledger.performed()[0].seq, 1U);
    std::vector<RejectedAction> const refused = ledger.refuseRest();
    ASSERT_EQ(refused.size(), 1U);
    EXPECT_EQ(refused[0].seq, 2U);
    EXPECT_EQ(refused[0].reason, ActionRejectReason::k_gate_closed);
}

TEST(AuthoredActionsForInTimeTest, ClosedGateRefusesWithoutApplying) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, k_now, 1)};
    AuthoredActions ledger(&list, k_now, k_agent);
    int applies = 0;
    EXPECT_FALSE(ledger.forInTime(
        ActionKind::k_dash, [](AgentAction const&) { return false; },
        [&](AgentAction const&) { ++applies; }));
    EXPECT_EQ(applies, 0);
    EXPECT_TRUE(ledger.performed().empty());
    std::vector<RejectedAction> const refused = ledger.refuseRest();
    ASSERT_EQ(refused.size(), 1U);
    EXPECT_EQ(refused[0].seq, 1U);
    EXPECT_EQ(refused[0].agent_id, k_agent);
    EXPECT_EQ(refused[0].reason, ActionRejectReason::k_gate_closed);
}

TEST(AuthoredActionsForKindTest, LateRunBeforeInTimeAndTheCountAddsBoth) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, k_now, 1),
                                           action(ActionKind::k_dash, ticksBefore(1), 2),
                                           action(ActionKind::k_dash, ticksBefore(2), 3)};
    AuthoredActions ledger(&list, k_now, k_agent);
    int spent = 0;
    int in_time_gate_saw = -1;
    std::vector<std::uint64_t> applied;
    int const admitted = ledger.forKind(
        ActionKind::k_dash, [](AgentAction const&) { return true; },
        [&](AgentAction const& a) {
            ++spent;
            applied.push_back(a.seq);
        },
        [&](AgentAction const&) {
            in_time_gate_saw = spent;
            return true;
        },
        [&](AgentAction const& a) { applied.push_back(a.seq); });
    EXPECT_EQ(admitted, 3);
    EXPECT_EQ(in_time_gate_saw, 2);
    EXPECT_EQ(applied, (std::vector<std::uint64_t>{3, 2, 1}));
    ASSERT_EQ(ledger.performed().size(), 3U);
    EXPECT_EQ(ledger.performed()[0].seq, 3U);
    EXPECT_EQ(ledger.performed()[1].seq, 2U);
    EXPECT_EQ(ledger.performed()[2].seq, 1U);
    EXPECT_TRUE(ledger.refuseRest().empty());
}

TEST(AuthoredActionsForKindTest, CountsOnlyAdmittedAndRecordsRefusals) {
    std::vector<AgentAction> const list = {action(ActionKind::k_dash, ticksBefore(1), 1),
                                           action(ActionKind::k_dash, ticksBefore(2), 2),
                                           action(ActionKind::k_dash, k_now, 3)};
    AuthoredActions ledger(&list, k_now, k_agent);
    int const admitted = ledger.forKind(
        ActionKind::k_dash, [](AgentAction const& a) { return a.seq == 1; },
        [](AgentAction const&) {}, [](AgentAction const&) { return false; },
        [](AgentAction const&) {});
    EXPECT_EQ(admitted, 1);
    ASSERT_EQ(ledger.performed().size(), 1U);
    EXPECT_EQ(ledger.performed()[0].seq, 1U);
    std::vector<RejectedAction> const refused = ledger.refuseRest();
    ASSERT_EQ(refused.size(), 2U);
    EXPECT_EQ(refused[0].seq, 2U);
    EXPECT_EQ(refused[1].seq, 3U);
}

TEST(AuthoredActionsForKindTest, DecidingStepCallsNothingAndReturnsZero) {
    AuthoredActions ledger(nullptr, k_now, k_agent);
    int calls = 0;
    auto gate = [&](AgentAction const&) {
        ++calls;
        return true;
    };
    auto apply = [&](AgentAction const&) { ++calls; };
    EXPECT_EQ(ledger.forKind(ActionKind::k_dash, gate, apply, gate, apply), 0);
    EXPECT_EQ(calls, 0);
    EXPECT_TRUE(ledger.performed().empty());
}

}  // namespace
}  // namespace unbound
