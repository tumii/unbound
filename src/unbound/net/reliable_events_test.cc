#include "src/unbound/net/reliable_events.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/events.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "unbound/common/weapon/projectile_type.hpp"

namespace unbound {
namespace {

// --- Serialization round-trip ---

TEST(ReliableEventsTest, EncodeDecodeRoundTripAllKinds) {
    std::vector<std::pair<std::uint64_t, NetGameEvent>> batch;

    // Fire event (velocity meaningful).
    NetGameEvent fire;
    fire.kind = NetEventKind::k_fire;
    fire.tick = tickFromNanos(100'000'000);
    fire.owner = 42;
    fire.projectile_id = 7;
    fire.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    fire.position = Vec3Point<ExactLength>{100 * mm, 200 * mm, 300 * mm};
    fire.velocity = Vec3<ExactSpeed>{1000 * (mm / s), -500 * (mm / s), 250 * (mm / s)};
    batch.emplace_back(1, fire);

    // Explosion event.
    NetGameEvent explosion;
    explosion.kind = NetEventKind::k_explosion;
    explosion.tick = tickFromNanos(200'000'000);
    explosion.owner = 42;
    explosion.projectile_id = 7;
    explosion.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    explosion.position = Vec3Point<ExactLength>{400 * mm, 500 * mm, 600 * mm};
    explosion.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    batch.emplace_back(2, explosion);

    // Despawn event.
    NetGameEvent despawn;
    despawn.kind = NetEventKind::k_despawn;
    despawn.tick = tickFromNanos(300'000'000);
    despawn.owner = 99;
    despawn.projectile_id = 15;
    despawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    despawn.position = Vec3Point<ExactLength>{700 * mm, 800 * mm, 900 * mm};
    despawn.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    batch.emplace_back(3, despawn);

    std::vector<std::byte> const encoded = encodeEvents(batch);
    auto const decoded = decodeEvents(encoded);

    ASSERT_EQ(decoded.size(), 3U);

    // Fire.
    EXPECT_EQ(decoded[0].first, 1U);
    EXPECT_EQ(decoded[0].second.kind, NetEventKind::k_fire);
    EXPECT_EQ(toNanos(decoded[0].second.tick), 100'000'000);
    EXPECT_EQ(decoded[0].second.owner, 42U);
    EXPECT_EQ(decoded[0].second.projectile_id, 7U);
    EXPECT_EQ(weapon::projectile(decoded[0].second.weapon), weapon::ProjectileType::k_disc);
    EXPECT_EQ(toMillimeters(decoded[0].second.position.x), 100);
    EXPECT_EQ(toMillimeters(decoded[0].second.position.y), 200);
    EXPECT_EQ(toMillimeters(decoded[0].second.position.z), 300);
    EXPECT_EQ(decoded[0].second.velocity.x.numerical_value_in(mm / s), 1000);
    EXPECT_EQ(decoded[0].second.velocity.y.numerical_value_in(mm / s), -500);
    EXPECT_EQ(decoded[0].second.velocity.z.numerical_value_in(mm / s), 250);

    // Explosion.
    EXPECT_EQ(decoded[1].first, 2U);
    EXPECT_EQ(decoded[1].second.kind, NetEventKind::k_explosion);
    EXPECT_EQ(toNanos(decoded[1].second.tick), 200'000'000);
    EXPECT_EQ(decoded[1].second.weapon, explosion.weapon);

    // Despawn.
    EXPECT_EQ(decoded[2].first, 3U);
    EXPECT_EQ(decoded[2].second.kind, NetEventKind::k_despawn);
    EXPECT_EQ(weapon::projectile(decoded[2].second.weapon), weapon::ProjectileType::k_bullet_light);
    EXPECT_EQ(toMillimeters(decoded[2].second.position.x), 700);
}

// PLAN-weapon-behavior-everywhere: attached_agent/attach_offset are encoded for every kind and
// decoded as sent.
TEST(ReliableEventsTest, AttachFieldsRoundTripForEveryKind) {
    std::vector<std::pair<std::uint64_t, NetGameEvent>> batch;
    std::uint64_t seq = 1;
    for (NetEventKind kind : {NetEventKind::k_fire, NetEventKind::k_explosion,
                              NetEventKind::k_despawn, NetEventKind::k_attach}) {
        NetGameEvent e;
        e.kind = kind;
        e.tick = tickFromNanos(static_cast<std::int64_t>(seq) * 10'000'000);
        e.owner = 3;
        e.projectile_id = 100 + seq;
        e.weapon = kind == NetEventKind::k_attach ? weapon::WeaponType::k_none
                                                  : weapon::WeaponType::k_impaler_ex_s;
        e.attached_agent = 40 + seq;
        e.attach_offset =
            Vec3<ExactLength>{static_cast<std::int64_t>(seq) * 11 * mm, -250 * mm, 900 * mm};
        batch.emplace_back(seq++, e);
    }

    auto const decoded = decodeEvents(encodeEvents(batch));
    ASSERT_EQ(decoded.size(), batch.size());
    for (std::size_t i = 0; i < batch.size(); ++i) {
        NetGameEvent const& sent = batch[i].second;
        NetGameEvent const& got = decoded[i].second;
        EXPECT_EQ(got.kind, sent.kind) << i;
        EXPECT_EQ(got.projectile_id, sent.projectile_id) << i;
        EXPECT_EQ(got.weapon, sent.weapon) << i;
        EXPECT_EQ(got.attached_agent, sent.attached_agent) << i;
        EXPECT_EQ(toMillimeters(got.attach_offset.x), toMillimeters(sent.attach_offset.x)) << i;
        EXPECT_EQ(toMillimeters(got.attach_offset.y), toMillimeters(sent.attach_offset.y)) << i;
        EXPECT_EQ(toMillimeters(got.attach_offset.z), toMillimeters(sent.attach_offset.z)) << i;
    }
}

TEST(ReliableEventsTest, AttachOffsetBeyondTheWireBoundIsRejected) {
    NetGameEvent e;
    e.kind = NetEventKind::k_attach;
    e.attach_offset = Vec3<ExactLength>{k_max_wire_attach_offset_mm * mm, 0 * mm, 0 * mm};
    EXPECT_EQ(decodeEvents(encodeEvents({{1, e}})).size(), 1u) << "the bound itself is legal";

    for (int axis = 0; axis < 3; ++axis) {
        NetGameEvent bad = e;
        bad.attach_offset = Vec3<ExactLength>{};
        ExactLength const over = (k_max_wire_attach_offset_mm + 1) * mm;
        (axis == 0   ? bad.attach_offset.x
         : axis == 1 ? bad.attach_offset.y
                     : bad.attach_offset.z) = axis == 1 ? -over : over;
        EXPECT_TRUE(decodeEvents(encodeEvents({{1, bad}})).empty()) << "axis " << axis;
    }
}

TEST(ReliableEventsTest, DecodeRejectsAKindBytePastAttach) {
    NetGameEvent e;
    e.kind = static_cast<NetEventKind>(static_cast<std::uint8_t>(NetEventKind::k_attach) + 1);
    EXPECT_TRUE(decodeEvents(encodeEvents({{1, e}})).empty());
}

TEST(ReliableEventsTest, ToNetEventsCarriesAnAttachEvent) {
    WorldStepEvents events;
    AttachEvent a;
    a.tick = tickFromNanos(50'000'000);
    a.owner = 3;
    a.projectile_id = 12;
    a.agent_id = 8;
    a.offset = Vec3<ExactLength>{10 * mm, 20 * mm, 900 * mm};
    events.attaches.push_back(a);

    std::vector<NetGameEvent> const net = toNetEvents(events);
    ASSERT_EQ(net.size(), 1u);
    EXPECT_EQ(net[0].kind, NetEventKind::k_attach);
    EXPECT_EQ(toNanos(net[0].tick), 50'000'000);
    EXPECT_EQ(net[0].owner, 3u);
    EXPECT_EQ(net[0].projectile_id, 12u);
    EXPECT_EQ(net[0].attached_agent, 8u);
    EXPECT_EQ(net[0].weapon, weapon::WeaponType::k_none);
    EXPECT_EQ(toMillimeters(net[0].attach_offset.z), 900);
}

TEST(ReliableEventsTest, DecodeEmptyPayload) {
    auto const decoded = decodeEvents({});
    EXPECT_TRUE(decoded.empty());
}

TEST(ReliableEventsTest, DecodeTruncatedPayload) {
    // A valid header saying 1 event but no event bytes.
    std::vector<std::byte> bad = {std::byte{1}, std::byte{0}};
    auto const decoded = decodeEvents(bad);
    EXPECT_TRUE(decoded.empty());
}

TEST(ReliableEventsTest, EncodeDecodeEventAck) {
    std::uint64_t const seq = 12345;
    auto const encoded = encodeEventAck(seq);
    EXPECT_EQ(decodeEventAck(encoded), seq);
}

// An ack is a COMPLETE datagram: the server routes it by its leading type
// byte, so an untagged one is dispatched by the low byte of its own seq and
// never reaches ReliableEventSender::onAck (playtest 2026-08-10). Two seqs
// whose low byte is itself a valid MessageType -- the case that made the old
// bug intermittent instead of obvious.
TEST(ReliableEventsTest, EventAckIsARoutableDatagram) {
    for (std::uint64_t const seq : {1ULL, 20ULL, 30ULL, 12345ULL}) {
        auto const encoded = encodeEventAck(seq);
        EXPECT_EQ(messageType(encoded), MessageType::k_event_ack);
        EXPECT_EQ(decodeEventAck(encoded), seq);
    }
}

TEST(ReliableEventsTest, DecodeEventAckEmpty) { EXPECT_EQ(decodeEventAck({}), 0U); }

// Bytes any peer can send: a wrong-type or truncated datagram acks nothing.
TEST(ReliableEventsTest, DecodeEventAckRejectsForeignDatagrams) {
    EXPECT_EQ(decodeEventAck({std::byte{static_cast<std::uint8_t>(MessageType::k_hello)}}), 0U);
    EXPECT_EQ(decodeEventAck({std::byte{static_cast<std::uint8_t>(MessageType::k_event_ack)},
                              std::byte{1}, std::byte{2}}),
              0U);
}

// --- toNetEvents ---

TEST(ReliableEventsTest, ToNetEventsConversion) {
    WorldStepEvents events;

    FireEvent f;
    f.tick = tickFromNanos(10'000'000);
    f.owner = 1;
    f.projectile_id = 10;
    f.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    f.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm};
    f.velocity = Vec3<ExactSpeed>{5000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    events.fires.push_back(f);

    ExplosionEvent e;
    e.tick = tickFromNanos(20'000'000);
    e.owner = 2;
    e.projectile_id = 20;
    e.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    e.position = Vec3Point<ExactLength>{200 * mm, 0 * mm, 0 * mm};
    events.explosions.push_back(e);

    DespawnEvent d;
    d.tick = tickFromNanos(30'000'000);
    d.owner = 3;
    d.projectile_id = 30;
    d.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    d.position = Vec3Point<ExactLength>{300 * mm, 0 * mm, 0 * mm};
    events.despawns.push_back(d);

    auto const net = toNetEvents(events);
    ASSERT_EQ(net.size(), 3U);
    EXPECT_EQ(net[0].kind, NetEventKind::k_fire);
    EXPECT_EQ(net[0].owner, 1U);
    EXPECT_EQ(net[0].velocity.x.numerical_value_in(mm / s), 5000);
    EXPECT_EQ(net[1].kind, NetEventKind::k_explosion);
    EXPECT_EQ(net[1].owner, 2U);
    EXPECT_EQ(net[1].weapon, e.weapon);
    EXPECT_EQ(net[2].kind, NetEventKind::k_despawn);
    EXPECT_EQ(net[2].owner, 3U);
}

// --- ReliableEventSender ---

TEST(ReliableEventsTest, SenderSeqAssignment) {
    ReliableEventSender sender;
    EXPECT_EQ(sender.nextSeq(), 1U);

    NetGameEvent ev;
    ev.kind = NetEventKind::k_fire;
    sender.push(ev);
    sender.push(ev);
    EXPECT_EQ(sender.nextSeq(), 3U);

    auto const batch = sender.unacked();
    ASSERT_EQ(batch.size(), 2U);
    EXPECT_EQ(batch[0].first, 1U);
    EXPECT_EQ(batch[1].first, 2U);
}

TEST(ReliableEventsTest, SenderOnAckTrimsRing) {
    ReliableEventSender sender;
    NetGameEvent ev;
    for (int i = 0; i < 5; ++i) sender.push(ev);
    ASSERT_EQ(sender.unacked().size(), 5U);

    sender.onAck(3);
    auto const remaining = sender.unacked();
    ASSERT_EQ(remaining.size(), 2U);
    EXPECT_EQ(remaining[0].first, 4U);
    EXPECT_EQ(remaining[1].first, 5U);
}

TEST(ReliableEventsTest, SenderResetClearsRingAndSeq) {
    ReliableEventSender sender;
    NetGameEvent ev;
    sender.push(ev);
    sender.push(ev);
    ASSERT_EQ(sender.nextSeq(), 3U);
    ASSERT_EQ(sender.unacked().size(), 2U);

    sender.reset();
    EXPECT_EQ(sender.nextSeq(), 1U);
    EXPECT_TRUE(sender.unacked().empty());

    // New events start from seq 1 again.
    sender.push(ev);
    EXPECT_EQ(sender.unacked().size(), 1U);
    EXPECT_EQ(sender.unacked()[0].first, 1U);
}

TEST(ReliableEventsTest, SenderUnackedMaxEvents) {
    ReliableEventSender sender;
    NetGameEvent ev;
    for (int i = 0; i < 10; ++i) sender.push(ev);
    EXPECT_EQ(sender.unacked(3).size(), 3U);
    EXPECT_EQ(sender.unacked(100).size(), 10U);
}

TEST(ReliableEventsTest, SenderPushStepEvents) {
    WorldStepEvents events;
    FireEvent f;
    f.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    events.fires.push_back(f);
    DespawnEvent d;
    events.despawns.push_back(d);

    ReliableEventSender sender;
    sender.pushStepEvents(events);
    EXPECT_EQ(sender.unacked().size(), 2U);
    EXPECT_EQ(sender.unacked()[0].second.kind, NetEventKind::k_fire);
    EXPECT_EQ(sender.unacked()[1].second.kind, NetEventKind::k_despawn);
}

// --- ReliableEventReceiver ---

TEST(ReliableEventsTest, ReceiverContiguousDelivery) {
    ReliableEventReceiver receiver;
    EXPECT_EQ(receiver.ackSeq(), 0U);

    // Feed seq 1, 2, 3 in order.
    std::vector<std::pair<std::uint64_t, NetGameEvent>> batch;
    NetGameEvent ev;
    batch.emplace_back(1, ev);
    batch.emplace_back(2, ev);
    batch.emplace_back(3, ev);

    auto delivered = receiver.ingest(batch);
    EXPECT_EQ(delivered.size(), 3U);
    EXPECT_EQ(receiver.ackSeq(), 3U);
}

TEST(ReliableEventsTest, ReceiverDeduplicate) {
    ReliableEventReceiver receiver;
    NetGameEvent ev;

    // Deliver seq 1.
    auto d1 = receiver.ingest({{1, ev}});
    EXPECT_EQ(d1.size(), 1U);
    EXPECT_EQ(receiver.ackSeq(), 1U);

    // Re-send seq 1 -- must be ignored.
    auto d2 = receiver.ingest({{1, ev}});
    EXPECT_TRUE(d2.empty());
    EXPECT_EQ(receiver.ackSeq(), 1U);
}

TEST(ReliableEventsTest, ReceiverOutOfOrderBuffering) {
    ReliableEventReceiver receiver;
    NetGameEvent ev;

    // Feed seq 3 first -- can't deliver, buffered.
    auto d1 = receiver.ingest({{3, ev}});
    EXPECT_TRUE(d1.empty());
    EXPECT_EQ(receiver.ackSeq(), 0U);

    // Feed seq 1 -- delivers just 1.
    auto d2 = receiver.ingest({{1, ev}});
    EXPECT_EQ(d2.size(), 1U);
    EXPECT_EQ(receiver.ackSeq(), 1U);

    // Feed seq 2 -- now 2 and 3 (buffered) become deliverable.
    auto d3 = receiver.ingest({{2, ev}});
    EXPECT_EQ(d3.size(), 2U);
    EXPECT_EQ(receiver.ackSeq(), 3U);
}

TEST(ReliableEventsTest, ReceiverDuplicatesInBatch) {
    ReliableEventReceiver receiver;
    NetGameEvent ev;

    // Same seq twice in one batch -- should still deliver exactly once.
    auto delivered = receiver.ingest({{1, ev}, {1, ev}, {2, ev}});
    EXPECT_EQ(delivered.size(), 2U);
    EXPECT_EQ(receiver.ackSeq(), 2U);
}

// --- End-to-end reliability proof ---

// Simulates lossy delivery: the server pushes events through a
// ReliableEventSender, builds batches each "cadence", and each batch is
// either delivered or dropped (deterministic pattern). The client ingests
// via ReliableEventReceiver and acks. Asserts every event delivered exactly
// once, in seq order.
TEST(ReliableEventsTest, EndToEndReliabilityUnderLoss) {
    constexpr int k_total_events = 50;
    constexpr int k_cadence = 3;  // send batch every 3 ticks

    ReliableEventSender sender;
    ReliableEventReceiver receiver;

    // Push all events into the sender (one per "tick").
    for (int i = 0; i < k_total_events; ++i) {
        NetGameEvent ev;
        ev.kind = NetEventKind::k_fire;
        ev.owner = static_cast<std::uint64_t>(i);
        ev.tick = tickFromNanos(static_cast<std::int64_t>(i) * 10'000'000);
        sender.push(ev);
    }

    std::vector<std::uint64_t> delivered_owners;
    std::set<std::uint64_t> delivered_seqs;

    // Simulate 200 cadence ticks -- enough rounds for full delivery under 50% loss.
    for (int tick = 0; tick < 200; ++tick) {
        if (tick % k_cadence != 0) continue;

        auto batch = sender.unacked(512);
        if (batch.empty()) break;

        // Simulate 50% packet loss (deterministic: drop odd ticks).
        bool const dropped = (tick / k_cadence) % 2 == 1;
        if (!dropped) {
            // Encode -> decode to also exercise the wire path.
            auto const encoded = encodeEvents(batch);
            auto const decoded = decodeEvents(encoded);
            auto newly_delivered = receiver.ingest(decoded);
            for (auto& ev : newly_delivered) {
                // Assert no duplicates.
                ASSERT_TRUE(delivered_seqs.insert(delivered_owners.size() + 1).second)
                    << "Duplicate delivery at seq " << delivered_owners.size() + 1;
                delivered_owners.push_back(ev.owner);
            }
            sender.onAck(receiver.ackSeq());
        }
    }

    // ALL events must have been delivered.
    ASSERT_EQ(delivered_owners.size(), static_cast<std::size_t>(k_total_events))
        << "Not all events delivered under loss";

    // Must be in seq order (which maps to owner 0..49).
    for (int i = 0; i < k_total_events; ++i) {
        EXPECT_EQ(delivered_owners[i], static_cast<std::uint64_t>(i))
            << "Out-of-order delivery at index " << i;
    }
}

// Reorder test: batches arrive in reversed order. The receiver must still
// deliver in seq order.
TEST(ReliableEventsTest, EndToEndReliabilityUnderReorder) {
    ReliableEventSender sender;
    ReliableEventReceiver receiver;

    // Push 10 events.
    for (int i = 0; i < 10; ++i) {
        NetGameEvent ev;
        ev.kind = NetEventKind::k_explosion;
        ev.owner = static_cast<std::uint64_t>(i);
        sender.push(ev);
    }

    // Build one big batch, reverse it, then feed in two halves.
    auto all = sender.unacked();
    // Reverse the order to simulate network reordering.
    std::reverse(all.begin(), all.end());

    // Feed first half (high seqs first).
    std::vector<std::pair<std::uint64_t, NetGameEvent>> half1(all.begin(), all.begin() + 5);
    auto d1 = receiver.ingest(half1);
    // Can't deliver anything contiguously from 0 -- these are seqs 6-10.
    EXPECT_TRUE(d1.empty());
    EXPECT_EQ(receiver.ackSeq(), 0U);

    // Feed second half (seqs 1-5, reversed).
    std::vector<std::pair<std::uint64_t, NetGameEvent>> half2(all.begin() + 5, all.end());
    auto d2 = receiver.ingest(half2);
    // Now 1-10 are all available -- should deliver all 10.
    EXPECT_EQ(d2.size(), 10U);
    EXPECT_EQ(receiver.ackSeq(), 10U);

    // Verify order: owner 0..9 in sequence.
    for (std::size_t i = 0; i < d2.size(); ++i) {
        EXPECT_EQ(d2[i].owner, static_cast<std::uint64_t>(i));
    }
}

}  // namespace
}  // namespace unbound
