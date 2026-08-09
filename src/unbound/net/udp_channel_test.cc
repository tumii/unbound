#include "src/unbound/net/udp_channel.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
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

// Poll a non-blocking channel briefly (UDP loopback delivery isn't synchronous
// with send). Returns the first batch received, or empty on timeout.
std::vector<Datagram> pollReceive(Channel& c) {
    for (int i = 0; i < 1000; ++i) {
        std::vector<Datagram> got = c.receive();
        if (!got.empty()) return got;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return {};
}

// Two connected loopback endpoints round-trip datagrams both ways. Guarded with
// GTEST_SKIP so a sandbox without loopback UDP doesn't fail the suite.
TEST(UdpChannelTest, LoopbackRoundTrip) {
    std::unique_ptr<UdpChannel> a;
    std::unique_ptr<UdpChannel> b;
    try {
        a = std::make_unique<UdpChannel>(0);
        b = std::make_unique<UdpChannel>(0);
        a->connectTo("127.0.0.1", b->localPort());
        b->connectTo("127.0.0.1", a->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }

    a->send(bytes("ping"));
    std::vector<Datagram> const at_b = pollReceive(*b);
    ASSERT_EQ(at_b.size(), 1U);
    EXPECT_EQ(str(at_b[0].bytes), "ping");

    b->send(bytes("pong"));
    std::vector<Datagram> const at_a = pollReceive(*a);
    ASSERT_EQ(at_a.size(), 1U);
    EXPECT_EQ(str(at_a[0].bytes), "pong");
}

// receive() on an idle socket is non-blocking and returns empty immediately.
TEST(UdpChannelTest, ReceiveOnIdleSocketIsEmpty) {
    std::unique_ptr<UdpChannel> a;
    try {
        a = std::make_unique<UdpChannel>(0);
        a->connectTo("127.0.0.1", a->localPort() == 65535 ? 1 : a->localPort() + 1);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    EXPECT_TRUE(a->receive().empty());
}

// Message boundaries are preserved (UDP is datagram-framed): three sends arrive
// as three distinct datagrams, not a coalesced stream.
TEST(UdpChannelTest, PreservesMessageBoundaries) {
    std::unique_ptr<UdpChannel> a;
    std::unique_ptr<UdpChannel> b;
    try {
        a = std::make_unique<UdpChannel>(0);
        b = std::make_unique<UdpChannel>(0);
        a->connectTo("127.0.0.1", b->localPort());
        b->connectTo("127.0.0.1", a->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }

    a->send(bytes("one"));
    a->send(bytes("two"));
    a->send(bytes("three"));

    std::vector<std::string> received;
    for (int i = 0; i < 1000 && received.size() < 3; ++i) {
        for (auto const& [from, d] : b->receive()) received.push_back(str(d));
        if (received.size() < 3) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(received.size(), 3U);
    EXPECT_EQ(received[0], "one");
    EXPECT_EQ(received[1], "two");
    EXPECT_EQ(received[2], "three");
}

}  // namespace

// The server side tracks N peers, not one: two clients on the same socket are
// admitted as distinct PeerIds, every arrival names its sender, sendTo reaches
// exactly one of them and broadcast reaches both. (One peer that any Hello
// re-latched was the shared-slot bug.)
TEST(UdpChannelTest, ServerSideTracksManyPeersIndependently) {
    std::unique_ptr<UdpChannel> server;
    std::unique_ptr<UdpChannel> a;
    std::unique_ptr<UdpChannel> b;
    try {
        server = std::make_unique<UdpChannel>(0);
        a = std::make_unique<UdpChannel>(0);
        b = std::make_unique<UdpChannel>(0);
        a->connectTo("127.0.0.1", server->localPort());
        b->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }

    a->send(bytes("from-a"));
    b->send(bytes("from-b"));
    PeerId peer_a = PeerId::k_none;
    PeerId peer_b = PeerId::k_none;
    for (int i = 0; i < 1000 && (peer_a == PeerId::k_none || peer_b == PeerId::k_none); ++i) {
        for (Datagram const& d : server->receive()) {
            if (str(d.bytes) == "from-a") peer_a = d.from;
            if (str(d.bytes) == "from-b") peer_b = d.from;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_NE(peer_a, PeerId::k_none);
    ASSERT_NE(peer_b, PeerId::k_none);
    EXPECT_NE(peer_a, peer_b) << "two senders shared one peer slot";
    EXPECT_EQ(server->peerCount(), 2U);

    server->sendTo(peer_b, bytes("only-b"));
    std::vector<Datagram> const at_b = pollReceive(*b);
    ASSERT_EQ(at_b.size(), 1U);
    EXPECT_EQ(str(at_b[0].bytes), "only-b");
    EXPECT_TRUE(a->receive().empty()) << "a targeted send reached the wrong peer";

    server->broadcast(bytes("everyone"));
    std::vector<Datagram> const bcast_a = pollReceive(*a);
    std::vector<Datagram> const bcast_b = pollReceive(*b);
    ASSERT_EQ(bcast_a.size(), 1U);
    ASSERT_EQ(bcast_b.size(), 1U);
    EXPECT_EQ(str(bcast_a[0].bytes), "everyone");
    EXPECT_EQ(str(bcast_b[0].bytes), "everyone");

    // Disconnecting one peer leaves the other served.
    server->disconnect(peer_a);
    EXPECT_EQ(server->peerCount(), 1U);
    server->broadcast(bytes("still-here"));
    std::vector<Datagram> const after = pollReceive(*b);
    ASSERT_EQ(after.size(), 1U);
    EXPECT_EQ(str(after[0].bytes), "still-here");
}

}  // namespace unbound
