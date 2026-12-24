/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/game_events.hpp"

#include <gtest/gtest.h>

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
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"

// The k_game_events codec -- round trips of every kind with every
// payload a kind carries, and each rejection decodeGameEvents documents.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::size_t k_header = 1 + 4 + 1;
constexpr std::size_t k_kind_at = 0;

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

// A fire event whose every varint takes 10 bytes when it follows an event at tick 0 (the encoder
// writes values verbatim, so it is not decodable): k_max_game_event_wire_bytes.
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
}

constexpr NetEventKind k_kinds[] = {NetEventKind::k_fire,    NetEventKind::k_explosion,
                                    NetEventKind::k_despawn, NetEventKind::k_attach,
                                    NetEventKind::k_bounce,  NetEventKind::k_melee_swing};

TEST(GameEventsCodecTest, TheMapGenerationRoundTrips) {
    for (std::uint32_t const generation : {0U, 1U, 0xFFFF'FFFFU}) {
        std::vector<std::byte> const dg =
            encodeGameEvents({eventOf(NetEventKind::k_fire, 1)}, generation);
        EXPECT_EQ(decodeGameEventsMapGeneration(dg), generation);
        EXPECT_EQ(decodeGameEvents(dg).size(), 1U);
    }
    std::vector<std::byte> cut = encodeGameEvents({}, 7);
    cut.resize(3);
    EXPECT_THROW((void)decodeGameEventsMapGeneration(cut), std::runtime_error);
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
            EXPECT_LE(dg.size(), k_header + n * k_max_game_event_wire_bytes);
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

TEST(GameEventsCodecTest, DecodeRejectsAWeaponAtOrPastTheWeaponCount) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    std::vector<std::byte> dg = encodeGameEvents({e});
    dg[k_header + 1 + 1 + 1 + 1] = static_cast<std::byte>(toUnderlying(WeaponType::k_count));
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

// A live batch of k_game_events_per_datagram worst-case events, carried alone in a reliable
// bundle, is one unfragmented datagram; one more event is not. Ticks alternate INT64_MIN and 0 so
// every tick difference is INT64_MIN (wrapping), whose zigzag varint takes 10 bytes.
// The bundle carrying `batch` alone, with epoch, ack and seq at their largest.
std::size_t worstBundleBytes(std::vector<std::byte> batch) {
    return encodeReliableBundle(
               ReliableBundle{.epoch = std::numeric_limits<std::uint32_t>::max(),
                              .ack = std::numeric_limits<std::uint64_t>::max(),
                              .entries = {{std::numeric_limits<std::uint64_t>::max(), false,
                                           std::move(batch)}}})
        .size();
}

TEST(GameEventsCodecTest, PerDatagramBatchFitsOneWholeDatagramAndOneMoreDoesNot) {
    auto const worst = [](std::size_t i) {
        NetGameEvent e = worstCaseFire();
        if (i % 2 == 1) e.tick = tickFromNanos(0);
        return e;
    };
    EXPECT_EQ(encodeGameEvents({worst(0)}).size(), k_header + k_max_game_event_wire_bytes);
    std::vector<NetGameEvent> events;
    for (std::size_t i = 0; i < k_game_events_per_datagram; ++i) events.push_back(worst(i));
    EXPECT_EQ(encodeGameEvents(events).size(),
              k_header + k_game_events_per_datagram * k_max_game_event_wire_bytes);
    EXPECT_LE(worstBundleBytes(encodeGameEvents(events)), k_max_whole_payload_bytes);
    events.push_back(worst(k_game_events_per_datagram));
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

// Every message equals encodeGameEvents of its run, fits the bound and holds at least one event;
// the runs in order are the input, for several bounds and lengths.
TEST(GameEventBatchesTest, MessagesAreTheReferenceEncodingOfConsecutiveRunsWithinTheBound) {
    for (std::size_t const count :
         {std::size_t{0}, std::size_t{1}, std::size_t{37}, std::size_t{400}, std::size_t{1500}}) {
        std::vector<NetGameEvent> const events = variedEvents(count);
        for (std::size_t const bound : {k_header + k_max_game_event_wire_bytes, std::size_t{300},
                                        k_live_game_events_max_bytes, std::size_t{100'000}}) {
            std::vector<std::vector<std::byte>> const batches =
                encodeGameEventBatches(events, 42, bound);
            std::size_t next = 0;
            for (std::vector<std::byte> const& batch : batches) {
                EXPECT_LE(batch.size(), bound) << count << " events, bound " << bound;
                std::vector<NetGameEvent> const decoded = decodeGameEvents(batch);
                ASSERT_FALSE(decoded.empty());
                ASSERT_LE(next + decoded.size(), events.size());
                std::vector<NetGameEvent> const run(
                    events.begin() + static_cast<std::ptrdiff_t>(next),
                    events.begin() + static_cast<std::ptrdiff_t>(next + decoded.size()));
                EXPECT_EQ(batch, encodeGameEvents(run, 42)) << count << " events, bound " << bound;
                EXPECT_EQ(decodeGameEventsMapGeneration(batch), 42U);
                next += decoded.size();
            }
            EXPECT_EQ(next, events.size()) << count << " events, bound " << bound;
        }
    }
}

// A message closes only when the next event would not fit: adding the next run's first event to
// any message but the last breaks the bound or the event count.
TEST(GameEventBatchesTest, EveryMessageButTheLastIsFull) {
    std::vector<NetGameEvent> const events = variedEvents(3000);
    std::vector<std::vector<std::byte>> const batches =
        encodeGameEventBatches(events, 0, k_live_game_events_max_bytes);
    ASSERT_GE(batches.size(), 2U);
    std::size_t next = 0;
    for (std::size_t b = 0; b < batches.size(); ++b) {
        std::size_t const n = decodeGameEvents(batches[b]).size();
        if (b + 1 < batches.size()) {
            std::vector<NetGameEvent> const grown(
                events.begin() + static_cast<std::ptrdiff_t>(next),
                events.begin() + static_cast<std::ptrdiff_t>(next + n + 1));
            EXPECT_TRUE(grown.size() > k_max_game_events_per_message ||
                        encodeGameEvents(grown).size() > k_live_game_events_max_bytes)
                << "message " << b;
            EXPECT_GE(n, k_game_events_per_datagram) << "message " << b;
        }
        next += n;
    }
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
                                          30'000'000, 5'000'000,  INT64_MIN,  INT64_MAX,
                                          INT64_MIN,  -1,         INT64_MAX,  0};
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

TEST(GameEventsCodecTest, TheHeaderIsSixBytes) {
    EXPECT_EQ(k_game_events_max_header_bytes, 6U);
    EXPECT_EQ(encodeGameEvents({}).size(), k_game_events_max_header_bytes);
    EXPECT_EQ(encodeGameEvents({}, 0xFFFF'FFFFU).size(), k_game_events_max_header_bytes);
}

// All-zero events at tick 0: every varint one byte, so each kind's size is its documented field
// list -- kind, tick, owner, then fire/bounce id, weapon, 3 + 3; explosion/despawn id, weapon, 3;
// attach id, agent, 3; melee swing 3.
TEST(GameEventsCodecTest, EachKindWritesOnlyItsDocumentedFields) {
    auto const size_of = [](NetEventKind kind) {
        NetGameEvent e;
        e.kind = kind;
        return encodeGameEvents({e}).size() - k_game_events_max_header_bytes;
    };
    EXPECT_EQ(size_of(NetEventKind::k_fire), 3U + 1 + 1 + 3 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_bounce), 3U + 1 + 1 + 3 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_explosion), 3U + 1 + 1 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_despawn), 3U + 1 + 1 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_attach), 3U + 1 + 1 + 3);
    EXPECT_EQ(size_of(NetEventKind::k_melee_swing), 3U + 3);
}

// A worst-case event of each kind (every varint 10 bytes): fire and bounce take exactly
// k_max_game_event_wire_bytes, the others less.
TEST(GameEventsCodecTest, OnlyFireAndBounceReachTheWorstCaseSize) {
    for (NetEventKind const kind : k_kinds) {
        NetGameEvent e = worstCaseFire();
        e.kind = kind;
        e.attached_agent = UINT64_MAX;
        e.attach_offset = Vec3<ExactLength>{INT64_MIN * mm, INT64_MIN * mm, INT64_MIN * mm};
        NetGameEvent first;  // tick 0, so e's tick difference is INT64_MIN
        first.kind = NetEventKind::k_melee_swing;
        std::size_t const first_size = encodeGameEvents({first}).size();
        std::size_t const size = encodeGameEvents({first, e}).size() - first_size;
        if (kind == NetEventKind::k_fire || kind == NetEventKind::k_bounce) {
            EXPECT_EQ(size, k_max_game_event_wire_bytes) << static_cast<int>(kind);
        } else {
            EXPECT_LT(size, k_max_game_event_wire_bytes) << static_cast<int>(kind);
        }
    }
}

// Typical events (components just inside +-2^20, owner and attached agent 127, id count
// 2^14 - 1, tick equal to the previous event's): with the documented layout and LEB128, every
// component takes 3 bytes, the id 2 and the other varints 1 -- fire and bounce at most 24 bytes,
// explosion, despawn and attach at most 15, a melee swing at most 12.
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
            std::size_t const size = encodeGameEvents({e}).size() - k_game_events_max_header_bytes;
            std::size_t const limit =
                (kind == NetEventKind::k_fire || kind == NetEventKind::k_bounce) ? 24U
                : kind == NetEventKind::k_melee_swing                            ? 12U
                                                                                 : 15U;
            EXPECT_LE(size, limit) << static_cast<int>(kind) << " sign " << sign;
        }
    }
}

TEST(GameEventsCodecTest, DecodeRejectsAWrongTagAndEveryTruncationOfAMixedBatch) {
    std::vector<NetGameEvent> in;
    for (NetEventKind const kind : k_kinds) in.push_back(fullEvent(kind, true));
    std::vector<std::byte> const dg = encodeGameEvents(in);
    std::vector<std::byte> wrong = dg;
    wrong[0] = static_cast<std::byte>(MessageType::k_agent_loadouts);
    EXPECT_THROW((void)decodeGameEvents(wrong), std::runtime_error);
    for (std::size_t n = 0; n < dg.size(); ++n) {
        std::vector<std::byte> const cut(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeGameEvents(cut), std::runtime_error) << n << " bytes";
    }
}

// The owner varint follows the kind byte and the one-byte tick difference of a tick-0 event.
std::vector<std::byte> withOwnerVarint(std::vector<std::byte> const& varint) {
    NetGameEvent e;
    e.kind = NetEventKind::k_melee_swing;
    std::vector<std::byte> dg = encodeGameEvents({e});
    std::size_t const owner_at = k_header + 2;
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
    std::vector<std::byte> dg = encodeGameEvents({eventOf(NetEventKind::k_melee_swing, 3)});
    EXPECT_EQ(dg[k_header + k_kind_at], std::byte{5});
    EXPECT_EQ(decodeGameEvents(dg).at(0).kind, NetEventKind::k_melee_swing);
    dg[k_header + k_kind_at] = std::byte{6};
    EXPECT_THROW((void)decodeGameEvents(dg), std::runtime_error);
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
