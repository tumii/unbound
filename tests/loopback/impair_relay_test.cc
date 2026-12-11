/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// ImpairRelay over real loopback sockets: a host-side UdpChannel without a latch filter stands in
// for the host, and client UdpChannels connectTo the relay's front ports.
#include "tests/loopback/impair_relay.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/udp_channel.hpp"

namespace unbound::loopback {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

// A test message: a non-zero tag byte (never a token challenge) and a 32-bit number.
std::vector<std::byte> message(std::uint32_t number) {
    std::vector<std::byte> bytes{std::byte{0x7F}};
    for (int i = 0; i < 4; ++i)
        bytes.push_back(static_cast<std::byte>((number >> (8 * i)) & 0xFFU));
    return bytes;
}

// The number of a test message; nullopt for anything else.
std::optional<std::uint32_t> numberOf(std::vector<std::byte> const& bytes) {
    if (bytes.size() != 5 || bytes[0] != std::byte{0x7F}) return std::nullopt;
    std::uint32_t number = 0;
    for (int i = 0; i < 4; ++i) number |= std::to_integer<std::uint32_t>(bytes[1 + i]) << (8 * i);
    return number;
}

struct Arrival {
    std::uint32_t number = 0;
    PeerId from = PeerId::k_none;
    Clock::time_point at;
};

// Drains `channel` every 1 ms into `out` until `want` test messages arrived or `budget` ended.
void collect(UdpChannel& channel, std::vector<Arrival>& out, std::size_t want,
             milliseconds budget) {
    auto const deadline = Clock::now() + budget;
    while (out.size() < want && Clock::now() < deadline) {
        for (auto const& d : channel.receive()) {
            if (auto const n = numberOf(d.bytes)) out.push_back({*n, d.from, Clock::now()});
        }
        std::this_thread::sleep_for(milliseconds(1));
    }
}

// One relay with a stand-in host and the client channels of its routes.
struct Rig {
    std::unique_ptr<UdpChannel> host;
    std::unique_ptr<ImpairRelay> relay;
    std::vector<std::unique_ptr<UdpChannel>> clients;

    explicit Rig(std::uint64_t seed) {
        host = std::make_unique<UdpChannel>(0);
        relay = std::make_unique<ImpairRelay>(host->localPort(), seed);
    }
    // Adds a route and a client connected to its front port; returns the client.
    UdpChannel& addClient(Impairment up = {}, Impairment down = {}) {
        std::size_t const route = relay->addRoute(up, down);
        auto client = std::make_unique<UdpChannel>(0);
        client->connectTo("127.0.0.1", relay->frontPort(route));
        clients.push_back(std::move(client));
        return *clients.back();
    }
};

// Builds a rig, or nullptr when this machine has no loopback UDP.
std::unique_ptr<Rig> makeRig(std::uint64_t seed, std::string* why) {
    try {
        return std::make_unique<Rig>(seed);
    } catch (std::exception const& e) {
        *why = e.what();
        return nullptr;
    }
}

#define MAKE_RIG(name, seed)                \
    std::string name##_why;                 \
    auto name = makeRig(seed, &name##_why); \
    if (!name) GTEST_SKIP() << "no loopback UDP here: " << name##_why

TEST(ImpairRelayTest, RoutesAreNumberedInOrderWithTheirOwnFrontPorts) {
    MAKE_RIG(rig, 1);
    EXPECT_EQ(rig->relay->routeCount(), 0U);
    EXPECT_EQ(rig->relay->addRoute({}, {}), 0U);
    EXPECT_EQ(rig->relay->addRoute({}, {}), 1U);
    EXPECT_EQ(rig->relay->routeCount(), 2U);
    EXPECT_NE(rig->relay->frontPort(0), rig->relay->frontPort(1));
    EXPECT_NE(rig->relay->frontPort(0), rig->host->localPort());
}

TEST(ImpairRelayTest, UnimpairedMessagesArriveWholeInOrderFromOnePeerAndRepliesReturn) {
    MAKE_RIG(rig, 1);
    UdpChannel& client = rig->addClient();
    for (std::uint32_t n = 0; n < 100; ++n) client.send(message(n));
    std::vector<Arrival> up;
    collect(*rig->host, up, 100, milliseconds(2000));
    ASSERT_EQ(up.size(), 100U);
    for (std::uint32_t n = 0; n < 100; ++n) {
        EXPECT_EQ(up[n].number, n);
        EXPECT_EQ(up[n].from, up[0].from);
    }
    EXPECT_NE(up[0].from, PeerId::k_none);

    for (std::uint32_t n = 0; n < 100; ++n) rig->host->sendTo(up[0].from, message(1000 + n));
    std::vector<Arrival> down;
    collect(client, down, 100, milliseconds(2000));
    ASSERT_EQ(down.size(), 100U);
    for (std::uint32_t n = 0; n < 100; ++n) EXPECT_EQ(down[n].number, 1000 + n);
}

TEST(ImpairRelayTest, TwoRoutesAreTwoPeersAtTheHost) {
    MAKE_RIG(rig, 1);
    UdpChannel& first = rig->addClient();
    UdpChannel& second = rig->addClient();
    first.send(message(1));
    second.send(message(2));
    std::vector<Arrival> up;
    collect(*rig->host, up, 2, milliseconds(2000));
    ASSERT_EQ(up.size(), 2U);
    EXPECT_NE(up[0].from, up[1].from);
}

TEST(ImpairRelayTest, UpDelayHoldsEveryMessageAtLeastTheDelay) {
    MAKE_RIG(rig, 1);
    UdpChannel& client = rig->addClient(Impairment{.delay_ms = 40}, {});
    std::vector<Clock::time_point> sent;
    std::vector<Arrival> up;
    for (std::uint32_t n = 0; n < 20; ++n) {
        sent.push_back(Clock::now());
        client.send(message(n));
        for (auto const& d : rig->host->receive()) {
            if (auto const v = numberOf(d.bytes)) up.push_back({*v, d.from, Clock::now()});
        }
        std::this_thread::sleep_for(milliseconds(5));
    }
    collect(*rig->host, up, 20, milliseconds(1000));
    ASSERT_EQ(up.size(), 20U);
    for (auto const& a : up) {
        ASSERT_LT(a.number, sent.size());
        auto const took = a.at - sent[a.number];
        EXPECT_GE(took, milliseconds(40)) << "message " << a.number;
        EXPECT_LE(took, milliseconds(240)) << "message " << a.number;
    }
}

TEST(ImpairRelayTest, FullUpLossCutsTheRouteUntilTheImpairmentIsLifted) {
    MAKE_RIG(rig, 1);
    UdpChannel& client = rig->addClient(Impairment{.loss_pct = 100.0}, {});
    std::vector<Arrival> up;
    for (std::uint32_t n = 0; n < 10; ++n) client.send(message(n));
    collect(*rig->host, up, 1, milliseconds(300));
    EXPECT_TRUE(up.empty());

    rig->relay->setImpairment(0, {}, {});
    client.send(message(77));
    collect(*rig->host, up, 1, milliseconds(2000));
    ASSERT_EQ(up.size(), 1U);
    EXPECT_EQ(up[0].number, 77U);
}

// The numbers of 500 messages sent one per ms through a relay seeded `seed` at 30 % up loss.
std::set<std::uint32_t> deliveredAtThirtyPercent(std::uint64_t seed) {
    std::string why;
    auto rig = makeRig(seed, &why);
    if (!rig) return {};
    UdpChannel& client = rig->addClient(Impairment{.loss_pct = 30.0}, {});
    std::vector<Arrival> up;
    for (std::uint32_t n = 0; n < 500; ++n) {
        client.send(message(n));
        for (auto const& d : rig->host->receive()) {
            if (auto const v = numberOf(d.bytes)) up.push_back({*v, d.from, Clock::now()});
        }
        std::this_thread::sleep_for(milliseconds(1));
    }
    collect(*rig->host, up, 500, milliseconds(300));
    std::set<std::uint32_t> numbers;
    for (auto const& a : up) numbers.insert(a.number);
    return numbers;
}

TEST(ImpairRelayTest, SameSeedDropsTheSameMessagesAndAnotherSeedOthers) {
    MAKE_RIG(probe, 1);
    probe.reset();
    auto const first = deliveredAtThirtyPercent(11);
    auto const again = deliveredAtThirtyPercent(11);
    auto const other = deliveredAtThirtyPercent(12);
    ASSERT_FALSE(first.empty());
    EXPECT_LT(first.size(), 500U) << "30 % loss dropped nothing";
    EXPECT_EQ(first, again);
    EXPECT_NE(first, other);
}

TEST(ImpairRelayTest, JitterReordersMessages) {
    MAKE_RIG(rig, 1);
    UdpChannel& client = rig->addClient(Impairment{.jitter_ms = 30}, {});
    std::vector<Arrival> up;
    for (std::uint32_t n = 0; n < 200; ++n) {
        client.send(message(n));
        for (auto const& d : rig->host->receive()) {
            if (auto const v = numberOf(d.bytes)) up.push_back({*v, d.from, Clock::now()});
        }
        std::this_thread::sleep_for(milliseconds(1));
    }
    collect(*rig->host, up, 200, milliseconds(1000));
    ASSERT_EQ(up.size(), 200U) << "jitter alone lost messages";
    EXPECT_FALSE(std::is_sorted(up.begin(), up.end(), [](Arrival const& a, Arrival const& b) {
        return a.number < b.number;
    }));
}

TEST(ImpairRelayTest, ChangingTheImpairmentStillDeliversHeldMessages) {
    MAKE_RIG(rig, 1);
    UdpChannel& client = rig->addClient(Impairment{.delay_ms = 200}, {});
    for (std::uint32_t n = 0; n < 10; ++n) client.send(message(n));
    // Let the relay take them in under the old impairment before it changes.
    std::this_thread::sleep_for(milliseconds(20));
    rig->relay->setImpairment(0, {}, {});
    std::vector<Arrival> up;
    collect(*rig->host, up, 10, milliseconds(2000));
    std::set<std::uint32_t> numbers;
    for (auto const& a : up) numbers.insert(a.number);
    EXPECT_EQ(numbers.size(), 10U);
}

}  // namespace
}  // namespace unbound::loopback
