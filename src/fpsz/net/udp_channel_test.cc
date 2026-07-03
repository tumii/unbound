#include "src/fpsz/net/udp_channel.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "gtest/gtest.h"

namespace fpsz {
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
std::vector<std::vector<std::byte>> pollReceive(Channel& c) {
    for (int i = 0; i < 1000; ++i) {
        std::vector<std::vector<std::byte>> got = c.receive();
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
    std::vector<std::vector<std::byte>> const at_b = pollReceive(*b);
    ASSERT_EQ(at_b.size(), 1U);
    EXPECT_EQ(str(at_b[0]), "ping");

    b->send(bytes("pong"));
    std::vector<std::vector<std::byte>> const at_a = pollReceive(*a);
    ASSERT_EQ(at_a.size(), 1U);
    EXPECT_EQ(str(at_a[0]), "pong");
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
        for (std::vector<std::byte> const& d : b->receive()) received.push_back(str(d));
        if (received.size() < 3) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(received.size(), 3U);
    EXPECT_EQ(received[0], "one");
    EXPECT_EQ(received[1], "two");
    EXPECT_EQ(received[2], "three");
}

}  // namespace
}  // namespace fpsz
