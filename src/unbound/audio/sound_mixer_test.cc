#include "src/unbound/audio/sound_mixer.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/synth.hpp"
#include "src/unbound/audio/voice_budget.hpp"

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
    mixer.push(hitLocal());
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

}  // namespace
}  // namespace unbound
