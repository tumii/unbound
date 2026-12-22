/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/delay_ring.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"

// DelayRing over hand-made ticks: batch boundaries, keys, messages, what is due, retention.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Datagrams = std::vector<Bytes>;

constexpr std::int64_t k_batch = k_delay_batch_max_ticks;
constexpr std::int64_t k_key_period = replay::k_keyframe_period_ticks;

// The world after ring tick `n`: one agent that walks, so every tick's world differs.
WorldState worldAt(std::int64_t n) {
    WorldState w;
    w.tick = tickFromNanos((n + 1) * k_test_tick_ns);
    w.agents = {makeAgent(static_cast<double>(n * 13), 0.0, 1)};
    return w;
}

WorldPresentation presentationAt(std::int64_t n) {
    WorldPresentation p;
    p.agents[1].ski_preparing = n % 2 == 0;
    return p;
}

Bytes bytesAt(std::int64_t n) {
    WorldPresentation const p = presentationAt(n);
    return serializeWorldState(worldAt(n), k_delay_world_sections, &p);
}

// A datagram of `type`; the ring never decodes a payload, so a number is payload enough.
Bytes datagram(MessageType type, int payload) {
    return {std::byte{toUnderlying(type)}, static_cast<std::byte>(payload)};
}

// A ring and the tick count fed to it.
struct Feed {
    DelayRing ring;
    std::int64_t ticks = 0;
    std::uint32_t generation = 0;

    explicit Feed(std::int64_t retain_ticks) : ring(retain_ticks) {}

    void run(std::int64_t count) {
        for (std::int64_t i = 0; i < count; ++i, ++ticks) {
            ring.tick(worldAt(ticks), presentationAt(ticks), generation);
        }
    }
    void changeMap() { ++generation; }

    // Batch `number`, which must be held and closed.
    DelayBatch batch(std::uint64_t number) const {
        Bytes const* const held = ring.dueBatch(number, 0);
        if (held == nullptr) {
            ADD_FAILURE() << "batch " << number << " is not held";
            return {};
        }
        return decodeDelayBatch(*held);
    }

    // Every held batch in number order.
    std::vector<DelayBatch> held() const {
        std::vector<DelayBatch> out;
        std::optional<std::uint64_t> const oldest = ring.oldest();
        if (!oldest) return out;
        for (std::uint64_t n = *oldest; ring.dueBatch(n, 0) != nullptr; ++n) {
            out.push_back(batch(n));
        }
        return out;
    }
};

std::uint64_t lastTick(DelayBatch const& b) { return b.first_tick + b.tick_count - 1; }

Datagrams datagramsOf(DelayBatch const& b) {
    Datagrams out;
    for (DelayMessage const& m : b.messages) out.push_back(m.datagram);
    return out;
}

// ---- batch boundaries ----

TEST(DelayRingTest, ABatchClosesAtItsLastTickAndNotBefore) {
    Feed feed(1000);
    feed.run(k_batch - 1);
    EXPECT_FALSE(feed.ring.oldest().has_value());
    EXPECT_EQ(feed.ring.dueBatch(0, 0), nullptr) << "an open batch is handed out";
    EXPECT_EQ(feed.ring.bytes(), 0u);
    feed.run(1);
    EXPECT_EQ(feed.ring.oldest(), 0u);
    ASSERT_NE(feed.ring.dueBatch(0, 0), nullptr);
    EXPECT_EQ(feed.batch(0).first_tick, 0u);
    EXPECT_EQ(feed.batch(0).tick_count, k_delay_batch_max_ticks);
    EXPECT_EQ(feed.ring.dueBatch(1, 0), nullptr);
}

TEST(DelayRingTest, BatchesCoverEveryTickOnceAcrossMapChanges) {
    Feed feed(1000);
    // Changes inside a batch, on a batch boundary, and on two ticks in a row.
    for (std::int64_t const ticks : {k_batch + 2, 2 * k_batch, std::int64_t{1}, std::int64_t{1},
                                     std::int64_t{3}, 2 * k_batch}) {
        feed.run(ticks);
        feed.changeMap();
    }
    std::uint64_t next = 0;
    std::uint32_t generation = 0;
    for (DelayBatch const& b : feed.held()) {
        EXPECT_EQ(b.first_tick, next);
        next += b.tick_count;
        EXPECT_GE(b.map_generation, generation);
        generation = b.map_generation;
    }
    EXPECT_EQ(next, static_cast<std::uint64_t>(feed.ticks));
}

TEST(DelayRingTest, AMapChangeClosesTheOpenBatchEarlyAndOpensAKeyOfTheNewMap) {
    Feed feed(1000);
    feed.run(2);
    feed.changeMap();
    EXPECT_FALSE(feed.ring.oldest().has_value());
    feed.run(1);  // the first tick on the new map closes the old map's batch
    ASSERT_EQ(feed.ring.oldest(), 0u);
    EXPECT_EQ(feed.batch(0).tick_count, 2);
    EXPECT_EQ(feed.batch(0).map_generation, 0u);
    EXPECT_EQ(feed.ring.dueBatch(1, 0), nullptr);

    feed.run(k_batch - 1);
    DelayBatch const second = feed.batch(1);
    EXPECT_EQ(second.first_tick, 2u);
    EXPECT_EQ(second.tick_count, k_delay_batch_max_ticks);
    EXPECT_EQ(second.map_generation, 1u);
    EXPECT_TRUE(second.key);
}

// ---- keys ----

TEST(DelayRingTest, KeysAreTheFirstBatchEachMapChangeAndOnePerPeriod) {
    Feed feed(3 * k_key_period);
    feed.run(k_batch * 20 + 2);
    feed.changeMap();  // off the batch grid, so the period restarts from this key
    feed.run(2 * k_key_period + k_batch);

    std::vector<DelayBatch> const batches = feed.held();
    ASSERT_FALSE(batches.empty());
    std::size_t periodic = 0;
    std::uint64_t last_key = 0;
    for (std::size_t i = 0; i < batches.size(); ++i) {
        DelayBatch const& b = batches[i];
        bool const new_map = i > 0 && b.map_generation != batches[i - 1].map_generation;
        bool const period_over =
            b.first_tick - last_key >= static_cast<std::uint64_t>(k_key_period);
        EXPECT_EQ(b.key, i == 0 || new_map || period_over) << "batch " << i;
        if (b.key) last_key = b.first_tick;
        if (period_over) ++periodic;
    }
    EXPECT_EQ(periodic, 2u);
}

// ---- worlds ----

TEST(DelayRingTest, EveryBatchDecodesToTheWorldAfterItsFirstTick) {
    Feed feed(2 * k_key_period);
    feed.run(k_batch * 3 + 1);
    feed.changeMap();
    feed.run(k_key_period + 7 * k_batch);
    DelayWorldDecoder decoder;
    std::size_t deltas = 0;
    for (DelayBatch const& b : feed.held()) {
        std::optional<Bytes> const world = decoder.feed(b);
        ASSERT_TRUE(world.has_value()) << "tick " << b.first_tick;
        EXPECT_EQ(*world, bytesAt(static_cast<std::int64_t>(b.first_tick)))
            << "tick " << b.first_tick;
        if (!b.key) ++deltas;
    }
    EXPECT_GT(deltas, 0u);
}

// ---- messages ----

TEST(DelayRingTest, MessagesCarryTheOffsetOfTheTickTheyWereObservedFor) {
    Feed feed(1000);
    feed.run(k_batch);  // the key, so the batch under test has no convergent group
    std::vector<DelayMessage> expected;
    for (int offset = 0; offset < k_batch; ++offset) {
        if (offset == 2) {  // a tick without messages
            feed.run(1);
            continue;
        }
        for (int i = 0; i < 2; ++i) {
            // Types out of enumerator order: feed order decides, not the type.
            Bytes const dg =
                datagram(i == 0 ? MessageType::k_match_event : MessageType::k_chat_line, offset);
            feed.ring.observe(dg);
            expected.push_back({static_cast<std::uint8_t>(offset), dg});
        }
        feed.run(1);
    }
    EXPECT_EQ(feed.batch(1).messages, expected);
}

TEST(DelayRingTest, OnlyRecordedMessagesAreKept) {
    Feed feed(1000);
    feed.run(k_batch);
    Bytes const chat = datagram(MessageType::k_chat_line, 1);
    Bytes const events = datagram(MessageType::k_game_events, 2);
    feed.ring.observe(chat);
    for (MessageType const type :
         {MessageType::k_snapshot, MessageType::k_welcome, MessageType::k_hit_confirm,
          MessageType::k_stats_batch, MessageType::k_delay_batch, MessageType::k_delay_state}) {
        feed.ring.observe(datagram(type, 0));
    }
    feed.ring.observe({});
    feed.ring.observe({std::byte{0}});
    feed.ring.observe({std::byte{toUnderlying(MessageType::k_num_messages)}});
    feed.ring.observe({std::byte{0xFF}, std::byte{1}});
    feed.ring.observe(events);
    feed.run(k_batch);
    EXPECT_EQ(datagramsOf(feed.batch(1)), (Datagrams{chat, events}));
}

TEST(DelayRingTest, AKeyStartsWithTheLatestConvergentDatagramsThenItsTicksOwn) {
    Bytes const old_roster = datagram(MessageType::k_roster, 1);
    Bytes const roster = datagram(MessageType::k_roster, 2);
    Bytes const rules = datagram(MessageType::k_sim_rules, 3);
    Bytes const old_stats = datagram(MessageType::k_stats, 4);
    Bytes const stats = datagram(MessageType::k_stats, 5);
    Bytes const chat = datagram(MessageType::k_chat_line, 6);
    Bytes const late_chat = datagram(MessageType::k_chat_line, 7);

    Feed feed(1000);
    feed.ring.observe(rules);
    feed.ring.observe(old_roster);
    feed.ring.observe(old_stats);
    feed.run(k_batch);
    feed.ring.observe(roster);
    feed.run(k_batch);
    feed.changeMap();
    feed.ring.observe(chat);
    feed.ring.observe(stats);
    feed.run(1);
    feed.ring.observe(late_chat);
    feed.run(k_batch - 1);

    // The first key's own convergent datagrams are there twice: in the group (ascending type)
    // and in observe order.
    EXPECT_EQ(datagramsOf(feed.batch(0)),
              (Datagrams{old_roster, old_stats, rules, rules, old_roster, old_stats}));
    ASSERT_FALSE(feed.batch(1).key);
    EXPECT_EQ(datagramsOf(feed.batch(1)), Datagrams{roster}) << "a delta batch has no group";
    ASSERT_TRUE(feed.batch(2).key);
    EXPECT_EQ(feed.batch(2).messages,
              (std::vector<DelayMessage>{
                  {0, roster}, {0, stats}, {0, rules}, {0, chat}, {0, stats}, {1, late_chat}}));
}

TEST(DelayRingTest, APeriodicKeyRestatesTheConvergentGroup) {
    Bytes const roster = datagram(MessageType::k_roster, 1);
    Feed feed(2 * k_key_period);
    feed.ring.observe(roster);
    feed.run(k_key_period + k_batch);
    DelayBatch const last = feed.held().back();
    ASSERT_TRUE(last.key);
    ASSERT_GT(last.first_tick, 0u);
    EXPECT_EQ(last.messages, (std::vector<DelayMessage>{{0, roster}}));
}

// ---- due ----

TEST(DelayRingTest, TheFirstKeyIsDueExactlyDelayTicksAfterItsLastTick) {
    for (std::int64_t const delay :
         {std::int64_t{0}, std::int64_t{1}, k_batch, std::int64_t{300}}) {
        Feed feed(300);
        feed.run(k_batch + delay - 1);
        EXPECT_FALSE(feed.ring.startFor(delay).has_value()) << "delay " << delay;
        EXPECT_EQ(feed.ring.dueBatch(0, delay), nullptr) << "delay " << delay;
        feed.run(1);
        EXPECT_EQ(feed.ring.startFor(delay), 0u) << "delay " << delay;
        EXPECT_NE(feed.ring.dueBatch(0, delay), nullptr) << "delay " << delay;
    }
}

TEST(DelayRingTest, StartForNamesTheNewestDueKeyAndDueBatchOnlyWhatIsOldEnough) {
    constexpr std::int64_t k_retain = 700;
    std::vector<std::int64_t> const delays = {0, 1, 4, 5, 6, 250, 499, 500, k_retain};
    Feed feed(k_retain);
    std::map<std::uint64_t, DelayBatch> closed;
    std::uint64_t next = 0;
    for (std::int64_t t = 0; t < 2600; ++t) {
        if (t == 203 || t == 204 || t == 1100 || t == 1851) feed.changeMap();
        feed.run(1);
        while (Bytes const* dg = feed.ring.dueBatch(next, 0)) {
            closed.emplace(next++, decodeDelayBatch(*dg));
        }
        for (std::int64_t const delay : delays) {
            std::optional<std::uint64_t> newest_key;
            for (auto const& [number, b] : closed) {
                bool const old_enough = static_cast<std::int64_t>(lastTick(b)) + delay <= t;
                bool const held = number >= feed.ring.oldest().value();
                ASSERT_EQ(feed.ring.dueBatch(number, delay) != nullptr, old_enough && held)
                    << "tick " << t << " delay " << delay << " batch " << number;
                if (old_enough && b.key) newest_key = number;
            }
            ASSERT_EQ(feed.ring.startFor(delay), newest_key) << "tick " << t << " delay " << delay;
        }
    }
}

TEST(DelayRingTest, UnknownAndOpenBatchesAreNotDue) {
    Feed feed(1000);
    EXPECT_FALSE(feed.ring.startFor(0).has_value());
    EXPECT_EQ(feed.ring.dueBatch(0, 0), nullptr);
    feed.run(k_batch + 1);
    EXPECT_NE(feed.ring.dueBatch(0, 0), nullptr);
    EXPECT_EQ(feed.ring.dueBatch(1, 0), nullptr) << "still open";
    EXPECT_EQ(feed.ring.dueBatch(2, 0), nullptr);
    EXPECT_EQ(feed.ring.dueBatch(std::numeric_limits<std::uint64_t>::max(), 0), nullptr);
}

// ---- ticksUntilStart ----

TEST(DelayRingTest, TicksUntilStartCountsDownToTheTickThatGivesAStart) {
    for (std::int64_t const delay :
         {std::int64_t{0}, std::int64_t{1}, k_batch, std::int64_t{300}}) {
        Feed feed(300);
        EXPECT_EQ(feed.ring.ticksUntilStart(delay), delay + k_batch);
        for (std::int64_t left = delay + k_batch; left > 0; --left) {
            ASSERT_EQ(feed.ring.ticksUntilStart(delay), left) << "delay " << delay;
            ASSERT_FALSE(feed.ring.startFor(delay).has_value()) << "delay " << delay;
            feed.run(1);
        }
        EXPECT_TRUE(feed.ring.startFor(delay).has_value()) << "delay " << delay;
        for (int i = 0; i < 12; ++i, feed.run(1)) {
            EXPECT_EQ(feed.ring.ticksUntilStart(delay), 0) << "delay " << delay;
        }
    }
}

TEST(DelayRingTest, TicksUntilStartIsZeroOnceAnEarlyClosedFirstBatchIsDue) {
    Feed feed(300);
    feed.run(2);
    feed.changeMap();
    for (int i = 0; i < 40; ++i) {
        feed.run(1);
        if (feed.ring.startFor(20)) EXPECT_EQ(feed.ring.ticksUntilStart(20), 0);
    }
    EXPECT_TRUE(feed.ring.startFor(20).has_value());
}

// ---- retention ----

TEST(DelayRingTest, TheRingAlwaysKeepsAStartAtTheRetainedDelayAndDropsWhatIsOlder) {
    constexpr std::int64_t k_retain = 600;
    Feed feed(k_retain);
    feed.run(k_retain + k_batch);
    std::uint64_t drops = 0;
    std::uint64_t oldest = feed.ring.oldest().value();
    EXPECT_EQ(oldest, 0u);
    for (std::int64_t i = 0; i < 4 * k_key_period; ++i) {
        // The oldest segment is the one a spectator at the retained delay starts in.
        ASSERT_EQ(feed.ring.startFor(k_retain), feed.ring.oldest()) << "tick " << feed.ticks;
        feed.run(1);
        std::uint64_t const now = feed.ring.oldest().value();
        ASSERT_GE(now, oldest);
        if (now != oldest) {
            ++drops;
            EXPECT_TRUE(feed.batch(now).key);
            EXPECT_EQ(feed.ring.dueBatch(now - 1, k_retain), nullptr) << "a dropped batch";
            EXPECT_EQ(feed.ring.dueBatch(0, k_retain), nullptr) << "a dropped batch";
        }
        oldest = now;
    }
    EXPECT_GE(drops, 3u);
    // Nothing between the oldest batch and the newest is missing.
    std::vector<DelayBatch> const held = feed.held();
    for (std::size_t i = 1; i < held.size(); ++i) {
        EXPECT_EQ(held[i].first_tick, lastTick(held[i - 1]) + 1);
    }
    EXPECT_GE(static_cast<std::int64_t>(lastTick(held.back())), feed.ticks - k_batch);
}

TEST(DelayRingTest, BytesIsTheSumOfTheHeldDatagrams) {
    Feed feed(200);
    for (int i = 0; i < 40; ++i) {
        feed.run(37);
        std::size_t sum = 0;
        for (std::uint64_t n = feed.ring.oldest().value(); feed.ring.dueBatch(n, 0) != nullptr;
             ++n) {
            sum += feed.ring.dueBatch(n, 0)->size();
        }
        EXPECT_EQ(feed.ring.bytes(), sum) << "tick " << feed.ticks;
    }
}

TEST(DelayRingTest, TheRingStopsGrowingOnceTheRetainedPastAndOneSegmentAreRecorded) {
    constexpr std::int64_t k_retain = 600;
    DelayRing ring(k_retain);
    WorldState const world = worldAt(0);  // one unchanging world: size follows the span held
    WorldPresentation const presentation = presentationAt(0);
    auto const peak_over = [&](std::int64_t ticks) {
        std::size_t peak = 0;
        for (std::int64_t i = 0; i < ticks; ++i) {
            ring.tick(world, presentation, 0);
            peak = std::max(peak, ring.bytes());
        }
        return peak;
    };
    (void)peak_over(k_retain + 2 * k_key_period);
    std::size_t const early = peak_over(k_key_period);
    for (int segment = 0; segment < 6; ++segment) {
        EXPECT_LE(peak_over(k_key_period), early) << "segment " << segment;
    }
}

}  // namespace
}  // namespace unbound
