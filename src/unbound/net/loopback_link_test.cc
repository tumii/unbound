/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/loopback_link.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include "gtest/gtest.h"

namespace unbound {
namespace {

std::vector<std::byte> bytes(std::string const& s) {
    std::vector<std::byte> b(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) b[i] = static_cast<std::byte>(s[i]);
    return b;
}

std::string str(std::vector<std::byte> const& b) {
    std::string s(b.size(), '\0');
    for (std::size_t i = 0; i < b.size(); ++i) s[i] = static_cast<char>(b[i]);
    return s;
}

// Default (0/0/0) conditions: a perfect wire -- everything sent this tick is
// receivable this tick, in send order, exactly once.
TEST(LoopbackLinkTest, PerfectLinkDeliversInOrderAndDrains) {
    LoopbackLink link;
    link.advance();
    link.client().send(bytes("a"));
    link.client().send(bytes("b"));

    std::vector<Datagram> const got = link.server().receive();
    ASSERT_EQ(got.size(), 2U);
    EXPECT_EQ(str(got[0].bytes), "a");
    EXPECT_EQ(str(got[1].bytes), "b");
    // A second receive with nothing new returns empty (the inbox was drained).
    EXPECT_TRUE(link.server().receive().empty());
}

TEST(LoopbackLinkTest, EndpointsAreIndependentAndBidirectional) {
    LoopbackLink link;
    link.advance();
    link.client().send(bytes("to-server"));
    link.server().send(bytes("to-client"));

    std::vector<Datagram> const at_server = link.server().receive();
    std::vector<Datagram> const at_client = link.client().receive();
    ASSERT_EQ(at_server.size(), 1U);
    EXPECT_EQ(str(at_server[0].bytes), "to-server");
    ASSERT_EQ(at_client.size(), 1U);
    EXPECT_EQ(str(at_client[0].bytes), "to-client");
}

TEST(LoopbackLinkTest, LatencyDelaysDeliveryByExactlyNTicks) {
    LinkConditions cond;
    cond.latency_ticks = 3;
    LoopbackLink link(cond);

    link.advance();                                // now = 1
    link.client().send(bytes("x"));                // scheduled for now + 3 = 4
    EXPECT_TRUE(link.server().receive().empty());  // now 1
    link.advance();                                // now 2
    EXPECT_TRUE(link.server().receive().empty());
    link.advance();  // now 3
    EXPECT_TRUE(link.server().receive().empty());
    link.advance();  // now 4
    std::vector<Datagram> const got = link.server().receive();
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(str(got[0].bytes), "x");
}

TEST(LoopbackLinkTest, FullDropDeliversNothing) {
    LinkConditions cond;
    cond.drop_probability = 1.0;
    LoopbackLink link(cond);

    link.advance();
    for (int i = 0; i < 50; ++i) link.client().send(bytes("x"));
    link.advance();
    EXPECT_TRUE(link.server().receive().empty());
}

// A lossy, jittery link is a pure function of its seed + the send/advance
// schedule: the same run twice delivers exactly the same payloads in the same
// order. This determinism is what lets the networked session tests assert
// bit-identical outcomes.
TEST(LoopbackLinkTest, DeterministicUnderFixedSeed) {
    auto run = [] {
        LinkConditions cond;
        cond.latency_ticks = 2;
        cond.jitter_ticks = 5;
        cond.drop_probability = 0.3;
        cond.seed = 99;
        LoopbackLink link(cond);
        std::vector<std::string> received;
        for (int t = 0; t < 200; ++t) {
            link.advance();
            link.client().send(bytes("m" + std::to_string(t)));
            for (auto const& [from, d] : link.server().receive()) received.push_back(str(d));
        }
        return received;
    };
    EXPECT_EQ(run(), run());
}

// With jitter, a later-sent datagram can arrive before an earlier one. Confirm
// reordering actually occurs (not just that delivery is possible) for a seed
// where it does, so the reorder-handling in the netcode is genuinely exercised.
TEST(LoopbackLinkTest, JitterCanReorderDelivery) {
    LinkConditions cond;
    cond.jitter_ticks = 8;
    cond.seed = 7;
    LoopbackLink link(cond);

    // Send a burst on one tick; their arrival times are spread by jitter.
    link.advance();
    int const burst = 30;
    for (int i = 0; i < burst; ++i) link.client().send(bytes(std::to_string(i)));

    std::vector<int> arrival_order;
    for (int t = 0; t < 40; ++t) {
        link.advance();
        for (auto const& [from, d] : link.server().receive())
            arrival_order.push_back(std::stoi(str(d)));
    }

    ASSERT_EQ(arrival_order.size(), static_cast<std::size_t>(burst));
    bool reordered = false;
    for (std::size_t i = 1; i < arrival_order.size(); ++i)
        if (arrival_order[i] < arrival_order[i - 1]) reordered = true;
    EXPECT_TRUE(reordered) << "expected jitter to reorder at least one pair";
}

}  // namespace

// The in-process link fans out like the socket transports do: each attached
// client is its own peer, the server sees who sent what, sendTo reaches exactly
// one and broadcast reaches all.
TEST(LoopbackLinkTest, ManyClientsAreSeparatePeers) {
    LoopbackLink link;
    Channel& second = link.addClient();
    ASSERT_EQ(link.clientCount(), 2U);
    EXPECT_NE(link.peerOf(0), link.peerOf(1));

    link.advance();
    link.client().send(bytes("from-first"));
    second.send(bytes("from-second"));
    std::vector<Datagram> const at_server = link.server().receive();
    ASSERT_EQ(at_server.size(), 2U);
    EXPECT_EQ(at_server[0].from, link.peerOf(0));
    EXPECT_EQ(str(at_server[0].bytes), "from-first");
    EXPECT_EQ(at_server[1].from, link.peerOf(1));
    EXPECT_EQ(str(at_server[1].bytes), "from-second");

    link.server().sendTo(link.peerOf(1), bytes("only-second"));
    link.server().broadcast(bytes("everyone"));
    link.advance();
    std::vector<Datagram> const at_first = link.client().receive();
    std::vector<Datagram> const at_second = second.receive();
    ASSERT_EQ(at_first.size(), 1U);
    EXPECT_EQ(str(at_first[0].bytes), "everyone");
    ASSERT_EQ(at_second.size(), 2U);
    EXPECT_EQ(str(at_second[0].bytes), "only-second");
    EXPECT_EQ(str(at_second[1].bytes), "everyone");
    // A client always names its single counterpart the same way.
    EXPECT_EQ(at_first[0].from, k_server_peer);
}

}  // namespace unbound
