/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/voice_words.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <set>
#include <string_view>

#include "gtest/gtest.h"
#include "unbound/game/voice_line.hpp"

namespace unbound {
namespace {

using D = VoiceDirection;
using L = VoiceLineId;
using W = VoiceWord;

VoiceCall call(L line, D d1, D d2, std::uint8_t step) {
    return VoiceCall{line, VoiceAudience::k_team, VoicePlacement::k_radio, d1, d2, step};
}

VoiceClipSequence seq(L line, std::initializer_list<W> words) {
    VoiceClipSequence s;
    s.clips[s.size++] = voiceLineClip(line);
    for (W w : words) s.clips[s.size++] = voiceWordClip(w);
    return s;
}

TEST(VoiceCallClipsTest, GrabTimeWithATimeAppendsItsInWord) {
    EXPECT_EQ(voiceCallClips(call(L::k_grab_time, D::k_none, D::k_none, 8)),
              seq(L::k_grab_time, {W::k_in_40s}));
}

TEST(VoiceCallClipsTest, GrabExitWithEveryArgumentSaysExitDirectionAndTime) {
    EXPECT_EQ(voiceCallClips(call(L::k_grab_exit, D::k_west, D::k_none, 3)),
              seq(L::k_grab_exit, {W::k_exit, W::k_west, W::k_in_15s}));
}

TEST(VoiceCallClipsTest, GrabRouteReadsFromToThenTime) {
    EXPECT_EQ(voiceCallClips(call(L::k_grab_route, D::k_front, D::k_back, 4)),
              seq(L::k_grab_route, {W::k_back, W::k_to, W::k_front, W::k_in_20s}));
}

TEST(VoiceCallClipsTest, TimeStepZeroLeavesOutTheTimeOfEachGrabLine) {
    EXPECT_EQ(voiceCallClips(call(L::k_grab_time, D::k_none, D::k_none, 0)),
              seq(L::k_grab_time, {}));
    EXPECT_EQ(voiceCallClips(call(L::k_grab_exit, D::k_west, D::k_none, 0)),
              seq(L::k_grab_exit, {W::k_exit, W::k_west}));
    EXPECT_EQ(voiceCallClips(call(L::k_grab_route, D::k_left, D::k_right, 0)),
              seq(L::k_grab_route, {W::k_right, W::k_to, W::k_left}));
}

TEST(VoiceCallClipsTest, ANoneDirectionLeavesOutThatWordOnly) {
    EXPECT_EQ(voiceCallClips(call(L::k_grab_exit, D::k_none, D::k_none, 2)),
              seq(L::k_grab_exit, {W::k_exit, W::k_in_10s}));
    EXPECT_EQ(voiceCallClips(call(L::k_grab_route, D::k_none, D::k_east, 2)),
              seq(L::k_grab_route, {W::k_east, W::k_to, W::k_in_10s}));
    EXPECT_EQ(voiceCallClips(call(L::k_grab_route, D::k_east, D::k_none, 2)),
              seq(L::k_grab_route, {W::k_to, W::k_east, W::k_in_10s}));
}

TEST(VoiceCallClipsTest, ATimeStepPastTheLastLeavesOutTheTime) {
    EXPECT_EQ(voiceCallClips(call(L::k_grab_time, D::k_none, D::k_none, 10)),
              seq(L::k_grab_time, {}));
    EXPECT_EQ(voiceCallClips(call(L::k_grab_route, D::k_front, D::k_back, 10)),
              seq(L::k_grab_route, {W::k_back, W::k_to, W::k_front}));
}

TEST(VoiceCallClipsTest, TheFirstAndLastTimeStepsGiveFiveAndFortyFiveSeconds) {
    EXPECT_EQ(voiceCallClips(call(L::k_grab_time, D::k_none, D::k_none, 1)),
              seq(L::k_grab_time, {W::k_in_5s}));
    EXPECT_EQ(voiceCallClips(call(L::k_grab_time, D::k_none, D::k_none, k_voice_time_steps)),
              seq(L::k_grab_time, {W::k_in_45s}));
}

TEST(VoiceCallClipsTest, EveryOtherLineIsItsClipAloneWhateverItsArguments) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(L::k_count); ++i) {
        L const line = static_cast<L>(i);
        if (line == L::k_grab_time || line == L::k_grab_exit || line == L::k_grab_route) continue;
        EXPECT_EQ(voiceCallClips(call(line, D::k_west, D::k_front, 4)), seq(line, {})) << i;
    }
}

TEST(VoiceClipIndexTest, LineAndWordClipsAreDistinctAndCoverTheBank) {
    std::set<std::size_t> seen;
    for (std::size_t i = 0; i < static_cast<std::size_t>(L::k_count); ++i) {
        EXPECT_TRUE(seen.insert(voiceLineClip(static_cast<L>(i))).second) << i;
    }
    for (std::size_t w = 0; w < static_cast<std::size_t>(W::k_count); ++w) {
        EXPECT_TRUE(seen.insert(voiceWordClip(static_cast<W>(w))).second) << w;
    }
    ASSERT_EQ(seen.size(), k_voice_clip_count);
    EXPECT_EQ(*seen.begin(), 0U);
    EXPECT_EQ(*seen.rbegin(), k_voice_clip_count - 1);
}

TEST(VoiceWordFileTest, EveryWordFileIsDistinctPrefixedAndNoLinesFile) {
    std::set<std::string_view> lines;
    for (std::size_t i = 0; i < static_cast<std::size_t>(L::k_count); ++i) {
        lines.insert(voiceLineDescription(static_cast<L>(i)).sample_file);
    }
    std::set<std::string_view> words;
    for (std::size_t w = 0; w < static_cast<std::size_t>(W::k_count); ++w) {
        std::string_view const f = voiceWordFile(static_cast<W>(w));
        EXPECT_TRUE(f.starts_with("word_")) << f;
        EXPECT_TRUE(f.ends_with(".wav")) << f;
        EXPECT_FALSE(lines.contains(f)) << f;
        EXPECT_TRUE(words.insert(f).second) << f;
    }
    EXPECT_EQ(voiceWordFile(W::k_front), "word_front.wav");
    EXPECT_EQ(voiceWordFile(W::k_in_40s), "word_in_40s.wav");
}

TEST(VoiceClipFileTest, NamesTheLineFileThenTheWordFile) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(L::k_count); ++i) {
        L const line = static_cast<L>(i);
        EXPECT_EQ(voiceClipFile(voiceLineClip(line)), voiceLineDescription(line).sample_file) << i;
    }
    for (std::size_t w = 0; w < static_cast<std::size_t>(W::k_count); ++w) {
        W const word = static_cast<W>(w);
        EXPECT_EQ(voiceClipFile(voiceWordClip(word)), voiceWordFile(word)) << w;
    }
}

}  // namespace
}  // namespace unbound
