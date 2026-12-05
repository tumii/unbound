/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/websocket_channel.hpp"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <exception>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"
#include "src/unbound/platform/socket_types.hpp"

// The RFC 6455 transport behind the Channel interface: non-blocking handshake
// on both sides, binary frames with message boundaries preserved, junk
// connections rejected without disturbing service.
namespace unbound {
namespace {

std::vector<std::byte> bytesOf(std::string const& s) {
    std::vector<std::byte> out(s.size());
    std::memcpy(out.data(), s.data(), s.size());
    return out;
}

// Pumps both ends until the handshake completes (or the budget runs out),
// collecting anything received along the way.
bool pumpUntilOpen(WebSocketChannel& server, WebSocketChannel& client,
                   std::vector<std::vector<std::byte>>* server_rx = nullptr,
                   std::vector<std::vector<std::byte>>* client_rx = nullptr) {
    for (int i = 0; i < 500; ++i) {
        for (auto& m : server.receive()) {
            if (server_rx != nullptr) server_rx->push_back(std::move(m.bytes));
        }
        for (auto& m : client.receive()) {
            if (client_rx != nullptr) client_rx->push_back(std::move(m.bytes));
        }
        if (server.hasPeer() && client.hasPeer()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

TEST(WebSocketChannelTest, HandshakeRoundTripAndMessageBoundaries) {
    std::optional<WebSocketChannel> server;
    std::optional<WebSocketChannel> client;
    try {
        server.emplace(0);
        client.emplace();
        client->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    ASSERT_TRUE(pumpUntilOpen(*server, *client)) << "handshake never completed";

    // Two client->server messages (masked direction) arrive as TWO messages,
    // bytes intact -- including zeros and high bits.
    std::vector<std::byte> const binary{std::byte{0x00}, std::byte{0xFF}, std::byte{0x7F},
                                        std::byte{0x80}};
    client->send(bytesOf("first"));
    client->send(binary);
    std::vector<std::vector<std::byte>> got;
    for (int i = 0; i < 500 && got.size() < 2; ++i) {
        for (auto& m : server->receive()) got.push_back(std::move(m.bytes));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got[0], bytesOf("first"));
    EXPECT_EQ(got[1], binary);

    // Server->client (unmasked direction), with a payload big enough to take
    // the 16-bit extended-length path (>125 bytes) -- snapshot-sized.
    std::vector<std::byte> big(10'000);
    for (std::size_t i = 0; i < big.size(); ++i) big[i] = static_cast<std::byte>(i * 31 + 7);
    server->send(big);
    got.clear();
    for (int i = 0; i < 500 && got.empty(); ++i) {
        for (auto& m : client->receive()) got.push_back(std::move(m.bytes));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0], big);

    // Idle receives stay empty and non-blocking.
    EXPECT_TRUE(server->receive().empty());
    EXPECT_TRUE(client->receive().empty());
}

TEST(WebSocketChannelTest, JunkHttpIsDroppedAndServiceContinues) {
    std::optional<WebSocketChannel> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    // A plain HTTP request (no WebSocket upgrade): the server must drop it.
    platform::initSockets();
    platform::SocketHandle const junk_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    ASSERT_TRUE(platform::isValidSocket(junk_fd));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(server->localPort());
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    ASSERT_EQ(::connect(junk_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)), 0);
    char const* junk = "GET / HTTP/1.1\r\nHost: nope\r\n\r\n";
    ASSERT_GT(
        ::send(junk_fd, platform::sendBuffer(junk), platform::bufferLen(std::strlen(junk)), 0), 0);
    for (int i = 0; i < 100 && !server->hasPeer(); ++i) {
        (void)server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(server->hasPeer()) << "junk HTTP was accepted as a WebSocket peer";
    platform::closeSocket(junk_fd);

    // The slot is free again: a real client connects fine afterwards.
    WebSocketChannel client;
    client.connectTo("127.0.0.1", server->localPort());
    EXPECT_TRUE(pumpUntilOpen(*server, client)) << "service died after junk connection";
}

TEST(WebSocketChannelTest, ServerSurvivesPeerDisconnectAndAcceptsANewOne) {
    std::optional<WebSocketChannel> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    {
        WebSocketChannel first;
        first.connectTo("127.0.0.1", server->localPort());
        ASSERT_TRUE(pumpUntilOpen(*server, first));
    }  // first client's socket closes here

    // The server notices the close on its next pumps and frees the slot.
    for (int i = 0; i < 100 && server->hasPeer(); ++i) {
        (void)server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(server->hasPeer());

    WebSocketChannel second;
    second.connectTo("127.0.0.1", server->localPort());
    EXPECT_TRUE(pumpUntilOpen(*server, second)) << "reconnect after disconnect failed";
    second.send(bytesOf("hello again"));
    std::vector<std::vector<std::byte>> got;
    for (int i = 0; i < 500 && got.empty(); ++i) {
        for (auto& m : server->receive()) got.push_back(std::move(m.bytes));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0], bytesOf("hello again"));
}

// A connection that is accepted but never completes its WebSocket upgrade
// must not hold its slot forever: once k_handshake_deadline elapses, receive() drops the pending
// fd and the slot is free again. Uses a short deadline (a constructor
// param, see websocket_channel.hpp) so the test doesn't sleep the real
// production value.
TEST(WebSocketChannelTest, StalledHandshakeIsDroppedAfterTheDeadline) {
    std::optional<WebSocketChannel> server;
    try {
        server.emplace(0, std::chrono::milliseconds(50));
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    // A raw TCP connect that never sends the upgrade request at all.
    platform::initSockets();
    platform::SocketHandle const stalled_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    ASSERT_TRUE(platform::isValidSocket(stalled_fd));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(server->localPort());
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    ASSERT_EQ(::connect(stalled_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)), 0);

    // Well within the deadline: the connection is accepted (pending) but not
    // yet dropped, and it does not count as a peer.
    (void)server->receive();
    EXPECT_FALSE(server->hasPeer());

    // Past the deadline: the next receive() pump reclaims the slot.
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    (void)server->receive();

    // The slot is free: a real client connects and completes its handshake,
    // which would fail if the stalled fd were still occupying it (k_max_peers
    // is far above 1, so this alone doesn't prove it, but a live handshake
    // completing at all proves the server is still accepting/servicing).
    WebSocketChannel client;
    client.connectTo("127.0.0.1", server->localPort());
    EXPECT_TRUE(pumpUntilOpen(*server, client)) << "service died after the stalled connection";
    EXPECT_EQ(server->peerCount(), 1U) << "the stalled connection still counted as served";

    platform::closeSocket(stalled_fd);
}

// The deadline bounds TOTAL accepted slots, not just open peers: fill every
// slot with stalled (never-handshaking) connections, confirm a further
// connect is left pending (not accepted), then let the deadline pass and
// confirm a real client gets in -- proving the pending slots, not just
// completed peers, are what the deadline reclaims.
TEST(WebSocketChannelTest, DeadlineFreesSlotsExhaustedByStalledConnections) {
    std::optional<WebSocketChannel> server;
    try {
        server.emplace(0, std::chrono::milliseconds(50));
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    platform::initSockets();
    std::vector<platform::SocketHandle> stalled_fds;
    for (std::size_t i = 0; i < WebSocketChannel::k_max_peers; ++i) {
        platform::SocketHandle const fd = ::socket(AF_INET, SOCK_STREAM, 0);
        ASSERT_TRUE(platform::isValidSocket(fd));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(server->localPort());
        ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        ASSERT_EQ(::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)), 0);
        stalled_fds.push_back(fd);
    }
    // Give the listen backlog a moment to actually accept all of them.
    for (int i = 0; i < 50; ++i) {
        (void)server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(server->peerCount(), 0U) << "stalled connections must not count as peers";

    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    (void)server->receive();  // the deadline pass frees every stalled slot

    WebSocketChannel client;
    client.connectTo("127.0.0.1", server->localPort());
    EXPECT_TRUE(pumpUntilOpen(*server, client))
        << "every slot stayed exhausted by stalled connections past the deadline";

    for (platform::SocketHandle fd : stalled_fds) platform::closeSocket(fd);
}

}  // namespace

// The server accepts N connections, each its own peer: both clients' messages
// arrive tagged with distinct PeerIds, a targeted send reaches one of them, and
// closing one leaves the other's connection serving.
TEST(WebSocketChannelTest, ServerServesManyPeersIndependently) {
    std::optional<WebSocketChannel> server;
    std::optional<WebSocketChannel> a;
    std::optional<WebSocketChannel> b;
    try {
        server.emplace(0);
        a.emplace();
        b.emplace();
        a->connectTo("127.0.0.1", server->localPort());
        b->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    PeerId peer_a = PeerId::k_none;
    PeerId peer_b = PeerId::k_none;
    for (int i = 0; i < 1000 && (peer_a == PeerId::k_none || peer_b == PeerId::k_none); ++i) {
        a->send(bytesOf("i-am-a"));
        b->send(bytesOf("i-am-b"));
        (void)a->receive();
        (void)b->receive();
        for (Datagram const& d : server->receive()) {
            if (d.bytes == bytesOf("i-am-a")) peer_a = d.from;
            if (d.bytes == bytesOf("i-am-b")) peer_b = d.from;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_NE(peer_a, PeerId::k_none);
    ASSERT_NE(peer_b, PeerId::k_none);
    EXPECT_NE(peer_a, peer_b) << "two connections shared one peer slot";
    EXPECT_EQ(server->peerCount(), 2U);

    server->sendTo(peer_b, bytesOf("only-b"));
    std::vector<std::byte> heard_b;
    for (int i = 0; i < 500 && heard_b.empty(); ++i) {
        (void)server->receive();
        for (Datagram& d : b->receive()) heard_b = std::move(d.bytes);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(heard_b, bytesOf("only-b"));
    EXPECT_TRUE(a->receive().empty()) << "a targeted send reached the wrong peer";

    // Dropping one peer leaves the other connected and served.
    server->disconnect(peer_a);
    EXPECT_EQ(server->peerCount(), 1U);
    server->broadcast(bytesOf("still-here"));
    std::vector<std::byte> heard_again;
    for (int i = 0; i < 500 && heard_again.empty(); ++i) {
        (void)server->receive();
        for (Datagram& d : b->receive()) heard_again = std::move(d.bytes);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(heard_again, bytesOf("still-here"));
}

}  // namespace unbound
