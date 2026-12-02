/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/ban_list.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/server/server_command.hpp"

// server/ban_list.hpp's contract: a ban lasts k_kickban_duration_s from the call, [start, end);
// a re-ban replaces the end; uid 0 is never banned; uids are independent.
namespace unbound {
namespace {

constexpr std::int64_t k_period_ns = k_kickban_duration_s * 1'000'000'000;
constexpr std::int64_t k_t0 = 5'000'000'000;

TEST(BanListTest, AnEmptyListBansNoUid) {
    BanList const bans;
    EXPECT_FALSE(uidBanned(bans, 42, 0));
    EXPECT_FALSE(uidBanned(bans, 42, k_t0));
}

TEST(BanListTest, ABanHoldsFromItsStartUntilOneNanosecondBeforeTheEnd) {
    BanList bans;
    banUid(bans, 42, k_t0);
    EXPECT_TRUE(uidBanned(bans, 42, k_t0));
    EXPECT_TRUE(uidBanned(bans, 42, k_t0 + k_period_ns / 2));
    EXPECT_TRUE(uidBanned(bans, 42, k_t0 + k_period_ns - 1));
}

TEST(BanListTest, ABanIsOverAtItsEndAndAfter) {
    BanList bans;
    banUid(bans, 42, k_t0);
    EXPECT_FALSE(uidBanned(bans, 42, k_t0 + k_period_ns));
    EXPECT_FALSE(uidBanned(bans, 42, k_t0 + 2 * k_period_ns));
}

TEST(BanListTest, UidZeroIsNeverBanned) {
    BanList bans;
    banUid(bans, 0, k_t0);
    EXPECT_FALSE(uidBanned(bans, 0, k_t0));
    EXPECT_TRUE(bans.ends_ns.empty()) << "uid 0 is ignored";
}

TEST(BanListTest, AnUnknownUidIsNotBanned) {
    BanList bans;
    banUid(bans, 42, k_t0);
    EXPECT_FALSE(uidBanned(bans, 43, k_t0));
}

TEST(BanListTest, TwoUidsAreIndependent) {
    BanList bans;
    banUid(bans, 42, k_t0);
    banUid(bans, 43, k_t0 + k_period_ns / 2);
    std::int64_t const first_end = k_t0 + k_period_ns;
    EXPECT_FALSE(uidBanned(bans, 42, first_end));
    EXPECT_TRUE(uidBanned(bans, 43, first_end));
}

TEST(BanListTest, AReBanMovesTheEndToTheSecondCall) {
    BanList bans;
    banUid(bans, 42, k_t0);
    std::int64_t const second = k_t0 + k_period_ns / 2;
    banUid(bans, 42, second);
    EXPECT_TRUE(uidBanned(bans, 42, k_t0 + k_period_ns)) << "the first end still applies";
    EXPECT_TRUE(uidBanned(bans, 42, second + k_period_ns - 1));
    EXPECT_FALSE(uidBanned(bans, 42, second + k_period_ns));
}

}  // namespace
}  // namespace unbound
