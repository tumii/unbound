/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/held_game_events.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr std::uint32_t k_gen = 5;
constexpr std::uint32_t k_u32_max = std::numeric_limits<std::uint32_t>::max();

// A batch told apart by `ordinal`; its bytes are opaque to HeldGameEvents.
Bytes batch(std::size_t ordinal) {
    return {static_cast<std::byte>(ordinal & 0xFF), static_cast<std::byte>(ordinal >> 8)};
}

struct HoldRow {
    std::uint32_t batch_generation;
    std::uint32_t held_generation;
    bool delayed;
    bool expected;
};

TEST(HeldGameEventsTest, HoldsANewerGenerationAndTheHeldOneOnlyWhileDelayed) {
    HoldRow const rows[] = {
        {k_gen - 1, k_gen, false, false}, {k_gen - 1, k_gen, true, false},
        {k_gen, k_gen, false, false},     {k_gen, k_gen, true, true},
        {k_gen + 1, k_gen, false, true},  {k_gen + 1, k_gen, true, true},
        {0, k_u32_max, false, true},      {0, k_u32_max, true, true},
        {k_u32_max, 0, false, false},     {k_u32_max, 0, true, false},
    };
    for (HoldRow const& row : rows) {
        HeldGameEvents held;
        EXPECT_EQ(held.hold(batch(1), row.batch_generation, row.held_generation, row.delayed),
                  row.expected)
            << row.batch_generation << " against " << row.held_generation << ", delayed "
            << row.delayed;
        EXPECT_EQ(held.size(), row.expected ? 1U : 0U);
    }
}

TEST(HeldGameEventsTest, TakeReturnsTheBatchesInArrivalOrderOnce) {
    HeldGameEvents held;
    for (std::size_t i : {3, 1, 2}) ASSERT_TRUE(held.hold(batch(i), k_gen + 1, k_gen, false));
    EXPECT_EQ(held.take(k_gen + 1), (std::vector<Bytes>{batch(3), batch(1), batch(2)}));
    EXPECT_EQ(held.size(), 0U);
    EXPECT_TRUE(held.take(k_gen + 1).empty());
}

TEST(HeldGameEventsTest, TakeDropsOlderBatchesAndKeepsNewerOnes) {
    HeldGameEvents held;
    ASSERT_TRUE(held.hold(batch(1), k_gen + 2, k_gen, false));
    ASSERT_TRUE(held.hold(batch(2), k_gen + 1, k_gen, false));
    ASSERT_TRUE(held.hold(batch(3), k_gen + 3, k_gen, false));
    ASSERT_TRUE(held.hold(batch(4), k_gen + 2, k_gen, false));
    EXPECT_EQ(held.take(k_gen + 2), (std::vector<Bytes>{batch(1), batch(4)}));
    EXPECT_EQ(held.size(), 1U) << "the older one is gone, the newer one waits";
    EXPECT_EQ(held.take(k_gen + 3), (std::vector<Bytes>{batch(3)}));
}

TEST(HeldGameEventsTest, TakeOrdersGenerationsAcrossTheWrap) {
    HeldGameEvents held;
    ASSERT_TRUE(held.hold(batch(1), k_u32_max, k_u32_max - 1, false));
    ASSERT_TRUE(held.hold(batch(2), 0, k_u32_max - 1, false));
    ASSERT_TRUE(held.hold(batch(3), 1, k_u32_max - 1, false));
    EXPECT_EQ(held.take(0), (std::vector<Bytes>{batch(2)}));
    EXPECT_EQ(held.size(), 1U);
    EXPECT_EQ(held.take(1), (std::vector<Bytes>{batch(3)}));
}

TEST(HeldGameEventsTest, ABatchPastTheCapacityIsDroppedButReportedAsTaken) {
    HeldGameEvents held;
    std::vector<Bytes> expected;
    for (std::size_t i = 0; i < k_held_game_event_batches; ++i) {
        ASSERT_TRUE(held.hold(batch(i), k_gen + 1, k_gen, false));
        expected.push_back(batch(i));
    }
    EXPECT_EQ(held.size(), k_held_game_event_batches);
    EXPECT_TRUE(held.hold(batch(k_held_game_event_batches), k_gen + 1, k_gen, false));
    EXPECT_EQ(held.size(), k_held_game_event_batches);
    EXPECT_FALSE(held.hold(batch(0), k_gen, k_gen, false)) << "a usable one is still handed back";
    EXPECT_EQ(held.take(k_gen + 1), expected);
}

TEST(HeldGameEventsTest, ClearDropsEverything) {
    HeldGameEvents held;
    ASSERT_TRUE(held.hold(batch(1), k_gen + 1, k_gen, false));
    ASSERT_TRUE(held.hold(batch(2), k_gen, k_gen, true));
    held.clear();
    EXPECT_EQ(held.size(), 0U);
    EXPECT_TRUE(held.take(k_gen + 1).empty());
}

}  // namespace
}  // namespace unbound
