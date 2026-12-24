/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/joiner_link.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

// Smoke: a joined client loses all traffic both ways, declares the outage and re-Hellos with a
// new Hello episode; a host bundle and a Welcome of the old epoch then reach it after the host
// answered the new Hello. The client follows the JoinerLink helpers as the session thread does.
namespace unbound {
namespace {

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

// The silence after which this hand-driven client declares an outage (its own choice; the host's
// client timeout is far longer, so the host still holds the old stream at the re-Hello).
constexpr int k_declare_after_ticks = 60;

struct HandClient {
    Channel* channel = nullptr;
    JoinerLink link;
    ReliableStream stream;
    // Chat texts delivered by the reliable stream, in delivery order.
    std::vector<std::string> delivered;
    std::vector<std::uint32_t> adopted_epochs;
    std::vector<std::uint32_t> stale_epochs;
    // The epochs the client reset its stream to at a Welcome.
    std::vector<std::uint32_t> stream_resets;
    std::vector<std::int64_t> owed_acks;
    // Copies of what arrived, for the outage replay.
    std::optional<std::vector<std::byte>> first_welcome;
    int silent_ticks = 0;

    void hello() { channel->send(encodeHello(k_game_version, link.hello_nonce)); }

    void onWelcome(std::vector<std::byte> const& dg) {
        std::uint32_t const epoch = decodeWelcomeStreamEpoch(dg);
        WelcomeFacts const facts{decodeWelcomeAgentId(dg), decodeWelcomeMapGeneration(dg),
                                 toNanos(decodeWelcomeWorld(dg).tick), epoch};
        if (welcomeRestartsStream(link, epoch)) {
            stream.reset(epoch);
            stream_resets.push_back(epoch);
        }
        if (adoptWelcome(link, facts).has_value()) {
            adopted_epochs.push_back(epoch);
            if (facts.agent_id == k_unspawned_agent_id) {
                channel->send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            }
        } else {
            stale_epochs.push_back(epoch);
        }
    }

    // Handles one datagram as the session's receive loop does.
    void handle(std::vector<std::byte> dg) {
        try {
            if (messageType(dg) == MessageType::k_welcome) {
                if (!first_welcome) first_welcome = dg;
                onWelcome(dg);
                return;
            }
            // While the host's stream for us is about to restart, raw bundles are not unwrapped.
            if (messageType(dg) == MessageType::k_reliable && awaitsReliableRestart(link)) return;
            if (messageType(dg) == MessageType::k_snapshot_part) {
                SnapshotPartHeader const h = decodeSnapshotPartHeader(dg);
                if (h.index + 1 == h.count) owed_acks.push_back(h.tick_ns);
            }
            std::vector<std::vector<std::byte>> inner;
            stream.unwrap(std::move(dg), &inner);
            for (std::vector<std::byte> const& m : inner) {
                if (messageType(m) == MessageType::k_chat_line) {
                    delivered.push_back(decodeChatLine(m).text);
                } else if (messageType(m) == MessageType::k_welcome) {
                    onWelcome(m);
                }
            }
        } catch (std::exception const&) {
        }
    }
};

TEST(HelloEpochSmokeTest, AfterAnOutageOnlyTheNewEpochIsAdoptedAndDelivered) {
    LoopbackLink link{LinkConditions{.latency_ticks = 3}};
    GameHost host{makeFlatMap(),
                  egoWorld(),
                  &link.server(),
                  [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
                  256,
                  5};
    HandClient c;
    c.channel = &link.client();
    c.link.hello_nonce = 41;  // the session's seed
    (void)beginHelloEpisode(c.link);
    c.hello();

    bool outage = false;
    // Set for the re-Hello: the stale copies are handled just before the new Welcome.
    std::optional<std::uint32_t> inject_before_welcome_of;
    std::size_t delivered_at_injection = 0;
    bool injected = false;
    std::optional<std::vector<std::byte>> held_old_bundle;
    std::int64_t tick = 0;
    auto step = [&] {
        auto arrived = c.channel->receive();
        if (outage) {
            for (auto& [from, dg] : arrived) {
                if (messageType(dg) == MessageType::k_reliable) held_old_bundle = dg;
            }
            ++c.silent_ticks;
            if (c.silent_ticks >= k_declare_after_ticks && !c.link.connection_lost) {
                (void)declareConnectionLost(c.link);
            }
        } else {
            for (auto& [from, dg] : arrived) {
                if (!injected && inject_before_welcome_of &&
                    messageType(dg) == MessageType::k_welcome &&
                    decodeWelcomeStreamEpoch(dg) == *inject_before_welcome_of) {
                    // The host has answered the new Hello; the client still awaits its Welcome.
                    EXPECT_TRUE(awaitsHelloAnswer(c.link));
                    EXPECT_FALSE(welcomeRestartsStream(c.link, c.link.stream_epoch));
                    delivered_at_injection = c.delivered.size();
                    c.handle(*held_old_bundle);
                    c.handle(*c.first_welcome);
                    EXPECT_EQ(c.delivered.size(), delivered_at_injection)
                        << "an old-epoch payload was delivered";
                    EXPECT_TRUE(awaitsHelloAnswer(c.link)) << "the stale Welcome was adopted";
                    injected = true;
                }
                c.handle(std::move(dg));
            }
            for (std::int64_t t : c.owed_acks)
                c.channel->send(
                    encodeInputs({}, {}, c.link.map_generation, {.snapshot_tick_ns = t}));
            if (!awaitsReliableRestart(c.link)) {
                for (std::vector<std::byte>& out : c.stream.drainOutgoing(tick))
                    c.channel->send(std::move(out));
            }
        }
        c.owed_acks.clear();
        host.poll();
        host.tick();
        link.advance();
        ++tick;
    };

    for (int t = 0; t < 60; ++t) step();
    ASSERT_EQ(c.adopted_epochs.size(), 2U) << "the unspawned Welcome, then the spawned one";
    ASSERT_TRUE(c.first_welcome.has_value());
    std::uint32_t const old_epoch = c.link.stream_epoch;
    host.postLocalChat(ChatScope::k_all, "before");
    for (int t = 0; t < 20; ++t) step();
    ASSERT_EQ(c.delivered, std::vector<std::string>{"before"});

    // The outage: nothing reaches the client and it sends nothing, until it declares one.
    outage = true;
    host.postLocalChat(ChatScope::k_all, "during");
    for (int t = 0; t < k_declare_after_ticks + 5; ++t) step();
    ASSERT_TRUE(c.link.connection_lost);
    ASSERT_TRUE(held_old_bundle.has_value());
    ASSERT_EQ(decodeReliableBundle(*held_old_bundle).epoch, old_epoch);
    ASSERT_FALSE(decodeReliableBundle(*held_old_bundle).entries.empty()) << "it carries payloads";
    std::uint32_t const new_epoch = c.link.hello_nonce;
    ASSERT_NE(new_epoch, old_epoch);

    // Traffic flows again; the client re-Hellos with its new episode's nonce.
    outage = false;
    (void)c.channel->receive();
    inject_before_welcome_of = new_epoch;
    std::size_t const resets_before = c.stream_resets.size();
    c.hello();
    std::vector<std::string> queued;
    std::size_t const delivered_before = c.delivered.size();
    for (int t = 0; t < 200; ++t) {
        if (t < 100 && t % 10 == 0) {
            queued.push_back("after " + std::to_string(t));
            host.postLocalChat(ChatScope::k_all, queued.back());
        }
        step();
    }

    ASSERT_TRUE(injected) << "the new Welcome arrived";
    EXPECT_EQ(std::vector<std::uint32_t>(
                  c.stream_resets.begin() + static_cast<std::ptrdiff_t>(resets_before),
                  c.stream_resets.end()),
              std::vector<std::uint32_t>{new_epoch})
        << "only the new Welcome resets the stream";
    EXPECT_EQ(c.stream.epoch(), new_epoch);
    EXPECT_EQ(c.adopted_epochs.back(), new_epoch);
    for (std::size_t i = 2; i < c.adopted_epochs.size(); ++i)
        EXPECT_EQ(c.adopted_epochs[i], new_epoch) << "only the new epoch is adopted";
    EXPECT_FALSE(c.stale_epochs.empty());
    for (std::uint32_t e : c.stale_epochs) EXPECT_EQ(e, old_epoch);
    EXPECT_FALSE(awaitsHelloAnswer(c.link));
    EXPECT_FALSE(c.link.connection_lost);

    std::vector<std::string> const after(
        c.delivered.begin() + static_cast<std::ptrdiff_t>(delivered_before), c.delivered.end());
    std::vector<std::string> queued_seen;
    for (std::string const& text : after) {
        if (text.starts_with("after ")) queued_seen.push_back(text);
    }
    EXPECT_EQ(queued_seen, queued) << "every payload queued after the Hello, once, in order";
}

}  // namespace
}  // namespace unbound
