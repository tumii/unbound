/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_stream.hpp"

#include <cstdint>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"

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

// One endpoint under test: its stream, its Channel, and everything it has been
// handed by the stream in delivery order.
struct Endpoint {
    ReliableStream stream;
    Channel* link = nullptr;
    std::vector<std::uint64_t> delivered;
};

// One tick for one endpoint: drain the link through the stream, then put the
// stream's outgoing datagrams (first sends, resends, ack) back on the link.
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

    std::vector<std::vector<std::byte>> const wire = sender.drainOutgoing(0);
    ASSERT_EQ(wire.size(), 2U);

    auto const first = receiver.onReliable(wire[0]);
    ASSERT_EQ(first.size(), 1U);
    EXPECT_EQ(ordinalOf(first[0]), 1U);
    auto const second = receiver.onReliable(wire[1]);
    ASSERT_EQ(second.size(), 1U);
    EXPECT_EQ(ordinalOf(second[0]), 2U);
    EXPECT_EQ(receiver.deliveredSeq(), 2U);

    // The ack the receiver owes retires the whole outbox.
    std::vector<std::vector<std::byte>> const acks = receiver.drainOutgoing(0);
    ASSERT_EQ(acks.size(), 1U);
    sender.onReliableAck(acks[0]);
    EXPECT_EQ(sender.unackedCount(), 0U);
}

// A gap holds everything behind it; filling the gap releases the run at once.
TEST(ReliableStreamTest, ReorderedArrivalsAreBufferedUntilTheGapFills) {
    ReliableStream sender;
    ReliableStream receiver;
    for (std::uint64_t i = 1; i <= 3; ++i) sender.send(payload(i));
    std::vector<std::vector<std::byte>> const wire = sender.drainOutgoing(0);
    ASSERT_EQ(wire.size(), 3U);

    EXPECT_TRUE(receiver.onReliable(wire[2]).empty());  // seq 3 first: nothing yet
    EXPECT_TRUE(receiver.onReliable(wire[1]).empty());  // seq 2: still waiting on 1
    auto const released = receiver.onReliable(wire[0]);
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

    EXPECT_EQ(receiver.onReliable(wire[0]).size(), 1U);
    (void)receiver.drainOutgoing(0);                    // the first ack goes out
    EXPECT_TRUE(receiver.onReliable(wire[0]).empty());  // the duplicate delivers nothing
    // ...but must still be acked, or a lost ack would never heal.
    std::vector<std::vector<std::byte>> const acks = receiver.drainOutgoing(1);
    ASSERT_EQ(acks.size(), 1U);
    EXPECT_EQ(decodeReliableAck(acks[0]), 1U);
}

// Cheap pass-through: with nothing lost, a payload goes out exactly once and
// the stream falls silent -- no resend traffic on a lossless transport.
TEST(ReliableStreamTest, SendsOncePerPayloadWhenNothingIsLost) {
    ReliableStream sender;
    ReliableStream receiver;
    sender.send(payload(1));
    std::vector<std::vector<std::byte>> const wire = sender.drainOutgoing(0);
    ASSERT_EQ(wire.size(), 1U);
    (void)receiver.onReliable(wire[0]);
    sender.onReliableAck(receiver.drainOutgoing(0)[0]);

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
    // A resend cadence near the link's round trip, so the test converges in a
    // bounded number of ticks.
    ReliableStreamConfig const config{/*resend_interval_ticks=*/5, /*max_outbox=*/1024};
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
    ReliableStreamConfig const config{/*resend_interval_ticks=*/5, /*max_outbox=*/1024};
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
    ReliableStreamConfig const config{/*resend_interval_ticks=*/5, /*max_outbox=*/1024};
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
    ReliableStream sender(ReliableStreamConfig{/*resend_interval_ticks=*/20, /*max_outbox=*/2});
    ReliableStream receiver;
    sender.send(payload(1));
    sender.send(payload(2));
    sender.send(payload(3));  // refused
    EXPECT_EQ(sender.unackedCount(), 2U);

    std::vector<std::uint64_t> delivered;
    for (std::vector<std::byte> const& dg : sender.drainOutgoing(0)) {
        for (std::vector<std::byte> const& inner : receiver.onReliable(dg)) {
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

// An envelope further ahead than the receive window is dropped unbuffered but still acked; one
// at the window's edge is held.
TEST(ReliableStreamTest, EnvelopesBeyondTheReceiveWindowAreNotBuffered) {
    ReliableStream receiver(ReliableStreamConfig{.receive_window = 8});
    EXPECT_TRUE(receiver.onReliable(encodeReliable(9, payload(9))).empty());
    EXPECT_TRUE(receiver.onReliable(encodeReliable(~std::uint64_t{0}, payload(1))).empty());
    EXPECT_EQ(receiver.reorderedCount(), 0U);
    std::vector<std::vector<std::byte>> const acks = receiver.drainOutgoing(0);
    ASSERT_EQ(acks.size(), 1U);
    EXPECT_EQ(decodeReliableAck(acks[0]), 0U);

    EXPECT_TRUE(receiver.onReliable(encodeReliable(8, payload(8))).empty());
    EXPECT_EQ(receiver.reorderedCount(), 1U);
}

// The reorder buffer's bytes are capped; the next in-order envelope is still taken past the cap,
// delivery goes on, and a dropped envelope delivers when its resend arrives.
TEST(ReliableStreamTest, ReorderByteCapDropsGapFillersButNeverTheNextInOrder) {
    std::size_t const one = payload(1).size();
    ReliableStream receiver(ReliableStreamConfig{.max_reorder_bytes = 2 * one});
    EXPECT_TRUE(receiver.onReliable(encodeReliable(3, payload(3))).empty());
    EXPECT_TRUE(receiver.onReliable(encodeReliable(4, payload(4))).empty());
    EXPECT_TRUE(receiver.onReliable(encodeReliable(5, payload(5))).empty());
    EXPECT_EQ(receiver.reorderedCount(), 2U);
    EXPECT_EQ(receiver.reorderedBytes(), 2 * one);

    EXPECT_EQ(receiver.onReliable(encodeReliable(1, payload(1))).size(), 1U);
    std::vector<std::uint64_t> delivered;
    for (auto const& inner : receiver.onReliable(encodeReliable(2, payload(2)))) {
        delivered.push_back(ordinalOf(inner));
    }
    EXPECT_EQ(delivered, (std::vector<std::uint64_t>{2, 3, 4}));
    EXPECT_EQ(receiver.reorderedBytes(), 0U);
    auto const resent = receiver.onReliable(encodeReliable(5, payload(5)));
    ASSERT_EQ(resent.size(), 1U);
    EXPECT_EQ(ordinalOf(resent[0]), 5U);
}

// reset() puts both halves back to a fresh session, so a reconnecting peer
// neither inherits a backlog nor rejects the restarted sequence.
TEST(ReliableStreamTest, ResetClearsBothHalves) {
    ReliableStream sender;
    ReliableStream receiver;
    sender.send(payload(1));
    (void)receiver.onReliable(sender.drainOutgoing(0)[0]);
    EXPECT_EQ(receiver.deliveredSeq(), 1U);
    EXPECT_EQ(sender.unackedCount(), 1U);

    sender.reset();
    receiver.reset();
    EXPECT_EQ(sender.unackedCount(), 0U);
    EXPECT_EQ(receiver.deliveredSeq(), 0U);

    // The restarted sequence starts at 1 again and delivers.
    sender.send(payload(9));
    auto const delivered = receiver.onReliable(sender.drainOutgoing(0)[0]);
    ASSERT_EQ(delivered.size(), 1U);
    EXPECT_EQ(ordinalOf(delivered[0]), 9U);
}

}  // namespace
}  // namespace unbound
