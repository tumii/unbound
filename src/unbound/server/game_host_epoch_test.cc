/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

// GameHost's Hello nonces, stream epochs and k_leave, over a LoopbackLink.
namespace unbound {
namespace {

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

// One host and hand-driven clients. Each client unwraps what arrives through its own reliable
// stream (whose epoch the test sets, as a client does at its Hello), acks complete snapshot ticks
// and drains its stream every tick unless told not to.
struct Client {
    Channel* channel = nullptr;
    ReliableStream stream;
    bool ack_snapshots = true;
    bool drain_stream = true;
    bool wants_body = true;
    std::optional<std::uint64_t> agent_id;
    std::vector<std::uint32_t> welcome_epochs;
    std::vector<std::uint32_t> bundle_epochs;
    // Entry seqs of every bundle, in arrival order.
    std::vector<std::uint64_t> entry_seqs;
    std::vector<std::string> chat_texts;
    // Per arriving snapshot part: whether it had a base.
    std::vector<bool> part_has_base;
    std::vector<std::int64_t> owed_acks;
    std::set<std::int64_t> acked_ticks;
    std::size_t arrivals = 0;

    void receive(std::int64_t) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : channel->receive()) {
            ++arrivals;
            try {
                switch (messageType(dg)) {
                    case MessageType::k_reliable: {
                        ReliableBundle const b = decodeReliableBundle(dg);
                        bundle_epochs.push_back(b.epoch);
                        for (ReliableEntry const& e : b.entries) entry_seqs.push_back(e.seq);
                        break;
                    }
                    case MessageType::k_snapshot_part: {
                        SnapshotPartHeader const h = decodeSnapshotPartHeader(dg);
                        part_has_base.push_back(h.base_tick_ns.has_value());
                        if (h.index + 1 == h.count && !acked_ticks.contains(h.tick_ns)) {
                            acked_ticks.insert(h.tick_ns);
                            owed_acks.push_back(h.tick_ns);
                        }
                        break;
                    }
                    default:
                        break;
                }
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            switch (messageType(dg)) {
                case MessageType::k_welcome: {
                    welcome_epochs.push_back(decodeWelcomeStreamEpoch(dg));
                    std::uint64_t const id = decodeWelcomeAgentId(dg);
                    if (id != k_unspawned_agent_id) {
                        agent_id = id;
                    } else if (wants_body) {
                        channel->send(encodeSpawnRequest(
                            SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                    }
                    break;
                }
                case MessageType::k_chat_line:
                    chat_texts.push_back(decodeChatLine(dg).text);
                    break;
                default:
                    break;
            }
        }
    }

    void speak(std::int64_t tick) {
        if (ack_snapshots) {
            for (std::int64_t t : owed_acks)
                channel->send(encodeInputs({}, {}, 0, {.snapshot_tick_ns = t}));
        }
        owed_acks.clear();
        if (drain_stream) {
            for (std::vector<std::byte>& out : stream.drainOutgoing(tick))
                channel->send(std::move(out));
        }
    }

    // A Hello of `nonce`; the stream restarts at that epoch when `restart`.
    void hello(std::uint32_t nonce, bool restart = true) {
        if (restart) stream.reset(nonce);
        channel->send(encodeHello(k_game_version, nonce));
    }

    [[nodiscard]] std::size_t chatCount(std::string const& text) const {
        return static_cast<std::size_t>(std::count(chat_texts.begin(), chat_texts.end(), text));
    }
};

struct EpochRig {
    LoopbackLink link{LinkConditions{.latency_ticks = 2}};
    GameHost host{makeFlatMap(),
                  egoWorld(),
                  &link.server(),
                  [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
                  256,
                  5};
    std::deque<Client> clients;
    std::int64_t tick = 0;
    std::vector<MatchEventData> match_events;

    EpochRig() { clients.push_back(Client{.channel = &link.client()}); }

    Client& add() {
        clients.push_back(Client{.channel = &link.addClient()});
        return clients.back();
    }

    void step() {
        for (Client& c : clients) {
            c.receive(tick);
            c.speak(tick);
        }
        host.poll();
        host.tick();
        for (MatchEventData const& e : host.matchEvents()) match_events.push_back(e);
        link.advance();
        ++tick;
    }
    void run(int n) {
        for (int i = 0; i < n; ++i) step();
    }

    [[nodiscard]] bool leftEventFor(std::uint64_t agent) const {
        return std::any_of(match_events.begin(), match_events.end(), [&](MatchEventData const& e) {
            return e.kind == MatchEventKind::k_player_left && e.subject_agent == agent;
        });
    }

    // Client 0 joins with `nonce` and is spawned.
    Client& joined(std::uint32_t nonce) {
        Client& c = clients[0];
        c.hello(nonce);
        run(40);
        EXPECT_TRUE(c.agent_id.has_value());
        EXPECT_EQ(host.joinerCount(), 1U);
        return c;
    }
};

constexpr std::uint32_t k_nonce = 0xC0FFEE01U;

TEST(GameHostEpochTest, ANewPeersWelcomeAndBundlesCarryItsHellosNonce) {
    EpochRig rig;
    Client& c = rig.joined(k_nonce);
    rig.host.postLocalChat(ChatScope::k_all, "hi");
    rig.run(20);
    ASSERT_FALSE(c.welcome_epochs.empty());
    ASSERT_FALSE(c.bundle_epochs.empty());
    for (std::uint32_t e : c.welcome_epochs) EXPECT_EQ(e, k_nonce);
    for (std::uint32_t e : c.bundle_epochs) EXPECT_EQ(e, k_nonce);
    EXPECT_EQ(c.chatCount("hi"), 1U) << "the client's stream of that epoch delivers";
}

TEST(GameHostEpochTest, AHelloOfThisVersionWithoutANonceGetsNothing) {
    EpochRig rig;
    std::vector<std::byte> const full = encodeHello(k_game_version, 3);
    rig.clients[0].channel->send(std::vector<std::byte>(full.begin(), full.begin() + 4));
    rig.run(40);
    EXPECT_EQ(rig.host.joinerCount(), 0U);
    EXPECT_EQ(rig.clients[0].arrivals, 0U);
}

TEST(GameHostEpochTest, ASameNonceHelloKeepsTheStreamAndResendsAWelcomeOfThatEpoch) {
    EpochRig rig;
    Client& c = rig.joined(k_nonce);
    rig.host.postLocalChat(ChatScope::k_all, "acked");
    rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 10);
    ASSERT_EQ(c.chatCount("acked"), 1U);

    // A payload the client never acks.
    c.drain_stream = false;
    rig.host.postLocalChat(ChatScope::k_all, "unacked");
    rig.run(10);
    ASSERT_EQ(c.chatCount("unacked"), 1U);
    std::uint64_t const max_seq = *std::max_element(c.entry_seqs.begin(), c.entry_seqs.end());
    std::size_t const welcomes = c.welcome_epochs.size();
    std::size_t const seqs_from = c.entry_seqs.size();

    c.hello(k_nonce, /*restart=*/false);
    rig.run(10);
    rig.host.postLocalChat(ChatScope::k_all, "after");
    rig.run(10);

    ASSERT_GT(c.welcome_epochs.size(), welcomes) << "a Welcome is re-sent";
    for (std::size_t i = welcomes; i < c.welcome_epochs.size(); ++i)
        EXPECT_EQ(c.welcome_epochs[i], k_nonce);
    for (std::uint32_t e : c.bundle_epochs) EXPECT_EQ(e, k_nonce);
    std::vector<std::uint64_t> const later(
        c.entry_seqs.begin() + static_cast<std::ptrdiff_t>(seqs_from), c.entry_seqs.end());
    ASSERT_FALSE(later.empty());
    EXPECT_TRUE(std::find(later.begin(), later.end(), max_seq) != later.end())
        << "the unacked payload is resent under its old seq";
    EXPECT_TRUE(std::find(later.begin(), later.end(), max_seq + 1) != later.end())
        << "the next payload continues the old seqs";
    EXPECT_TRUE(std::all_of(later.begin(), later.end(), [](std::uint64_t s) { return s != 1; }))
        << "no seq restart";
    EXPECT_EQ(c.chatCount("after"), 1U);
    EXPECT_EQ(c.chatCount("acked"), 1U) << "no chat replay";
    EXPECT_EQ(c.chatCount("unacked"), 1U);
}

TEST(GameHostEpochTest, ASameNonceHelloRestartsTheSnapshotBaselines) {
    EpochRig rig;
    Client& c = rig.joined(k_nonce);
    rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 10);
    ASSERT_TRUE(std::find(c.part_has_base.begin(), c.part_has_base.end(), true) !=
                c.part_has_base.end())
        << "acked snapshots give deltas against a base";
    std::size_t const welcomes = c.welcome_epochs.size();
    c.hello(k_nonce, /*restart=*/false);
    // Stop at the step that delivers the Welcome; the next snapshot part follows it.
    for (int t = 0; t < 20 && c.welcome_epochs.size() == welcomes; ++t) rig.step();
    ASSERT_GT(c.welcome_epochs.size(), welcomes);
    std::size_t const parts_from = c.part_has_base.size();
    c.ack_snapshots = false;
    for (int t = 0; t < 20 && c.part_has_base.size() == parts_from; ++t) rig.step();
    ASSERT_GT(c.part_has_base.size(), parts_from);
    EXPECT_FALSE(c.part_has_base[parts_from]) << "the first snapshot after the Welcome has no base";
}

TEST(GameHostEpochTest, AnotherNonceRestartsTheSeqsAtOneWithTheNewEpoch) {
    EpochRig rig;
    Client& c = rig.joined(k_nonce);
    rig.host.postLocalChat(ChatScope::k_all, "old");
    rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 10);
    ASSERT_GT(*std::max_element(c.entry_seqs.begin(), c.entry_seqs.end()), 1U);
    std::size_t const welcomes = c.welcome_epochs.size();
    std::size_t const bundles = c.bundle_epochs.size();
    std::size_t const seqs_from = c.entry_seqs.size();

    c.hello(k_nonce + 1);
    rig.run(10);
    rig.host.postLocalChat(ChatScope::k_all, "new");
    rig.run(10);

    ASSERT_GT(c.welcome_epochs.size(), welcomes);
    EXPECT_EQ(c.welcome_epochs.back(), k_nonce + 1);
    ASSERT_GT(c.bundle_epochs.size(), bundles);
    EXPECT_EQ(c.bundle_epochs.back(), k_nonce + 1);
    ASSERT_GT(c.entry_seqs.size(), seqs_from);
    EXPECT_EQ(*std::min_element(c.entry_seqs.begin() + static_cast<std::ptrdiff_t>(seqs_from),
                                c.entry_seqs.end()),
              1U);
    EXPECT_EQ(c.chatCount("new"), 1U);
}

TEST(GameHostEpochTest, AClientBundleOfAnotherEpochDeliversNothingToTheHost) {
    EpochRig rig;
    Client& c = rig.joined(k_nonce);
    (void)rig.host.takeLocalChat();

    ReliableStream foreign(ReliableStreamConfig{}, k_nonce + 1);
    foreign.send(encodeChat(ChatMessage{ChatScope::k_all, "foreign"}));
    for (std::vector<std::byte>& out : foreign.drainOutgoing(rig.tick))
        c.channel->send(std::move(out));
    rig.run(20);
    for (ChatLine const& line : rig.host.takeLocalChat()) EXPECT_NE(line.text, "foreign");

    c.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "own"}));
    rig.run(20);
    std::vector<ChatLine> const own = rig.host.takeLocalChat();
    EXPECT_TRUE(std::any_of(own.begin(), own.end(), [](ChatLine const& l) {
        return l.text == "own";
    })) << "the same line on the joiner's epoch is routed";
}

TEST(GameHostEpochTest, ALeaveOfTheJoinersEpochReleasesIt) {
    EpochRig rig;
    rig.host.configureServerInfo("s", "m", 2, true);
    Client& c = rig.joined(k_nonce);
    std::uint64_t const agent = *c.agent_id;

    c.channel->send(encodeLeave(k_nonce));
    rig.run(5);

    EXPECT_EQ(rig.host.joinerCount(), 0U);
    EXPECT_TRUE(rig.leftEventFor(agent));

    Client& next = rig.add();
    next.hello(1);
    rig.run(40);
    EXPECT_EQ(rig.host.joinerCount(), 1U) << "the slot is free for a new peer";
    EXPECT_TRUE(next.agent_id.has_value());
}

TEST(GameHostEpochTest, ALeaveOfAnotherEpochIsIgnored) {
    EpochRig rig;
    Client& c = rig.joined(k_nonce);
    std::uint64_t const agent = *c.agent_id;
    c.channel->send(encodeLeave(k_nonce + 1));
    rig.run(20);
    EXPECT_EQ(rig.host.joinerCount(), 1U);
    EXPECT_FALSE(rig.leftEventFor(agent));
}

TEST(GameHostEpochTest, ALeaveFromAnUnadmittedPeerIsIgnored) {
    EpochRig rig;
    Client& c = rig.joined(k_nonce);
    std::uint64_t const agent = *c.agent_id;
    Client& stranger = rig.add();
    stranger.channel->send(encodeLeave(k_nonce));
    stranger.channel->send(encodeLeave(0));
    rig.run(20);
    EXPECT_EQ(rig.host.joinerCount(), 1U);
    EXPECT_FALSE(rig.leftEventFor(agent));
    EXPECT_EQ(stranger.arrivals, 0U);
}

}  // namespace
}  // namespace unbound
