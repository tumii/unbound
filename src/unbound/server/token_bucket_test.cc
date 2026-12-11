/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/token_bucket.hpp"

#include <gtest/gtest.h>

#include <cstdint>

namespace unbound {
namespace {

constexpr int k_capacity = 3;
constexpr std::int64_t k_refill = 1'000;

TEST(TokenBucketTest, AFullBucketGrantsCapacityTakesAtOnceThenRefuses) {
    TokenBucket bucket{k_capacity, k_refill};
    for (int i = 0; i < k_capacity; ++i) EXPECT_TRUE(bucket.take(0)) << i;
    EXPECT_FALSE(bucket.take(0));
}

TEST(TokenBucketTest, AnEmptyBucketEarnsOneTokenPerWholeRefillFromTheFirstTake) {
    TokenBucket bucket{k_capacity, k_refill};
    std::int64_t const t = 500;
    for (int i = 0; i < k_capacity; ++i) ASSERT_TRUE(bucket.take(t));
    EXPECT_FALSE(bucket.take(t + k_refill - 1));
    EXPECT_TRUE(bucket.take(t + k_refill));
    EXPECT_FALSE(bucket.take(t + k_refill));
    EXPECT_FALSE(bucket.take(t + 2 * k_refill - 1));
    EXPECT_TRUE(bucket.take(t + 2 * k_refill));
    EXPECT_FALSE(bucket.take(t + 2 * k_refill));
}

TEST(TokenBucketTest, TwoWholeRefillsEarnTwoTokens) {
    TokenBucket bucket{k_capacity, k_refill};
    for (int i = 0; i < k_capacity; ++i) ASSERT_TRUE(bucket.take(0));
    EXPECT_TRUE(bucket.take(2 * k_refill));
    EXPECT_TRUE(bucket.take(2 * k_refill));
    EXPECT_FALSE(bucket.take(2 * k_refill));
}

TEST(TokenBucketTest, ALongIdleRestoresAtMostCapacity) {
    TokenBucket bucket{k_capacity, k_refill};
    for (int i = 0; i < k_capacity; ++i) ASSERT_TRUE(bucket.take(0));
    std::int64_t const later = 10 * k_capacity * k_refill;
    for (int i = 0; i < k_capacity; ++i) EXPECT_TRUE(bucket.take(later)) << i;
    EXPECT_FALSE(bucket.take(later));
}

TEST(TokenBucketTest, TimeSpentFullEarnsNothing) {
    TokenBucket bucket{k_capacity, k_refill};
    std::int64_t const t = 10 * k_refill;
    for (int i = 0; i < k_capacity; ++i) ASSERT_TRUE(bucket.take(t));
    EXPECT_FALSE(bucket.take(t + k_refill - 1));
}

TEST(TokenBucketTest, CapacityOneAlternatesAtTheRefillCadence) {
    TokenBucket bucket{1, k_refill};
    for (int i = 0; i < 5; ++i) {
        std::int64_t const t = i * k_refill;
        EXPECT_TRUE(bucket.take(t)) << i;
        EXPECT_FALSE(bucket.take(t)) << i;
    }
}

TEST(TokenBucketTest, AnEarlierTimeEarnsNothing) {
    TokenBucket bucket{1, k_refill};
    ASSERT_TRUE(bucket.take(5 * k_refill));
    EXPECT_FALSE(bucket.take(0));
    EXPECT_FALSE(bucket.take(6 * k_refill - 1));
    EXPECT_TRUE(bucket.take(6 * k_refill));
}

TEST(TokenBucketTest, AnEarlierTimeOnAFullBucketIsStillGranted) {
    TokenBucket bucket{2, k_refill};
    ASSERT_TRUE(bucket.take(5 * k_refill));
    EXPECT_TRUE(bucket.take(0));
    EXPECT_FALSE(bucket.take(0));
}

}  // namespace
}  // namespace unbound
