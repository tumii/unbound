#include "src/unbound/audio/voice.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/spatial.hpp"

namespace unbound {
namespace {

// ---- Phase 3: continuous loop voices ---------------------------------------

// A fresh voice fades in from silence with no click: the first sample is ~0 and
// consecutive samples never jump.
TEST(LoopVoiceTest, AttackHasNoDiscontinuity) {
    LoopVoice voice(LoopKind::k_attach, 44'100);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> out(2u * 1000u, 0.0F);
    voice.render(&out, 1000);
    EXPECT_LT(std::abs(out[0]), 0.02F);  // starts silent (envelope + gain from 0)
    float max_step = 0.0F;
    for (int i = 1; i < 1000; ++i) {
        max_step = std::max(max_step, std::abs(out[2 * i] - out[2 * (i - 1)]));
    }
    EXPECT_LT(max_step, 0.05F);  // smooth ramp, no click
}

// Release fades the voice out to silence, then it reports finished (droppable).
TEST(LoopVoiceTest, ReleaseFadesToSilence) {
    LoopVoice voice(LoopKind::k_attach, 1000);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> steady(2u * 200u, 0.0F);
    voice.render(&steady, 200);  // reach full level (attack ~40ms == 40 samples)
    EXPECT_FALSE(voice.finished());
    voice.release();
    std::vector<float> tail(2u * 200u, 0.0F);
    voice.render(&tail, 200);  // release ~120ms == 120 samples
    EXPECT_TRUE(voice.finished());
    EXPECT_LT(std::abs(tail[2 * 199]), 1e-4F);  // silent by the end
}

// A loop tracks its source's placement: a source to the listener's right pans
// the voice to the right channel.
TEST(LoopVoiceTest, FollowsSourcePan) {
    LoopVoice voice(LoopKind::k_attach, 1000);
    // Source to the player's right (facing +x, right is -y).
    voice.setPlacement(stereoGainFrom(spatialize({}, SoundVec3{0.0, -5'000.0, 0.0})));
    std::vector<float> out(2u * 500u, 0.0F);
    voice.render(&out, 500);
    double left_energy = 0.0;
    double right_energy = 0.0;
    for (int i = 250; i < 500; ++i) {  // after the smoothing settles
        left_energy += std::abs(out[2 * i]);
        right_energy += std::abs(out[2 * i + 1]);
    }
    EXPECT_GT(right_energy, left_energy * 2.0);
}

// The carve-work -> pitch mapping: rest stays at base, more work lifts it,
// clamped to a small musical range (a "bit up", not a siren).
TEST(LoopPitchScaleTest, ZeroWorkIsBaseMoreLiftsClamped) {
    EXPECT_DOUBLE_EQ(loopPitchScale(0.0), 1.0);                  // rest: base hum
    EXPECT_GT(loopPitchScale(0.5), 1.0);                         // work lifts it
    EXPECT_GT(loopPitchScale(1.0), loopPitchScale(0.5));         // monotonic
    EXPECT_DOUBLE_EQ(loopPitchScale(5.0), loopPitchScale(1.0));  // clamped above 1
    EXPECT_DOUBLE_EQ(loopPitchScale(-3.0), 1.0);                 // clamped below 0
    EXPECT_LT(loopPitchScale(1.0), 1.5);                         // a bit up, not a siren
}

// The attach-hum fix: a voice re-wanted after a brief release is revived
// (attack) rather than dying, so its phase never resets -- no "taktaktak"
// retrigger. The signal stays continuous across the release/revive seam.
TEST(LoopVoiceTest, ReviveAfterBriefReleaseStaysContinuous) {
    // A realistic rate so a continuous sine's adjacent-sample step is tiny;
    // a phase reset (the bug) would jump the seam far past it.
    LoopVoice voice(LoopKind::k_attach, 44'100);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> steady(2u * 2500u, 0.0F);
    voice.render(&steady, 2500);  // reach full level (attack ~1764 samples)
    voice.release();
    std::vector<float> dip(2u * 5u, 0.0F);
    voice.render(&dip, 5);  // a few samples of fade
    voice.attack();         // re-wanted this frame
    std::vector<float> resumed(2u * 2500u, 0.0F);
    voice.render(&resumed, 2500);
    EXPECT_FALSE(voice.finished());                   // revived, not dropped
    EXPECT_LT(std::abs(resumed[0] - dip[8]), 0.02F);  // continuous phase across the seam
}

// ---- k_spin loop voices ----------------------------------------------------------

constexpr int k_rate = 48'000;
constexpr int k_ms = k_rate / 1000;

void renderLoop(LoopVoice* voice, int samples) {
    std::vector<float> out(2u * static_cast<std::size_t>(samples), 0.0F);
    voice->render(&out, samples);
}

TEST(LoopVoiceSpinTest, LevelsFollowTheirTargets) {
    LoopVoice voice(LoopKind::k_spin, k_rate, weapon::WeaponType::k_chaingun_l);
    voice.setPlacement({1.0F, 1.0F});
    voice.setSpinLevels({0.7, 0.4});
    renderLoop(&voice, 50 * k_ms);
    EXPECT_NEAR(voice.spinLevel(0), 0.7, 0.01);
    EXPECT_NEAR(voice.spinLevel(1), 0.4, 0.01);
}

TEST(LoopVoiceSpinTest, OutOfRangeLevelsClamp) {
    LoopVoice voice(LoopKind::k_spin, k_rate, weapon::WeaponType::k_chaingun_l);
    voice.setSpinLevels({3.0, -2.0});
    renderLoop(&voice, 100 * k_ms);
    EXPECT_NEAR(voice.spinLevel(0), 1.0, 0.01);
    EXPECT_LE(voice.spinLevel(0), 1.0);
    EXPECT_GE(voice.spinLevel(1), 0.0);
    EXPECT_NEAR(voice.spinLevel(1), 0.0, 1e-9);
}

TEST(LoopVoiceSpinTest, SmallAndMediumHaveNoSecondRotor) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m}) {
        LoopVoice voice(LoopKind::k_spin, k_rate, w);
        voice.setSpinLevels({1.0, 1.0});
        renderLoop(&voice, 50 * k_ms);
        EXPECT_GT(voice.spinLevel(0), 0.9);
        EXPECT_DOUBLE_EQ(voice.spinLevel(1), 0.0);
    }
}

TEST(LoopVoiceSpinTest, ReleasedVoiceFinishesOnlyOnceSpunDown) {
    LoopVoice idle(LoopKind::k_spin, k_rate, weapon::WeaponType::k_chaingun_l);
    idle.setSpinLevels({1.0, 1.0});
    renderLoop(&idle, 50 * k_ms);
    idle.setSpinLevels({0.0, 0.0});
    idle.release();
    renderLoop(&idle, 500 * k_ms);
    EXPECT_TRUE(idle.finished());

    LoopVoice spinning(LoopKind::k_spin, k_rate, weapon::WeaponType::k_chaingun_l);
    spinning.setSpinLevels({0.5, 0.0});
    renderLoop(&spinning, 50 * k_ms);
    spinning.release();
    renderLoop(&spinning, 500 * k_ms);
    EXPECT_TRUE(spinning.releasing());
    EXPECT_FALSE(spinning.finished());
}

TEST(LoopVoiceSpinTest, NonSpinKindsReportZero) {
    LoopVoice voice(LoopKind::k_jet, k_rate, weapon::WeaponType::k_chaingun_l);
    voice.setSpinLevels({1.0, 1.0});
    renderLoop(&voice, 50 * k_ms);
    EXPECT_DOUBLE_EQ(voice.spinLevel(0), 0.0);
    EXPECT_DOUBLE_EQ(voice.spinLevel(1), 0.0);
}

// ---- One-shot voices -------------------------------------------------------------

std::shared_ptr<std::vector<float> const> rampPcm(std::size_t n) {
    auto pcm = std::make_shared<std::vector<float>>(n);
    for (std::size_t i = 0; i < n; ++i) {
        (*pcm)[i] = 0.1F + 0.8F * static_cast<float>(i) / static_cast<float>(n);
    }
    return pcm;
}

TEST(OneShotVoiceTest, UnitSpeedCentredPlaysThePcm) {
    auto const pcm = rampPcm(2'000);
    OneShotVoice voice(pcm, k_rate, false);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> out(2u * pcm->size(), 0.0F);
    voice.render(&out, static_cast<int>(pcm->size()), 1.0);
    for (std::size_t i = 0; i < pcm->size(); ++i) {
        ASSERT_NEAR(out[2 * i], (*pcm)[i], 1e-5F) << i;
        ASSERT_NEAR(out[2 * i + 1], (*pcm)[i], 1e-5F) << i;
    }
    std::vector<float> tail(20, 0.0F);
    voice.render(&tail, 10, 1.0);
    EXPECT_TRUE(voice.finished());
}

TEST(OneShotVoiceTest, ReversedPlaysThePcmBackwards) {
    auto const pcm = rampPcm(2'000);
    OneShotVoice voice(pcm, k_rate, true);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> out(2u * pcm->size(), 0.0F);
    voice.render(&out, static_cast<int>(pcm->size()), 1.0);
    std::size_t const n = pcm->size();
    for (std::size_t i = 0; i < n; ++i) ASSERT_NEAR(out[2 * i], (*pcm)[n - 1 - i], 1e-5F) << i;
}

int samplesUntilFinished(OneShotVoice* voice, double speed, int limit) {
    std::vector<float> out(2, 0.0F);
    for (int i = 0; i < limit; ++i) {
        if (voice->finished()) return i;
        voice->render(&out, 1, speed);
    }
    return limit;
}

TEST(OneShotVoiceTest, DoubleSpeedFinishesInHalfTheSamples) {
    auto const pcm = rampPcm(2'000);
    OneShotVoice voice(pcm, k_rate, false);
    int const n = samplesUntilFinished(&voice, 2.0, 10'000);
    EXPECT_NEAR(n, 1'000, 3);
}

TEST(OneShotVoiceTest, ZeroSpeedHoldsSilentlyAndResumes) {
    auto const pcm = rampPcm(2'000);
    OneShotVoice voice(pcm, k_rate, false);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> start(2u * 100u, 0.0F);
    voice.render(&start, 100, 1.0);

    std::vector<float> held(2u * 50u * k_ms, 0.0F);
    voice.render(&held, 50 * k_ms, 0.0);
    EXPECT_FALSE(voice.finished());
    for (std::size_t i = 2u * 5u * k_ms + 2u; i < held.size(); ++i) {
        ASSERT_EQ(held[i], 0.0F) << i;  // silent after the 5 ms ramp
    }

    std::vector<float> resumed(2u * 20u * k_ms, 0.0F);
    voice.render(&resumed, 20 * k_ms, 1.0);
    EXPECT_GT(std::abs(resumed[resumed.size() - 2]), 0.0F);
    // The rest of the PCM still plays: it finishes after about (2000 - 100) more samples overall.
    EXPECT_LT(samplesUntilFinished(&voice, 1.0, 10'000), 2'000);
    EXPECT_TRUE(voice.finished());
}

TEST(OneShotVoiceTest, StopZeroFinishesAtOnce) {
    OneShotVoice voice(rampPcm(2'000), k_rate, false);
    voice.stop(0.0);
    EXPECT_TRUE(voice.stopping());
    EXPECT_TRUE(voice.finished());
}

TEST(OneShotVoiceTest, StopFadeEndsWithinItsLength) {
    OneShotVoice voice(rampPcm(48'000), k_rate, false);
    std::vector<float> out(2u * 100u, 0.0F);
    voice.render(&out, 100, 1.0);
    voice.stop(10.0);
    voice.stop(100.0);  // never lengthens the running fade
    EXPECT_LE(samplesUntilFinished(&voice, 1.0, 48'000), 10 * k_ms + 1);
}

}  // namespace
}  // namespace unbound
