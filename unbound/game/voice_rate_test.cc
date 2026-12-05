/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/voice_rate.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>

#include "unbound/game/voice_line.hpp"

namespace unbound {
namespace {

TEST(VoiceLineDescriptionTest, EveryLineHasTextAndAWavSample) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(VoiceLineId::k_count); ++i) {
        auto const line = static_cast<VoiceLineId>(i);
        VoiceLineDescription const& d = voiceLineDescription(line);
        EXPECT_FALSE(d.text.empty());
        EXPECT_GT(d.sample_file.size(), std::string_view(".wav").size()) << i;
        EXPECT_TRUE(d.sample_file.ends_with(".wav")) << d.sample_file;
        EXPECT_EQ(d.sample_file.find('/'), std::string_view::npos) << d.sample_file;
    }
}

TEST(VoiceLineDescriptionTest, EverySampleFileIsUnique) {
    std::set<std::string_view> seen;
    for (std::size_t i = 0; i < static_cast<std::size_t>(VoiceLineId::k_count); ++i) {
        std::string_view const file = voiceLineDescription(static_cast<VoiceLineId>(i)).sample_file;
        EXPECT_TRUE(seen.insert(file).second) << file;
    }
}

TEST(VoiceRateTest, AnEmptyStateWaitsZero) {
    EXPECT_EQ(voiceRateWaitNs(VoiceRateState{}, 0), 0);
    EXPECT_EQ(voiceRateWaitNs(VoiceRateState{}, 123'456'789), 0);
}

TEST(VoiceRateTest, MaxLinesAtOneInstantBlockForTheWholeWindow) {
    VoiceRateState state;
    std::int64_t const t0 = 1'000'000;
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        ASSERT_EQ(voiceRateWaitNs(state, t0), 0) << i;
        recordVoiceLine(state, t0);
    }
    EXPECT_EQ(voiceRateWaitNs(state, t0), k_voice_rate_window_ns);
    EXPECT_EQ(voiceRateWaitNs(state, t0 + k_voice_rate_window_ns - 1), 1);
    EXPECT_EQ(voiceRateWaitNs(state, t0 + k_voice_rate_window_ns), 0);
}

TEST(VoiceRateTest, FewerThanMaxLinesInTheWindowWaitZero) {
    VoiceRateState state;
    for (std::size_t i = 0; i + 1 < k_voice_rate_max_lines; ++i) recordVoiceLine(state, 0);
    EXPECT_EQ(voiceRateWaitNs(state, 0), 0);
}

TEST(VoiceRateTest, LinesSpacedWindowOverMaxAreAlwaysAdmitted) {
    VoiceRateState state;
    std::int64_t const step =
        k_voice_rate_window_ns / static_cast<std::int64_t>(k_voice_rate_max_lines);
    std::int64_t now = 0;
    for (std::size_t i = 0; i < 10 * k_voice_rate_max_lines; ++i) {
        ASSERT_EQ(voiceRateWaitNs(state, now), 0) << i;
        recordVoiceLine(state, now);
        now += step;
    }
}

TEST(VoiceRateTest, EntriesLaterThanNowCountAsExpired) {
    VoiceRateState state;
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) recordVoiceLine(state, 5'000);
    ASSERT_GT(voiceRateWaitNs(state, 5'000), 0);
    EXPECT_EQ(voiceRateWaitNs(state, 4'999), 0);  // the world clock restarted
    EXPECT_EQ(voiceRateWaitNs(state, 0), 0);
}

TEST(VoiceRateTest, TheWaitCountsFromTheOldestInWindowLine) {
    VoiceRateState state;
    std::int64_t const old = 10;
    recordVoiceLine(state, old);
    for (std::size_t i = 1; i < k_voice_rate_max_lines; ++i) recordVoiceLine(state, 1'000);
    EXPECT_EQ(voiceRateWaitNs(state, 1'000), old + k_voice_rate_window_ns - 1'000);
}

TEST(VoiceRateTest, RecordingDropsOutOfWindowEntries) {
    VoiceRateState state;
    state.said_at_ns = {0, 1, 2};
    recordVoiceLine(state, k_voice_rate_window_ns + 5);
    ASSERT_EQ(state.said_at_ns.size(), 1U);
    EXPECT_EQ(state.said_at_ns.back(), k_voice_rate_window_ns + 5);
}

TEST(VoiceRateTest, RecordingNeverKeepsMoreThanMaxLines) {
    VoiceRateState state;
    std::int64_t now = 0;
    for (std::size_t i = 0; i < 4 * k_voice_rate_max_lines; ++i) {
        now += voiceRateWaitNs(state, now);  // honour the precondition
        recordVoiceLine(state, now);
        EXPECT_LE(state.said_at_ns.size(), k_voice_rate_max_lines) << i;
    }
}

}  // namespace
}  // namespace unbound
