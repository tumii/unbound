/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_ack.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/snapshot_intake.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

// What GameHost does with the acks a k_inputs carries (its "k_inputs" and "Delta rule" entries),
// from a joiner whose only acks are those.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr int k_period = 5;
constexpr std::uint32_t k_nonce = 0xC0FFEE01U;

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

// One host and one joiner that never sends a bundle: what it sends each tick is the test's.
struct Rig {
    LoopbackLink link;
    GameHost host{makeFlatMap(),
                  egoWorld(),
                  &link.server(),
                  [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
                  256,
                  k_period};
    Channel& client = link.client();
    ReliableStream stream{ReliableStreamConfig{}, k_nonce};
    SnapshotIntake intake;
    std::int64_t tick = 0;
    std::optional<std::uint64_t> agent_id;
    // The base the newest complete snapshot tick named.
    std::optional<std::int64_t> base;
    // The complete snapshot ticks, in arrival order.
    std::vector<std::int64_t> complete;
    std::vector<std::string> lines;
    std::size_t verdicts = 0;
    // Copies per seq and epoch.
    std::map<std::pair<std::uint32_t, std::uint64_t>, int> copies;
    // The seq whose payload is the chat line of that text.
    std::map<std::string, std::uint64_t> seq_of;
    // Called once per tick between receiving and the host's poll().
    std::function<void()> speak = [this] { sendAcks(currentAcks()); };

    // Names no snapshot while it joins.
    explicit Rig(bool with_body = true) {
        std::function<void()> const ack_everything =
            std::exchange(speak, [this] { sendAcks({.reliable = stream.takeAck(tick)}); });
        hello(k_nonce);
        run(3);
        if (with_body) spawn();
        speak = ack_everything;
    }

    void spawn() {
        client.send(
            encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
        run(3);
        EXPECT_TRUE(agent_id.has_value()) << "test setup: no body";
    }

    void hello(std::uint32_t nonce) { client.send(encodeHello(k_game_version, nonce)); }

    [[nodiscard]] UplinkAcks currentAcks() {
        return {.reliable = stream.takeAck(tick), .snapshot_tick_ns = intake.newestRemembered()};
    }
    void sendAcks(UplinkAcks const& acks) { sendAcks(acks, host.mapGeneration()); }
    void sendAcks(UplinkAcks const& acks, std::uint32_t generation) {
        client.send(encodeInputs({}, {}, generation, acks));
    }

    void receive() {
        std::vector<Bytes> inner;
        for (auto& [from, dg] : client.receive()) {
            if (messageType(dg) == MessageType::k_reliable) {
                ReliableBundle const bundle = decodeReliableBundle(dg);
                for (ReliableEntry const& e : bundle.entries) {
                    ++copies[{bundle.epoch, e.seq}];
                    if (messageType(e.bytes) == MessageType::k_chat_line) {
                        seq_of[decodeChatLine(e.bytes).text] = e.seq;
                    }
                }
            }
            stream.unwrap(std::move(dg), &inner);
        }
        for (Bytes const& dg : inner) {
            switch (messageType(dg)) {
                case MessageType::k_welcome: {
                    intake.setMapGeneration(decodeWelcomeMapGeneration(dg));
                    std::uint64_t const id = decodeWelcomeAgentId(dg);
                    if (id != k_unspawned_agent_id) agent_id = id;
                    break;
                }
                case MessageType::k_snapshot_part: {
                    std::optional<std::int64_t> const named =
                        decodeSnapshotPartHeader(dg).base_tick_ns;
                    intake.add(dg);
                    for (std::int64_t const t : intake.rememberComplete()) {
                        complete.push_back(t);
                        base = named;
                    }
                    break;
                }
                case MessageType::k_chat_line:
                    lines.push_back(decodeChatLine(dg).text);
                    break;
                case MessageType::k_action_verdicts:
                    ++verdicts;
                    break;
                default:
                    break;
            }
        }
    }

    void step() {
        speak();
        host.poll();
        host.tick();
        ++tick;
        receive();
    }
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }
    // Ticks until a further snapshot tick is complete; returns the base it names.
    std::optional<std::int64_t> nextBase() {
        std::size_t const seen = complete.size();
        for (int t = 0; t < 4 * k_period && complete.size() == seen; ++t) step();
        EXPECT_GT(complete.size(), seen) << "no snapshot arrived";
        return base;
    }
    // Copies of the chat line `text` so far, in `epoch`.
    [[nodiscard]] int copiesOf(std::string const& text, std::uint32_t epoch = k_nonce) const {
        auto const seq = seq_of.find(text);
        return seq == seq_of.end() ? 0 : copies.at({epoch, seq->second});
    }
};

// Nothing is sent but pings, so the joiner stays without a word about what it received.
void sayNothing(Rig& rig) {
    rig.speak = [&rig] { rig.client.send(encodePing(0)); };
}

// --- the snapshot tick ---

struct WhoAcks {
    bool with_body;
    bool with_controls;
};

class GameHostUplinkAcksTest : public ::testing::TestWithParam<WhoAcks> {};

TEST_P(GameHostUplinkAcksTest, TheNamedSnapshotTickIsTheNextSnapshotsBase) {
    Rig rig(GetParam().with_body);
    sayNothing(rig);
    ASSERT_EQ(rig.nextBase(), std::nullopt) << "test setup: nothing was acked";
    std::int64_t const acked = rig.complete.back();
    std::vector<PlayerControls> controls;
    if (GetParam().with_controls) {
        controls.emplace_back();
        controls.back().tick = rig.host.state().tick;
    }
    rig.client.send(
        encodeInputs(controls, {}, rig.host.mapGeneration(), {.snapshot_tick_ns = acked}));
    EXPECT_EQ(rig.nextBase(), std::optional{acked});
}

INSTANTIATE_TEST_SUITE_P(Joiners, GameHostUplinkAcksTest,
                         ::testing::Values(WhoAcks{true, true}, WhoAcks{true, false},
                                           WhoAcks{false, true}, WhoAcks{false, false}));

TEST(GameHostSnapshotAckTest, ALowerTickAfterAHigherOneDoesNotCount) {
    Rig rig;
    sayNothing(rig);
    (void)rig.nextBase();
    std::int64_t const lower = rig.complete.back();
    (void)rig.nextBase();
    std::int64_t const higher = rig.complete.back();
    rig.sendAcks({.snapshot_tick_ns = higher});
    rig.sendAcks({.snapshot_tick_ns = lower});
    EXPECT_EQ(rig.nextBase(), std::optional{higher});
}

// The new map's clock starts again, so its first ticks have the numbers of old ones: only the
// generation tells whose tick a late datagram names.
TEST(GameHostSnapshotAckTest, ATickOfAnotherMapGenerationDoesNotCount) {
    Rig rig;
    rig.run(20);
    std::uint32_t const old_generation = rig.host.mapGeneration();
    rig.host.changeMap("flat", makeFlatMap(), egoWorld());
    ASSERT_NE(rig.host.mapGeneration(), old_generation);
    rig.complete.clear();
    sayNothing(rig);
    ASSERT_EQ(rig.nextBase(), std::nullopt);
    std::int64_t const sent_on_the_new_map = rig.complete.back();
    for (std::uint32_t const other : {old_generation, rig.host.mapGeneration() + 1}) {
        rig.sendAcks({.snapshot_tick_ns = sent_on_the_new_map}, other);
        EXPECT_EQ(rig.nextBase(), std::nullopt) << "generation " << other;
    }
    rig.sendAcks({.snapshot_tick_ns = sent_on_the_new_map});
    EXPECT_EQ(rig.nextBase(), std::optional{sent_on_the_new_map});
}

TEST(GameHostSnapshotAckTest, AfterARepeatedHelloATickFromBeforeItDoesNotCount) {
    Rig rig;
    rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 10);
    ASSERT_TRUE(rig.base.has_value()) << "test setup: deltas flow";
    std::int64_t const before = rig.complete.back();
    rig.speak = [&] { rig.sendAcks({.snapshot_tick_ns = before}); };
    rig.hello(k_nonce);
    for (int n = 0; n < 3; ++n) EXPECT_EQ(rig.nextBase(), std::nullopt) << "snapshot " << n;
    std::int64_t const after = rig.complete.back();
    rig.speak = [&] { rig.sendAcks({.snapshot_tick_ns = after}); };
    EXPECT_EQ(rig.nextBase(), std::optional{after});
}

// --- the reliable ack unit ---

class GameHostInputsOnlyJoinerTest : public ::testing::TestWithParam<bool> {};

TEST_P(GameHostInputsOnlyJoinerTest, IsNotReleasedAndGetsEachPayloadOnce) {
    Rig rig(GetParam());
    std::vector<std::string> sent;
    for (int t = 0; t < k_client_timeout_ticks + 200; ++t) {
        if (GetParam() && t % 10 == 0) {
            sent.push_back("line " + std::to_string(t));
            rig.host.postLocalChat(ChatScope::k_all, sent.back());
        }
        rig.step();
    }
    rig.run(20);
    EXPECT_EQ(rig.host.joinerCount(), 1U);
    std::vector<std::string> got;
    for (std::string const& line : rig.lines) {
        if (line.starts_with("line ")) got.push_back(line);
    }
    EXPECT_EQ(got, sent);
    ASSERT_FALSE(rig.copies.empty());
    for (auto const& [key, n] : rig.copies) EXPECT_EQ(n, 1) << "seq " << key.second;
}

INSTANTIATE_TEST_SUITE_P(WithBody, GameHostInputsOnlyJoinerTest, ::testing::Bool());

// The other side of the test above: without the ack unit the host sends its payloads again.
TEST(GameHostReliableAckTest, WithoutAnAckAPayloadComesAgainWithOneItDoesNot) {
    Rig rig;
    sayNothing(rig);
    rig.host.postLocalChat(ChatScope::k_all, "hi");
    rig.run(60);
    int const before = rig.copiesOf("hi");
    EXPECT_GT(before, 1);
    // An ack counts whatever map the datagram names.
    rig.sendAcks({.reliable = rig.stream.takeAck(rig.tick)}, rig.host.mapGeneration() + 1);
    rig.run(200);
    EXPECT_EQ(rig.copiesOf("hi"), before);
}

TEST(GameHostReliableAckTest, AfterAHelloWithANewNonceAUnitOfTheOldEpochRetiresNothing) {
    Rig rig;
    rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 10);
    constexpr std::uint32_t k_new = k_nonce + 1;
    rig.stream.reset(k_new);
    rig.speak = [&] {
        rig.sendAcks(
            {.reliable = {
                 .epoch = k_nonce, .ack = ~std::uint64_t{0}, .received_mask = ~std::uint32_t{0}}});
    };
    rig.hello(k_new);
    rig.run(3);
    rig.host.postLocalChat(ChatScope::k_all, "new");
    rig.run(60);
    int const before = rig.copiesOf("new", k_new);
    EXPECT_GT(before, 1) << "still unacked, so sent again";
    rig.sendAcks({.reliable = rig.stream.takeAck(rig.tick)});
    rig.run(200);
    EXPECT_EQ(rig.copiesOf("new", k_new), before);
}

// --- a joiner without an agent id ---

TEST(GameHostReliableAckTest, NothingButTheAcksOfAJoinerWithoutABodyIsUsed) {
    Rig rig(/*with_body=*/false);
    std::size_t const agents = rig.host.state().agents.size();
    std::uint64_t seq = 1;
    rig.speak = [&] {
        AgentAction jump;
        jump.kind = ActionKind::k_jump;
        jump.tick = rig.host.state().tick;
        jump.seq = seq++;
        std::vector<AgentAction> const actions{jump};
        PlayerControls controls;
        controls.tick = rig.host.state().tick;
        controls.move_right = true;
        rig.client.send(
            encodeInputs({controls}, actions, rig.host.mapGeneration(), rig.currentAcks()));
    };
    rig.run(60);
    EXPECT_TRUE(rig.base.has_value()) << "its snapshot acks count";
    EXPECT_EQ(rig.verdicts, 0U);
    EXPECT_EQ(rig.host.state().agents.size(), agents);
    EXPECT_TRUE(rig.host.takeJoinerInputTimings().empty());
}

// --- hostile datagrams ---

class HostileInputsTest : public ::testing::Test {
   protected:
    // The host still takes a normal k_inputs.
    void expectStillServed() {
        (void)m_rig.nextBase();
        std::int64_t const acked = m_rig.complete.back();
        m_rig.sendAcks({.reliable = m_rig.stream.takeAck(m_rig.tick), .snapshot_tick_ns = acked});
        EXPECT_EQ(m_rig.nextBase(), std::optional{acked});
        EXPECT_EQ(m_rig.host.joinerCount(), 1U);
    }
    void SetUp() override {
        sayNothing(m_rig);
        (void)m_rig.nextBase();
    }
    Bytes valid() {
        PlayerControls controls;
        controls.tick = m_rig.host.state().tick;
        return encodeInputs({controls}, {}, m_rig.host.mapGeneration(),
                            {.reliable = m_rig.stream.takeAck(m_rig.tick),
                             .snapshot_tick_ns = m_rig.complete.back()});
    }
    Rig m_rig;
};

TEST_F(HostileInputsTest, EveryPrefixOfAValidOne) {
    Bytes const good = valid();
    for (std::size_t n = 0; n < good.size(); ++n) {
        m_rig.client.send(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n)));
    }
    EXPECT_EQ(m_rig.nextBase(), std::nullopt) << "a cut datagram is dropped whole";
    expectStillServed();
}

TEST_F(HostileInputsTest, RandomBytesInTheAckPart) {
    std::mt19937 random(7);
    std::size_t const ack_end = 1 + k_uplink_acks_max_bytes;
    for (int n = 0; n < 500; ++n) {
        Bytes bad = encodeInputs({}, {}, m_rig.host.mapGeneration(),
                                 {.reliable = {.epoch = ~0U, .ack = ~0ULL, .received_mask = ~0U},
                                  .snapshot_tick_ns = 110'000 * k_physics_tick_ns});
        for (std::size_t i = 1; i < ack_end && i < bad.size(); ++i) {
            bad[i] = static_cast<std::byte>(random() & 0xFFU);
        }
        m_rig.client.send(std::move(bad));
        if (n % 50 == 0) m_rig.step();
    }
    expectStillServed();
}

TEST_F(HostileInputsTest, OneFromAPeerThatNeverSaidHello) {
    Channel& stranger = m_rig.link.addClient();
    stranger.send(valid());
    m_rig.run(5);
    EXPECT_TRUE(stranger.receive().empty());
    expectStillServed();
}

TEST_F(HostileInputsTest, AThousandCopiesInOnePoll) {
    Bytes const good = valid();
    std::int64_t const acked = m_rig.complete.back();
    for (int n = 0; n < 1000; ++n) m_rig.client.send(good);
    EXPECT_EQ(m_rig.nextBase(), std::optional{acked});
    expectStillServed();
}

}  // namespace
}  // namespace unbound
