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

}  // namespace
}  // namespace fpsz
