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
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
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

TEST(DelayRingTest, ASteppedFightWithRunningCooldownsDecodesToTheRecordedWorlds) {
    GameMap const map = makeFlatMap();
    WorldState world;
    for (std::uint64_t id = 1; id <= 4; ++id)
        world.agents.push_back(makeAgent(4000.0 * static_cast<double>(id), 3000.0, id));
    DelayRing ring(2 * k_key_period);
    std::vector<Bytes> recorded;
    std::vector<bool> cooling;
    for (int t = 0; t < k_key_period + 10 * k_batch; ++t) {
        WorldInput in;
        for (int i = 0; i < 4; ++i)
            in.agent_inputs.push_back(i % 2 == 0 ? egoInput(t) : botInput(t));
        world = stepWorld(world, in, map);
        WorldPresentation const shown = presentationAt(t);
        ring.tick(world, shown, 0);
        recorded.push_back(serializeWorldState(world, k_delay_world_sections, &shown));
        cooling.push_back(std::ranges::any_of(world.agents, [](PlayerState const& a) {
            return a.live.slots.cooldown_remaining[a.live.slots.current] > 0 * ns;
        }));
    }
    DelayWorldDecoder decoder;
    std::size_t keys = 0;
    std::size_t cooling_deltas = 0;
    for (std::uint64_t n = 0; Bytes const* const held = ring.dueBatch(n, 0); ++n) {
        DelayBatch const batch = decodeDelayBatch(*held);
        std::optional<Bytes> const got = decoder.feed(batch);
        ASSERT_TRUE(got.has_value()) << "batch " << n;
        EXPECT_TRUE(*got == recorded.at(batch.first_tick)) << "tick " << batch.first_tick;
        if (batch.key) {
            ++keys;
        } else if (cooling.at(batch.first_tick)) {
            ++cooling_deltas;
        }
    }
    EXPECT_GE(keys, 2U) << "test setup: no key after the first";
    EXPECT_GT(cooling_deltas, 0U) << "test setup: no cooldown ran";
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

// ---- nextKeyAfter ----

TEST(DelayRingTest, NextKeyAfterNamesTheOldestHeldKeyAboveANumberDueOrNot) {
    Feed feed(2 * k_key_period);
    EXPECT_FALSE(feed.ring.nextKeyAfter(0).has_value()) << "an empty ring";
    feed.run(k_batch);
    EXPECT_FALSE(feed.ring.nextKeyAfter(0).has_value()) << "the first key is not above itself";
    // Two keys in a row from a quick map change, then periodic ones; long enough to drop some.
    feed.run(3 * k_batch);
    feed.changeMap();
    feed.run(2);
    feed.changeMap();
    std::size_t asked = 0;
    for (int round = 0; round < 8; ++round) {
        feed.run(k_key_period / 2 + 1);
        std::vector<DelayBatch> const held = feed.held();
        std::uint64_t const oldest = feed.ring.oldest().value();
        for (std::uint64_t number = 0; number < oldest + held.size() + 2; ++number) {
            std::optional<std::uint64_t> expected;
            for (std::size_t i = 0; i < held.size() && !expected; ++i) {
                if (held[i].key && oldest + i > number) expected = oldest + i;
            }
            ASSERT_EQ(feed.ring.nextKeyAfter(number), expected)
                << "round " << round << " number " << number;
            ++asked;
        }
    }
    EXPECT_GT(feed.ring.oldest().value(), 0u) << "test setup: nothing was dropped";
    EXPECT_GT(asked, 0u);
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

// How many more ticks `feed` needs until startFor(delay) has a value.
std::int64_t ticksToStart(Feed feed, std::int64_t delay) {
    std::int64_t ticks = 0;
    while (!feed.ring.startFor(delay)) {
        feed.run(1);
        ++ticks;
    }
    return ticks;
}

TEST(DelayRingTest, AnEarlyClosedFirstBatchMakesTicksUntilStartTooHighOnlyUntilItCloses) {
    constexpr std::int64_t k_delay = 20;
    for (std::int64_t cut = 1; cut < k_batch; ++cut) {
        Feed feed(300);
        feed.run(cut);
        feed.changeMap();
        std::int64_t const over = feed.ring.ticksUntilStart(k_delay) - ticksToStart(feed, k_delay);
        EXPECT_GE(over, 0) << "cut " << cut;
        EXPECT_LE(over, k_batch - 1) << "cut " << cut;
        feed.run(1);  // closes the old map's batch
        ASSERT_TRUE(feed.ring.oldest().has_value());
        while (!feed.ring.startFor(k_delay)) {
            ASSERT_EQ(feed.ring.ticksUntilStart(k_delay), ticksToStart(feed, k_delay))
                << "cut " << cut << " tick " << feed.ticks;
            feed.run(1);
        }
        EXPECT_EQ(feed.ring.ticksUntilStart(k_delay), 0);
    }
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

// ---- the limits of one batch ----

constexpr std::size_t k_byte_limit = k_max_delay_batch_bytes;
constexpr std::size_t k_count_limit = k_max_delay_batch_messages;

// A datagram of `type` that is `size` bytes long, told apart from others by `tag`.
Bytes sized(MessageType type, std::size_t size, std::size_t tag = 0) {
    Bytes out(size, std::byte{0x5A});
    out[0] = std::byte{toUnderlying(type)};
    for (std::size_t i = 1; i < std::min<std::size_t>(size, 3); ++i, tag >>= 8) {
        out[i] = static_cast<std::byte>(tag);
    }
    return out;
}

bool isChatOrVoice(Bytes const& dg) {
    return messageType(dg) == MessageType::k_chat_line ||
           messageType(dg) == MessageType::k_voice_line;
}

// Feeds one whole batch: `messages` in order, each for the tick of its offset.
void runBatch(Feed& feed, std::vector<DelayMessage> const& messages) {
    std::size_t next = 0;
    for (int offset = 0; offset < k_batch; ++offset) {
        for (; next < messages.size() && messages[next].tick_offset == offset; ++next) {
            feed.ring.observe(messages[next].datagram);
        }
        feed.run(1);
    }
    ASSERT_EQ(next, messages.size()) << "test setup: offsets in order";
}

// The second batch, a delta without a convergent group, of a ring fed `messages` during it.
DelayBatch deltaBatchWith(std::vector<DelayMessage> const& messages,
                          std::size_t* datagram_bytes = nullptr) {
    Feed feed(1000);
    feed.run(k_batch);
    runBatch(feed, messages);
    if (datagram_bytes != nullptr) *datagram_bytes = feed.ring.dueBatch(1, 0)->size();
    return feed.batch(1);
}

// Every held batch decodes, on an unbroken chain, to the world after its first tick.
void expectWorldsIntact(Feed const& feed) {
    DelayWorldDecoder decoder;
    for (DelayBatch const& b : feed.held()) {
        EXPECT_TRUE(decoder.feed(b) == bytesAt(static_cast<std::int64_t>(b.first_tick)))
            << "tick " << b.first_tick;
    }
}

// Per tick, a flood of chat lines and then the tick's one-shots.
std::vector<DelayMessage> floodedTicks(std::size_t lines_per_tick, std::size_t line_bytes) {
    std::vector<DelayMessage> out;
    std::size_t tag = 0;
    for (std::uint8_t offset = 0; offset < k_batch; ++offset) {
        for (std::size_t i = 0; i < lines_per_tick; ++i) {
            out.push_back({offset, sized(MessageType::k_chat_line, line_bytes, tag++)});
        }
        for (MessageType const type : {MessageType::k_agent_loadouts, MessageType::k_match_event,
                                       MessageType::k_game_events, MessageType::k_match_summary}) {
            out.push_back({offset, sized(type, 40, offset)});
        }
    }
    return out;
}

// What stays of `observed` when only its first `chats` chat lines do.
std::vector<DelayMessage> withFirstChats(std::vector<DelayMessage> const& observed,
                                         std::size_t chats) {
    std::vector<DelayMessage> out;
    for (DelayMessage const& m : observed) {
        if (isChatOrVoice(m.datagram)) {
            if (chats == 0) continue;
            --chats;
        }
        out.push_back(m);
    }
    return out;
}

std::size_t chatsIn(std::vector<DelayMessage> const& messages) {
    return static_cast<std::size_t>(
        std::count_if(messages.begin(), messages.end(),
                      [](DelayMessage const& m) { return isChatOrVoice(m.datagram); }));
}

TEST(DelayRingLimitsTest, AChatFloodOverTheByteLimitLeavesOutOnlyTheNewestChats) {
    constexpr std::size_t k_line_bytes = 140;
    std::vector<DelayMessage> const observed = floodedTicks(300, k_line_bytes);
    ASSERT_LT(observed.size(), k_count_limit);
    std::size_t size = 0;
    DelayBatch const batch = deltaBatchWith(observed, &size);
    EXPECT_LE(size, k_byte_limit);
    EXPECT_GT(size + k_line_bytes + 4, k_byte_limit) << "room for one more line was left";
    std::size_t const chats = chatsIn(batch.messages);
    EXPECT_GT(chats, 0u);
    EXPECT_LT(chats, chatsIn(observed));
    EXPECT_TRUE(batch.messages == withFirstChats(observed, chats));
}

TEST(DelayRingLimitsTest, AChatFloodOverTheCountLimitLeavesOutOnlyTheNewestChats) {
    std::vector<DelayMessage> const observed = floodedTicks(1000, 3);
    std::size_t size = 0;
    DelayBatch const batch = deltaBatchWith(observed, &size);
    EXPECT_LT(size, k_byte_limit) << "test setup: the count limit alone cuts";
    ASSERT_EQ(batch.messages.size(), k_count_limit);
    std::size_t const one_shots = observed.size() - chatsIn(observed);
    EXPECT_TRUE(batch.messages == withFirstChats(observed, k_count_limit - one_shots));
}

TEST(DelayRingLimitsTest, OneShotsComeBeforeConvergentOnesBeforeChatAndVoice) {
    std::size_t const third = k_byte_limit * 2 / 5;  // two fit, three do not
    DelayMessage const chat{0, sized(MessageType::k_chat_line, third)};
    DelayMessage const voice{0, sized(MessageType::k_voice_line, third)};
    DelayMessage const stats{1, sized(MessageType::k_stats, third)};
    DelayMessage const event{2, sized(MessageType::k_match_event, third)};
    DelayMessage const game{4, sized(MessageType::k_game_events, third)};
    using Messages = std::vector<DelayMessage>;
    EXPECT_TRUE(deltaBatchWith({chat, voice, stats, event}).messages == (Messages{stats, event}));
    EXPECT_TRUE(deltaBatchWith({chat, stats, event, game}).messages == (Messages{event, game}));
    EXPECT_TRUE(deltaBatchWith({chat, voice, stats}).messages == (Messages{chat, stats}));
    EXPECT_TRUE(deltaBatchWith({voice, chat, stats}).messages == (Messages{voice, stats}))
        << "chat and voice are one class";
}

TEST(DelayRingLimitsTest, AShortMessageIsKeptAfterALongerOneThatDidNotFit) {
    std::size_t const half = k_byte_limit * 3 / 5;  // one fits, two do not
    for (MessageType const type :
         {MessageType::k_match_event, MessageType::k_stats, MessageType::k_chat_line}) {
        DelayMessage const first{0, sized(type, half, 1)};
        DelayMessage const too_long{1, sized(type, half, 2)};
        DelayMessage const short_one{3, sized(type, 30, 3)};
        EXPECT_TRUE(deltaBatchWith({first, too_long, short_one}).messages ==
                    (std::vector<DelayMessage>{first, short_one}))
            << static_cast<int>(type);
    }
}

TEST(DelayRingLimitsTest, OneShotsAloneOverALimitKeepTheOldest) {
    std::vector<DelayMessage> many;
    for (std::size_t i = 0; i < k_count_limit + 500; ++i) {
        many.push_back(
            {static_cast<std::uint8_t>(i / 1000), sized(MessageType::k_match_event, 3, i)});
    }
    std::vector<DelayMessage> observed = many;
    observed.insert(observed.begin(),
                    {{0, sized(MessageType::k_stats, 3)}, {0, sized(MessageType::k_chat_line, 3)}});
    many.resize(k_count_limit);
    EXPECT_TRUE(deltaBatchWith(observed).messages == many);

    std::vector<DelayMessage> big;
    for (std::uint8_t offset = 0; offset < k_batch; ++offset) {
        big.push_back({offset, sized(MessageType::k_game_events, k_byte_limit * 3 / 10, offset)});
    }
    std::size_t size = 0;
    DelayBatch const batch = deltaBatchWith(big, &size);
    big.resize(3);
    EXPECT_TRUE(batch.messages == big);
    EXPECT_LE(size, k_byte_limit);
}

TEST(DelayRingLimitsTest, ABatchExactlyAtTheByteLimitKeepsEverything) {
    DelayMessage const event{1, sized(MessageType::k_match_event, 40)};
    std::size_t with_event = 0;
    (void)deltaBatchWith({event}, &with_event);
    // A message adds its offset byte, a three-byte length (from 16384 up) and its bytes.
    std::size_t const fill = k_byte_limit - with_event - 4;
    ASSERT_GE(fill, 16384u);
    std::vector<DelayMessage> const exact = {{0, sized(MessageType::k_chat_line, fill)}, event};
    std::size_t size = 0;
    EXPECT_TRUE(deltaBatchWith(exact, &size).messages == exact);
    EXPECT_EQ(size, k_byte_limit);
    EXPECT_TRUE(deltaBatchWith({{0, sized(MessageType::k_chat_line, fill + 1)}, event}).messages ==
                std::vector<DelayMessage>{event})
        << "one byte over";
}

TEST(DelayRingLimitsTest, ABatchExactlyAtTheCountLimitKeepsEverything) {
    std::vector<DelayMessage> observed;
    for (std::size_t i = 0; i < k_count_limit; ++i) {
        observed.push_back(
            {static_cast<std::uint8_t>(i / 1000), sized(MessageType::k_chat_line, 3, i)});
    }
    EXPECT_TRUE(deltaBatchWith(observed).messages == observed);
    std::vector<DelayMessage> one_more = observed;
    one_more.push_back({4, sized(MessageType::k_voice_line, 3)});
    EXPECT_TRUE(deltaBatchWith(one_more).messages == observed);
}

TEST(DelayRingLimitsTest, AFloodOnAKeyLeavesItsWorldAndConvergentGroupAlone) {
    Bytes const roster = sized(MessageType::k_roster, 500);
    Bytes const stats = sized(MessageType::k_stats, 500);
    std::vector<DelayMessage> const flood = floodedTicks(300, 140);
    std::vector<DelayMessage> const group = {{0, roster}, {0, stats}};
    Feed feed(1000);
    feed.ring.observe(stats);
    feed.ring.observe(roster);
    runBatch(feed, flood);  // the first key
    feed.run(2 * k_batch + 2);
    feed.changeMap();  // a key that follows a batch cut short
    runBatch(feed, flood);
    feed.run(2 * k_batch);

    std::size_t keys = 0;
    for (std::uint64_t n = 0; n < feed.held().size(); ++n) {
        EXPECT_LE(feed.ring.dueBatch(n, 0)->size(), k_byte_limit) << "batch " << n;
        DelayBatch const b = feed.batch(n);
        if (!b.key) continue;
        ++keys;
        ASSERT_GT(b.messages.size(), group.size());
        EXPECT_TRUE(std::equal(group.begin(), group.end(), b.messages.begin())) << "batch " << n;
        EXPECT_LT(chatsIn(b.messages), chatsIn(flood)) << "test setup: the flood was cut";
        EXPECT_EQ(b.messages.back(), flood.back()) << "the last tick's one-shot";
    }
    EXPECT_EQ(keys, 2u);
    expectWorldsIntact(feed);
}

TEST(DelayRingLimitsTest, AGroupAloneOverTheLimitLeavesExactlyWorldAndGroup) {
    Bytes const roster = sized(MessageType::k_roster, k_byte_limit);
    Bytes const rules = sized(MessageType::k_sim_rules, 3);
    Feed feed(1000);
    runBatch(feed, {{0, roster},
                    {0, rules},
                    {0, sized(MessageType::k_match_event, 3)},
                    {2, sized(MessageType::k_chat_line, 3)}});
    feed.run(3 * k_batch);
    EXPECT_GT(feed.ring.dueBatch(0, 0)->size(), k_byte_limit);
    EXPECT_TRUE(feed.batch(0).messages == (std::vector<DelayMessage>{{0, roster}, {0, rules}}));
    expectWorldsIntact(feed);
}

TEST(DelayRingLimitsTest, AWorldAloneOverTheLimitIsSentWithoutMessages) {
    WorldState crowded = worldAt(k_batch);
    for (std::uint64_t i = 0; i < 3000; ++i) {
        ProjectileState round;
        round.spawn.id = i + 1;
        round.live.position = Vec3Point<ExactLength>{exactLengthFromMm(i * 7919 % 1'000'003),
                                                     exactLengthFromMm(i * 104'729 % 999'983),
                                                     exactLengthFromMm(i * 1'299'709 % 999'979)};
        round.live.prev_position = round.live.position;
        crowded.projectiles.push_back(round);
    }
    WorldPresentation const shown = presentationAt(k_batch);
    Feed feed(1000);
    feed.run(k_batch);
    for (int i = 0; i < k_batch; ++i) {
        feed.ring.observe(sized(MessageType::k_match_event, 3));
        feed.ring.tick(crowded, shown, 0);
    }
    feed.ticks += k_batch;
    feed.run(k_batch);

    ASSERT_GT(feed.ring.dueBatch(1, 0)->size(), k_byte_limit) << "test setup";
    EXPECT_TRUE(feed.batch(1).messages.empty());
    DelayWorldDecoder decoder;
    EXPECT_TRUE(decoder.feed(feed.batch(0)) == bytesAt(0));
    EXPECT_TRUE(decoder.feed(feed.batch(1)) ==
                serializeWorldState(crowded, k_delay_world_sections, &shown));
    EXPECT_TRUE(decoder.feed(feed.batch(2)) == bytesAt(2 * k_batch));
}

}  // namespace
}  // namespace unbound
