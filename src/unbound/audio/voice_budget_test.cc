/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/voice_budget.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include "gtest/gtest.h"

namespace unbound {
namespace {

OneShotCandidate shot(VoiceClass c, double gain, std::optional<std::uint64_t> source = std::nullopt,
                      SoundKind kind = SoundKind::k_fire, std::int64_t started = 0) {
    return OneShotCandidate{.voice_class = c,
                            .audible_gain = gain,
                            .source_id = source,
                            .kind = kind,
                            .started_ns = started};
}

// A full pool of distinct-source voices of `c` at `gain`, started at their index.
std::vector<OneShotCandidate> fullPool(VoiceClass c, double gain,
                                       SoundKind kind = SoundKind::k_fire) {
    std::vector<OneShotCandidate> pool;
    for (std::size_t i = 0; i < k_max_one_shot_voices; ++i) {
        pool.push_back(shot(c, gain, 1'000 + i, kind, static_cast<std::int64_t>(i)));
    }
    return pool;
}

TEST(AdmitOneShotTest, ZeroGainIsDropped) {
    EXPECT_EQ(admitOneShot({}, shot(VoiceClass::k_announcer, 0.0)).kind, AdmissionKind::k_drop);
}

TEST(AdmitOneShotTest, EmptyPoolAdmits) {
    EXPECT_EQ(admitOneShot({}, shot(VoiceClass::k_impact, 0.1)).kind, AdmissionKind::k_admit);
}

TEST(AdmitOneShotTest, HitCueStealsItsPlayingTwinInASparsePool) {
    for (SoundKind const kind : {SoundKind::k_hit_local, SoundKind::k_hit_confirmed,
                                 SoundKind::k_hit_midair, SoundKind::k_hit_blocked}) {
        std::vector<OneShotCandidate> const active{
            shot(VoiceClass::k_fire, 0.5, 3, SoundKind::k_fire),
            shot(VoiceClass::k_feedback, 1.0, std::nullopt, kind),
        };
        Admission const a =
            admitOneShot(active, shot(VoiceClass::k_feedback, 1.0, std::nullopt, kind));
        EXPECT_EQ(a.kind, AdmissionKind::k_steal);
        EXPECT_EQ(a.victim, 1u);
    }
}

TEST(AdmitOneShotTest, HitCueStealsItsPlayingTwinInAFullPool) {
    for (SoundKind const kind : {SoundKind::k_hit_local, SoundKind::k_hit_confirmed,
                                 SoundKind::k_hit_midair, SoundKind::k_hit_blocked}) {
        std::vector<OneShotCandidate> active = fullPool(VoiceClass::k_announcer, 1.0);
        active[17] = shot(VoiceClass::k_feedback, 1.0, std::nullopt, kind, 17);
        Admission const a =
            admitOneShot(active, shot(VoiceClass::k_feedback, 1.0, std::nullopt, kind));
        EXPECT_EQ(a.kind, AdmissionKind::k_steal);
        EXPECT_EQ(a.victim, 17u);
    }
}

TEST(AdmitOneShotTest, HitLocalDoesNotStealAConfirmation) {
    std::vector<OneShotCandidate> const active{
        shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_confirmed)};
    EXPECT_EQ(admitOneShot(active,
                           shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_local))
                  .kind,
              AdmissionKind::k_admit);
}

// The ka-tching is monophonic on its own kind and never cuts a confirmation.
TEST(AdmitOneShotTest, HitMidairStealsOnlyAnotherMidair) {
    std::vector<OneShotCandidate> const active{
        shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_confirmed),
        shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_midair)};
    Admission const a = admitOneShot(
        active, shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_midair));
    EXPECT_EQ(a.kind, AdmissionKind::k_steal);
    EXPECT_EQ(a.victim, 1u);

    std::vector<OneShotCandidate> const only_confirm{
        shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_confirmed)};
    EXPECT_EQ(admitOneShot(only_confirm,
                           shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_midair))
                  .kind,
              AdmissionKind::k_admit);
}

TEST(AdmitOneShotTest, HitBlockedStealsOnlyAnotherBlocked) {
    std::vector<OneShotCandidate> const active{
        shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_confirmed),
        shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_blocked)};
    Admission const a = admitOneShot(
        active, shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_blocked));
    EXPECT_EQ(a.kind, AdmissionKind::k_steal);
    EXPECT_EQ(a.victim, 1u);

    std::vector<OneShotCandidate> const only_confirm{
        shot(VoiceClass::k_feedback, 1.0, std::nullopt, SoundKind::k_hit_confirmed)};
    EXPECT_EQ(admitOneShot(only_confirm, shot(VoiceClass::k_feedback, 1.0, std::nullopt,
                                              SoundKind::k_hit_blocked))
                  .kind,
              AdmissionKind::k_admit);
}

TEST(AdmitOneShotTest, PerSourceCapStealsTheOldestOfThatSourceAndKind) {
    std::vector<OneShotCandidate> active;
    active.push_back(shot(VoiceClass::k_fire, 1.0, 5, SoundKind::k_fire, 30));
    active.push_back(shot(VoiceClass::k_fire, 1.0, 6, SoundKind::k_fire, 1));
    active.push_back(shot(VoiceClass::k_fire, 1.0, 5, SoundKind::k_fire, 10));
    active.push_back(shot(VoiceClass::k_fire, 1.0, 5, SoundKind::k_fire, 20));
    ASSERT_EQ(k_max_voices_per_source, 3u);
    Admission const a =
        admitOneShot(active, shot(VoiceClass::k_fire, 1.0, 5, SoundKind::k_fire, 40));
    EXPECT_EQ(a.kind, AdmissionKind::k_steal);
    EXPECT_EQ(a.victim, 2u);
}

TEST(AdmitOneShotTest, PerSourceCapCountsOnlyTheSameKind) {
    std::vector<OneShotCandidate> active;
    for (std::size_t i = 0; i < k_max_voices_per_source; ++i) {
        active.push_back(shot(VoiceClass::k_explosion, 1.0, 5, SoundKind::k_explosion));
    }
    EXPECT_EQ(admitOneShot(active, shot(VoiceClass::k_fire, 1.0, 5, SoundKind::k_fire)).kind,
              AdmissionKind::k_admit);
}

TEST(AdmitOneShotTest, FullPoolStealsTheLowestClass) {
    std::vector<OneShotCandidate> active = fullPool(VoiceClass::k_fire, 1.0);
    active[4] = shot(VoiceClass::k_impact, 1.0, 77, SoundKind::k_bounce, 4);
    Admission const a =
        admitOneShot(active, shot(VoiceClass::k_explosion, 0.2, 99, SoundKind::k_explosion));
    EXPECT_EQ(a.kind, AdmissionKind::k_steal);
    EXPECT_EQ(a.victim, 4u);
}

TEST(AdmitOneShotTest, FullPoolOfEqualClassAndLouderVoicesDrops) {
    std::vector<OneShotCandidate> const active = fullPool(VoiceClass::k_fire, 0.8);
    EXPECT_EQ(admitOneShot(active, shot(VoiceClass::k_fire, 0.5, 99)).kind, AdmissionKind::k_drop);
}

TEST(AdmitOneShotTest, FullPoolOfEqualClassStealsAQuieterVoice) {
    std::vector<OneShotCandidate> active = fullPool(VoiceClass::k_fire, 0.8);
    active[9].audible_gain = 0.1;
    Admission const a = admitOneShot(active, shot(VoiceClass::k_fire, 0.5, 99));
    EXPECT_EQ(a.kind, AdmissionKind::k_steal);
    EXPECT_EQ(a.victim, 9u);
}

TEST(AdmitOneShotTest, VictimTiesBreakByStartThenIndex) {
    std::vector<OneShotCandidate> active = fullPool(VoiceClass::k_fire, 0.2);
    for (auto& c : active) c.started_ns = 100;
    active[20].started_ns = 50;
    Admission a = admitOneShot(active, shot(VoiceClass::k_fire, 0.9, 99));
    EXPECT_EQ(a.kind, AdmissionKind::k_steal);
    EXPECT_EQ(a.victim, 20u);

    active[20].started_ns = 100;
    a = admitOneShot(active, shot(VoiceClass::k_fire, 0.9, 99));
    EXPECT_EQ(a.kind, AdmissionKind::k_steal);
    EXPECT_EQ(a.victim, 0u);
}

// ---- selectLoops -----------------------------------------------------------------

constexpr std::array k_loop_kinds{LoopKind::k_jet,        LoopKind::k_attach, LoopKind::k_ski,
                                  LoopKind::k_overcharge, LoopKind::k_spin,   LoopKind::k_flyby};

TEST(SelectLoopsTest, RespectsEveryKindsCap) {
    std::vector<LoopCandidate> candidates;
    for (LoopKind const kind : k_loop_kinds) {
        for (std::uint64_t id = 0; id < 20; ++id) {
            candidates.push_back({.kind = kind, .source_id = id, .audible_gain = 0.5});
        }
    }
    std::map<LoopKind, std::size_t> picked;
    for (std::size_t const i : selectLoops(candidates)) ++picked[candidates[i].kind];
    for (LoopKind const kind : k_loop_kinds) {
        EXPECT_GT(loopCap(kind), 0u);
        EXPECT_EQ(picked[kind], loopCap(kind)) << static_cast<int>(kind);
    }
}

TEST(SelectLoopsTest, ZeroGainIsNeverPicked) {
    std::vector<LoopCandidate> const candidates{
        {.kind = LoopKind::k_jet, .source_id = 1, .audible_gain = 0.0},
        {.kind = LoopKind::k_jet, .source_id = 2, .audible_gain = 0.3},
    };
    EXPECT_EQ(selectLoops(candidates), (std::vector<std::size_t>{1}));
}

TEST(SelectLoopsTest, PicksTheLoudestAscendingIndices) {
    std::vector<LoopCandidate> candidates;
    std::size_t const cap = loopCap(LoopKind::k_ski);
    for (std::uint64_t id = 0; id < cap + 4; ++id) {
        candidates.push_back(
            {.kind = LoopKind::k_ski, .source_id = id, .audible_gain = 0.1 + 0.01 * id});
    }
    std::vector<std::size_t> expected;
    for (std::size_t i = 4; i < cap + 4; ++i) expected.push_back(i);
    EXPECT_EQ(selectLoops(candidates), expected);
}

TEST(SelectLoopsTest, TiesBreakByLowerSourceId) {
    std::vector<LoopCandidate> candidates;
    std::size_t const cap = loopCap(LoopKind::k_attach);
    for (std::uint64_t id = cap + 1; id > 0; --id) {
        candidates.push_back({.kind = LoopKind::k_attach, .source_id = id, .audible_gain = 0.5});
    }
    std::vector<std::size_t> const picked = selectLoops(candidates);
    ASSERT_EQ(picked.size(), cap);
    EXPECT_TRUE(std::is_sorted(picked.begin(), picked.end()));
    EXPECT_EQ(std::find(picked.begin(), picked.end(), 0u), picked.end());
}

}  // namespace
}  // namespace unbound

namespace unbound {
namespace {

TEST(LoopCapTest, BeamHumHoldsThreeVoices) { EXPECT_EQ(loopCap(LoopKind::k_beam_hum), 3u); }

}  // namespace
}  // namespace unbound
