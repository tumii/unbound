#include "src/unbound/audio/voice.hpp"

#include <algorithm>
#include <cmath>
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

}  // namespace
}  // namespace unbound
