/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/udp_channel.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"
#include "src/unbound/platform/socket_types.hpp"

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

// The constructor asks for deep socket buffers and reports what the OS granted; sends the
// socket accepts count as bytes, not as failures.
TEST(UdpChannelTest, SocketBuffersAreReportedAndAcceptedSendsAreNoFailures) {
    std::unique_ptr<UdpChannel> a;
    std::unique_ptr<UdpChannel> b;
    try {
        a = std::make_unique<UdpChannel>(0);
        b = std::make_unique<UdpChannel>(0);
        a->connectTo("127.0.0.1", b->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    EXPECT_GT(a->socketBuffers().send_bytes, 0);
    EXPECT_GT(a->socketBuffers().receive_bytes, 0);
    EXPECT_EQ(a->sendFailures(), 0U);
    a->send(bytes("ping"));
    ASSERT_EQ(pollReceive(*b).size(), 1U);
    EXPECT_EQ(a->sendFailures(), 0U);
    EXPECT_GT(a->bytesSent(), 0U);
}

// A datagram the socket refuses (the limited broadcast address without SO_BROADCAST) is counted
// once per datagram and adds no bytes.
TEST(UdpChannelTest, ARefusedSendIsCountedAsASendFailure) {
    std::unique_ptr<UdpChannel> a;
    try {
        a = std::make_unique<UdpChannel>(0);
        a->connectTo("255.255.255.255", 7777);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no UDP socket available here: " << e.what();
    }
    a->send(bytes("one"));
    a->send(bytes("two"));
    EXPECT_EQ(a->sendFailures(), 2U);
    EXPECT_EQ(a->bytesSent(), 0U);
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

// With a latch filter set, admission also requires the per-session token
// a raw Hello with no trailer
// never opens a slot, but the server answers with a challenge that lets the
// SAME sender complete the round trip and be admitted on its very next try --
// exactly what a real client's channel does automatically via send()/receive().
TEST(UdpChannelTest, LatchedHelloWithoutTokenIsChallengedNotAdmitted) {
    std::unique_ptr<UdpChannel> server;
    std::unique_ptr<UdpChannel> client;
    try {
        server = std::make_unique<UdpChannel>(0);
        server->setLatchFilter(std::to_integer<std::uint8_t>(std::byte{1}));
        client = std::make_unique<UdpChannel>(0);
        client->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }

    // A bare "Hello" (the latch byte, no token trailer): must not be admitted.
    // The client must pump its OWN receive() to pick up the server's
    // out-of-band challenge reply -- exactly what the real retry-Hello loop
    // (send, then receive) already does, so no app code needs to change.
    client->send({std::byte{1}});
    bool admitted_early = false;
    bool challenge_leaked_to_app = false;
    for (int i = 0; i < 50; ++i) {
        (void)server->receive();
        if (server->peerCount() > 0) admitted_early = true;
        if (!client->receive().empty()) challenge_leaked_to_app = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(admitted_early) << "an untokened Hello opened a slot";
    EXPECT_EQ(server->peerCount(), 0U);
    EXPECT_FALSE(challenge_leaked_to_app)
        << "the internal token challenge surfaced as an app-visible Datagram";

    // The client's channel now knows the token (learned above): its very next
    // send succeeds, and the app-visible payload is exactly what was sent --
    // the trailer never leaks through.
    client->send({std::byte{1}});
    bool admitted = false;
    for (int i = 0; i < 1000 && !admitted; ++i) {
        std::vector<Datagram> const got = server->receive();
        for (Datagram const& d : got) {
            ASSERT_EQ(d.bytes.size(), 1U) << "the token trailer leaked into the app payload";
            EXPECT_EQ(d.bytes[0], std::byte{1});
        }
        (void)client->receive();
        if (server->peerCount() > 0) admitted = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(admitted) << "the client never got admitted after learning the token";
    EXPECT_EQ(server->peerCount(), 1U);
}

// The property the address binding exists for: a token minted for address A
// must not admit a datagram sourced from a DIFFERENT address B, even though
// the bytes are identical. Without this, one round trip from a reachable
// address would hand out a token good for admitting spoofed traffic from
// anywhere -- the exact slot-exhaustion shape of the forged-Hello
// session hijack. Uses two raw sockets (distinct loopback ports,
// the dimension a same-machine test can vary) instead of UdpChannel on the
// attacking side, so the test can read the raw challenge bytes and replay
// them verbatim from a different source.
TEST(UdpChannelTest, TokenLearnedForOneAddressDoesNotAdmitADifferentAddress) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = std::make_unique<UdpChannel>(0);
        server->setLatchFilter(std::to_integer<std::uint8_t>(std::byte{1}));
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }

    platform::initSockets();
    platform::SocketHandle const fd_a = ::socket(AF_INET, SOCK_DGRAM, 0);
    platform::SocketHandle const fd_b = ::socket(AF_INET, SOCK_DGRAM, 0);
    ASSERT_TRUE(platform::isValidSocket(fd_a));
    ASSERT_TRUE(platform::isValidSocket(fd_b));
    // 200ms: this test pumps by hand, unbuffered.
    ASSERT_TRUE(platform::setReceiveTimeout(fd_a, std::chrono::milliseconds{200}));

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server->localPort());
    ASSERT_EQ(::inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr), 1);

    // A sends a bare Hello and reads the server's out-of-band challenge --
    // the token minted specifically for A's own (address, port).
    std::byte const hello[1] = {std::byte{1}};
    ASSERT_GT(::sendto(fd_a, platform::sendBuffer(hello), platform::bufferLen(1), 0,
                       reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)),
              0);
    // An untokened Hello is never admitted, so receive() reports nothing --
    // just pump the server long enough to have processed and answered it.
    for (int i = 0; i < 50; ++i) {
        (void)server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::byte challenge[16];
    sockaddr_in from{};
    platform::SocketLen from_len = sizeof(from);
    platform::SocketSSize const n =
        ::recvfrom(fd_a, platform::recvBuffer(challenge), platform::bufferLen(sizeof(challenge)), 0,
                   reinterpret_cast<sockaddr*>(&from), &from_len);
    ASSERT_EQ(n, 9) << "no 9-byte token challenge arrived for A";
    EXPECT_EQ(challenge[0], std::byte{0}) << "unexpected challenge tag";

    // B -- a DIFFERENT (address, port) -- presents the exact same token bytes
    // A was given. Must not be admitted.
    std::vector<std::byte> forged{std::byte{1}};
    forged.insert(forged.end(), challenge + 1, challenge + 9);
    ASSERT_GT(
        ::sendto(fd_b, platform::sendBuffer(forged.data()), platform::bufferLen(forged.size()), 0,
                 reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)),
        0);
    bool admitted_b = false;
    for (int i = 0; i < 200; ++i) {
        (void)server->receive();
        if (server->peerCount() > 0) admitted_b = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(admitted_b) << "a token minted for a different address was accepted";
    EXPECT_EQ(server->peerCount(), 0U);

    // Sanity: A presenting its OWN token, from A's OWN address, IS admitted --
    // this isn't a token that never works, just one bound to its owner.
    ASSERT_GT(
        ::sendto(fd_a, platform::sendBuffer(forged.data()), platform::bufferLen(forged.size()), 0,
                 reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)),
        0);
    bool admitted_a = false;
    for (int i = 0; i < 200 && !admitted_a; ++i) {
        (void)server->receive();
        if (server->peerCount() > 0) admitted_a = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(admitted_a) << "A's own token, from A's own address, was wrongly rejected";
    EXPECT_EQ(server->peerCount(), 1U);

    platform::closeSocket(fd_a);
    platform::closeSocket(fd_b);
}

}  // namespace

// isIpv4Literal accepts exactly the dotted-quad IPv4 literals connectTo does, boundary octets
// included (0 and 255).
TEST(UdpChannelTest, IsIpv4LiteralAcceptsDottedQuadBoundaries) {
    EXPECT_TRUE(UdpChannel::isIpv4Literal("0.0.0.0"));
    EXPECT_TRUE(UdpChannel::isIpv4Literal("255.255.255.255"));
    EXPECT_TRUE(UdpChannel::isIpv4Literal("127.0.0.1"));
}

// Every other class the doc names is rejected: empty, a hostname, an IPv6 literal, three octets,
// an out-of-range octet, a port suffix, and leading/trailing whitespace.
TEST(UdpChannelTest, IsIpv4LiteralRejectsEveryOtherClass) {
    EXPECT_FALSE(UdpChannel::isIpv4Literal(""));
    EXPECT_FALSE(UdpChannel::isIpv4Literal("localhost"));
    EXPECT_FALSE(UdpChannel::isIpv4Literal("::1"));
    EXPECT_FALSE(UdpChannel::isIpv4Literal("1.2.3"));
    EXPECT_FALSE(UdpChannel::isIpv4Literal("1.2.3.256"));
    EXPECT_FALSE(UdpChannel::isIpv4Literal("1.2.3.4:7777"));
    EXPECT_FALSE(UdpChannel::isIpv4Literal(" 1.2.3.4"));
    EXPECT_FALSE(UdpChannel::isIpv4Literal("1.2.3.4 "));
}

// Every address localIpv4Addresses reports is a dotted-quad IPv4 literal -- the same class
// UdpChannel::connectTo accepts -- and never loopback or link-local.
// Emptiness is allowed (a sandboxed runner with no configured interface); no specific address or
// count is asserted.
TEST(UdpChannelTest, LocalIpv4AddressesAreLiteralsExcludingLoopbackAndLinkLocal) {
    std::vector<std::string> const addresses = platform::localIpv4Addresses();
    for (std::string const& address : addresses) {
        EXPECT_TRUE(UdpChannel::isIpv4Literal(address)) << address;
        EXPECT_FALSE(address.starts_with("127.")) << address;
        EXPECT_FALSE(address.starts_with("169.254.")) << address;
    }
}

// Regression guard for Windows: sending
// toward a peer whose port has closed must not stop receive() from also returning a live
// datagram queued behind it. On Linux the connection-reset error this guards against cannot even
// be provoked -- UdpChannel's socket is never connect()ed, and POSIX only ever reports
// ECONNREFUSED on a connect()ed UDP socket -- so this is the baseline that keeps passing here and
// the regression guard when the same suite runs on Windows (test.ps1), where the reset really
// does happen.
TEST(UdpChannelTest, ReceiveStillReturnsALiveDatagramAfterSendingTowardAClosedPort) {
    std::unique_ptr<UdpChannel> server;
    std::unique_ptr<UdpChannel> departed;
    try {
        server = std::make_unique<UdpChannel>(0);
        departed = std::make_unique<UdpChannel>(0);
        departed->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }

    // Admit "departed" as a peer, then close its socket -- its port is now unbound.
    departed->send(bytes("hello"));
    PeerId departed_id = PeerId::k_none;
    for (int i = 0; i < 1000 && departed_id == PeerId::k_none; ++i) {
        for (Datagram const& d : server->receive()) departed_id = d.from;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_NE(departed_id, PeerId::k_none) << "the soon-to-depart peer never admitted";
    departed.reset();  // closes the socket

    std::unique_ptr<UdpChannel> live;
    try {
        live = std::make_unique<UdpChannel>(0);
        live->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }

    server->sendTo(departed_id, bytes("to-a-closed-port"));
    live->send(bytes("still-alive"));
    // Both datagrams (and any ICMP the first provokes) land in the OS queue well within this --
    // loopback delivery is sub-millisecond -- so the single receive() call below is the one the
    // header's own doc names: "still returned in this same call".
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    bool saw_live = false;
    for (Datagram const& d : server->receive()) {
        if (str(d.bytes) == "still-alive") saw_live = true;
    }
    EXPECT_TRUE(saw_live)
        << "a send toward a closed port stopped the SAME receive() call from also returning a "
           "live datagram queued behind it (UdpChannel::receive()'s own doc: \"still returned in "
           "this same call\")";
}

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

// --- Payloads larger than one datagram ------------------------------------

namespace {

constexpr std::uint8_t k_hello_byte = 1;
// The first bytes the host tag tests let travel untagged.
constexpr std::array<std::uint8_t, 2> k_exempt_bytes{0x51, 0x52};

std::vector<std::byte> payloadOf(std::size_t size, std::uint8_t salt) {
    std::vector<std::byte> p(size);
    for (std::size_t i = 0; i < size; ++i) {
        p[i] = static_cast<std::byte>((i * 131 + salt) & 0xFF);
    }
    return p;
}

// Pumps `pump` (if any) and collects from `c` until `want` datagrams arrived or ~1 s passed,
// then keeps draining briefly so a duplicate would show.
std::vector<Datagram> collect(Channel& c, std::size_t want, Channel* pump = nullptr) {
    std::vector<Datagram> got;
    for (int i = 0; i < 1000 && got.size() < want; ++i) {
        for (Datagram& d : c.receive()) got.push_back(std::move(d));
        if (pump != nullptr) (void)pump->receive();
        if (got.size() < want) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    for (int i = 0; i < 20; ++i) {
        for (Datagram& d : c.receive()) got.push_back(std::move(d));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return got;
}

// A latch-filtered server and two clients that completed the token handshake with a small Hello.
struct TokenRig {
    std::unique_ptr<UdpChannel> server;
    std::unique_ptr<UdpChannel> a;
    std::unique_ptr<UdpChannel> b;
    PeerId peer_a = PeerId::k_none;
    PeerId peer_b = PeerId::k_none;
};

// Admits `client` to `server` by retrying a one-byte Hello; returns its PeerId (k_none on failure).
PeerId admit(UdpChannel& server, UdpChannel& client) {
    std::size_t const before = server.peerCount();
    for (int attempt = 0; attempt < 20; ++attempt) {
        client.send({std::byte{k_hello_byte}});
        for (int i = 0; i < 50; ++i) {
            for (Datagram const& d : server.receive()) {
                if (server.peerCount() > before) return d.from;
            }
            (void)client.receive();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    return PeerId::k_none;
}

// With `host_tags` all three channels turn setHostTags on.
bool makeTokenRig(TokenRig& rig, bool host_tags = false) {
    try {
        rig.server = std::make_unique<UdpChannel>(0);
        rig.server->setLatchFilter(k_hello_byte);
        rig.a = std::make_unique<UdpChannel>(0);
        rig.b = std::make_unique<UdpChannel>(0);
        rig.a->connectTo("127.0.0.1", rig.server->localPort());
        rig.b->connectTo("127.0.0.1", rig.server->localPort());
        if (host_tags) {
            for (UdpChannel* c : {rig.server.get(), rig.a.get(), rig.b.get()}) {
                c->setHostTags(k_exempt_bytes);
            }
        }
    } catch (std::exception const&) {
        return false;
    }
    rig.peer_a = admit(*rig.server, *rig.a);
    rig.peer_b = admit(*rig.server, *rig.b);
    return true;
}

std::vector<std::size_t> deliverableSizes() {
    return {0, k_max_whole_payload_bytes, k_max_whole_payload_bytes + 1, 10'000,
            k_max_message_bytes};
}

TEST(UdpChannelTest, EveryPayloadUpToTheMessageLimitArrivesWholeBothWaysWithTheTokenOn) {
    TokenRig rig;
    if (!makeTokenRig(rig)) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_NE(rig.peer_a, PeerId::k_none);
    ASSERT_NE(rig.peer_b, PeerId::k_none);
    std::uint8_t salt = 0;
    for (std::size_t const size : deliverableSizes()) {
        // client -> server
        std::vector<std::byte> const up = payloadOf(size, ++salt);
        rig.a->send(up);
        std::vector<Datagram> const at_server = collect(*rig.server, 1);
        ASSERT_EQ(at_server.size(), 1U) << "client to server, size " << size;
        EXPECT_EQ(at_server[0].from, rig.peer_a);
        EXPECT_EQ(at_server[0].bytes, up) << "size " << size;

        // server -> one client
        std::vector<std::byte> const down = payloadOf(size, ++salt);
        rig.server->sendTo(rig.peer_a, down);
        std::vector<Datagram> const at_a = collect(*rig.a, 1);
        ASSERT_EQ(at_a.size(), 1U) << "sendTo, size " << size;
        EXPECT_EQ(at_a[0].bytes, down) << "size " << size;

        // server -> both clients
        std::vector<std::byte> const all = payloadOf(size, ++salt);
        rig.server->broadcast(all);
        std::vector<Datagram> const bcast_a = collect(*rig.a, 1);
        std::vector<Datagram> const bcast_b = collect(*rig.b, 1);
        ASSERT_EQ(bcast_a.size(), 1U) << "broadcast to a, size " << size;
        ASSERT_EQ(bcast_b.size(), 1U) << "broadcast to b, size " << size;
        EXPECT_EQ(bcast_a[0].bytes, all);
        EXPECT_EQ(bcast_b[0].bytes, all);
    }
    EXPECT_EQ(rig.server->oversizeDrops(), 0U);
    EXPECT_EQ(rig.a->oversizeDrops(), 0U);
}

TEST(UdpChannelTest, PayloadOverTheMessageLimitIsNotSentAndCounted) {
    TokenRig rig;
    if (!makeTokenRig(rig)) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_NE(rig.peer_a, PeerId::k_none);
    std::vector<std::byte> const too_big = payloadOf(k_max_message_bytes + 1, 9);

    EXPECT_EQ(rig.server->oversizeDrops(), 0U);
    rig.server->sendTo(rig.peer_a, too_big);
    EXPECT_EQ(rig.server->oversizeDrops(), 1U);
    rig.server->broadcast(too_big);
    EXPECT_EQ(rig.server->oversizeDrops(), 2U) << "a broadcast counts once";
    EXPECT_TRUE(collect(*rig.a, 1).empty());
    EXPECT_TRUE(collect(*rig.b, 1).empty());

    EXPECT_EQ(rig.a->oversizeDrops(), 0U);
    rig.a->send(too_big);
    EXPECT_EQ(rig.a->oversizeDrops(), 1U);
    EXPECT_TRUE(collect(*rig.server, 1).empty());
}

TEST(UdpChannelTest, LargeQueryReplyReachesAConnectToQuerierWhole) {
    constexpr std::uint8_t k_query_byte = 0x42;
    std::vector<std::byte> const reply = payloadOf(16'000, 3);
    std::unique_ptr<UdpChannel> server;
    std::unique_ptr<UdpChannel> querier;
    try {
        server = std::make_unique<UdpChannel>(0);
        server->setLatchFilter(k_hello_byte);
        server->setQueryResponder(k_query_byte, [&reply] { return reply; });
        querier = std::make_unique<UdpChannel>(0);
        querier->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    querier->sendQuery({std::byte{k_query_byte}});
    for (int i = 0; i < 200; ++i) {
        (void)server->receive();
        ASSERT_TRUE(querier->receive().empty()) << "an unverified query drew more than a challenge";
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    querier->sendQuery({std::byte{k_query_byte}});
    std::vector<Datagram> const got = collect(*querier, 1, server.get());
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(got[0].bytes, reply);
    EXPECT_EQ(server->peerCount(), 0U) << "a query admitted a peer";
}

// A raw socket peer: admitted by the token handshake, then reads every datagram the server
// puts on the wire for a maximum-size message.
TEST(UdpChannelTest, NoDatagramOnTheWireExceedsTheDatagramLimit) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = std::make_unique<UdpChannel>(0);
        server->setLatchFilter(k_hello_byte);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    platform::initSockets();
    platform::SocketHandle const fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    ASSERT_TRUE(platform::isValidSocket(fd));
    ASSERT_TRUE(platform::setReceiveTimeout(fd, std::chrono::milliseconds{200}));
    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server->localPort());
    ASSERT_EQ(::inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr), 1);

    auto const send_raw = [&](std::vector<std::byte> const& d) {
        ASSERT_GE(::sendto(fd, platform::sendBuffer(d.data()), platform::bufferLen(d.size()), 0,
                           reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)),
                  0);
    };
    std::vector<std::byte> buf(65536);
    auto const recv_raw = [&]() -> std::optional<std::vector<std::byte>> {
        sockaddr_in from{};
        platform::SocketLen from_len = sizeof(from);
        platform::SocketSSize const n =
            ::recvfrom(fd, platform::recvBuffer(buf.data()), platform::bufferLen(buf.size()), 0,
                       reinterpret_cast<sockaddr*>(&from), &from_len);
        if (n < 0) return std::nullopt;
        return std::vector<std::byte>(buf.begin(), buf.begin() + n);
    };

    // Learn this address's token from the challenge, then Hello with it.
    send_raw({std::byte{k_hello_byte}});
    for (int i = 0; i < 50; ++i) {
        (void)server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::optional<std::vector<std::byte>> const challenge = recv_raw();
    ASSERT_TRUE(challenge.has_value());
    ASSERT_GT(challenge->size(), k_transport_trailer_bytes);
    std::vector<std::byte> hello{std::byte{k_hello_byte}};
    hello.insert(hello.end(),
                 challenge->end() - static_cast<std::ptrdiff_t>(k_transport_trailer_bytes),
                 challenge->end());
    send_raw(hello);
    PeerId peer = PeerId::k_none;
    for (int i = 0; i < 1000 && peer == PeerId::k_none; ++i) {
        for (Datagram const& d : server->receive()) peer = d.from;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_NE(peer, PeerId::k_none) << "the raw peer was never admitted";

    server->sendTo(peer, payloadOf(k_max_message_bytes, 5));
    std::size_t datagrams = 0;
    std::size_t total = 0;
    while (std::optional<std::vector<std::byte>> const d = recv_raw()) {
        ++datagrams;
        total += d->size();
        EXPECT_LE(d->size(), k_max_datagram_bytes);
    }
    EXPECT_GT(datagrams, 1U);
    EXPECT_GE(total, k_max_message_bytes) << "not every fragment reached the raw peer";
    platform::closeSocket(fd);
}

// Fragment datagrams from a socket the server never admitted open no slot, with the latch filter
// on or off.
TEST(UdpChannelTest, FragmentsFromAnUnknownSenderNeverAdmitAPeer) {
    for (bool const latch : {false, true}) {
        std::unique_ptr<UdpChannel> server;
        try {
            server = std::make_unique<UdpChannel>(0);
            if (latch) server->setLatchFilter(k_hello_byte);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP available here: " << e.what();
        }
        platform::initSockets();
        platform::SocketHandle const fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        ASSERT_TRUE(platform::isValidSocket(fd));
        sockaddr_in server_addr{};
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(server->localPort());
        ASSERT_EQ(::inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr), 1);

        // A whole message's fragments, the first byte of the message being the Hello byte.
        std::vector<std::byte> message = payloadOf(3 * k_fragment_chunk_bytes, 1);
        message[0] = std::byte{k_hello_byte};
        std::size_t const before = server->peerCount();
        for (std::vector<std::byte> const& d : fragmentPayload(message, 77)) {
            ASSERT_GE(::sendto(fd, platform::sendBuffer(d.data()), platform::bufferLen(d.size()), 0,
                               reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)),
                      0);
        }
        bool delivered = false;
        for (int i = 0; i < 100; ++i) {
            if (!server->receive().empty()) delivered = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        EXPECT_EQ(server->peerCount(), before) << "latch " << latch;
        EXPECT_FALSE(delivered) << "latch " << latch;
        platform::closeSocket(fd);
    }
}

// The token is checked per datagram before reassembly: an admitted raw peer's fragments carrying
// a wrong token deliver nothing; the same fragments with its own token deliver the message.
TEST(UdpChannelTest, FragmentsWithABadTokenFromAnAdmittedPeerAreDropped) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = std::make_unique<UdpChannel>(0);
        server->setLatchFilter(k_hello_byte);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    platform::initSockets();
    platform::SocketHandle const fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    ASSERT_TRUE(platform::isValidSocket(fd));
    ASSERT_TRUE(platform::setReceiveTimeout(fd, std::chrono::milliseconds{200}));
    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server->localPort());
    ASSERT_EQ(::inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr), 1);
    auto const send_raw = [&](std::vector<std::byte> const& d) {
        ASSERT_GE(::sendto(fd, platform::sendBuffer(d.data()), platform::bufferLen(d.size()), 0,
                           reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)),
                  0);
    };

    send_raw({std::byte{k_hello_byte}});
    for (int i = 0; i < 50; ++i) {
        (void)server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::vector<std::byte> buf(64);
    sockaddr_in from{};
    platform::SocketLen from_len = sizeof(from);
    platform::SocketSSize const n =
        ::recvfrom(fd, platform::recvBuffer(buf.data()), platform::bufferLen(buf.size()), 0,
                   reinterpret_cast<sockaddr*>(&from), &from_len);
    ASSERT_GT(n, static_cast<platform::SocketSSize>(k_transport_trailer_bytes));
    std::vector<std::byte> const token(buf.begin() + n - k_transport_trailer_bytes,
                                       buf.begin() + n);
    std::vector<std::byte> hello{std::byte{k_hello_byte}};
    hello.insert(hello.end(), token.begin(), token.end());
    send_raw(hello);
    bool admitted = false;
    for (int i = 0; i < 1000 && !admitted; ++i) {
        (void)server->receive();
        admitted = server->peerCount() == 1;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(admitted);

    std::vector<std::byte> const message = payloadOf(3 * k_fragment_chunk_bytes, 4);
    std::vector<std::byte> bad = token;
    for (std::byte& b : bad) b ^= std::byte{0x5A};
    auto const send_fragments = [&](std::vector<std::byte> const& trailer, std::uint32_t id) {
        for (std::vector<std::byte> d : fragmentPayload(message, id)) {
            d.insert(d.end(), trailer.begin(), trailer.end());
            send_raw(d);
        }
    };
    send_fragments(bad, 11);
    EXPECT_TRUE(collect(*server, 1).empty()) << "fragments with a bad token were reassembled";

    send_fragments(token, 12);
    std::vector<Datagram> const good = collect(*server, 1);
    ASSERT_EQ(good.size(), 1U) << "positive control: the right token delivers";
    EXPECT_EQ(good[0].bytes, message);
    platform::closeSocket(fd);
}

// A raw loopback UDP socket for hand-made datagrams; closes on destruction.
struct RawSocket {
    platform::SocketHandle fd{};
    std::vector<std::byte> buf = std::vector<std::byte>(65536);

    RawSocket() = default;
    RawSocket(RawSocket const&) = delete;
    RawSocket& operator=(RawSocket const&) = delete;
    ~RawSocket() {
        if (platform::isValidSocket(fd)) platform::closeSocket(fd);
    }

    bool open() {
        platform::initSockets();
        fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (!platform::isValidSocket(fd)) return false;
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_port = 0;
        if (::inet_pton(AF_INET, "127.0.0.1", &local.sin_addr) != 1) return false;
        if (::bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) return false;
        return platform::setReceiveTimeout(fd, std::chrono::milliseconds{100});
    }

    std::uint16_t port() const {
        sockaddr_in local{};
        platform::SocketLen len = sizeof(local);
        ::getsockname(fd, reinterpret_cast<sockaddr*>(&local), &len);
        return ntohs(local.sin_port);
    }

    void sendTo(std::uint16_t to_port, std::vector<std::byte> const& d) const {
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(to_port);
        ::inet_pton(AF_INET, "127.0.0.1", &to.sin_addr);
        ::sendto(fd, platform::sendBuffer(d.data()), platform::bufferLen(d.size()), 0,
                 reinterpret_cast<sockaddr*>(&to), sizeof(to));
    }

    // One datagram, or nullopt after the receive timeout.
    std::optional<std::vector<std::byte>> recv() {
        sockaddr_in from{};
        platform::SocketLen from_len = sizeof(from);
        platform::SocketSSize const n =
            ::recvfrom(fd, platform::recvBuffer(buf.data()), platform::bufferLen(buf.size()), 0,
                       reinterpret_cast<sockaddr*>(&from), &from_len);
        if (n < 0) return std::nullopt;
        return std::vector<std::byte>(buf.begin(), buf.begin() + n);
    }
};

constexpr std::uint8_t k_answered_query_byte = 0x42;
constexpr std::uint8_t k_unanswered_query_byte = 0x43;

std::vector<std::byte> withTrailer(std::uint8_t first, std::vector<std::byte> const& trailer) {
    std::vector<std::byte> d{std::byte{first}};
    d.insert(d.end(), trailer.begin(), trailer.end());
    return d;
}

std::vector<std::byte> trailerOf(std::vector<std::byte> const& datagram) {
    return {datagram.end() - static_cast<std::ptrdiff_t>(k_transport_trailer_bytes),
            datagram.end()};
}

bool isChallenge(std::optional<std::vector<std::byte>> const& d) {
    return d.has_value() && d->size() == 1 + k_transport_trailer_bytes && (*d)[0] == std::byte{0};
}

// Sends `datagram` from `raw`, lets `server` drain it, then reads one datagram at `raw`.
std::optional<std::vector<std::byte>> exchange(UdpChannel& server, RawSocket& raw,
                                               std::vector<std::byte> const& datagram) {
    raw.sendTo(server.localPort(), datagram);
    for (int i = 0; i < 50; ++i) {
        (void)server.receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return raw.recv();
}

TEST(UdpChannelTest, QueryDatagramsAreDroppedChallengedOrAnsweredByTheirToken) {
    std::vector<std::byte> const reply = payloadOf(40, 7);
    for (bool const latch : {false, true}) {
        SCOPED_TRACE(latch ? "latch on" : "latch off");
        std::unique_ptr<UdpChannel> server;
        try {
            server = std::make_unique<UdpChannel>(0);
            if (latch) server->setLatchFilter(k_hello_byte);
            server->setQueryResponder(k_answered_query_byte, [&reply] { return reply; });
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP available here: " << e.what();
        }
        RawSocket a;
        RawSocket b;
        ASSERT_TRUE(a.open());
        ASSERT_TRUE(b.open());

        EXPECT_FALSE(exchange(*server, a, {std::byte{k_answered_query_byte}}).has_value())
            << "a bare request byte drew a reply";
        EXPECT_FALSE(
            exchange(*server, a, withTrailer(k_answered_query_byte, std::vector<std::byte>(7)))
                .has_value())
            << "an 8-byte query drew a reply";

        std::optional<std::vector<std::byte>> const challenge =
            exchange(*server, a, withTrailer(k_answered_query_byte, std::vector<std::byte>(8)));
        ASSERT_TRUE(isChallenge(challenge)) << "a zero trailer must draw the 9-byte challenge";
        std::vector<std::byte> const token = trailerOf(*challenge);

        std::optional<std::vector<std::byte>> const answer =
            exchange(*server, a, withTrailer(k_answered_query_byte, token));
        ASSERT_TRUE(answer.has_value()) << "the right token drew no reply";
        EXPECT_FALSE(isChallenge(answer));
        EXPECT_EQ(*answer, reply) << "a verified reply is the responder's bytes, no trailer";

        EXPECT_TRUE(isChallenge(exchange(*server, b, withTrailer(k_answered_query_byte, token))))
            << "a token bound to another socket must draw only the challenge";

        EXPECT_EQ(server->peerCount(), 0U) << "a querier was counted as a peer";
    }
}

TEST(UdpChannelTest, QueryByteWithoutAResponderGetsNoReplyEvenWithAValidToken) {
    for (bool const latch : {false, true}) {
        SCOPED_TRACE(latch ? "latch on" : "latch off");
        std::unique_ptr<UdpChannel> server;
        try {
            server = std::make_unique<UdpChannel>(0);
            if (latch) server->setLatchFilter(k_hello_byte);
            server->setQueryResponder(k_answered_query_byte, [] { return payloadOf(16, 1); });
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP available here: " << e.what();
        }
        RawSocket a;
        ASSERT_TRUE(a.open());
        std::optional<std::vector<std::byte>> const challenge =
            exchange(*server, a, withTrailer(k_answered_query_byte, std::vector<std::byte>(8)));
        ASSERT_TRUE(isChallenge(challenge));
        EXPECT_FALSE(
            exchange(*server, a, withTrailer(k_unanswered_query_byte, trailerOf(*challenge)))
                .has_value())
            << "a byte with no responder drew a reply";
        // Without the latch any non-query datagram may admit its sender; with it, only a Hello.
        if (latch) EXPECT_EQ(server->peerCount(), 0U);
    }
}

// A raw socket stands in as the server and reads what sendQuery puts on the wire.
TEST(UdpChannelTest, SendQueryAppendsZerosUntilAChallengeTeachesTheToken) {
    std::unique_ptr<UdpChannel> querier;
    RawSocket raw_server;
    try {
        querier = std::make_unique<UdpChannel>(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    ASSERT_TRUE(raw_server.open());
    querier->connectTo("127.0.0.1", raw_server.port());
    std::vector<std::byte> const request{std::byte{k_answered_query_byte}, std::byte{0x10}};

    querier->sendQuery(request);
    std::optional<std::vector<std::byte>> const first = raw_server.recv();
    ASSERT_TRUE(first.has_value());
    std::vector<std::byte> zeros = request;
    zeros.resize(request.size() + k_transport_trailer_bytes, std::byte{0});
    EXPECT_EQ(*first, zeros) << "before a token: request plus 8 zero bytes";

    std::vector<std::byte> const token{std::byte{0x11}, std::byte{0x22}, std::byte{0x33},
                                       std::byte{0x44}, std::byte{0x55}, std::byte{0x66},
                                       std::byte{0x77}, std::byte{0x88}};
    raw_server.sendTo(querier->localPort(), withTrailer(0, token));
    for (int i = 0; i < 50; ++i) {
        EXPECT_TRUE(querier->receive().empty()) << "the challenge surfaced as a Datagram";
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    querier->sendQuery(request);
    std::optional<std::vector<std::byte>> const second = raw_server.recv();
    ASSERT_TRUE(second.has_value());
    std::vector<std::byte> with_token = request;
    with_token.insert(with_token.end(), token.begin(), token.end());
    EXPECT_EQ(*second, with_token) << "after the challenge: request plus the learned token";

    // A later 9-byte 0x00 datagram from the peer is a challenge too: consumed, its token wins.
    std::vector<std::byte> const newer{std::byte{0xA1}, std::byte{0xB2}, std::byte{0xC3},
                                       std::byte{0xD4}, std::byte{0xE5}, std::byte{0xF6},
                                       std::byte{0x07}, std::byte{0x18}};
    raw_server.sendTo(querier->localPort(), withTrailer(0, newer));
    for (int i = 0; i < 50; ++i) {
        EXPECT_TRUE(querier->receive().empty()) << "a later challenge surfaced as a Datagram";
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    querier->sendQuery(request);
    std::optional<std::vector<std::byte>> const third = raw_server.recv();
    ASSERT_TRUE(third.has_value());
    std::vector<std::byte> with_newer = request;
    with_newer.insert(with_newer.end(), newer.begin(), newer.end());
    EXPECT_EQ(*third, with_newer) << "the later challenge's token replaces the learned one";
}

TEST(UdpChannelTest, AChannelRefusingChallengesDropsThemAndKeepsItsToken) {
    std::unique_ptr<UdpChannel> querier;
    RawSocket raw_server;
    try {
        querier = std::make_unique<UdpChannel>(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    ASSERT_TRUE(raw_server.open());
    querier->connectTo("127.0.0.1", raw_server.port());
    std::vector<std::byte> const request{std::byte{k_answered_query_byte}, std::byte{0x10}};
    auto const drain = [&](char const* what) {
        for (int i = 0; i < 50; ++i) {
            EXPECT_TRUE(querier->receive().empty()) << what << " surfaced as a Datagram";
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    auto const with = [&](std::vector<std::byte> const& trailer) {
        std::vector<std::byte> out = request;
        out.insert(out.end(), trailer.begin(), trailer.end());
        return out;
    };
    std::vector<std::byte> const zeros(k_transport_trailer_bytes, std::byte{0});
    std::vector<std::byte> const first{std::byte{0x11}, std::byte{0x22}, std::byte{0x33},
                                       std::byte{0x44}, std::byte{0x55}, std::byte{0x66},
                                       std::byte{0x77}, std::byte{0x88}};
    std::vector<std::byte> const second{std::byte{0xA1}, std::byte{0xB2}, std::byte{0xC3},
                                        std::byte{0xD4}, std::byte{0xE5}, std::byte{0xF6},
                                        std::byte{0x07}, std::byte{0x18}};

    // Off before any token: the challenge is dropped and the query still carries zeros.
    querier->setAcceptChallenge(false);
    querier->sendQuery(request);
    ASSERT_EQ(raw_server.recv(), std::optional(with(zeros)));
    raw_server.sendTo(querier->localPort(), withTrailer(0, first));
    drain("a refused challenge");
    querier->sendQuery(request);
    EXPECT_EQ(raw_server.recv(), std::optional(with(zeros)))
        << "a refused challenge taught a token";

    // On: the next challenge teaches its token.
    querier->setAcceptChallenge(true);
    raw_server.sendTo(querier->localPort(), withTrailer(0, first));
    drain("an accepted challenge");
    querier->sendQuery(request);
    EXPECT_EQ(raw_server.recv(), std::optional(with(first)));

    // Off again: a new challenge neither surfaces nor replaces the learned token.
    querier->setAcceptChallenge(false);
    raw_server.sendTo(querier->localPort(), withTrailer(0, second));
    drain("a refused challenge");
    querier->sendQuery(request);
    EXPECT_EQ(raw_server.recv(), std::optional(with(first)))
        << "a refused challenge replaced the learned token";
}

TEST(UdpChannelTest, AChannelRefusingChallengesIsStillAnsweredByARealServerOnceItHasAToken) {
    std::unique_ptr<UdpChannel> server;
    std::unique_ptr<UdpChannel> client;
    try {
        server = std::make_unique<UdpChannel>(0);
        client = std::make_unique<UdpChannel>(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    std::vector<std::byte> const reply{std::byte{0x7E}, std::byte{0x01}};
    server->setQueryResponder(k_answered_query_byte, [&reply] { return reply; });
    client->connectTo("127.0.0.1", server->localPort());
    client->setAcceptChallenge(false);
    std::vector<std::byte> const request{std::byte{k_answered_query_byte}};
    auto const round = [&] {
        client->sendQuery(request);
        std::vector<std::vector<std::byte>> got;
        for (int i = 0; i < 100; ++i) {
            (void)server->receive();
            for (auto& [from, payload] : client->receive()) got.push_back(std::move(payload));
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return got;
    };
    for (int attempt = 0; attempt < 3; ++attempt) {
        EXPECT_TRUE(round().empty()) << "refusing: no answer and no challenge delivered";
    }
    client->setAcceptChallenge(true);
    EXPECT_TRUE(round().empty()) << "the challenge is consumed, never delivered";
    std::vector<std::vector<std::byte>> const answered = round();
    ASSERT_EQ(answered.size(), 1u);
    EXPECT_EQ(answered.front(), reply);
}

TEST(UdpChannelTest, SendQueryViolatingItsPreconditionSendsNothing) {
    std::unique_ptr<UdpChannel> querier;
    RawSocket raw_server;
    try {
        querier = std::make_unique<UdpChannel>(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    ASSERT_TRUE(raw_server.open());
    querier->connectTo("127.0.0.1", raw_server.port());

    std::vector<std::byte> too_long =
        payloadOf(k_max_datagram_bytes - k_transport_trailer_bytes + 1, 2);
    too_long[0] = std::byte{k_answered_query_byte};
    std::vector<std::byte> fragment_tagged = payloadOf(4, 3);
    fragment_tagged[0] = k_fragment_tag;
    struct Case {
        char const* name;
        std::vector<std::byte> request;
    };
    for (Case const& c : {Case{"empty", {}}, Case{"over the datagram limit", too_long},
                          Case{"fragment tag first", fragment_tagged}}) {
        std::uint64_t const sent_before = querier->bytesSent();
        querier->sendQuery(c.request);
        EXPECT_FALSE(raw_server.recv().has_value()) << c.name << ": a datagram went out";
        EXPECT_EQ(querier->bytesSent(), sent_before) << c.name;
    }

    // Boundary: a request that just fits with the trailer goes out as one datagram.
    std::vector<std::byte> at_limit =
        payloadOf(k_max_datagram_bytes - k_transport_trailer_bytes, 4);
    at_limit[0] = std::byte{k_answered_query_byte};
    querier->sendQuery(at_limit);
    std::optional<std::vector<std::byte>> const got = raw_server.recv();
    ASSERT_TRUE(got.has_value()) << "a request at the limit was not sent";
    EXPECT_EQ(got->size(), k_max_datagram_bytes);
}

// One receive() reads at most k_max_datagrams_per_receive datagrams; the rest wait for the next.
TEST(UdpChannelTest, OneReceiveReadsAtMostItsCapAndLeavesTheRestQueued) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = std::make_unique<UdpChannel>(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    RawSocket raw;
    ASSERT_TRUE(raw.open());
    std::size_t const sent = UdpChannel::k_max_datagrams_per_receive + 200;
    for (std::size_t i = 0; i < sent; ++i) raw.sendTo(server->localPort(), {std::byte{7}});
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::size_t const first = server->receive().size();
    std::size_t total = first;
    for (int i = 0; i < 100; ++i) {
        total += server->receive().size();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_LE(first, UdpChannel::k_max_datagrams_per_receive);
    if (total <= UdpChannel::k_max_datagrams_per_receive) {
        GTEST_SKIP() << "loopback dropped the burst down to " << total
                     << " datagrams, no more than the cap, so the cap is not exercised";
    }
    EXPECT_EQ(first, UdpChannel::k_max_datagrams_per_receive)
        << "more than the cap was queued, so the first call must have read exactly the cap";
}

// Verified queries from one address are answered k_query_answers_per_window times per window;
// the rest are dropped; once the window has passed, the address is answered again.
TEST(UdpChannelTest, VerifiedQueriesAreAnsweredAtMostTheWindowLimitPerAddress) {
    std::vector<std::byte> const reply = payloadOf(40, 9);
    std::unique_ptr<UdpChannel> server;
    int responder_calls = 0;
    try {
        server = std::make_unique<UdpChannel>(0);
        server->setQueryResponder(k_answered_query_byte, [&] {
            ++responder_calls;
            return reply;
        });
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    RawSocket raw;
    ASSERT_TRUE(raw.open());
    std::optional<std::vector<std::byte>> const challenge =
        exchange(*server, raw, withTrailer(k_answered_query_byte, std::vector<std::byte>(8)));
    ASSERT_TRUE(isChallenge(challenge));
    std::vector<std::byte> const query = withTrailer(k_answered_query_byte, trailerOf(*challenge));

    std::size_t const asked = UdpChannel::k_query_answers_per_window + 8;
    for (std::size_t i = 0; i < asked; ++i) raw.sendTo(server->localPort(), query);
    for (int i = 0; i < 50; ++i) {
        (void)server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::size_t answers = 0;
    while (raw.recv().has_value()) ++answers;
    EXPECT_EQ(answers, UdpChannel::k_query_answers_per_window);
    EXPECT_EQ(responder_calls, static_cast<int>(UdpChannel::k_query_answers_per_window));

    std::this_thread::sleep_for(UdpChannel::k_query_window);
    EXPECT_EQ(exchange(*server, raw, query), reply) << "the next window answers again";
}

// --- Admission limit per (address, port) -----------------------------------

// The tokened Hello for `raw`'s own (address, port), learned from the server's challenge.
std::optional<std::vector<std::byte>> tokenedHello(UdpChannel& server, RawSocket& raw) {
    std::optional<std::vector<std::byte>> const challenge =
        exchange(server, raw, {std::byte{k_hello_byte}});
    if (!isChallenge(challenge)) return std::nullopt;
    return withTrailer(k_hello_byte, trailerOf(*challenge));
}

enum class HelloOutcome { k_admitted, k_dropped, k_nothing };

// Sends `hello` from `raw` and pumps `server` until the Hello is admitted (its peer is then
// disconnected, as a host does after a refusal) or counted as an admission drop.
HelloOutcome helloOnce(UdpChannel& server, RawSocket& raw, std::vector<std::byte> const& hello) {
    std::uint64_t const admitted_before = server.admissions();
    std::uint64_t const dropped_before = server.admissionDrops();
    raw.sendTo(server.localPort(), hello);
    for (int i = 0; i < 500; ++i) {
        for (Datagram const& d : server.receive()) server.disconnect(d.from);
        if (server.admissions() > admitted_before) {
            EXPECT_EQ(server.peerCount(), 0U);
            return HelloOutcome::k_admitted;
        }
        if (server.admissionDrops() > dropped_before) return HelloOutcome::k_dropped;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return HelloOutcome::k_nothing;
}

std::unique_ptr<UdpChannel> latchedServer() {
    auto server = std::make_unique<UdpChannel>(0);
    server->setLatchFilter(k_hello_byte);
    return server;
}

// One pair is admitted k_admissions_per_window times; the next Hello is dropped with no peer and
// no reply, and only counted.
TEST(UdpChannelAdmissionTest, APairIsAdmittedUpToTheWindowLimitThenDropped) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = latchedServer();
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    RawSocket raw;
    ASSERT_TRUE(raw.open());
    std::optional<std::vector<std::byte>> const hello = tokenedHello(*server, raw);
    ASSERT_TRUE(hello.has_value());
    EXPECT_EQ(server->admissions(), 0U) << "a challenged Hello is no admission";
    EXPECT_EQ(server->admissionDrops(), 0U);

    for (std::size_t i = 0; i < UdpChannel::k_admissions_per_window; ++i) {
        ASSERT_EQ(helloOnce(*server, raw, *hello), HelloOutcome::k_admitted) << "admission " << i;
    }
    EXPECT_EQ(server->admissions(), UdpChannel::k_admissions_per_window);

    for (int extra = 1; extra <= 3; ++extra) {
        ASSERT_EQ(helloOnce(*server, raw, *hello), HelloOutcome::k_dropped) << "extra " << extra;
        EXPECT_EQ(server->admissionDrops(), static_cast<std::uint64_t>(extra));
    }
    EXPECT_EQ(server->peerCount(), 0U) << "a dropped admission opened a slot";
    EXPECT_FALSE(raw.recv().has_value()) << "a dropped admission drew a reply";
    EXPECT_EQ(server->admissions(), UdpChannel::k_admissions_per_window);
}

// Another port of the same address has its own window.
TEST(UdpChannelAdmissionTest, AnotherPortOfTheSameAddressIsLimitedIndependently) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = latchedServer();
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    RawSocket first;
    RawSocket second;
    ASSERT_TRUE(first.open());
    ASSERT_TRUE(second.open());
    std::optional<std::vector<std::byte>> const hello_first = tokenedHello(*server, first);
    std::optional<std::vector<std::byte>> const hello_second = tokenedHello(*server, second);
    ASSERT_TRUE(hello_first.has_value());
    ASSERT_TRUE(hello_second.has_value());

    for (std::size_t i = 0; i < UdpChannel::k_admissions_per_window; ++i) {
        ASSERT_EQ(helloOnce(*server, first, *hello_first), HelloOutcome::k_admitted);
    }
    ASSERT_EQ(helloOnce(*server, first, *hello_first), HelloOutcome::k_dropped);

    for (std::size_t i = 0; i < UdpChannel::k_admissions_per_window; ++i) {
        EXPECT_EQ(helloOnce(*server, second, *hello_second), HelloOutcome::k_admitted)
            << "second port, admission " << i;
    }
    EXPECT_EQ(helloOnce(*server, second, *hello_second), HelloOutcome::k_dropped);
    EXPECT_EQ(server->admissions(), 2 * UdpChannel::k_admissions_per_window);
    EXPECT_EQ(server->admissionDrops(), 2U);
}

// An admitted peer's further datagrams, Hellos included, are its own traffic, not admissions.
TEST(UdpChannelAdmissionTest, AnAdmittedPeersFurtherDatagramsAreNoAdmissions) {
    std::unique_ptr<UdpChannel> server;
    std::unique_ptr<UdpChannel> client;
    try {
        server = latchedServer();
        client = std::make_unique<UdpChannel>(0);
        client->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    ASSERT_NE(admit(*server, *client), PeerId::k_none);
    EXPECT_EQ(server->admissions(), 1U);

    std::size_t const sent = UdpChannel::k_admissions_per_window + 3;
    for (std::size_t i = 0; i < sent; ++i) client->send({std::byte{k_hello_byte}});
    EXPECT_EQ(collect(*server, sent).size(), sent);
    EXPECT_EQ(server->admissions(), 1U);
    EXPECT_EQ(server->admissionDrops(), 0U);
    EXPECT_EQ(server->peerCount(), 1U);
}

// A connectTo channel admits nobody, so its admission counters stay at zero.
TEST(UdpChannelAdmissionTest, AClientChannelCountsNoAdmissions) {
    std::unique_ptr<UdpChannel> server;
    std::unique_ptr<UdpChannel> client;
    try {
        server = latchedServer();
        client = std::make_unique<UdpChannel>(0);
        client->connectTo("127.0.0.1", server->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    ASSERT_NE(admit(*server, *client), PeerId::k_none);
    server->broadcast({std::byte{k_hello_byte}});
    EXPECT_EQ(collect(*client, 1).size(), 1U);
    EXPECT_EQ(client->admissions(), 0U);
    EXPECT_EQ(client->admissionDrops(), 0U);
}

// With k_admission_limit_entries pairs inside their window, a new pair is dropped too.
TEST(UdpChannelAdmissionTest, ANewPairIsDroppedWhileTheTableIsFullOfLiveWindows) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = latchedServer();
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    std::size_t const pairs = UdpChannel::k_admission_limit_entries + 1;
    std::vector<std::unique_ptr<RawSocket>> sockets;
    for (std::size_t i = 0; i < pairs; ++i) {
        sockets.push_back(std::make_unique<RawSocket>());
        ASSERT_TRUE(sockets.back()->open()) << "socket " << i;
    }
    // Every pair learns its token in one burst.
    for (auto const& s : sockets) s->sendTo(server->localPort(), {std::byte{k_hello_byte}});
    for (int i = 0; i < 200; ++i) {
        (void)server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::vector<std::vector<std::byte>> hellos;
    for (auto const& s : sockets) {
        std::optional<std::vector<std::byte>> const challenge = s->recv();
        ASSERT_TRUE(isChallenge(challenge));
        hellos.push_back(withTrailer(k_hello_byte, trailerOf(*challenge)));
    }

    // Fill the table, in batches below k_max_peers, releasing every admitted peer.
    std::size_t const batch = UdpChannel::k_max_peers / 2;
    for (std::size_t start = 0; start < UdpChannel::k_admission_limit_entries; start += batch) {
        std::size_t const end = std::min(start + batch, UdpChannel::k_admission_limit_entries);
        for (std::size_t i = start; i < end; ++i) {
            sockets[i]->sendTo(server->localPort(), hellos[i]);
        }
        for (int i = 0; i < 1000 && server->admissions() < end; ++i) {
            for (Datagram const& d : server->receive()) server->disconnect(d.from);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        for (Datagram const& d : server->receive()) server->disconnect(d.from);
        ASSERT_EQ(server->admissions(), end);
    }
    ASSERT_EQ(server->admissionDrops(), 0U);

    EXPECT_EQ(helloOnce(*server, *sockets.back(), hellos.back()), HelloOutcome::k_dropped);
    EXPECT_EQ(server->admissions(), UdpChannel::k_admission_limit_entries);
    EXPECT_EQ(server->peerCount(), 0U);
}

// --- Full peer table (setFullReply) ----------------------------------------

// A latched server whose peer table is full, one raw socket per peer, and a stranger that has
// learned its own token.
struct FullTable {
    std::unique_ptr<UdpChannel> server;
    std::vector<std::unique_ptr<RawSocket>> admitted;
    std::vector<std::vector<std::byte>> hellos;  // the tokened Hello of each admitted socket
    std::vector<PeerId> peers;                   // in the order of `admitted`
    RawSocket stranger;
    std::vector<std::byte> stranger_hello;
    std::uint64_t admissions = 0;
};

// Null where no loopback UDP is available; a failure of the filling itself fails the test.
std::unique_ptr<FullTable> fullTable(bool host_tags = false) {
    auto table = std::make_unique<FullTable>();
    try {
        table->server = latchedServer();
        if (host_tags) table->server->setHostTags(k_exempt_bytes);
    } catch (std::exception const&) {
        return nullptr;
    }
    // Every pair learns its token in one burst.
    std::vector<RawSocket*> everyone;
    for (std::size_t i = 0; i < UdpChannel::k_max_peers; ++i) {
        everyone.push_back(table->admitted.emplace_back(std::make_unique<RawSocket>()).get());
    }
    everyone.push_back(&table->stranger);
    for (RawSocket* raw : everyone) {
        EXPECT_TRUE(raw->open());
        raw->sendTo(table->server->localPort(), {std::byte{k_hello_byte}});
    }
    for (int i = 0; i < 100; ++i) {
        (void)table->server->receive();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    for (RawSocket* raw : everyone) {
        std::optional<std::vector<std::byte>> const challenge = raw->recv();
        EXPECT_TRUE(isChallenge(challenge)) << "setup: no challenge";
        if (::testing::Test::HasFailure()) return table;
        table->hellos.push_back(withTrailer(k_hello_byte, trailerOf(*challenge)));
    }
    table->stranger_hello = table->hellos.back();
    table->hellos.pop_back();

    for (std::size_t i = 0; i < table->admitted.size(); ++i) {
        table->admitted[i]->sendTo(table->server->localPort(), table->hellos[i]);
        std::vector<Datagram> const got = pollReceive(*table->server);
        EXPECT_EQ(got.size(), 1U) << "setup: peer " << i;
        table->peers.push_back(got.empty() ? PeerId::k_none : got[0].from);
        if (::testing::Test::HasFailure()) return table;
    }
    EXPECT_EQ(table->server->peerCount(), UdpChannel::k_max_peers) << "setup";
    table->admissions = table->server->admissions();
    return table;
}

void expectTableUntouched(FullTable const& table) {
    EXPECT_EQ(table.server->peerCount(), UdpChannel::k_max_peers);
    EXPECT_EQ(table.server->admissions(), table.admissions);
    EXPECT_EQ(table.server->admissionDrops(), 0U);
}

TEST(UdpChannelFullReplyTest, AVerifiedHelloAtAFullTableGetsTheReplyOnceAndNoPeer) {
    std::unique_ptr<FullTable> const table = fullTable();
    if (table == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    std::vector<std::byte> const reply = payloadOf(5, 3);
    table->server->setFullReply(reply);
    // Every such Hello is answered, more often than one pair may be admitted.
    for (std::size_t i = 0; i < UdpChannel::k_admissions_per_window + 2; ++i) {
        EXPECT_EQ(exchange(*table->server, table->stranger, table->stranger_hello), reply) << i;
    }
    EXPECT_FALSE(table->stranger.recv().has_value()) << "a second reply to one Hello";
    expectTableUntouched(*table);

    std::vector<std::byte> const other = payloadOf(7, 9);
    table->server->setFullReply(other);
    EXPECT_EQ(exchange(*table->server, table->stranger, table->stranger_hello), other)
        << "a second call replaces the reply";
}

TEST(UdpChannelFullReplyTest, AnUnverifiedHelloAtAFullTableGetsTheChallengeOnly) {
    std::unique_ptr<FullTable> const table = fullTable();
    if (table == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    table->server->setFullReply(payloadOf(5, 3));
    std::vector<std::byte> wrong_token = table->stranger_hello;
    wrong_token.back() ^= std::byte{1};
    for (auto const& hello : {std::vector<std::byte>{std::byte{k_hello_byte}}, wrong_token}) {
        EXPECT_TRUE(isChallenge(exchange(*table->server, table->stranger, hello)));
        EXPECT_FALSE(table->stranger.recv().has_value()) << "something came after the challenge";
    }
    expectTableUntouched(*table);
}

TEST(UdpChannelFullReplyTest, WithoutAReplyOrWithAnEmptyOneNothingComesBack) {
    std::unique_ptr<FullTable> const table = fullTable();
    if (table == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    EXPECT_FALSE(exchange(*table->server, table->stranger, table->stranger_hello).has_value());
    table->server->setFullReply(payloadOf(5, 3));
    table->server->setFullReply({});
    EXPECT_FALSE(exchange(*table->server, table->stranger, table->stranger_hello).has_value());
    expectTableUntouched(*table);
}

TEST(UdpChannelFullReplyTest, AdmittedPeersStillGetThroughWhileTheTableIsFull) {
    std::unique_ptr<FullTable> const table = fullTable();
    if (table == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    table->server->setFullReply(payloadOf(5, 3));
    for (std::size_t const i : {std::size_t{0}, table->admitted.size() - 1}) {
        SCOPED_TRACE(i);
        // A Hello and another message, both with the peer's token behind them.
        std::vector<std::byte> other = table->hellos[i];
        other[0] = std::byte{k_hello_byte + 1};
        for (std::vector<std::byte> const& sent : {table->hellos[i], other}) {
            table->admitted[i]->sendTo(table->server->localPort(), sent);
            std::vector<Datagram> const got = pollReceive(*table->server);
            ASSERT_EQ(got.size(), 1U);
            EXPECT_EQ(got[0].from, table->peers[i]);
            EXPECT_EQ(got[0].bytes, std::vector<std::byte>{sent[0]});
        }
        EXPECT_FALSE(table->admitted[i]->recv().has_value()) << "it got the reply for strangers";
        table->server->sendTo(table->peers[i], payloadOf(20, 1));
        EXPECT_EQ(table->admitted[i]->recv(), payloadOf(20, 1));
    }
    expectTableUntouched(*table);
}

TEST(UdpChannelFullReplyTest, OnceAPeerIsDisconnectedTheSameSenderIsAdmitted) {
    std::unique_ptr<FullTable> const table = fullTable();
    if (table == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    std::vector<std::byte> const reply = payloadOf(5, 3);
    table->server->setFullReply(reply);
    ASSERT_EQ(exchange(*table->server, table->stranger, table->stranger_hello), reply);

    table->server->disconnect(table->peers[1]);
    ASSERT_EQ(table->server->peerCount(), UdpChannel::k_max_peers - 1);
    table->stranger.sendTo(table->server->localPort(), table->stranger_hello);
    std::vector<Datagram> const got = pollReceive(*table->server);
    ASSERT_EQ(got.size(), 1U);
    EXPECT_EQ(got[0].bytes, std::vector<std::byte>{std::byte{k_hello_byte}});
    EXPECT_EQ(table->server->peerCount(), UdpChannel::k_max_peers);
    EXPECT_EQ(table->server->admissions(), table->admissions + 1);
    EXPECT_FALSE(table->stranger.recv().has_value()) << "an admitted Hello got the full reply";
}

TEST(UdpChannelFullReplyTest, TheReplySurvivesAMoveOfTheChannel) {
    std::unique_ptr<FullTable> const table = fullTable();
    if (table == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    std::vector<std::byte> const reply = payloadOf(5, 3);
    table->server->setFullReply(reply);

    UdpChannel constructed(std::move(*table->server));
    EXPECT_EQ(exchange(constructed, table->stranger, table->stranger_hello), reply);
    UdpChannel assigned(0);
    assigned = std::move(constructed);
    EXPECT_EQ(exchange(assigned, table->stranger, table->stranger_hello), reply);
}

// --- Host tag (setHostTags) -------------------------------------------------

using Bytes = std::vector<std::byte>;
using Batch = std::vector<Bytes>;

constexpr std::uint8_t k_tagged_byte = 0x61;  // a first byte that is not exempt
constexpr std::uint64_t k_token = 0x1122334455667788;
constexpr std::uint64_t k_other_token = 0xA1B2C3D4E5F60718;

Bytes message(std::uint8_t first, std::size_t size, std::uint8_t salt = 0) {
    Bytes m = payloadOf(size, salt);
    if (!m.empty()) m[0] = std::byte{first};
    return m;
}

Bytes littleEndian(std::uint64_t value, std::size_t size) {
    Bytes out(size);
    for (std::size_t i = 0; i < size; ++i) out[i] = static_cast<std::byte>(value >> (8 * i));
    return out;
}

Bytes operator+(Bytes a, Bytes const& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

Bytes tagOf(std::uint64_t token) {
    return littleEndian(UdpChannel::hostTag(token), UdpChannel::k_host_tag_bytes);
}

Bytes challengeWith(std::uint64_t token) {
    return withTrailer(0, littleEndian(token, k_transport_trailer_bytes));
}

std::uint64_t tokenIn(Bytes const& trailer) {
    std::uint64_t token = 0;
    for (std::size_t i = 0; i < trailer.size(); ++i) {
        token |= std::to_integer<std::uint64_t>(trailer[i]) << (8 * i);
    }
    return token;
}

// Every datagram that reaches `raw` until it stays quiet for its receive timeout.
Batch wire(RawSocket& raw) {
    Batch got;
    while (std::optional<Bytes> d = raw.recv()) got.push_back(std::move(*d));
    return got;
}

// The message in `datagrams`, each a wire datagram that must end in `trailer`.
Batch reassembled(Batch const& datagrams, Bytes const& trailer) {
    FragmentAssembler assembler;
    Batch messages;
    for (Bytes d : datagrams) {
        EXPECT_LE(d.size(), k_max_datagram_bytes);
        if (d.size() < trailer.size()) {
            ADD_FAILURE() << "a datagram of " << d.size() << " bytes has no trailer";
            continue;
        }
        auto const cut = d.end() - static_cast<std::ptrdiff_t>(trailer.size());
        EXPECT_EQ(Bytes(cut, d.end()), trailer);
        d.erase(cut, d.end());
        if (std::optional<Bytes> whole = assembler.accept(d)) messages.push_back(*whole);
    }
    return messages;
}

// A latched server and two raw sockets it has admitted, each with its own token.
struct WireTap {
    std::unique_ptr<UdpChannel> server;
    RawSocket a;
    RawSocket b;
    std::uint64_t token_a = 0;
    std::uint64_t token_b = 0;
    PeerId peer_a = PeerId::k_none;
    PeerId peer_b = PeerId::k_none;
};

std::unique_ptr<WireTap> wireTap(bool host_tags) {
    auto tap = std::make_unique<WireTap>();
    try {
        tap->server = latchedServer();
    } catch (std::exception const&) {
        return nullptr;
    }
    if (host_tags) tap->server->setHostTags(k_exempt_bytes);
    auto const admit_raw = [&](RawSocket& raw, std::uint64_t& token, PeerId& peer) {
        EXPECT_TRUE(raw.open());
        std::optional<Bytes> const hello = tokenedHello(*tap->server, raw);
        ASSERT_TRUE(hello.has_value()) << "setup: the challenge is not the plain 9 bytes";
        token = tokenIn(trailerOf(*hello));
        raw.sendTo(tap->server->localPort(), *hello);
        std::vector<Datagram> const got = pollReceive(*tap->server);
        ASSERT_EQ(got.size(), 1U) << "setup";
        peer = got[0].from;
    };
    admit_raw(tap->a, tap->token_a, tap->peer_a);
    admit_raw(tap->b, tap->token_b, tap->peer_b);
    return tap;
}

TEST(UdpChannelHostTagTest, AHostEndsItsDatagramsInEachPeersOwnTag) {
    std::unique_ptr<WireTap> const tap = wireTap(true);
    if (tap == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    ASSERT_NE(tagOf(tap->token_a), tagOf(tap->token_b));

    for (std::size_t const size : {std::size_t{1}, std::size_t{40}, k_max_whole_payload_bytes}) {
        SCOPED_TRACE(size);
        Bytes const one = message(k_tagged_byte, size, 1);
        tap->server->sendTo(tap->peer_a, one);
        EXPECT_EQ(wire(tap->a), Batch{one + tagOf(tap->token_a)});
        EXPECT_FALSE(tap->b.recv().has_value());

        Bytes const all = message(k_tagged_byte, size, 2);
        tap->server->broadcast(all);
        EXPECT_EQ(wire(tap->a), Batch{all + tagOf(tap->token_a)});
        EXPECT_EQ(wire(tap->b), Batch{all + tagOf(tap->token_b)});
        EXPECT_LE(all.size() + UdpChannel::k_host_tag_bytes, k_max_datagram_bytes);
    }
}

TEST(UdpChannelHostTagTest, AHostSendsExemptAndEmptyPayloadsUnchanged) {
    std::unique_ptr<WireTap> const tap = wireTap(true);
    if (tap == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    for (Bytes const& payload : {message(k_exempt_bytes[0], 1), message(k_exempt_bytes[1], 40),
                                 message(k_exempt_bytes[0], k_max_whole_payload_bytes), Bytes{}}) {
        SCOPED_TRACE(payload.size());
        tap->server->sendTo(tap->peer_a, payload);
        EXPECT_EQ(wire(tap->a), Batch{payload});
        tap->server->broadcast(payload);
        EXPECT_EQ(wire(tap->a), Batch{payload});
        EXPECT_EQ(wire(tap->b), Batch{payload});
    }
}

// A fragment is tagged whatever the first byte of the message it is cut from.
TEST(UdpChannelHostTagTest, AHostTagsEveryFragment) {
    std::unique_ptr<WireTap> const tap = wireTap(true);
    if (tap == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    for (std::uint8_t const first : {k_tagged_byte, k_exempt_bytes[0]}) {
        for (std::size_t const size : {k_max_whole_payload_bytes + 1, k_max_message_bytes}) {
            SCOPED_TRACE(testing::Message() << int{first} << ", size " << size);
            Bytes const payload = message(first, size);
            tap->server->sendTo(tap->peer_a, payload);
            Batch const alone = wire(tap->a);
            EXPECT_GT(alone.size(), 1U);
            EXPECT_EQ(reassembled(alone, tagOf(tap->token_a)), Batch{payload});
            tap->server->broadcast(payload);
            EXPECT_EQ(reassembled(wire(tap->a), tagOf(tap->token_a)), Batch{payload});
            EXPECT_EQ(reassembled(wire(tap->b), tagOf(tap->token_b)), Batch{payload});
        }
    }
}

// The challenge of a host with tags is checked by every wireTap(true): 9 bytes, no more.
TEST(UdpChannelHostTagTest, QueryRepliesAreNeverTagged) {
    for (std::size_t const size : {std::size_t{40}, k_max_whole_payload_bytes + 1}) {
        SCOPED_TRACE(size);
        Bytes const reply = message(k_tagged_byte, size);
        std::unique_ptr<UdpChannel> server;
        try {
            server = latchedServer();
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP available here: " << e.what();
        }
        server->setHostTags(k_exempt_bytes);
        server->setQueryResponder(k_answered_query_byte, [&reply] { return reply; });
        RawSocket raw;
        ASSERT_TRUE(raw.open());
        std::optional<Bytes> const challenge =
            exchange(*server, raw, withTrailer(k_answered_query_byte, Bytes(8)));
        ASSERT_TRUE(isChallenge(challenge));
        raw.sendTo(server->localPort(), withTrailer(k_answered_query_byte, trailerOf(*challenge)));
        for (int i = 0; i < 50; ++i) {
            (void)server->receive();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        Batch const got = wire(raw);
        std::size_t total = 0;
        for (Bytes const& d : got) total += d.size();
        std::size_t untagged = 0;
        for (Bytes const& d : fragmentPayload(reply, 0)) untagged += d.size();
        EXPECT_EQ(total, untagged);
        EXPECT_EQ(reassembled(got, {}), Batch{reply});
    }
}

TEST(UdpChannelHostTagTest, TheFullReplyIsNeverTagged) {
    std::unique_ptr<FullTable> const table = fullTable(/*host_tags=*/true);
    if (table == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    Bytes const reply = message(k_tagged_byte, 5);
    table->server->setFullReply(reply);
    EXPECT_EQ(exchange(*table->server, table->stranger, table->stranger_hello), reply);
}

TEST(UdpChannelHostTagTest, WithoutSetHostTagsAHostTagsNothing) {
    std::unique_ptr<WireTap> const tap = wireTap(false);
    if (tap == nullptr) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_FALSE(HasFailure()) << "setup";
    Bytes const payload = message(k_tagged_byte, 40);
    tap->server->sendTo(tap->peer_a, payload);
    EXPECT_EQ(wire(tap->a), Batch{payload});
    tap->server->broadcast(payload);
    EXPECT_EQ(wire(tap->b), Batch{payload});
}

TEST(UdpChannelHostTagTest, WithoutALatchFilterAHostTagsNothing) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = std::make_unique<UdpChannel>(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    server->setHostTags(k_exempt_bytes);
    RawSocket raw;
    ASSERT_TRUE(raw.open());
    raw.sendTo(server->localPort(), {std::byte{k_tagged_byte}});
    std::vector<Datagram> const got = pollReceive(*server);
    ASSERT_EQ(got.size(), 1U);
    Bytes const payload = message(k_tagged_byte, 40);
    server->sendTo(got[0].from, payload);
    server->broadcast(payload);
    EXPECT_EQ(wire(raw), (Batch{payload, payload}));
}

// A client channel whose host is a raw socket, so the test writes every datagram it gets.
struct ForgedHost {
    RawSocket raw;
    std::unique_ptr<UdpChannel> client;

    // What one receive() call delivers of `datagrams`, all of them queued before it.
    Batch inOneReceive(Batch const& datagrams) {
        for (Bytes const& d : datagrams) raw.sendTo(client->localPort(), d);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        Batch got;
        for (Datagram& d : client->receive()) got.push_back(std::move(d.bytes));
        return got;
    }
    // Whether a datagram tagged for `token` gets through, in a receive() call of its own.
    bool believes(std::uint64_t token) {
        Bytes const probe = message(k_tagged_byte, 12);
        Batch const got = inOneReceive({probe + tagOf(token)});
        if (!got.empty()) EXPECT_EQ(got, Batch{probe});
        return !got.empty();
    }
};

class UdpChannelForgedHostTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_host.client = std::make_unique<UdpChannel>(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP available here: " << e.what();
        }
        ASSERT_TRUE(m_host.raw.open());
        m_host.client->connectTo("127.0.0.1", m_host.raw.port());
    }
    // Turns the check on and teaches the client `k_token`.
    void learnToken() {
        m_host.client->setHostTags(k_exempt_bytes);
        ASSERT_TRUE(m_host.inOneReceive({challengeWith(k_token)}).empty());
    }
    std::uint64_t drops() const { return m_host.client->hostTagDrops(); }
    ForgedHost m_host;
};

TEST_F(UdpChannelForgedHostTest, ADatagramWithTheRightTagArrivesWithoutIt) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    for (std::size_t const size : {std::size_t{1}, std::size_t{40}, k_max_whole_payload_bytes}) {
        Bytes const payload = message(k_tagged_byte, size);
        EXPECT_EQ(m_host.inOneReceive({payload + tagOf(k_token)}), Batch{payload}) << size;
    }
    EXPECT_EQ(drops(), 0U);
}

TEST_F(UdpChannelForgedHostTest, AnExemptDatagramArrivesUnchanged) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    for (std::uint8_t const first : k_exempt_bytes) {
        for (Bytes const& d :
             {message(first, 1), message(first, 40), message(first, 40) + tagOf(k_token)}) {
            EXPECT_EQ(m_host.inOneReceive({d}), Batch{d}) << int{first} << ", " << d.size();
        }
    }
    EXPECT_EQ(drops(), 0U);
}

TEST_F(UdpChannelForgedHostTest, ADatagramWithoutTheRightTagIsDroppedAndCounted) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    Bytes const payload = message(k_tagged_byte, 40);
    Bytes const tag = tagOf(k_token);
    Bytes const big_endian(tag.rbegin(), tag.rend());
    ASSERT_NE(big_endian, tag) << "setup: take another token";
    Batch forged{payload,
                 payload + tagOf(k_other_token),
                 payload + big_endian,
                 payload + tag + Bytes(1),
                 tag + payload,
                 Bytes{},
                 message(k_tagged_byte, 1),
                 message(k_tagged_byte, 4),
                 message(k_tagged_byte, 1) + tagOf(k_other_token)};
    for (std::size_t bit = 0; bit < 8 * tag.size(); ++bit) {
        Bytes flipped = payload + tag;
        flipped[payload.size() + bit / 8] ^= std::byte{1} << (bit % 8);
        forged.push_back(flipped);
    }
    std::uint64_t const bytes_before = m_host.client->bytesReceived();
    for (std::size_t i = 0; i < forged.size(); ++i) {
        EXPECT_TRUE(m_host.inOneReceive({forged[i]}).empty()) << "case " << i;
        EXPECT_EQ(drops(), i + 1) << "case " << i;
    }
    EXPECT_EQ(m_host.client->bytesReceived(), bytes_before);
    EXPECT_TRUE(m_host.believes(k_token)) << "the forgeries cost the client its token";
}

// Four bytes that are the tag itself hold no payload byte.
TEST_F(UdpChannelForgedHostTest, TheTagAloneIsDropped) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    auto const first = std::to_integer<std::uint8_t>(tagOf(k_token)[0]);
    ASSERT_TRUE(first != k_exempt_bytes[0] && first != k_exempt_bytes[1])
        << "setup: take another token";
    EXPECT_TRUE(m_host.inOneReceive({tagOf(k_token)}).empty());
    EXPECT_EQ(drops(), 1U);
}

TEST_F(UdpChannelForgedHostTest, AStrangersDatagramIsNoHostTagDrop) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    RawSocket stranger;
    ASSERT_TRUE(stranger.open());
    stranger.sendTo(m_host.client->localPort(), message(k_tagged_byte, 40));
    stranger.sendTo(m_host.client->localPort(), message(k_tagged_byte, 40) + tagOf(k_token));
    EXPECT_TRUE(m_host.inOneReceive({}).empty());
    EXPECT_EQ(drops(), 0U);
}

TEST_F(UdpChannelForgedHostTest, BeforeAChallengeEverythingArrivesUnchanged) {
    m_host.client->setHostTags(k_exempt_bytes);
    Batch const sent{message(k_tagged_byte, 1), message(k_tagged_byte, 4),
                     message(k_tagged_byte, 40), message(k_tagged_byte, 40) + tagOf(k_token),
                     message(k_exempt_bytes[0], 40)};
    EXPECT_EQ(m_host.inOneReceive(sent), sent);
    EXPECT_EQ(drops(), 0U);
}

TEST_F(UdpChannelForgedHostTest, WithoutSetHostTagsAClientChecksNothing) {
    Batch const sent{message(k_tagged_byte, 1), message(k_tagged_byte, 40),
                     message(k_tagged_byte, 40) + tagOf(k_token)};
    ASSERT_TRUE(m_host.inOneReceive({challengeWith(k_token)}).empty());
    EXPECT_EQ(m_host.inOneReceive(sent), sent);
    // Behind a datagram that ends in the right tag a challenge is taken as ever.
    EXPECT_EQ(m_host.inOneReceive({sent[2], challengeWith(k_other_token)}), Batch{sent[2]});
    m_host.client->sendQuery({std::byte{k_answered_query_byte}});
    EXPECT_EQ(
        m_host.raw.recv(),
        withTrailer(k_answered_query_byte, littleEndian(k_other_token, k_transport_trailer_bytes)));
    EXPECT_EQ(drops(), 0U);
}

TEST_F(UdpChannelForgedHostTest, ASecondCallReplacesTheExemptBytes) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    m_host.client->setHostTags(std::array{k_tagged_byte});
    Bytes const now_exempt = message(k_tagged_byte, 40);
    EXPECT_EQ(m_host.inOneReceive({now_exempt, message(k_exempt_bytes[0], 40)}), Batch{now_exempt});
    EXPECT_EQ(drops(), 1U);
}

TEST_F(UdpChannelForgedHostTest, ALaterChallengeReplacesTheTagOnlyWhileAccepted) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    EXPECT_TRUE(m_host.inOneReceive({challengeWith(k_other_token)}).empty());
    EXPECT_TRUE(m_host.believes(k_other_token));
    EXPECT_FALSE(m_host.believes(k_token));

    m_host.client->setAcceptChallenge(false);
    std::uint64_t const before = drops();
    EXPECT_TRUE(m_host.inOneReceive({challengeWith(k_token)}).empty());
    EXPECT_EQ(drops(), before) << "a refused challenge is no host tag drop";
    EXPECT_FALSE(m_host.believes(k_token));
    EXPECT_TRUE(m_host.believes(k_other_token));
}

TEST_F(UdpChannelForgedHostTest, AChallengeBehindARightlyTaggedDatagramIsIgnored) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    Bytes const payload = message(k_tagged_byte, 40);
    EXPECT_EQ(m_host.inOneReceive({payload + tagOf(k_token), challengeWith(k_other_token)}),
              Batch{payload});
    EXPECT_EQ(drops(), 0U);
    EXPECT_TRUE(m_host.believes(k_token));
    EXPECT_FALSE(m_host.believes(k_other_token));

    // Neither what lies between them nor a second challenge lifts it, and a fragment counts too.
    Bytes const fragment = fragmentPayload(message(k_tagged_byte, 2000), 7)[0];
    Bytes const exempt = message(k_exempt_bytes[0], 5);
    EXPECT_EQ(m_host.inOneReceive({fragment + tagOf(k_token), exempt, payload,
                                   challengeWith(k_other_token), challengeWith(k_other_token)}),
              Batch{exempt});
    EXPECT_TRUE(m_host.believes(k_token));
    EXPECT_FALSE(m_host.believes(k_other_token));
}

TEST_F(UdpChannelForgedHostTest, ADatagramBehindAChallengeNeedsTheNewTag) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    Bytes const payload = message(k_tagged_byte, 40);
    EXPECT_EQ(m_host.inOneReceive({challengeWith(k_other_token), payload + tagOf(k_token)}),
              Batch{});
    EXPECT_EQ(drops(), 1U);
    EXPECT_TRUE(m_host.believes(k_other_token));
}

TEST_F(UdpChannelForgedHostTest, AnExemptOrWronglyTaggedDatagramDoesNotBlockAChallenge) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    std::uint64_t held = k_token;
    std::uint64_t next = k_other_token;
    for (Bytes const& ahead :
         {message(k_exempt_bytes[0], 40) + tagOf(k_token), message(k_tagged_byte, 40)}) {
        (void)m_host.inOneReceive({ahead, challengeWith(next)});
        EXPECT_TRUE(m_host.believes(next));
        EXPECT_FALSE(m_host.believes(held));
        std::swap(held, next);
    }
}

TEST_F(UdpChannelForgedHostTest, ForgedFragmentsDoNotDisturbARealMessage) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    constexpr std::uint32_t k_id = 77;
    Bytes const real = message(k_tagged_byte, 3 * k_fragment_chunk_bytes, 1);
    Batch const parts = fragmentPayload(real, k_id);
    ASSERT_EQ(parts.size(), 3U);
    Batch sent{parts[0] + tagOf(k_token)};
    // Of the same id: another chunk in place of the next one, and one with another count.
    sent.push_back(fragmentPayload(message(0x33, real.size(), 9), k_id)[1]);
    sent.push_back(fragmentPayload(message(0x33, 2 * k_fragment_chunk_bytes, 9), k_id)[1]);
    // Of other ids, more than an assembler holds.
    for (std::uint32_t i = 1; i <= k_max_partial_messages + 1; ++i) {
        sent.push_back(fragmentPayload(real, k_id + i)[0] + tagOf(k_other_token));
    }
    std::size_t const forged = sent.size() - 1;
    sent.push_back(parts[1] + tagOf(k_token));
    sent.push_back(parts[2] + tagOf(k_token));
    EXPECT_EQ(m_host.inOneReceive(sent), Batch{real});
    EXPECT_EQ(drops(), forged);
}

TEST_F(UdpChannelForgedHostTest, AMovedClientStillChecks) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    std::uint64_t dropped = 0;
    auto const check = [&] {
        EXPECT_EQ(drops(), dropped) << "the move lost the count";
        Bytes const exempt = message(k_exempt_bytes[1], 40);
        EXPECT_EQ(m_host.inOneReceive({message(k_tagged_byte, 40), exempt}), Batch{exempt});
        EXPECT_EQ(drops(), ++dropped);
        EXPECT_TRUE(m_host.believes(k_token));
    };
    check();
    m_host.client = std::make_unique<UdpChannel>(std::move(*m_host.client));
    check();
    auto assigned = std::make_unique<UdpChannel>(0);
    *assigned = std::move(*m_host.client);
    m_host.client = std::move(assigned);
    check();
}

TEST_F(UdpChannelForgedHostTest, BytesReceivedCountsAcceptedDatagramsWithTheirTag) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    auto const received = [&] { return m_host.client->bytesReceived(); };
    EXPECT_EQ(received(), 0U) << "a challenge counted";

    Bytes const tagged = message(k_tagged_byte, 40) + tagOf(k_token);
    Bytes const exempt = message(k_exempt_bytes[0], 30);
    // One fragment of a message that never completes.
    Bytes const fragment = fragmentPayload(message(k_tagged_byte, 2000), 7)[0] + tagOf(k_token);
    std::uint64_t expected = 0;
    for (Bytes const& d : {tagged, exempt, fragment}) {
        (void)m_host.inOneReceive({d});
        expected += d.size();
        EXPECT_EQ(received(), expected) << "a datagram of " << d.size() << " bytes";
    }

    // An ignored challenge, then a refused one.
    (void)m_host.inOneReceive({tagged, challengeWith(k_other_token)});
    expected += tagged.size();
    EXPECT_EQ(received(), expected);
    m_host.client->setAcceptChallenge(false);
    (void)m_host.inOneReceive({challengeWith(k_other_token)});
    EXPECT_EQ(received(), expected);

    RawSocket stranger;
    ASSERT_TRUE(stranger.open());
    stranger.sendTo(m_host.client->localPort(), tagged);
    (void)m_host.inOneReceive({});
    EXPECT_EQ(received(), expected);
}

TEST(UdpChannelTest, AServersBytesReceivedCountsWhatItsPeersSendWithTheirToken) {
    std::unique_ptr<UdpChannel> server;
    try {
        server = latchedServer();
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP available here: " << e.what();
    }
    server->setQueryResponder(k_answered_query_byte, [] { return payloadOf(16, 1); });
    RawSocket raw;
    ASSERT_TRUE(raw.open());
    std::optional<Bytes> const hello = tokenedHello(*server, raw);
    ASSERT_TRUE(hello.has_value());
    Bytes const token = trailerOf(*hello);
    ASSERT_TRUE(exchange(*server, raw, withTrailer(k_answered_query_byte, token)).has_value());
    EXPECT_EQ(server->bytesReceived(), 0U) << "a challenged Hello or a query counted";

    std::uint64_t expected = 0;
    // The admitting Hello, a message, and one fragment of a message that never completes.
    for (Bytes const& d : {*hello, message(k_tagged_byte, 40) + token,
                           fragmentPayload(message(k_tagged_byte, 2000), 7)[0] + token}) {
        (void)exchange(*server, raw, d);
        expected += d.size();
        EXPECT_EQ(server->bytesReceived(), expected) << "a datagram of " << d.size() << " bytes";
    }
    ASSERT_EQ(server->peerCount(), 1U);

    Bytes wrong = message(k_tagged_byte, 40) + token;
    wrong.back() ^= std::byte{1};
    (void)exchange(*server, raw, wrong);
    EXPECT_EQ(server->bytesReceived(), expected) << "a wrong token counted";
}

// `a` of `rig` and the server exchange messages of every size class both ways, byte for byte.
void expectExchange(TokenRig& rig) {
    std::uint8_t salt = 0;
    for (std::size_t const size :
         {std::size_t{1}, k_max_whole_payload_bytes, k_max_message_bytes}) {
        SCOPED_TRACE(size);
        for (std::uint8_t const first : {k_tagged_byte, k_exempt_bytes[0]}) {
            Bytes const down = message(first, size, ++salt);
            rig.server->sendTo(rig.peer_a, down);
            std::vector<Datagram> const at_a = collect(*rig.a, 1);
            ASSERT_EQ(at_a.size(), 1U);
            EXPECT_EQ(at_a[0].bytes, down);

            Bytes const up = message(first, size, ++salt);
            rig.a->send(up);
            std::vector<Datagram> const at_server = collect(*rig.server, 1);
            ASSERT_EQ(at_server.size(), 1U);
            EXPECT_EQ(at_server[0].from, rig.peer_a);
            EXPECT_EQ(at_server[0].bytes, up);
        }
    }
    EXPECT_EQ(rig.a->hostTagDrops(), 0U);
}

TEST(UdpChannelHostTagTest, HostAndClientExchangeEverySizeAlsoAfterTheyMoved) {
    TokenRig rig;
    if (!makeTokenRig(rig, /*host_tags=*/true)) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_NE(rig.peer_a, PeerId::k_none);
    expectExchange(rig);
    for (std::unique_ptr<UdpChannel>* channel : {&rig.server, &rig.a}) {
        *channel = std::make_unique<UdpChannel>(std::move(**channel));
    }
    {
        SCOPED_TRACE("moved by constructor");
        expectExchange(rig);
    }
    for (std::unique_ptr<UdpChannel>* channel : {&rig.server, &rig.a}) {
        auto assigned = std::make_unique<UdpChannel>(0);
        *assigned = std::move(**channel);
        *channel = std::move(assigned);
    }
    {
        SCOPED_TRACE("moved by assignment");
        expectExchange(rig);
    }
}

TEST(UdpChannelHostTagTest, AClientFollowsAHostThatRestartsOnItsPort) {
    TokenRig rig;
    if (!makeTokenRig(rig, /*host_tags=*/true)) GTEST_SKIP() << "no loopback UDP available here";
    ASSERT_NE(rig.peer_a, PeerId::k_none);
    expectExchange(rig);
    std::uint16_t const port = rig.server->localPort();
    rig.server.reset();
    rig.server = std::make_unique<UdpChannel>(port);
    rig.server->setLatchFilter(k_hello_byte);
    rig.server->setHostTags(k_exempt_bytes);
    rig.peer_a = admit(*rig.server, *rig.a);
    ASSERT_NE(rig.peer_a, PeerId::k_none) << "the new host never admitted the client";
    expectExchange(rig);
}

// --- The receive buffer ------------------------------------------------------

TEST_F(UdpChannelForgedHostTest, AShortDatagramBehindALongOneHoldsNothingOfIt) {
    Bytes const long_one = message(k_tagged_byte, 65'000);
    Bytes const short_one{std::byte{k_tagged_byte}, std::byte{2}, std::byte{3}};
    EXPECT_EQ(m_host.inOneReceive({long_one}), Batch{long_one});
    EXPECT_EQ(m_host.inOneReceive({long_one, short_one}), (Batch{long_one, short_one}));
}

// An empty datagram is judged as empty, whatever the one before it left in the buffer.
TEST_F(UdpChannelForgedHostTest, AnEmptyDatagramIsNotTakenForTheOneBeforeIt) {
    ASSERT_NO_FATAL_FAILURE(learnToken());
    Bytes const tagged = message(k_tagged_byte, 40);
    Bytes const exempt = message(k_exempt_bytes[0], 40);
    EXPECT_EQ(m_host.inOneReceive({exempt, Bytes{}, tagged + tagOf(k_token), Bytes{}}),
              (Batch{exempt, tagged}));
    EXPECT_EQ(drops(), 2U);
}

}  // namespace

}  // namespace unbound
