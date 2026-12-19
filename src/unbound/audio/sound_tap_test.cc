/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_tap.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

namespace {

TEST(SoundTapTest, IsDisabledAtConstructionAndPushIsANoOp) {
    unbound::SoundTap tap;
    EXPECT_FALSE(tap.enabled());
    std::array<float, 4> const samples{0.1f, -0.1f, 0.2f, -0.2f};
    tap.push(5, samples);
    EXPECT_TRUE(tap.drain().empty());
}

TEST(SoundTapTest, EnabledPushCopiesSamplesAndTimeVerbatim) {
    unbound::SoundTap tap;
    tap.setEnabled(true);
    EXPECT_TRUE(tap.enabled());
    std::vector<float> samples{0.5f, -0.5f, 1.f, -1.f};
    tap.push(123'456, samples);
    std::vector<float> const original = samples;
    samples[0] = 0.f;  // the tap holds a copy
    std::vector<unbound::SoundTapChunk> const chunks = tap.drain();
    ASSERT_EQ(chunks.size(), 1U);
    EXPECT_EQ(chunks[0].render_ns, 123'456);
    EXPECT_EQ(chunks[0].samples, original);
}

TEST(SoundTapTest, DrainReturnsOldestFirstAndEmptiesTheQueue) {
    unbound::SoundTap tap;
    tap.setEnabled(true);
    std::array<float, 2> const a{0.1f, 0.1f};
    std::array<float, 2> const b{0.2f, 0.2f};
    tap.push(10, a);
    tap.push(20, b);
    std::vector<unbound::SoundTapChunk> const chunks = tap.drain();
    ASSERT_EQ(chunks.size(), 2U);
    EXPECT_EQ(chunks[0].render_ns, 10);
    EXPECT_EQ(chunks[1].render_ns, 20);
    EXPECT_TRUE(tap.drain().empty());
}

TEST(SoundTapTest, DisablingKeepsQueuedChunksAndStopsCopying) {
    unbound::SoundTap tap;
    tap.setEnabled(true);
    std::array<float, 2> const s{0.3f, -0.3f};
    tap.push(1, s);
    tap.setEnabled(false);
    EXPECT_FALSE(tap.enabled());
    tap.push(2, s);
    std::vector<unbound::SoundTapChunk> const chunks = tap.drain();
    ASSERT_EQ(chunks.size(), 1U);
    EXPECT_EQ(chunks[0].render_ns, 1);
}

TEST(SoundTapTest, ConcurrentPushAndDrainLoseNothing) {
    constexpr std::int64_t k_count = 5000;
    unbound::SoundTap tap;
    tap.setEnabled(true);
    std::thread pusher([&tap] {
        for (std::int64_t i = 0; i < k_count; ++i) {
            std::array<float, 2> const s{0.f, 0.f};
            tap.push(i, s);
        }
    });
    std::vector<std::int64_t> seen;
    while (static_cast<std::int64_t>(seen.size()) < k_count) {
        for (unbound::SoundTapChunk const& chunk : tap.drain()) seen.push_back(chunk.render_ns);
        std::this_thread::yield();
    }
    pusher.join();
    for (unbound::SoundTapChunk const& chunk : tap.drain()) seen.push_back(chunk.render_ns);
    ASSERT_EQ(seen.size(), static_cast<std::size_t>(k_count));
    for (std::int64_t i = 0; i < k_count; ++i) EXPECT_EQ(seen[static_cast<std::size_t>(i)], i);
}

TEST(SoundTapTest, WhileEnabledNothingIsDroppedWithoutDraining) {
    constexpr std::int64_t k_count = 20000;
    unbound::SoundTap tap;
    tap.setEnabled(true);
    std::array<float, 2> const s{0.f, 0.f};
    for (std::int64_t i = 0; i < k_count; ++i) tap.push(i, s);
    std::vector<unbound::SoundTapChunk> const chunks = tap.drain();
    ASSERT_EQ(chunks.size(), static_cast<std::size_t>(k_count));
    EXPECT_EQ(chunks.front().render_ns, 0);
    EXPECT_EQ(chunks.back().render_ns, k_count - 1);
}

// Toggling from one thread while another pushes: every chunk drained is one that was pushed,
// in push order, and the tap ends in the state last set.
TEST(SoundTapTest, TogglingWhilePushingFromAnotherThreadKeepsOrder) {
    constexpr std::int64_t k_count = 5000;
    unbound::SoundTap tap;
    std::thread pusher([&tap] {
        std::array<float, 2> const s{0.f, 0.f};
        for (std::int64_t i = 0; i < k_count; ++i) tap.push(i, s);
    });
    for (int i = 0; i < 1000; ++i) tap.setEnabled(i % 2 == 0);
    pusher.join();
    EXPECT_FALSE(tap.enabled());
    std::vector<unbound::SoundTapChunk> const chunks = tap.drain();
    EXPECT_LE(chunks.size(), static_cast<std::size_t>(k_count));
    for (std::size_t i = 1; i < chunks.size(); ++i) {
        EXPECT_LT(chunks[i - 1].render_ns, chunks[i].render_ns);
    }
}

}  // namespace
