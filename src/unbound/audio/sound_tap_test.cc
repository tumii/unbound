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

using unbound::captureChunkTimes;
using unbound::k_capture_lead_ns;
using unbound::k_capture_max_lag_ns;
using unbound::k_sound_chunk_ns;

constexpr std::int64_t k_now = 10'000'000'000;

void expectEvenSteps(std::vector<std::int64_t> const& times) {
    for (std::size_t i = 1; i < times.size(); ++i) {
        EXPECT_EQ(times[i] - times[i - 1], k_sound_chunk_ns) << i;
    }
}

TEST(CaptureChunkTimesTest, ACursorAtNowRendersUpToTheLead) {
    std::vector<std::int64_t> const t = captureChunkTimes(k_now, k_now);
    std::vector<std::int64_t> const expected{k_now, k_now + k_sound_chunk_ns};
    EXPECT_EQ(t, expected);
}

TEST(CaptureChunkTimesTest, ACursorJustInsideTheLeadRendersOneChunk) {
    std::int64_t const cursor = k_now + k_capture_lead_ns - 1;
    EXPECT_EQ(captureChunkTimes(cursor, k_now), std::vector<std::int64_t>{cursor});
}

TEST(CaptureChunkTimesTest, ACursorAtTheLeadRendersNothing) {
    EXPECT_TRUE(captureChunkTimes(k_now + k_capture_lead_ns, k_now).empty());
}

TEST(CaptureChunkTimesTest, ACursorExactlyMaxLagBehindIsKept) {
    std::int64_t const cursor = k_now - k_capture_max_lag_ns;
    std::vector<std::int64_t> const t = captureChunkTimes(cursor, k_now);
    ASSERT_FALSE(t.empty());
    EXPECT_EQ(t.front(), cursor);
    expectEvenSteps(t);
    EXPECT_LT(t.back(), k_now + k_capture_lead_ns);
    EXPECT_GE(t.back() + k_sound_chunk_ns, k_now + k_capture_lead_ns);
}

TEST(CaptureChunkTimesTest, ACursorFurtherBehindRestartsAtNow) {
    std::vector<std::int64_t> const at_now = captureChunkTimes(k_now, k_now);
    EXPECT_EQ(captureChunkTimes(k_now - k_capture_max_lag_ns - 1, k_now), at_now);
}

TEST(CaptureChunkTimesTest, ANeverStartedMixerStartsAtNow) {
    EXPECT_EQ(captureChunkTimes(0, k_now), captureChunkTimes(k_now, k_now));
}

TEST(CaptureChunkTimesTest, EveryResultIsStrictlyIncreasingInChunkSteps) {
    for (std::int64_t const cursor :
         {std::int64_t{0}, k_now - k_capture_max_lag_ns - 1, k_now - k_capture_max_lag_ns,
          k_now - 123'457, k_now, k_now + 7, k_now + k_capture_lead_ns - 1}) {
        std::vector<std::int64_t> const t = captureChunkTimes(cursor, k_now);
        for (std::size_t i = 1; i < t.size(); ++i) {
            EXPECT_GT(t[i], t[i - 1]) << cursor;
        }
        expectEvenSteps(t);
    }
}

}  // namespace
