/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/input_timing.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

// GameHost::takeJoinerInputTimings: per-joiner uplink slack samples, late action verdicts and
// coasted ticks, driven by raw datagrams over a lossless, zero-latency LoopbackLink.
namespace unbound {
namespace {

TickPoint ticksAfter(TickPoint t, std::int64_t ticks) {
    return tickFromNanos(toNanos(t) + ticks * k_physics_tick_ns);
}

// One test-side joiner: its endpoint on the link, its reliable stream and its agent id.
struct TestJoiner {
    Channel* channel = nullptr;
    std::size_t index = 0;
    ReliableStream stream;
    bool wants_body = true;
    std::optional<std::uint64_t> agent_id;
    // The uplink_slack_ticks of every k_snapshot_part received, in arrival order.
    std::vector<std::optional<std::int8_t>> part_slacks;
};

struct TimingRig {
    LoopbackLink link;
    GameMap map = makeFlatMap();
    GameHost host;
    std::vector<TestJoiner> joiners;
    std::int64_t tick = 0;

    TimingRig()
        : host(
              makeFlatMap(),
              [] {
                  WorldState w;
                  w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
                  return w;
              }(),
              &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  PlayerState p = makeAgent(x, y, 0);
                  p.spawn.suit_type = loadout.suit;
                  p.spawn.loadout.weapons = loadout.weapons;
                  return p;
              },
              256, 5) {
        joiners.emplace_back();
        joiners.back().channel = &link.client();
        joiners.back().index = 0;
    }

    TestJoiner& addJoiner() {
        Channel* channel = &link.addClient();
        joiners.emplace_back();
        joiners.back().channel = channel;
        joiners.back().index = joiners.size() - 1;
        return joiners.back();
    }

    void receive(TestJoiner& j) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : j.channel->receive()) {
            try {
                j.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_snapshot_part) {
                j.part_slacks.push_back(decodeSnapshotPartHeader(dg).uplink_slack_ticks);
            }
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id != k_unspawned_agent_id) {
                j.agent_id = id;
            } else if (j.wants_body) {
                j.channel->send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            }
        }
        for (std::vector<std::byte>& out : j.stream.drainOutgoing(tick)) {
            j.channel->send(std::move(out));
        }
    }

    // Every joiner reads and answers, then what was sent lands, the host polls and ticks.
    void step() {
        for (TestJoiner& j : joiners) receive(j);
        link.advance();
        host.poll();
        host.tick();
        ++tick;
    }

    // Sends `dg` from joiner `j` and lets the host poll it at the current world tick, then ticks.
    void deliver(TestJoiner& j, std::vector<std::byte> dg) {
        j.channel->send(std::move(dg));
        step();
    }

    // Hello, then steps until joiner `j` holds a body.
    void spawn(TestJoiner& j) {
        j.channel->send(encodeHello());
        for (int t = 0; t < 120 && !j.agent_id.has_value(); ++t) step();
        ASSERT_TRUE(j.agent_id.has_value());
    }

    // One k_inputs datagram whose single control is tagged `ahead` ticks after the world tick.
    std::vector<std::byte> inputsAhead(std::int64_t ahead) const {
        PlayerControls c;
        c.tick = ticksAfter(host.state().tick, ahead);
        return encodeInputs({c});
    }

    std::optional<JoinerInputTiming> timingOf(std::vector<JoinerInputTiming> const& all,
                                              TestJoiner const& j) const {
        for (JoinerInputTiming const& t : all) {
            if (t.peer == link.peerOf(j.index)) return t;
        }
        return std::nullopt;
    }

    // Takes and returns joiner `j`'s window (fails the test when it is not listed).
    InputTimingWindow take(TestJoiner const& j) {
        std::optional<JoinerInputTiming> const t = timingOf(host.takeJoinerInputTimings(), j);
        EXPECT_TRUE(t.has_value());
        return t.has_value() ? t->window : InputTimingWindow{};
    }
};

TEST(GameHostInputTimingTest, AJoinerWithoutABodyIsNotListed) {
    TimingRig rig;
    rig.joiners[0].wants_body = false;
    rig.joiners[0].channel->send(encodeHello());
    for (int t = 0; t < 60; ++t) rig.step();
    EXPECT_FALSE(rig.timingOf(rig.host.takeJoinerInputTimings(), rig.joiners[0]).has_value());
}

TEST(GameHostInputTimingTest, AListedJoinerCarriesItsPeerAndAgentId) {
    TimingRig rig;
    rig.spawn(rig.joiners[0]);
    std::vector<JoinerInputTiming> const all = rig.host.takeJoinerInputTimings();
    ASSERT_EQ(all.size(), 1U);
    EXPECT_EQ(all[0].peer, rig.link.peerOf(0));
    EXPECT_EQ(all[0].agent_id, *rig.joiners[0].agent_id);
}

TEST(GameHostInputTimingTest, ADatagramAheadOfTheWorldGivesOneSampleOfItsSlack) {
    for (std::int64_t const k : {0, 3, 20}) {
        TimingRig rig;
        TestJoiner& j = rig.joiners[0];
        rig.spawn(j);
        std::ignore = rig.host.takeJoinerInputTimings();
        rig.deliver(j, rig.inputsAhead(k + 1));
        InputTimingWindow const w = rig.take(j);
        EXPECT_EQ(w.slack.count, 1) << "k " << k;
        EXPECT_EQ(w.slack.late, 0) << "k " << k;
        EXPECT_EQ(w.slack.min_ticks, k) << "k " << k;
    }
}

TEST(GameHostInputTimingTest, ADatagramForTheCurrentWorldTickIsOneLateSample) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    std::ignore = rig.host.takeJoinerInputTimings();
    rig.deliver(j, rig.inputsAhead(0));
    InputTimingWindow const w = rig.take(j);
    EXPECT_EQ(w.slack.count, 1);
    EXPECT_EQ(w.slack.late, 1);
    EXPECT_LT(w.slack.min_ticks, 0);
    EXPECT_TRUE(inputTimingLate(w));
}

TEST(GameHostInputTimingTest, AnUndecodableOrEmptyInputsDatagramAddsNoSample) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    std::ignore = rig.host.takeJoinerInputTimings();
    std::vector<std::byte> broken = rig.inputsAhead(3);
    broken.resize(1);  // the type byte alone: no controls batch to decode
    rig.deliver(j, broken);
    std::vector<std::byte> garbage = rig.inputsAhead(3);
    garbage.push_back(std::byte{0xFF});  // bytes after the last entry
    rig.deliver(j, garbage);
    rig.deliver(j, encodeInputs({}));
    EXPECT_EQ(rig.take(j).slack.count, 0);
}

TEST(GameHostInputTimingTest, TheSampleUsesTheLargestTagWhereverItSitsInTheBatch) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    std::ignore = rig.host.takeJoinerInputTimings();
    PlayerControls newest;
    newest.tick = ticksAfter(rig.host.state().tick, 6);  // slack 5
    PlayerControls older;
    older.tick = ticksAfter(rig.host.state().tick, 2);
    rig.deliver(j, encodeInputs({newest, older}));
    InputTimingWindow const w = rig.take(j);
    ASSERT_EQ(w.slack.count, 1);
    EXPECT_EQ(w.slack.min_ticks, 5);
}

TEST(GameHostInputTimingTest, ASecondTakeInARowListsTheJoinerWithAnEmptyWindow) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    rig.deliver(j, rig.inputsAhead(0));
    ASSERT_EQ(rig.take(j).slack.count, 1);
    InputTimingWindow const second = rig.take(j);
    EXPECT_EQ(second.slack.count, 0);
    EXPECT_EQ(second.coasted_ticks, 0);
    EXPECT_EQ(second.late_actions, 0);
    EXPECT_EQ(second.refused_late, 0);
    EXPECT_FALSE(inputTimingLate(second));
}

TEST(GameHostInputTimingTest, CoastedTicksAreTheSkippedTicksOfTheWindowOnly) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    for (int t = 0; t < 5; ++t) rig.deliver(j, rig.inputsAhead(1));
    std::ignore = rig.host.takeJoinerInputTimings();
    for (int t = 0; t < 3; ++t) rig.deliver(j, rig.inputsAhead(1));
    for (int t = 0; t < 7; ++t) rig.step();  // skipped
    EXPECT_EQ(rig.take(j).coasted_ticks, 7);
    for (int t = 0; t < 10; ++t) rig.deliver(j, rig.inputsAhead(1));
    EXPECT_EQ(rig.take(j).coasted_ticks, 0);
}

// A joiner's predicted fire click: the light default's weapon-2 selected, then one fire press
// once the slot switch lets it fire. Its controls and every other action go out at once; the
// fire action is returned unsent.
AgentAction predictFire(TimingRig& rig, TestJoiner& j) {
    suit::SuitType suit_type = suit::SuitType::k_light;
    for (PlayerState const& agent : rig.host.state().agents) {
        if (agent.spawn.agent_id == *j.agent_id) suit_type = agent.spawn.suit_type;
    }
    int const click = static_cast<int>(toNanos(suit::describe(suit_type).slot_switch_duration) /
                                       k_physics_tick_ns);
    GameClient client(rig.map, *j.agent_id, rig.host.state(), 64);
    std::vector<PlayerControls> batch;
    std::optional<AgentAction> fire;
    std::vector<std::vector<AgentAction>> others;
    for (int k = 0; k < click + 2; ++k) {
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.fire_held = k == click;
        in.intents.fire_pressed = k == click;
        in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        PredictedTick const predicted = client.predict(in);
        batch.push_back(predicted.controls);
        std::vector<AgentAction> rest;
        for (AgentAction const& a : predicted.actions) {
            if (a.kind == ActionKind::k_fire && !fire.has_value()) {
                fire = a;
            } else {
                rest.push_back(a);
            }
        }
        if (!rest.empty()) others.push_back(std::move(rest));
    }
    j.channel->send(encodeInputs(batch));
    for (std::vector<AgentAction> const& actions : others)
        j.channel->send(encodeInputs({}, actions));
    EXPECT_TRUE(fire.has_value()) << "test setup: the click predicted a shot";
    return fire.value_or(AgentAction{});
}

// Steps until the world tick is `ticks` after `t`.
void stepUntil(TimingRig& rig, TickPoint t, std::int64_t ticks) {
    while (rig.host.state().tick < ticksAfter(t, ticks)) rig.step();
}

TEST(GameHostInputTimingTest, AnActionForAProducedTickInsideTheLateWindowCountsAsLate) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    AgentAction const shot = predictFire(rig, j);
    stepUntil(rig, shot.tick, 1);
    rig.deliver(j, encodeInputs({}, std::vector<AgentAction>{shot}));
    for (int t = 0; t < 3; ++t) rig.step();
    InputTimingWindow const w = rig.take(j);
    EXPECT_EQ(w.late_actions, 1);
    EXPECT_EQ(w.refused_late, 0);
    EXPECT_TRUE(inputTimingLate(w));
}

TEST(GameHostInputTimingTest, ActionsAtTheLateWindowOrOlderAreEachRefusedLate) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    AgentAction const shot = predictFire(rig, j);
    AgentAction second = shot;
    second.tick = ticksAfter(shot.tick, 1);
    second.seq = shot.seq + 1;
    second.first_projectile_id = shot.first_projectile_id + 1;
    stepUntil(rig, second.tick, k_action_late_window_ticks);
    rig.deliver(j, encodeInputs({}, std::vector<AgentAction>{shot}));
    rig.deliver(j, encodeInputs({}, std::vector<AgentAction>{second}));
    for (int t = 0; t < 3; ++t) rig.step();
    InputTimingWindow const w = rig.take(j);
    EXPECT_EQ(w.refused_late, 2);
    EXPECT_EQ(w.late_actions, 0);
}

TEST(GameHostInputTimingTest, AGateClosedRefusalIsNeitherLateNorRefusedLate) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    AgentAction const shot = predictFire(rig, j);
    j.channel->send(encodeInputs({}, std::vector<AgentAction>{shot}));  // in time
    stepUntil(rig, shot.tick, 0);
    // A second shot claimed for the very next tick, inside the first one's cooldown.
    AgentAction again = shot;
    again.tick = ticksAfter(shot.tick, 1);
    again.seq = shot.seq + 1;
    again.first_projectile_id = shot.first_projectile_id + 1;
    std::ignore = rig.host.takeJoinerInputTimings();
    stepUntil(rig, again.tick, 2);
    rig.deliver(j, encodeInputs({}, std::vector<AgentAction>{again}));
    for (int t = 0; t < 3; ++t) rig.step();
    InputTimingWindow const w = rig.take(j);
    EXPECT_EQ(w.late_actions, 0);
    EXPECT_EQ(w.refused_late, 0);
}

TEST(GameHostInputTimingTest, TwoJoinersAreListedInJoinOrder) {
    TimingRig rig;
    TestJoiner& second_peer = rig.addJoiner();
    rig.spawn(second_peer);  // joins first
    rig.spawn(rig.joiners[0]);
    std::vector<JoinerInputTiming> const all = rig.host.takeJoinerInputTimings();
    ASSERT_EQ(all.size(), 2U);
    EXPECT_EQ(all[0].peer, rig.link.peerOf(1));
    EXPECT_EQ(all[1].peer, rig.link.peerOf(0));
}

// The dedicated loop's shape (poll, then tick), one inputs datagram per tick holding one
// control tagged relative to the world tick at its send.
TEST(GameHostInputTimingSmokeTest, LateInputIsNamedAndOnTimeInputIsNot) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    // 1: on time, discarded.
    for (int t = 0; t < 20; ++t) rig.deliver(j, rig.inputsAhead(3));
    std::ignore = rig.host.takeJoinerInputTimings();
    // 2: always late.
    for (int t = 0; t < 50; ++t) rig.deliver(j, rig.inputsAhead(0));
    InputTimingWindow const late = rig.take(j);
    EXPECT_EQ(late.slack.count, 50);
    EXPECT_EQ(late.slack.late, 50);
    EXPECT_GE(late.coasted_ticks, 45);
    EXPECT_TRUE(inputTimingLate(late));
    // 3: on time again.
    for (int t = 0; t < 10; ++t) rig.deliver(j, rig.inputsAhead(3));
    std::ignore = rig.host.takeJoinerInputTimings();
    for (int t = 0; t < 50; ++t) rig.deliver(j, rig.inputsAhead(3));
    InputTimingWindow const on_time = rig.take(j);
    EXPECT_EQ(on_time.slack.count, 50);
    EXPECT_EQ(on_time.slack.late, 0);
    EXPECT_EQ(on_time.slack.min_ticks, 2);
    EXPECT_EQ(on_time.coasted_ticks, 0);
    EXPECT_FALSE(inputTimingLate(on_time));
}

// --- Uplink slack in the snapshot parts (UplinkSlackWindow) ---

// Steps until joiner `j` receives the parts of a snapshot sent after this call, and returns their
// uplink_slack_ticks (every part of the snapshot must carry the same).
std::optional<std::int8_t> nextSnapshotSlack(TimingRig& rig, TestJoiner& j) {
    j.part_slacks.clear();
    for (int t = 0; t < 50 && j.part_slacks.empty(); ++t) rig.step();
    EXPECT_FALSE(j.part_slacks.empty()) << "no snapshot arrived";
    if (j.part_slacks.empty()) return std::nullopt;
    for (std::optional<std::int8_t> const& s : j.part_slacks) EXPECT_EQ(s, j.part_slacks.front());
    return j.part_slacks.front();
}

// Sends `dg` from `j` for the host's next poll, then drops what arrived before that poll, so the
// next nextSnapshotSlack sees a snapshot sent after the datagram was handled.
void deliverAndForget(TimingRig& rig, TestJoiner& j, std::vector<std::byte> dg) {
    rig.deliver(j, std::move(dg));
    j.part_slacks.clear();
}

std::optional<std::int8_t> slackOf(std::int64_t v) { return static_cast<std::int8_t>(v); }

TEST(GameHostUplinkSlackTest, AJoinerWithoutInputsReportsNoSlack) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    EXPECT_EQ(nextSnapshotSlack(rig, j), std::nullopt);
}

TEST(GameHostUplinkSlackTest, SnapshotsCarryTheSmallestSlackOfTheLastWindow) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    deliverAndForget(rig, j, rig.inputsAhead(4));
    EXPECT_EQ(nextSnapshotSlack(rig, j), slackOf(3));
    EXPECT_EQ(nextSnapshotSlack(rig, j), slackOf(3)) << "the sample is still in the window";
    deliverAndForget(rig, j, rig.inputsAhead(1));
    EXPECT_EQ(nextSnapshotSlack(rig, j), slackOf(0));
    for (std::int64_t t = 0; t <= k_uplink_slack_window_ticks; ++t) rig.step();
    EXPECT_EQ(nextSnapshotSlack(rig, j), std::nullopt) << "every sample left the window";
}

TEST(GameHostUplinkSlackTest, TheSnapshotSlackAndTheInputTimingWindowTakeTheSameSample) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    std::ignore = rig.host.takeJoinerInputTimings();
    deliverAndForget(rig, j, rig.inputsAhead(0));  // late: slack below 0
    std::optional<std::int8_t> const reported = nextSnapshotSlack(rig, j);
    InputTimingWindow const w = rig.take(j);
    ASSERT_EQ(w.slack.count, 1);
    ASSERT_TRUE(reported.has_value());
    EXPECT_EQ(std::int64_t{*reported}, w.slack.min_ticks);
    EXPECT_LT(*reported, 0);
}

TEST(GameHostUplinkSlackTest, AnInputsOfAnotherGenerationAddsNoSample) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    std::ignore = rig.host.takeJoinerInputTimings();
    PlayerControls c;
    c.tick = ticksAfter(rig.host.state().tick, 4);
    deliverAndForget(rig, j, encodeInputs({c}, {}, rig.host.mapGeneration() + 1));
    EXPECT_EQ(nextSnapshotSlack(rig, j), std::nullopt);
    EXPECT_EQ(rig.take(j).slack.count, 0);
}

TEST(GameHostUplinkSlackTest, AnInputsWithoutControlsAddsNoSample) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    std::ignore = rig.host.takeJoinerInputTimings();
    deliverAndForget(rig, j, encodeInputs({}));
    EXPECT_EQ(nextSnapshotSlack(rig, j), std::nullopt);
    EXPECT_EQ(rig.take(j).slack.count, 0);
}

TEST(GameHostUplinkSlackTest, AJoinerWithoutAnAgentIdAddsNoSample) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    j.wants_body = false;
    j.channel->send(encodeHello());
    for (int t = 0; t < 10; ++t) rig.step();
    ASSERT_FALSE(j.agent_id.has_value());
    deliverAndForget(rig, j, rig.inputsAhead(4));
    EXPECT_EQ(nextSnapshotSlack(rig, j), std::nullopt);
    EXPECT_FALSE(rig.timingOf(rig.host.takeJoinerInputTimings(), j).has_value());
}

// After `reset` the next snapshot reports no slack; a new sample is reported again.
template <typename Reset>
void expectResetUntilANewSample(Reset reset) {
    TimingRig rig;
    TestJoiner& j = rig.joiners[0];
    rig.spawn(j);
    for (std::uint64_t t = 0; t <= k_hello_repeat_min_ticks; ++t) rig.step();
    deliverAndForget(rig, j, rig.inputsAhead(4));
    ASSERT_EQ(nextSnapshotSlack(rig, j), slackOf(3));
    reset(rig, j);
    EXPECT_EQ(nextSnapshotSlack(rig, j), std::nullopt);
    PlayerControls c;
    c.tick = ticksAfter(rig.host.state().tick, 6);
    deliverAndForget(rig, j, encodeInputs({c}, {}, rig.host.mapGeneration()));
    EXPECT_EQ(nextSnapshotSlack(rig, j), slackOf(5));
}

TEST(GameHostUplinkSlackTest, AReHelloWithTheSameNonceResetsTheWindow) {
    expectResetUntilANewSample([](TimingRig& rig, TestJoiner& j) {
        deliverAndForget(rig, j, encodeHello(k_game_version, 0));
    });
}

TEST(GameHostUplinkSlackTest, AReHelloWithAnotherNonceResetsTheWindow) {
    expectResetUntilANewSample([](TimingRig& rig, TestJoiner& j) {
        deliverAndForget(rig, j, encodeHello(k_game_version, 7));
    });
}

TEST(GameHostUplinkSlackTest, AMapChangeResetsTheWindow) {
    expectResetUntilANewSample([](TimingRig& rig, TestJoiner& j) {
        WorldState w;
        w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        rig.host.changeMap("flat", makeFlatMap(), w);
        j.part_slacks.clear();
    });
}

}  // namespace
}  // namespace unbound
