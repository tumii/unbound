/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_queue.hpp"

#include <vector>

#include "gtest/gtest.h"

namespace unbound {
namespace {

TEST(SoundQueueTest, QueueIsFifoAndDrainClears) {
    SoundQueue queue;
    queue.push(SoundEvent{.kind = SoundKind::k_fire, .origin = SoundOrigin::k_local});
    queue.push(SoundEvent{.kind = SoundKind::k_explosion, .origin = SoundOrigin::k_remote});

    std::vector<SoundEvent> const first = queue.drain();
    ASSERT_EQ(first.size(), 2u);
    EXPECT_EQ(first[0].kind, SoundKind::k_fire);
    EXPECT_EQ(first[0].origin, SoundOrigin::k_local);
    EXPECT_EQ(first[1].kind, SoundKind::k_explosion);
    EXPECT_EQ(first[1].origin, SoundOrigin::k_remote);

    EXPECT_TRUE(queue.drain().empty());
}

}  // namespace
}  // namespace unbound
