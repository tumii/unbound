#include "src/unbound/audio/sound.hpp"

#include <cmath>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/weapon/projectile_properties.hpp"

// The sound vocabulary: a pure per-weapon/per-load timbre map, a pure
// distance+pan spatializer, a stereo mixer, and the continuous loop voices.
namespace unbound {
namespace {

TEST(SoundTest, LocalAndRemoteVariantsDiffer) {
    ToneSpec const local_fire = synthesize({SoundKind::k_fire, SoundOrigin::k_local});
    ToneSpec const remote_fire = synthesize({SoundKind::k_fire, SoundOrigin::k_remote});
    EXPECT_NE(local_fire.freq_hz, remote_fire.freq_hz);

    ToneSpec const local_boom = synthesize({SoundKind::k_explosion, SoundOrigin::k_local});
    ToneSpec const remote_boom = synthesize({SoundKind::k_explosion, SoundOrigin::k_remote});
    EXPECT_NE(local_boom.freq_hz, remote_boom.freq_hz);

    // Kinds are clearly distinct (a fire blip is far higher than an explosion).
    EXPECT_GT(local_fire.freq_hz, local_boom.freq_hz);
    EXPECT_GT(local_boom.duration_ms, local_fire.duration_ms);
}

// Phase 2: each weapon's fired projectile has a distinct fire timbre, ordered
// by mass/size -- the chaingun's round cracks high, the mortar's coughs low.
TEST(SoundTest, PerWeaponFireTimbresDiffer) {
    auto const fire = [](weapon::ProjectileType kind) {
        return synthesize({SoundKind::k_fire, SoundOrigin::k_local, referenceWeapon(kind)});
    };
    double const chaingun = fire(weapon::ProjectileType::k_bullet_light).freq_hz;
    double const disc = fire(weapon::ProjectileType::k_disc).freq_hz;
    double const grenade = fire(weapon::ProjectileType::k_grenade).freq_hz;
    double const mortar = fire(weapon::ProjectileType::k_mortar_shell).freq_hz;
    EXPECT_GT(chaingun, disc);
    EXPECT_GT(disc, grenade);
    EXPECT_GT(grenade, mortar);
}

// PLAN-shuriken-launcher: the shuriken's own fire timbre is distinct from the disc's -- never pin
// the exact frequency (an engineering choice, not a documented contract number).
TEST(SoundTest, ShurikenFireTimbreDiffersFromTheDiscs) {
    auto const fire = [](weapon::WeaponType fired_by) {
        return synthesize({SoundKind::k_fire, SoundOrigin::k_local, fired_by});
    };
    EXPECT_NE(fire(weapon::WeaponType::k_shuriken_launcher_s).freq_hz,
              fire(weapon::WeaponType::k_disc_launcher_s).freq_hz);
}

// Phase 2: explosion oomph scales monotonically from the projectile's OWN blast
// figure (grenade load 300 < disc 500 < mortar 1000): a bigger load lowers the
// fundamental and lengthens/loudens the decay.
TEST(SoundTest, ExplosionOomphScalesWithLoad) {
    auto const boom = [](weapon::ProjectileType kind) {
        return synthesize({SoundKind::k_explosion, SoundOrigin::k_local, referenceWeapon(kind)});
    };
    ToneSpec const grenade = boom(weapon::ProjectileType::k_grenade);
    ToneSpec const disc = boom(weapon::ProjectileType::k_disc);
    ToneSpec const mortar = boom(weapon::ProjectileType::k_mortar_shell);
    // Lower fundamental for a bigger load.
    EXPECT_GT(grenade.freq_hz, disc.freq_hz);
    EXPECT_GT(disc.freq_hz, mortar.freq_hz);
    // Longer + louder for a bigger load.
    EXPECT_LE(grenade.duration_ms, disc.duration_ms);
    EXPECT_LE(disc.duration_ms, mortar.duration_ms);
    EXPECT_LE(grenade.amplitude, disc.amplitude);
    EXPECT_LE(disc.amplitude, mortar.amplitude);
}

// PLAN-mine-behaviour: the mine's own two beeps -- fixed tones, distinct from each other and from
// every other SoundKind. Never pin the exact Hz (an engineering value, not a documented contract
// number); only the inequalities the doc actually promises.
TEST(SoundTest, MineArmedAndAlertTonesAreDistinctFromEachOtherAndEveryOtherKind) {
    ToneSpec const armed = synthesize({SoundKind::k_mine_armed, SoundOrigin::k_local});
    ToneSpec const alert = synthesize({SoundKind::k_mine_alert, SoundOrigin::k_local});
    EXPECT_NE(armed.freq_hz, alert.freq_hz);

    // Fire/explosion timbres are per-projectile-kind (PerWeaponFireTimbresDiffer above), so "every
    // other kind" is checked against every REAL weapon-fired projectile kind, not k_ball --
    // its own doc comment (projectile.hpp) says it is not part of any playable loadout, kept only
    // because other existing tests construct one directly.
    for (weapon::ProjectileType kind :
         {weapon::ProjectileType::k_bullet_light, weapon::ProjectileType::k_disc,
          weapon::ProjectileType::k_grenade, weapon::ProjectileType::k_mortar_shell}) {
        ToneSpec const fire =
            synthesize({SoundKind::k_fire, SoundOrigin::k_local, referenceWeapon(kind)});
        ToneSpec const explosion =
            synthesize({SoundKind::k_explosion, SoundOrigin::k_local, referenceWeapon(kind)});
        EXPECT_NE(armed.freq_hz, fire.freq_hz) << "kind=" << static_cast<int>(kind);
        EXPECT_NE(alert.freq_hz, fire.freq_hz) << "kind=" << static_cast<int>(kind);
        EXPECT_NE(armed.freq_hz, explosion.freq_hz) << "kind=" << static_cast<int>(kind);
        EXPECT_NE(alert.freq_hz, explosion.freq_hz) << "kind=" << static_cast<int>(kind);
    }
    ToneSpec const melee = synthesize({SoundKind::k_melee_swing, SoundOrigin::k_local});
    EXPECT_NE(armed.freq_hz, melee.freq_hz);
    EXPECT_NE(alert.freq_hz, melee.freq_hz);
}

// SoundEvent::projectile_kind's own doc comment: "meaningless for ... k_mine_armed/k_mine_alert
// ... synthesize()'s ... mine branches never read it".
TEST(SoundTest, MineTonesIgnoreProjectileKind) {
    auto const armed_with = [](weapon::ProjectileType kind) {
        return synthesize({SoundKind::k_mine_armed, SoundOrigin::k_local, referenceWeapon(kind)});
    };
    ToneSpec const with_test_ball = armed_with(weapon::ProjectileType::k_ball);
    ToneSpec const with_grenade = armed_with(weapon::ProjectileType::k_grenade);
    ToneSpec const with_mortar = armed_with(weapon::ProjectileType::k_mortar_shell);
    EXPECT_EQ(with_test_ball.freq_hz, with_grenade.freq_hz);
    EXPECT_EQ(with_test_ball.freq_hz, with_mortar.freq_hz);
    EXPECT_EQ(with_test_ball.duration_ms, with_grenade.duration_ms);
    EXPECT_EQ(with_test_ball.amplitude, with_grenade.amplitude);
}

TEST(SoundTest, QueueIsFifoAndDrainClears) {
    SoundQueue queue;
    queue.push({SoundKind::k_fire, SoundOrigin::k_local});
    queue.push({SoundKind::k_explosion, SoundOrigin::k_remote});

    std::vector<SoundEvent> const first = queue.drain();
    ASSERT_EQ(first.size(), 2u);
    EXPECT_EQ(first[0].kind, SoundKind::k_fire);
    EXPECT_EQ(first[0].origin, SoundOrigin::k_local);
    EXPECT_EQ(first[1].kind, SoundKind::k_explosion);
    EXPECT_EQ(first[1].origin, SoundOrigin::k_remote);

    EXPECT_TRUE(queue.drain().empty());  // drained
}

// ---- Phase 1: spatializer (distance + pan) ---------------------------------

// A listener at the origin facing +x (yaw 0). Right vector = (sin,-cos) = -y,
// so a source at +y is to the player's left, at -y to the right.
TEST(SpatializeTest, DeadAheadIsCenteredAndAudible) {
    Spatialization const s = spatialize({}, SoundVec3{2'000.0, 0.0, 0.0});
    EXPECT_NEAR(s.pan, 0.0, 1e-9);
    EXPECT_FLOAT_EQ(s.gain, 1.0);  // inside the near-clamp: full
}

TEST(SpatializeTest, LeftAndRightPanToTheExtremes) {
    Spatialization const left = spatialize({}, SoundVec3{0.0, 5'000.0, 0.0});
    Spatialization const right = spatialize({}, SoundVec3{0.0, -5'000.0, 0.0});
    EXPECT_LT(left.pan, -0.99);
    EXPECT_GT(right.pan, 0.99);
}

TEST(SpatializeTest, FarSourceIsInaudible) {
    Spatialization const s = spatialize({}, SoundVec3{500'000.0, 0.0, 0.0});
    EXPECT_FLOAT_EQ(s.gain, 0.0);
}

TEST(SpatializeTest, GainFallsOffWithDistance) {
    double const near = spatialize({}, SoundVec3{5'000.0, 0.0, 0.0}).gain;
    double const far = spatialize({}, SoundVec3{50'000.0, 0.0, 0.0}).gain;
    EXPECT_GT(near, far);
    EXPECT_GT(far, 0.0);
}

TEST(StereoGainTest, HardLeftSilencesRight) {
    StereoGain const g = stereoGainFrom({1.0, -1.0});
    EXPECT_GT(g.left, 0.99F);
    EXPECT_NEAR(g.right, 0.0F, 1e-6F);
}

TEST(StereoGainTest, CenterIsEqualPower) {
    StereoGain const g = stereoGainFrom({1.0, 0.0});
    EXPECT_NEAR(g.left, 0.70710678F, 1e-4F);
    EXPECT_NEAR(g.right, 0.70710678F, 1e-4F);
}

// ---- Stereo SoundMixer (interleaved L/R) -----------------------------------
// 1000 Hz sample rate throughout: 1 sample per ms, so play_at_ns in ms*1e6
// maps to whole-sample offsets. The default schedule gain is centered+full
// {1,1}, so both channels equal the mono value.

TEST(SoundMixerTest, MixesOverlappingScheduledTones) {
    SoundMixer mixer(1000);
    mixer.schedule(/*play_at_ns=*/0, {0.5F, 0.5F, 0.5F});      // samples 0..2
    mixer.schedule(/*play_at_ns=*/2'000'000, {0.25F, 0.25F});  // starts at sample 2
    std::vector<float> const out = mixer.renderChunk(/*now_ns=*/0, /*samples=*/5);
    ASSERT_EQ(out.size(), 10u);      // 5 frames * 2 channels
    EXPECT_FLOAT_EQ(out[0], 0.5F);   // frame 0 left
    EXPECT_FLOAT_EQ(out[1], 0.5F);   // frame 0 right (centered == left)
    EXPECT_FLOAT_EQ(out[2], 0.5F);   // frame 1
    EXPECT_FLOAT_EQ(out[4], 0.75F);  // frame 2: the two tones overlap
    EXPECT_FLOAT_EQ(out[6], 0.25F);  // frame 3
    EXPECT_FLOAT_EQ(out[8], 0.0F);   // frame 4
}

TEST(SoundMixerTest, PlacesToneWithStereoGain) {
    SoundMixer mixer(1000);
    mixer.schedule(/*play_at_ns=*/0, {1.0F}, StereoGain{1.0F, 0.0F});  // hard left
    std::vector<float> const out = mixer.renderChunk(0, 1);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_FLOAT_EQ(out[0], 1.0F);  // left carries it
    EXPECT_FLOAT_EQ(out[1], 0.0F);  // right silent
}

TEST(SoundMixerTest, ClipsMixedSumToUnit) {
    SoundMixer mixer(1000);
    mixer.schedule(0, {0.8F});
    mixer.schedule(0, {0.8F});  // 1.6 summed -> clipped to 1.0
    std::vector<float> const out = mixer.renderChunk(0, 1);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_FLOAT_EQ(out[0], 1.0F);
    EXPECT_FLOAT_EQ(out[1], 1.0F);
}

TEST(SoundMixerTest, PlaysAScheduledToneOnceThenDropsIt) {
    SoundMixer mixer(1000);
    mixer.schedule(0, {1.0F, 1.0F});
    std::vector<float> const first = mixer.renderChunk(/*now_ns=*/0, 2);
    EXPECT_FLOAT_EQ(first[0], 1.0F);
    EXPECT_FLOAT_EQ(first[2], 1.0F);
    EXPECT_EQ(mixer.pendingCount(), 0u);  // fully played -> dropped, not repeated
    std::vector<float> const second = mixer.renderChunk(/*now_ns=*/2'000'000, 2);
    EXPECT_FLOAT_EQ(second[0], 0.0F);
    EXPECT_FLOAT_EQ(second[2], 0.0F);
}

TEST(SoundMixerTest, LateToneStartsAtCursorFromItsBeginning) {
    SoundMixer mixer(1000);
    mixer.schedule(/*play_at_ns=*/0, {1.0F, 1.0F});
    std::vector<float> const out = mixer.renderChunk(/*now_ns=*/10'000'000, 2);
    EXPECT_FLOAT_EQ(out[0], 1.0F);
    EXPECT_FLOAT_EQ(out[2], 1.0F);
}

// Regression: a tone spanning multiple chunks must play through ONCE, not
// restart on every chunk. A 3-sample tone pulled in 2-sample chunks must
// advance, then be dropped.
TEST(SoundMixerTest, MultiChunkToneDoesNotLoop) {
    SoundMixer mixer(1000);
    mixer.schedule(/*play_at_ns=*/0, {0.5F, 0.5F, 0.5F});                       // 3ms tone
    std::vector<float> const c1 = mixer.renderChunk(/*now_ns=*/10'000'000, 2);  // [10,12)ms
    EXPECT_FLOAT_EQ(c1[0], 0.5F);  // anchored to cursor 10ms, plays from its start
    EXPECT_FLOAT_EQ(c1[2], 0.5F);
    std::vector<float> const c2 = mixer.renderChunk(/*now_ns=*/12'000'000, 2);  // [12,14)ms
    EXPECT_FLOAT_EQ(c2[0], 0.5F);         // the 3rd sample -- CONTINUES
    EXPECT_FLOAT_EQ(c2[2], 0.0F);         // tone finished, not restarted
    EXPECT_EQ(mixer.pendingCount(), 0u);  // dropped, not looping forever
    std::vector<float> const c3 = mixer.renderChunk(/*now_ns=*/14'000'000, 2);
    EXPECT_FLOAT_EQ(c3[0], 0.0F);  // silence, no phantom replay
}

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

// --- retimeTone (PLAN-replay-playback) ----------------------------------------------------------

std::vector<float> ramp(std::size_t n) {
    std::vector<float> out(n);
    for (std::size_t i = 0; i < n; ++i) out[i] = static_cast<float>(i) * 0.1F - 0.3F;
    return out;
}

TEST(RetimeToneTest, RateOneIsTheIdentity) {
    std::vector<float> const pcm = ramp(17);
    EXPECT_EQ(retimeTone(pcm, 1.0), pcm);
}

TEST(RetimeToneTest, RateTwoKeepsEverySecondSample) {
    std::vector<float> const pcm = ramp(10);
    std::vector<float> const out = retimeTone(pcm, 2.0);
    ASSERT_EQ(out.size(), 5u);
    for (std::size_t i = 0; i < out.size(); ++i) EXPECT_FLOAT_EQ(out[i], pcm[2 * i]) << i;
}

TEST(RetimeToneTest, RateMinusOneIsTheExactReverse) {
    std::vector<float> const pcm = ramp(13);
    std::vector<float> const reversed(pcm.rbegin(), pcm.rend());
    EXPECT_EQ(retimeTone(pcm, -1.0), reversed);
}

TEST(RetimeToneTest, RatesBeyondTheBandBehaveAsTheBandEdge) {
    std::vector<float> const pcm = ramp(40);
    EXPECT_EQ(retimeTone(pcm, 10.0), retimeTone(pcm, k_playback_rate_max));
    EXPECT_EQ(retimeTone(pcm, -10.0), retimeTone(pcm, -k_playback_rate_max));
    EXPECT_EQ(retimeTone(pcm, 0.01), retimeTone(pcm, k_playback_rate_min));
    EXPECT_EQ(retimeTone(pcm, -0.01), retimeTone(pcm, -k_playback_rate_min));
}

TEST(RetimeToneTest, SlowerRatesLengthenAndFasterRatesShorten) {
    std::vector<float> const pcm = ramp(40);
    EXPECT_GT(retimeTone(pcm, 0.5).size(), pcm.size());
    EXPECT_LT(retimeTone(pcm, 1.5).size(), pcm.size());
    EXPECT_EQ(retimeTone(pcm, -0.5).size(), retimeTone(pcm, 0.5).size());
}

TEST(RetimeToneTest, EmptyInIsEmptyOut) {
    EXPECT_TRUE(retimeTone({}, 2.0).empty());
    EXPECT_TRUE(retimeTone({}, -1.0).empty());
}

TEST(SoundEventTest, LiveRatesDefaultToOne) {
    EXPECT_EQ(SoundEvent{}.playback_rate, 1.0);
    EXPECT_EQ(LoopSource{}.rate, 1.0);
}

}  // namespace
}  // namespace unbound
