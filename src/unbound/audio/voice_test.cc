/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/voice.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/audio/spatial.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

// ---- Continuous loop voices ---------------------------------------

// A fresh voice fades in from silence with no click: the first sample is ~0 and
// consecutive samples never jump.
TEST(LoopVoiceTest, AttackHasNoDiscontinuity) {
    LoopVoice voice(LoopKind::k_attach, 44'100);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> out(2u * 1000u, 0.0F);
    voice.render(&out, 1000);
    EXPECT_LT(std::abs(out[0]), 0.02F);
    float max_step = 0.0F;
    for (int i = 1; i < 1000; ++i) {
        max_step = std::max(max_step, std::abs(out[2 * i] - out[2 * (i - 1)]));
    }
    EXPECT_LT(max_step, 0.05F);
}

// The attach hum sits under the ski loop and the jet: its steady-state peak is the lowest.
TEST(LoopVoiceTest, AttachHumIsQuieterThanSkiAndJet) {
    auto steady_peak = [](LoopKind kind) {
        LoopVoice voice(kind, 44'100);
        voice.setPlacement({1.0F, 1.0F});
        int const frames = 22'050;
        std::vector<float> out(2u * static_cast<std::size_t>(frames), 0.0F);
        voice.render(&out, frames);
        float peak = 0.0F;
        for (int i = frames / 2; i < frames; ++i) {
            peak = std::max(peak, std::abs(out[2 * static_cast<std::size_t>(i)]));
        }
        return peak;
    };
    float const attach = steady_peak(LoopKind::k_attach);
    EXPECT_GT(attach, 0.0F);
    EXPECT_LT(attach, steady_peak(LoopKind::k_ski));
    EXPECT_LT(attach, steady_peak(LoopKind::k_jet));
}

// A fly-by of the launchers' shell has the thrown grenade's timbre: rendered alike, the two voices
// produce the same samples.
TEST(LoopVoiceTest, LauncherShellFlybyHasTheGrenadesTimbre) {
    ASSERT_EQ(weapon::projectile(weapon::WeaponType::k_thumper),
              weapon::ProjectileType::k_launcher_grenade);
    ASSERT_EQ(weapon::projectile(weapon::WeaponType::k_grenade_bouncy_explosive),
              weapon::ProjectileType::k_grenade);
    auto render = [](weapon::WeaponType w) {
        LoopVoice voice(LoopKind::k_flyby, 44'100, w);
        voice.setPlacement({1.0F, 1.0F});
        std::vector<float> out(2u * 2000u, 0.0F);
        voice.render(&out, 2000);
        return out;
    };
    for (weapon::WeaponType const shell :
         {weapon::WeaponType::k_thumper, weapon::WeaponType::k_grenade_launcher_s,
          weapon::WeaponType::k_grenade_launcher_l}) {
        EXPECT_EQ(render(shell), render(weapon::WeaponType::k_grenade_bouncy_explosive))
            << static_cast<int>(shell);
    }
}

// The heavy bullet's fly-by has the light bullet's timbre with a lower band centre: at equal
// placement and pitch factor it renders differently and crosses zero less often.
TEST(LoopVoiceTest, HeavyBulletFlybyCrossesZeroLessOftenThanTheLight) {
    ASSERT_EQ(weapon::projectile(weapon::WeaponType::k_revolver),
              weapon::ProjectileType::k_bullet_heavy);
    ASSERT_EQ(weapon::projectile(weapon::WeaponType::k_pistol),
              weapon::ProjectileType::k_bullet_light);
    constexpr int k_frames = 4410;
    auto render = [](weapon::WeaponType w) {
        LoopVoice voice(LoopKind::k_flyby, 44'100, w);
        voice.setPlacement({1.0F, 1.0F});
        voice.setPitchFactor(1.0);
        voice.attack();
        std::vector<float> out(2u * k_frames, 0.0F);
        voice.render(&out, k_frames);
        return out;
    };
    auto left_sign_changes = [](std::vector<float> const& out) {
        int changes = 0;
        float prev = 0.0F;
        for (std::size_t i = 0; i < out.size(); i += 2) {
            float const s = out[i];
            if (s == 0.0F) continue;
            if (prev != 0.0F && (s > 0.0F) != (prev > 0.0F)) ++changes;
            prev = s;
        }
        return changes;
    };
    std::vector<float> const heavy = render(weapon::WeaponType::k_revolver);
    std::vector<float> const light = render(weapon::WeaponType::k_pistol);
    EXPECT_NE(heavy, light);
    EXPECT_LT(left_sign_changes(heavy), left_sign_changes(light));
}

// Release fades the voice out to silence, then it reports finished (droppable).
TEST(LoopVoiceTest, ReleaseFadesToSilence) {
    LoopVoice voice(LoopKind::k_attach, 1000);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> steady(2u * 200u, 0.0F);
    voice.render(&steady, 200);
    EXPECT_FALSE(voice.finished());
    voice.release();
    std::vector<float> tail(2u * 200u, 0.0F);
    voice.render(&tail, 200);
    EXPECT_TRUE(voice.finished());
    EXPECT_LT(std::abs(tail[2 * 199]), 1e-4F);
}

// A loop tracks its source's placement: a source to the listener's right pans
// the voice to the right channel.
TEST(LoopVoiceTest, FollowsSourcePan) {
    LoopVoice voice(LoopKind::k_attach, 1000);
    voice.setPlacement(stereoGainFrom(spatialize({}, SoundVec3{0.0, -5'000.0, 0.0})));
    std::vector<float> out(2u * 500u, 0.0F);
    voice.render(&out, 500);
    double left_energy = 0.0;
    double right_energy = 0.0;
    for (int i = 250; i < 500; ++i) {
        left_energy += std::abs(out[2 * i]);
        right_energy += std::abs(out[2 * i + 1]);
    }
    EXPECT_GT(right_energy, left_energy * 2.0);
}

// The carve-work -> pitch mapping: rest stays at base, more work lifts it,
// clamped to a small musical range (a "bit up", not a siren).
TEST(LoopPitchScaleTest, ZeroWorkIsBaseMoreLiftsClamped) {
    EXPECT_DOUBLE_EQ(loopPitchScale(0.0), 1.0);
    EXPECT_GT(loopPitchScale(0.5), 1.0);
    EXPECT_GT(loopPitchScale(1.0), loopPitchScale(0.5));
    EXPECT_DOUBLE_EQ(loopPitchScale(5.0), loopPitchScale(1.0));
    EXPECT_DOUBLE_EQ(loopPitchScale(-3.0), 1.0);
    EXPECT_LT(loopPitchScale(1.0), 1.5);
}

// The attach-hum fix: a voice re-wanted after a brief release is revived
// (attack) rather than dying, so its phase never resets -- no "taktaktak"
// retrigger. The signal stays continuous across the release/revive seam.
TEST(LoopVoiceTest, ReviveAfterBriefReleaseStaysContinuous) {
    LoopVoice voice(LoopKind::k_attach, 44'100);
    voice.setPlacement({1.0F, 1.0F});
    std::vector<float> steady(2u * 2500u, 0.0F);
    voice.render(&steady, 2500);
    voice.release();
    std::vector<float> dip(2u * 5u, 0.0F);
    voice.render(&dip, 5);
    voice.attack();
    std::vector<float> resumed(2u * 2500u, 0.0F);
    voice.render(&resumed, 2500);
    EXPECT_FALSE(voice.finished());
    EXPECT_LT(std::abs(resumed[0] - dip[8]), 0.02F);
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

// A k_spin voice of each chaingun at level 1 sounds once spun up; at level 0 every rotor is
// silent.
std::vector<float> renderSpin(weapon::WeaponType w, double level) {
    LoopVoice voice(LoopKind::k_spin, k_rate, w);
    voice.setPlacement({1.0F, 1.0F});
    voice.setSpinLevels({level, level});
    std::vector<float> out(2u * 100u * k_ms, 0.0F);
    voice.render(&out, 100 * k_ms);
    return out;
}

TEST(LoopVoiceSpinTest, FullLevelSoundsAfter50Ms) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        std::vector<float> const out = renderSpin(w, 1.0);
        float peak = 0.0F;
        for (std::size_t i = 2u * 50u * k_ms; i < out.size(); ++i) {
            peak = std::max(peak, std::abs(out[i]));
        }
        EXPECT_GT(peak, 0.0F) << static_cast<int>(w);
    }
}

TEST(LoopVoiceSpinTest, ZeroLevelIsExactlySilent) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        std::vector<float> const out = renderSpin(w, 0.0);
        EXPECT_TRUE(std::ranges::all_of(out, [](float x) { return x == 0.0F; }))
            << static_cast<int>(w);
    }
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
        ASSERT_EQ(held[i], 0.0F) << i;
    }

    std::vector<float> resumed(2u * 20u * k_ms, 0.0F);
    voice.render(&resumed, 20 * k_ms, 1.0);
    EXPECT_GT(std::abs(resumed[resumed.size() - 2]), 0.0F);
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
    voice.stop(100.0);
    EXPECT_LE(samplesUntilFinished(&voice, 1.0, 48'000), 10 * k_ms + 1);
}

}  // namespace
}  // namespace unbound
