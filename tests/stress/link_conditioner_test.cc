/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tests/stress/link_conditioner.hpp"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/fragment.hpp"

namespace unbound {
namespace {

using Clock = LinkConditioner::Clock;
using std::chrono::milliseconds;

// A message tagged with `id`; the default size fits one datagram.
std::vector<std::byte> message(std::uint32_t id, std::size_t size = 5) {
    std::vector<std::byte> m(size, std::byte{0x01});
    for (std::size_t i = 0; i < 4; ++i) m[1 + i] = static_cast<std::byte>((id >> (8 * i)) & 0xFF);
    return m;
}

std::uint32_t idOf(std::vector<std::byte> const& m) {
    std::uint32_t id = 0;
    for (std::size_t i = 0; i < 4; ++i) id |= std::to_integer<std::uint32_t>(m[1 + i]) << (8 * i);
    return id;
}

// The ids released, in release order, after `count` pushes at one instant.
std::vector<std::uint32_t> survivors(LinkConditions c, std::uint32_t seed, int count,
                                     std::size_t size = 5) {
    LinkConditioner lc(c, seed);
    Clock::time_point const t{};
    for (int i = 0; i < count; ++i) lc.push(t, message(static_cast<std::uint32_t>(i), size));
    std::vector<std::uint32_t> ids;
    for (auto const& m : lc.release(t + std::chrono::hours(1))) ids.push_back(idOf(m));
    return ids;
}

TEST(MessageLossProbability, ZeroLossIsZero) {
    EXPECT_EQ(messageLossProbability(0.0, 1), 0.0);
    EXPECT_EQ(messageLossProbability(0.0, 9), 0.0);
}

TEST(MessageLossProbability, FullLossIsOne) {
    EXPECT_EQ(messageLossProbability(100.0, 1), 1.0);
    EXPECT_EQ(messageLossProbability(100.0, 9), 1.0);
}

TEST(MessageLossProbability, NoDatagramsIsZero) {
    EXPECT_EQ(messageLossProbability(5.0, 0), 0.0);
    EXPECT_EQ(messageLossProbability(100.0, 0), 0.0);
}

TEST(MessageLossProbability, IndependentDatagramLoss) {
    EXPECT_NEAR(messageLossProbability(5.0, 1), 0.05, 1e-12);
    EXPECT_NEAR(messageLossProbability(5.0, 9), 1.0 - std::pow(0.95, 9), 1e-12);
}

TEST(MessageLossProbability, MonotoneInDatagrams) {
    for (std::size_t n = 0; n < 64; ++n) {
        EXPECT_LE(messageLossProbability(5.0, n), messageLossProbability(5.0, n + 1)) << n;
    }
}

TEST(LinkConditioner, NoConditionsReleasesAtPushTimeInPushOrder) {
    LinkConditioner lc(LinkConditions{}, 1);
    Clock::time_point const t = Clock::now();
    lc.push(t, message(7));
    auto const one = lc.release(t);
    ASSERT_EQ(one.size(), 1u);
    EXPECT_EQ(one[0], message(7));
    for (std::uint32_t i = 0; i < 5; ++i) lc.push(t, message(i));
    EXPECT_EQ(lc.held(), 5u);
    auto const many = lc.release(t);
    ASSERT_EQ(many.size(), 5u);
    for (std::uint32_t i = 0; i < 5; ++i) EXPECT_EQ(idOf(many[i]), i);
    EXPECT_EQ(lc.held(), 0u);
}

TEST(LinkConditioner, PingDelaysByHalfThePing) {
    LinkConditioner lc(LinkConditions{.ping_ms = 60}, 1);
    Clock::time_point const t = Clock::now();
    for (std::uint32_t i = 0; i < 3; ++i) lc.push(t, message(i));
    EXPECT_TRUE(lc.release(t + milliseconds(29)).empty());
    EXPECT_EQ(lc.held(), 3u);
    EXPECT_EQ(lc.release(t + milliseconds(30)).size(), 3u);
    EXPECT_EQ(lc.held(), 0u);
}

TEST(LinkConditioner, JitterReleasesWithinBandOrderedByReleaseTime) {
    LinkConditioner lc(LinkConditions{.jitter_ms = 10}, 42);
    Clock::time_point const t{};
    constexpr std::uint32_t k_count = 1000;
    for (std::uint32_t i = 0; i < k_count; ++i) lc.push(t, message(i));
    // Stepping by 1 ms: each step returns the messages that fell due in it (ties, so in push
    // order), and every message is out by t + 10 ms.
    std::vector<bool> seen(k_count, false);
    bool reordered = false;
    std::uint32_t max_released_id = 0;
    std::size_t released = 0;
    for (int ms = 0; ms <= 10; ++ms) {
        auto const out = lc.release(t + milliseconds(ms));
        for (std::size_t k = 0; k < out.size(); ++k) {
            std::uint32_t const id = idOf(out[k]);
            ASSERT_LT(id, k_count);
            EXPECT_FALSE(seen[id]) << "released twice";
            seen[id] = true;
            if (k > 0) EXPECT_LT(idOf(out[k - 1]), id) << "ties not in push order";
            if (released > 0 && id < max_released_id) reordered = true;
            if (id > max_released_id) max_released_id = id;
            ++released;
        }
    }
    EXPECT_EQ(released, k_count);
    EXPECT_EQ(lc.held(), 0u);
    EXPECT_TRUE(reordered) << "jitter never reordered two messages";
}

TEST(LinkConditioner, FullLossDropsEverything) {
    LinkConditioner lc(LinkConditions{.loss_pct = 100.0}, 3);
    Clock::time_point const t{};
    for (std::uint32_t i = 0; i < 100; ++i) {
        lc.push(t, message(i));
        EXPECT_EQ(lc.held(), 0u);
    }
    EXPECT_TRUE(lc.release(t + std::chrono::hours(1)).empty());
}

TEST(LinkConditioner, OneDatagramLossRate) {
    auto const ids = survivors(LinkConditions{.loss_pct = 5.0}, 1234, 10'000);
    std::size_t const dropped = 10'000 - ids.size();
    EXPECT_GE(dropped, 413u);
    EXPECT_LE(dropped, 587u);
}

TEST(LinkConditioner, NineDatagramLossRate) {
    std::size_t const size = 9 * k_fragment_chunk_bytes;
    ASSERT_EQ(fragmentPayload(message(0, size), 0).size(), 9u);
    auto const ids = survivors(LinkConditions{.loss_pct = 5.0}, 1234, 10'000, size);
    EXPECT_GE(ids.size(), 6109u);
    EXPECT_LE(ids.size(), 6496u);
}

TEST(LinkConditioner, SameSeedSameResultsDifferentSeedsDiffer) {
    LinkConditions const c{.ping_ms = 20, .jitter_ms = 10, .loss_pct = 50.0};
    EXPECT_EQ(survivors(c, 9, 200), survivors(c, 9, 200));
    EXPECT_NE(survivors(c, 9, 200), survivors(c, 10, 200));
}

}  // namespace
}  // namespace unbound
