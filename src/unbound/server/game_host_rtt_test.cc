/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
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
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

// GameHost's per-joiner round-trip estimate (joinerRtts) and poll()'s ack-only flush, over a
// LoopbackLink with a fixed one-way latency.
namespace unbound {
namespace {

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

// One host and one test-side joiner. The joiner unwraps what arrives, sends one k_inputs every tick
// that names the newest complete snapshot tick (none before the first) and drains its reliable
// stream every tick, unless muted.
struct RttRig {
    LoopbackLink link;
    GameHost host;
    Channel* client = nullptr;
    ReliableStream stream;
    std::int64_t tick = 0;
    // Sends nothing at all (no acks, no stream drain).
    bool muted = false;
    // Sends the k_inputs with its snapshot ack; off, it only acks its reliable stream.
    bool acks_snapshots = true;
    // A k_inputs goes out every this many ticks.
    int inputs_every = 1;
    // Named by the k_inputs in place of the newest complete tick.
    std::optional<std::int64_t> named_tick;
    // The k_inputs carry the ack unit of its stream too, as the game client's do.
    bool inputs_ack_the_stream = false;
    // Off, it sends no bundle, so its stream acks nothing on its own.
    bool drains_stream = true;
    // Nothing passes in either direction.
    bool blackout = false;
    // Answers an unspawned Welcome with a spawn request.
    bool wants_body = true;
    std::optional<std::uint64_t> agent_id;
    // Per snapshot tick, parts seen.
    std::map<std::int64_t, std::set<std::uint8_t>> parts;
    std::set<std::int64_t> acked_ticks;
    // Copies (bundle entries) per seq.
    std::map<std::uint64_t, int> copies;
    // Seq -> rig tick of its first copy.
    std::map<std::uint64_t, std::int64_t> first_seen;
    std::vector<std::vector<std::byte>> last_arrivals;
    // Texts of the "line ..." chat lines delivered, in order.
    std::vector<std::string> lines;

    explicit RttRig(int latency_ticks)
        : link(LinkConditions{.latency_ticks = latency_ticks}),
          host(
              makeFlatMap(), egoWorld(), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5),
          client(&link.client()) {}

    void receive() {
        last_arrivals.clear();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : client->receive()) {
            last_arrivals.push_back(dg);
            try {
                switch (messageType(dg)) {
                    case MessageType::k_reliable: {
                        for (ReliableEntry const& entry : decodeReliableBundle(dg).entries) {
                            if (copies[entry.seq]++ == 0) first_seen[entry.seq] = tick;
                        }
                        break;
                    }
                    case MessageType::k_snapshot_part: {
                        SnapshotPartHeader const h = decodeSnapshotPartHeader(dg);
                        parts[h.tick_ns].insert(h.index);
                        if (parts[h.tick_ns].size() == h.count &&
                            !acked_ticks.contains(h.tick_ns)) {
                            acked_ticks.insert(h.tick_ns);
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
            if (messageType(dg) == MessageType::k_chat_line) {
                std::string text = decodeChatLine(dg).text;
                if (text.starts_with("line ")) lines.push_back(std::move(text));
            }
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id != k_unspawned_agent_id) {
                agent_id = id;
            } else if (wants_body) {
                client->send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            }
        }
    }

    void speak() {
        if (muted) return;
        if (acks_snapshots && tick % inputs_every == 0) {
            UplinkAcks acks;
            if (named_tick) {
                acks.snapshot_tick_ns = named_tick;
            } else if (!acked_ticks.empty()) {
                acks.snapshot_tick_ns = *acked_ticks.rbegin();
            }
            if (inputs_ack_the_stream) acks.reliable = stream.takeAck(tick);
            client->send(encodeInputs({}, {}, host.mapGeneration(), acks));
        }
        if (!drains_stream) return;
        for (std::vector<std::byte>& out : stream.drainOutgoing(tick)) client->send(std::move(out));
    }

    // One host tick: the joiner receives and answers, the host polls and ticks, the link moves.
    void step() {
        if (blackout) {
            (void)client->receive();
        } else {
            receive();
            speak();
        }
        host.poll();
        host.tick();
        link.advance();
        ++tick;
    }

    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }

    void hello(std::uint32_t nonce = 0) { client->send(encodeHello(k_game_version, nonce)); }

    [[nodiscard]] std::optional<JoinerRtt> rtt() const {
        for (JoinerRtt const& r : host.joinerRtts()) {
            if (r.peer == link.peerOf(0)) return r;
        }
        return std::nullopt;
    }
};

TEST(GameHostRttTest, NoJoinerListsNothing) {
    RttRig rig(2);
    for (int t = 0; t < 30; ++t) rig.step();
    EXPECT_TRUE(rig.host.joinerRtts().empty());
}

TEST(GameHostRttTest, AJoinerThatHasAckedNothingIsAbsent) {
    RttRig rig(2);
    rig.muted = true;
    rig.hello();
    for (int t = 0; t < 60; ++t) rig.step();
    ASSERT_FALSE(rig.parts.empty()) << "the joiner was sent snapshots";
    EXPECT_FALSE(rig.rtt().has_value());
}

// Named tick after tick, so no gap before it is the reason.
TEST(GameHostRttTest, AnAckOfATickNeverSentLeavesTheJoinerAbsent) {
    RttRig rig(2);
    rig.drains_stream = false;
    rig.named_tick = 987'650'000'000LL;
    rig.hello();
    rig.run(60);
    ASSERT_FALSE(rig.acked_ticks.empty()) << "test setup: the joiner was sent snapshots";
    EXPECT_FALSE(rig.rtt().has_value());
    rig.named_tick.reset();
    rig.run(20);
    EXPECT_TRUE(rig.rtt().has_value()) << "a sent tick in the same k_inputs feeds one";
}

// --- which k_inputs measure the round trip of a snapshot ---
// The joiners here ack no reliable payload, so the named snapshot ticks are the only source.

TEST(GameHostRttTest, InputsEveryOrEverySecondTickMeasureTheRoundTripEveryThirdDoNot) {
    for (int const every : {1, 2, 3}) {
        SCOPED_TRACE(every);
        RttRig rig(2);
        rig.drains_stream = false;
        rig.inputs_every = every;
        rig.hello();
        rig.run(120);
        ASSERT_GT(rig.acked_ticks.size(), 5U) << "test setup";
        EXPECT_EQ(rig.rtt().has_value(), every <= 2);
    }
}

TEST(GameHostRttTest, ATickNamedAgainAndAgainFeedsOneSample) {
    RttRig rig(2);
    rig.drains_stream = false;
    rig.hello();
    rig.run(60);
    rig.named_tick = *rig.acked_ticks.rbegin();
    rig.run(10);  // what was on its way lands
    std::optional<JoinerRtt> const before = rig.rtt();
    ASSERT_TRUE(before.has_value());
    rig.run(40);
    std::optional<JoinerRtt> const after = rig.rtt();
    ASSERT_TRUE(after.has_value());
    EXPECT_DOUBLE_EQ(after->estimate.srtt_ticks, before->estimate.srtt_ticks);
    EXPECT_DOUBLE_EQ(after->estimate.rttvar_ticks, before->estimate.rttvar_ticks);
}

TEST(GameHostRttTest, ATickFirstNamedAfterAGapFeedsNothingThenOrLater) {
    for (bool const spoke_before_the_gap : {false, true}) {
        SCOPED_TRACE(spoke_before_the_gap);
        RttRig rig(2);
        rig.drains_stream = false;
        rig.named_tick = 987'650'000'000LL;  // a tick never sent, so nothing is measured yet
        rig.muted = !spoke_before_the_gap;
        rig.hello();
        rig.run(40);
        rig.muted = true;
        rig.run(5);
        ASSERT_FALSE(rig.acked_ticks.empty());
        ASSERT_FALSE(rig.rtt().has_value());

        rig.muted = false;
        rig.named_tick = *rig.acked_ticks.rbegin();
        rig.run(15);
        EXPECT_FALSE(rig.rtt().has_value()) << "the first one, and each after it";
        rig.named_tick.reset();
        rig.run(15);
        EXPECT_TRUE(rig.rtt().has_value()) << "a later tick, named without a gap";
    }
}

TEST(GameHostRttTest, AStallOfBothDirectionsLeavesTheEstimateNearWhereItWas) {
    RttRig rig(3);
    rig.inputs_ack_the_stream = true;
    rig.hello();
    auto const play = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            if (rig.tick % 5 == 0) {
                rig.host.postLocalChat(ChatScope::k_all, "line " + std::to_string(rig.tick));
            }
            rig.step();
        }
    };
    play(300);
    std::optional<JoinerRtt> const before = rig.rtt();
    ASSERT_TRUE(before.has_value());
    rig.blackout = true;
    play(50);
    rig.blackout = false;
    play(20);
    std::optional<JoinerRtt> const after = rig.rtt();
    ASSERT_TRUE(after.has_value());
    EXPECT_NEAR(after->estimate.srtt_ticks, before->estimate.srtt_ticks, 2.0);
}

class GameHostRttBandTest : public ::testing::TestWithParam<int> {};

TEST_P(GameHostRttBandTest, AnAckingJoinerSettlesWithinTwiceTheLatencyPlusTwo) {
    int const d = GetParam();
    RttRig rig(d);
    rig.hello();
    for (int t = 0; t < 300; ++t) rig.step();
    std::optional<JoinerRtt> const r = rig.rtt();
    ASSERT_TRUE(r.has_value());
    EXPECT_GE(r->estimate.srtt_ticks, 2.0 * d);
    EXPECT_LE(r->estimate.srtt_ticks, 2.0 * d + 2.0);
}

INSTANTIATE_TEST_SUITE_P(Latencies, GameHostRttBandTest, ::testing::Values(2, 6, 12));

TEST(GameHostRttTest, AgentIdIsEmptyBeforeSpawnAndTheIdAfter) {
    RttRig rig(2);
    rig.wants_body = false;
    rig.hello();
    for (int t = 0; t < 60; ++t) rig.step();
    ASSERT_TRUE(rig.rtt().has_value());
    EXPECT_FALSE(rig.rtt()->agent_id.has_value());

    rig.client->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    for (int t = 0; t < 60 && !rig.agent_id.has_value(); ++t) rig.step();
    ASSERT_TRUE(rig.agent_id.has_value());
    ASSERT_TRUE(rig.rtt().has_value());
    EXPECT_EQ(rig.rtt()->agent_id, rig.agent_id);
}

TEST(GameHostRttTest, ALateDuplicateSnapshotAckLeavesTheEstimateUnchanged) {
    RttRig rig(2);
    rig.hello();
    for (int t = 0; t < 100; ++t) rig.step();
    ASSERT_FALSE(rig.acked_ticks.empty());
    rig.drains_stream = false;
    rig.named_tick = *rig.acked_ticks.begin();
    // Everything in flight lands.
    rig.run(20);
    std::optional<JoinerRtt> const before = rig.rtt();
    ASSERT_TRUE(before.has_value());

    rig.run(10);
    std::optional<JoinerRtt> const after = rig.rtt();
    ASSERT_TRUE(after.has_value());
    EXPECT_DOUBLE_EQ(after->estimate.srtt_ticks, before->estimate.srtt_ticks);
    EXPECT_DOUBLE_EQ(after->estimate.rttvar_ticks, before->estimate.rttvar_ticks);
}

TEST(GameHostRttTest, AHelloLongAfterThePreviousResetsTheEstimateUntilTheNextSample) {
    RttRig rig(2);
    rig.hello();
    for (int t = 0; t < 100; ++t) rig.step();
    ASSERT_TRUE(rig.rtt().has_value());

    rig.muted = true;
    for (int t = 0; t < static_cast<int>(k_hello_repeat_min_ticks) + 10; ++t) rig.step();
    ASSERT_TRUE(rig.rtt().has_value()) << "silence alone keeps the estimate";

    // The joiner reconnects.
    rig.stream.reset(1);
    rig.hello(1);
    // The Hello lands (latency 2), nothing else is sent.
    for (int t = 0; t < 6; ++t) rig.step();
    EXPECT_FALSE(rig.rtt().has_value());

    rig.muted = false;
    for (int t = 0; t < 100; ++t) rig.step();
    EXPECT_TRUE(rig.rtt().has_value());
}

TEST(GameHostRttTest, AQuickRepeatHelloIsIgnoredAndKeepsTheEntry) {
    RttRig rig(2);
    rig.hello();
    std::int64_t present_at = -1;
    for (int t = 0; t < 20 && present_at < 0; ++t) {
        rig.step();
        if (rig.rtt().has_value()) present_at = rig.tick;
    }
    ASSERT_GE(present_at, 0) << "an estimate within 20 ticks of the Hello";
    ASSERT_LT(present_at + 6, static_cast<std::int64_t>(k_hello_repeat_min_ticks));

    rig.muted = true;
    rig.hello();
    for (int t = 0; t < 6; ++t) rig.step();
    EXPECT_TRUE(rig.rtt().has_value());
}

class GameHostExactlyOnceTest : public ::testing::TestWithParam<int> {};

TEST_P(GameHostExactlyOnceTest, PayloadsFirstSentWithTheEstimateInPlaceReachTheJoinerOnce) {
    int const d = GetParam();
    RttRig rig(d);
    rig.hello();
    std::optional<std::int64_t> estimate_tick;
    for (int t = 0; t < 600; ++t) {
        if (t % 10 == 0) rig.host.postLocalChat(ChatScope::k_all, "line " + std::to_string(t));
        rig.step();
        if (!estimate_tick.has_value() && rig.rtt().has_value()) estimate_tick = rig.tick;
    }
    ASSERT_TRUE(estimate_tick.has_value());
    std::size_t counted = 0;
    for (auto const& [seq, first] : rig.first_seen) {
        if (first <= *estimate_tick + d) continue;
        ++counted;
        EXPECT_EQ(rig.copies.at(seq), 1) << "seq " << seq << " first seen at " << first;
    }
    EXPECT_GE(counted, 30U);
}

INSTANTIATE_TEST_SUITE_P(Latencies, GameHostExactlyOnceTest, ::testing::Values(2, 6, 12));

TEST(GameHostRttTest, PollAcksAJoinersReliablePayloadBeforeTheTick) {
    RttRig rig(0);
    rig.hello();
    for (int t = 0; t < 60; ++t) rig.step();
    ASSERT_TRUE(rig.agent_id.has_value());
    ASSERT_EQ(rig.stream.unackedCount(), 0U);

    rig.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "hi"}));
    for (std::vector<std::byte>& out : rig.stream.drainOutgoing(rig.tick)) {
        rig.client->send(std::move(out));
    }
    ASSERT_EQ(rig.stream.unackedCount(), 1U);
    rig.host.poll();
    rig.link.advance();
    rig.receive();
    bool ack_seen = false;
    for (std::vector<std::byte> const& dg : rig.last_arrivals) {
        if (messageType(dg) == MessageType::k_reliable &&
            decodeReliableBundle(dg).entries.empty()) {
            ack_seen = true;
        }
    }
    EXPECT_TRUE(ack_seen);
    EXPECT_EQ(rig.stream.unackedCount(), 0U) << "the ack covers the payload, without a tick()";
}

// A joiner that acks its reliable stream but never a snapshot, as a delayed spectator does: the
// host finds the round trip from the stream alone and stops sending every seq several times.
TEST(GameHostRttTest, AJoinerThatNeverAcksASnapshotGetsEachPrivateLineOnce) {
    constexpr int k_latency = 14;
    constexpr std::int64_t k_settled = 600;
    RttRig rig(k_latency);
    rig.acks_snapshots = false;
    rig.hello();
    for (int t = 0; t < 200 && !rig.agent_id.has_value(); ++t) rig.step();
    ASSERT_TRUE(rig.agent_id.has_value());

    std::vector<std::string> sent;
    for (int t = 0; t < 1200; ++t) {
        if (t % 5 == 0) {
            sent.push_back("line " + std::to_string(t));
            rig.host.deliverPrivateChat(*rig.agent_id, std::vector<std::string>{sent.back()});
        }
        rig.step();
    }
    // Everything in flight lands.
    for (int t = 0; t < 200; ++t) rig.step();
    ASSERT_FALSE(rig.parts.empty()) << "setup: the joiner was sent snapshots";
    EXPECT_EQ(rig.lines, sent) << "delivered once each, in order";

    std::size_t counted = 0;
    for (auto const& [seq, first] : rig.first_seen) {
        if (first <= k_settled + k_latency) continue;
        ++counted;
        EXPECT_EQ(rig.copies.at(seq), 1) << "seq " << seq << " first seen at " << first;
    }
    EXPECT_GE(counted, 100U);
}

}  // namespace
}  // namespace unbound
