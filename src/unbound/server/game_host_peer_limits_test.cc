/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/state/world.hpp"

// What one peer can make the host do: how many of a joiner's pings are answered, and what becomes
// of a peer whose Hello names no nonce.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr auto k_burst = static_cast<std::size_t>(k_ping_burst);
// The whole host ticks in which a joiner earns one more answered ping.
constexpr int k_refill_ticks =
    static_cast<int>((k_ping_refill_ns + k_test_tick_ns - 1) / k_test_tick_ns);
// A client sends one ping per 500 ms.
constexpr int k_client_ping_ticks = static_cast<int>(500'000'000 / k_test_tick_ns);

// The host's end of a link; notes whom the host sends to and whom it disconnects.
class NotingChannel : public Channel {
   public:
    explicit NotingChannel(Channel& inner) : m_inner(&inner) {}
    void sendTo(PeerId peer, Bytes payload) override {
        sent_to.push_back(peer);
        m_inner->sendTo(peer, std::move(payload));
    }
    void broadcast(Bytes payload) override { m_inner->broadcast(std::move(payload)); }
    std::vector<Datagram> receive() override { return m_inner->receive(); }
    void disconnect(PeerId peer) override {
        disconnected.push_back(peer);
        m_inner->disconnect(peer);
    }

    std::vector<PeerId> sent_to;
    std::vector<PeerId> disconnected;

   private:
    Channel* m_inner;
};

struct Client {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::vector<std::int64_t> pongs;  // their stamps
    std::size_t welcomes = 0;

    void ping(int count) const {
        for (int i = 0; i < count; ++i) link->send(encodePing(i));
    }
};

struct Rig {
    LoopbackLink link;
    NotingChannel channel{link.server()};
    GameHost host{
        makeFlatMap(),
        WorldState{},
        &channel,
        [](Loadout const& loadout, double x, double y) { return makeAgent(x, y, 0, loadout.suit); },
        256,
        5};
    std::deque<Client> clients;

    void step() {
        for (Client& client : clients) {
            for (Bytes& out : client.stream.drainOutgoing(++client.now_ticks)) {
                client.link->send(std::move(out));
            }
        }
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        for (Client& client : clients) {
            std::vector<Bytes> got;
            for (auto& [from, dg] : client.link->receive()) {
                client.stream.unwrap(std::move(dg), &got);
            }
            for (Bytes const& m : got) {
                if (messageType(m) == MessageType::k_pong) client.pongs.push_back(decodePong(m));
                if (messageType(m) == MessageType::k_welcome) ++client.welcomes;
            }
        }
    }
    void run(int count) {
        for (int t = 0; t < count; ++t) step();
    }
    Client& join() {
        Client& client = clients.emplace_back();
        client.link = clients.size() == 1 ? &link.client() : &link.addClient();
        client.link->send(encodeHello());
        run(3);
        EXPECT_EQ(host.joinerCount(), clients.size()) << "setup";
        return client;
    }
};

// A Hello of this build's version that ends before its nonce does.
Bytes helloWithoutNonce() {
    Bytes hello = encodeHello(k_game_version, 7);
    hello.pop_back();
    EXPECT_TRUE(decodeHelloVersion(hello) == k_game_version) << "setup";
    EXPECT_FALSE(decodeHelloNonce(hello).has_value()) << "setup";
    return hello;
}

// --- pings ---------------------------------------------------------------------------------------

TEST(GameHostPingLimitTest, ABurstIsAnsweredInFullAndTheNextPingOfTheTickIsNot) {
    Rig rig;
    Client& c = rig.join();
    c.ping(k_ping_burst + 1);
    rig.step();
    std::vector<std::int64_t> expected;
    for (int i = 0; i < k_ping_burst; ++i) expected.push_back(i);
    EXPECT_EQ(c.pongs, expected) << "one pong each, with its stamp";
    rig.run(2 * k_refill_ticks);
    EXPECT_EQ(c.pongs, expected) << "an unanswered ping is not answered later";
}

TEST(GameHostPingLimitTest, OneMoreIsAnsweredPerRefillAndNeverMoreThanABurst) {
    Rig rig;
    Client& c = rig.join();
    c.ping(k_ping_burst);
    rig.step();
    ASSERT_EQ(c.pongs.size(), k_burst);
    for (int refill = 0; refill < 3; ++refill) {
        c.pongs.clear();
        rig.run(k_refill_ticks - 1);
        c.ping(2);
        rig.step();
        EXPECT_EQ(c.pongs.size(), 1u) << refill;
    }
    c.pongs.clear();
    rig.run(k_refill_ticks * (k_ping_burst + 3));
    c.ping(2 * k_ping_burst);
    rig.step();
    EXPECT_EQ(c.pongs.size(), k_burst);
}

TEST(GameHostPingLimitTest, APingAsOftenAsAClientSendsItIsAlwaysAnswered) {
    Rig rig;
    Client& c = rig.join();
    for (std::size_t sent = 1; sent <= 4 * k_burst; ++sent) {
        c.ping(1);
        rig.run(k_client_ping_ticks);
        ASSERT_EQ(c.pongs.size(), sent);
    }
}

TEST(GameHostPingLimitTest, AFloodingJoinerCostsAnotherNoPong) {
    Rig rig;
    Client& flooding = rig.join();
    Client& other = rig.join();
    for (int t = 0; t < 3 * k_refill_ticks; ++t) {
        flooding.ping(k_ping_burst);
        rig.step();
    }
    ASSERT_LT(flooding.pongs.size(), 2 * k_burst) << "setup: it is over its limit";
    flooding.ping(k_ping_burst);
    other.ping(k_ping_burst);
    rig.step();
    EXPECT_EQ(other.pongs.size(), k_burst);
}

TEST(GameHostPingLimitTest, AJoinerThatOnlyPingsTooOftenIsNotTimedOut) {
    Rig rig;
    Client& c = rig.join();
    for (int t = 0; t < 2 * k_client_timeout_ticks; ++t) {
        c.ping(3);
        rig.step();
    }
    EXPECT_LT(c.pongs.size(), static_cast<std::size_t>(k_client_timeout_ticks)) << "setup";
    EXPECT_EQ(rig.host.joinerCount(), 1u);
}

// --- a Hello without a nonce ---------------------------------------------------------------------

TEST(GameHostNoncelessHelloTest, AStrangersIsNotAnsweredAndItsPeerIsDisconnected) {
    Rig rig;
    (void)rig.join();
    Channel& stranger = rig.link.addClient();
    PeerId const peer = rig.link.peerOf(1);
    for (std::size_t again = 1; again <= 2; ++again) {
        stranger.send(helloWithoutNonce());
        rig.run(3);
        EXPECT_EQ(rig.channel.disconnected, std::vector<PeerId>(again, peer));
        EXPECT_EQ(std::count(rig.channel.sent_to.begin(), rig.channel.sent_to.end(), peer), 0);
        EXPECT_TRUE(stranger.receive().empty());
        EXPECT_EQ(rig.host.joinerCount(), 1u);
    }
    stranger.send(encodeHello());
    rig.run(3);
    EXPECT_EQ(rig.host.joinerCount(), 2u) << "a whole Hello is welcome afterwards";
}

TEST(GameHostNoncelessHelloTest, AJoinersIsIgnoredAndItStays) {
    Rig rig;
    Client& c = rig.join();
    rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 1);
    std::size_t const welcomes = c.welcomes;
    c.link->send(helloWithoutNonce());
    rig.run(3);
    EXPECT_EQ(rig.host.joinerCount(), 1u);
    EXPECT_TRUE(rig.channel.disconnected.empty());
    EXPECT_EQ(c.welcomes, welcomes) << "it is not answered";
    c.ping(1);
    rig.step();
    EXPECT_EQ(c.pongs.size(), 1u) << "and is served as before";
}

}  // namespace
}  // namespace unbound
