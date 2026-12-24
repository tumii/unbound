/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/game_events.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"

// The k_game_events codec -- round trips of every kind with every
// payload a kind carries, and each rejection decodeGameEvents documents.
namespace unbound {
namespace {

using weapon::WeaponType;

// The documented header of a k_game_events datagram, read with the shared varint reader.
struct WireHeader {
    std::uint64_t map_generation = 0;
    std::int64_t header_tick = 0;
    std::size_t entries = 0;
    std::size_t bytes = 0;  // where the first entry starts
};

WireHeader headerOf(std::vector<std::byte> const& dg) {
    WireHeader h;
    std::size_t pos = 1;
    h.map_generation = readVarint(dg, pos);
    h.header_tick = readZigzagVarint(dg, pos);
    h.entries = std::to_integer<std::size_t>(dg.at(pos));
    h.bytes = pos + 1;
    return h;
}

// The bytes the entries of `events` take together.
std::size_t entryBytes(std::vector<NetGameEvent> const& events) {
    std::vector<std::byte> const dg = encodeGameEvents(events);
    return dg.size() - headerOf(dg).bytes;
}

// The documented bits of an entry's head byte.
constexpr std::byte k_form_mask{0x07};
constexpr std::byte k_tick_mask{0x18};
constexpr std::byte k_same_shot{0x20};
constexpr std::byte k_joined_form{6};
constexpr std::byte k_launch_form{7};

// The latest time decodeGameEvents takes, in ns.
constexpr std::int64_t k_max_time = std::int64_t{1} << 62;

TickPoint wholeTick(std::int64_t n) { return tickFromNanos(n * k_physics_tick_ns); }

NetGameEvent eventOf(NetEventKind kind, std::size_t i) {
    auto const n = static_cast<std::int64_t>(i);
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickFromNanos(n * 10'000'000 + 7);
    e.owner = (std::uint64_t{1} << 40) + i;
    e.projectile_id = (e.owner << 20) | i;
    e.weapon = static_cast<WeaponType>(i % toUnderlying(WeaponType::k_count));
    e.position = Vec3Point<ExactLength>{(1000 + n) * mm, -(2000 + n) * mm, 3 * mm};
    e.velocity = Vec3<ExactSpeed>{-(5 + n) * (mm / s), 0 * (mm / s), 90'000 * (mm / s)};
    e.attached_agent = 77 + i;
    e.attach_offset =
        Vec3<ExactLength>{-k_max_wire_coordinate_mm * mm, 12 * mm, k_max_wire_coordinate_mm * mm};
    bool const has_weapon = kind != NetEventKind::k_attach && kind != NetEventKind::k_melee_swing;
    if (!has_weapon) e.weapon = WeaponType::k_none;
    if (kind == NetEventKind::k_melee_swing) e.projectile_id = 0;
    if (kind == NetEventKind::k_attach) e.position = Vec3Point<ExactLength>{};
    if (kind != NetEventKind::k_fire && kind != NetEventKind::k_bounce) e.velocity = {};
    if (kind != NetEventKind::k_attach) {
        e.attached_agent = 0;
        e.attach_offset = {};
    }
    return e;
}

// A fire event whose every varint takes 10 bytes, its time (no whole tick) included; the encoder
// writes values verbatim, so it is not decodable: k_max_game_event_wire_bytes.
NetGameEvent worstCaseFire() {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tickFromNanos(INT64_MIN);
    e.owner = UINT64_MAX;
    e.projectile_id = ~(e.owner << 32);
    e.weapon = WeaponType::k_pistol;
    e.position = Vec3Point<ExactLength>{INT64_MIN * mm, INT64_MIN * mm, INT64_MIN * mm};
    e.velocity = Vec3<ExactSpeed>{INT64_MIN * (mm / s), INT64_MIN * (mm / s), INT64_MIN * (mm / s)};
    return e;
}

void expectSameEvent(NetGameEvent const& a, NetGameEvent const& b) {
    EXPECT_EQ(a.kind, b.kind);
    EXPECT_EQ(a.tick, b.tick);
    EXPECT_EQ(a.owner, b.owner);
    EXPECT_EQ(a.projectile_id, b.projectile_id);
    EXPECT_EQ(a.weapon, b.weapon);
    EXPECT_EQ(a.position.x, b.position.x);
    EXPECT_EQ(a.position.y, b.position.y);
    EXPECT_EQ(a.position.z, b.position.z);
    EXPECT_EQ(a.velocity.x, b.velocity.x);
    EXPECT_EQ(a.velocity.y, b.velocity.y);
    EXPECT_EQ(a.velocity.z, b.velocity.z);
    EXPECT_EQ(a.attached_agent, b.attached_agent);
    EXPECT_EQ(a.attach_offset.x, b.attach_offset.x);
    EXPECT_EQ(a.attach_offset.y, b.attach_offset.y);
    EXPECT_EQ(a.attach_offset.z, b.attach_offset.z);
    ASSERT_EQ(a.from_launch.has_value(), b.from_launch.has_value());
    if (!a.from_launch) return;
    EXPECT_EQ(a.from_launch->back_off, b.from_launch->back_off);
    EXPECT_EQ(a.from_launch->residual.x, b.from_launch->residual.x);
    EXPECT_EQ(a.from_launch->residual.y, b.from_launch->residual.y);
    EXPECT_EQ(a.from_launch->residual.z, b.from_launch->residual.z);
}

void expectSameEvents(std::vector<NetGameEvent> const& got, std::vector<NetGameEvent> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        SCOPED_TRACE(testing::Message() << "event " << i);
        expectSameEvent(got[i], want[i]);
    }
}

void expectRoundTrip(std::vector<NetGameEvent> const& events) {
    expectSameEvents(decodeGameEvents(encodeGameEvents(events)), events);
}

constexpr NetEventKind k_kinds[] = {NetEventKind::k_fire,    NetEventKind::k_explosion,
                                    NetEventKind::k_despawn, NetEventKind::k_attach,
                                    NetEventKind::k_bounce,  NetEventKind::k_melee_swing};

TEST(GameEventsCodecTest, TheMapGenerationRoundTripsAndNeedsOnlyItsOwnBytes) {
    for (std::uint32_t const generation : {0U, 1U, 127U, 128U, 0xFFFF'FFFFU}) {
        std::vector<std::byte> const dg =
            encodeGameEvents({eventOf(NetEventKind::k_fire, 1)}, generation);
        EXPECT_EQ(decodeGameEventsMapGeneration(dg), generation);
        EXPECT_EQ(decodeGameEvents(dg).size(), 1U);

        std::vector<std::byte> bytes{dg[0]};
        appendVarint(bytes, generation);
        EXPECT_EQ(decodeGameEventsMapGeneration(bytes), generation);
        while (!bytes.empty()) {
            bytes.pop_back();
            EXPECT_THROW((void)decodeGameEventsMapGeneration(bytes), std::runtime_error)
                << generation << " cut to " << bytes.size() << " bytes";
        }
    }
}

TEST(GameEventsCodecTest, AWrongTagOrAMalformedGenerationIsRejected) {
    std::vector<std::byte> const good = encodeGameEvents({}, 7);
    std::vector<std::byte> wrong_tag = good;
    wrong_tag[0] = static_cast<std::byte>(MessageType::k_agent_loadouts);
    EXPECT_THROW((void)decodeGameEventsMapGeneration(wrong_tag), std::runtime_error);

    std::vector<std::byte> too_large{good[0]};
    appendVarint(too_large, std::uint64_t{0xFFFF'FFFF} + 1);
    std::vector<std::byte> too_long{good[0]};
    too_long.insert(too_long.end(), k_max_varint_bytes, std::byte{0x80});
    too_long.push_back(std::byte{0});
    for (std::vector<std::byte>* bytes : {&too_large, &too_long}) {
        bytes->push_back(std::byte{0});  // header tick
        bytes->push_back(std::byte{0});  // no entries
        EXPECT_THROW((void)decodeGameEventsMapGeneration(*bytes), std::runtime_error);
        EXPECT_THROW((void)decodeGameEvents(*bytes), std::runtime_error);
    }
}

TEST(GameEventsCodecTest, EmptyBatchRoundTrips) {
    std::vector<std::byte> const dg = encodeGameEvents({});
    EXPECT_EQ(messageType(dg), MessageType::k_game_events);
    EXPECT_TRUE(decodeGameEvents(dg).empty());
}

TEST(GameEventsCodecTest, OneAndAFullBatchOfEachKindRoundTripEveryField) {
    for (NetEventKind const kind : k_kinds) {
        for (std::size_t const n : {std::size_t{1}, k_max_game_events_per_message}) {
            std::vector<NetGameEvent> in;
            for (std::size_t i = 0; i < n; ++i) in.push_back(eventOf(kind, i));
            std::vector<std::byte> const dg = encodeGameEvents(in);
            EXPECT_LE(dg.size(), k_game_events_max_header_bytes + n * k_max_game_event_wire_bytes);
            std::vector<NetGameEvent> const out = decodeGameEvents(dg);
            ASSERT_EQ(out.size(), n);
            for (std::size_t i = 0; i < n; ++i) expectSameEvent(out[i], in[i]);
        }
    }
}

TEST(GameEventsCodecTest, AMixedBatchKeepsItsOrderAndTrailingBytesAreIgnored) {
    std::vector<NetGameEvent> in;
    for (std::size_t i = 0; i < 8; ++i) in.push_back(eventOf(k_kinds[i % std::size(k_kinds)], i));
    std::vector<std::byte> dg = encodeGameEvents(in);
    dg.push_back(std::byte{0x5A});
    std::vector<NetGameEvent> const out = decodeGameEvents(dg);
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) expectSameEvent(out[i], in[i]);
}

// The weapon byte of a tick-0 event follows the head byte, a one-byte owner and a one-byte id.
TEST(GameEventsCodecTest, DecodeRejectsAWeaponAtOrPastTheWeaponCount) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    std::vector<std::byte> dg = encodeGameEvents({e});
    std::size_t const weapon_at = headerOf(dg).bytes + 3;
    dg[weapon_at] = static_cast<std::byte>(toUnderlying(WeaponType::k_count) - 1);
    EXPECT_EQ(toUnderlying(decodeGameEvents(dg).at(0).weapon),
              toUnderlying(WeaponType::k_count) - 1);
    dg[weapon_at] = static_cast<std::byte>(toUnderlying(WeaponType::k_count));
    EXPECT_THROW((void)decodeGameEvents(dg), std::runtime_error);
}

// position and attach_offset against k_max_wire_coordinate_mm, velocity against
// k_max_wire_speed_mm_s: +-bound decodes, +-(bound + 1) throws. Forged by encoding the value.
TEST(GameEventsCodecTest, DecodeBoundsPositionVelocityAndAttachOffsetComponents) {
    enum class Field { k_position, k_velocity, k_attach_offset };
    for (Field const field : {Field::k_position, Field::k_velocity, Field::k_attach_offset}) {
        std::int64_t const bound =
            field == Field::k_velocity ? k_max_wire_speed_mm_s : k_max_wire_coordinate_mm;
        for (int axis = 0; axis < 3; ++axis) {
            for (std::int64_t const sign : {std::int64_t{1}, std::int64_t{-1}}) {
                auto const encode_with = [&](std::int64_t v) {
                    NetGameEvent e =
                        eventOf(field == Field::k_attach_offset ? NetEventKind::k_attach
                                                                : NetEventKind::k_fire,
                                3);
                    e.attach_offset = Vec3<ExactLength>{0 * mm, 0 * mm, 0 * mm};
                    if (field == Field::k_velocity) {
                        (axis == 0   ? e.velocity.x
                         : axis == 1 ? e.velocity.y
                                     : e.velocity.z) = v * (mm / s);
                    } else if (field == Field::k_position) {
                        (axis == 0   ? e.position.x
                         : axis == 1 ? e.position.y
                                     : e.position.z) = v * mm;
                    } else {
                        (axis == 0   ? e.attach_offset.x
                         : axis == 1 ? e.attach_offset.y
                                     : e.attach_offset.z) = v * mm;
                    }
                    return encodeGameEvents({e});
                };
                EXPECT_NO_THROW((void)decodeGameEvents(encode_with(sign * bound)))
                    << static_cast<int>(field) << " axis " << axis << " sign " << sign;
                EXPECT_THROW((void)decodeGameEvents(encode_with(sign * (bound + 1))),
                             std::runtime_error)
                    << static_cast<int>(field) << " axis " << axis << " sign " << sign;
            }
        }
    }
}

// The bundle carrying `batch` alone, with epoch, ack and seq at their largest.
std::size_t worstBundleBytes(std::vector<std::byte> batch) {
    return encodeReliableBundle(
               ReliableBundle{.epoch = std::numeric_limits<std::uint32_t>::max(),
                              .ack = std::numeric_limits<std::uint64_t>::max(),
                              .entries = {{std::numeric_limits<std::uint64_t>::max(), false,
                                           std::move(batch)}}})
        .size();
}

// A live batch of k_game_events_per_datagram worst-case events, carried alone in a reliable
// bundle, is one unfragmented datagram; one more event is not.
TEST(GameEventsCodecTest, PerDatagramBatchFitsOneWholeDatagramAndOneMoreDoesNot) {
    std::vector<NetGameEvent> events(k_game_events_per_datagram, worstCaseFire());
    EXPECT_EQ(entryBytes(events), k_game_events_per_datagram * k_max_game_event_wire_bytes);
    EXPECT_LE(worstBundleBytes(encodeGameEvents(events, 0xFFFF'FFFFU)), k_max_whole_payload_bytes);
    events.push_back(worstCaseFire());
    EXPECT_GT(worstBundleBytes(encodeGameEvents(events)), k_max_whole_payload_bytes);
}

// ---- size-cut batches --------------------------------------------------------------

// Events of every kind with varied ticks, ids and positions: small and large varints mixed.
std::vector<NetGameEvent> variedEvents(std::size_t count) {
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < count; ++i) {
        NetGameEvent e = eventOf(k_kinds[(i * 7) % std::size(k_kinds)], i);
        e.tick = tickFromNanos(static_cast<std::int64_t>((i / 5) * 10'000'000));
        e.owner = i % 9;
        e.projectile_id = (e.owner << 32) | (i % 13);
        if (e.kind == NetEventKind::k_melee_swing) e.projectile_id = 0;
        events.push_back(e);
    }
    return events;
}

// One tick's events of a fight: bursts of pellets, rounds that end with and without an explosion.
// The pellets' ids rise by one, so a message may be cut inside a shot.
std::vector<NetGameEvent> fightEvents(std::size_t bursts) {
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < bursts; ++i) {
        for (std::size_t pellet = 0; pellet < 8; ++pellet) {
            NetGameEvent e = eventOf(NetEventKind::k_fire, i);
            e.projectile_id += pellet;
            events.push_back(e);
        }
        for (NetEventKind const kind : {NetEventKind::k_explosion, NetEventKind::k_despawn}) {
            events.push_back(eventOf(kind, 2 * i));
        }
        events.push_back(eventOf(NetEventKind::k_despawn, 2 * i + 1));
    }
    for (NetGameEvent& e : events) e.tick = wholeTick(4321);
    return events;
}

// Every message decodes alone to the next run of the input, fits the bound, holds at least one
// event and carries the header tick of the whole input; a run with an event at that tick is
// byte-identical to its own encoding. For several bounds and lengths.
TEST(GameEventBatchesTest, MessagesDecodeAloneToConsecutiveRunsWithinTheBound) {
    std::size_t runs_at_the_header_tick = 0;
    std::size_t runs_without_it = 0;
    for (std::vector<NetGameEvent> const& events :
         {variedEvents(0), variedEvents(1), variedEvents(37), variedEvents(400), variedEvents(1500),
          fightEvents(1), fightEvents(60)}) {
        std::int64_t header_tick = 0;
        for (NetGameEvent const& e : events) {
            header_tick = std::max(header_tick, toNanos(e.tick) / k_physics_tick_ns);
        }
        for (std::size_t const bound :
             {k_game_events_max_header_bytes + k_max_game_event_wire_bytes, std::size_t{300},
              k_live_game_events_max_bytes, std::size_t{100'000}}) {
            SCOPED_TRACE(testing::Message() << events.size() << " events, bound " << bound);
            std::vector<std::vector<std::byte>> const batches =
                encodeGameEventBatches(events, 42, bound);
            std::size_t next = 0;
            for (std::vector<std::byte> const& batch : batches) {
                EXPECT_LE(batch.size(), bound);
                EXPECT_EQ(decodeGameEventsMapGeneration(batch), 42U);
                EXPECT_EQ(headerOf(batch).header_tick, header_tick);
                std::vector<NetGameEvent> const decoded = decodeGameEvents(batch);
                ASSERT_FALSE(decoded.empty());
                ASSERT_LE(next + decoded.size(), events.size());
                std::vector<NetGameEvent> const run(
                    events.begin() + static_cast<std::ptrdiff_t>(next),
                    events.begin() + static_cast<std::ptrdiff_t>(next + decoded.size()));
                expectSameEvents(decoded, run);
                bool const at_header_tick = std::ranges::any_of(
                    run, [&](NetGameEvent const& e) { return e.tick == wholeTick(header_tick); });
                ++(at_header_tick ? runs_at_the_header_tick : runs_without_it);
                if (at_header_tick && run.size() <= k_max_game_events_per_message) {
                    EXPECT_EQ(batch, encodeGameEvents(run, 42));
                }
                next += decoded.size();
            }
            EXPECT_EQ(next, events.size());
        }
    }
    EXPECT_GT(runs_at_the_header_tick, 0U) << "test setup";
    EXPECT_GT(runs_without_it, 0U) << "test setup";
}

// A message closes only when the next entry would not fit: the run of any message but the last,
// with the next event added, breaks the bound (all events share one tick, so the run encodes alone
// as it does in the batch).
TEST(GameEventBatchesTest, EveryMessageButTheLastIsFull) {
    std::vector<NetGameEvent> events = variedEvents(2000);
    std::vector<NetGameEvent> const fight = fightEvents(100);
    events.insert(events.end(), fight.begin(), fight.end());
    for (NetGameEvent& e : events) e.tick = wholeTick(77);
    std::vector<std::vector<std::byte>> const batches =
        encodeGameEventBatches(events, 0, k_live_game_events_max_bytes);
    ASSERT_GE(batches.size(), 2U);
    std::size_t next = 0;
    for (std::size_t b = 0; b + 1 < batches.size(); ++b) {
        std::size_t const n = decodeGameEvents(batches[b]).size();
        ASSERT_LT(n, k_max_game_events_per_message) << "test setup: the byte bound closes first";
        std::vector<NetGameEvent> const grown(
            events.begin() + static_cast<std::ptrdiff_t>(next),
            events.begin() + static_cast<std::ptrdiff_t>(next + n + 1));
        EXPECT_GT(encodeGameEvents(grown).size(), k_live_game_events_max_bytes) << "message " << b;
        EXPECT_GE(n, k_game_events_per_datagram) << "message " << b;
        next += n;
    }
}

TEST(GameEventBatchesTest, WorstCaseEventsStillFillALiveMessageToThePerDatagramCount) {
    std::vector<NetGameEvent> const events(3 * k_game_events_per_datagram + 1, worstCaseFire());
    std::vector<std::vector<std::byte>> const batches =
        encodeGameEventBatches(events, 0xFFFF'FFFFU, k_live_game_events_max_bytes);
    ASSERT_GE(batches.size(), 2U);
    std::size_t entries = 0;
    for (std::size_t b = 0; b < batches.size(); ++b) {
        EXPECT_LE(batches[b].size(), k_live_game_events_max_bytes);
        std::size_t const n = headerOf(batches[b]).entries;
        if (b + 1 < batches.size()) {
            EXPECT_GE(n, k_game_events_per_datagram) << "message " << b;
        }
        entries += n;
    }
    EXPECT_EQ(entries, events.size());
}

// Whatever the bound, no message ends between an explosion and the despawn joined to it.
TEST(GameEventBatchesTest, AnExplosionAndItsDespawnAreNeverParted) {
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < 40; ++i) {
        for (NetEventKind const kind : {NetEventKind::k_explosion, NetEventKind::k_despawn}) {
            events.push_back(eventOf(kind, i));
            events.back().tick = wholeTick(5);
        }
    }
    constexpr std::size_t k_least = k_game_events_max_header_bytes + k_max_game_event_wire_bytes;
    for (std::size_t bound = k_least; bound < k_least + 40; ++bound) {
        std::vector<std::vector<std::byte>> const batches =
            encodeGameEventBatches(events, 0, bound);
        ASSERT_GE(batches.size(), 2U);
        for (std::vector<std::byte> const& batch : batches) {
            std::vector<NetGameEvent> const run = decodeGameEvents(batch);
            ASSERT_FALSE(run.empty());
            EXPECT_EQ(run.front().kind, NetEventKind::k_explosion) << "bound " << bound;
            EXPECT_EQ(run.back().kind, NetEventKind::k_despawn) << "bound " << bound;
        }
    }
}

// The count is of entries: a full message of joined pairs decodes to twice as many events.
TEST(GameEventBatchesTest, AJoinedPairCountsAsOneEntryOfAMessage) {
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < 300; ++i) {
        for (NetEventKind const kind : {NetEventKind::k_explosion, NetEventKind::k_despawn}) {
            events.push_back(eventOf(kind, i));
        }
    }
    std::vector<std::vector<std::byte>> const batches =
        encodeGameEventBatches(events, 0, std::size_t{100'000});
    ASSERT_EQ(batches.size(), 2U);
    EXPECT_EQ(headerOf(batches[0]).entries, k_max_game_events_per_message);
    EXPECT_EQ(decodeGameEvents(batches[0]).size(), 2 * k_max_game_events_per_message);
    EXPECT_EQ(decodeGameEvents(batches[1]).size(),
              events.size() - 2 * k_max_game_events_per_message);
}

// Tiny events reach the per-message count before the byte bound.
TEST(GameEventBatchesTest, AMessageHoldsAtMostTheMessageEventCount) {
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < 600; ++i) {
        NetGameEvent e = eventOf(NetEventKind::k_melee_swing, 0);
        e.tick = tickFromNanos(0);
        e.owner = 0;
        e.position = {};
        events.push_back(e);
    }
    std::vector<std::vector<std::byte>> const batches =
        encodeGameEventBatches(events, 0, std::size_t{100'000});
    ASSERT_EQ(batches.size(), 3U);
    EXPECT_EQ(decodeGameEvents(batches[0]).size(), k_max_game_events_per_message);
    EXPECT_EQ(decodeGameEvents(batches[1]).size(), k_max_game_events_per_message);
    EXPECT_EQ(decodeGameEvents(batches[2]).size(), 600 - 2 * k_max_game_events_per_message);
}

// ---- the compact per-kind layout ---------------------------------------------------

bool carriesId(NetEventKind k) { return k != NetEventKind::k_melee_swing; }
bool carriesWeapon(NetEventKind k) {
    return k != NetEventKind::k_attach && k != NetEventKind::k_melee_swing;
}
bool carriesPosition(NetEventKind k) { return k != NetEventKind::k_attach; }
bool carriesVelocity(NetEventKind k) {
    return k == NetEventKind::k_fire || k == NetEventKind::k_bounce;
}
bool carriesAttach(NetEventKind k) { return k == NetEventKind::k_attach; }

// An event of `kind` with every field non-zero, then the fields `kind` does not carry zeroed when
// `only_carried` (weapon k_none).
NetGameEvent fullEvent(NetEventKind kind, bool only_carried) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickFromNanos(123'456'789);
    e.owner = 9;
    e.projectile_id = (std::uint64_t{9} << 32) | 4;
    e.weapon = WeaponType::k_shotgun;
    e.position = Vec3Point<ExactLength>{11 * mm, -22 * mm, 33 * mm};
    e.velocity = Vec3<ExactSpeed>{-44 * (mm / s), 55 * (mm / s), -66 * (mm / s)};
    e.attached_agent = 3;
    e.attach_offset = Vec3<ExactLength>{7 * mm, -8 * mm, 9 * mm};
    if (!only_carried) return e;
    if (!carriesId(kind)) e.projectile_id = 0;
    if (!carriesWeapon(kind)) e.weapon = WeaponType::k_none;
    if (!carriesPosition(kind)) e.position = Vec3Point<ExactLength>{};
    if (!carriesVelocity(kind)) e.velocity = {};
    if (!carriesAttach(kind)) {
        e.attached_agent = 0;
        e.attach_offset = {};
    }
    return e;
}

TEST(GameEventsCodecTest, FieldsAKindDoesNotCarryDecodeAsZero) {
    for (NetEventKind const kind : k_kinds) {
        std::vector<NetGameEvent> const out =
            decodeGameEvents(encodeGameEvents({fullEvent(kind, false)}));
        ASSERT_EQ(out.size(), 1U);
        expectSameEvent(out[0], fullEvent(kind, true));
    }
}

TEST(GameEventsCodecTest, OwnersIdsAndComponentsAtTheirBoundsRoundTripForEveryKind) {
    constexpr std::int64_t k_c = k_max_wire_coordinate_mm;
    constexpr std::int64_t k_v = k_max_wire_speed_mm_s;
    for (NetEventKind const kind : k_kinds) {
        std::vector<NetGameEvent> in;
        for (std::uint64_t const owner : {std::uint64_t{0}, std::uint64_t{127}, std::uint64_t{128},
                                          std::uint64_t{UINT64_MAX}}) {
            std::vector<std::uint64_t> ids;
            for (std::uint64_t const n : {std::uint64_t{0}, std::uint64_t{127}, std::uint64_t{128},
                                          std::uint64_t{0xFFFF'FFFF}}) {
                ids.push_back((owner << 32) | n);
            }
            ids.push_back((std::uint64_t{1} << 62) | 5);  // a flag id
            ids.push_back(0);
            for (std::size_t i = 0; i < ids.size(); ++i) {
                std::int64_t const sign = i % 2 == 0 ? 1 : -1;
                NetGameEvent e = fullEvent(kind, false);
                e.owner = owner;
                e.projectile_id = ids[i];
                e.position = Vec3Point<ExactLength>{sign * k_c * mm, -sign * k_c * mm, 0 * mm};
                e.velocity =
                    Vec3<ExactSpeed>{-sign * k_v * (mm / s), sign * k_v * (mm / s), 1 * (mm / s)};
                e.attach_offset = Vec3<ExactLength>{sign * k_c * mm, 0 * mm, -sign * k_c * mm};
                NetGameEvent const want = [&] {
                    NetGameEvent w = e;
                    if (!carriesId(kind)) w.projectile_id = 0;
                    if (!carriesWeapon(kind)) w.weapon = WeaponType::k_none;
                    if (!carriesPosition(kind)) w.position = Vec3Point<ExactLength>{};
                    if (!carriesVelocity(kind)) w.velocity = {};
                    if (!carriesAttach(kind)) {
                        w.attached_agent = 0;
                        w.attach_offset = {};
                    }
                    return w;
                }();
                in.push_back(want);
            }
        }
        std::vector<NetGameEvent> const out = decodeGameEvents(encodeGameEvents(in));
        ASSERT_EQ(out.size(), in.size());
        for (std::size_t i = 0; i < in.size(); ++i) {
            SCOPED_TRACE(testing::Message() << "kind " << static_cast<int>(kind) << " event " << i);
            expectSameEvent(out[i], in[i]);
        }
    }
}

TEST(GameEventsCodecTest, TicksRisingEqualFallingAndExtremeRoundTrip) {
    std::vector<std::int64_t> const ticks{0,          10'000'000, 20'000'000, 20'000'000,
                                          30'000'000, 5'000'000,  k_max_time, k_max_time - 1,
                                          1,          k_max_time, 0};
    std::vector<NetGameEvent> in;
    for (std::size_t i = 0; i < ticks.size(); ++i) {
        NetGameEvent e = fullEvent(k_kinds[i % std::size(k_kinds)], true);
        e.tick = tickFromNanos(ticks[i]);
        in.push_back(e);
    }
    std::vector<NetGameEvent> const out = decodeGameEvents(encodeGameEvents(in));
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) expectSameEvent(out[i], in[i]);
}

// A time that is no whole tick is written in ns.
TEST(GameEventsCodecTest, DecodeTakesATimeInNanosecondsFromZeroToItsBoundOnly) {
    ASSERT_NE(k_max_time % k_physics_tick_ns, 0) << "test setup: not the ns form";
    for (NetEventKind const kind : k_kinds) {
        SCOPED_TRACE(testing::Message() << "kind " << static_cast<int>(kind));
        auto const at = [kind](std::int64_t time_ns) {
            NetGameEvent e = fullEvent(kind, true);
            e.tick = tickFromNanos(time_ns);
            return e;
        };
        expectRoundTrip({at(0)});
        expectRoundTrip({at(1)});
        expectRoundTrip({at(k_max_time)});
        for (std::int64_t const refused :
             {std::int64_t{-1}, k_max_time + 1, std::int64_t{INT64_MIN}, std::int64_t{INT64_MAX}}) {
            EXPECT_THROW((void)decodeGameEvents(encodeGameEvents({at(refused)})),
                         std::runtime_error)
                << refused;
        }
    }
}

TEST(GameEventsCodecTest, ARefusedTimeBehindGoodEntriesRefusesTheWholeMessage) {
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < 3; ++i) events.push_back(eventOf(NetEventKind::k_fire, i));
    expectRoundTrip(events);
    for (std::int64_t const refused : {std::int64_t{-1}, k_max_time + 1}) {
        events.back().tick = tickFromNanos(refused);
        EXPECT_THROW((void)decodeGameEvents(encodeGameEvents(events)), std::runtime_error)
            << refused;
    }
}

TEST(GameEventsCodecTest, TheHeaderHoldsTheGenerationTheTickAndTheEntryCount) {
    WireHeader const empty = headerOf(encodeGameEvents({}, 300));
    EXPECT_EQ(empty.map_generation, 300U);
    EXPECT_EQ(empty.header_tick, 0);
    EXPECT_EQ(empty.entries, 0U);
    EXPECT_EQ(encodeGameEvents({}, 300).size(), empty.bytes);

    // The largest generation and the largest whole ticks take the documented most.
    for (std::int64_t const sign : {1, -1}) {
        NetGameEvent e;
        e.kind = NetEventKind::k_melee_swing;
        e.tick = wholeTick(sign * (INT64_MAX / k_physics_tick_ns));
        std::vector<std::byte> const dg = encodeGameEvents({e}, 0xFFFF'FFFFU);
        EXPECT_EQ(headerOf(dg).bytes, k_game_events_max_header_bytes);
        EXPECT_EQ(headerOf(dg).header_tick, sign * (INT64_MAX / k_physics_tick_ns));
    }
}

TEST(GameEventsCodecTest, TheHeaderTickIsTheGreatestWholeTickOfTheEvents) {
    auto const header_tick_of = [](std::vector<std::int64_t> const& times_ns) {
        std::vector<NetGameEvent> events;
        for (std::int64_t const t : times_ns) {
            events.push_back(eventOf(NetEventKind::k_fire, 0));
            events.back().tick = tickFromNanos(t);
        }
        return headerOf(encodeGameEvents(events)).header_tick;
    };
    constexpr std::int64_t k_t = k_physics_tick_ns;
    EXPECT_EQ(header_tick_of({100 * k_t, 120 * k_t, 119 * k_t}), 120);
    EXPECT_EQ(header_tick_of({-20 * k_t, -7 * k_t}), -7);
    EXPECT_EQ(header_tick_of({3 * k_t, 9 * k_t + 1, INT64_MAX}), 3) << "only whole ticks count";
    EXPECT_EQ(header_tick_of({9 * k_t + 1, INT64_MIN}), 0) << "no whole tick";
}

// All-zero events at tick 0: the time takes nothing and every varint one byte, so each form's size
// is its documented field list behind the head byte -- fire/bounce owner, id, weapon, 3 + 3;
// explosion/despawn owner, id, weapon, 3; attach owner, id, agent, 3; melee swing owner, 3; a
// despawn from the launch owner, id, weapon, back_off, 3.
TEST(GameEventsCodecTest, EachKindWritesOnlyItsDocumentedFields) {
    auto const size_of = [](NetEventKind kind) {
        NetGameEvent e;
        e.kind = kind;
        return entryBytes({e});
    };
    EXPECT_EQ(size_of(NetEventKind::k_fire), 1U + 3 + 3 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_bounce), 1U + 3 + 3 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_explosion), 1U + 3 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_despawn), 1U + 3 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_attach), 1U + 3 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_melee_swing), 1U + 1 + 3);
    NetGameEvent relative;
    relative.kind = NetEventKind::k_despawn;
    relative.from_launch = LaunchOffset{};
    EXPECT_EQ(entryBytes({relative}), 1U + 3 + 1 + 3);
}

// A worst-case event of each kind (every varint 10 bytes): fire and bounce take exactly
// k_max_game_event_wire_bytes, the others less.
TEST(GameEventsCodecTest, OnlyFireAndBounceReachTheWorstCaseSize) {
    for (NetEventKind const kind : k_kinds) {
        for (bool const relative : {false, true}) {
            NetGameEvent e = worstCaseFire();
            e.kind = kind;
            e.attached_agent = UINT64_MAX;
            e.attach_offset = Vec3<ExactLength>{INT64_MIN * mm, INT64_MIN * mm, INT64_MIN * mm};
            if (relative) e.from_launch = LaunchOffset{UINT32_MAX, e.attach_offset};
            std::size_t const size = entryBytes({e});
            if (kind == NetEventKind::k_fire || kind == NetEventKind::k_bounce) {
                EXPECT_EQ(size, k_max_game_event_wire_bytes) << static_cast<int>(kind);
            } else {
                EXPECT_LT(size, k_max_game_event_wire_bytes) << static_cast<int>(kind);
            }
        }
    }
}

// Typical events (components just inside +-2^20, owner and attached agent 127, id count
// 2^14 - 1, at the header tick): with the documented layout and LEB128, every component takes 3
// bytes, the id 2 and the other varints 1 -- fire and bounce at most 23 bytes, explosion, despawn
// and attach at most 14, a melee swing at most 11.
TEST(GameEventsCodecTest, TypicalEventsStayWithinTheirPerKindSize) {
    constexpr std::int64_t k_inside = (std::int64_t{1} << 20) - 1;
    for (NetEventKind const kind : k_kinds) {
        for (std::int64_t const sign : {std::int64_t{1}, std::int64_t{-1}}) {
            NetGameEvent e = fullEvent(kind, false);
            e.tick = tickFromNanos(0);
            e.owner = 127;
            e.projectile_id = (std::uint64_t{127} << 32) | ((std::uint64_t{1} << 14) - 1);
            e.attached_agent = 127;
            e.position = Vec3Point<ExactLength>{sign * k_inside * mm, -sign * k_inside * mm,
                                                sign * k_inside * mm};
            e.velocity = Vec3<ExactSpeed>{sign * k_inside * (mm / s), -sign * k_inside * (mm / s),
                                          sign * k_inside * (mm / s)};
            e.attach_offset = Vec3<ExactLength>{sign * k_inside * mm, -sign * k_inside * mm,
                                                sign * k_inside * mm};
            std::size_t const size = entryBytes({e});
            std::size_t const limit =
                (kind == NetEventKind::k_fire || kind == NetEventKind::k_bounce) ? 23U
                : kind == NetEventKind::k_melee_swing                            ? 11U
                                                                                 : 14U;
            EXPECT_LE(size, limit) << static_cast<int>(kind) << " sign " << sign;
        }
    }
}

// A message with every form, every time code and pellets: whatever it is cut to, it is rejected,
// unless only ignored bytes are cut off.
TEST(GameEventsCodecTest, DecodeRejectsAWrongTagAndEveryTruncationOfAMixedBatch) {
    std::vector<NetGameEvent> in;
    for (NetEventKind const kind : k_kinds) in.push_back(fullEvent(kind, true));
    for (std::size_t i = 0; i < 3; ++i) {
        in.push_back(eventOf(NetEventKind::k_fire, 4));
        in.back().projectile_id += i;
        in.back().tick = wholeTick(i == 0 ? 900 : 890);
    }
    in.push_back(eventOf(NetEventKind::k_explosion, 5));
    in.push_back(eventOf(NetEventKind::k_despawn, 5));
    in.push_back(eventOf(NetEventKind::k_despawn, 6));
    in.back().position = {};
    in.back().from_launch = LaunchOffset{200, {300 * mm, -1 * mm, 70'000 * mm}};
    std::vector<std::byte> const dg = encodeGameEvents(in, 300);
    std::vector<std::byte> longer = dg;
    for (int extra = 0; extra < 3; ++extra) {
        expectSameEvents(decodeGameEvents(longer), in);
        longer.push_back(std::byte{0xFF});
    }
    std::vector<std::byte> wrong = dg;
    wrong[0] = static_cast<std::byte>(MessageType::k_agent_loadouts);
    EXPECT_THROW((void)decodeGameEvents(wrong), std::runtime_error);
    for (std::size_t n = 0; n < dg.size(); ++n) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeGameEvents(cut), std::runtime_error) << n << " bytes";
    }
}

// The owner varint follows the head byte of an event at the header tick.
std::vector<std::byte> withOwnerVarint(std::vector<std::byte> const& varint) {
    NetGameEvent e;
    e.kind = NetEventKind::k_melee_swing;
    std::vector<std::byte> dg = encodeGameEvents({e});
    std::size_t const owner_at = headerOf(dg).bytes + 1;
    dg.erase(dg.begin() + static_cast<std::ptrdiff_t>(owner_at),
             dg.begin() + static_cast<std::ptrdiff_t>(owner_at + 1));
    dg.insert(dg.begin() + static_cast<std::ptrdiff_t>(owner_at), varint.begin(), varint.end());
    return dg;
}

TEST(GameEventsCodecTest, DecodeRejectsAnOwnerVarintLongerThanTenBytesOrAboveUint64Max) {
    std::vector<std::byte> ten(9, std::byte{0xFF});
    ten.push_back(std::byte{0x01});
    EXPECT_EQ(decodeGameEvents(withOwnerVarint(ten)).at(0).owner, UINT64_MAX);
    std::vector<std::byte> eleven(10, std::byte{0x80});
    eleven.push_back(std::byte{0x00});
    EXPECT_THROW((void)decodeGameEvents(withOwnerVarint(eleven)), std::runtime_error);
    std::vector<std::byte> above(9, std::byte{0xFF});
    above.push_back(std::byte{0x02});
    EXPECT_THROW((void)decodeGameEvents(withOwnerVarint(above)), std::runtime_error);
}

// ---- times, joined ends, same shot, launch offsets ----------------------------------

TEST(GameEventsCodecTest, TimesOnBeforeAndBetweenTheTicksRoundTrip) {
    constexpr std::int64_t k_t = k_physics_tick_ns;
    std::vector<std::vector<std::int64_t>> const cases{
        {700 * k_t, 700 * k_t, 700 * k_t},          // all at the header tick
        {699 * k_t, 700 * k_t, 680 * k_t},          // some 1 and 20 ticks older
        {700 * k_t, 700 * k_t + 1, 700 * k_t - 1},  // some not whole
        {3, 7, k_t + 1},                            // none whole
        {0, 700 * k_t, k_max_time},                 // the bounds beside a whole tick
        {k_max_time, 1},                            // and without one
        {(k_max_time / k_t) * k_t, 0, k_t}};        // the widest span of whole ticks
    for (std::vector<std::int64_t> const& times : cases) {
        for (NetEventKind const kind : k_kinds) {
            std::vector<NetGameEvent> in;
            for (std::size_t i = 0; i < times.size(); ++i) {
                in.push_back(eventOf(kind, i));
                in.back().tick = tickFromNanos(times[i]);
            }
            SCOPED_TRACE(testing::Message() << "first time " << times[0]);
            expectRoundTrip(in);
        }
    }
    for (std::int64_t const refused : {-5 * k_t, (k_max_time / k_t + 1) * k_t}) {
        for (NetEventKind const kind : k_kinds) {
            std::vector<NetGameEvent> in{eventOf(kind, 0), eventOf(kind, 1)};
            in[0].tick = tickFromNanos(700 * k_t);
            in[1].tick = tickFromNanos(refused);
            EXPECT_THROW((void)decodeGameEvents(encodeGameEvents(in)), std::runtime_error)
                << refused;
        }
    }
}

// An event at the header tick writes nothing for its time, one n ticks older the varint n, any
// other time its zigzag ns.
TEST(GameEventsCodecTest, AnEventWritesItsTimeAgainstTheHeaderTick) {
    NetGameEvent newest;
    newest.kind = NetEventKind::k_melee_swing;
    newest.tick = wholeTick(1000);
    std::size_t const at_header = entryBytes({newest});
    auto const bytes_beside = [&](TickPoint tick, std::byte* head) {
        NetGameEvent e = newest;
        e.tick = tick;
        std::vector<std::byte> const dg = encodeGameEvents({newest, e});
        *head = dg[headerOf(dg).bytes + at_header];
        return dg.size() - headerOf(dg).bytes - at_header;
    };
    std::byte head{};
    EXPECT_EQ(bytes_beside(wholeTick(1000), &head), at_header);
    EXPECT_EQ(head & k_tick_mask, std::byte{0});
    EXPECT_EQ(bytes_beside(wholeTick(980), &head), at_header + 1);
    EXPECT_EQ(head & k_tick_mask, std::byte{0x08});
    EXPECT_EQ(bytes_beside(wholeTick(1000 - 128), &head), at_header + 2);
    EXPECT_EQ(head & k_tick_mask, std::byte{0x08});
    EXPECT_EQ(bytes_beside(tickFromNanos(3), &head), at_header + 1);
    EXPECT_EQ(head & k_tick_mask, std::byte{0x10});
}

TEST(GameEventsCodecTest, AnExplosionAndTheMatchingDespawnBehindItTakeOneEntry) {
    std::vector<NetGameEvent> const pair{eventOf(NetEventKind::k_explosion, 4),
                                         eventOf(NetEventKind::k_despawn, 4)};
    std::vector<std::byte> const dg = encodeGameEvents(pair);
    EXPECT_EQ(headerOf(dg).entries, 1U);
    EXPECT_EQ(dg[headerOf(dg).bytes] & k_form_mask, k_joined_form);
    EXPECT_EQ(entryBytes(pair), entryBytes({pair[0]}));
    expectSameEvents(decodeGameEvents(dg), pair);
}

TEST(GameEventsCodecTest, NeighboursThatDoNotMatchStayTwoEntries) {
    NetGameEvent const blast = eventOf(NetEventKind::k_explosion, 4);
    NetGameEvent const end = eventOf(NetEventKind::k_despawn, 4);
    ASSERT_NE(blast.weapon, WeaponType::k_shotgun) << "test setup";
    std::vector<std::vector<NetGameEvent>> cases{{end, blast}, {blast, blast}, {end, end}};
    auto const with = [&](auto change) {
        NetGameEvent other = end;
        change(other);
        cases.push_back({blast, other});
    };
    with([](NetGameEvent& e) { e.tick = tickFromNanos(toNanos(e.tick) + 1); });
    with([](NetGameEvent& e) { ++e.owner; });
    with([](NetGameEvent& e) { ++e.projectile_id; });
    with([](NetGameEvent& e) { e.weapon = WeaponType::k_shotgun; });
    with([](NetGameEvent& e) { e.position.x = e.position.x + 1 * mm; });
    with([](NetGameEvent& e) { e.position.y = e.position.y + 1 * mm; });
    with([](NetGameEvent& e) { e.position.z = e.position.z + 1 * mm; });
    // At the origin the relative despawn's zero position equals the explosion's.
    NetGameEvent blast_at_origin = blast;
    blast_at_origin.position = {};
    NetGameEvent relative = end;
    relative.position = {};
    relative.from_launch = LaunchOffset{3, {1 * mm, 2 * mm, 3 * mm}};
    cases.push_back({blast_at_origin, relative});
    for (std::size_t i = 0; i < cases.size(); ++i) {
        SCOPED_TRACE(testing::Message() << "case " << i);
        EXPECT_EQ(headerOf(encodeGameEvents(cases[i])).entries, 2U);
        expectRoundTrip(cases[i]);
    }
}

// Eight events of one owner, weapon and tick, ids rising by one from `first_id`.
std::vector<NetGameEvent> pellets(std::uint64_t first_id,
                                  NetEventKind kind = NetEventKind::k_fire) {
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < 8; ++i) {
        NetGameEvent e = eventOf(kind, 6);
        e.tick = wholeTick(50);
        e.projectile_id = first_id + i;
        events.push_back(e);
    }
    return events;
}

constexpr std::uint64_t k_first_pellet = (std::uint64_t{9} << 32) | 100;

TEST(GameEventsCodecTest, PelletsOfOneShotRoundTripAndTakeLessThanSeparateShots) {
    std::vector<NetGameEvent> const shot = pellets(k_first_pellet);
    expectRoundTrip(shot);
    std::vector<NetGameEvent> gaps = shot;
    for (std::size_t i = 0; i < gaps.size(); ++i) gaps[i].projectile_id = k_first_pellet + 2 * i;
    expectRoundTrip(gaps);
    EXPECT_LT(entryBytes(shot), entryBytes(gaps));

    // Behind the first pellet: the head, a zero position difference and a zero velocity.
    std::vector<NetGameEvent> resting = shot;
    for (NetGameEvent& e : resting) e.velocity = {};
    EXPECT_EQ(entryBytes(resting) - entryBytes({resting[0]}), 7U * (1 + 3 + 3));

    std::vector<NetGameEvent> spread = shot;
    for (std::size_t i = 0; i < spread.size(); ++i) {
        std::int64_t const side = i % 2 == 0 ? 1 : -1;
        spread[i].position = Vec3Point<ExactLength>{side * k_max_wire_coordinate_mm * mm,
                                                    -side * k_max_wire_coordinate_mm * mm,
                                                    static_cast<std::int64_t>(i) * mm};
    }
    expectRoundTrip(spread);
}

TEST(GameEventsCodecTest, PelletIdsThatWrapAreOneShot) {
    std::vector<NetGameEvent> const wrapping = pellets(UINT64_MAX - 3);
    ASSERT_EQ(wrapping.back().projectile_id, 3U);
    expectRoundTrip(wrapping);
    std::vector<std::byte> const dg = encodeGameEvents({wrapping[3], wrapping[4]});
    EXPECT_EQ(dg[headerOf(dg).bytes + entryBytes({wrapping[3]})] & k_same_shot, k_same_shot);
}

TEST(GameEventsCodecTest, WhatBreaksAShotIsWrittenInFull) {
    NetGameEvent const first = pellets(k_first_pellet)[0];
    NetGameEvent const second = pellets(k_first_pellet)[1];
    ASSERT_NE(first.weapon, WeaponType::k_shotgun) << "test setup";
    auto const second_head = [&](NetGameEvent const& e) {
        std::vector<std::byte> const dg = encodeGameEvents({first, e});
        return dg[headerOf(dg).bytes + entryBytes({first})];
    };
    EXPECT_EQ(second_head(second) & k_same_shot, k_same_shot);
    NetGameEvent gap = second;
    ++gap.projectile_id;
    NetGameEvent other_owner = second;
    ++other_owner.owner;
    NetGameEvent other_weapon = second;
    other_weapon.weapon = WeaponType::k_shotgun;
    for (NetGameEvent const& e : {gap, first, other_owner, other_weapon}) {
        EXPECT_EQ(second_head(e) & k_same_shot, std::byte{0});
        expectRoundTrip({first, e, second});
    }
    for (NetEventKind const between : {NetEventKind::k_attach, NetEventKind::k_melee_swing}) {
        NetGameEvent e = eventOf(between, 6);
        e.tick = first.tick;
        expectRoundTrip({first, e, second});
        EXPECT_EQ(entryBytes({first, e, second}), entryBytes({first, e}) + entryBytes({second}));
    }
}

// "Same shot" holds between any two kinds that carry a weapon: ends with rising ids, an end behind
// a fire, joined pairs behind each other.
TEST(GameEventsCodecTest, EndsWithRisingIdsRoundTripAsOneShot) {
    for (NetEventKind const kind :
         {NetEventKind::k_explosion, NetEventKind::k_despawn, NetEventKind::k_bounce}) {
        std::vector<NetGameEvent> const ends = pellets(k_first_pellet, kind);
        expectRoundTrip(ends);
        EXPECT_LT(entryBytes({ends[0], ends[1]}), 2 * entryBytes({ends[0]}));
    }
    std::vector<NetGameEvent> pairs;
    for (std::size_t i = 0; i < 4; ++i) {
        for (NetEventKind const kind : {NetEventKind::k_explosion, NetEventKind::k_despawn}) {
            pairs.push_back(pellets(k_first_pellet, kind)[i]);
        }
    }
    EXPECT_EQ(headerOf(encodeGameEvents(pairs)).entries, 4U);
    expectRoundTrip(pairs);

    constexpr NetEventKind k_order[] = {NetEventKind::k_fire,    NetEventKind::k_despawn,
                                        NetEventKind::k_fire,    NetEventKind::k_fire,
                                        NetEventKind::k_bounce,  NetEventKind::k_fire,
                                        NetEventKind::k_despawn, NetEventKind::k_explosion};
    std::vector<NetGameEvent> mixed;
    for (std::size_t i = 0; i < std::size(k_order); ++i) {
        mixed.push_back(pellets(k_first_pellet, k_order[i])[i]);
    }
    mixed[6].position = {};
    mixed[6].from_launch = LaunchOffset{1, {5 * mm, 0 * mm, -5 * mm}};
    expectRoundTrip(mixed);
}

// The bound applies to the pellet's position, however the difference to the one before wraps.
TEST(GameEventsCodecTest, DecodeBoundsAPelletsPositionNotItsDifference) {
    std::vector<NetGameEvent> shot = pellets(k_first_pellet);
    shot.resize(2);
    for (std::int64_t const beyond :
         {k_max_wire_coordinate_mm + 1, -k_max_wire_coordinate_mm - 1, INT64_MAX, INT64_MIN}) {
        for (int axis = 0; axis < 3; ++axis) {
            std::vector<NetGameEvent> bad = shot;
            Vec3Point<ExactLength>& p = bad[1].position;
            (axis == 0 ? p.x : axis == 1 ? p.y : p.z) = beyond * mm;
            EXPECT_THROW((void)decodeGameEvents(encodeGameEvents(bad)), std::runtime_error)
                << beyond << " axis " << axis;
        }
    }
}

NetGameEvent relativeDespawn(std::uint32_t back_off, std::int64_t residual_mm) {
    NetGameEvent e = eventOf(NetEventKind::k_despawn, 2);
    e.position = {};
    e.from_launch =
        LaunchOffset{back_off, {residual_mm * mm, -residual_mm * mm, (residual_mm / 2) * mm}};
    return e;
}

TEST(GameEventsCodecTest, ALaunchOffsetRoundTripsAtItsBounds) {
    for (std::uint32_t const back_off : {0U, 1U, 300U, 0xFFFF'FFFFU}) {
        for (std::int64_t const residual : {std::int64_t{0}, std::int64_t{40},
                                            k_max_wire_coordinate_mm, -k_max_wire_coordinate_mm}) {
            std::vector<NetGameEvent> const in{relativeDespawn(back_off, residual)};
            std::vector<std::byte> const dg = encodeGameEvents(in);
            EXPECT_EQ(dg[headerOf(dg).bytes] & k_form_mask, k_launch_form);
            expectSameEvents(decodeGameEvents(dg), in);
        }
    }
}

TEST(GameEventsCodecTest, DecodeRejectsAResidualOrABackOffBeyondItsBound) {
    for (int axis = 0; axis < 3; ++axis) {
        for (std::int64_t const sign : {1, -1}) {
            NetGameEvent e = relativeDespawn(1, 0);
            Vec3<ExactLength>& r = e.from_launch->residual;
            (axis == 0 ? r.x : axis == 1 ? r.y : r.z) = sign * (k_max_wire_coordinate_mm + 1) * mm;
            EXPECT_THROW((void)decodeGameEvents(encodeGameEvents({e})), std::runtime_error)
                << "axis " << axis << " sign " << sign;
        }
    }
    // A despawn from the launch at the header tick, by hand: head, owner, id, weapon, back_off.
    auto const with_back_off = [](std::uint64_t back_off) {
        std::vector<std::byte> dg = encodeGameEvents({});
        dg.back() = std::byte{1};
        for (std::byte const b : {k_launch_form, std::byte{0}, std::byte{0}, std::byte{1}}) {
            dg.push_back(b);
        }
        appendVarint(dg, back_off);
        dg.insert(dg.end(), 3, std::byte{0});
        return dg;
    };
    std::vector<NetGameEvent> const most = decodeGameEvents(with_back_off(UINT32_MAX));
    ASSERT_EQ(most.size(), 1U);
    ASSERT_TRUE(most[0].from_launch.has_value());
    EXPECT_EQ(most[0].from_launch->back_off, UINT32_MAX);
    EXPECT_THROW((void)decodeGameEvents(with_back_off(std::uint64_t{UINT32_MAX} + 1)),
                 std::runtime_error);
}

TEST(GameEventsCodecTest, ALaunchOffsetCountsOnADespawnOnly) {
    for (NetEventKind const kind : k_kinds) {
        if (kind == NetEventKind::k_despawn) continue;
        NetGameEvent const plain = eventOf(kind, 3);
        NetGameEvent with_offset = plain;
        with_offset.from_launch = LaunchOffset{5, {1 * mm, 2 * mm, 3 * mm}};
        EXPECT_EQ(encodeGameEvents({with_offset}), encodeGameEvents({plain}))
            << static_cast<int>(kind);
    }
}

// ---- forged messages ----------------------------------------------------------------

// Zero bytes behind a forged entry, so that no rejection comes from a read past the end.
std::vector<std::byte> padded(std::vector<std::byte> dg) {
    dg.insert(dg.end(), 100, std::byte{0});
    return dg;
}

TEST(GameEventsCodecTest, DecodeRejectsTickCodeThreeAndTheUnusedHeadBits) {
    for (NetEventKind const kind : k_kinds) {
        NetGameEvent e = eventOf(kind, 1);
        e.tick = wholeTick(8);
        std::vector<std::byte> const good = padded(encodeGameEvents({e}));
        ASSERT_NO_THROW((void)decodeGameEvents(good));
        for (std::byte const bits : {k_tick_mask, std::byte{0x40}, std::byte{0x80}}) {
            std::vector<std::byte> bad = good;
            bad[headerOf(bad).bytes] |= bits;
            EXPECT_THROW((void)decodeGameEvents(bad), std::runtime_error)
                << static_cast<int>(kind) << " bits " << std::to_integer<int>(bits);
        }
    }
}

TEST(GameEventsCodecTest, DecodeRejectsSameShotWhereNoShotIsContinued) {
    // `before` and then `last`, with "same shot" set on the last entry.
    auto const marked = [](std::vector<NetGameEvent> before, NetGameEvent last) {
        for (NetGameEvent& e : before) e.tick = wholeTick(8);
        last.tick = wholeTick(8);
        std::size_t const at = entryBytes(before);
        before.push_back(last);
        std::vector<std::byte> dg = padded(encodeGameEvents(before));
        dg[headerOf(dg).bytes + at] |= k_same_shot;
        return dg;
    };
    for (NetEventKind const kind : k_kinds) {
        EXPECT_THROW((void)decodeGameEvents(marked({}, eventOf(kind, 1))), std::runtime_error)
            << "the first entry, kind " << static_cast<int>(kind);
    }
    NetGameEvent const fire = eventOf(NetEventKind::k_fire, 1);
    std::vector<NetGameEvent> const shot = pellets(k_first_pellet);
    ASSERT_NO_THROW((void)decodeGameEvents(marked({shot[0]}, shot[1]))) << "test setup";
    for (NetEventKind const kind : {NetEventKind::k_attach, NetEventKind::k_melee_swing}) {
        NetGameEvent const no_weapon = eventOf(kind, 1);
        EXPECT_THROW((void)decodeGameEvents(marked({fire}, no_weapon)), std::runtime_error)
            << "on kind " << static_cast<int>(kind);
        EXPECT_THROW((void)decodeGameEvents(marked({no_weapon}, fire)), std::runtime_error)
            << "after kind " << static_cast<int>(kind);
        EXPECT_THROW((void)decodeGameEvents(marked({fire, no_weapon}, fire)), std::runtime_error)
            << "after a fire, then kind " << static_cast<int>(kind);
    }
}

TEST(GameEventsCodecTest, DecodeBoundsTheHeaderTickAndTheTicksBeforeIt) {
    constexpr std::int64_t k_most = INT64_MAX / k_physics_tick_ns;
    // One swing of owner 0 at the origin, `older` ticks before `header_tick`.
    auto const swing = [](std::int64_t header_tick, std::optional<std::uint64_t> older) {
        std::vector<std::byte> dg{encodeGameEvents({})[0], std::byte{0}};
        appendZigzagVarint(dg, header_tick);
        dg.push_back(std::byte{1});
        dg.push_back(older ? std::byte{0x08 | 5} : std::byte{5});
        if (older) appendVarint(dg, *older);
        dg.insert(dg.end(), 4, std::byte{0});
        return dg;
    };
    // The entry's time, at the header tick or before it, within [0, k_max_time].
    constexpr std::int64_t k_last = k_max_time / k_physics_tick_ns;
    EXPECT_EQ(decodeGameEvents(swing(0, {})).at(0).tick, wholeTick(0));
    EXPECT_EQ(decodeGameEvents(swing(k_last, {})).at(0).tick, wholeTick(k_last));
    EXPECT_THROW((void)decodeGameEvents(swing(-1, {})), std::runtime_error);
    EXPECT_THROW((void)decodeGameEvents(swing(k_last + 1, {})), std::runtime_error);
    EXPECT_EQ(decodeGameEvents(swing(30, 30)).at(0).tick, wholeTick(0));
    EXPECT_THROW((void)decodeGameEvents(swing(30, 31)), std::runtime_error);
    EXPECT_EQ(decodeGameEvents(swing(k_last + 1, 1)).at(0).tick, wholeTick(k_last));

    // The header tick and the tick count at and past their own bounds.
    constexpr auto k_count = static_cast<std::uint64_t>(k_most);
    EXPECT_EQ(decodeGameEvents(swing(k_most, k_count)).at(0).tick, wholeTick(0));
    for (std::int64_t const header_tick : {k_most, k_most + 1, -k_most, -k_most - 1,
                                           std::int64_t{INT64_MIN}, std::int64_t{INT64_MAX}}) {
        EXPECT_THROW((void)decodeGameEvents(swing(header_tick, {})), std::runtime_error)
            << header_tick;
    }
    EXPECT_THROW((void)decodeGameEvents(swing(k_most + 1, k_count)), std::runtime_error);
    for (std::uint64_t const older : {2 * k_count, 2 * k_count + 1, std::uint64_t{UINT64_MAX}}) {
        EXPECT_THROW((void)decodeGameEvents(swing(k_most, older)), std::runtime_error) << older;
    }
    EXPECT_THROW((void)decodeGameEvents(swing(-k_most, 1)), std::runtime_error);
    EXPECT_THROW((void)decodeGameEvents(swing(0, UINT64_MAX)), std::runtime_error);
}

// ---- k_bounce (record-only) -------------------------------------------------------

BounceEvent bounceOf(std::size_t i) {
    auto const n = static_cast<std::int64_t>(i);
    return BounceEvent{
        .tick = tickFromNanos(n * 10'000'000 + 3),
        .owner = 40 + i,
        .projectile_id = 900 + i,
        .weapon = WeaponType::k_grenade_bouncy_explosive,
        .position = Vec3Point<ExactLength>{(10 + n) * mm, -(20 + n) * mm, 30 * mm},
        .velocity = Vec3<ExactSpeed>{(4'000 + n) * (mm / s), -7 * (mm / s), 6'000 * (mm / s)}};
}

TEST(BounceNetEventsTest, CopiesEveryFieldInOrder) {
    std::vector<BounceEvent> const bounces{bounceOf(0), bounceOf(1), bounceOf(2)};
    std::vector<NetGameEvent> const out = bounceNetEvents(bounces);
    ASSERT_EQ(out.size(), bounces.size());
    for (std::size_t i = 0; i < bounces.size(); ++i) {
        EXPECT_EQ(out[i].kind, NetEventKind::k_bounce);
        EXPECT_EQ(out[i].tick, bounces[i].tick);
        EXPECT_EQ(out[i].owner, bounces[i].owner);
        EXPECT_EQ(out[i].projectile_id, bounces[i].projectile_id);
        EXPECT_EQ(out[i].weapon, bounces[i].weapon);
        EXPECT_EQ(out[i].position.x, bounces[i].position.x);
        EXPECT_EQ(out[i].position.y, bounces[i].position.y);
        EXPECT_EQ(out[i].position.z, bounces[i].position.z);
        EXPECT_EQ(out[i].velocity.x, bounces[i].velocity.x);
        EXPECT_EQ(out[i].velocity.y, bounces[i].velocity.y);
        EXPECT_EQ(out[i].velocity.z, bounces[i].velocity.z);
        EXPECT_EQ(out[i].attached_agent, 0U);
        EXPECT_EQ(out[i].attach_offset.x, 0 * mm);
        EXPECT_EQ(out[i].attach_offset.y, 0 * mm);
        EXPECT_EQ(out[i].attach_offset.z, 0 * mm);
    }
    EXPECT_TRUE(bounceNetEvents({}).empty());
}

TEST(BounceNetEventsTest, ABounceDatagramRoundTrips) {
    std::vector<NetGameEvent> const in = bounceNetEvents({bounceOf(0), bounceOf(5)});
    std::vector<NetGameEvent> const out = decodeGameEvents(encodeGameEvents(in));
    ASSERT_EQ(out.size(), in.size());
    for (std::size_t i = 0; i < in.size(); ++i) expectSameEvent(out[i], in[i]);
}

TEST(ToNetEventsTest, SwingsComeLastOnePerEventWithTheirDocumentedFields) {
    WorldStepEvents events;
    events.melee_swings.push_back(
        MeleeSwingEvent{.tick = tickFromNanos(30'000'000),
                        .owner = 4,
                        .position = Vec3Point<ExactLength>{10 * mm, -20 * mm, 30 * mm},
                        .yaw = 1234,
                        .pitch = -321});
    events.melee_swings.push_back(MeleeSwingEvent{.tick = tickFromNanos(30'000'000), .owner = 5});
    events.despawns.push_back(DespawnEvent{.owner = 1, .projectile_id = 8});
    events.explosions.push_back(ExplosionEvent{.owner = 1, .projectile_id = 8});
    events.attaches.push_back(AttachEvent{.owner = 1, .projectile_id = 9, .agent_id = 3});
    events.fires.push_back(
        FireEvent{.owner = 1, .projectile_id = 8, .weapon = WeaponType::k_pistol});
    std::vector<NetGameEvent> const out = toNetEvents(events);
    ASSERT_EQ(out.size(), 6U);
    EXPECT_EQ(out[0].kind, NetEventKind::k_fire);
    EXPECT_EQ(out[1].kind, NetEventKind::k_attach);
    EXPECT_EQ(out[2].kind, NetEventKind::k_explosion);
    EXPECT_EQ(out[3].kind, NetEventKind::k_despawn);
    for (std::size_t i = 0; i < 2; ++i) {
        NetGameEvent const& e = out[4 + i];
        MeleeSwingEvent const& swing = events.melee_swings[i];
        EXPECT_EQ(e.kind, NetEventKind::k_melee_swing);
        EXPECT_EQ(e.tick, swing.tick);
        EXPECT_EQ(e.owner, swing.owner);
        EXPECT_EQ(e.position.x, swing.position.x);
        EXPECT_EQ(e.position.y, swing.position.y);
        EXPECT_EQ(e.position.z, swing.position.z);
        EXPECT_EQ(e.weapon, WeaponType::k_none);
        EXPECT_EQ(e.projectile_id, 0U);
        EXPECT_EQ(e.velocity.x, 0 * (mm / s));
        EXPECT_EQ(e.velocity.y, 0 * (mm / s));
        EXPECT_EQ(e.velocity.z, 0 * (mm / s));
        EXPECT_EQ(e.attached_agent, 0U);
        EXPECT_EQ(e.attach_offset.x, 0 * mm);
        EXPECT_EQ(e.attach_offset.y, 0 * mm);
        EXPECT_EQ(e.attach_offset.z, 0 * mm);
    }
}

TEST(ToNetEventsTest, SwingsRoundTripTheCodec) {
    WorldStepEvents events;
    events.melee_swings.push_back(
        MeleeSwingEvent{.tick = tickFromNanos(20'000'000),
                        .owner = 4,
                        .position = Vec3Point<ExactLength>{10 * mm, -20 * mm, 30 * mm}});
    std::vector<NetGameEvent> const in = toNetEvents(events);
    std::vector<NetGameEvent> const out = decodeGameEvents(encodeGameEvents(in));
    ASSERT_EQ(out.size(), 1U);
    expectSameEvent(out[0], in[0]);
}

TEST(GameEventsCodecTest, TheMeleeSwingWireTagIsFive) {
    EXPECT_EQ(toUnderlying(NetEventKind::k_melee_swing), 5);
    NetGameEvent swing = eventOf(NetEventKind::k_melee_swing, 3);
    swing.tick = wholeTick(3);
    std::vector<std::byte> const dg = encodeGameEvents({swing});
    EXPECT_EQ(dg[headerOf(dg).bytes], std::byte{5});
    EXPECT_EQ(decodeGameEvents(dg).at(0).kind, NetEventKind::k_melee_swing);
}

// Two rounds that explode (their despawns in the other order), one that does not, a mine's blast
// without a despawn, a settled mine's despawn, and two explosions of one id with one despawn.
TEST(ToNetEventsTest, EachExplosionIsFollowedByItsRoundsDespawn) {
    auto const explosion = [](std::uint64_t id, std::int64_t x_mm) {
        return ExplosionEvent{.tick = tickFromNanos(10'000'000),
                              .owner = id + 1000,
                              .projectile_id = id,
                              .weapon = WeaponType::k_disc_launcher_m,
                              .position = Vec3Point<ExactLength>{x_mm * mm, 2 * mm, 3 * mm}};
    };
    auto const despawn = [](std::uint64_t id, std::int64_t x_mm) {
        return DespawnEvent{.tick = tickFromNanos(10'000'000),
                            .owner = id + 1000,
                            .projectile_id = id,
                            .weapon = WeaponType::k_disc_launcher_m,
                            .position = Vec3Point<ExactLength>{x_mm * mm, 2 * mm, 3 * mm}};
    };
    constexpr std::uint64_t k_a = 1;
    constexpr std::uint64_t k_b = 2;
    constexpr std::uint64_t k_plain = 3;
    constexpr std::uint64_t k_mine = 4;
    constexpr std::uint64_t k_settled = 5;
    constexpr std::uint64_t k_twice = 6;
    WorldStepEvents events;
    events.explosions = {explosion(k_a, 10), explosion(k_mine, 20), explosion(k_twice, 30),
                         explosion(k_b, 40), explosion(k_twice, 50)};
    events.despawns = {despawn(k_settled, 60), despawn(k_b, 40), despawn(k_plain, 70),
                       despawn(k_a, 10), despawn(k_twice, 30)};
    std::vector<NetGameEvent> const out = toNetEvents(events);

    struct Want {
        NetEventKind kind;
        std::uint64_t id;
        std::int64_t x_mm;
    };
    constexpr NetEventKind k_blast = NetEventKind::k_explosion;
    constexpr NetEventKind k_end = NetEventKind::k_despawn;
    std::vector<Want> const want{
        {k_blast, k_a, 10},     {k_end, k_a, 10},    {k_blast, k_mine, 20}, {k_blast, k_twice, 30},
        {k_end, k_twice, 30},   {k_blast, k_b, 40},  {k_end, k_b, 40},      {k_blast, k_twice, 50},
        {k_end, k_settled, 60}, {k_end, k_plain, 70}};
    ASSERT_EQ(out.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        EXPECT_EQ(out[i].kind, want[i].kind) << i;
        EXPECT_EQ(out[i].projectile_id, want[i].id) << i;
        EXPECT_EQ(out[i].owner, want[i].id + 1000) << i;
        EXPECT_EQ(out[i].weapon, WeaponType::k_disc_launcher_m) << i;
        EXPECT_EQ(out[i].tick, tickFromNanos(10'000'000)) << i;
        EXPECT_EQ(out[i].position.x, want[i].x_mm * mm) << i;
        EXPECT_FALSE(out[i].from_launch.has_value()) << i;
    }
}

TEST(ToNetEventsTest, TwoDespawnsOfOneIdEachFollowTheirOwnExplosion) {
    WorldStepEvents events;
    for (std::int64_t const x_mm : {1, 2}) {
        Vec3Point<ExactLength> const at{x_mm * mm, 0 * mm, 0 * mm};
        events.explosions.push_back(ExplosionEvent{.projectile_id = 7, .position = at});
        events.despawns.push_back(DespawnEvent{.projectile_id = 7, .position = at});
    }
    std::vector<NetGameEvent> const out = toNetEvents(events);
    ASSERT_EQ(out.size(), 4U);
    for (std::size_t i = 0; i < out.size(); ++i) {
        EXPECT_EQ(out[i].kind, i % 2 == 0 ? NetEventKind::k_explosion : NetEventKind::k_despawn);
        EXPECT_EQ(out[i].position.x, static_cast<std::int64_t>(i / 2 + 1) * mm);
    }
}

TEST(ToNetEventsTest, BouncesAreNotStreamed) {
    WorldStepEvents events;
    events.fires.push_back(
        FireEvent{.owner = 1, .projectile_id = 2, .weapon = WeaponType::k_pistol});
    events.bounces.push_back(bounceOf(0));
    std::vector<NetGameEvent> const out = toNetEvents(events);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(out[0].kind, NetEventKind::k_fire);
}

// ---- damageTakenBy ------------------------------------------------------------------

DamageEvent hit(std::uint64_t target, std::int32_t amount, DamageSource source) {
    return DamageEvent{
        .source_owner = 99, .target_agent = target, .amount = amount, .source = source};
}

TEST(DamageTakenByTest, NoDamageIsNullopt) {
    WorldStepEvents events;
    EXPECT_EQ(damageTakenBy(events, 5, 100), std::nullopt);
    events.damage.push_back(hit(5, 0, DamageSource::k_projectile));
    events.damage.push_back(hit(6, 30, DamageSource::k_projectile));
    EXPECT_EQ(damageTakenBy(events, 5, 100), std::nullopt);
}

TEST(DamageTakenByTest, SumsAndNamesTheLargestSource) {
    WorldStepEvents events;
    events.damage.push_back(hit(5, 10, DamageSource::k_projectile));
    events.damage.push_back(hit(7, 500, DamageSource::k_melee));
    events.damage.push_back(hit(5, 40, DamageSource::k_explosion));
    events.damage.push_back(hit(5, 0, DamageSource::k_collision));
    events.damage.push_back(hit(5, 25, DamageSource::k_environment));
    std::optional<DamageTakenData> const taken = damageTakenBy(events, 5, 80);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->amount, 75);
    EXPECT_EQ(taken->source, DamageSource::k_explosion);
    EXPECT_EQ(taken->pool_after, 80);
}

TEST(DamageTakenByTest, TiesNameTheFirst) {
    WorldStepEvents events;
    events.damage.push_back(hit(5, 30, DamageSource::k_melee));
    events.damage.push_back(hit(5, 30, DamageSource::k_collision));
    std::optional<DamageTakenData> const taken = damageTakenBy(events, 5, 10);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->source, DamageSource::k_melee);
}

TEST(DamageTakenByTest, NegativePoolCountsAsZero) {
    WorldStepEvents events;
    events.damage.push_back(hit(5, 30, DamageSource::k_projectile));
    std::optional<DamageTakenData> const taken = damageTakenBy(events, 5, -12);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->pool_after, 0);
}

// hitConfirmFor.
DamageEvent hit(std::uint64_t source, std::uint64_t target, std::int32_t amount, bool midair) {
    DamageEvent d;
    d.source_owner = source;
    d.target_agent = target;
    d.amount = amount;
    d.midair = midair;
    return d;
}

WorldStepEvents withDamage(std::vector<DamageEvent> damage) {
    WorldStepEvents e;
    e.damage = std::move(damage);
    return e;
}

TEST(HitConfirmForTest, NoConfirmedHitGivesNothing) {
    EXPECT_FALSE(hitConfirmFor(WorldStepEvents{}, 1).has_value());
    EXPECT_FALSE(hitConfirmFor(withDamage({hit(1, 1, 10, false)}), 1).has_value()) << "self-hit";
    EXPECT_FALSE(hitConfirmFor(withDamage({hit(1, 2, 0, true)}), 1).has_value()) << "zero amount";
    EXPECT_FALSE(hitConfirmFor(withDamage({hit(3, 2, 10, true)}), 1).has_value()) << "other owner";
}

TEST(HitConfirmForTest, OnePlainHitNamesItsTarget) {
    EXPECT_EQ(hitConfirmFor(withDamage({hit(1, 2, 10, false)}), 1),
              (std::optional<HitConfirmData>{HitConfirmData{2, false}}));
}

TEST(HitConfirmForTest, AMidairHitWinsInEitherOrder) {
    std::optional<HitConfirmData> const want = HitConfirmData{3, true};
    EXPECT_EQ(hitConfirmFor(withDamage({hit(1, 2, 10, false), hit(1, 3, 10, true)}), 1), want);
    EXPECT_EQ(hitConfirmFor(withDamage({hit(1, 3, 10, true), hit(1, 2, 10, false)}), 1), want);
}

TEST(HitConfirmForTest, TwoPlainHitsNameTheFirstTarget) {
    EXPECT_EQ(hitConfirmFor(withDamage({hit(1, 4, 10, false), hit(1, 2, 10, false)}), 1),
              (std::optional<HitConfirmData>{HitConfirmData{4, false}}));
}

// blockedHitFor.
BucklerBlockEvent block(std::uint64_t source, std::uint64_t target) {
    BucklerBlockEvent b;
    b.source_owner = source;
    b.target_agent = target;
    b.absorbed = 10;
    return b;
}

WorldStepEvents withBlocksAndDamage(std::vector<BucklerBlockEvent> blocks,
                                    std::vector<DamageEvent> damage) {
    WorldStepEvents e = withDamage(std::move(damage));
    e.buckler_blocks = std::move(blocks);
    return e;
}

TEST(BlockedHitForTest, NoBlocksGiveNothing) {
    EXPECT_FALSE(blockedHitFor(WorldStepEvents{}, 1).has_value());
    EXPECT_FALSE(blockedHitFor(withDamage({hit(1, 2, 10, false)}), 1).has_value());
}

TEST(BlockedHitForTest, OwnBlockOnAnotherAgentNamesTheTarget) {
    EXPECT_EQ(blockedHitFor(withBlocksAndDamage({block(1, 2)}, {}), 1),
              std::optional<std::uint64_t>{2});
}

TEST(BlockedHitForTest, OwnSplashBlockedByOwnBucklerGivesNothing) {
    EXPECT_FALSE(blockedHitFor(withBlocksAndDamage({block(1, 1)}, {}), 1).has_value());
}

TEST(BlockedHitForTest, ABlockByAnotherAgentGivesNothing) {
    EXPECT_FALSE(blockedHitFor(withBlocksAndDamage({block(3, 2)}, {}), 1).has_value());
    EXPECT_FALSE(blockedHitFor(withBlocksAndDamage({block(3, 1)}, {}), 1).has_value())
        << "a block of a shot at agent_id";
}

TEST(BlockedHitForTest, AConfirmedHitInTheSameTickOutranksTheBlock) {
    EXPECT_FALSE(
        blockedHitFor(withBlocksAndDamage({block(1, 2)}, {hit(1, 3, 10, false)}), 1).has_value())
        << "hit on another target";
    EXPECT_FALSE(
        blockedHitFor(withBlocksAndDamage({block(1, 2)}, {hit(1, 2, 10, true)}), 1).has_value())
        << "hit on the same target";
}

TEST(BlockedHitForTest, AZeroAmountDamageEventDoesNotSuppressTheBlock) {
    EXPECT_EQ(blockedHitFor(withBlocksAndDamage({block(1, 2)}, {hit(1, 2, 0, false)}), 1),
              std::optional<std::uint64_t>{2});
}

TEST(BlockedHitForTest, AnAmountOfOneSuppressesTheBlock) {
    EXPECT_FALSE(
        blockedHitFor(withBlocksAndDamage({block(1, 2)}, {hit(1, 2, 1, false)}), 1).has_value());
}

TEST(BlockedHitForTest, AnotherAgentsConfirmedHitDoesNotSuppressTheBlock) {
    EXPECT_EQ(blockedHitFor(withBlocksAndDamage({block(1, 2)}, {hit(3, 2, 10, false)}), 1),
              std::optional<std::uint64_t>{2});
}

TEST(BlockedHitForTest, TwoBlocksNameTheFirstTarget) {
    EXPECT_EQ(blockedHitFor(withBlocksAndDamage({block(1, 4), block(1, 2)}, {}), 1),
              std::optional<std::uint64_t>{4});
    EXPECT_EQ(blockedHitFor(withBlocksAndDamage({block(3, 5), block(1, 1), block(1, 2)}, {}), 1),
              std::optional<std::uint64_t>{2})
        << "the first block that qualifies";
}

}  // namespace
}  // namespace unbound
