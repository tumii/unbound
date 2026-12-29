/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/delay_stream.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/sync/varint.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/world.hpp"

// The k_delay_batch and k_delay_state codecs and DelayWorldDecoder.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr std::uint64_t k_u64_max = std::numeric_limits<std::uint64_t>::max();
constexpr std::uint32_t k_u32_max = std::numeric_limits<std::uint32_t>::max();
constexpr std::uint16_t k_u16_max = std::numeric_limits<std::uint16_t>::max();

Bytes bytesOf(std::initializer_list<int> values) {
    Bytes out;
    for (int v : values) out.push_back(static_cast<std::byte>(v));
    return out;
}

/// \brief The message of the std::runtime_error `decode` throws; fails the test when it throws
///   nothing or something else.
template <typename Decode>
std::string errorOf(Decode&& decode) {
    try {
        decode();
    } catch (std::runtime_error const& error) {
        return error.what();
    } catch (...) {
        ADD_FAILURE() << "threw something other than std::runtime_error";
        return "";
    }
    ADD_FAILURE() << "threw nothing";
    return "";
}

void expectBatchRejected(Bytes const& datagram, std::string const& what) {
    std::string const error = errorOf([&] { (void)decodeDelayBatch(datagram); });
    EXPECT_TRUE(error.starts_with("net message: ")) << what << ": \"" << error << '"';
}

// ---- k_delay_batch ----

DelayBatch keyBatch() {
    DelayBatch b;
    b.first_tick = 0;
    b.tick_count = k_delay_batch_max_ticks;
    b.map_generation = 3;
    b.key = true;
    b.world_delta = bytesOf({1, 2, 3, 4});
    b.messages = {{0, bytesOf({9, 8, 7})},
                  {0, bytesOf({6})},
                  {2, {}},
                  {static_cast<std::uint8_t>(k_delay_batch_max_ticks - 1), Bytes(200)}};
    return b;
}

DelayBatch deltaBatch() {
    DelayBatch b = keyBatch();
    b.first_tick = (std::uint64_t{1} << 40) + 5;
    b.key = false;
    return b;
}

TEST(DelayBatchCodecTest, RoundTripsEveryClassOfBatch) {
    DelayBatch one_tick = deltaBatch();
    one_tick.tick_count = 1;
    one_tick.messages = {{0, bytesOf({1})}, {0, bytesOf({2})}};
    DelayBatch no_messages = deltaBatch();
    no_messages.messages.clear();
    DelayBatch empty_delta = deltaBatch();
    empty_delta.world_delta.clear();
    DelayBatch extremes = deltaBatch();
    extremes.first_tick = k_u64_max;
    extremes.map_generation = k_u32_max;
    DelayBatch large = keyBatch();
    large.world_delta.assign(100'000, std::byte{0xA5});
    DelayBatch full = keyBatch();
    full.messages.assign(k_max_delay_batch_messages, DelayMessage{1, bytesOf({5})});

    std::vector<std::pair<std::string, DelayBatch>> const classes = {{"key", keyBatch()},
                                                                     {"delta", deltaBatch()},
                                                                     {"one tick", one_tick},
                                                                     {"no messages", no_messages},
                                                                     {"empty delta", empty_delta},
                                                                     {"extremes", extremes},
                                                                     {"large", large},
                                                                     {"message cap", full},
                                                                     {"default", DelayBatch{}}};
    for (auto const& [name, batch] : classes) {
        Bytes const datagram = encodeDelayBatch(batch);
        EXPECT_EQ(messageType(datagram), MessageType::k_delay_batch) << name;
        EXPECT_TRUE(decodeDelayBatch(datagram) == batch) << name;
    }
}

/// \brief The documented k_delay_batch layout with every field free to be out of range.
struct RawBatch {
    struct Message {
        std::uint8_t tick_offset = 0;
        std::uint64_t length = 1;
        Bytes datagram = bytesOf({0x42});
    };
    std::uint8_t type = toUnderlying(MessageType::k_delay_batch);
    std::uint64_t first_tick = 1000;
    std::uint8_t tick_count = 3;
    std::uint64_t map_generation = 300;
    std::uint8_t key = 1;
    std::uint64_t delta_length = 2;
    Bytes world_delta = bytesOf({0x10, 0x20});
    std::uint64_t message_count = 2;
    std::vector<Message> messages = {{0}, {2}};

    /// \brief Every field before the world delta's length.
    Bytes prefix() const {
        Bytes out{std::byte{type}};
        appendVarint(out, first_tick);
        out.push_back(std::byte{tick_count});
        appendVarint(out, map_generation);
        out.push_back(std::byte{key});
        return out;
    }

    Bytes encode() const {
        Bytes out = prefix();
        appendVarint(out, delta_length);
        out.insert(out.end(), world_delta.begin(), world_delta.end());
        appendVarint(out, message_count);
        for (Message const& m : messages) {
            out.push_back(std::byte{m.tick_offset});
            appendVarint(out, m.length);
            out.insert(out.end(), m.datagram.begin(), m.datagram.end());
        }
        return out;
    }
};

TEST(DelayBatchCodecTest, WritesTheDocumentedLayout) {
    DelayBatch batch;
    batch.first_tick = 1000;
    batch.tick_count = 3;
    batch.map_generation = 300;
    batch.key = true;
    batch.world_delta = bytesOf({0x10, 0x20});
    batch.messages = {{0, bytesOf({0x42})}, {2, bytesOf({0x42})}};
    EXPECT_EQ(encodeDelayBatch(batch), RawBatch{}.encode());
    batch.key = false;
    RawBatch raw;
    raw.key = 0;
    EXPECT_EQ(encodeDelayBatch(batch), raw.encode());
}

TEST(DelayBatchCodecTest, EveryTruncationThrows) {
    Bytes const datagram = RawBatch{}.encode();
    ASSERT_NO_THROW((void)decodeDelayBatch(datagram));
    for (std::size_t length = 0; length < datagram.size(); ++length) {
        Bytes const cut(datagram.begin(), datagram.begin() + static_cast<std::ptrdiff_t>(length));
        expectBatchRejected(cut, "cut to " + std::to_string(length));
    }
}

TEST(DelayBatchCodecTest, EveryOutOfRangeFieldThrows) {
    auto const rejected = [](std::string const& what, auto&& spoil) {
        RawBatch raw;
        spoil(raw);
        expectBatchRejected(raw.encode(), what);
    };
    rejected("another type",
             [](RawBatch& r) { r.type = toUnderlying(MessageType::k_delay_state); });
    rejected("tick_count 0", [](RawBatch& r) {
        r.tick_count = 0;
        r.message_count = 0;
        r.messages.clear();
    });
    rejected("tick_count above the most",
             [](RawBatch& r) { r.tick_count = k_delay_batch_max_ticks + 1; });
    rejected("key byte 2", [](RawBatch& r) { r.key = 2; });
    rejected("map_generation above 32 bits",
             [](RawBatch& r) { r.map_generation = std::uint64_t{k_u32_max} + 1; });
    rejected("tick_offset at tick_count",
             [](RawBatch& r) { r.messages[1].tick_offset = r.tick_count; });
    rejected("decreasing tick_offset", [](RawBatch& r) {
        r.messages[0].tick_offset = 2;
        r.messages[1].tick_offset = 1;
    });
    rejected("one message too many", [](RawBatch& r) {
        r.message_count = k_max_delay_batch_messages + 1;
        r.messages.assign(k_max_delay_batch_messages + 1, RawBatch::Message{0});
    });
    rejected("a huge message count", [](RawBatch& r) { r.message_count = k_u64_max; });
    for (std::uint64_t const length : {std::uint64_t{1000}, k_u64_max}) {
        rejected("world delta past the end", [&](RawBatch& r) { r.delta_length = length; });
        rejected("message past the end", [&](RawBatch& r) { r.messages[1].length = length; });
    }
}

TEST(DelayBatchCodecTest, BytesAfterTheLastMessageThrow) {
    Bytes datagram = RawBatch{}.encode();
    datagram.push_back(std::byte{0});
    expectBatchRejected(datagram, "a trailing byte");
}

TEST(DelayBatchCodecTest, ACompleteButMalformedVarintThrows) {
    Bytes datagram{std::byte{toUnderlying(MessageType::k_delay_batch)}};
    datagram.insert(datagram.end(), k_max_varint_bytes + 1, std::byte{0x80});
    datagram.insert(datagram.end(), 20, std::byte{1});
    EXPECT_THROW((void)decodeDelayBatch(datagram), std::runtime_error);
}

// ---- k_delay_state ----

TEST(DelayStateCodecTest, RoundTripsAtTheBoundsOfEveryField) {
    for (bool const delayed : {false, true}) {
        for (std::uint16_t const delay_s : {std::uint16_t{0}, std::uint16_t{60}, k_u16_max}) {
            for (std::uint16_t const starts_in_s :
                 {std::uint16_t{0}, std::uint16_t{300}, k_u16_max}) {
                DelayStateData const state{delayed, delay_s, starts_in_s};
                Bytes const datagram = encodeDelayState(state);
                EXPECT_EQ(messageType(datagram), MessageType::k_delay_state);
                EXPECT_TRUE(decodeDelayState(datagram) == state)
                    << delayed << ' ' << delay_s << ' ' << starts_in_s;
            }
        }
    }
}

TEST(DelayStateCodecTest, WritesTheDocumentedLayoutLittleEndian) {
    EXPECT_EQ(encodeDelayState(DelayStateData{true, 0x0102, 0x0304}),
              bytesOf({toUnderlying(MessageType::k_delay_state), 1, 0x02, 0x01, 0x04, 0x03}));
}

TEST(DelayStateCodecTest, AnotherSizeTypeOrDelayedByteThrows) {
    Bytes const good = encodeDelayState(DelayStateData{true, 60, 12});
    auto const rejected = [](Bytes const& datagram, std::string const& what) {
        std::string const error = errorOf([&] { (void)decodeDelayState(datagram); });
        EXPECT_TRUE(error.starts_with("net message: ")) << what << ": \"" << error << '"';
    };
    for (std::size_t size = 0; size <= good.size() + 2; ++size) {
        if (size == good.size()) continue;
        Bytes resized = good;
        resized.resize(size);
        rejected(resized, "size " + std::to_string(size));
    }
    Bytes other_type = good;
    other_type[0] = std::byte{toUnderlying(MessageType::k_delay_batch)};
    rejected(other_type, "another type");
    Bytes bad_flag = good;
    bad_flag[1] = std::byte{2};
    rejected(bad_flag, "delayed byte 2");
}

// ---- DelayWorldDecoder ----

struct Recorded {
    WorldState world;
    WorldPresentation presentation;

    SnapshotRecords records() const {
        return snapshotRecords(world, k_delay_world_sections, &presentation);
    }
    Bytes bytes() const {
        return serializeWorldState(world, k_delay_world_sections, &presentation);
    }
};

Vec3Point<ExactLength> at(std::int64_t x, std::int64_t z) { return {x * mm, 0 * mm, z * mm}; }

/// \brief A world `step` ticks in: two agents that move, and records in every section, some of
///   which come and go with `step`.
Recorded worldAt(int step) {
    Recorded r;
    WorldState& w = r.world;
    w.tick = tickFromNanos((step + 1) * std::int64_t{50'000'000});
    for (std::uint64_t const id : {7U, 3U}) {
        PlayerState p;
        p.spawn.agent_id = id;
        p.spawn.loadout.weapons[1] =
            step % 3 == 0 ? weapon::WeaponType::k_pistol : weapon::WeaponType::k_shotgun;
        p.live.body.position = at(step * 137 + static_cast<std::int64_t>(id), 1000);
        p.live.body.prev_position = p.live.body.position;
        p.live.grapple.pivot_count = step % 2 == 0 ? 0 : 2;
        w.agents.push_back(p);
        AgentPresentation shown;
        shown.ski_preparing = step % 2 == 0;
        shown.last_dash_at = w.tick;
        shown.hand_slot = static_cast<std::uint8_t>(step % 4);
        r.presentation.agents[id] = shown;
    }
    for (int i = step; i < step + 3; ++i) {
        ProjectileState round;
        round.spawn.id = (std::uint64_t{7} << 32) | static_cast<std::uint64_t>(i);
        round.spawn.owner = 7;
        round.spawn.weapon = weapon::WeaponType::k_chaingun_s;
        round.live.position = at(i * 10, step * 20);
        round.live.prev_position = round.live.position;
        w.projectiles.push_back(round);
    }
    if (step % 2 == 1) {
        Explosion blast;
        blast.position = at(step, 30);
        blast.source_weapon = weapon::WeaponType::k_boom_blaster;
        w.explosions = {blast, blast};
    }
    DeployableState built;
    built.spawn.id = 1001;
    built.live.center = at(1234, 8901);
    built.spawn.half_extents = Vec3<ExactLength>{500 * mm, 600 * mm, 700 * mm};
    built.live.hitpoints = 80 - step;
    w.deployables = {built};
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand = at(-5000, 100);
    flag.live.position = at(-5000 + step, 100);
    w.flags = {flag, flag};
    r.presentation.flags.resize(2);
    if (step % 2 == 0) {
        RubberPatch patch;
        patch.center = at(1, step);
        w.rubber_patches = {patch};
    }
    return r;
}

/// \brief The batch whose world is `target`: a key when `base` is null, else a delta on it.
DelayBatch batchOf(std::uint64_t first_tick, std::uint8_t tick_count, Recorded const& target,
                   Recorded const* base) {
    DelayBatch b;
    b.first_tick = first_tick;
    b.tick_count = tick_count;
    b.key = base == nullptr;
    b.world_delta = encodeRecordDelta(base == nullptr ? SnapshotRecords{} : base->records(),
                                      target.records(), AgentEntryCoding::k_fields);
    return b;
}

TEST(DelayWorldDecoderTest, AKeyThenDeltasGiveTheSerializedWorlds) {
    DelayWorldDecoder decoder;
    std::uint64_t tick = 40;
    std::optional<Recorded> previous;
    for (int step = 0; step < 12; ++step) {
        // Batches of every length, an empty world among them.
        auto const count = static_cast<std::uint8_t>(1 + step % k_delay_batch_max_ticks);
        Recorded const target = step == 6 ? Recorded{} : worldAt(step);
        DelayBatch const batch = batchOf(tick, count, target, previous ? &*previous : nullptr);
        std::optional<Bytes> const world = decoder.feed(batch);
        ASSERT_TRUE(world.has_value()) << "step " << step;
        EXPECT_EQ(*world, target.bytes()) << "step " << step;
        tick += count;
        previous = target;
    }
}

/// \brief Whether an agent's current slot still cools down.
bool coolsDown(WorldState const& w) {
    return std::ranges::any_of(w.agents, [](PlayerState const& a) {
        return a.live.slots.cooldown_remaining[a.live.slots.current] > 0 * ns;
    });
}

TEST(DelayWorldDecoderTest, ASteppedFightWithRunningCooldownsArrivesByteForByte) {
    GameMap const map = makeFlatMap();
    Recorded now;
    for (std::uint64_t id = 1; id <= 4; ++id)
        now.world.agents.push_back(makeAgent(4000.0 * static_cast<double>(id), 3000.0, id));
    DelayWorldDecoder decoder;
    std::optional<Recorded> previous;
    int deltas_cooling = 0;
    for (int tick = 0; tick < 40 * k_delay_batch_max_ticks; ++tick) {
        WorldInput in;
        for (int i = 0; i < 4; ++i)
            in.agent_inputs.push_back(i % 2 == 0 ? egoInput(tick) : botInput(tick));
        now.world = stepWorld(now.world, in, map);
        now.presentation.agents[1].ski_preparing = tick % 7 < 3;
        if (tick % k_delay_batch_max_ticks != 0) continue;
        std::optional<Bytes> const world =
            decoder.feed(batchOf(static_cast<std::uint64_t>(tick), k_delay_batch_max_ticks, now,
                                 previous ? &*previous : nullptr));
        ASSERT_TRUE(world.has_value()) << "tick " << tick;
        EXPECT_TRUE(*world == now.bytes()) << "tick " << tick;
        if (previous && coolsDown(previous->world) && coolsDown(now.world)) ++deltas_cooling;
        previous = now;
    }
    EXPECT_GT(deltas_cooling, 0) << "test setup: no cooldown ran from one batch into the next";
}

TEST(DelayWorldDecoderTest, ADeltaBeforeAnyKeyGivesNothingAndTheNextKeyDecodes) {
    DelayWorldDecoder decoder;
    Recorded const a = worldAt(0);
    Recorded const b = worldAt(1);
    EXPECT_FALSE(decoder.feed(batchOf(0, 5, b, &a)).has_value());
    EXPECT_FALSE(decoder.feed(batchOf(5, 5, b, &a)).has_value());
    EXPECT_EQ(decoder.feed(batchOf(10, 5, a, nullptr)), a.bytes());
}

TEST(DelayWorldDecoderTest, ADeltaThatDoesNotContinueTheChainLeavesTheStateUnchanged) {
    DelayWorldDecoder decoder;
    Recorded const a = worldAt(0);
    Recorded const b = worldAt(1);
    ASSERT_TRUE(decoder.feed(batchOf(100, 3, a, nullptr)).has_value());
    // The successor starts at 103: a gap, an overlap, a repeat and an earlier batch are refused.
    for (std::uint64_t const first_tick : {104U, 102U, 100U, 0U}) {
        EXPECT_FALSE(decoder.feed(batchOf(first_tick, 3, b, &a)).has_value()) << first_tick;
    }
    EXPECT_EQ(decoder.feed(batchOf(103, 3, b, &a)), b.bytes());
}

TEST(DelayWorldDecoderTest, AKeyAfterAGapStartsTheChainAnew) {
    DelayWorldDecoder decoder;
    Recorded const a = worldAt(0);
    Recorded const b = worldAt(1);
    Recorded const c = worldAt(2);
    ASSERT_TRUE(decoder.feed(batchOf(100, 5, a, nullptr)).has_value());
    for (std::uint64_t const first_tick : {1000U, 10U}) {  // ahead and behind
        EXPECT_EQ(decoder.feed(batchOf(first_tick, 5, b, nullptr)), b.bytes());
        EXPECT_EQ(decoder.feed(batchOf(first_tick + 5, 5, c, &b)), c.bytes());
    }
}

TEST(DelayWorldDecoderTest, ACorruptDeltaThrowsAndTheNextGoodBatchStillDecodes) {
    DelayWorldDecoder decoder;
    Recorded const a = worldAt(0);
    Recorded const b = worldAt(1);
    ASSERT_TRUE(decoder.feed(batchOf(0, 5, a, nullptr)).has_value());

    DelayBatch const good = batchOf(5, 5, b, &a);
    DelayBatch longer = good;
    longer.world_delta.push_back(std::byte{0});
    DelayBatch shorter = good;
    shorter.world_delta.pop_back();
    DelayBatch corrupt_key = batchOf(500, 5, b, nullptr);
    corrupt_key.world_delta.clear();
    for (DelayBatch const& bad : {longer, shorter, corrupt_key}) {
        EXPECT_THROW((void)decoder.feed(bad), std::runtime_error);
    }
    EXPECT_EQ(decoder.feed(good), b.bytes()) << "the chain moved on a batch that threw";
}

TEST(DelayWorldDecoderTest, MessagesAndMapGenerationDoNotMatter) {
    DelayWorldDecoder decoder;
    Recorded const a = worldAt(0);
    Recorded const b = worldAt(1);
    ASSERT_TRUE(decoder.feed(batchOf(0, 5, a, nullptr)).has_value());
    DelayBatch batch = batchOf(5, 5, b, &a);
    batch.map_generation = 9;
    batch.messages = {{4, bytesOf({1, 2, 3})}};
    EXPECT_EQ(decoder.feed(batch), b.bytes());
}

}  // namespace
}  // namespace unbound
