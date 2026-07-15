#include "src/fpsz/audio/sound.hpp"

#include <vector>

#include "gtest/gtest.h"

// The sound vocabulary: a pure kind/origin -> tone mapping (local and remote
// variants differ, kinds differ) and a FIFO queue that hands every event to
// the sound thread.
namespace fpsz {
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

// 1000 Hz sample rate throughout: 1 sample per ms, so play_at_ns in ms*1e6
// maps to whole-sample offsets and the arithmetic stays legible.
TEST(SoundMixerTest, MixesOverlappingScheduledTones) {
    SoundMixer mixer(1000);
    // Exact binary fractions summing under 1.0, so the overlap is visible and
    // the clip step (tested separately) doesn't mask it.
    mixer.schedule(/*play_at_ns=*/0, {0.5F, 0.5F, 0.5F});      // samples 0..2
    mixer.schedule(/*play_at_ns=*/2'000'000, {0.25F, 0.25F});  // starts at sample 2
    std::vector<float> const out = mixer.renderChunk(/*now_ns=*/0, /*samples=*/5);
    ASSERT_EQ(out.size(), 5u);
    EXPECT_FLOAT_EQ(out[0], 0.5F);
    EXPECT_FLOAT_EQ(out[1], 0.5F);
    EXPECT_FLOAT_EQ(out[2], 0.75F);  // the two tones overlap on this sample
    EXPECT_FLOAT_EQ(out[3], 0.25F);
    EXPECT_FLOAT_EQ(out[4], 0.0F);
}

TEST(SoundMixerTest, ClipsMixedSumToUnit) {
    SoundMixer mixer(1000);
    mixer.schedule(0, {0.8F});
    mixer.schedule(0, {0.8F});  // 1.6 summed -> clipped to 1.0
    std::vector<float> const out = mixer.renderChunk(0, 1);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_FLOAT_EQ(out[0], 1.0F);
}

TEST(SoundMixerTest, PlaysAScheduledToneOnceThenDropsIt) {
    SoundMixer mixer(1000);
    mixer.schedule(0, {1.0F, 1.0F});
    std::vector<float> const first = mixer.renderChunk(/*now_ns=*/0, 2);
    EXPECT_FLOAT_EQ(first[0], 1.0F);
    EXPECT_FLOAT_EQ(first[1], 1.0F);
    EXPECT_EQ(mixer.pendingCount(), 0u);  // fully played -> dropped, not repeated
    std::vector<float> const second = mixer.renderChunk(/*now_ns=*/2'000'000, 2);
    EXPECT_FLOAT_EQ(second[0], 0.0F);
    EXPECT_FLOAT_EQ(second[1], 0.0F);
}

TEST(SoundMixerTest, LateToneStartsAtCursorFromItsBeginning) {
    SoundMixer mixer(1000);
    // The cursor initializes at 10ms; a tone scheduled for ms 0 (already past)
    // plays from its first sample at the cursor rather than being skipped.
    mixer.schedule(/*play_at_ns=*/0, {1.0F, 1.0F});
    std::vector<float> const out = mixer.renderChunk(/*now_ns=*/10'000'000, 2);
    EXPECT_FLOAT_EQ(out[0], 1.0F);
    EXPECT_FLOAT_EQ(out[1], 1.0F);
}

// Regression: a tone spanning multiple chunks must play through ONCE, not
// restart on every chunk. The old code re-clamped play_at to the advancing
// cursor each chunk, replaying sample 0 forever -- an endless hum that also grew
// m_pending without bound. Here a 3-sample tone is pulled in 2-sample chunks: it
// must advance (not repeat) and then be dropped.
TEST(SoundMixerTest, MultiChunkToneDoesNotLoop) {
    SoundMixer mixer(1000);
    mixer.schedule(/*play_at_ns=*/0, {0.5F, 0.5F, 0.5F});                       // 3ms tone
    std::vector<float> const c1 = mixer.renderChunk(/*now_ns=*/10'000'000, 2);  // [10,12)ms
    EXPECT_FLOAT_EQ(c1[0], 0.5F);  // anchored to cursor 10ms, plays from its start
    EXPECT_FLOAT_EQ(c1[1], 0.5F);
    std::vector<float> const c2 = mixer.renderChunk(/*now_ns=*/12'000'000, 2);  // [12,14)ms
    EXPECT_FLOAT_EQ(c2[0], 0.5F);         // the 3rd sample -- CONTINUES
    EXPECT_FLOAT_EQ(c2[1], 0.0F);         // tone finished, not restarted
    EXPECT_EQ(mixer.pendingCount(), 0u);  // dropped, not looping forever
    std::vector<float> const c3 = mixer.renderChunk(/*now_ns=*/14'000'000, 2);
    EXPECT_FLOAT_EQ(c3[0], 0.0F);  // silence, no phantom replay
    EXPECT_FLOAT_EQ(c3[1], 0.0F);
}

}  // namespace
}  // namespace fpsz
