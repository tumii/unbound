#include "src/unbound/net/udp_channel.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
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

bool makeTokenRig(TokenRig& rig) {
    try {
        rig.server = std::make_unique<UdpChannel>(0);
        rig.server->setLatchFilter(k_hello_byte);
        rig.a = std::make_unique<UdpChannel>(0);
        rig.b = std::make_unique<UdpChannel>(0);
        rig.a->connectTo("127.0.0.1", rig.server->localPort());
        rig.b->connectTo("127.0.0.1", rig.server->localPort());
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

}  // namespace

}  // namespace unbound
