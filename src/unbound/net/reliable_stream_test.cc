/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <map>
#include <numeric>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_ack.hpp"
#include "src/unbound/net/reliable_bundle.hpp"

namespace unbound {
namespace {

// Payloads are opaque to the stream, so the tests carry a real inner message
// (a hit confirm) whose target doubles as the payload's ordinal.
std::vector<std::byte> payload(std::uint64_t ordinal) {
    return encodeHitConfirm(HitConfirmData{ordinal, false});
}

std::uint64_t ordinalOf(std::vector<std::byte> const& inner) {
    return decodeHitConfirm(inner).target_agent;
}

// A bundle of epoch 0 carrying `ack` and `entries`.
std::vector<std::byte> bundleOf(std::uint64_t ack, std::vector<ReliableEntry> entries = {}) {
    return encodeReliableBundle(
        ReliableBundle{.epoch = 0, .ack = ack, .entries = std::move(entries)});
}

// A bundle carrying only the cumulative ack `ack`.
std::vector<std::byte> ackBundle(std::uint64_t ack) { return bundleOf(ack); }

// A bundle (ack 0) carrying one whole payload at `seq`.
std::vector<std::byte> entryBundle(std::uint64_t seq, std::vector<std::byte> bytes) {
    return bundleOf(0, {ReliableEntry{.seq = seq, .more = false, .bytes = std::move(bytes)}});
}

// Every entry of the bundles in `wire` as a bundle of its own carrying its bundle's ack unit, in
// wire order, so a test can deliver, reorder or drop single copies.
std::vector<std::vector<std::byte>> perEntry(std::vector<std::vector<std::byte>> const& wire) {
    std::vector<std::vector<std::byte>> out;
    for (std::vector<std::byte> const& dg : wire) {
        ReliableBundle const bundle = decodeReliableBundle(dg);
        for (ReliableEntry const& entry : bundle.entries)
            out.push_back(
                encodeReliableBundle(ReliableBundle{.epoch = bundle.epoch,
                                                    .ack = bundle.ack,
                                                    .entries = {entry},
                                                    .received_mask = bundle.received_mask}));
    }
    return out;
}

// The seqs of the entries in the bundles of `wire`, in wire order.
std::vector<std::uint64_t> entrySeqs(std::vector<std::vector<std::byte>> const& wire) {
    std::vector<std::uint64_t> seqs;
    for (std::vector<std::byte> const& dg : wire) {
        for (ReliableEntry const& entry : decodeReliableBundle(dg).entries)
            seqs.push_back(entry.seq);
    }
    return seqs;
}

// The bundles in `wire` that carry no entry (bare acks).
std::size_t entrylessCount(std::vector<std::vector<std::byte>> const& wire) {
    std::size_t bare = 0;
    for (std::vector<std::byte> const& dg : wire) {
        if (decodeReliableBundle(dg).entries.empty()) ++bare;
    }
    return bare;
}

// One endpoint under test: its stream, its Channel, and everything it has been
// handed by the stream in delivery order.
struct Endpoint {
    ReliableStream stream;
    Channel* link = nullptr;
    std::vector<std::uint64_t> delivered;
};

// One tick for one endpoint: drain the link through the stream, then put the
// stream's outgoing bundles (first sends, resends, ack) back on the link.
void pumpEndpoint(Endpoint& endpoint, std::int64_t now_ticks) {
    std::vector<std::vector<std::byte>> datagrams;
    for (auto& [from, raw] : endpoint.link->receive()) {
        endpoint.stream.unwrap(std::move(raw), &datagrams);
    }
    for (std::vector<std::byte> const& inner : datagrams) {
        endpoint.delivered.push_back(ordinalOf(inner));
    }
    for (std::vector<std::byte>& out : endpoint.stream.drainOutgoing(now_ticks)) {
        endpoint.link->send(std::move(out));
    }
}

// The expected result of sending ordinals [1, count]: every one, exactly once,
// in send order.
std::vector<std::uint64_t> ordinalsUpTo(std::uint64_t count) {
    std::vector<std::uint64_t> expected;
    for (std::uint64_t i = 1; i <= count; ++i) expected.push_back(i);
    return expected;
}

// --- Sender/receiver mechanics, no transport ---

TEST(ReliableStreamTest, DeliversInOrderAndRetiresOnAck) {
    ReliableStream sender;
    ReliableStream receiver;
    sender.send(payload(1));
    sender.send(payload(2));
    EXPECT_EQ(sender.unackedCount(), 2U);

    std::vector<std::vector<std::byte>> const wire = perEntry(sender.drainOutgoing(0));
    ASSERT_EQ(wire.size(), 2U);

    auto const first = receiver.onBundle(wire[0]);
    ASSERT_EQ(first.size(), 1U);
    EXPECT_EQ(ordinalOf(first[0]), 1U);
    auto const second = receiver.onBundle(wire[1]);
    ASSERT_EQ(second.size(), 1U);
    EXPECT_EQ(ordinalOf(second[0]), 2U);
    EXPECT_EQ(receiver.deliveredSeq(), 2U);

    // The ack the receiver owes retires the whole outbox.
    std::vector<std::vector<std::byte>> const acks = receiver.drainOutgoing(0);
    ASSERT_EQ(acks.size(), 1U);
    (void)sender.onBundle(acks[0]);
    EXPECT_EQ(sender.unackedCount(), 0U);
}

// A gap holds everything behind it; filling the gap releases the run at once.
TEST(ReliableStreamTest, ReorderedArrivalsAreBufferedUntilTheGapFills) {
    ReliableStream sender;
    ReliableStream receiver;
    for (std::uint64_t i = 1; i <= 3; ++i) sender.send(payload(i));
    std::vector<std::vector<std::byte>> const wire = perEntry(sender.drainOutgoing(0));
    ASSERT_EQ(wire.size(), 3U);

    EXPECT_TRUE(receiver.onBundle(wire[2]).empty());  // seq 3 first: nothing yet
    EXPECT_TRUE(receiver.onBundle(wire[1]).empty());  // seq 2: still waiting on 1
    auto const released = receiver.onBundle(wire[0]);
    ASSERT_EQ(released.size(), 3U);
    EXPECT_EQ(ordinalOf(released[0]), 1U);
    EXPECT_EQ(ordinalOf(released[1]), 2U);
    EXPECT_EQ(ordinalOf(released[2]), 3U);
}

TEST(ReliableStreamTest, DuplicatesDeliverOnceAndStillProvokeAnAck) {
    ReliableStream sender;
    ReliableStream receiver;
    sender.send(payload(7));
    std::vector<std::vector<std::byte>> const wire = sender.drainOutgoing(0);
    ASSERT_EQ(wire.size(), 1U);

    EXPECT_EQ(receiver.onBundle(wire[0]).size(), 1U);
    (void)receiver.drainOutgoing(0);                  // the first ack goes out
    EXPECT_TRUE(receiver.onBundle(wire[0]).empty());  // the duplicate delivers nothing
    // ...but must still be acked, or a lost ack would never heal.
    std::vector<std::vector<std::byte>> const acks = receiver.drainOutgoing(1);
    ASSERT_EQ(acks.size(), 1U);
    EXPECT_EQ(decodeReliableBundle(acks[0]).ack, 1U);
}

// Cheap pass-through: with nothing lost, a payload goes out exactly once and
// the stream falls silent -- no resend traffic on a lossless transport.
TEST(ReliableStreamTest, SendsOncePerPayloadWhenNothingIsLost) {
    ReliableStream sender;
    ReliableStream receiver;
    sender.send(payload(1));
    std::vector<std::vector<std::byte>> const wire = sender.drainOutgoing(0);
    ASSERT_EQ(wire.size(), 1U);
    (void)receiver.onBundle(wire[0]);
    (void)sender.onBundle(receiver.drainOutgoing(0)[0]);

    // Far past the resend interval, with nothing unacked: nothing to say.
    EXPECT_TRUE(sender.drainOutgoing(10'000).empty());
    EXPECT_TRUE(receiver.drainOutgoing(10'000).empty());
}

// Non-reliable datagrams pass through unwrap untouched, so one dispatch path
// serves both kinds of traffic.
TEST(ReliableStreamTest, UnwrapPassesUnreliableDatagramsThrough) {
    ReliableStream stream;
    std::vector<std::vector<std::byte>> out;
    stream.unwrap(encodeHello(), &out);
    ASSERT_EQ(out.size(), 1U);
    EXPECT_EQ(messageType(out[0]), MessageType::k_hello);
    EXPECT_EQ(stream.deliveredSeq(), 0U);
}

// --- Over a lossy, reordering transport ---

// THE property: a link dropping 30% of datagrams (with latency + jitter, so
// arrivals also reorder) still delivers every reliable payload exactly once,
// in send order.
TEST(ReliableStreamTest, ThirtyPercentLossDeliversEveryPayloadExactlyOnceInOrder) {
    constexpr std::uint64_t k_payloads = 200;
    LoopbackLink link(LinkConditions{/*latency_ticks=*/2, /*jitter_ticks=*/3,
                                     /*drop_probability=*/0.3, /*seed=*/0xC0FFEEULL});
    // A timeout pinned near the link's round trip, so the test converges in a
    // bounded number of ticks.
    ReliableStreamConfig const config{.initial_rto_ticks = 5,
                                      .min_rto_ticks = 5,
                                      .max_rto_ticks = 5,
                                      .max_resends_per_drain = 64};
    Endpoint server{ReliableStream(config), &link.server(), {}};
    Endpoint client{ReliableStream(config), &link.client(), {}};

    for (std::uint64_t i = 1; i <= k_payloads; ++i) server.stream.send(payload(i));

    for (std::int64_t t = 0; t < 4000 && client.delivered.size() < k_payloads; ++t) {
        pumpEndpoint(server, t);
        pumpEndpoint(client, t);
        link.advance();
    }

    EXPECT_EQ(client.delivered, ordinalsUpTo(k_payloads));
    // And the sender learns it is done: the acks retire the whole outbox.
    for (std::int64_t t = 4000; t < 4200 && server.stream.unackedCount() > 0; ++t) {
        pumpEndpoint(server, t);
        pumpEndpoint(client, t);
        link.advance();
    }
    EXPECT_EQ(server.stream.unackedCount(), 0U);
}

// The stream is symmetric: both endpoints send and receive at once over the
// same lossy link, each getting the other's payloads exactly once, in order.
TEST(ReliableStreamTest, BothDirectionsDeliverUnderLoss) {
    constexpr std::uint64_t k_payloads = 100;
    LoopbackLink link(LinkConditions{/*latency_ticks=*/1, /*jitter_ticks=*/4,
                                     /*drop_probability=*/0.3, /*seed=*/0x5EEDULL});
    ReliableStreamConfig const config{.initial_rto_ticks = 5,
                                      .min_rto_ticks = 5,
                                      .max_rto_ticks = 5,
                                      .max_resends_per_drain = 64};
    Endpoint server{ReliableStream(config), &link.server(), {}};
    Endpoint client{ReliableStream(config), &link.client(), {}};

    for (std::uint64_t i = 1; i <= k_payloads; ++i) {
        server.stream.send(payload(i));
        client.stream.send(payload(i));
    }

    for (std::int64_t t = 0;
         t < 4000 && (client.delivered.size() < k_payloads || server.delivered.size() < k_payloads);
         ++t) {
        pumpEndpoint(server, t);
        pumpEndpoint(client, t);
        link.advance();
    }

    EXPECT_EQ(client.delivered, ordinalsUpTo(k_payloads));
    EXPECT_EQ(server.delivered, ordinalsUpTo(k_payloads));
}

// Payloads queued mid-session (the real shape: one hit confirm at a time) also
// arrive complete and in order under loss.
TEST(ReliableStreamTest, PayloadsQueuedMidSessionSurviveLoss) {
    constexpr std::uint64_t k_payloads = 60;
    LoopbackLink link(LinkConditions{/*latency_ticks=*/2, /*jitter_ticks=*/2,
                                     /*drop_probability=*/0.3, /*seed=*/0xABCDEFULL});
    ReliableStreamConfig const config{.initial_rto_ticks = 5,
                                      .min_rto_ticks = 5,
                                      .max_rto_ticks = 5,
                                      .max_resends_per_drain = 64};
    Endpoint server{ReliableStream(config), &link.server(), {}};
    Endpoint client{ReliableStream(config), &link.client(), {}};

    std::uint64_t queued = 0;
    for (std::int64_t t = 0; t < 4000 && client.delivered.size() < k_payloads; ++t) {
        if (queued < k_payloads && t % 7 == 0) server.stream.send(payload(++queued));
        pumpEndpoint(server, t);
        pumpEndpoint(client, t);
        link.advance();
    }

    EXPECT_EQ(client.delivered, ordinalsUpTo(k_payloads));
}

// A full outbox refuses new payloads rather than dropping a minted seq: the
// receiver's in-order delivery must never stall on a seq that can't arrive.
TEST(ReliableStreamTest, FullOutboxRefusesNewPayloadsInsteadOfStallingTheStream) {
    ReliableStream sender(ReliableStreamConfig{
        .initial_rto_ticks = 20, .min_rto_ticks = 20, .max_rto_ticks = 20, .max_outbox = 2});
    ReliableStream receiver;
    sender.send(payload(1));
    sender.send(payload(2));
    sender.send(payload(3));  // refused
    EXPECT_EQ(sender.unackedCount(), 2U);

    std::vector<std::uint64_t> delivered;
    for (std::vector<std::byte> const& dg : sender.drainOutgoing(0)) {
        for (std::vector<std::byte> const& inner : receiver.onBundle(dg)) {
            delivered.push_back(ordinalOf(inner));
        }
    }
    EXPECT_EQ(delivered, (std::vector<std::uint64_t>{1, 2}));
}

// Every refusal of a full outbox is reported by send and counted.
TEST(ReliableStreamTest, FullOutboxRefusalIsReportedAndCounted) {
    ReliableStream sender(ReliableStreamConfig{.max_outbox = 2});
    EXPECT_TRUE(sender.send(payload(1)));
    EXPECT_TRUE(sender.send(payload(2)));
    EXPECT_EQ(sender.refusedSends(), 0U);
    EXPECT_FALSE(sender.send(payload(3)));
    EXPECT_FALSE(sender.send(payload(4)));
    EXPECT_EQ(sender.refusedSends(), 2U);
    EXPECT_EQ(sender.unackedCount(), 2U);
}

// An entry further ahead than the receive window is dropped unbuffered but still acked; one
// at the window's edge is held.
TEST(ReliableStreamTest, EntriesBeyondTheReceiveWindowAreNotBuffered) {
    ReliableStream receiver(ReliableStreamConfig{.receive_window = 8});
    EXPECT_TRUE(receiver.onBundle(entryBundle(9, payload(9))).empty());
    EXPECT_TRUE(receiver.onBundle(entryBundle(~std::uint64_t{0}, payload(1))).empty());
    EXPECT_EQ(receiver.reorderedCount(), 0U);
    std::vector<std::vector<std::byte>> const acks = receiver.drainOutgoing(0);
    ASSERT_EQ(acks.size(), 1U);
    EXPECT_EQ(decodeReliableBundle(acks[0]).ack, 0U);

    EXPECT_TRUE(receiver.onBundle(entryBundle(8, payload(8))).empty());
    EXPECT_EQ(receiver.reorderedCount(), 1U);
}

// The reorder buffer's bytes are capped; the next in-order entry is still taken past the cap,
// delivery goes on, and a dropped entry delivers when its resend arrives.
TEST(ReliableStreamTest, ReorderByteCapDropsGapFillersButNeverTheNextInOrder) {
    std::size_t const one = payload(1).size();
    ReliableStream receiver(ReliableStreamConfig{.max_reorder_bytes = 2 * one});
    EXPECT_TRUE(receiver.onBundle(entryBundle(3, payload(3))).empty());
    EXPECT_TRUE(receiver.onBundle(entryBundle(4, payload(4))).empty());
    EXPECT_TRUE(receiver.onBundle(entryBundle(5, payload(5))).empty());
    EXPECT_EQ(receiver.reorderedCount(), 2U);
    EXPECT_EQ(receiver.reorderedBytes(), 2 * one);

    EXPECT_EQ(receiver.onBundle(entryBundle(1, payload(1))).size(), 1U);
    std::vector<std::uint64_t> delivered;
    for (auto const& inner : receiver.onBundle(entryBundle(2, payload(2)))) {
        delivered.push_back(ordinalOf(inner));
    }
    EXPECT_EQ(delivered, (std::vector<std::uint64_t>{2, 3, 4}));
    EXPECT_EQ(receiver.reorderedBytes(), 0U);
    auto const resent = receiver.onBundle(entryBundle(5, payload(5)));
    ASSERT_EQ(resent.size(), 1U);
    EXPECT_EQ(ordinalOf(resent[0]), 5U);
}

// reset() puts both halves back to a fresh session, so a reconnecting peer
// neither inherits a backlog nor rejects the restarted sequence.
TEST(ReliableStreamTest, ResetClearsBothHalves) {
    ReliableStream sender;
    ReliableStream receiver;
    sender.send(payload(1));
    (void)receiver.onBundle(sender.drainOutgoing(0)[0]);
    EXPECT_EQ(receiver.deliveredSeq(), 1U);
    EXPECT_EQ(sender.unackedCount(), 1U);

    sender.reset();
    receiver.reset();
    EXPECT_EQ(sender.unackedCount(), 0U);
    EXPECT_EQ(receiver.deliveredSeq(), 0U);

    // The restarted sequence starts at 1 again and delivers.
    sender.send(payload(9));
    auto const delivered = receiver.onBundle(sender.drainOutgoing(0)[0]);
    ASSERT_EQ(delivered.size(), 1U);
    EXPECT_EQ(ordinalOf(delivered[0]), 9U);
}

// --- oldestUnackedFirstSent ---

TEST(ReliableStreamOldestTest, IsNulloptOnAFreshStreamAndWhileNothingWasDrained) {
    ReliableStream sender;
    EXPECT_FALSE(sender.oldestUnackedFirstSent().has_value());
    sender.send(payload(1));
    sender.send(payload(2));
    EXPECT_FALSE(sender.oldestUnackedFirstSent().has_value());
}

TEST(ReliableStreamOldestTest, IsTheFirstDrainsTickAndResendsDoNotMoveIt) {
    ReliableStream sender(
        ReliableStreamConfig{.initial_rto_ticks = 1, .min_rto_ticks = 1, .max_rto_ticks = 1});
    sender.send(payload(1));
    (void)sender.drainOutgoing(7);
    EXPECT_EQ(sender.oldestUnackedFirstSent(), std::optional<std::int64_t>{7});
    ASSERT_FALSE(sender.drainOutgoing(8).empty()) << "setup: the payload is resent";
    (void)sender.drainOutgoing(30);
    EXPECT_EQ(sender.oldestUnackedFirstSent(), std::optional<std::int64_t>{7});
}

TEST(ReliableStreamOldestTest, AdvancesToTheNextPayloadWhenAnAckRetiresTheFront) {
    ReliableStream sender;
    ReliableStream receiver;
    sender.send(payload(1));
    std::vector<std::vector<std::byte>> const first = sender.drainOutgoing(3);
    sender.send(payload(2));
    (void)sender.drainOutgoing(9);
    ASSERT_EQ(first.size(), 1U);
    ASSERT_EQ(receiver.onBundle(first[0]).size(), 1U);
    std::vector<std::vector<std::byte>> const acks = receiver.drainOutgoing(0);
    ASSERT_EQ(acks.size(), 1U);
    (void)sender.onBundle(acks[0]);
    EXPECT_EQ(sender.oldestUnackedFirstSent(), std::optional<std::int64_t>{9});
}

TEST(ReliableStreamOldestTest, IsNulloptOnceEverythingIsAckedAndAfterReset) {
    ReliableStream sender;
    ReliableStream receiver;
    sender.send(payload(1));
    for (std::vector<std::byte> const& dg : sender.drainOutgoing(2)) {
        (void)receiver.onBundle(dg);
    }
    for (std::vector<std::byte> const& ack : receiver.drainOutgoing(2)) (void)sender.onBundle(ack);
    EXPECT_FALSE(sender.oldestUnackedFirstSent().has_value());

    sender.send(payload(2));
    (void)sender.drainOutgoing(4);
    ASSERT_TRUE(sender.oldestUnackedFirstSent().has_value());
    sender.reset();
    EXPECT_FALSE(sender.oldestUnackedFirstSent().has_value());
}

// --- outboxRoom ---

TEST(ReliableStreamRoomTest, RoomFallsPerSendReachesZeroAtRefusalAndRisesOnAck) {
    ReliableStream sender(ReliableStreamConfig{.max_outbox = 4});
    ReliableStream receiver;
    EXPECT_EQ(sender.outboxRoom(), 4U);
    ASSERT_TRUE(sender.send(payload(1)));
    EXPECT_EQ(sender.outboxRoom(), 3U);
    for (std::uint64_t i = 2; i <= 4; ++i) ASSERT_TRUE(sender.send(payload(i)));
    EXPECT_EQ(sender.outboxRoom(), 0U);
    EXPECT_FALSE(sender.send(payload(5)));
    EXPECT_EQ(sender.outboxRoom(), 0U);

    std::vector<std::vector<std::byte>> const wire = perEntry(sender.drainOutgoing(0));
    ASSERT_EQ(wire.size(), 4U);
    (void)receiver.onBundle(wire[0]);
    (void)receiver.onBundle(wire[1]);
    for (std::vector<std::byte> const& ack : receiver.drainOutgoing(0)) (void)sender.onBundle(ack);
    EXPECT_EQ(sender.outboxRoom(), 2U);
}

// --- Resend cap ---

// A sender capped at 3 resends per drain, resending every tick, with 10 payloads whose first
// sends were all lost.
struct CappedSender {
    ReliableStream sender{ReliableStreamConfig{.initial_rto_ticks = 1,
                                               .min_rto_ticks = 1,
                                               .max_rto_ticks = 1,
                                               .max_resends_per_drain = 3}};
    ReliableStream receiver;
    std::vector<std::uint64_t> delivered;

    CappedSender() {
        for (std::uint64_t i = 1; i <= 10; ++i) sender.send(payload(i));
        (void)sender.drainOutgoing(0);  // every first send is lost
    }
    // Hands `wire` to the receiver, recording what it delivers, and returns how many entries
    // (payload copies) `wire` held.
    std::size_t deliver(std::vector<std::vector<std::byte>> const& wire) {
        std::size_t entries = 0;
        for (std::vector<std::byte> const& dg : wire) {
            entries += decodeReliableBundle(dg).entries.size();
            for (std::vector<std::byte> const& inner : receiver.onBundle(dg)) {
                delivered.push_back(ordinalOf(inner));
            }
        }
        return entries;
    }
    void ackBack() {
        for (std::vector<std::byte> const& ack : receiver.drainOutgoing(0)) {
            (void)sender.onBundle(ack);
        }
    }
};

TEST(ReliableStreamResendCapTest, OneDrainResendsOnlyTheCapOldestFirst) {
    CappedSender c;
    EXPECT_EQ(c.deliver(c.sender.drainOutgoing(1)), 3U);
    // In-order delivery of exactly 1..3 proves the resends were the three oldest seqs.
    EXPECT_EQ(c.delivered, ordinalsUpTo(3));
}

TEST(ReliableStreamResendCapTest, TheNextDrainResendsTheNextDueOnes) {
    CappedSender c;
    (void)c.deliver(c.sender.drainOutgoing(1));
    c.ackBack();
    EXPECT_EQ(c.deliver(c.sender.drainOutgoing(2)), 3U);
    EXPECT_EQ(c.delivered, ordinalsUpTo(6));
}

TEST(ReliableStreamResendCapTest, NewPayloadsGoOutAlongsideTheCappedResends) {
    CappedSender c;
    (void)c.deliver(c.sender.drainOutgoing(1));
    c.ackBack();
    for (std::uint64_t i = 11; i <= 13; ++i) c.sender.send(payload(i));
    EXPECT_EQ(c.deliver(c.sender.drainOutgoing(2)), 6U) << "3 capped resends plus 3 first sends";
}

TEST(ReliableStreamResendCapTest, TheAckGoesOutWithACappedDrain) {
    CappedSender c;
    // The capped side also receives: an entry from its peer makes an ack due.
    ReliableStream peer;
    peer.send(payload(99));
    for (std::vector<std::byte> const& dg : peer.drainOutgoing(0)) {
        (void)c.sender.onBundle(dg);
    }
    std::vector<std::vector<std::byte>> const wire = c.sender.drainOutgoing(1);
    EXPECT_EQ(entrylessCount(wire), 0U) << "the ack rides in the capped drain's bundles";
    for (std::vector<std::byte> const& dg : wire) EXPECT_EQ(decodeReliableBundle(dg).ack, 1U);
    EXPECT_EQ(c.deliver(wire), 3U);
    EXPECT_FALSE(c.sender.drainAck(1).has_value()) << "the drain cleared the owed ack";
}

TEST(ReliableStreamResendCapTest, ACappedStreamStillDeliversEverythingOnceInOrder) {
    CappedSender c;
    for (std::int64_t tick = 1; tick < 20 && c.sender.unackedCount() > 0; ++tick) {
        (void)c.deliver(c.sender.drainOutgoing(tick));
        c.ackBack();
    }
    EXPECT_EQ(c.delivered, ordinalsUpTo(10));
    EXPECT_EQ(c.sender.unackedCount(), 0U);
}

// --- Round-trip estimate (RFC 6298) ---

// Explicit knobs so no test leans on the defaults.
ReliableStreamConfig rttConfig() {
    return ReliableStreamConfig{.initial_rto_ticks = 20, .min_rto_ticks = 3, .max_rto_ticks = 100};
}

// The documented timeout of an estimate under `config`.
std::int64_t expectedRto(RttEstimate const& e, ReliableStreamConfig const& config) {
    double const raw =
        std::ceil(e.srtt_ticks + std::max(k_reliable_rto_granularity_ticks, 4.0 * e.rttvar_ticks));
    return std::clamp(static_cast<std::int64_t>(raw), config.min_rto_ticks, config.max_rto_ticks);
}

TEST(ReliableStreamRttTest, WithoutASampleThereIsNoEstimateAndTheTimeoutIsTheInitialOne) {
    ReliableStreamConfig const config = rttConfig();
    ReliableStream stream(config);
    EXPECT_FALSE(stream.rttEstimate().has_value());
    EXPECT_EQ(stream.rtoTicks(), config.initial_rto_ticks);
}

TEST(ReliableStreamRttTest, TheFirstSampleSetsSrttAndHalfItAsDeviation) {
    ReliableStreamConfig const config = rttConfig();
    ReliableStream stream(config);
    stream.addRttSample(10);
    ASSERT_TRUE(stream.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(stream.rttEstimate()->srtt_ticks, 10.0);
    EXPECT_DOUBLE_EQ(stream.rttEstimate()->rttvar_ticks, 5.0);
    EXPECT_EQ(stream.rtoTicks(), expectedRto(*stream.rttEstimate(), config));
}

// rttvar is updated from the old srtt, before srtt moves.
TEST(ReliableStreamRttTest, ASecondSampleUpdatesDeviationFromTheOldSrttThenSrtt) {
    ReliableStream stream(rttConfig());
    stream.addRttSample(10);
    stream.addRttSample(18);
    ASSERT_TRUE(stream.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(stream.rttEstimate()->rttvar_ticks, 0.75 * 5.0 + 0.25 * 8.0);
    EXPECT_DOUBLE_EQ(stream.rttEstimate()->srtt_ticks, 0.875 * 10.0 + 0.125 * 18.0);
}

TEST(ReliableStreamRttTest, EqualSamplesConvergeAndTheTimeoutSettlesAtSrttPlusGranularity) {
    ReliableStreamConfig const config = rttConfig();
    ReliableStream stream(config);
    constexpr std::int64_t k_r = 10;
    for (int i = 0; i < 50; ++i) stream.addRttSample(k_r);
    ASSERT_TRUE(stream.rttEstimate().has_value());
    EXPECT_NEAR(stream.rttEstimate()->srtt_ticks, static_cast<double>(k_r), 0.01);
    EXPECT_EQ(stream.rtoTicks(),
              std::clamp(static_cast<std::int64_t>(std::ceil(static_cast<double>(k_r) +
                                                             k_reliable_rto_granularity_ticks)),
                         config.min_rto_ticks, config.max_rto_ticks));
}

TEST(ReliableStreamRttTest, ASampleAboveTheCeilingCountsAsTheCeiling) {
    ReliableStreamConfig const config = rttConfig();
    ReliableStream stream(config);
    stream.addRttSample(config.max_rto_ticks * 10);
    ASSERT_TRUE(stream.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(stream.rttEstimate()->srtt_ticks, static_cast<double>(config.max_rto_ticks));
    EXPECT_EQ(stream.rtoTicks(), config.max_rto_ticks) << "the timeout never exceeds the ceiling";
}

TEST(ReliableStreamRttTest, ANegativeSampleCountsAsZeroAndTheTimeoutStaysAtTheFloor) {
    ReliableStreamConfig const config = rttConfig();
    ReliableStream stream(config);
    stream.addRttSample(-5);
    ASSERT_TRUE(stream.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(stream.rttEstimate()->srtt_ticks, 0.0);
    EXPECT_DOUBLE_EQ(stream.rttEstimate()->rttvar_ticks, 0.0);
    EXPECT_GE(stream.rtoTicks(), config.min_rto_ticks);
    EXPECT_EQ(stream.rtoTicks(), expectedRto(*stream.rttEstimate(), config));
}

TEST(ReliableStreamRttTest, ResetClearsTheEstimate) {
    ReliableStreamConfig const config = rttConfig();
    ReliableStream stream(config);
    stream.addRttSample(10);
    stream.reset();
    EXPECT_FALSE(stream.rttEstimate().has_value());
    EXPECT_EQ(stream.rtoTicks(), config.initial_rto_ticks);
}

// --- Karn's rule ---

TEST(ReliableStreamKarnTest, ACleanAckFeedsArrivalMinusFirstSendAtTheNextDrain) {
    ReliableStream sender(rttConfig());
    sender.send(payload(1));
    (void)sender.drainOutgoing(5);
    (void)sender.onBundle(ackBundle(1));
    EXPECT_FALSE(sender.rttEstimate().has_value()) << "onBundle is clock-free";
    (void)sender.drainOutgoing(12);
    ASSERT_TRUE(sender.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->srtt_ticks, 7.0);
}

TEST(ReliableStreamKarnTest, DrainAckTakesTheSampleAsDrainOutgoingDoes) {
    ReliableStream sender(rttConfig());
    sender.send(payload(1));
    (void)sender.drainOutgoing(5);
    (void)sender.onBundle(ackBundle(1));
    EXPECT_FALSE(sender.drainAck(12).has_value()) << "no entry arrived, so no ack is owed";
    ASSERT_TRUE(sender.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->srtt_ticks, 7.0);
}

TEST(ReliableStreamKarnTest, APayloadResentBeforeItsAckFeedsNothing) {
    ReliableStream sender(
        ReliableStreamConfig{.initial_rto_ticks = 2, .min_rto_ticks = 2, .max_rto_ticks = 2});
    sender.send(payload(1));
    (void)sender.drainOutgoing(0);
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(2)), std::vector<std::uint64_t>{1});
    (void)sender.onBundle(ackBundle(1));
    (void)sender.drainOutgoing(3);
    EXPECT_FALSE(sender.rttEstimate().has_value());
}

TEST(ReliableStreamKarnTest, ACumulativeAckOverACleanAndAResentPayloadFeedsNothing) {
    ReliableStream sender(
        ReliableStreamConfig{.initial_rto_ticks = 2, .min_rto_ticks = 2, .max_rto_ticks = 2});
    sender.send(payload(1));
    (void)sender.drainOutgoing(0);
    // Resent.
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(2)), std::vector<std::uint64_t>{1});
    sender.send(payload(2));
    // Clean.
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(3)), std::vector<std::uint64_t>{2});
    (void)sender.onBundle(ackBundle(2));
    (void)sender.drainOutgoing(4);
    EXPECT_EQ(sender.unackedCount(), 0U);
    EXPECT_FALSE(sender.rttEstimate().has_value());
}

// A held clean sample survives a later ack that holds nothing of its own. The public API cannot
// resend a younger payload while an older one went out once (resends go oldest first), so the
// later ack here retires a payload never drained.
TEST(ReliableStreamKarnTest, AHeldCleanSampleSurvivesALaterAckThatHoldsNothing) {
    ReliableStream sender(rttConfig());
    sender.send(payload(1));
    (void)sender.drainOutgoing(0);
    // Never drained.
    sender.send(payload(2));
    (void)sender.onBundle(ackBundle(1));
    (void)sender.onBundle(ackBundle(2));
    (void)sender.drainOutgoing(10);
    ASSERT_TRUE(sender.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->srtt_ticks, 10.0);
}

// --- Exactly once on a steady link ---

// A fixed one-way delay queue: what goes in at tick t comes out at t + delay.
struct DelayLine {
    std::int64_t delay = 0;
    std::deque<std::pair<std::int64_t, std::vector<std::byte>>> queue;

    void push(std::int64_t now, std::vector<std::vector<std::byte>> datagrams) {
        for (auto& dg : datagrams) queue.emplace_back(now + delay, std::move(dg));
    }
    std::vector<std::vector<std::byte>> pop(std::int64_t now) {
        std::vector<std::vector<std::byte>> out;
        while (!queue.empty() && queue.front().first <= now) {
            out.push_back(std::move(queue.front().second));
            queue.pop_front();
        }
        return out;
    }
};

TEST(ReliableStreamSteadyLinkTest, ASeededSenderPutsEveryPayloadOnTheWireExactlyOnce) {
    constexpr std::int64_t k_r = 4;
    constexpr std::int64_t k_payload_ticks = 300;
    ReliableStream sender(rttConfig());
    ReliableStream receiver(rttConfig());
    sender.addRttSample(2 * k_r);
    DelayLine forward{k_r, {}};
    DelayLine back{k_r, {}};
    std::map<std::uint64_t, int> seen;
    std::vector<std::uint64_t> delivered;

    for (std::int64_t t = 0; t < k_payload_ticks + 10 * k_r; ++t) {
        for (auto& dg : back.pop(t)) (void)sender.onBundle(dg);
        if (t < k_payload_ticks) sender.send(payload(static_cast<std::uint64_t>(t) + 1));
        forward.push(t, sender.drainOutgoing(t));
        for (auto& dg : forward.pop(t)) {
            for (std::uint64_t seq : entrySeqs({dg})) ++seen[seq];
            for (auto const& inner : receiver.onBundle(dg)) delivered.push_back(ordinalOf(inner));
        }
        back.push(t, receiver.drainOutgoing(t));
    }
    EXPECT_EQ(delivered, ordinalsUpTo(k_payload_ticks));
    ASSERT_EQ(seen.size(), static_cast<std::size_t>(k_payload_ticks));
    for (auto const& [seq, count] : seen) EXPECT_EQ(count, 1) << "seq " << seq;
}

// --- Backoff ---

// The resend ticks of every seq over `ticks` drains, one per tick from tick 1, nothing acked.
std::map<std::uint64_t, std::vector<std::int64_t>> resendTicks(ReliableStream& sender,
                                                               std::int64_t from, std::int64_t to) {
    std::map<std::uint64_t, std::vector<std::int64_t>> ticks;
    for (std::int64_t t = from; t <= to; ++t) {
        for (std::uint64_t seq : entrySeqs(sender.drainOutgoing(t))) ticks[seq].push_back(t);
    }
    return ticks;
}

TEST(ReliableStreamBackoffTest, UnansweredTimeoutResendsDoubleTheIntervalUpToTheCeilings) {
    ReliableStreamConfig const config{.initial_rto_ticks = 4,
                                      .min_rto_ticks = 3,
                                      .max_rto_ticks = 100,
                                      .max_resends_per_drain = 16};
    ReliableStream sender(config);
    for (std::uint64_t i = 1; i <= 3; ++i) sender.send(payload(i));
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(0)).size(), 3U);

    std::vector<std::int64_t> expected;
    std::int64_t age = 0;
    for (int k = 0; age <= 400; ++k) {
        age += std::min(config.initial_rto_ticks << std::min(k, k_reliable_max_backoff_shift),
                        config.max_rto_ticks);
        if (age <= 400) expected.push_back(age);
    }
    auto const ticks = resendTicks(sender, 1, 400);
    for (std::uint64_t seq = 1; seq <= 3; ++seq) {
        ASSERT_TRUE(ticks.contains(seq));
        EXPECT_EQ(ticks.at(seq), expected) << "seq " << seq;
    }
}

TEST(ReliableStreamBackoffTest, AnAckRetiringTheFrontResetsTheNextIntervalToTheTimeout) {
    ReliableStreamConfig const config{.initial_rto_ticks = 4,
                                      .min_rto_ticks = 3,
                                      .max_rto_ticks = 100,
                                      .max_resends_per_drain = 16};
    ReliableStream sender(config);
    for (std::uint64_t i = 1; i <= 3; ++i) sender.send(payload(i));
    (void)sender.drainOutgoing(0);
    auto const before = resendTicks(sender, 1, 40);
    ASSERT_GE(before.at(2).size(), 3U) << "backed off at least three times";
    std::int64_t const last = before.at(2).back();

    (void)sender.onBundle(ackBundle(1));
    auto const after = resendTicks(sender, 41, 200);
    ASSERT_TRUE(after.contains(2));
    EXPECT_EQ(after.at(2).front(), std::max<std::int64_t>(41, last + sender.rtoTicks()));
}

TEST(ReliableStreamBackoffTest, ResetClearsTheBackoff) {
    ReliableStreamConfig const config{.initial_rto_ticks = 4,
                                      .min_rto_ticks = 3,
                                      .max_rto_ticks = 100,
                                      .max_resends_per_drain = 16};
    ReliableStream sender(config);
    sender.send(payload(1));
    (void)sender.drainOutgoing(0);
    // Several unanswered timeouts.
    (void)resendTicks(sender, 1, 60);
    sender.reset();
    sender.send(payload(1));
    (void)sender.drainOutgoing(100);
    auto const ticks = resendTicks(sender, 101, 140);
    ASSERT_TRUE(ticks.contains(1));
    EXPECT_EQ(ticks.at(1).front(), 100 + config.initial_rto_ticks);
}

// --- Early resend schedule ---

ReliableStreamConfig earlyConfig() {
    return ReliableStreamConfig{.initial_rto_ticks = 6,
                                .min_rto_ticks = 3,
                                .max_rto_ticks = 100,
                                .early_resend_offsets = {1, 2, 4}};
}

TEST(ReliableStreamEarlyTest, EveryTickDrainsSendAtEachOffsetThenAtTheFirstTimeout) {
    ReliableStreamConfig const config = earlyConfig();
    ReliableStream sender(config);
    sender.send(payload(1));
    auto const ticks = resendTicks(sender, 0, 4 + config.initial_rto_ticks);
    EXPECT_EQ(ticks.at(1), (std::vector<std::int64_t>{0, 1, 2, 4, 4 + config.initial_rto_ticks}));
}

TEST(ReliableStreamEarlyTest, ADrainPastSeveralOffsetsSendsOneCopyAndUsesThemAllUp) {
    ReliableStream sender(earlyConfig());
    sender.send(payload(1));
    (void)sender.drainOutgoing(0);
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(3)), std::vector<std::uint64_t>{1});
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(4)), std::vector<std::uint64_t>{1});
    EXPECT_TRUE(entrySeqs(sender.drainOutgoing(5)).empty());
}

TEST(ReliableStreamEarlyTest, AnAckBetweenOffsetsStopsEveryLaterCopy) {
    ReliableStream sender(earlyConfig());
    sender.send(payload(1));
    (void)sender.drainOutgoing(0);
    (void)sender.drainOutgoing(1);
    (void)sender.onBundle(ackBundle(1));
    EXPECT_TRUE(resendTicks(sender, 2, 50).empty());
}

TEST(ReliableStreamEarlyTest, ThreeLostCopiesInARowStillDeliverInOrder) {
    ReliableStream sender(earlyConfig());
    ReliableStream receiver;
    sender.send(payload(1));
    sender.send(payload(2));
    std::map<std::uint64_t, int> dropped;
    std::vector<std::uint64_t> delivered;
    for (std::int64_t t = 0; t < 60; ++t) {
        for (auto const& dg : perEntry(sender.drainOutgoing(t))) {
            if (dropped[entrySeqs({dg}).front()]++ < 3) continue;
            for (auto const& inner : receiver.onBundle(dg)) delivered.push_back(ordinalOf(inner));
        }
        for (auto const& ack : receiver.drainOutgoing(t)) (void)sender.onBundle(ack);
    }
    EXPECT_EQ(delivered, ordinalsUpTo(2));
    EXPECT_EQ(sender.unackedCount(), 0U);
}

// --- Cap against early copies and first sends ---

TEST(ReliableStreamResendCapTest, EarlyCopiesAndFirstSendsAreUncappedNextToCappedTimeouts) {
    ReliableStream sender(ReliableStreamConfig{.initial_rto_ticks = 1,
                                               .min_rto_ticks = 1,
                                               .max_rto_ticks = 1,
                                               .early_resend_offsets = {2},
                                               .max_resends_per_drain = 1});
    for (std::uint64_t i = 1; i <= 3; ++i) sender.send(payload(i));
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(0)).size(), 3U);
    sender.send(payload(4));
    sender.send(payload(5));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(2)).size(), 5U)
        << "three early copies and two first sends, none held back by a cap of one";

    ReliableStream peer;
    peer.send(payload(99));
    for (auto const& dg : peer.drainOutgoing(0)) (void)sender.onBundle(dg);
    sender.send(payload(6));
    std::vector<std::vector<std::byte>> const wire = sender.drainOutgoing(4);
    EXPECT_EQ(entrySeqs(wire), (std::vector<std::uint64_t>{1, 4, 5, 6}))
        << "one capped timeout resend (the oldest), two early copies, one first send";
    EXPECT_EQ(entrylessCount(wire), 0U) << "the owed ack rides in the copies' bundles";
    for (auto const& dg : wire) EXPECT_EQ(decodeReliableBundle(dg).ack, 1U);
}

// --- Loss resends (rule 3) ---

// A bundle of `epoch` with ack 0 whose mask names seq 2 alone: seq 1 is missing.
std::vector<std::byte> seqTwoArrived(std::uint32_t epoch = 0,
                                     std::vector<ReliableEntry> entries = {}) {
    return encodeReliableBundle(ReliableBundle{
        .epoch = epoch, .ack = 0, .entries = std::move(entries), .received_mask = 1});
}

// A sender with an estimate whose rttvar is above the granularity, its front (seq 1) sent at
// tick 0 and lost, seq 2 sent at tick 1.
struct LostFrontRig {
    ReliableStream sender;
    explicit LostFrontRig(ReliableStreamConfig config) : sender(std::move(config)) {
        sender.addRttSample(6);
        sender.addRttSample(14);
        sender.send(payload(1));
        (void)sender.drainOutgoing(0);
        sender.send(payload(2));
        (void)sender.drainOutgoing(1);
    }
    // Hands over `ack_bundle`, runs the drain of tick 2 (which feeds the sample it holds) and
    // returns the first tick at which seq 1 is past the documented age threshold.
    std::int64_t lossTickAfter(std::vector<std::byte> const& ack_bundle) {
        (void)sender.onBundle(ack_bundle);
        EXPECT_TRUE(entrySeqs(sender.drainOutgoing(2)).empty());
        RttEstimate const e = *sender.rttEstimate();
        double const threshold =
            e.srtt_ticks + std::max(k_reliable_rto_granularity_ticks, e.rttvar_ticks);
        return static_cast<std::int64_t>(std::floor(threshold)) + 1;
    }
};

TEST(ReliableStreamLossResendTest, ALaterAckedSeqResendsTheFrontOnceBeforeTheTimeout) {
    LostFrontRig rig(rttConfig());
    std::int64_t const loss_tick = rig.lossTickAfter(seqTwoArrived());
    ASSERT_GT(rig.sender.rttEstimate()->rttvar_ticks, 1.0);
    std::int64_t const rto = rig.sender.rtoTicks();
    ASSERT_LT(loss_tick, rto) << "the rig must separate the loss resend from the timeout";
    auto const ticks = resendTicks(rig.sender, 3, rto - 1);
    ASSERT_TRUE(ticks.contains(1));
    EXPECT_EQ(ticks.at(1), std::vector<std::int64_t>{loss_tick});
}

TEST(ReliableStreamLossResendTest, AnAckThatNamesNoLaterSeqIsNoEvidence) {
    LostFrontRig rig(rttConfig());
    std::int64_t const rto = rig.sender.rtoTicks();
    (void)rig.sender.onBundle(ackBundle(0));
    EXPECT_FALSE(resendTicks(rig.sender, 2, rto - 1).contains(1));
}

TEST(ReliableStreamLossResendTest, TheSameEvidenceDoesNotFireAgain) {
    LostFrontRig rig(rttConfig());
    std::int64_t const loss_tick = rig.lossTickAfter(seqTwoArrived());
    std::int64_t const rto = rig.sender.rtoTicks();
    ASSERT_TRUE(resendTicks(rig.sender, 3, loss_tick).contains(1));
    // The same ack keeps arriving; only the timeout, counted from the copy, sends seq 1 again.
    std::vector<std::int64_t> later;
    for (std::int64_t t = loss_tick + 1; t <= loss_tick + rto; ++t) {
        (void)rig.sender.onBundle(seqTwoArrived());
        for (std::uint64_t seq : entrySeqs(rig.sender.drainOutgoing(t))) {
            if (seq == 1) later.push_back(t);
        }
    }
    EXPECT_EQ(later, std::vector<std::int64_t>{loss_tick + rto});
}

TEST(ReliableStreamLossResendTest, APayloadWithEarlyOffsetsLeftGetsNoLossResend) {
    ReliableStreamConfig config = rttConfig();
    config.early_resend_offsets = {50};
    LostFrontRig rig(config);
    ASSERT_LT(rig.lossTickAfter(seqTwoArrived()), 49);
    EXPECT_FALSE(resendTicks(rig.sender, 3, 49).contains(1));
}

TEST(ReliableStreamLossResendTest, ReorderingAloneSendsNoCopy) {
    LostFrontRig rig(rttConfig());
    // Seq 2 before seq 1.
    std::int64_t const arrives = rig.lossTickAfter(seqTwoArrived()) - 1;
    ASSERT_GT(arrives, 3);
    std::vector<std::int64_t> copies;
    for (std::int64_t t = 3; t < 40; ++t) {
        if (t == arrives) (void)rig.sender.onBundle(ackBundle(2));
        for (std::uint64_t seq : entrySeqs(rig.sender.drainOutgoing(t))) {
            if (seq == 1) copies.push_back(t);
        }
    }
    EXPECT_TRUE(copies.empty());
    EXPECT_EQ(rig.sender.unackedCount(), 0U);
}

// --- Ride-along of expired payloads ---

ReliableStreamConfig rideConfig(bool ride) {
    return ReliableStreamConfig{.initial_rto_ticks = 20,
                                .min_rto_ticks = 20,
                                .max_rto_ticks = 20,
                                .early_resend_offsets = {1, 2, 4},
                                .ride_along_expired = ride};
}

// Drains every tick in [from, to], sending payload(seq) at the ticks `sends` names first.
std::map<std::uint64_t, std::vector<std::int64_t>> runSends(
    ReliableStream& sender, std::map<std::int64_t, int> const& sends, std::int64_t to) {
    std::map<std::uint64_t, std::vector<std::int64_t>> ticks;
    std::uint64_t next = 1;
    for (std::int64_t t = 0; t <= to; ++t) {
        if (auto it = sends.find(t); it != sends.end()) {
            for (int i = 0; i < it->second; ++i) sender.send(payload(next++));
        }
        for (std::uint64_t seq : entrySeqs(sender.drainOutgoing(t))) ticks[seq].push_back(t);
    }
    return ticks;
}

TEST(ReliableStreamRideAlongTest, OffAnExpiredPayloadWaitsForItsTimeout) {
    ReliableStream sender(rideConfig(false));
    auto const ticks = runSends(sender, {{0, 1}, {10, 1}}, 30);
    EXPECT_EQ(ticks.at(1), (std::vector<std::int64_t>{0, 1, 2, 4, 24}));
}

TEST(ReliableStreamRideAlongTest, OnAnExpiredPayloadRidesWithEachYoungerFirstSendAndEarlyCopy) {
    ReliableStream sender(rideConfig(true));
    auto const ticks = runSends(sender, {{0, 1}, {10, 1}}, 40);
    EXPECT_EQ(ticks.at(1), (std::vector<std::int64_t>{0, 1, 2, 4, 10, 11, 12, 14, 34}))
        << "the timeout runs from the last ride-along copy";
}

TEST(ReliableStreamRideAlongTest, APayloadWithAnOffsetLeftIsNoCandidate) {
    ReliableStream sender(rideConfig(true));
    // A at 0, C at 8, B at 10: at 11 B's offset-1 copy pulls A; C (age 3, next offset 4) stays.
    auto const ticks = runSends(sender, {{0, 1}, {8, 1}, {10, 1}}, 11);
    std::vector<std::int64_t> const& a = ticks.at(1);
    std::vector<std::int64_t> const& c = ticks.at(2);
    EXPECT_NE(std::find(a.begin(), a.end(), 11), a.end());
    EXPECT_EQ(std::find(c.begin(), c.end(), 11), c.end());
}

TEST(ReliableStreamRideAlongTest, TheCapTakesTheOldestCandidatesAndTheRestMissTheCall) {
    ReliableStreamConfig config = rideConfig(true);
    config.max_resends_per_drain = 3;
    ReliableStream sender(config);
    for (std::uint64_t i = 1; i <= 5; ++i) sender.send(payload(i));
    (void)sender.drainOutgoing(0);
    // One copy uses every offset: all five expired, none due.
    (void)sender.drainOutgoing(4);
    sender.send(payload(6));
    (void)sender.drainOutgoing(5);
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(6)), (std::vector<std::uint64_t>{1, 2, 3, 6}));
}

TEST(ReliableStreamRideAlongTest, TheCapIsSharedWithTimeoutResendsOldestFirst) {
    ReliableStreamConfig config = rideConfig(true);
    config.max_resends_per_drain = 3;
    ReliableStream sender(config);
    for (std::uint64_t i = 1; i <= 5; ++i) sender.send(payload(i));
    (void)sender.drainOutgoing(0);
    // All five expired at 4.
    (void)sender.drainOutgoing(4);
    sender.send(payload(6));
    (void)sender.drainOutgoing(10);
    // 1..3 ride along at 11 (capped); 4 and 5 keep their last send at 4.
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(11)), (std::vector<std::uint64_t>{1, 2, 3, 6}));
    // At 24: 4 and 5 are timeout-due, 1..3 are ride-along candidates, 6 sends an early copy.
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(24)), (std::vector<std::uint64_t>{1, 2, 3, 6}));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(25)), (std::vector<std::uint64_t>{4, 5}))
        << "due payloads past the cap stay due";
}

TEST(ReliableStreamRideAlongTest, ARideAlongCopyOfADueFrontDoublesTheNextInterval) {
    ReliableStreamConfig config = rideConfig(true);
    // Room above the timeout for the doubling.
    config.max_rto_ticks = 100;
    ReliableStream sender(config);
    // A's timeout is due at 24, when B sends its first send; B's copies at 25, 26 and 28 pull A
    // along without being due.
    auto const ticks = runSends(sender, {{0, 1}, {24, 1}}, 80);
    EXPECT_EQ(ticks.at(1), (std::vector<std::int64_t>{0, 1, 2, 4, 24, 25, 26, 28, 28 + 2 * 20}));
}

TEST(ReliableStreamRideAlongTest, AnAckedRideAlongPayloadFeedsNoSample) {
    ReliableStream sender(rideConfig(true));
    (void)runSends(sender, {{0, 1}, {10, 1}}, 11);
    (void)sender.onBundle(ackBundle(1));
    (void)sender.drainOutgoing(12);
    EXPECT_FALSE(sender.rttEstimate().has_value());
}

TEST(ReliableStreamRideAlongTest, WithEmptyOffsetsTheFlagChangesNothing) {
    std::vector<std::vector<std::vector<std::byte>>> wires[2];
    for (int ride = 0; ride < 2; ++ride) {
        ReliableStreamConfig config = rideConfig(ride == 1);
        config.early_resend_offsets.clear();
        config.min_rto_ticks = 3;
        config.initial_rto_ticks = 5;
        ReliableStream sender(config);
        for (std::int64_t t = 0; t < 120; ++t) {
            if (t % 7 == 0 && t < 60) sender.send(payload(static_cast<std::uint64_t>(t) + 1));
            if (t == 50) (void)sender.onBundle(ackBundle(2));
            wires[ride].push_back(sender.drainOutgoing(t));
        }
    }
    EXPECT_EQ(wires[0], wires[1]);
}

TEST(ReliableStreamRideAlongTest, AFirstSendPullsAnExpiredPayloadInTheSameCall) {
    ReliableStream sender(rideConfig(true));
    sender.send(payload(1));
    // A uses every offset.
    for (std::int64_t t = 0; t <= 4; ++t) (void)sender.drainOutgoing(t);
    EXPECT_TRUE(entrySeqs(sender.drainOutgoing(7)).empty()) << "A is expired, not due";
    sender.send(payload(2));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(8)), (std::vector<std::uint64_t>{1, 2}));
}

TEST(ReliableStreamRideAlongTest, WithEmptyOffsetsAFirstSendPullsNothing) {
    ReliableStreamConfig config = rideConfig(true);
    config.early_resend_offsets.clear();
    ReliableStream sender(config);
    sender.send(payload(1));
    (void)sender.drainOutgoing(0);
    sender.send(payload(2));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(5)), std::vector<std::uint64_t>{2});
}

// drainOutgoing: with empty offsets, a peer whose ack retires every payload at age 10 (below the
// 20-tick timeout and below the loss age its own Karn samples settle at) sees every
// payload exactly once.
TEST(ReliableStreamSteadyLinkTest, WithEmptyOffsetsAnAckBeforeTheTimeoutMeansOneDatagramEach) {
    ReliableStreamConfig const config{.initial_rto_ticks = 20,
                                      .min_rto_ticks = 20,
                                      .max_rto_ticks = 20,
                                      .ride_along_expired = true};
    ReliableStream sender(config);
    std::map<std::uint64_t, int> sent;
    for (std::int64_t t = 0; t < 200; ++t) {
        if (t >= 10) (void)sender.onBundle(ackBundle(static_cast<std::uint64_t>(t - 10) + 1));
        if (t < 150) sender.send(payload(static_cast<std::uint64_t>(t) + 1));
        for (std::uint64_t seq : entrySeqs(sender.drainOutgoing(t))) ++sent[seq];
    }
    ASSERT_EQ(sent.size(), 150U);
    for (auto const& [seq, n] : sent) EXPECT_EQ(n, 1) << "seq " << seq;
}

// --- Two clocked calls at the same tick ---

// A payload sent at 0 and drained every tick to 4 has used every offset of rideConfig.
void expireFirstPayload(ReliableStream& sender) {
    sender.send(payload(1));
    for (std::int64_t t = 0; t <= 4; ++t) (void)sender.drainOutgoing(t);
}

TEST(ReliableStreamSameTickTest, AnExpiredPayloadGoesOutOnceAcrossAnEarlyCopyThenAFirstSend) {
    ReliableStream sender(rideConfig(true));
    expireFirstPayload(sender);
    sender.send(payload(2));
    (void)sender.drainOutgoing(10);
    std::vector<std::uint64_t> both = entrySeqs(sender.drainOutgoing(11));
    ASSERT_NE(std::find(both.begin(), both.end(), 2U), both.end()) << "B's offset-1 copy";
    sender.send(payload(3));
    std::vector<std::uint64_t> const second = entrySeqs(sender.drainOutgoing(11));
    both.insert(both.end(), second.begin(), second.end());
    EXPECT_EQ(std::count(both.begin(), both.end(), 1U), 1);
    EXPECT_EQ(std::count(both.begin(), both.end(), 2U), 1);
    EXPECT_EQ(std::count(both.begin(), both.end(), 3U), 1);
}

TEST(ReliableStreamSameTickTest, AFirstSendInASecondCallPullsWhatTheIdleFirstCallLeft) {
    ReliableStream sender(rideConfig(true));
    expireFirstPayload(sender);
    EXPECT_TRUE(entrySeqs(sender.drainOutgoing(7)).empty());
    sender.send(payload(2));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(7)), (std::vector<std::uint64_t>{1, 2}));
}

TEST(ReliableStreamSameTickTest, ASecondCallSendsTheCappedOutTimeoutsAndRepeatsNothing) {
    ReliableStreamConfig config = rideConfig(true);
    config.max_resends_per_drain = 3;
    ReliableStream sender(config);
    for (std::uint64_t i = 1; i <= 5; ++i) sender.send(payload(i));
    for (std::int64_t t = 0; t <= 4; ++t) (void)sender.drainOutgoing(t);
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(24)), (std::vector<std::uint64_t>{1, 2, 3}));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(24)), (std::vector<std::uint64_t>{4, 5}));
    EXPECT_TRUE(entrySeqs(sender.drainOutgoing(24)).empty());
}

// --- Chunking ---

// A config whose chunk holds `chunk` bytes.
ReliableStreamConfig chunkConfig(std::size_t chunk) {
    ReliableStreamConfig config;
    config.max_bundle_bytes = k_reliable_single_payload_overhead_bytes + chunk;
    return config;
}

// `n` distinct bytes, so a reassembly that reorders or drops a chunk shows.
std::vector<std::byte> distinctBytes(std::size_t n, std::uint8_t salt = 0) {
    std::vector<std::byte> out;
    for (std::size_t i = 0; i < n; ++i)
        out.push_back(static_cast<std::byte>((i * 7 + salt) & 0xFF));
    return out;
}

TEST(ReliableStreamChunkTest, ChunkCountIsOneUpToAChunkThenOnePerStartedChunkAndAClosingOne) {
    constexpr std::size_t k_c = 10;
    ReliableStream const stream(chunkConfig(k_c));
    EXPECT_EQ(stream.chunkCount(0), 1U);
    EXPECT_EQ(stream.chunkCount(1), 1U);
    EXPECT_EQ(stream.chunkCount(k_c), 1U);
    EXPECT_EQ(stream.chunkCount(k_c + 1), 3U);
    EXPECT_EQ(stream.chunkCount(2 * k_c), 3U);
    EXPECT_EQ(stream.chunkCount(2 * k_c + 1), 4U);
}

TEST(ReliableStreamChunkTest, ASendTakesChunkCountSeqsAndAnEmptyEntryClosesAChunkedPayload) {
    constexpr std::size_t k_c = 10;
    for (std::size_t size : {std::size_t{0}, std::size_t{1}, k_c, k_c + 1, 2 * k_c, 2 * k_c + 1}) {
        ReliableStream stream(chunkConfig(k_c));
        ASSERT_TRUE(stream.send(distinctBytes(size)));
        EXPECT_EQ(stream.unackedCount(), stream.chunkCount(size)) << size;
        std::vector<ReliableEntry> entries;
        for (auto const& dg : stream.drainOutgoing(0)) {
            for (auto& e : decodeReliableBundle(dg).entries) entries.push_back(e);
        }
        ASSERT_EQ(entries.size(), stream.chunkCount(size)) << size;
        std::vector<std::byte> joined;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            EXPECT_EQ(entries[i].more, i + 1 < entries.size()) << size << " chunk " << i;
            if (i + 2 < entries.size()) EXPECT_EQ(entries[i].bytes.size(), k_c);
            joined.insert(joined.end(), entries[i].bytes.begin(), entries[i].bytes.end());
        }
        EXPECT_EQ(joined, distinctBytes(size)) << size;
        if (size > k_c) EXPECT_TRUE(entries.back().bytes.empty()) << size;
    }
}

TEST(ReliableStreamChunkTest, TheLargestPayloadIsAcceptedAndOneMoreByteRefused) {
    ReliableStreamConfig config = chunkConfig(10);
    config.max_payload_bytes = 50;
    ReliableStream stream(config);
    EXPECT_TRUE(stream.send(distinctBytes(50)));
    std::size_t const queued = stream.unackedCount();
    EXPECT_FALSE(stream.send(distinctBytes(51)));
    EXPECT_EQ(stream.unackedCount(), queued);
    EXPECT_EQ(stream.refusedSends(), 1U);
}

TEST(ReliableStreamChunkTest, APayloadIsAcceptedWhenItsChunksFitTheRoomAndRefusedWholeOtherwise) {
    ReliableStreamConfig config = chunkConfig(10);
    config.max_outbox = 8;
    ReliableStream stream(config);
    ASSERT_TRUE(stream.send(distinctBytes(21)));
    ASSERT_EQ(stream.outboxRoom(), stream.chunkCount(21));
    EXPECT_TRUE(stream.send(distinctBytes(21))) << "room equal to the count";
    EXPECT_EQ(stream.outboxRoom(), 0U);

    ReliableStream short_room(config);
    ASSERT_TRUE(short_room.send(distinctBytes(31)));
    ASSERT_EQ(short_room.outboxRoom() + 1, short_room.chunkCount(21));
    EXPECT_FALSE(short_room.send(distinctBytes(21)));
    EXPECT_EQ(short_room.unackedCount(), short_room.chunkCount(31))
        << "nothing of the refused payload is queued";
    EXPECT_EQ(short_room.refusedSends(), 1U);
}

// --- Reassembly ---

// The single-entry bundles of a chunked `payload` sent by a fresh stream with `chunk`-byte chunks.
std::vector<std::vector<std::byte>> chunkedWire(std::vector<std::byte> const& payload,
                                                std::size_t chunk) {
    ReliableStream sender(chunkConfig(chunk));
    EXPECT_TRUE(sender.send(payload));
    return perEntry(sender.drainOutgoing(0));
}

TEST(ReliableStreamReassemblyTest, AChunkedPayloadArrivesWholeOnlyWithItsClosingEntry) {
    std::vector<std::byte> const sent = distinctBytes(35);
    auto const wire = chunkedWire(sent, 10);
    ASSERT_EQ(wire.size(), 5U);
    ReliableStream receiver;
    for (std::size_t i = 0; i + 1 < wire.size(); ++i)
        EXPECT_TRUE(receiver.onBundle(wire[i]).empty());
    auto const got = receiver.onBundle(wire.back());
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(got[0], sent);
}

TEST(ReliableStreamReassemblyTest, ReversedChunksDeliverOnceWhenTheFirstArrives) {
    std::vector<std::byte> const sent = distinctBytes(35);
    auto const wire = chunkedWire(sent, 10);
    ReliableStream receiver;
    std::vector<std::vector<std::byte>> got;
    for (auto it = wire.rbegin(); it != wire.rend(); ++it) {
        for (auto& p : receiver.onBundle(*it)) got.push_back(p);
    }
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(got[0], sent);
}

TEST(ReliableStreamReassemblyTest, ADuplicatedChunkChangesNothing) {
    std::vector<std::byte> const sent = distinctBytes(35);
    auto const wire = chunkedWire(sent, 10);
    ReliableStream receiver;
    std::vector<std::vector<std::byte>> got;
    for (std::size_t i : {0, 1, 1, 2, 0, 3, 3, 4, 4}) {
        for (auto& p : receiver.onBundle(wire[i])) got.push_back(p);
    }
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(got[0], sent);
}

TEST(ReliableStreamReassemblyTest, ALostChunkIsFilledByTheSendersResend) {
    std::vector<std::byte> const sent = distinctBytes(35);
    ReliableStream sender(chunkConfig(10));
    ASSERT_TRUE(sender.send(sent));
    auto const first = perEntry(sender.drainOutgoing(0));
    ASSERT_EQ(first.size(), 5U);
    ReliableStream receiver;
    for (std::size_t i : {0, 2, 3, 4}) EXPECT_TRUE(receiver.onBundle(first[i]).empty());
    // Nothing acked: by the ceiling every seq has timed out and goes out again.
    auto const resent = perEntry(sender.drainOutgoing(sender.rtoTicks() + 1));
    std::vector<std::vector<std::byte>> got;
    for (auto const& dg : resent) {
        if (decodeReliableBundle(dg).entries[0].seq != 2) continue;
        for (auto& p : receiver.onBundle(dg)) got.push_back(p);
    }
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(got[0], sent);
}

TEST(ReliableStreamReassemblyTest, TwoChunkedPayloadsBackToBackArriveSeparatelyInOrder) {
    std::vector<std::byte> const a = distinctBytes(25, 1);
    std::vector<std::byte> const b = distinctBytes(31, 2);
    ReliableStream sender(chunkConfig(10));
    ASSERT_TRUE(sender.send(a));
    ASSERT_TRUE(sender.send(b));
    auto const wire = perEntry(sender.drainOutgoing(0));
    ReliableStream receiver;
    std::vector<std::vector<std::byte>> got;
    for (auto const& dg : wire) {
        for (auto& p : receiver.onBundle(dg)) got.push_back(p);
    }
    EXPECT_EQ(got, (std::vector<std::vector<std::byte>>{a, b}));
}

TEST(ReliableStreamReassemblyTest, AChunkedPayloadTakesContiguousSeqsBetweenItsNeighbours) {
    ReliableStream sender(chunkConfig(10));
    ASSERT_TRUE(sender.send(distinctBytes(3)));
    ASSERT_TRUE(sender.send(distinctBytes(35)));
    ASSERT_TRUE(sender.send(distinctBytes(3)));
    std::vector<ReliableEntry> entries;
    for (auto const& dg : sender.drainOutgoing(0)) {
        for (auto& e : decodeReliableBundle(dg).entries) entries.push_back(e);
    }
    ASSERT_EQ(entries.size(), 7U);
    for (std::size_t i = 0; i < entries.size(); ++i) EXPECT_EQ(entries[i].seq, i + 1);
    std::vector<bool> more;
    for (auto const& e : entries) more.push_back(e.more);
    EXPECT_EQ(more, (std::vector<bool>{false, true, true, true, true, false, false}));
}

TEST(ReliableStreamReassemblyTest, AnOversizedPayloadDeliversNothingAndTheNextOneArrives) {
    std::vector<std::byte> const big = distinctBytes(35, 1);
    std::vector<std::byte> const next = distinctBytes(15, 2);
    ReliableStream sender(chunkConfig(10));
    ASSERT_TRUE(sender.send(big));
    ASSERT_TRUE(sender.send(next));
    ReliableStreamConfig small;
    small.max_payload_bytes = 25;
    ReliableStream receiver(small);
    std::vector<std::vector<std::byte>> got;
    for (auto const& dg : sender.drainOutgoing(0)) {
        for (auto& p : receiver.onBundle(dg)) got.push_back(p);
    }
    EXPECT_EQ(got, std::vector<std::vector<std::byte>>{next});
}

// --- Payloads the config names, delivered on arrival ---

using Payloads = std::vector<std::vector<std::byte>>;

constexpr std::byte k_early_tag{0xBB};
constexpr std::byte k_ordered_tag{0xAA};

bool isEarly(std::span<std::byte const> bytes) { return bytes.front() == k_early_tag; }
bool anyBytes(std::span<std::byte const> /*bytes*/) { return true; }

ReliableStreamConfig unorderedConfig() {
    ReliableStreamConfig config;
    config.unordered = isEarly;
    return config;
}

// A payload isEarly names, and one it does not, told apart by `n`.
std::vector<std::byte> early(int n) { return {k_early_tag, static_cast<std::byte>(n)}; }
std::vector<std::byte> ordered(int n) { return {k_ordered_tag, static_cast<std::byte>(n)}; }

ReliableEntry whole(std::uint64_t seq, std::vector<std::byte> bytes) {
    return ReliableEntry{.seq = seq, .more = false, .bytes = std::move(bytes)};
}

TEST(ReliableStreamUnorderedTest, ANamedPayloadBehindAGapIsReturnedAtOnce) {
    ReliableStream receiver(unorderedConfig());
    EXPECT_EQ(receiver.onBundle(entryBundle(2, early(2))), Payloads{early(2)});
    EXPECT_EQ(receiver.deliveredSeq(), 0U);
    EXPECT_EQ(receiver.reorderedCount(), 0U);
    EXPECT_EQ(receiver.reorderedBytes(), 0U);
    EXPECT_EQ(receiver.earlyDeliveredCount(), 1U);
}

TEST(ReliableStreamUnorderedTest, WithoutAPredicateItWaitsForTheGap) {
    ReliableStream receiver;
    EXPECT_TRUE(receiver.onBundle(entryBundle(2, early(2))).empty());
    EXPECT_EQ(receiver.reorderedCount(), 1U);
    EXPECT_EQ(receiver.onBundle(entryBundle(1, early(1))), (Payloads{early(1), early(2)}));
    EXPECT_EQ(receiver.earlyDeliveredCount(), 0U);
}

TEST(ReliableStreamUnorderedTest, FillingTheGapReturnsOnlyTheMissingPayload) {
    ReliableStream receiver(unorderedConfig());
    ASSERT_EQ(receiver.onBundle(entryBundle(2, early(2))).size(), 1U);
    EXPECT_EQ(receiver.onBundle(entryBundle(1, ordered(1))), Payloads{ordered(1)});
    EXPECT_EQ(receiver.deliveredSeq(), 2U);
    EXPECT_EQ(receiver.onBundle(entryBundle(3, early(3))), Payloads{early(3)});
    EXPECT_EQ(receiver.earlyDeliveredCount(), 1U) << "seq 3 came in order";
}

TEST(ReliableStreamUnorderedTest, ADuplicateOfAnEarlyPayloadReturnsNothingButOwesAnAck) {
    ReliableStream receiver(unorderedConfig());
    ASSERT_EQ(receiver.onBundle(entryBundle(2, early(2))).size(), 1U);
    ASSERT_TRUE(receiver.drainAck(0).has_value());
    EXPECT_TRUE(receiver.onBundle(entryBundle(2, early(2))).empty()) << "before the gap fills";
    EXPECT_TRUE(receiver.drainAck(1).has_value());

    ASSERT_EQ(receiver.onBundle(entryBundle(1, ordered(1))).size(), 1U);
    ASSERT_TRUE(receiver.drainAck(2).has_value());
    EXPECT_TRUE(receiver.onBundle(entryBundle(2, early(2))).empty()) << "after the gap filled";
    EXPECT_TRUE(receiver.drainAck(3).has_value());
    EXPECT_EQ(receiver.earlyDeliveredCount(), 1U);
}

TEST(ReliableStreamUnorderedTest, AnUnnamedPayloadWaitsWhileANamedOnePassesIt) {
    ReliableStream receiver(unorderedConfig());
    EXPECT_TRUE(receiver.onBundle(entryBundle(2, ordered(2))).empty());
    EXPECT_EQ(receiver.onBundle(entryBundle(3, early(3))), Payloads{early(3)});
    EXPECT_EQ(receiver.onBundle(entryBundle(1, ordered(1))), (Payloads{ordered(1), ordered(2)}));
    EXPECT_EQ(receiver.deliveredSeq(), 3U);
}

struct OneBundleRow {
    char const* what;
    // What an earlier bundle brought. The entries of one bundle ascend in seq.
    std::vector<ReliableEntry> before;
    std::vector<ReliableEntry> entries;
    Payloads expected;
    std::uint64_t delivered_seq;
    std::uint64_t early_count;
};

TEST(ReliableStreamUnorderedTest, TheEntriesOfOneBundleAreJudgedOneAfterTheOther) {
    std::vector<OneBundleRow> const rows{
        {"no gap",
         {},
         {whole(1, ordered(1)), whole(2, early(2)), whole(3, ordered(3))},
         {ordered(1), early(2), ordered(3)},
         3,
         0},
        {"the gap stays",
         {},
         {whole(2, ordered(2)), whole(3, early(3)), whole(5, early(5))},
         {early(3), early(5)},
         0,
         2},
        {"a gap inside the bundle",
         {},
         {whole(1, early(1)), whole(3, early(3)), whole(4, ordered(4))},
         {early(1), early(3)},
         1,
         1},
        {"the gap fills in the middle of the bundle",
         {whole(3, ordered(3)), whole(4, early(4))},
         {whole(1, ordered(1)), whole(2, early(2)), whole(6, early(6))},
         {ordered(1), early(2), ordered(3), early(6)},
         4,
         2},
    };
    for (OneBundleRow const& row : rows) {
        ReliableStream receiver(unorderedConfig());
        (void)receiver.onBundle(bundleOf(0, row.before));
        EXPECT_EQ(receiver.onBundle(bundleOf(0, row.entries)), row.expected) << row.what;
        EXPECT_EQ(receiver.deliveredSeq(), row.delivered_seq) << row.what;
        EXPECT_EQ(receiver.earlyDeliveredCount(), row.early_count) << row.what;
    }
}

TEST(ReliableStreamUnorderedTest, TheReceiveWindowBoundsNamedPayloadsToo) {
    ReliableStreamConfig config = unorderedConfig();
    config.receive_window = 4;
    ReliableStream receiver(config);
    EXPECT_TRUE(receiver.onBundle(entryBundle(5, early(5))).empty()) << "one past the window";
    EXPECT_EQ(receiver.onBundle(entryBundle(4, early(4))), Payloads{early(4)}) << "at the window";
    ASSERT_EQ(receiver.onBundle(entryBundle(1, ordered(1))).size(), 1U);
    EXPECT_EQ(receiver.onBundle(entryBundle(5, early(5))), Payloads{early(5)})
        << "the dropped one was not remembered, and the window has moved";

    ReliableStream waiting(config);
    EXPECT_TRUE(waiting.onBundle(entryBundle(5, ordered(5))).empty());
    EXPECT_EQ(waiting.reorderedCount(), 0U);
    EXPECT_TRUE(waiting.onBundle(entryBundle(4, ordered(4))).empty());
    EXPECT_EQ(waiting.reorderedCount(), 1U);
}

TEST(ReliableStreamUnorderedTest, AFullReorderBufferDoesNotStopANamedPayload) {
    ReliableStreamConfig config = unorderedConfig();
    config.max_reorder_bytes = ordered(2).size();
    ReliableStream receiver(config);
    ASSERT_TRUE(receiver.onBundle(entryBundle(2, ordered(2))).empty());
    ASSERT_TRUE(receiver.onBundle(entryBundle(3, ordered(3))).empty());
    ASSERT_EQ(receiver.reorderedCount(), 1U) << "test setup: the buffer is full";
    EXPECT_EQ(receiver.onBundle(entryBundle(4, early(4))), Payloads{early(4)});
    EXPECT_EQ(receiver.reorderedBytes(), config.max_reorder_bytes);
}

// Every chunk starts with the byte the predicate names.
TEST(ReliableStreamUnorderedTest, ChunksInAnyOrderGiveTheWholePayloadOnceAndNeverAChunk) {
    constexpr std::size_t k_chunk = 10;
    std::vector<std::byte> sent = distinctBytes(35);
    for (std::size_t i = 0; i < sent.size(); i += k_chunk) sent[i] = k_early_tag;
    std::vector<std::vector<std::byte>> const wire = chunkedWire(sent, k_chunk);
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < wire.size(); ++i) order.push_back(i);
    do {
        ReliableStream receiver(unorderedConfig());
        Payloads got;
        for (std::size_t i : order) {
            for (auto& p : receiver.onBundle(wire[i])) got.push_back(p);
        }
        ASSERT_EQ(got, Payloads{sent}) << ::testing::PrintToString(order);
        ASSERT_EQ(receiver.earlyDeliveredCount(), 0U);
    } while (std::next_permutation(order.begin(), order.end()));
}

TEST(ReliableStreamUnorderedTest, AnEmptyPayloadOutOfOrderIsBuffered) {
    ReliableStreamConfig config;
    config.unordered = anyBytes;
    ReliableStream receiver(config);
    EXPECT_TRUE(receiver.onBundle(entryBundle(2, {})).empty());
    EXPECT_EQ(receiver.reorderedCount(), 1U);
    EXPECT_EQ(receiver.earlyDeliveredCount(), 0U);
    EXPECT_EQ(receiver.onBundle(entryBundle(1, ordered(1))), (Payloads{ordered(1), {}}));
}

// Only a broken peer puts a whole payload inside a chunked one.
TEST(ReliableStreamUnorderedTest, AnEarlySeqInsideAnUnfinishedPayloadDiscardsThatPayload) {
    for (std::size_t max_payload_bytes : {std::size_t{100}, std::size_t{1}}) {
        SCOPED_TRACE(max_payload_bytes == 1 ? "an oversized one" : "a pending one");
        ReliableStreamConfig config = unorderedConfig();
        config.max_payload_bytes = max_payload_bytes;
        ReliableStream receiver(config);
        std::vector<std::byte> const inside{k_early_tag};
        std::vector<std::byte> const next{k_ordered_tag};
        ASSERT_EQ(receiver.onBundle(entryBundle(2, inside)), Payloads{inside});
        EXPECT_TRUE(receiver.onBundle(bundleOf(0, {{1, true, ordered(1)}})).empty());
        EXPECT_EQ(receiver.deliveredSeq(), 2U);
        EXPECT_EQ(receiver.onBundle(entryBundle(3, next)), Payloads{next});
    }
}

TEST(ReliableStreamUnorderedTest, AForeignBundleDeliversNothingEarly) {
    ReliableStream receiver(unorderedConfig(), 3);
    EXPECT_TRUE(receiver.onBundle(entryBundle(2, early(2))).empty());
    EXPECT_EQ(receiver.earlyDeliveredCount(), 0U);
}

TEST(ReliableStreamUnorderedTest, ResetForgetsTheEarlySeqsAndKeepsTheCount) {
    ReliableStream receiver(unorderedConfig());
    ASSERT_EQ(receiver.onBundle(entryBundle(2, early(2))).size(), 1U);
    receiver.reset();
    EXPECT_EQ(receiver.earlyDeliveredCount(), 1U);
    EXPECT_EQ(receiver.onBundle(entryBundle(2, early(22))), Payloads{early(22)});
    EXPECT_EQ(receiver.earlyDeliveredCount(), 2U);
}

struct LossyRun {
    Payloads sent;
    // The indices into `sent`, in delivery order.
    std::vector<int> delivered;
    std::uint64_t early_count = 0;
};

// 400 numbered payloads, one per tick, some of them named and some chunked, over a link that loses
// 30 % of the datagrams each way and delays each other one by 1 to 8 ticks.
LossyRun runLossy(ReliableStreamConfig const& receiver_config) {
    constexpr int k_count = 400;
    using Link = std::multimap<std::int64_t, std::vector<std::byte>>;
    ReliableStream sender(chunkConfig(12));
    ReliableStream receiver(receiver_config);
    std::mt19937_64 rng(0x5EED);
    Link to_receiver;
    Link to_sender;
    auto const put = [&rng](Link& link, std::int64_t now, Payloads datagrams) {
        for (auto& dg : datagrams) {
            if (rng() % 100 < 30) continue;
            link.emplace(now + 1 + static_cast<std::int64_t>(rng() % 8), std::move(dg));
        }
    };
    auto const take = [](Link& link, std::int64_t now) {
        Payloads out;
        while (!link.empty() && link.begin()->first <= now) {
            out.push_back(std::move(link.begin()->second));
            link.erase(link.begin());
        }
        return out;
    };
    LossyRun run;
    for (std::int64_t t = 0; t < 20'000; ++t) {
        if (t >= k_count && sender.unackedCount() == 0) break;
        if (t < k_count) {
            std::vector<std::byte> bytes{rng() % 2 == 0 ? k_early_tag : k_ordered_tag,
                                         static_cast<std::byte>(t & 0xFF),
                                         static_cast<std::byte>(t >> 8)};
            if (bytes[0] == k_ordered_tag && rng() % 4 == 0) bytes.resize(40, k_early_tag);
            run.sent.push_back(bytes);
            EXPECT_TRUE(sender.send(std::move(bytes)));
        }
        for (auto const& dg : take(to_sender, t)) (void)sender.onBundle(dg);
        put(to_receiver, t, sender.drainOutgoing(t));
        for (auto const& dg : take(to_receiver, t)) {
            for (auto const& got : receiver.onBundle(dg)) {
                int const n =
                    std::to_integer<int>(got.at(1)) + 256 * std::to_integer<int>(got.at(2));
                EXPECT_EQ(got, run.sent.at(static_cast<std::size_t>(n))) << "payload " << n;
                run.delivered.push_back(n);
            }
        }
        put(to_sender, t, receiver.drainOutgoing(t));
    }
    EXPECT_EQ(sender.unackedCount(), 0U);
    run.early_count = receiver.earlyDeliveredCount();
    return run;
}

TEST(ReliableStreamUnorderedTest, UnderLossEveryPayloadComesOnceAndUnnamedOnesAfterAllBefore) {
    LossyRun const run = runLossy(unorderedConfig());
    ASSERT_GT(run.early_count, 0U) << "test setup: the loss made no gap";
    std::set<int> seen;
    for (int n : run.delivered) {
        EXPECT_TRUE(seen.insert(n).second) << "payload " << n << " came twice";
        if (run.sent[static_cast<std::size_t>(n)][0] != k_ordered_tag) continue;
        EXPECT_EQ(std::distance(seen.begin(), seen.find(n)), n)
            << "payload " << n << " came before one sent ahead of it";
    }
    EXPECT_EQ(seen.size(), run.sent.size());
}

TEST(ReliableStreamUnorderedTest, UnderLossWithoutAPredicateEveryPayloadComesInSendOrder) {
    LossyRun const run = runLossy(ReliableStreamConfig{});
    std::vector<int> in_order(run.sent.size());
    std::iota(in_order.begin(), in_order.end(), 0);
    EXPECT_EQ(run.delivered, in_order);
    EXPECT_EQ(run.early_count, 0U);
}

// --- Packing ---

// How many bundles of at most `max_bytes` the entries of `wire` fill when each entry joins the
// open bundle unless that would push its encoded size past `max_bytes`.
std::size_t greedyBundleCount(std::vector<std::vector<std::byte>> const& wire,
                              std::size_t max_bytes) {
    std::size_t count = 0;
    ReliableBundle open;
    bool has_open = false;
    for (auto const& dg : wire) {
        ReliableBundle const b = decodeReliableBundle(dg);
        for (ReliableEntry const& e : b.entries) {
            ReliableBundle trial =
                has_open ? open : ReliableBundle{b.epoch, b.ack, {}, b.received_mask};
            trial.entries.push_back(e);
            if (has_open && encodeReliableBundle(trial).size() > max_bytes) {
                open = ReliableBundle{b.epoch, b.ack, {e}, b.received_mask};
                ++count;
            } else {
                if (!has_open) ++count;
                open = trial;
                has_open = true;
            }
        }
    }
    return count;
}

TEST(ReliableStreamPackingTest, ManyCopiesSplitGreedilyIntoBundlesWithinTheCap) {
    ReliableStreamConfig const config = chunkConfig(40);
    ReliableStream sender(config);
    for (std::uint8_t i = 0; i < 10; ++i) ASSERT_TRUE(sender.send(distinctBytes(12, i)));
    auto const wire = sender.drainOutgoing(0);
    ASSERT_GT(wire.size(), 1U) << "the rig must force a split";
    for (auto const& dg : wire) EXPECT_LE(dg.size(), config.max_bundle_bytes);
    EXPECT_EQ(entrySeqs(wire), ordinalsUpTo(10)) << "each copy once, ascending across bundles";
    EXPECT_EQ(wire.size(), greedyBundleCount(wire, config.max_bundle_bytes));
}

TEST(ReliableStreamPackingTest, ResendsPackWithinTheCapAndEachSeqOnce) {
    ReliableStreamConfig const config = chunkConfig(40);
    ReliableStream sender(config);
    for (std::uint8_t i = 0; i < 10; ++i) ASSERT_TRUE(sender.send(distinctBytes(30, i)));
    (void)sender.drainOutgoing(0);
    auto const wire = sender.drainOutgoing(sender.rtoTicks());
    for (auto const& dg : wire) EXPECT_LE(dg.size(), config.max_bundle_bytes);
    std::vector<std::uint64_t> const seqs = entrySeqs(wire);
    EXPECT_TRUE(std::is_sorted(seqs.begin(), seqs.end()));
    EXPECT_EQ(std::adjacent_find(seqs.begin(), seqs.end()), seqs.end());
    EXPECT_EQ(wire.size(), greedyBundleCount(wire, config.max_bundle_bytes));
}

// --- Ack ---

TEST(ReliableStreamBundleAckTest, CopiesCarryTheOwedAckAndNoBareAckGoesOut) {
    ReliableStream stream(chunkConfig(40));
    ASSERT_EQ(stream.onBundle(entryBundle(1, payload(1))).size(), 1U);
    for (std::uint8_t i = 0; i < 10; ++i) ASSERT_TRUE(stream.send(distinctBytes(12, i)));
    auto const wire = stream.drainOutgoing(0);
    ASSERT_FALSE(wire.empty());
    EXPECT_EQ(entrylessCount(wire), 0U);
    for (auto const& dg : wire) EXPECT_EQ(decodeReliableBundle(dg).ack, stream.deliveredSeq());
}

TEST(ReliableStreamBundleAckTest, AnOwedAckAloneIsExactlyOneBareBundle) {
    ReliableStream stream;
    ASSERT_EQ(stream.onBundle(entryBundle(1, payload(1))).size(), 1U);
    auto const wire = stream.drainOutgoing(0);
    ASSERT_EQ(wire.size(), 1U);
    ReliableBundle const b = decodeReliableBundle(wire[0]);
    EXPECT_TRUE(b.entries.empty());
    EXPECT_EQ(b.ack, 1U);
    EXPECT_TRUE(stream.drainOutgoing(1).empty()) << "the ack was paid";
}

TEST(ReliableStreamBundleAckTest, NoCopyAndNoOwedAckDrainsNothing) {
    ReliableStream stream;
    EXPECT_TRUE(stream.drainOutgoing(0).empty());
    EXPECT_FALSE(stream.drainAck(0).has_value());
}

TEST(ReliableStreamBundleAckTest, ABareBundleMakesNoAckDueSoAckOnlyPeersGoQuiet) {
    ReliableStream a;
    ReliableStream b;
    ASSERT_TRUE(a.send(payload(1)));
    for (auto const& dg : a.drainOutgoing(0)) (void)b.onBundle(dg);
    auto const b_ack = b.drainOutgoing(1);
    ASSERT_EQ(entrylessCount(b_ack), b_ack.size());
    ASSERT_EQ(b_ack.size(), 1U);
    for (auto const& dg : b_ack) (void)a.onBundle(dg);
    EXPECT_TRUE(a.drainOutgoing(2).empty()) << "a bare ack owes no ack back";
    EXPECT_FALSE(a.drainAck(2).has_value());
    EXPECT_TRUE(b.drainOutgoing(2).empty());
}

TEST(ReliableStreamBundleAckTest, ABundleOfOnlyDuplicatesMakesAnAckDue) {
    ReliableStream stream;
    ASSERT_EQ(stream.onBundle(entryBundle(1, payload(1))).size(), 1U);
    ASSERT_TRUE(stream.drainAck(0).has_value());
    EXPECT_TRUE(stream.onBundle(entryBundle(1, payload(1))).empty());
    auto const ack = stream.drainAck(1);
    ASSERT_TRUE(ack.has_value());
    EXPECT_EQ(decodeReliableBundle(*ack).ack, 1U);
}

// --- Epoch ---

std::vector<std::byte> epochBundle(std::uint32_t epoch, std::uint64_t ack,
                                   std::vector<ReliableEntry> entries = {}) {
    return encodeReliableBundle(
        ReliableBundle{.epoch = epoch, .ack = ack, .entries = std::move(entries)});
}

TEST(ReliableStreamEpochTest, AForeignBundleDeliversNothingOwesNoAckAndIsCounted) {
    ReliableStream stream(ReliableStreamConfig{}, 3);
    EXPECT_TRUE(stream.onBundle(epochBundle(4, 0, {{1, false, payload(1)}})).empty());
    EXPECT_EQ(stream.deliveredSeq(), 0U);
    EXPECT_FALSE(stream.drainAck(0).has_value());
    EXPECT_EQ(stream.foreignBundles(), 1U);
    EXPECT_EQ(stream.onBundle(epochBundle(3, 0, {{1, false, payload(1)}})).size(), 1U)
        << "the same entry in the stream's epoch is taken";
    EXPECT_EQ(stream.foreignBundles(), 1U);
}

TEST(ReliableStreamEpochTest, AForeignAckRetiresNothing) {
    ReliableStream stream(ReliableStreamConfig{}, 3);
    ASSERT_TRUE(stream.send(payload(1)));
    (void)stream.drainOutgoing(0);
    (void)stream.onBundle(epochBundle(2, 1));
    EXPECT_EQ(stream.unackedCount(), 1U);
    (void)stream.onBundle(epochBundle(3, 1));
    EXPECT_EQ(stream.unackedCount(), 0U);
}

TEST(ReliableStreamEpochTest, AForeignMaskIsNoEvidenceOfLoss) {
    LostFrontRig rig(rttConfig());
    std::int64_t const rto = rig.sender.rtoTicks();
    ASSERT_EQ(rig.sender.epoch(), 0U);
    (void)rig.sender.onBundle(seqTwoArrived(1));
    EXPECT_EQ(rig.sender.unackedCount(), 2U);
    EXPECT_FALSE(resendTicks(rig.sender, 2, rto - 1).contains(1));
    EXPECT_EQ(rig.sender.foreignBundles(), 1U);
}

TEST(ReliableStreamEpochTest, ResetTakesTheNewEpochForSendingAndKeepsTheCounters) {
    ReliableStreamConfig config;
    config.max_payload_bytes = 4;
    ReliableStream stream(config, 1);
    EXPECT_EQ(stream.epoch(), 1U);
    EXPECT_FALSE(stream.send(distinctBytes(5)));
    (void)stream.onBundle(epochBundle(9, 0));
    stream.reset(7);
    EXPECT_EQ(stream.epoch(), 7U);
    EXPECT_EQ(stream.refusedSends(), 1U);
    EXPECT_EQ(stream.foreignBundles(), 1U);
    ASSERT_TRUE(stream.send(distinctBytes(2)));
    auto const wire = stream.drainOutgoing(0);
    ASSERT_FALSE(wire.empty());
    for (auto const& dg : wire) EXPECT_EQ(decodeReliableBundle(dg).epoch, 7U);
    (void)stream.onBundle(epochBundle(1, 0, {{1, false, distinctBytes(1)}}));
    EXPECT_EQ(stream.foreignBundles(), 2U) << "the old epoch is foreign now";
}

TEST(ReliableStreamReassemblyTest, AnOversizedPayloadWhoseLastChunkOverflowsEndsThere) {
    std::vector<std::byte> const big = distinctBytes(28, 1);
    std::vector<std::byte> const next = distinctBytes(15, 2);
    ReliableStream sender(chunkConfig(10));
    ASSERT_TRUE(sender.send(big));
    ASSERT_TRUE(sender.send(next));
    ReliableStreamConfig small;
    small.max_payload_bytes = 25;
    ASSERT_LT(small.max_payload_bytes, big.size());
    ASSERT_GE(small.max_payload_bytes, 2 * std::size_t{10}) << "only the last chunk overflows";
    ReliableStream receiver(small);
    std::vector<std::vector<std::byte>> got;
    for (auto const& dg : perEntry(sender.drainOutgoing(0))) {
        for (auto& p : receiver.onBundle(dg)) got.push_back(p);
    }
    EXPECT_EQ(got, std::vector<std::vector<std::byte>>{next});
}

TEST(ReliableStreamBundleAckTest, TheMaskOfAnEntryCarryingBundleIsEvidenceOfLoss) {
    LostFrontRig rig(rttConfig());
    (void)rig.sender.onBundle(
        seqTwoArrived(0, {ReliableEntry{.seq = 1, .more = false, .bytes = payload(1)}}));
    std::int64_t const loss_tick = rig.lossTickAfter(ackBundle(0));
    std::int64_t const rto = rig.sender.rtoTicks();
    ASSERT_LT(loss_tick, rto);
    auto const ticks = resendTicks(rig.sender, 3, rto - 1);
    ASSERT_TRUE(ticks.contains(1));
    EXPECT_EQ(ticks.at(1), std::vector<std::int64_t>{loss_tick});
}

TEST(ReliableStreamBundleAckTest, TheAckPiggybackedOnAnEntryCarryingBundleRetires) {
    ReliableStream stream;
    ASSERT_TRUE(stream.send(payload(1)));
    ASSERT_TRUE(stream.send(payload(2)));
    (void)stream.drainOutgoing(0);
    auto const got =
        stream.onBundle(bundleOf(1, {ReliableEntry{.seq = 1, .more = false, .bytes = payload(7)}}));
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(ordinalOf(got[0]), 7U);
    EXPECT_EQ(stream.unackedCount(), 1U);
}

// --- A sample from a resent seq (resent_sample_after_acks) ---

// A timeout short enough that a payload is resent before its ack, with room above it for samples.
ReliableStreamConfig resentSampleConfig(int after_acks) {
    return ReliableStreamConfig{.initial_rto_ticks = 2,
                                .min_rto_ticks = 2,
                                .max_rto_ticks = 100,
                                .resent_sample_after_acks = after_acks};
}

// A sender with one payload in flight at a time. Every step ends with a clocked call, so a sample
// an ack holds is in the estimate when the step returns.
struct AckRowRig {
    ReliableStream sender;
    std::int64_t tick = 0;
    std::uint64_t seq = 0;

    explicit AckRowRig(int after_acks) : sender(resentSampleConfig(after_acks)) {}

    [[nodiscard]] std::optional<double> srtt() const {
        std::optional<RttEstimate> const e = sender.rttEstimate();
        return e ? std::optional<double>{e->srtt_ticks} : std::nullopt;
    }
    // Sends the next payload now, resends it at its timeout and takes its ack `extra` ticks after
    // the resend. Returns whether that fed a sample: its age is above the timeout and so above the
    // smoothed round trip, which a sample therefore raises.
    bool uncleanAck(std::int64_t extra = 1) {
        std::optional<double> const before = srtt();
        sender.send(payload(++seq));
        EXPECT_EQ(entrySeqs(sender.drainOutgoing(tick)), std::vector<std::uint64_t>{seq});
        tick += sender.rtoTicks();
        EXPECT_EQ(entrySeqs(sender.drainOutgoing(tick)), std::vector<std::uint64_t>{seq})
            << "setup: the payload is resent before its ack";
        (void)sender.onBundle(ackBundle(seq));
        tick += extra;
        (void)sender.drainOutgoing(tick);
        return srtt() != before;
    }
    // Sends the next payload and takes its ack one tick later, before any resend.
    void cleanAck() {
        sender.send(payload(++seq));
        EXPECT_EQ(entrySeqs(sender.drainOutgoing(tick)), std::vector<std::uint64_t>{seq});
        (void)sender.onBundle(ackBundle(seq));
        (void)sender.drainOutgoing(++tick);
    }
    // A full row from an empty count: two acks without a sample, the third with one.
    void expectAFullRow() {
        EXPECT_FALSE(uncleanAck()) << "first of the row";
        EXPECT_FALSE(uncleanAck()) << "second of the row";
        EXPECT_TRUE(uncleanAck()) << "third of the row";
    }
};

TEST(ReliableStreamResentSampleTest, TheAckThatCompletesTheRowFeedsASampleAndTheCountStartsOver) {
    AckRowRig rig(3);
    rig.expectAFullRow();
    rig.expectAFullRow();
}

TEST(ReliableStreamResentSampleTest, ACleanAckStartsTheCountOver) {
    AckRowRig rig(3);
    EXPECT_FALSE(rig.uncleanAck());
    EXPECT_FALSE(rig.uncleanAck());
    rig.cleanAck();
    ASSERT_TRUE(rig.srtt().has_value());
    rig.expectAFullRow();
}

TEST(ReliableStreamResentSampleTest, AnOutsideSampleStartsTheCountOver) {
    AckRowRig rig(3);
    EXPECT_FALSE(rig.uncleanAck());
    EXPECT_FALSE(rig.uncleanAck());
    rig.sender.addRttSample(4);
    rig.expectAFullRow();
}

TEST(ReliableStreamResentSampleTest, ResetStartsTheCountOver) {
    AckRowRig rig(3);
    EXPECT_FALSE(rig.uncleanAck());
    EXPECT_FALSE(rig.uncleanAck());
    rig.sender.reset();
    rig.seq = 0;
    rig.expectAFullRow();
}

TEST(ReliableStreamResentSampleTest, AcksThatRetireNothingAreNotCounted) {
    AckRowRig rig(3);
    EXPECT_FALSE(rig.uncleanAck());
    EXPECT_FALSE(rig.uncleanAck());
    for (int i = 0; i < 5; ++i) {
        (void)rig.sender.onBundle(ackBundle(rig.seq));
        (void)rig.sender.drainOutgoing(++rig.tick);
    }
    EXPECT_FALSE(rig.srtt().has_value());
    EXPECT_TRUE(rig.uncleanAck()) << "nor do they start the count over";
}

TEST(ReliableStreamResentSampleTest, AnAckWhoseNewestSeqWasNeverDrainedIsNotCounted) {
    AckRowRig rig(3);
    EXPECT_FALSE(rig.uncleanAck());
    EXPECT_FALSE(rig.uncleanAck());
    rig.sender.send(payload(++rig.seq));
    (void)rig.sender.onBundle(ackBundle(rig.seq));
    ASSERT_EQ(rig.sender.unackedCount(), 0U);
    (void)rig.sender.drainOutgoing(++rig.tick);
    EXPECT_FALSE(rig.srtt().has_value());
    EXPECT_TRUE(rig.uncleanAck()) << "nor does it start the count over";
}

TEST(ReliableStreamResentSampleTest, TheSampleIsTheAgeOfTheNewestRetiredSeq) {
    ReliableStream sender(resentSampleConfig(1));
    sender.send(payload(1));
    (void)sender.drainOutgoing(0);
    sender.send(payload(2));
    (void)sender.drainOutgoing(10);
    std::vector<std::uint64_t> const resent = entrySeqs(sender.drainOutgoing(30));
    ASSERT_EQ(std::count(resent.begin(), resent.end(), 2U), 1) << "setup: seq 2 is resent too";
    (void)sender.onBundle(ackBundle(2));
    (void)sender.drainOutgoing(35);

    ReliableStream fed(resentSampleConfig(1));
    fed.addRttSample(35 - 10);
    ASSERT_TRUE(sender.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->srtt_ticks, fed.rttEstimate()->srtt_ticks);
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->rttvar_ticks, fed.rttEstimate()->rttvar_ticks);
}

TEST(ReliableStreamResentSampleTest, TheTimeoutAfterItLiesAboveTheAgeOfTheAckedSeq) {
    // The first sample of a stream, and one far above a settled estimate.
    for (bool settled : {false, true}) {
        for (std::int64_t extra : {1, 10, 60}) {
            AckRowRig rig(1);
            if (settled) {
                for (int i = 0; i < 50; ++i) rig.sender.addRttSample(5);
            }
            std::int64_t const age = rig.sender.rtoTicks() + extra;
            ASSERT_TRUE(rig.uncleanAck(extra));
            EXPECT_GT(rig.sender.rtoTicks(), age) << "settled " << settled << " extra " << extra;
        }
    }
}

TEST(ReliableStreamResentSampleTest, AtZeroNoNumberOfUncleanAcksFeedsASample) {
    AckRowRig rig(0);
    for (int i = 0; i < 100; ++i) EXPECT_FALSE(rig.uncleanAck()) << "ack " << i;
    EXPECT_FALSE(rig.srtt().has_value());
    EXPECT_EQ(rig.sender.rtoTicks(), resentSampleConfig(0).initial_rto_ticks);
}

// --- resent_sample_after_acks over a whole link ---

// The timeouts of a host's joiner stream, whose initial one lies below most round trips.
ReliableStreamConfig shortTimeoutConfig(int after_acks) {
    return ReliableStreamConfig{.initial_rto_ticks = 5,
                                .min_rto_ticks = 3,
                                .max_rto_ticks = 100,
                                .resent_sample_after_acks = after_acks};
}

// A sender's payloads over a link. The round trip is the ticks between a first send and the call
// that sees its ack; ticks in [outage_from, outage_to) lose every datagram.
struct LinkScript {
    std::int64_t round_trip = 0;
    std::int64_t payload_every = 5;
    std::int64_t payload_ticks = 1500;
    // From `rise_at` on the round trip is `risen_round_trip`.
    std::optional<std::int64_t> rise_at;
    std::int64_t risen_round_trip = 0;
    std::uint64_t loss_percent = 0;
    std::int64_t outage_from = 0;
    std::int64_t outage_to = 0;
    // Feeds the true round trip through addRttSample this often, except for what an outage would
    // have lost; 0: never.
    std::int64_t outside_sample_every = 0;
};

struct LinkRun {
    // What each tick's drainOutgoing returned.
    std::vector<std::vector<std::vector<std::byte>>> wire;
    std::map<std::uint64_t, int> copies;
    // The last tick at which a seq went out that had gone out before.
    std::int64_t last_resend = -1;
    std::uint64_t sent = 0;
    std::vector<std::uint64_t> delivered;
    std::size_t lost = 0;
    std::size_t unacked = 0;
};

// Runs `script` until every payload is acked, or for 5000 ticks after the last payload.
LinkRun runLink(ReliableStreamConfig const& config, LinkScript const& script) {
    ReliableStream sender(config);
    ReliableStream receiver;
    std::mt19937_64 rng(0xD31A7);
    std::deque<std::pair<std::int64_t, std::vector<std::byte>>> acks;
    LinkRun run;
    for (std::int64_t t = 0; t < script.payload_ticks + 5000; ++t) {
        if (t >= script.payload_ticks && sender.unackedCount() == 0) break;
        std::int64_t const round_trip =
            script.rise_at && t >= *script.rise_at ? script.risen_round_trip : script.round_trip;
        auto const loses = [&] {
            bool const lost = (t >= script.outage_from && t < script.outage_to) ||
                              rng() % 100 < script.loss_percent;
            if (lost) ++run.lost;
            return lost;
        };
        while (!acks.empty() && acks.front().first <= t) {
            (void)sender.onBundle(acks.front().second);
            acks.pop_front();
        }
        if (script.outside_sample_every > 0 && t % script.outside_sample_every == 0 &&
            (t < script.outage_from || t >= script.outage_to + round_trip)) {
            sender.addRttSample(round_trip);
        }
        if (t < script.payload_ticks && t % script.payload_every == 0) {
            EXPECT_TRUE(sender.send(payload(++run.sent)));
        }
        run.wire.push_back(sender.drainOutgoing(t));
        for (std::uint64_t seq : entrySeqs(run.wire.back())) {
            if (++run.copies[seq] > 1) run.last_resend = t;
        }
        for (std::vector<std::byte> const& dg : run.wire.back()) {
            if (loses()) continue;
            for (auto const& inner : receiver.onBundle(dg)) {
                run.delivered.push_back(ordinalOf(inner));
            }
        }
        for (std::vector<std::byte>& ack : receiver.drainOutgoing(t)) {
            if (!loses()) acks.emplace_back(t + round_trip, std::move(ack));
        }
    }
    run.unacked = sender.unackedCount();
    return run;
}

constexpr int k_row = 16;

void expectNoResendFrom(LinkScript const& script, std::int64_t tick) {
    SCOPED_TRACE(::testing::Message()
                 << "round trip " << script.round_trip << " -> " << script.risen_round_trip
                 << ", a payload every " << script.payload_every);
    ASSERT_GT(script.payload_ticks, tick) << "setup: payloads still go out after that tick";
    LinkRun const run = runLink(shortTimeoutConfig(k_row), script);
    EXPECT_LT(run.last_resend, tick);
    EXPECT_EQ(run.delivered, ordinalsUpTo(run.sent));
    EXPECT_EQ(run.unacked, 0U);
}

TEST(ReliableStreamResentSampleLinkTest, ALosslessLinkStopsResendingAtEveryRoundTripBelowTheCap) {
    for (std::int64_t r = 1; r <= 99; ++r) expectNoResendFrom({.round_trip = r}, 400);
}

TEST(ReliableStreamResentSampleLinkTest, ALosslessLinkStopsResendingAtOtherPayloadSpacings) {
    for (std::int64_t r : {1, 5, 6, 12, 28, 40, 99}) {
        expectNoResendFrom({.round_trip = r, .payload_every = 1}, 400);
        expectNoResendFrom({.round_trip = r, .payload_every = 10}, 600);
    }
}

TEST(ReliableStreamResentSampleLinkTest, AtZeroALongRoundTripKeepsResending) {
    LinkScript const script{.round_trip = 28};
    LinkRun const run = runLink(shortTimeoutConfig(0), script);
    EXPECT_GE(run.last_resend, script.payload_ticks - script.payload_every);
}

TEST(ReliableStreamResentSampleLinkTest, ResendingStopsAgainAfterTheRoundTripRises) {
    constexpr std::int64_t k_rise = 600;
    for (auto const& [from, to] :
         std::vector<std::pair<std::int64_t, std::int64_t>>{{5, 12}, {10, 20}, {20, 95}}) {
        expectNoResendFrom({.round_trip = from,
                            .payload_ticks = k_rise + 2000,
                            .rise_at = k_rise,
                            .risen_round_trip = to},
                           k_rise + 1000);
    }
}

TEST(ReliableStreamResentSampleLinkTest, WithOutsideSamplesTheSettingChangesNoBundle) {
    for (std::int64_t r : {12, 28}) {
        for (bool outage : {false, true}) {
            LinkScript script{.round_trip = r, .loss_percent = 5, .outside_sample_every = 5};
            if (outage) {
                script.outage_from = 500;
                script.outage_to = 600;
            }
            LinkRun const off = runLink(shortTimeoutConfig(0), script);
            LinkRun const on = runLink(shortTimeoutConfig(k_row), script);
            ASSERT_GT(off.lost, 0U);
            ASSERT_GE(off.last_resend, 0) << "setup: the loss causes resends";
            EXPECT_TRUE(on.wire == off.wire) << "round trip " << r << ", outage " << outage;
        }
    }
}

TEST(ReliableStreamResentSampleLinkTest, UnderLossEveryPayloadArrivesOnceInOrder) {
    for (std::int64_t r : {12, 28}) {
        LinkRun const run =
            runLink(shortTimeoutConfig(k_row), {.round_trip = r, .loss_percent = 10});
        ASSERT_GT(run.lost, 0U);
        EXPECT_EQ(run.delivered, ordinalsUpTo(run.sent)) << "round trip " << r;
        EXPECT_EQ(run.unacked, 0U) << "round trip " << r;
    }
}

// --- The ack unit a receiver sends ---

// The mask of an ack unit with cumulative ack `ack` that names `seqs`.
std::uint32_t maskOf(std::uint64_t ack, std::vector<std::uint64_t> const& seqs) {
    std::uint32_t mask = 0;
    for (std::uint64_t seq : seqs) mask |= std::uint32_t{1} << (seq - ack - 2);
    return mask;
}

ReliableAck unitOf(std::vector<std::byte> const& datagram) {
    ReliableBundle const b = decodeReliableBundle(datagram);
    return {.epoch = b.epoch, .ack = b.ack, .received_mask = b.received_mask};
}

// Hands `stream` a whole payload at `seq` and returns the ack unit it then owes.
ReliableAck unitAfter(ReliableStream& stream, std::uint64_t seq) {
    (void)stream.onBundle(entryBundle(seq, payload(seq)));
    std::optional<std::vector<std::byte>> const ack = stream.drainAck(0);
    if (!ack) {
        ADD_FAILURE() << "no ack owed after seq " << seq;
        return {};
    }
    return unitOf(*ack);
}

TEST(ReliableStreamAckUnitTest, TheMaskNamesWhatArrivedPastTheGapAndMovesWithTheAck) {
    ReliableStream receiver;
    EXPECT_EQ(unitAfter(receiver, 1), (ReliableAck{.ack = 1, .received_mask = 0}));
    EXPECT_EQ(unitAfter(receiver, 3), (ReliableAck{.ack = 1, .received_mask = maskOf(1, {3})}));
    EXPECT_EQ(unitAfter(receiver, 5), (ReliableAck{.ack = 1, .received_mask = maskOf(1, {3, 5})}));
    EXPECT_EQ(unitAfter(receiver, 2), (ReliableAck{.ack = 3, .received_mask = maskOf(3, {5})}));
    EXPECT_EQ(unitAfter(receiver, 4), (ReliableAck{.ack = 5, .received_mask = 0}));
}

TEST(ReliableStreamAckUnitTest, ASeqPastTheLastMaskBitIsNamedOnceTheAckHasMovedUp) {
    std::uint64_t const last = 1 + 1 + k_reliable_ack_mask_bits;
    std::uint32_t const top_bit = std::uint32_t{1} << (k_reliable_ack_mask_bits - 1);
    ReliableStream receiver;
    (void)unitAfter(receiver, 1);
    EXPECT_EQ(unitAfter(receiver, last + 1).received_mask, 0U);
    EXPECT_EQ(unitAfter(receiver, last).received_mask, top_bit);
    ReliableAck const moved = unitAfter(receiver, 2);
    EXPECT_EQ(moved.ack, 2U);
    EXPECT_EQ(moved.received_mask, top_bit | (top_bit >> 1));
}

TEST(ReliableStreamAckUnitTest, APayloadReturnedEarlyIsNamedLikeABufferedOne) {
    ReliableStream receiver(unorderedConfig());
    ASSERT_EQ(receiver.onBundle(entryBundle(2, early(2))).size(), 1U);
    ASSERT_TRUE(receiver.onBundle(entryBundle(4, ordered(4))).empty());
    auto const ack = receiver.drainAck(0);
    ASSERT_TRUE(ack.has_value());
    EXPECT_EQ(unitOf(*ack), (ReliableAck{.ack = 0, .received_mask = maskOf(0, {2, 4})}));
}

TEST(ReliableStreamAckUnitTest, ADroppedEntryIsNotNamed) {
    ReliableStream window(ReliableStreamConfig{.receive_window = 8});
    EXPECT_EQ(unitAfter(window, 9).received_mask, 0U);
    EXPECT_EQ(unitAfter(window, 8).received_mask, maskOf(0, {8}));

    ReliableStream bytes(ReliableStreamConfig{.max_reorder_bytes = payload(1).size()});
    EXPECT_EQ(unitAfter(bytes, 3).received_mask, maskOf(0, {3}));
    EXPECT_EQ(unitAfter(bytes, 4).received_mask, maskOf(0, {3}));
}

// A stream with 40-byte chunks that has every seq the mask can name and misses seq 1.
ReliableStream fullMaskStream() {
    ReliableStream stream(chunkConfig(40), 5);
    std::vector<ReliableEntry> entries;
    for (std::uint64_t i = 0; i < k_reliable_ack_mask_bits; ++i) {
        entries.push_back(whole(2 + i, payload(2 + i)));
    }
    (void)stream.onBundle(
        encodeReliableBundle(ReliableBundle{.epoch = 5, .ack = 0, .entries = std::move(entries)}));
    return stream;
}

TEST(ReliableStreamAckUnitTest, EveryKindOfBundleCarriesTheSameUnitWithinTheSizeCap) {
    std::size_t const max_bytes = chunkConfig(40).max_bundle_bytes;
    ReliableAck const expected{.epoch = 5, .ack = 0, .received_mask = ~std::uint32_t{0}};

    ReliableStream answering = fullMaskStream();
    auto const ack = answering.drainAck(0);
    ASSERT_TRUE(ack.has_value());
    EXPECT_EQ(unitOf(*ack), expected);

    ReliableStream idle = fullMaskStream();
    auto const bare = idle.drainOutgoing(0);
    ASSERT_EQ(bare.size(), 1U);
    EXPECT_EQ(entrylessCount(bare), 1U);
    EXPECT_EQ(unitOf(bare[0]), expected);

    ReliableStream sending = fullMaskStream();
    for (std::uint8_t i = 0; i < 10; ++i) ASSERT_TRUE(sending.send(distinctBytes(12, i)));
    ASSERT_TRUE(sending.send(distinctBytes(40)));
    auto const wire = sending.drainOutgoing(0);
    ASSERT_GT(wire.size(), 1U) << "the rig must force a split";
    EXPECT_EQ(entrySeqs(wire), ordinalsUpTo(11));
    EXPECT_EQ(wire.size(), greedyBundleCount(wire, max_bytes));
    for (auto const& dg : wire) {
        EXPECT_EQ(unitOf(dg), expected);
        EXPECT_LE(dg.size(), max_bytes);
    }
}

TEST(ReliableStreamAckUnitTest, AnOpenGapOwesNoSecondAckAndAMaskAloneOwesNone) {
    ReliableStream stream;
    (void)unitAfter(stream, 2);
    EXPECT_TRUE(stream.drainOutgoing(1).empty());
    (void)stream.onBundle(encodeReliableBundle(ReliableBundle{.received_mask = 1}));
    EXPECT_FALSE(stream.drainAck(2).has_value());
}

// --- What a mask does to the sender ---

// A bare bundle of epoch 0 with cumulative ack `ack` whose mask names `seqs`.
std::vector<std::byte> selectiveAck(std::uint64_t ack, std::vector<std::uint64_t> const& seqs) {
    return encodeReliableBundle(
        ReliableBundle{.epoch = 0, .ack = ack, .entries = {}, .received_mask = maskOf(ack, seqs)});
}

std::vector<std::uint64_t> seqRange(std::uint64_t first, std::uint64_t last) {
    std::vector<std::uint64_t> seqs;
    for (std::uint64_t seq = first; seq <= last; ++seq) seqs.push_back(seq);
    return seqs;
}

// Sends `count` payloads and drains them at `tick`.
void sendAt(ReliableStream& sender, std::int64_t tick, int count = 1) {
    for (int i = 0; i < count; ++i) ASSERT_TRUE(sender.send(payload(1)));
    (void)sender.drainOutgoing(tick);
}

// A timeout no test reaches.
ReliableStreamConfig farTimeoutConfig() {
    return ReliableStreamConfig{
        .initial_rto_ticks = 1000, .min_rto_ticks = 1000, .max_rto_ticks = 1000};
}

TEST(ReliableStreamSelectiveAckTest, OnlyTheMissingSeqIsSentAgain) {
    ReliableStream sender(rttConfig());
    sendAt(sender, 0, 5);
    (void)sender.onBundle(selectiveAck(0, {2, 3, 4, 5}));
    EXPECT_EQ(sender.unackedCount(), 1U);
    auto const ticks = resendTicks(sender, 1, 500);
    EXPECT_EQ(ticks.size(), 1U);
    EXPECT_TRUE(ticks.contains(1));
}

TEST(ReliableStreamSelectiveAckTest, RoomCountsTheSpanAndReturnsWholeWhenTheGapIsAcked) {
    ReliableStream sender(ReliableStreamConfig{.max_outbox = 8});
    sendAt(sender, 0, 5);
    (void)sender.onBundle(selectiveAck(0, {2, 3, 4, 5}));
    EXPECT_EQ(sender.outboxRoom(), 3U) << "masked seqs behind a gap free nothing";
    sendAt(sender, 1, 3);
    EXPECT_FALSE(sender.send(payload(9)));
    EXPECT_EQ(sender.unackedCount(), 4U);

    (void)sender.onBundle(ackBundle(1));
    EXPECT_EQ(sender.unackedCount(), 3U);
    EXPECT_EQ(sender.outboxRoom(), 5U) << "seqs 6 to 8 are left";
}

TEST(ReliableStreamSelectiveAckTest, APeerThatOnlyEverSendsMasksStopsTheSenderAtTheOutboxCap) {
    ReliableStreamConfig config = farTimeoutConfig();
    config.max_outbox = 40;
    ReliableStream sender(config);
    std::size_t accepted = 0;
    for (std::int64_t t = 0; t < 100; ++t) {
        if (sender.send(payload(1))) ++accepted;
        (void)sender.drainOutgoing(t);
        (void)sender.onBundle(selectiveAck(0, seqRange(2, 1 + k_reliable_ack_mask_bits)));
    }
    EXPECT_EQ(accepted, config.max_outbox);
    EXPECT_EQ(sender.unackedCount(), config.max_outbox - k_reliable_ack_mask_bits);
}

TEST(ReliableStreamSelectiveAckTest, BitsForSeqsThatNeverWentOutOrAreRetiredChangeNothing) {
    ReliableStream sender(farTimeoutConfig());
    sendAt(sender, 0, 2);
    (void)sender.onBundle(selectiveAck(0, {2}));
    (void)sender.drainOutgoing(4);
    ASSERT_TRUE(sender.rttEstimate().has_value());
    double const srtt = sender.rttEstimate()->srtt_ticks;
    // Seq 3 is queued but not drained, 4 not queued.
    ASSERT_TRUE(sender.send(payload(3)));
    std::size_t const room = sender.outboxRoom();
    (void)sender.onBundle(selectiveAck(0, {2, 3, 4}));
    EXPECT_EQ(sender.unackedCount(), 2U);
    EXPECT_EQ(sender.outboxRoom(), room);

    ASSERT_TRUE(sender.send(payload(4)));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(5)), (std::vector<std::uint64_t>{3, 4}));
    EXPECT_EQ(sender.unackedCount(), 3U);
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->srtt_ticks, srtt);
}

TEST(ReliableStreamSelectiveAckTest, AnAckOfTheLargestSeqWithAFullMaskRetiresTheQueue) {
    ReliableStream sender(farTimeoutConfig());
    sendAt(sender, 0, 2);
    (void)sender.onBundle(encodeReliableBundle(
        ReliableBundle{.ack = ~std::uint64_t{0}, .received_mask = ~std::uint32_t{0}}));
    EXPECT_EQ(sender.unackedCount(), 0U);
    ASSERT_TRUE(sender.send(payload(3)));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(1)), std::vector<std::uint64_t>{3});
}

TEST(ReliableStreamSelectiveAckTest, AnOlderUnitRetiresWhatItNamesAndBringsNothingBack) {
    ReliableStream sender(farTimeoutConfig());
    sendAt(sender, 0, 5);
    (void)sender.onBundle(ackBundle(2));
    ASSERT_EQ(sender.unackedCount(), 3U);
    (void)sender.onBundle(selectiveAck(0, {4}));
    EXPECT_EQ(sender.unackedCount(), 2U);
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(1000)), (std::vector<std::uint64_t>{3, 5}));
}

TEST(ReliableStreamSelectiveAckTest, AMaskedSeqGetsNoEarlyAndNoRideAlongCopy) {
    ReliableStream sender(rideConfig(true));
    sendAt(sender, 0, 2);
    (void)sender.onBundle(selectiveAck(0, {2}));
    auto ticks = resendTicks(sender, 1, 9);
    EXPECT_FALSE(ticks.contains(2)) << "early copies";
    ASSERT_TRUE(sender.send(payload(3)));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(10)), (std::vector<std::uint64_t>{1, 3}));
}

TEST(ReliableStreamSelectiveAckTest, TheOldestUnackedSeqIsTheMissingOneNotAMaskedOne) {
    ReliableStream sender(farTimeoutConfig());
    for (std::int64_t t : {3, 5, 7, 9}) sendAt(sender, t);
    (void)sender.onBundle(selectiveAck(0, {2, 3}));
    EXPECT_EQ(sender.oldestUnackedFirstSent(), std::optional<std::int64_t>{3});
    (void)sender.onBundle(ackBundle(1));
    EXPECT_EQ(sender.oldestUnackedFirstSent(), std::optional<std::int64_t>{9})
        << "seqs 2 and 3 were retired by the mask";
}

TEST(ReliableStreamSelectiveAckTest, AnAckThatRetiresOnlyMaskedSeqsResetsTheBackoff) {
    ReliableStream sender(
        ReliableStreamConfig{.initial_rto_ticks = 8, .min_rto_ticks = 8, .max_rto_ticks = 100});
    sendAt(sender, 0, 2);
    std::vector<std::int64_t> const before = resendTicks(sender, 1, 40).at(1);
    ASSERT_GE(before.size(), 2U);
    ASSERT_GT(before[1] - before[0], sender.rtoTicks()) << "setup: the timeout has backed off";

    (void)sender.onBundle(selectiveAck(0, {2}));
    auto const after = resendTicks(sender, 41, 200);
    ASSERT_TRUE(after.contains(1));
    EXPECT_EQ(after.at(1).front(), std::max<std::int64_t>(41, before.back() + sender.rtoTicks()));
}

// --- Karn's rule over one ack unit ---

TEST(ReliableStreamKarnTest, AUnitIsTimedFromTheHighestSeqItRetires) {
    // Masked seqs only, then a cumulative and a masked part together.
    for (std::vector<std::byte> const& unit : {selectiveAck(0, {2, 3}), selectiveAck(1, {3})}) {
        ReliableStream sender(farTimeoutConfig());
        for (std::int64_t t : {0, 3, 5}) sendAt(sender, t);
        (void)sender.onBundle(unit);
        (void)sender.drainOutgoing(12);
        ASSERT_TRUE(sender.rttEstimate().has_value());
        EXPECT_DOUBLE_EQ(sender.rttEstimate()->srtt_ticks, 12.0 - 5.0);
    }
}

TEST(ReliableStreamKarnTest, AUnitWithOneResentSeqFeedsNothing) {
    // The resent seqs 1 and 2 in the cumulative part, then in the mask; seq 3 is clean.
    for (std::vector<std::byte> const& unit : {selectiveAck(1, {3}), selectiveAck(0, {2, 3})}) {
        ReliableStream sender(
            ReliableStreamConfig{.initial_rto_ticks = 2, .min_rto_ticks = 2, .max_rto_ticks = 2});
        sendAt(sender, 0, 2);
        ASSERT_EQ(entrySeqs(sender.drainOutgoing(2)), (std::vector<std::uint64_t>{1, 2}));
        sendAt(sender, 3);
        (void)sender.onBundle(unit);
        (void)sender.drainOutgoing(4);
        EXPECT_FALSE(sender.rttEstimate().has_value());
    }
}

TEST(ReliableStreamResentSampleTest, AUnitCountsOnceHoweverManySeqsItRetires) {
    ReliableStream sender(resentSampleConfig(2));
    sendAt(sender, 0, 6);
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(2)).size(), 6U) << "setup: every seq is resent";
    (void)sender.onBundle(selectiveAck(1, {3, 4, 5}));
    (void)sender.drainOutgoing(3);
    EXPECT_FALSE(sender.rttEstimate().has_value());
    (void)sender.onBundle(ackBundle(6));
    (void)sender.drainOutgoing(4);
    EXPECT_TRUE(sender.rttEstimate().has_value());
}

// --- An ack unit outside a bundle (onAck, takeAck) ---

std::vector<std::byte> bareBundle(ReliableAck const& unit) {
    return encodeReliableBundle(
        ReliableBundle{.epoch = unit.epoch, .ack = unit.ack, .received_mask = unit.received_mask});
}

// Everything the public accessors and the next drains tell about a sender.
void expectSameSender(ReliableStream& a, ReliableStream& b, std::int64_t from_tick) {
    EXPECT_EQ(a.unackedCount(), b.unackedCount());
    EXPECT_EQ(a.outboxRoom(), b.outboxRoom());
    EXPECT_EQ(a.oldestUnackedFirstSent(), b.oldestUnackedFirstSent());
    EXPECT_EQ(a.foreignBundles(), b.foreignBundles());
    for (std::int64_t t = from_tick; t < from_tick + 60; ++t) {
        EXPECT_EQ(a.drainOutgoing(t), b.drainOutgoing(t)) << "tick " << t;
        ASSERT_EQ(a.rttEstimate().has_value(), b.rttEstimate().has_value()) << "tick " << t;
        if (a.rttEstimate()) {
            EXPECT_DOUBLE_EQ(a.rttEstimate()->srtt_ticks, b.rttEstimate()->srtt_ticks);
            EXPECT_DOUBLE_EQ(a.rttEstimate()->rttvar_ticks, b.rttEstimate()->rttvar_ticks);
        }
    }
}

TEST(ReliableStreamOnAckTest, LeavesTheStateABareBundleWithTheSameUnitLeaves) {
    ReliableAck const cumulative{.ack = 2};
    ReliableAck const masked{.ack = 0, .received_mask = maskOf(0, {3, 5})};
    ReliableAck const both{.ack = 2, .received_mask = maskOf(2, {4, 6})};
    ReliableAck const largest{.ack = ~std::uint64_t{0}, .received_mask = ~std::uint32_t{0}};
    ReliableAck const past_the_newest{.ack = 40, .received_mask = 1};
    ReliableAck const never_sent{.ack = 0, .received_mask = maskOf(0, {7, 8, 30})};
    std::vector<std::vector<ReliableAck>> const cases{
        {cumulative},   {masked},
        {both},         {both, cumulative},
        {both, masked}, {both, both},
        {largest},      {past_the_newest},
        {never_sent},   {{.epoch = 9, .ack = 6}},
    };
    for (std::size_t i = 0; i < cases.size(); ++i) {
        SCOPED_TRACE(i);
        ReliableStream by_unit;
        ReliableStream by_bundle;
        for (ReliableStream* s : {&by_unit, &by_bundle}) {
            for (std::int64_t t : {0, 1, 2}) sendAt(*s, t, 2);
            ASSERT_TRUE(s->send(payload(7)));  // queued, never sent
        }
        for (ReliableAck const& unit : cases[i]) {
            by_unit.onAck(unit);
            (void)by_bundle.onBundle(bareBundle(unit));
        }
        expectSameSender(by_unit, by_bundle, 5);
    }
}

TEST(ReliableStreamOnAckTest, RetiresWhatTheUnitNames) {
    ReliableStream sender(farTimeoutConfig());
    sendAt(sender, 0, 5);
    sender.onAck({.ack = 1, .received_mask = maskOf(1, {4})});
    EXPECT_EQ(sender.unackedCount(), 3U);
    sender.onAck({.ack = 1, .received_mask = maskOf(1, {4})});
    EXPECT_EQ(sender.unackedCount(), 3U) << "the same unit twice";
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(1000)), (std::vector<std::uint64_t>{2, 3, 5}));
}

TEST(ReliableStreamOnAckTest, NeverMakesAnAckDue) {
    ReliableStream stream;
    sendAt(stream, 0, 2);
    stream.onAck({.ack = 1});
    stream.onAck({.ack = 1, .received_mask = 1});
    stream.onAck({.epoch = 3, .ack = 2});
    EXPECT_FALSE(stream.drainAck(1).has_value());
    EXPECT_TRUE(stream.drainOutgoing(1).empty());
}

TEST(ReliableStreamOnAckTest, AForeignUnitIsOnlyCounted) {
    ReliableStream stream(farTimeoutConfig(), 7);
    sendAt(stream, 0, 3);
    std::size_t const room = stream.outboxRoom();
    stream.onAck({.epoch = 6, .ack = 3, .received_mask = ~std::uint32_t{0}});
    EXPECT_EQ(stream.foreignBundles(), 1U);
    EXPECT_EQ(stream.unackedCount(), 3U);
    EXPECT_EQ(stream.outboxRoom(), room);
    (void)stream.drainOutgoing(4);
    EXPECT_FALSE(stream.rttEstimate().has_value());
    stream.onAck({.epoch = 7, .ack = 3});
    EXPECT_EQ(stream.foreignBundles(), 1U);
    EXPECT_EQ(stream.unackedCount(), 0U);
}

TEST(ReliableStreamTakeAckTest, ReturnsTheUnitABundleCarriesAndSettlesTheDebt) {
    ReliableAck const expected{.epoch = 5, .ack = 0, .received_mask = ~std::uint32_t{0}};
    ReliableStream stream = fullMaskStream();
    EXPECT_EQ(stream.takeAck(0), expected);
    EXPECT_FALSE(stream.drainAck(0).has_value());
    EXPECT_TRUE(stream.drainOutgoing(0).empty());
    EXPECT_EQ(stream.takeAck(1), expected) << "none owed, the same unit";
}

TEST(ReliableStreamTakeAckTest, AFurtherBundleWithEntriesOwesAnAckAgain) {
    ReliableStream stream;
    (void)stream.onBundle(entryBundle(1, payload(1)));
    EXPECT_EQ(stream.takeAck(0), (ReliableAck{.ack = 1}));
    (void)stream.onBundle(entryBundle(2, payload(2)));
    auto const bare = stream.drainOutgoing(1);
    ASSERT_EQ(bare.size(), 1U);
    EXPECT_EQ(unitOf(bare[0]), (ReliableAck{.ack = 2}));
}

TEST(ReliableStreamTakeAckTest, AQueuedPayloadIsStillSentByTheNextDrain) {
    ReliableStream stream;
    (void)stream.onBundle(entryBundle(1, payload(1)));
    ASSERT_TRUE(stream.send(payload(9)));
    EXPECT_EQ(stream.takeAck(3).ack, 1U);
    EXPECT_FALSE(stream.oldestUnackedFirstSent().has_value()) << "takeAck sent no copy";
    auto const wire = stream.drainOutgoing(3);
    EXPECT_EQ(entrySeqs(wire), std::vector<std::uint64_t>{1});
    EXPECT_EQ(entrylessCount(wire), 0U);
}

TEST(ReliableStreamTakeAckTest, FeedsAHeldSampleOnce) {
    ReliableStream sender(farTimeoutConfig());
    sendAt(sender, 0);
    sender.onAck({.ack = 1});
    EXPECT_FALSE(sender.rttEstimate().has_value()) << "held until a clocked call";
    (void)sender.takeAck(8);
    ASSERT_TRUE(sender.rttEstimate().has_value());
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->srtt_ticks, 8.0);
    double const rttvar = sender.rttEstimate()->rttvar_ticks;
    (void)sender.takeAck(20);
    (void)sender.drainOutgoing(30);
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->srtt_ticks, 8.0);
    EXPECT_DOUBLE_EQ(sender.rttEstimate()->rttvar_ticks, rttvar);
}

// --- Loss by evidence and by age (rule 3) ---

constexpr std::int64_t k_evidence = k_reliable_loss_evidence_ticks;

// A sender whose round-trip estimate keeps the age threshold out of a test's reach.
ReliableStream evidenceOnlySender(std::size_t max_resends_per_drain = 16) {
    ReliableStreamConfig config = farTimeoutConfig();
    config.max_resends_per_drain = max_resends_per_drain;
    ReliableStream sender(config);
    sender.addRttSample(500);
    return sender;
}

// Sends one payload at each of the `count` ticks from `from`.
void sendOnePerTick(ReliableStream& sender, std::int64_t from, std::int64_t count) {
    for (std::int64_t t = from; t < from + count; ++t) sendAt(sender, t);
}

TEST(ReliableStreamLossResendTest, EnoughLaterAckedTicksResendAtTheNextDrainEachTimeAnew) {
    ReliableStream sender = evidenceOnlySender();
    sendAt(sender, 0);
    std::int64_t now = 0;
    std::uint64_t newest = 1;
    for (int round = 0; round < 3; ++round) {
        SCOPED_TRACE(round);
        sendOnePerTick(sender, now + 1, k_evidence);
        now += k_evidence;
        newest += static_cast<std::uint64_t>(k_evidence);
        (void)sender.onBundle(selectiveAck(0, seqRange(2, newest - 1)));
        EXPECT_TRUE(sender.drainOutgoing(++now).empty()) << "one tick short";
        (void)sender.onBundle(selectiveAck(0, seqRange(2, newest)));
        EXPECT_EQ(entrySeqs(sender.drainOutgoing(++now)), std::vector<std::uint64_t>{1});
        for (int i = 0; i < 5; ++i) {
            EXPECT_TRUE(sender.drainOutgoing(++now).empty()) << "the same evidence again";
        }
    }
}

TEST(ReliableStreamLossResendTest, SeqsOfOneLaterTickAreOnePieceOfEvidence) {
    ReliableStream sender = evidenceOnlySender();
    sendAt(sender, 0);
    sendAt(sender, 1, 10);
    (void)sender.onBundle(selectiveAck(0, seqRange(2, 11)));
    EXPECT_TRUE(resendTicks(sender, 2, 50).empty());
}

TEST(ReliableStreamLossResendTest, SeqsFirstSentBeforeTheLastCopyAreNoEvidence) {
    ReliableStream sender = evidenceOnlySender();
    sendAt(sender, 0);
    sendOnePerTick(sender, 1, 2 * k_evidence);
    std::uint64_t const half = 1 + static_cast<std::uint64_t>(k_evidence);
    std::uint64_t const all = 1 + static_cast<std::uint64_t>(2 * k_evidence);
    std::int64_t const now = 2 * k_evidence + 1;
    (void)sender.onBundle(selectiveAck(0, seqRange(2, half)));
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(now)), std::vector<std::uint64_t>{1});
    (void)sender.onBundle(selectiveAck(0, seqRange(2, all)));
    EXPECT_TRUE(resendTicks(sender, now + 1, now + 50).empty());
}

TEST(ReliableStreamLossResendTest, EveryLostSeqIsResentNotOnlyTheFront) {
    ReliableStream sender = evidenceOnlySender();
    sendOnePerTick(sender, 0, 3 + k_evidence);
    std::vector<std::uint64_t> arrived = seqRange(4, 3 + static_cast<std::uint64_t>(k_evidence));
    arrived.push_back(2);
    (void)sender.onBundle(selectiveAck(0, arrived));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(3 + k_evidence)), (std::vector<std::uint64_t>{1, 3}));
}

// At exactly the threshold there is no copy, one tick past it there is one.
TEST(ReliableStreamLossResendTest, OneLaterAckedTickIsEnoughPastTheAgeThreshold) {
    ReliableStream sender(farTimeoutConfig());
    sendAt(sender, 0);
    sendAt(sender, 1);
    (void)sender.onBundle(selectiveAck(0, {2}));
    // The first sample, 4 ticks, makes the threshold a whole number.
    ASSERT_TRUE(sender.drainOutgoing(5).empty());
    RttEstimate const e = *sender.rttEstimate();
    double const threshold =
        e.srtt_ticks + std::max(k_reliable_rto_granularity_ticks, e.rttvar_ticks);
    auto const at = static_cast<std::int64_t>(threshold);
    ASSERT_EQ(static_cast<double>(at), threshold);
    ASSERT_GT(at, 5);
    EXPECT_TRUE(resendTicks(sender, 6, at).empty());
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(at + 1)), std::vector<std::uint64_t>{1});
}

TEST(ReliableStreamLossResendTest, WithoutAnEstimateAgeAloneResendsNothing) {
    ReliableStreamConfig config = farTimeoutConfig();
    config.early_resend_offsets = {1};
    ReliableStream sender(config);
    sendAt(sender, 0);
    (void)sender.drainOutgoing(1);
    sendAt(sender, 3);
    // Seq 2's early copy keeps its ack from giving a sample.
    (void)sender.drainOutgoing(4);
    (void)sender.onBundle(selectiveAck(0, {2}));
    EXPECT_TRUE(resendTicks(sender, 5, 200).empty());
    ASSERT_FALSE(sender.rttEstimate().has_value());
    sender.addRttSample(5);
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(201)), std::vector<std::uint64_t>{1});
}

TEST(ReliableStreamLossResendTest, AnyEvidenceWaitsForTheEarlyOffsets) {
    ReliableStreamConfig config = farTimeoutConfig();
    config.early_resend_offsets = {50};
    ReliableStream sender(config);
    sender.addRttSample(500);
    sendAt(sender, 0);
    sendOnePerTick(sender, 1, k_evidence);
    (void)sender.onBundle(selectiveAck(0, seqRange(2, 1 + static_cast<std::uint64_t>(k_evidence))));
    EXPECT_EQ(resendTicks(sender, k_evidence + 1, 60),
              (std::map<std::uint64_t, std::vector<std::int64_t>>{{1, {50}}}));
}

// The timeout is due as well, and still the interval after the copy is not doubled.
TEST(ReliableStreamLossResendTest, ACopyThatIsLostAndDueLeavesTheBackoffAlone) {
    constexpr std::int64_t k_rto = 30;
    ReliableStream sender(ReliableStreamConfig{
        .initial_rto_ticks = k_rto, .min_rto_ticks = k_rto, .max_rto_ticks = 100});
    sender.addRttSample(1);
    sendAt(sender, 0);
    sendOnePerTick(sender, 1, k_evidence);
    (void)sender.onBundle(selectiveAck(0, seqRange(2, 1 + static_cast<std::uint64_t>(k_evidence))));
    // Feeds the ack's sample while it is short, and sends no copy.
    (void)sender.drainAck(k_evidence + 1);
    ASSERT_EQ(entrySeqs(sender.drainOutgoing(60)), std::vector<std::uint64_t>{1});
    std::int64_t const rto = sender.rtoTicks();
    ASSERT_LE(rto, 60) << "setup: the copy was due by its timeout too";
    ASSERT_LT(rto, 100) << "setup: room above the timeout for a doubling";
    auto const ticks = resendTicks(sender, 61, 60 + rto);
    ASSERT_TRUE(ticks.contains(1));
    EXPECT_EQ(ticks.at(1), std::vector<std::int64_t>{60 + rto});
}

TEST(ReliableStreamLossResendTest, TheCapTakesTheOldestLostSeqsAndTheRestFollow) {
    ReliableStream sender = evidenceOnlySender(3);
    sendAt(sender, 0, 8);
    sendOnePerTick(sender, 1, k_evidence);
    std::uint64_t const newest = 8 + static_cast<std::uint64_t>(k_evidence);
    (void)sender.onBundle(selectiveAck(0, seqRange(9, newest)));
    ASSERT_TRUE(sender.send(payload(1)));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(10)),
              (std::vector<std::uint64_t>{1, 2, 3, newest + 1}))
        << "a first send is not held back";
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(11)), (std::vector<std::uint64_t>{4, 5, 6}));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(12)), (std::vector<std::uint64_t>{7, 8}));
    EXPECT_TRUE(sender.drainOutgoing(13).empty());
}

TEST(ReliableStreamLossResendTest, LossResendsTakeNoRoomFromEarlyCopies) {
    ReliableStreamConfig config = farTimeoutConfig();
    config.early_resend_offsets = {2};
    config.max_resends_per_drain = 1;
    ReliableStream sender(config);
    sender.addRttSample(500);
    sendAt(sender, 0, 2);
    // Seqs 1 and 2 use up their offset.
    (void)sender.drainOutgoing(2);
    sendOnePerTick(sender, 3, k_evidence);
    std::int64_t const last = 2 + k_evidence;
    std::uint64_t const newest = 2 + static_cast<std::uint64_t>(k_evidence);
    sendAt(sender, last, 2);
    (void)sender.onBundle(selectiveAck(0, seqRange(3, newest)));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(last + 2)),
              (std::vector<std::uint64_t>{1, newest + 1, newest + 2}));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(last + 3)), std::vector<std::uint64_t>{2});
}

TEST(ReliableStreamLossResendTest, LossAndTimeoutResendsShareTheCap) {
    ReliableStreamConfig const config{.initial_rto_ticks = 30,
                                      .min_rto_ticks = 30,
                                      .max_rto_ticks = 30,
                                      .max_resends_per_drain = 3};
    ReliableStream sender(config);
    sendAt(sender, 0, 2);
    sendOnePerTick(sender, 1, k_evidence);
    // Two more with nothing acked after them: only their timeout can send them again.
    std::uint64_t const newest = 2 + static_cast<std::uint64_t>(k_evidence);
    sendAt(sender, k_evidence + 1, 2);
    std::int64_t const due = k_evidence + 1 + 30;
    (void)sender.onBundle(selectiveAck(0, seqRange(3, newest)));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(due)), (std::vector<std::uint64_t>{1, 2, newest + 1}));
    EXPECT_EQ(entrySeqs(sender.drainOutgoing(due + 1)), std::vector<std::uint64_t>{newest + 2});
}

TEST(ReliableStreamLossResendTest, ResetForgetsTheEvidence) {
    ReliableStream sender = evidenceOnlySender();
    sendAt(sender, 100);
    sendOnePerTick(sender, 101, k_evidence);
    (void)sender.onBundle(selectiveAck(0, seqRange(2, 1 + static_cast<std::uint64_t>(k_evidence))));
    sender.reset();
    EXPECT_EQ(sender.unackedCount(), 0U);
    // The clock starts over too, so the old session's ticks lie above the new one's.
    sendAt(sender, 0);
    EXPECT_TRUE(resendTicks(sender, 1, 90).empty());
}

TEST(ReliableStreamAckUnitTest, ResetForgetsWhatTheMaskNamed) {
    ReliableStream receiver(unorderedConfig());
    ASSERT_EQ(receiver.onBundle(entryBundle(3, early(3))).size(), 1U);
    ASSERT_TRUE(receiver.onBundle(entryBundle(4, ordered(4))).empty());
    receiver.reset();
    EXPECT_EQ(unitAfter(receiver, 1), (ReliableAck{.ack = 1, .received_mask = 0}));
}

// Every seventh datagram comes two ticks late, so its successors arrive ahead of it.
TEST(ReliableStreamSteadyLinkTest, ReorderingByTwoTicksSendsEveryPayloadOnce) {
    constexpr std::int64_t k_one_way = 4;
    constexpr std::int64_t k_payload_ticks = 300;
    ReliableStream sender(rttConfig());
    ReliableStream receiver;
    sender.addRttSample(2 * k_one_way);
    std::multimap<std::int64_t, std::vector<std::byte>> forward;
    DelayLine back{k_one_way, {}};
    std::map<std::uint64_t, int> sent;
    std::vector<std::uint64_t> delivered;
    std::size_t held = 0;
    for (std::int64_t t = 0; t < k_payload_ticks + 20 * k_one_way; ++t) {
        for (auto& dg : back.pop(t)) (void)sender.onBundle(dg);
        if (t < k_payload_ticks) sender.send(payload(static_cast<std::uint64_t>(t) + 1));
        for (auto& dg : sender.drainOutgoing(t)) {
            for (std::uint64_t seq : entrySeqs({dg})) ++sent[seq];
            forward.emplace(t + k_one_way + (t % 7 == 3 ? 2 : 0), std::move(dg));
        }
        while (!forward.empty() && forward.begin()->first <= t) {
            for (auto const& inner : receiver.onBundle(forward.begin()->second)) {
                delivered.push_back(ordinalOf(inner));
            }
            forward.erase(forward.begin());
        }
        held = std::max(held, receiver.reorderedCount());
        back.push(t, receiver.drainOutgoing(t));
    }
    ASSERT_GT(held, 0U) << "setup: the link reordered nothing";
    EXPECT_EQ(delivered, ordinalsUpTo(k_payload_ticks));
    for (auto const& [seq, count] : sent) EXPECT_EQ(count, 1) << "seq " << seq;
}

// --- Both directions with masks, under loss and reordering ---

struct LossyPeer {
    ReliableStream stream;
    // What is on its way to this peer, by arrival tick.
    std::multimap<std::int64_t, std::vector<std::byte>> inbox;
    Payloads sent;
    Payloads delivered;
};

// The payloads among `all` that isEarly does not name.
Payloads orderedOnes(Payloads all) {
    std::erase_if(all, [](std::vector<std::byte> const& p) { return isEarly(p); });
    return all;
}

TEST(ReliableStreamSelectiveAckTest, BothDirectionsDeliverEverythingOnceAndThenFallSilent) {
    constexpr std::int64_t k_payload_ticks = 300;
    ReliableStreamConfig config = chunkConfig(40);
    config.unordered = isEarly;
    LossyPeer peers[2]{{ReliableStream(config), {}, {}, {}}, {ReliableStream(config), {}, {}, {}}};
    std::mt19937_64 rng(0xACED);
    bool gap_named = false;
    // One tick of both peers; returns how many datagrams went out.
    auto const step = [&](std::int64_t t, std::uint64_t loss_percent) {
        std::size_t datagrams = 0;
        for (int i = 0; i < 2; ++i) {
            LossyPeer& self = peers[i];
            while (!self.inbox.empty() && self.inbox.begin()->first <= t) {
                for (auto& got : self.stream.onBundle(self.inbox.begin()->second)) {
                    self.delivered.push_back(std::move(got));
                }
                self.inbox.erase(self.inbox.begin());
            }
            for (auto& dg : self.stream.drainOutgoing(t)) {
                ++datagrams;
                gap_named |= unitOf(dg).received_mask != 0;
                if (rng() % 100 < loss_percent) continue;
                peers[1 - i].inbox.emplace(t + 1 + static_cast<std::int64_t>(rng() % 8),
                                           std::move(dg));
            }
        }
        return datagrams;
    };

    std::int64_t t = 0;
    for (; t < 20'000; ++t) {
        if (t >= k_payload_ticks && peers[0].stream.unackedCount() == 0 &&
            peers[1].stream.unackedCount() == 0) {
            break;
        }
        for (LossyPeer& peer : peers) {
            if (t >= k_payload_ticks) continue;
            peer.sent.push_back({rng() % 2 == 0 ? k_early_tag : k_ordered_tag,
                                 static_cast<std::byte>(t & 0xFF), static_cast<std::byte>(t >> 8)});
            ASSERT_TRUE(peer.stream.send(peer.sent.back()));
        }
        (void)step(t, 30);
    }
    ASSERT_TRUE(gap_named) << "setup: the loss made no gap";
    for (LossyPeer& peer : peers) EXPECT_EQ(peer.stream.unackedCount(), 0U);
    for (int i = 0; i < 2; ++i) {
        Payloads got = peers[1 - i].delivered;
        Payloads sent = peers[i].sent;
        EXPECT_EQ(orderedOnes(got), orderedOnes(sent)) << "from peer " << i;
        std::sort(got.begin(), got.end());
        std::sort(sent.begin(), sent.end());
        EXPECT_EQ(got, sent) << "from peer " << i;
    }
    // Late copies still on the link are acked once; after them nobody has anything to say.
    for (std::int64_t const settled = t + 20; t < settled; ++t) (void)step(t, 0);
    for (std::int64_t const end = t + 300; t < end; ++t) ASSERT_EQ(step(t, 0), 0U) << "tick " << t;
}

}  // namespace
}  // namespace unbound
