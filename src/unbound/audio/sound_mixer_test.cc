/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_mixer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <stop_token>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/spatial.hpp"
#include "src/unbound/audio/synth.hpp"
#include "src/unbound/audio/voice_budget.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_words.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr int k_rate = 48'000;
constexpr int k_ms = k_rate / 1000;
constexpr std::int64_t k_ms_ns = 1'000'000;
constexpr std::int64_t k_t0 = 1'000'000'000;

SoundEvent hitLocal() { return SoundEvent{.kind = SoundKind::k_hit_local}; }

SoundEvent fireFrom(std::uint64_t source, SoundVec3 position = {1'000.0, 0.0, 0.0}) {
    return SoundEvent{.kind = SoundKind::k_fire,
                      .origin = SoundOrigin::k_remote,
                      .weapon = WeaponType::k_pistol,
                      .source_id = source,
                      .source_position = position};
}

LoopSource jet(std::uint64_t id, SoundVec3 position = {1'000.0, 0.0, 0.0}) {
    return LoopSource{.source_id = id, .kind = LoopKind::k_jet, .owner = id, .position = position};
}

SoundScene sceneOf(std::vector<LoopSource> loops, std::int64_t stamp_ns, double rate = 1.0,
                   std::int64_t epoch_ns = 0) {
    return SoundScene{.tape = {.rate = rate, .epoch_ns = epoch_ns},
                      .stamp_ns = stamp_ns,
                      .loops = std::move(loops)};
}

bool allZero(std::vector<float> const& v, std::size_t from = 0) {
    return std::all_of(v.begin() + static_cast<std::ptrdiff_t>(from), v.end(),
                       [](float s) { return s == 0.0F; });
}

TEST(SoundMixerTest, UnplacedCueRendersItsRecipeOnBothChannelsThenLeaves) {
    SoundMixer mixer(k_rate);
    mixer.push(hitLocal());
    ASSERT_EQ(mixer.oneShotVoices().size(), 1u);
    std::vector<float> const pcm = renderRecipe(cueRecipe(hitLocal()), k_rate);
    std::vector<float> const out = mixer.renderChunk(k_t0, static_cast<int>(pcm.size()) + 100);
    for (std::size_t i = 0; i < pcm.size(); ++i) {
        ASSERT_NEAR(out[2 * i], pcm[i], 1e-5F) << i;
        ASSERT_NEAR(out[2 * i + 1], pcm[i], 1e-5F) << i;
    }
    EXPECT_TRUE(allZero(out, 2 * pcm.size()));
    EXPECT_TRUE(mixer.oneShotVoices().empty());
}

TEST(SoundMixerTest, OlderEpochIsNotAdmitted) {
    SoundMixer mixer(k_rate);
    mixer.setScene(sceneOf({}, k_t0, 1.0, 500));
    EXPECT_EQ(mixer.epochNs(), 500);
    SoundEvent stale = hitLocal();
    stale.tape_epoch_ns = 400;
    mixer.push(stale);
    EXPECT_TRUE(mixer.oneShotVoices().empty());
    SoundEvent current = hitLocal();
    current.tape_epoch_ns = 500;
    mixer.push(current);
    EXPECT_EQ(mixer.oneShotVoices().size(), 1u);
}

TEST(SoundMixerTest, NewerEpochSceneStopsPlayingOneShotsWithin10Ms) {
    SoundMixer mixer(k_rate);
    SoundEvent capture{.kind = SoundKind::k_flag_capture};
    ASSERT_GT(cueDurationNs(capture), 100 * k_ms_ns);
    mixer.push(capture);
    std::vector<float> const playing = mixer.renderChunk(k_t0, 20 * k_ms);
    EXPECT_FALSE(allZero(playing));
    mixer.setScene(sceneOf({}, k_t0, 1.0, k_t0));
    EXPECT_TRUE(mixer.oneShotVoices().empty());
    (void)mixer.renderChunk(k_t0 + 20 * k_ms_ns, 10 * k_ms + 1);
    EXPECT_TRUE(allZero(mixer.renderChunk(k_t0 + 31 * k_ms_ns, 20 * k_ms)));
}

TEST(SoundMixerTest, ReverseTapePlaysTheReversedPcm) {
    SoundMixer mixer(k_rate);
    mixer.setScene(sceneOf({}, k_t0, -1.0));
    SoundEvent reversed = hitLocal();
    reversed.reversed = true;
    mixer.push(reversed);
    std::vector<float> const pcm = renderRecipe(cueRecipe(hitLocal()), k_rate);
    std::vector<float> const out = mixer.renderChunk(k_t0, static_cast<int>(pcm.size()));
    std::size_t const n = pcm.size();
    for (std::size_t i = 0; i < n; ++i) ASSERT_NEAR(out[2 * i], pcm[n - 1 - i], 1e-5F) << i;
}

TEST(SoundMixerTest, PausedTapeKeepsTheVoiceSilent) {
    SoundMixer mixer(k_rate);
    mixer.setScene(sceneOf({}, k_t0, 0.0));
    mixer.push(hitLocal());
    std::vector<float> const out = mixer.renderChunk(k_t0, 100 * k_ms);
    EXPECT_TRUE(allZero(out, 2u * 5u * k_ms + 2u));
    EXPECT_EQ(mixer.oneShotVoices().size(), 1u);
}

TEST(SoundMixerTest, OneSourceHoldsAtMostItsCap) {
    SoundMixer mixer(k_rate);
    for (int i = 0; i < 100; ++i) mixer.push(fireFrom(5));
    EXPECT_LE(mixer.oneShotVoices().size(), k_max_voices_per_source);
    EXPECT_GE(mixer.oneShotVoices().size(), 1u);
}

TEST(SoundMixerTest, FullPoolAdmitsAnExplosion) {
    SoundMixer mixer(k_rate);
    for (std::uint64_t s = 0; s < k_max_one_shot_voices; ++s) mixer.push(fireFrom(100 + s));
    ASSERT_EQ(mixer.oneShotVoices().size(), k_max_one_shot_voices);
    mixer.push(SoundEvent{.kind = SoundKind::k_explosion,
                          .weapon = WeaponType::k_grenade_impact_explosive,
                          .source_id = 7,
                          .source_position = {1'000.0, 0.0, 0.0}});
    std::vector<OneShotVoiceInfo> const voices = mixer.oneShotVoices();
    EXPECT_LE(voices.size(), k_max_one_shot_voices);
    EXPECT_TRUE(std::any_of(voices.begin(), voices.end(), [](OneShotVoiceInfo const& v) {
        return v.kind == SoundKind::k_explosion;
    }));
}

TEST(SoundMixerTest, HitCuesAreMonophonic) {
    SoundMixer mixer(k_rate);
    mixer.push(hitLocal());
    mixer.push(hitLocal());
    EXPECT_EQ(mixer.oneShotVoices().size(), 1u);
}

TEST(SoundMixerTest, LoopSurvivesAbsenceShorterThanTheGrace) {
    SoundMixer mixer(k_rate);
    mixer.setScene(sceneOf({jet(1)}, k_t0));
    ASSERT_EQ(mixer.loopVoices().size(), 1u);
    EXPECT_EQ(mixer.loopVoices()[0].kind, LoopKind::k_jet);
    EXPECT_FALSE(mixer.loopVoices()[0].releasing);

    mixer.setScene(sceneOf({}, k_t0 + 10 * k_ms_ns));
    mixer.setScene(sceneOf({}, k_t0 + 10 * k_ms_ns + k_loop_grace_ns / 2));
    ASSERT_EQ(mixer.loopVoices().size(), 1u);
    EXPECT_FALSE(mixer.loopVoices()[0].releasing);

    mixer.setScene(sceneOf({jet(1)}, k_t0 + 20 * k_ms_ns + k_loop_grace_ns / 2));
    ASSERT_EQ(mixer.loopVoices().size(), 1u);
    EXPECT_FALSE(mixer.loopVoices()[0].releasing);
}

TEST(SoundMixerTest, LoopReleasesAfterTheGrace) {
    SoundMixer mixer(k_rate);
    mixer.setScene(sceneOf({jet(1)}, k_t0));
    mixer.setScene(sceneOf({}, k_t0 + 10 * k_ms_ns));
    mixer.setScene(sceneOf({}, k_t0 + 20 * k_ms_ns + k_loop_grace_ns));
    std::vector<LoopVoiceInfo> const loops = mixer.loopVoices();
    EXPECT_TRUE(loops.empty() || loops[0].releasing);
}

TEST(SoundMixerTest, PausedTapeReleasesAbsentLoopsAtOnce) {
    SoundMixer mixer(k_rate);
    mixer.setScene(sceneOf({jet(1)}, k_t0));
    mixer.setScene(sceneOf({}, k_t0 + k_ms_ns, 0.0));
    std::vector<LoopVoiceInfo> const loops = mixer.loopVoices();
    EXPECT_TRUE(loops.empty() || loops[0].releasing);
}

TEST(SoundMixerTest, OwnFlybyIsNeverVoiced) {
    SoundMixer mixer(k_rate);
    mixer.setListener(ListenerPose{.agent_id = 3});
    LoopSource own{.source_id = 50,
                   .kind = LoopKind::k_flyby,
                   .weapon = WeaponType::k_disc_launcher_m,
                   .owner = 3,
                   .position = {500.0, 0.0, 0.0},
                   .velocity = {-50'000.0, 0.0, 0.0}};
    LoopSource other = own;
    other.source_id = 51;
    other.owner = 4;
    mixer.setScene(sceneOf({own, other}, k_t0));
    std::vector<LoopVoiceInfo> const loops = mixer.loopVoices();
    ASSERT_EQ(loops.size(), 1u);
    EXPECT_EQ(loops[0].source_id, 51u);
    EXPECT_EQ(loops[0].kind, LoopKind::k_flyby);
}

TEST(SoundMixerTest, IdleSpinWithoutAVoiceGetsNone) {
    SoundMixer mixer(k_rate);
    LoopSource spin{.source_id = 2,
                    .kind = LoopKind::k_spin,
                    .weapon = WeaponType::k_chaingun_l,
                    .owner = 2,
                    .position = {1'000.0, 0.0, 0.0},
                    .spin_levels = {0.0, 0.0}};
    mixer.setScene(sceneOf({spin}, k_t0));
    EXPECT_TRUE(mixer.loopVoices().empty());
    spin.spin_levels = {0.5, 0.5};
    mixer.setScene(sceneOf({spin}, k_t0 + 10 * k_ms_ns));
    EXPECT_EQ(mixer.loopVoices().size(), 1u);
}

TEST(SoundMixerTest, LoopCountPerKindIsCapped) {
    SoundMixer mixer(k_rate);
    std::vector<LoopSource> loops;
    for (std::uint64_t id = 1; id <= 20; ++id) {
        loops.push_back(jet(id, {1'000.0 * static_cast<double>(id), 0.0, 0.0}));
        LoopSource ski = jet(id, {1'000.0 * static_cast<double>(id), 0.0, 0.0});
        ski.kind = LoopKind::k_ski;
        loops.push_back(ski);
    }
    mixer.setScene(sceneOf(loops, k_t0));
    std::map<LoopKind, std::size_t> counts;
    for (LoopVoiceInfo const& v : mixer.loopVoices()) ++counts[v.kind];
    EXPECT_EQ(counts[LoopKind::k_jet], loopCap(LoopKind::k_jet));
    EXPECT_EQ(counts[LoopKind::k_ski], loopCap(LoopKind::k_ski));
}

std::size_t countKind(SoundMixer const& mixer, LoopKind kind) {
    std::vector<LoopVoiceInfo> const voices = mixer.loopVoices();
    return static_cast<std::size_t>(std::count_if(
        voices.begin(), voices.end(), [kind](LoopVoiceInfo const& v) { return v.kind == kind; }));
}

std::optional<LoopVoiceInfo> voiceOf(SoundMixer const& mixer, std::uint64_t id, LoopKind kind) {
    for (LoopVoiceInfo const& v : mixer.loopVoices()) {
        if (v.source_id == id && v.kind == kind) return v;
    }
    return std::nullopt;
}

TEST(SoundMixerTest, NewcomerAtTheCapGetsNoVoiceAndTheQuietestGraceVoiceReleases) {
    std::size_t const cap = loopCap(LoopKind::k_jet);
    ASSERT_GE(cap, 2u);
    auto far = [](std::uint64_t id) {
        return SoundVec3{20'000.0 * static_cast<double>(id), 0.0, 0.0};
    };
    std::uint64_t const louder_grace = cap - 1;
    std::uint64_t const quieter_grace = cap;
    ASSERT_GT(spatialize(ListenerPose{}, far(louder_grace)).gain,
              spatialize(ListenerPose{}, far(quieter_grace)).gain);

    SoundMixer mixer(k_rate);
    std::vector<LoopSource> all;
    for (std::uint64_t id = 1; id <= cap; ++id) all.push_back(jet(id, far(id)));
    mixer.setScene(sceneOf(all, k_t0));
    ASSERT_EQ(countKind(mixer, LoopKind::k_jet), cap);
    std::int64_t now = k_t0;
    (void)mixer.renderChunk(now, 10 * k_ms);
    now += 10 * k_ms_ns;

    constexpr std::uint64_t k_newcomer = 1'000;
    std::vector<LoopSource> next(all.begin(), all.end() - 2);
    next.push_back(jet(k_newcomer, {1'000.0, 0.0, 0.0}));
    EXPECT_FALSE(mixer.newcomerWaiting());
    mixer.setScene(sceneOf(next, k_t0 + 10 * k_ms_ns));

    EXPECT_FALSE(voiceOf(mixer, k_newcomer, LoopKind::k_jet).has_value());
    EXPECT_TRUE(mixer.newcomerWaiting());
    std::optional<LoopVoiceInfo> const quieter = voiceOf(mixer, quieter_grace, LoopKind::k_jet);
    ASSERT_TRUE(quieter.has_value());
    EXPECT_TRUE(quieter->releasing);
    std::optional<LoopVoiceInfo> const louder = voiceOf(mixer, louder_grace, LoopKind::k_jet);
    ASSERT_TRUE(louder.has_value());
    EXPECT_FALSE(louder->releasing);
    EXPECT_LE(countKind(mixer, LoopKind::k_jet), cap);

    for (int i = 0; i < 500 && voiceOf(mixer, quieter_grace, LoopKind::k_jet).has_value(); ++i) {
        mixer.setScene(sceneOf(next, k_t0 + 10 * k_ms_ns));
        if (voiceOf(mixer, quieter_grace, LoopKind::k_jet).has_value()) {
            EXPECT_FALSE(voiceOf(mixer, k_newcomer, LoopKind::k_jet).has_value()) << i;
        }
        std::optional<LoopVoiceInfo> const still = voiceOf(mixer, louder_grace, LoopKind::k_jet);
        ASSERT_TRUE(still.has_value()) << i;
        EXPECT_FALSE(still->releasing) << i;
        EXPECT_LE(countKind(mixer, LoopKind::k_jet), cap);
        (void)mixer.renderChunk(now, 10 * k_ms);
        now += 10 * k_ms_ns;
    }
    ASSERT_FALSE(voiceOf(mixer, quieter_grace, LoopKind::k_jet).has_value());

    mixer.setScene(sceneOf(next, k_t0 + 20 * k_ms_ns));
    EXPECT_TRUE(voiceOf(mixer, k_newcomer, LoopKind::k_jet).has_value());
    EXPECT_FALSE(mixer.newcomerWaiting());
    std::optional<LoopVoiceInfo> const louder_after = voiceOf(mixer, louder_grace, LoopKind::k_jet);
    ASSERT_TRUE(louder_after.has_value());
    EXPECT_FALSE(louder_after->releasing);
    EXPECT_LE(countKind(mixer, LoopKind::k_jet), cap);
}

TEST(SoundMixerTest, TwoNewcomersInTheSceneThatFillsTheCapReleaseExactlyTheTwoQuietestGraceVoices) {
    std::size_t const cap = loopCap(LoopKind::k_jet);
    ASSERT_GE(cap, 3u);
    auto far = [](std::uint64_t id) {
        return SoundVec3{5'000.0 * static_cast<double>(id), 0.0, 0.0};
    };
    std::uint64_t const loudest_grace = cap - 2;
    ASSERT_GT(spatialize(ListenerPose{}, far(loudest_grace)).gain,
              spatialize(ListenerPose{}, far(cap - 1)).gain);
    ASSERT_GT(spatialize(ListenerPose{}, far(cap - 1)).gain,
              spatialize(ListenerPose{}, far(cap)).gain);
    ASSERT_GT(spatialize(ListenerPose{}, far(cap)).gain, 0.0F);

    SoundMixer mixer(k_rate);
    std::vector<LoopSource> all;
    for (std::uint64_t id = 1; id <= cap; ++id) all.push_back(jet(id, far(id)));
    mixer.setScene(sceneOf(all, k_t0));
    ASSERT_EQ(countKind(mixer, LoopKind::k_jet), cap);

    std::vector<LoopSource> next(all.begin(), all.end() - 3);
    next.push_back(jet(1'000, {1'000.0, 0.0, 0.0}));
    next.push_back(jet(1'001, {1'500.0, 0.0, 0.0}));
    auto const released_or_gone = [&](std::uint64_t id) {
        std::optional<LoopVoiceInfo> const v = voiceOf(mixer, id, LoopKind::k_jet);
        return !v.has_value() || v->releasing;
    };

    std::int64_t now = k_t0;
    for (int again = 0; again < 4; ++again) {
        mixer.setScene(sceneOf(next, k_t0 + 10 * k_ms_ns));
        if (again == 0) EXPECT_FALSE(voiceOf(mixer, 1'000, LoopKind::k_jet).has_value());
        if (again == 0) EXPECT_FALSE(voiceOf(mixer, 1'001, LoopKind::k_jet).has_value());
        EXPECT_TRUE(released_or_gone(cap - 1)) << again;
        EXPECT_TRUE(released_or_gone(cap)) << again;
        std::optional<LoopVoiceInfo> const loudest = voiceOf(mixer, loudest_grace, LoopKind::k_jet);
        ASSERT_TRUE(loudest.has_value()) << again;
        EXPECT_FALSE(loudest->releasing) << again;
        EXPECT_LE(countKind(mixer, LoopKind::k_jet), cap);
        (void)mixer.renderChunk(now, 10 * k_ms);
        now += 10 * k_ms_ns;
    }
}

TEST(SoundMixerTest, TwoNewcomersAtTheCapWaitWhileTheTwoQuietestGraceVoicesFade) {
    std::size_t const cap = loopCap(LoopKind::k_jet);
    ASSERT_GE(cap, 3u);
    auto far = [](std::uint64_t id) {
        return SoundVec3{5'000.0 * static_cast<double>(id), 0.0, 0.0};
    };
    std::uint64_t const loudest_grace = cap - 2;
    ASSERT_GT(spatialize(ListenerPose{}, far(loudest_grace)).gain,
              spatialize(ListenerPose{}, far(cap - 1)).gain);
    ASSERT_GT(spatialize(ListenerPose{}, far(cap - 1)).gain,
              spatialize(ListenerPose{}, far(cap)).gain);
    ASSERT_GT(spatialize(ListenerPose{}, far(cap)).gain, 0.0F);

    SoundMixer mixer(k_rate);
    std::vector<LoopSource> all;
    for (std::uint64_t id = 1; id <= cap; ++id) all.push_back(jet(id, far(id)));
    mixer.setScene(sceneOf(all, k_t0));
    ASSERT_EQ(countKind(mixer, LoopKind::k_jet), cap);
    std::int64_t now = k_t0;
    (void)mixer.renderChunk(now, 10 * k_ms);
    now += 10 * k_ms_ns;

    std::vector<LoopSource> next(all.begin(), all.end() - 3);
    next.push_back(jet(1'000, {1'000.0, 0.0, 0.0}));
    next.push_back(jet(1'001, {1'500.0, 0.0, 0.0}));
    auto const released_or_gone = [&](std::uint64_t id) {
        std::optional<LoopVoiceInfo> const v = voiceOf(mixer, id, LoopKind::k_jet);
        return !v.has_value() || v->releasing;
    };

    for (int again = 0; again < 500; ++again) {
        mixer.setScene(sceneOf(next, k_t0 + 10 * k_ms_ns));
        bool const fading = voiceOf(mixer, cap - 1, LoopKind::k_jet).has_value() &&
                            voiceOf(mixer, cap, LoopKind::k_jet).has_value();
        if (again == 0) EXPECT_TRUE(fading);
        if (fading) EXPECT_FALSE(voiceOf(mixer, 1'000, LoopKind::k_jet).has_value()) << again;
        if (fading) EXPECT_FALSE(voiceOf(mixer, 1'001, LoopKind::k_jet).has_value()) << again;
        EXPECT_TRUE(released_or_gone(cap - 1)) << again;
        EXPECT_TRUE(released_or_gone(cap)) << again;
        std::optional<LoopVoiceInfo> const loudest = voiceOf(mixer, loudest_grace, LoopKind::k_jet);
        ASSERT_TRUE(loudest.has_value()) << again;
        EXPECT_FALSE(loudest->releasing) << again;
        EXPECT_LE(countKind(mixer, LoopKind::k_jet), cap);
        (void)mixer.renderChunk(now, 10 * k_ms);
        now += 10 * k_ms_ns;
        if (!voiceOf(mixer, cap - 1, LoopKind::k_jet).has_value() &&
            !voiceOf(mixer, cap, LoopKind::k_jet).has_value()) {
            break;
        }
    }
    ASSERT_FALSE(voiceOf(mixer, cap - 1, LoopKind::k_jet).has_value());
    ASSERT_FALSE(voiceOf(mixer, cap, LoopKind::k_jet).has_value());

    mixer.setScene(sceneOf(next, k_t0 + 20 * k_ms_ns));
    EXPECT_TRUE(voiceOf(mixer, 1'000, LoopKind::k_jet).has_value());
    EXPECT_TRUE(voiceOf(mixer, 1'001, LoopKind::k_jet).has_value());
    std::optional<LoopVoiceInfo> const loudest = voiceOf(mixer, loudest_grace, LoopKind::k_jet);
    ASSERT_TRUE(loudest.has_value());
    EXPECT_FALSE(loudest->releasing);
    EXPECT_LE(countKind(mixer, LoopKind::k_jet), cap);
}

TEST(SoundMixerTest, LoopVoicesPerKindNeverExceedTheCapAcrossChangingSelections) {
    SoundMixer mixer(k_rate);
    std::uint64_t state = 12345;
    auto next = [&state] {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return state >> 33;
    };
    std::int64_t stamp = k_t0;
    std::int64_t now = k_t0;
    for (int step = 0; step < 200; ++step) {
        std::vector<LoopSource> loops;
        for (std::uint64_t id = 1; id <= 30; ++id) {
            if (next() % 3 == 0) continue;
            SoundVec3 const at{500.0 + static_cast<double>(next() % 60'000), 0.0, 0.0};
            LoopSource source = jet(id, at);
            if (id % 2 == 0) source.kind = LoopKind::k_ski;
            loops.push_back(source);
        }
        stamp += (step % 17 == 0) ? k_loop_grace_ns + 10 * k_ms_ns : 10 * k_ms_ns;
        mixer.setScene(sceneOf(loops, stamp));
        EXPECT_LE(countKind(mixer, LoopKind::k_jet), loopCap(LoopKind::k_jet)) << step;
        EXPECT_LE(countKind(mixer, LoopKind::k_ski), loopCap(LoopKind::k_ski)) << step;
        (void)mixer.renderChunk(now, 10 * k_ms);
        now += 10 * k_ms_ns;
        EXPECT_LE(countKind(mixer, LoopKind::k_jet), loopCap(LoopKind::k_jet)) << step;
        EXPECT_LE(countKind(mixer, LoopKind::k_ski), loopCap(LoopKind::k_ski)) << step;
    }
}

float peakOf(std::vector<float> const& v) {
    float peak = 0.0F;
    for (float const x : v) peak = std::max(peak, std::abs(x));
    return peak;
}

// Renders `event` alone on a fresh mixer with `volumes`, long enough for the whole cue.
std::vector<float> renderAlone(SoundEvent const& event, SoundKindVolumes volumes) {
    SoundMixer mixer(k_rate);
    mixer.setKindVolumes(volumes);
    mixer.push(event);
    int const samples = static_cast<int>(cueDurationNs(event) / (1'000'000'000 / k_rate)) + 100;
    return mixer.renderChunk(k_t0, samples);
}

TEST(SoundMixerTest, HitConfirmedVolumeScalesTheKillNote) {
    SoundEvent const kill{.kind = SoundKind::k_kill};
    float const full = peakOf(renderAlone(kill, SoundKindVolumes{}));
    float const half = peakOf(renderAlone(kill, SoundKindVolumes{.hit_confirmed = 0.5F}));
    ASSERT_GT(full, 0.0F);
    ASSERT_LT(full, 1.0F);
    EXPECT_NEAR(half / full, 0.5F, 1e-3F);
}

TEST(SoundMixerTest, HitConfirmedVolumeScalesTheBlockedCueAndNoOtherVolumeDoes) {
    SoundEvent const blocked{.kind = SoundKind::k_hit_blocked};
    std::vector<float> const full = renderAlone(blocked, SoundKindVolumes{});
    float const half = peakOf(renderAlone(blocked, SoundKindVolumes{.hit_confirmed = 0.5F}));
    ASSERT_GT(peakOf(full), 0.0F);
    ASSERT_LT(peakOf(full), 1.0F);
    EXPECT_NEAR(half / peakOf(full), 0.5F, 1e-3F);
    std::vector<float> const others = renderAlone(
        blocked, SoundKindVolumes{.hit_local = 0.25F, .hurt = 0.25F, .voice_line = 0.25F});
    ASSERT_EQ(full.size(), others.size());
    for (std::size_t i = 0; i < full.size(); ++i) ASSERT_FLOAT_EQ(full[i], others[i]) << i;
}

TEST(SoundMixerTest, DeathIgnoresEveryKindVolume) {
    SoundEvent const death{.kind = SoundKind::k_death};
    std::vector<float> const full = renderAlone(death, SoundKindVolumes{});
    std::vector<float> const quiet = renderAlone(
        death, SoundKindVolumes{.hit_local = 0.25F, .hit_confirmed = 0.25F, .hurt = 0.25F});
    ASSERT_GT(peakOf(full), 0.0F);
    ASSERT_EQ(full.size(), quiet.size());
    for (std::size_t i = 0; i < full.size(); ++i) ASSERT_FLOAT_EQ(full[i], quiet[i]) << i;
}

// The event's own flag decides the direction, not the tape rate when it was pushed.
TEST(SoundMixerTest, AReversedEventPushedAtAPausedSceneOfItsEpochPlaysReversed) {
    std::vector<float> const pcm = renderRecipe(cueRecipe(hitLocal()), k_rate);
    std::size_t const n = pcm.size();
    auto render = [&](bool reversed) {
        SoundMixer mixer(k_rate);
        mixer.setScene(sceneOf({}, k_t0, 0.0, 300));
        SoundEvent e = hitLocal();
        e.tape_epoch_ns = 300;
        e.reversed = reversed;
        mixer.push(e);
        EXPECT_EQ(mixer.oneShotVoices().size(), 1u);
        mixer.setScene(sceneOf({}, k_t0, 1.0, 300));
        return mixer.renderChunk(k_t0, static_cast<int>(n));
    };
    std::vector<float> const backward = render(true);
    std::vector<float> const forward = render(false);
    ASSERT_GE(backward.size(), 2 * n);
    ASSERT_GE(forward.size(), 2 * n);
    bool differ = false;
    for (std::size_t i = 0; i < n; ++i) {
        ASSERT_NEAR(forward[2 * i], pcm[i], 1e-5F) << i;
        ASSERT_NEAR(backward[2 * i], pcm[n - 1 - i], 1e-5F) << i;
        differ = differ || std::abs(forward[2 * i] - backward[2 * i]) > 1e-5F;
    }
    EXPECT_TRUE(differ);
}

// The crowd case: idle chaingun holders that once spun hold every k_spin slot; a far holder that
// spins must still get a voice once their grace and release have run out.
TEST(SoundMixerTest, IdleSpinHoldersYieldTheirSlotsToASpinningFarHolder) {
    std::size_t const cap = loopCap(LoopKind::k_spin);
    ASSERT_GE(cap, 1u);
    for (WeaponType const w :
         {WeaponType::k_chaingun_s, WeaponType::k_chaingun_m, WeaponType::k_chaingun_l}) {
        auto spin = [w](std::uint64_t id, SoundVec3 at, double level) {
            return LoopSource{.source_id = id,
                              .kind = LoopKind::k_spin,
                              .weapon = w,
                              .owner = id,
                              .position = at,
                              .spin_levels = {level, level}};
        };
        constexpr std::uint64_t k_far = 999;
        SoundVec3 const far_at{30'000.0, 0.0, 0.0};
        ASSERT_GT(spatialize(ListenerPose{}, far_at).gain, 0.0F);

        SoundMixer mixer(k_rate);
        std::vector<LoopSource> spinning;
        for (std::uint64_t id = 1; id <= cap; ++id) {
            spinning.push_back(spin(id, {500.0 * static_cast<double>(id), 0.0, 0.0}, 0.5));
        }
        mixer.setScene(sceneOf(spinning, k_t0));
        ASSERT_EQ(countKind(mixer, LoopKind::k_spin), cap) << static_cast<int>(w);

        std::vector<LoopSource> crowd;
        for (std::uint64_t id = 1; id <= cap; ++id) {
            crowd.push_back(spin(id, {500.0 * static_cast<double>(id), 0.0, 0.0}, 0.0));
        }
        crowd.push_back(spin(k_far, far_at, 1.0));
        std::int64_t now = k_t0;
        std::int64_t const until = k_t0 + k_loop_grace_ns + 3'000 * k_ms_ns;
        bool far_voiced = false;
        while (now < until && !far_voiced) {
            now += 10 * k_ms_ns;
            mixer.setScene(sceneOf(crowd, now));
            EXPECT_LE(countKind(mixer, LoopKind::k_spin), cap);
            (void)mixer.renderChunk(now, 10 * k_ms);
            std::optional<LoopVoiceInfo> const far = voiceOf(mixer, k_far, LoopKind::k_spin);
            far_voiced = far.has_value() && !far->releasing;
        }
        EXPECT_TRUE(far_voiced) << static_cast<int>(w);
    }
}

// ---- applySoundPoll ----------------------------------------------------------------

TEST(ApplySoundPollTest, AnEventOfTheScenesNewerEpochIsAdmitted) {
    SoundMixer mixer(k_rate);
    mixer.setScene(sceneOf({}, k_t0, 1.0, 100));
    SoundEvent e = hitLocal();
    e.tape_epoch_ns = 200;
    SoundScene const scene = sceneOf({}, k_t0, 1.0, 200);
    applySoundPoll(&mixer, {e}, ListenerPose{}, &scene, SoundKindVolumes{});
    EXPECT_EQ(mixer.epochNs(), 200);
    EXPECT_EQ(mixer.oneShotVoices().size(), 1u);
}

TEST(ApplySoundPollTest, AnEventOlderThanTheScenesEpochIsDropped) {
    SoundMixer mixer(k_rate);
    mixer.setScene(sceneOf({}, k_t0, 1.0, 100));
    SoundEvent e = hitLocal();
    e.tape_epoch_ns = 150;
    SoundScene const scene = sceneOf({}, k_t0, 1.0, 200);
    applySoundPoll(&mixer, {e}, ListenerPose{}, &scene, SoundKindVolumes{});
    EXPECT_TRUE(mixer.oneShotVoices().empty());
}

TEST(ApplySoundPollTest, EventsArePlacedAgainstTheListenerOfTheSameCall) {
    SoundVec3 const at{40'000.0, 0.0, 0.0};
    ListenerPose const near{.position = {39'000.0, 0.0, 0.0}};
    ASSERT_GT(spatialize(near, at).gain, spatialize(ListenerPose{}, at).gain);
    SoundMixer mixer(k_rate);
    mixer.setListener(ListenerPose{});
    SoundScene const scene = sceneOf({}, k_t0);
    applySoundPoll(&mixer, {fireFrom(5, at)}, near, &scene, SoundKindVolumes{});
    std::vector<OneShotVoiceInfo> const voices = mixer.oneShotVoices();
    ASSERT_EQ(voices.size(), 1u);
    EXPECT_NEAR(voices[0].audible_gain, spatialize(near, at).gain, 1e-6);
}

TEST(ApplySoundPollTest, ANullSceneKeepsTheAppliedSceneAndStillPlacesEvents) {
    SoundMixer mixer(k_rate);
    SoundScene const scene = sceneOf({jet(1)}, k_t0, 1.0, 100);
    applySoundPoll(&mixer, {}, ListenerPose{}, &scene, SoundKindVolumes{});
    ASSERT_TRUE(voiceOf(mixer, 1, LoopKind::k_jet).has_value());

    SoundEvent e = hitLocal();
    e.tape_epoch_ns = 100;
    applySoundPoll(&mixer, {e}, ListenerPose{}, nullptr, SoundKindVolumes{});
    EXPECT_EQ(mixer.epochNs(), 100);
    std::optional<LoopVoiceInfo> const kept = voiceOf(mixer, 1, LoopKind::k_jet);
    ASSERT_TRUE(kept.has_value());
    EXPECT_FALSE(kept->releasing);
    EXPECT_EQ(mixer.oneShotVoices().size(), 1u);
}

// ---- voice lines -------------------------------------------------------------------

constexpr std::uint64_t k_listener_agent = 1;
constexpr std::uint64_t k_speaker = 9;

VoiceBanks bankOf(PcmClip clip) {
    VoiceBanks bank;
    bank[0][static_cast<std::size_t>(VoiceLineId::k_shazbot)] = std::move(clip);
    return bank;
}

// A constant clip: every rendered frame of the voice is non-zero while it plays.
PcmClip constantClip(int rate, std::size_t n, float level = 0.5F) {
    return PcmClip{.sample_rate = rate, .samples = std::vector<float>(n, level)};
}

SoundEvent voiceLineEvent(VoicePlacement placement, std::optional<std::uint64_t> speaker,
                          SoundVec3 position = {}, SoundVec3 velocity = {}) {
    return SoundEvent{.kind = SoundKind::k_voice_line,
                      .origin = SoundOrigin::k_remote,
                      .source_id = speaker,
                      .source_position = position,
                      .source_velocity = velocity,
                      .voice_line = VoiceLineId::k_shazbot,
                      .voice_placement = placement};
}

SoundScene sceneWithAgents(std::vector<SourcePose> agents, std::int64_t stamp_ns) {
    SoundScene scene = sceneOf({}, stamp_ns);
    scene.agents = std::move(agents);
    return scene;
}

ListenerPose listenerAtOrigin() { return ListenerPose{.agent_id = k_listener_agent}; }

// Sum of (|left| - |right|) over a chunk: its sign is the side the chunk leans to.
double leftMinusRight(std::vector<float> const& out) {
    double sum = 0.0;
    for (std::size_t i = 0; i + 1 < out.size(); i += 2) {
        sum += std::abs(out[i]) - std::abs(out[i + 1]);
    }
    return sum;
}

// One past the last frame with any non-zero channel.
std::size_t playedFrames(std::vector<float> const& out) {
    std::size_t last = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i] != 0.0F) last = i / 2 + 1;
    }
    return last;
}

float peakAbs(std::vector<float> const& v) {
    float peak = 0.0F;
    for (float s : v) peak = std::max(peak, std::abs(s));
    return peak;
}

TEST(SoundMixerVoiceLineTest, ARadioLinePlaysCentredAndAudible) {
    SoundMixer mixer(k_rate, bankOf(constantClip(k_rate, 100 * k_ms)));
    mixer.setListener(listenerAtOrigin());
    mixer.push(voiceLineEvent(VoicePlacement::k_radio, k_speaker, {50'000.0, 0.0, 0.0}));
    ASSERT_EQ(mixer.oneShotVoices().size(), 1u);
    std::vector<float> const out = mixer.renderChunk(k_t0, 50 * k_ms);
    EXPECT_GT(peakAbs(out), 0.0F);
    for (std::size_t i = 0; i + 1 < out.size(); i += 2) ASSERT_EQ(out[i], out[i + 1]) << i;
}

TEST(SoundMixerVoiceLineTest, ALineMissingFromTheBankIsDropped) {
    SoundMixer mixer(k_rate);
    mixer.push(voiceLineEvent(VoicePlacement::k_radio, k_speaker));
    EXPECT_TRUE(mixer.oneShotVoices().empty());
    EXPECT_TRUE(allZero(mixer.renderChunk(k_t0, 10 * k_ms)));
}

TEST(SoundMixerVoiceLineTest, VoiceLineVolumeZeroSilencesOnlyVoiceLines) {
    SoundMixer mixer(k_rate, bankOf(constantClip(k_rate, 100 * k_ms)));
    mixer.setKindVolumes(SoundKindVolumes{.voice_line = 0.0F});
    mixer.push(voiceLineEvent(VoicePlacement::k_radio, k_speaker));
    EXPECT_TRUE(allZero(mixer.renderChunk(k_t0, 50 * k_ms)));

    SoundMixer other(k_rate, bankOf(constantClip(k_rate, 100 * k_ms)));
    other.setKindVolumes(SoundKindVolumes{.voice_line = 0.0F});
    other.push(hitLocal());
    EXPECT_FALSE(allZero(other.renderChunk(k_t0, 50 * k_ms)));
}

TEST(SoundMixerVoiceLineTest, VoiceLineVolumeHalfHalvesTheAmplitude) {
    auto const render = [](float volume) {
        SoundMixer mixer(k_rate, bankOf(constantClip(k_rate, 100 * k_ms)));
        mixer.setKindVolumes(SoundKindVolumes{.voice_line = volume});
        mixer.push(voiceLineEvent(VoicePlacement::k_radio, k_speaker));
        return peakAbs(mixer.renderChunk(k_t0, 50 * k_ms));
    };
    float const full = render(1.0F);
    ASSERT_GT(full, 0.0F);
    ASSERT_LT(full, 1.0F);
    EXPECT_NEAR(render(0.5F) / full, 0.5F, 1e-3F);
}

TEST(SoundMixerVoiceLineTest, APositionalLineFollowsItsSpeakersSceneSide) {
    ListenerPose const listener = listenerAtOrigin();
    SoundVec3 const a{0.0, 10'000.0, 0.0};
    SoundVec3 const b{0.0, -10'000.0, 0.0};
    double const pan_a = spatialize(listener, a).pan;
    double const pan_b = spatialize(listener, b).pan;
    ASSERT_LT(pan_a * pan_b, 0.0) << "a and b lie on opposite sides";

    SoundMixer mixer(k_rate, bankOf(constantClip(k_rate, 500 * k_ms)));
    mixer.setListener(listener);
    mixer.setScene(sceneWithAgents({{k_speaker, a, {}}}, k_t0));
    mixer.push(voiceLineEvent(VoicePlacement::k_positional, k_speaker, a));
    double const first = leftMinusRight(mixer.renderChunk(k_t0, 20 * k_ms));
    mixer.setScene(sceneWithAgents({{k_speaker, b, {}}}, k_t0 + 20 * k_ms_ns));
    double const second = leftMinusRight(mixer.renderChunk(k_t0 + 20 * k_ms_ns, 20 * k_ms));
    ASSERT_NE(first, 0.0);
    EXPECT_LT(first * second, 0.0) << "the balance swaps sides with the speaker";
    // Pan -1 is hard left, so a left-leaning chunk (left minus right > 0) has pan < 0.
    EXPECT_LT(first * pan_a, 0.0);
}

TEST(SoundMixerVoiceLineTest, ALineFromASpeakerAbsentFromLaterScenesKeepsItsLastPose) {
    ListenerPose const listener = listenerAtOrigin();
    SoundVec3 const a{0.0, 10'000.0, 0.0};
    SoundMixer mixer(k_rate, bankOf(constantClip(k_rate, 500 * k_ms)));
    mixer.setListener(listener);
    mixer.setScene(sceneWithAgents({{k_speaker, a, {}}}, k_t0));
    mixer.push(voiceLineEvent(VoicePlacement::k_positional, k_speaker, a));
    double const first = leftMinusRight(mixer.renderChunk(k_t0, 20 * k_ms));
    mixer.setScene(sceneWithAgents({}, k_t0 + 20 * k_ms_ns));
    std::vector<float> const later = mixer.renderChunk(k_t0 + 20 * k_ms_ns, 20 * k_ms);
    EXPECT_FALSE(allZero(later));
    EXPECT_GT(first * leftMinusRight(later), 0.0);
}

TEST(SoundMixerVoiceLineTest, ASpeakerApproachingTheListenerRaisesThePitch) {
    auto const played_for = [](SoundVec3 velocity) {
        SoundVec3 const at{50'000.0, 0.0, 0.0};
        SoundMixer mixer(k_rate, bankOf(constantClip(k_rate, 100 * k_ms)));
        mixer.setListener(listenerAtOrigin());
        mixer.setScene(sceneWithAgents({{k_speaker, at, velocity}}, k_t0));
        mixer.push(voiceLineEvent(VoicePlacement::k_positional, k_speaker, at, velocity));
        return playedFrames(mixer.renderChunk(k_t0, 300 * k_ms));
    };
    std::size_t const still = played_for({});
    std::size_t const approaching = played_for({-50'000.0, 0.0, 0.0});
    ASSERT_GT(still, 0u);
    EXPECT_LT(approaching, still) << "a higher pitch finishes the clip sooner";
}

// ---- voice banks --------------------------------------------------------------------

VoiceBanks threeBanks(float l0, float l1, float l2) {
    VoiceBanks banks;
    float const levels[] = {l0, l1, l2};
    static_assert(k_voice_bank_count >= 3);
    for (std::size_t b = 0; b < 3; ++b) {
        banks[b][static_cast<std::size_t>(VoiceLineId::k_shazbot)] =
            constantClip(k_rate, 100 * k_ms, levels[b]);
    }
    return banks;
}

SoundEvent radioLineInBank(std::uint8_t bank) {
    SoundEvent e = voiceLineEvent(VoicePlacement::k_radio, k_speaker);
    e.voice_bank = bank;
    return e;
}

TEST(SoundMixerVoiceBankTest, EachBankPlaysItsOwnClip) {
    VoiceBanks const banks = threeBanks(0.1F, 0.2F, 0.4F);
    auto const peak_of = [&](std::uint8_t bank) {
        SoundMixer mixer(k_rate, banks);
        mixer.push(radioLineInBank(bank));
        return peakAbs(mixer.renderChunk(k_t0, 50 * k_ms));
    };
    float const p0 = peak_of(0);
    ASSERT_GT(p0, 0.0F);
    ASSERT_LT(peak_of(2), 1.0F);
    EXPECT_NEAR(peak_of(1) / p0, 2.0F, 1e-3F);
    EXPECT_NEAR(peak_of(2) / p0, 4.0F, 1e-3F);
}

TEST(SoundMixerVoiceBankTest, AStopRequestedBeforeTheLoadLeavesEveryClipAbsent) {
    VoiceBanks const banks = threeBanks(0.1F, 0.2F, 0.4F);
    std::stop_source source;
    SoundMixer loaded(k_rate, banks, source.get_token());
    source.request_stop();
    SoundMixer stopped(k_rate, banks, source.get_token());
    for (std::uint8_t bank = 0; bank < 3; ++bank) {
        loaded.push(radioLineInBank(bank));
        stopped.push(radioLineInBank(bank));
    }
    EXPECT_TRUE(stopped.oneShotVoices().empty());
    EXPECT_TRUE(allZero(stopped.renderChunk(k_t0, 50 * k_ms)));
    EXPECT_FALSE(loaded.oneShotVoices().empty());
    EXPECT_FALSE(allZero(loaded.renderChunk(k_t0, 50 * k_ms)));
}

TEST(SoundMixerVoiceBankTest, AnOutOfRangeBankIsDropped) {
    VoiceBanks const banks = threeBanks(0.1F, 0.2F, 0.4F);
    for (std::size_t bank : {k_voice_bank_count, std::size_t{255}}) {
        SoundMixer mixer(k_rate, banks);
        mixer.push(radioLineInBank(static_cast<std::uint8_t>(bank)));
        EXPECT_TRUE(mixer.oneShotVoices().empty()) << bank;
        EXPECT_TRUE(allZero(mixer.renderChunk(k_t0, 50 * k_ms))) << bank;
    }
}

TEST(SoundMixerVoiceBankTest, ALineMissingFromItsBankDoesNotFallBackToAnother) {
    SoundMixer mixer(k_rate, bankOf(constantClip(k_rate, 100 * k_ms)));
    mixer.push(radioLineInBank(2));
    EXPECT_TRUE(mixer.oneShotVoices().empty());
    EXPECT_TRUE(allZero(mixer.renderChunk(k_t0, 50 * k_ms)));
}

TEST(SoundMixerVoiceBankTest, TheLastFemaleBankPlaysAndTheBankPastItIsSilent) {
    static_assert(k_voice_bank_count == 6);
    VoiceBanks banks;
    banks[5][static_cast<std::size_t>(VoiceLineId::k_shazbot)] = constantClip(k_rate, 100 * k_ms);
    SoundMixer five(k_rate, banks);
    five.push(radioLineInBank(5));
    EXPECT_FALSE(allZero(five.renderChunk(k_t0, 50 * k_ms)));
    SoundMixer six(k_rate, banks);
    six.push(radioLineInBank(6));
    EXPECT_TRUE(allZero(six.renderChunk(k_t0, 50 * k_ms)));
}

TEST(SoundMixerVoiceBankTest, TheDefaultBankIsBankZero) {
    VoiceBanks const banks = threeBanks(0.1F, 0.2F, 0.4F);
    SoundMixer by_default(k_rate, banks);
    by_default.push(voiceLineEvent(VoicePlacement::k_radio, k_speaker));
    SoundMixer bank_zero(k_rate, banks);
    bank_zero.push(radioLineInBank(0));
    std::vector<float> const a = by_default.renderChunk(k_t0, 50 * k_ms);
    EXPECT_FALSE(allZero(a));
    EXPECT_EQ(a, bank_zero.renderChunk(k_t0, 50 * k_ms));
}

TEST(SoundMixerVoiceLineTest, AClipAtAnotherRatePlaysForItsResampledDuration) {
    int const clip_rate = k_rate / 2;
    std::size_t const clip_samples = static_cast<std::size_t>(clip_rate) / 10;  // 100 ms
    SoundMixer mixer(k_rate, bankOf(constantClip(clip_rate, clip_samples)));
    mixer.push(voiceLineEvent(VoicePlacement::k_radio, k_speaker));
    std::size_t const played = playedFrames(mixer.renderChunk(k_t0, 300 * k_ms));
    std::size_t const expected =
        clip_samples * static_cast<std::size_t>(k_rate) / static_cast<std::size_t>(clip_rate);
    EXPECT_NEAR(static_cast<double>(played), static_cast<double>(expected), 10.0 * k_ms);
}

// ---- Explosion near radius and own-shot gain ---------------------------------

constexpr std::uint64_t k_me = 7;
constexpr std::uint64_t k_other = 8;

SoundEvent localCue(SoundKind kind, std::optional<std::uint64_t> source, SoundVec3 position) {
    return SoundEvent{.kind = kind,
                      .origin = SoundOrigin::k_local,
                      .weapon = WeaponType::k_pistol,
                      .source_id = source,
                      .source_position = position};
}

// Renders `event` alone on a fresh mixer heard by `listener`, long enough for the whole cue.
std::vector<float> renderHeardBy(SoundEvent const& event, ListenerPose const& listener) {
    SoundMixer mixer(k_rate);
    mixer.setListener(listener);
    mixer.push(event);
    int const samples = static_cast<int>(cueDurationNs(event) / (1'000'000'000 / k_rate)) + 100;
    return mixer.renderChunk(k_t0, samples);
}

TEST(SoundMixerTest, ExplosionIsPlacedWithTheExplosionRadiusAndOutweighsAShotAtTheSamePoint) {
    ListenerPose const listener{.agent_id = k_me};
    SoundVec3 const at{20'000.0, 0.0, 0.0};
    SoundMixer mixer(k_rate);
    mixer.setListener(listener);
    mixer.push(localCue(SoundKind::k_explosion, k_other, at));
    mixer.push(fireFrom(k_other, at));
    std::vector<OneShotVoiceInfo> const voices = mixer.oneShotVoices();
    ASSERT_EQ(voices.size(), 2u);
    OneShotVoiceInfo const& boom = voices[0].kind == SoundKind::k_explosion ? voices[0] : voices[1];
    OneShotVoiceInfo const& shot = voices[0].kind == SoundKind::k_explosion ? voices[1] : voices[0];
    ASSERT_EQ(boom.kind, SoundKind::k_explosion);
    ASSERT_EQ(shot.kind, SoundKind::k_fire);
    EXPECT_NEAR(boom.audible_gain, spatialize(listener, at, k_explosion_near_mm).gain, 1e-9);
    EXPECT_NEAR(shot.audible_gain, spatialize(listener, at).gain, 1e-9);
    EXPECT_GT(boom.audible_gain, shot.audible_gain);
}

TEST(SoundMixerTest, OwnShotRendersAtTheOwnFireGainOfTheSameShotFromAnotherAgent) {
    ListenerPose const listener{.position = {5'000.0, 1'000.0, 0.0}, .agent_id = k_me};
    std::vector<float> const own =
        renderHeardBy(localCue(SoundKind::k_fire, k_me, listener.position), listener);
    std::vector<float> const other =
        renderHeardBy(localCue(SoundKind::k_fire, k_other, listener.position), listener);
    // The other agent's shot is positional at the listener: gain 1, pan 0, equal-power centre.
    StereoGain const centre = stereoGainFrom(spatialize(listener, listener.position));
    ASSERT_EQ(own.size(), other.size());
    ASSERT_GT(peakOf(other), 0.0F);
    for (std::size_t i = 0; i < own.size(); i += 2) {
        ASSERT_NEAR(own[i], other[i] / centre.left * k_own_fire_gain, 1e-5F) << i;
        ASSERT_NEAR(own[i + 1], other[i + 1] / centre.right * k_own_fire_gain, 1e-5F) << i;
    }
}

TEST(SoundMixerTest, OwnShotIsTheRecipeTimesTheOwnFireGainOnBothChannels) {
    ListenerPose const listener{.agent_id = k_me};
    SoundEvent const shot = localCue(SoundKind::k_fire, k_me, {3'000.0, 2'000.0, 0.0});
    std::vector<float> const pcm = renderRecipe(cueRecipe(shot), k_rate);
    std::vector<float> const out = renderHeardBy(shot, listener);
    ASSERT_GE(out.size(), 2 * pcm.size());
    for (std::size_t i = 0; i < pcm.size(); ++i) {
        ASSERT_NEAR(out[2 * i], pcm[i] * k_own_fire_gain, 1e-5F) << i;
        ASSERT_NEAR(out[2 * i + 1], pcm[i] * k_own_fire_gain, 1e-5F) << i;
    }
}

TEST(SoundMixerTest, PositionalShotIsNotScaledByTheOwnFireGain) {
    ListenerPose const listener{.agent_id = k_me};
    SoundVec3 const at{4'000.0, -6'000.0, 0.0};
    SoundEvent const shot = localCue(SoundKind::k_fire, k_other, at);
    StereoGain const placed = stereoGainFrom(spatialize(listener, at, nearRadiusMm(shot.kind)));
    std::vector<float> const pcm = renderRecipe(cueRecipe(shot), k_rate);
    std::vector<float> const out = renderHeardBy(shot, listener);
    ASSERT_GE(out.size(), 2 * pcm.size());
    for (std::size_t i = 0; i < pcm.size(); ++i) {
        ASSERT_NEAR(out[2 * i], pcm[i] * placed.left, 1e-5F) << i;
        ASSERT_NEAR(out[2 * i + 1], pcm[i] * placed.right, 1e-5F) << i;
    }
}

// ---- Own loops: placement by exhaust, gain 1, no Doppler ---------------------------

// A loop of `kind` owned by `owner`, at `position` moving at `velocity`, thrusting `thrust`.
LoopSource loopOf(std::uint64_t owner, LoopKind kind, SoundVec3 position, SoundVec3 thrust = {},
                  SoundVec3 velocity = {}) {
    return LoopSource{.source_id = owner,
                      .kind = kind,
                      .owner = owner,
                      .position = position,
                      .velocity = velocity,
                      .thrust_dir = thrust};
}

// 100 ms of `loop` alone on a fresh mixer heard by `listener`.
std::vector<float> renderLoopHeardBy(LoopSource const& loop, ListenerPose const& listener) {
    SoundMixer mixer(k_rate);
    mixer.setListener(listener);
    mixer.setScene(sceneOf({loop}, k_t0));
    return mixer.renderChunk(k_t0, 100 * k_ms);
}

// Every frame of `out` is one mono signal times `gain` per channel: L * gain.right == R *
// gain.left, and the chunk is audible on the louder channel.
void expectChannelsFollow(std::vector<float> const& out, StereoGain gain) {
    float peak = 0.0F;
    for (std::size_t i = 0; 2 * i + 1 < out.size(); ++i) {
        ASSERT_NEAR(out[2 * i] * gain.right, out[2 * i + 1] * gain.left, 1e-5F) << i;
        peak = std::max({peak, std::abs(out[2 * i]), std::abs(out[2 * i + 1])});
    }
    EXPECT_GT(peak, 0.0F);
}

// 5 cm along the listener's right (yaw 0: right is -y).
SoundVec3 const k_just_right{0.0, -50.0, 0.0};
SoundVec3 const k_thrust_left{0.0, 1.0, 0.0};

TEST(SoundMixerOwnLoopTest, OwnJetIsPlacedByItsExhaustNotItsPosition) {
    ListenerPose const listener{.agent_id = k_me};
    std::vector<float> const out =
        renderLoopHeardBy(loopOf(k_me, LoopKind::k_jet, k_just_right, k_thrust_left), listener);
    expectChannelsFollow(out, stereoGainFrom({1.0, ownJetPan(listener, k_thrust_left)}));
}

TEST(SoundMixerOwnLoopTest, RemoteJetAtTheSamePointIsPlacedBySpatialize) {
    ListenerPose const listener{.agent_id = k_me};
    std::vector<float> const out =
        renderLoopHeardBy(loopOf(k_other, LoopKind::k_jet, k_just_right, k_thrust_left), listener);
    expectChannelsFollow(out, stereoGainFrom(spatialize(listener, k_just_right)));
}

TEST(SoundMixerOwnLoopTest, OwnJetPlacementIgnoresWhereItIs) {
    ListenerPose const listener{.agent_id = k_me};
    SoundVec3 const thrust_right{0.0, -1.0, 0.0};
    StereoGain const expected = stereoGainFrom({1.0, ownJetPan(listener, thrust_right)});
    for (SoundVec3 const at : {SoundVec3{0.0, 2'000.0, 0.0}, SoundVec3{0.0, -8'000.0, 0.0},
                               SoundVec3{-5'000.0, 0.0, 3'000.0}}) {
        expectChannelsFollow(
            renderLoopHeardBy(loopOf(k_me, LoopKind::k_jet, at, thrust_right), listener), expected);
    }
}

TEST(SoundMixerOwnLoopTest, WithoutAListenerAgentEveryJetIsRemote) {
    ListenerPose const listener{};
    std::vector<float> const out =
        renderLoopHeardBy(loopOf(k_me, LoopKind::k_jet, k_just_right, k_thrust_left), listener);
    expectChannelsFollow(out, stereoGainFrom(spatialize(listener, k_just_right)));
}

TEST(SoundMixerOwnLoopTest, OwnLoopsOfOtherKindsRenderCentred) {
    ListenerPose const listener{.agent_id = k_me};
    SoundVec3 const left_2m{0.0, 2'000.0, 0.0};
    for (LoopKind const kind : {LoopKind::k_ski, LoopKind::k_overcharge}) {
        expectChannelsFollow(
            renderLoopHeardBy(loopOf(k_me, kind, left_2m, k_thrust_left), listener),
            stereoGainFrom({1.0, 0.0}));
    }
}

TEST(SoundMixerOwnLoopTest, OwnJetBeyondTheAudibleRangeStillPlaysAtFullGain) {
    // spatialize gives 0 at 200 m; the own jet's audible gain is 1 regardless.
    ListenerPose const listener{.agent_id = k_me};
    SoundVec3 const far{200'000.0, 0.0, 0.0};
    ASSERT_DOUBLE_EQ(spatialize(listener, far).gain, 0.0);
    std::vector<float> const own =
        renderLoopHeardBy(loopOf(k_me, LoopKind::k_jet, far, k_thrust_left), listener);
    std::vector<float> const near =
        renderLoopHeardBy(loopOf(k_me, LoopKind::k_jet, {}, k_thrust_left), listener);
    ASSERT_EQ(own.size(), near.size());
    for (std::size_t i = 0; i < own.size(); ++i) ASSERT_NEAR(own[i], near[i], 1e-6F) << i;
    EXPECT_GT(peakOf(own), 0.0F);
}

TEST(SoundMixerOwnLoopTest, AnInaudiblyFarOwnJetWinsAFullCapAtGainOne) {
    // cap remote jets close enough to be audible but below gain 1, plus the own jet at 200 m
    // (spatialize gain 0): the own jet's audible gain is 1, so it is picked and the quietest
    // remote is not.
    std::size_t const cap = loopCap(LoopKind::k_jet);
    ListenerPose const listener{.agent_id = k_me};
    auto remote_at = [](std::uint64_t i) {
        return SoundVec3{5'000.0 + 1'000.0 * static_cast<double>(i), 0.0, 0.0};
    };
    std::vector<LoopSource> loops;
    for (std::uint64_t i = 1; i <= cap; ++i) {
        ASSERT_LT(spatialize(listener, remote_at(i)).gain, 1.0);
        ASSERT_GT(spatialize(listener, remote_at(i)).gain, 0.0);
        loops.push_back(loopOf(100 + i, LoopKind::k_jet, remote_at(i)));
    }
    SoundVec3 const far{200'000.0, 0.0, 0.0};
    ASSERT_DOUBLE_EQ(spatialize(listener, far).gain, 0.0);
    loops.push_back(loopOf(k_me, LoopKind::k_jet, far, k_thrust_left));

    SoundMixer mixer(k_rate);
    mixer.setListener(listener);
    mixer.setScene(sceneOf(loops, k_t0));
    EXPECT_TRUE(voiceOf(mixer, k_me, LoopKind::k_jet).has_value());
    EXPECT_FALSE(voiceOf(mixer, 100 + cap, LoopKind::k_jet).has_value());
    EXPECT_EQ(countKind(mixer, LoopKind::k_jet), cap);
}

TEST(SoundMixerOwnLoopTest, AGraceOwnJetIsNotTheQuietestVoiceANewcomerSteals) {
    // A full cap of voices; the own jet (200 m away, gain 1) and the nearest remote both go into
    // grace and a newcomer arrives: the remote, not the own jet, is the quietest and releases.
    std::size_t const cap = loopCap(LoopKind::k_jet);
    ASSERT_GE(cap, 2u);
    ListenerPose const listener{.agent_id = k_me};
    SoundVec3 const far{200'000.0, 0.0, 0.0};
    std::vector<LoopSource> all;
    all.push_back(loopOf(k_me, LoopKind::k_jet, far, k_thrust_left));
    for (std::uint64_t i = 1; i < cap; ++i) {
        all.push_back(loopOf(100 + i, LoopKind::k_jet, {1'000.0 * static_cast<double>(i), 0, 0}));
    }
    SoundMixer mixer(k_rate);
    mixer.setListener(listener);
    mixer.setScene(sceneOf(all, k_t0));
    ASSERT_EQ(countKind(mixer, LoopKind::k_jet), cap);
    ASSERT_TRUE(voiceOf(mixer, k_me, LoopKind::k_jet).has_value());
    (void)mixer.renderChunk(k_t0, 10 * k_ms);

    // Remote 101 sits at 1 m (gain 1, a tie with the own jet): move it to 60 m first so its last
    // source is clearly quieter, then drop it and the own jet.
    std::vector<LoopSource> moved = all;
    moved[1].position = {60'000.0, 0.0, 0.0};
    ASSERT_LT(spatialize(listener, moved[1].position).gain, 1.0);
    mixer.setScene(sceneOf(moved, k_t0 + 5 * k_ms_ns));
    (void)mixer.renderChunk(k_t0 + 10 * k_ms_ns, 10 * k_ms);

    constexpr std::uint64_t k_newcomer = 1'000;
    std::vector<LoopSource> next(moved.begin() + 2, moved.end());
    next.push_back(loopOf(k_newcomer, LoopKind::k_jet, {500.0, 0.0, 0.0}));
    mixer.setScene(sceneOf(next, k_t0 + 20 * k_ms_ns));

    std::optional<LoopVoiceInfo> const remote = voiceOf(mixer, 101, LoopKind::k_jet);
    ASSERT_TRUE(remote.has_value());
    EXPECT_TRUE(remote->releasing);
    std::optional<LoopVoiceInfo> const own = voiceOf(mixer, k_me, LoopKind::k_jet);
    ASSERT_TRUE(own.has_value());
    EXPECT_FALSE(own->releasing);
}

TEST(SoundMixerOwnLoopTest, OwnJetIsNotDopplerShifted) {
    // A fast own jet renders exactly as one at rest: no Doppler, no placement by position.
    ListenerPose const listener{.agent_id = k_me};
    SoundVec3 const fast{-60'000.0, 0.0, 0.0};
    std::vector<float> const moving = renderLoopHeardBy(
        loopOf(k_me, LoopKind::k_jet, {3'000.0, 0.0, 0.0}, k_thrust_left, fast), listener);
    std::vector<float> const resting = renderLoopHeardBy(
        loopOf(k_me, LoopKind::k_jet, {3'000.0, 0.0, 0.0}, k_thrust_left), listener);
    ASSERT_EQ(moving.size(), resting.size());
    for (std::size_t i = 0; i < moving.size(); ++i) ASSERT_NEAR(moving[i], resting[i], 1e-6F) << i;
}

TEST(SoundMixerOwnLoopTest, RemoteJetClosingFastIsDopplerShifted) {
    // The contrast of the test above: the same motion on a remote jet changes the rendering.
    ListenerPose const listener{.agent_id = k_me};
    SoundVec3 const fast{-60'000.0, 0.0, 0.0};
    std::vector<float> const moving = renderLoopHeardBy(
        loopOf(k_other, LoopKind::k_jet, {3'000.0, 0.0, 0.0}, k_thrust_left, fast), listener);
    std::vector<float> const resting = renderLoopHeardBy(
        loopOf(k_other, LoopKind::k_jet, {3'000.0, 0.0, 0.0}, k_thrust_left), listener);
    bool differs = false;
    for (std::size_t i = 0; i < moving.size(); ++i) differs = differs || moving[i] != resting[i];
    EXPECT_TRUE(differs);
}

}  // namespace
}  // namespace unbound

namespace unbound {
namespace {

// ---- Beam hum: gain by distance to the beam, placement at its nearest point ----------

constexpr std::uint64_t k_beam_listener = 21;
constexpr std::uint64_t k_beam_shooter = 22;

// A 20 m beam along x, centred over the listener at the origin, `off_y` mm to the side
// (yaw 0: +y is the listener's left, -y the right).
LoopSource beamAt(double off_y, double level = 1.0, std::uint64_t id = 100,
                  std::uint64_t owner = k_beam_shooter) {
    return LoopSource{.source_id = id,
                      .kind = LoopKind::k_beam_hum,
                      .weapon = WeaponType::k_railgun,
                      .owner = owner,
                      .position = {-10'000.0, off_y, 0.0},
                      .path_end = {10'000.0, off_y, 0.0},
                      .level = level};
}

// 300 ms of `loops` on a fresh mixer heard by the listener at the origin.
std::vector<float> renderBeams(std::vector<LoopSource> loops) {
    SoundMixer mixer(k_rate);
    mixer.setListener(ListenerPose{.agent_id = k_beam_listener});
    mixer.setScene(sceneOf(std::move(loops), k_t0));
    return mixer.renderChunk(k_t0, 300 * k_ms);
}

// RMS of channel `channel` (0 left, 1 right, 2 both) over the last 100 ms of `out`.
double tailRms(std::vector<float> const& out, int channel = 2) {
    std::size_t const frames = out.size() / 2;
    std::size_t const from = frames - 100 * k_ms;
    double sum = 0.0;
    std::size_t n = 0;
    for (std::size_t i = from; i < frames; ++i) {
        for (int c = 0; c < 2; ++c) {
            if (channel != 2 && channel != c) continue;
            double const s = out[2 * i + static_cast<std::size_t>(c)];
            sum += s * s;
            ++n;
        }
    }
    return std::sqrt(sum / static_cast<double>(n));
}

TEST(SoundMixerBeamHumTest, AudibleNearTheBeamSilentFarFromIt) {
    EXPECT_GT(tailRms(renderBeams({beamAt(3'000.0)})), 0.0);
    EXPECT_TRUE(allZero(renderBeams({beamAt(20'000.0)})));
}

TEST(SoundMixerBeamHumTest, FartherFromTheBeamIsQuieter) {
    double const near = tailRms(renderBeams({beamAt(3'000.0)}));
    double const far = tailRms(renderBeams({beamAt(10'000.0)}));
    EXPECT_GT(far, 0.0);
    EXPECT_LT(far, near);
}

TEST(SoundMixerBeamHumTest, LevelZeroIsSilent) {
    EXPECT_TRUE(allZero(renderBeams({beamAt(3'000.0, 0.0)})));
}

TEST(SoundMixerBeamHumTest, HalfLevelIsQuieterThanFullLevel) {
    double const full = tailRms(renderBeams({beamAt(3'000.0, 1.0)}));
    double const half = tailRms(renderBeams({beamAt(3'000.0, 0.5)}));
    EXPECT_GT(half, 0.0);
    EXPECT_LT(half, full);
}

TEST(SoundMixerBeamHumTest, ABeamOwnedByTheListenerIsNotItsOwnLoop) {
    EXPECT_TRUE(allZero(renderBeams({beamAt(20'000.0, 1.0, 100, k_beam_listener)})));
}

TEST(SoundMixerBeamHumTest, ABeamOnTheListenersRightIsLouderOnTheRight) {
    std::vector<float> const out = renderBeams({beamAt(-3'000.0)});
    EXPECT_GT(tailRms(out, 1), tailRms(out, 0));
}

TEST(SoundMixerBeamHumTest, AtMostTheCapOfFourEqualBeamsSound) {
    SoundMixer mixer(k_rate);
    mixer.setListener(ListenerPose{.agent_id = k_beam_listener});
    std::vector<LoopSource> beams;
    for (std::uint64_t id = 1; id <= 4; ++id) beams.push_back(beamAt(3'000.0, 1.0, id, 30 + id));
    mixer.setScene(sceneOf(beams, k_t0));
    EXPECT_EQ(countKind(mixer, LoopKind::k_beam_hum), loopCap(LoopKind::k_beam_hum));
}

// The end-to-end walk: one beam hum, the listener stepping away from 2 m to 20 m off it.
TEST(SoundMixerBeamHumTest, WalkingAwayFromTheBeamNeverGetsLouderAndEndsSilent) {
    double previous = 1e9;
    for (double off = 2'000.0; off <= 20'000.0; off += 2'000.0) {
        std::vector<float> const out = renderBeams({beamAt(off)});
        double const rms = tailRms(out);
        // Inside the full-gain distance the level is equal up to float rounding.
        EXPECT_LE(rms, previous * (1.0 + 1e-5)) << off;
        previous = rms;
    }
    EXPECT_EQ(previous, 0.0);
}

// ---- composed grab calls -----------------------------------------------------------

// Bank 0 with k_grab_route's own clip and the four words of {route, front, back, 4}, each a
// constant clip of its own length; `skip` (if any) is left out.
constexpr std::size_t k_route_len = 100 * k_ms;
constexpr std::size_t k_back_len = 30 * k_ms;
constexpr std::size_t k_to_len = 20 * k_ms;
constexpr std::size_t k_front_len = 40 * k_ms;
constexpr std::size_t k_in20_len = 60 * k_ms;

VoiceBanks routeBank(std::optional<VoiceWord> skip = std::nullopt, bool with_line = true) {
    VoiceBanks banks;
    if (with_line) {
        banks[0][voiceLineClip(VoiceLineId::k_grab_route)] =
            constantClip(k_rate, k_route_len, 0.1F);
    }
    std::pair<VoiceWord, std::size_t> const words[] = {{VoiceWord::k_back, k_back_len},
                                                       {VoiceWord::k_to, k_to_len},
                                                       {VoiceWord::k_front, k_front_len},
                                                       {VoiceWord::k_in_20s, k_in20_len}};
    for (auto const& [w, n] : words) {
        if (skip == w) continue;
        banks[0][voiceWordClip(w)] = constantClip(k_rate, n, 0.4F);
    }
    banks[0][voiceLineClip(VoiceLineId::k_grab_time)] = constantClip(k_rate, k_route_len, 0.1F);
    return banks;
}

SoundEvent callEvent(VoiceLineId line, VoiceDirection d1, VoiceDirection d2, std::uint8_t step) {
    SoundEvent e = voiceLineEvent(VoicePlacement::k_radio, k_speaker);
    e.voice_line = line;
    e.voice_direction = d1;
    e.voice_direction2 = d2;
    e.voice_time_step = step;
    return e;
}

SoundEvent routeEvent() {
    return callEvent(VoiceLineId::k_grab_route, VoiceDirection::k_front, VoiceDirection::k_back, 4);
}

std::size_t playedLength(VoiceBanks const& banks, SoundEvent const& e) {
    SoundMixer mixer(k_rate, banks);
    mixer.push(e);
    return playedFrames(mixer.renderChunk(k_t0, 500 * k_ms));
}

TEST(SoundMixerComposedCallTest, AComposedCallLastsTheSumOfItsClips) {
    std::size_t const sum = k_route_len + k_back_len + k_to_len + k_front_len + k_in20_len;
    EXPECT_NEAR(static_cast<double>(playedLength(routeBank(), routeEvent())),
                static_cast<double>(sum), 2.0);
}

TEST(SoundMixerComposedCallTest, AMissingWordPlaysTheLineAlone) {
    for (VoiceWord w : {VoiceWord::k_back, VoiceWord::k_to, VoiceWord::k_in_20s}) {
        EXPECT_NEAR(static_cast<double>(playedLength(routeBank(w), routeEvent())),
                    static_cast<double>(k_route_len), 2.0)
            << static_cast<int>(w);
    }
}

TEST(SoundMixerComposedCallTest, AMissingLineClipDropsTheCallEvenWithEveryWord) {
    SoundMixer mixer(k_rate, routeBank(std::nullopt, false));
    mixer.push(routeEvent());
    EXPECT_TRUE(mixer.oneShotVoices().empty());
    EXPECT_TRUE(allZero(mixer.renderChunk(k_t0, 300 * k_ms)));
}

TEST(SoundMixerComposedCallTest, GrabTimeWithoutATimeStepPlaysTheLineAlone) {
    EXPECT_NEAR(static_cast<double>(playedLength(
                    routeBank(), callEvent(VoiceLineId::k_grab_time, VoiceDirection::k_none,
                                           VoiceDirection::k_none, 0))),
                static_cast<double>(k_route_len), 2.0);
}

TEST(SoundMixerComposedCallTest, AReversedCallPlaysTheComposedPcmBackwards) {
    // The line is quiet (0.1) and the words loud (0.4): forward starts quiet and ends loud,
    // backwards the other way round; both last the composed length.
    auto const render = [](bool reversed) {
        SoundMixer mixer(k_rate, routeBank());
        mixer.setScene(sceneOf({}, k_t0, 0.0, 300));
        SoundEvent e = routeEvent();
        e.tape_epoch_ns = 300;
        e.reversed = reversed;
        mixer.push(e);
        EXPECT_EQ(mixer.oneShotVoices().size(), 1u);
        mixer.setScene(sceneOf({}, k_t0, 1.0, 300));
        return mixer.renderChunk(k_t0, 500 * k_ms);
    };
    std::vector<float> const forward = render(false);
    std::vector<float> const backward = render(true);
    std::size_t const n = playedFrames(forward);
    ASSERT_GT(n, k_route_len + k_in20_len);
    EXPECT_NEAR(static_cast<double>(playedFrames(backward)), static_cast<double>(n), 2.0);
    std::size_t const early = 50 * k_ms;  // inside the line forward, inside in_20s backwards
    std::size_t const late = n - 30 * k_ms;
    EXPECT_LT(std::abs(forward[2 * early]), std::abs(forward[2 * late]));
    EXPECT_GT(std::abs(backward[2 * early]), std::abs(backward[2 * late]));
}

}  // namespace
}  // namespace unbound
