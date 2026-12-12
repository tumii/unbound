/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/action_intake.hpp"

#include <cstdint>
#include <limits>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/state/controls.hpp"

// The host's duplicate rule (takeIfFresh) and the Welcome's seq floor (actionSeqFloor).
namespace unbound {
namespace {

constexpr std::uint64_t k_max = std::numeric_limits<std::uint64_t>::max();

std::vector<AgentAction> run(std::vector<std::uint64_t> const& seqs) {
    std::vector<AgentAction> out;
    for (std::uint64_t s : seqs) {
        AgentAction a;
        a.kind = ActionKind::k_jump;
        a.seq = s;
        out.push_back(a);
    }
    return out;
}

TEST(TakeIfFreshTest, AnEmptyRunIsNotTakenAndLeavesTheWatermark) {
    std::uint64_t taken = 7;
    EXPECT_FALSE(takeIfFresh({}, taken));
    EXPECT_EQ(taken, 7U);
}

TEST(TakeIfFreshTest, ARunAboveTheWatermarkIsTakenAndRaisesItToItsHighestSeq) {
    std::uint64_t taken = 7;
    EXPECT_TRUE(takeIfFresh(run({8, 9, 12}), taken));
    EXPECT_EQ(taken, 12U);
}

TEST(TakeIfFreshTest, AnUnsortedRunIsJudgedByItsLowestAndRaisesToItsHighest) {
    std::uint64_t taken = 7;
    EXPECT_TRUE(takeIfFresh(run({11, 8, 15, 9}), taken));
    EXPECT_EQ(taken, 15U);
    std::uint64_t other = 10;
    EXPECT_FALSE(takeIfFresh(run({20, 9, 30}), other)) << "lowest 9 is below 10";
    EXPECT_EQ(other, 10U);
}

TEST(TakeIfFreshTest, ARunWhoseLowestEqualsTheWatermarkIsADuplicate) {
    std::uint64_t taken = 7;
    EXPECT_FALSE(takeIfFresh(run({7}), taken));
    EXPECT_FALSE(takeIfFresh(run({7, 8}), taken));
    EXPECT_EQ(taken, 7U);
}

TEST(TakeIfFreshTest, ARunReachingAboveFromBelowIsRefusedWhole) {
    std::uint64_t taken = 7;
    EXPECT_FALSE(takeIfFresh(run({5, 6, 9, 10}), taken));
    EXPECT_EQ(taken, 7U);
}

TEST(TakeIfFreshTest, AFreshWatermarkTakesSeqOne) {
    std::uint64_t taken = 0;
    EXPECT_TRUE(takeIfFresh(run({1}), taken));
    EXPECT_EQ(taken, 1U);
}

TEST(TakeIfFreshTest, ASecondCopyOfATakenRunIsRefusedAndALaterRunIsTaken) {
    std::uint64_t taken = 0;
    std::vector<AgentAction> const a = run({1, 2});
    std::vector<AgentAction> const b = run({3});
    EXPECT_TRUE(takeIfFresh(a, taken));
    EXPECT_FALSE(takeIfFresh(a, taken));
    EXPECT_TRUE(takeIfFresh(b, taken));
    EXPECT_FALSE(takeIfFresh(a, taken)) << "a reordered copy behind a later run";
    EXPECT_FALSE(takeIfFresh(b, taken));
    EXPECT_EQ(taken, 3U);
}

TEST(TakeIfFreshTest, AHostileTopSeqSaturatesTheWatermarkAndRefusesEverythingAfter) {
    std::uint64_t taken = 4;
    EXPECT_TRUE(takeIfFresh(run({k_max}), taken));
    EXPECT_EQ(taken, k_max);
    EXPECT_FALSE(takeIfFresh(run({k_max}), taken));
    EXPECT_FALSE(takeIfFresh(run({5}), taken));
    EXPECT_EQ(taken, k_max);
}

TEST(ActionSeqFloorTest, IsTheWatermarkPlusOne) {
    EXPECT_EQ(actionSeqFloor(0), 1U);
    EXPECT_EQ(actionSeqFloor(41), 42U);
    EXPECT_EQ(actionSeqFloor(k_max - 1), k_max);
}

TEST(ActionSeqFloorTest, SaturatesAtTheTopInsteadOfWrapping) {
    EXPECT_EQ(actionSeqFloor(k_max), k_max);
    static_assert(actionSeqFloor(k_max) == k_max);
    static_assert(actionSeqFloor(0) == 1);
}

}  // namespace
}  // namespace unbound
