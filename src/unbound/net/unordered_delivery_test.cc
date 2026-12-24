/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/unordered_delivery.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

TEST(DeliversOnArrivalTest, TrueForEventsHitConfirmsAndDamage) {
    EXPECT_TRUE(deliversOnArrival(encodeGameEvents({NetGameEvent{}})));
    EXPECT_TRUE(deliversOnArrival(encodeHitConfirm(HitConfirmData{7, true})));
    EXPECT_TRUE(deliversOnArrival(encodeDamageTaken(DamageTakenData{})));
}

TEST(DeliversOnArrivalTest, FalseForMessagesThatBuildOnEachOther) {
    EXPECT_FALSE(deliversOnArrival(encodeWelcome(1, WorldState{})));
    EXPECT_FALSE(deliversOnArrival(encodeChatLine(ChatLine{})));
    EXPECT_FALSE(deliversOnArrival(encodeMatchEvent(MatchEventData{})));
    EXPECT_FALSE(deliversOnArrival(encodeDelayState(DelayStateData{})));
    EXPECT_FALSE(deliversOnArrival(encodeDelayBatch(DelayBatch{})));
}

TEST(DeliversOnArrivalTest, FalseForAnEmptyPayload) { EXPECT_FALSE(deliversOnArrival({})); }

// Every first byte, unknown ones (0xFE) included; the second byte never counts.
TEST(DeliversOnArrivalTest, ExactlyThreeFirstBytesAreTrue) {
    for (int value = 0; value < 256; ++value) {
        auto const type = static_cast<MessageType>(value);
        bool const expected = type == MessageType::k_game_events ||
                              type == MessageType::k_hit_confirm ||
                              type == MessageType::k_damage_taken;
        std::vector<std::byte> const payload{static_cast<std::byte>(value),
                                             static_cast<std::byte>(MessageType::k_hit_confirm)};
        EXPECT_EQ(deliversOnArrival(payload), expected) << "first byte " << value;
    }
}

}  // namespace
}  // namespace unbound
