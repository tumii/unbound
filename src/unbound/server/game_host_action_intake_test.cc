/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// GameHost's intake of authored actions from k_inputs: each taken exactly once per
// joiner (the action watermark), the Welcome's seq floor, the map generation fence and the
// actions_received its snapshots carry.
namespace unbound {
namespace {

constexpr std::uint64_t k_top_seq = std::numeric_limits<std::uint64_t>::max();

WorldState egoWorld() {
    WorldState w;
    w.agents = {makeAgent(-20000.0, 5000.0, k_ego_agent_id)};
    return w;
}

// Every joiner spawns on the floor with the chaingun in its second weapon slot, in hand.
PlayerState spawnBody(Loadout const& loadout, double x, double y) {
    PlayerState p = makeAgent(x, y, 0);
    p.spawn.suit_type = loadout.suit;
    p.spawn.loadout.weapons = loadout.weapons;
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    return p;
}

// A joiner driven by hand: it unwraps through its own reliable stream, acks every complete
// snapshot tick (the host's stream needs those acks to time its resends), predicts with a
// GameClient and records what the host told it.
struct Joiner {
    Channel* channel = nullptr;
    ReliableStream stream;
    std::uint32_t nonce = 0;
    bool wants_body = true;
    bool drop_next_drain = false;
    std::optional<std::uint64_t> agent_id;
    std::optional<std::uint32_t> map_generation;
    std::vector<std::uint64_t> welcome_floors;
    std::vector<ActionVerdict> verdicts;
    std::vector<std::uint64_t> actions_received;
    std::vector<std::string> chat_texts;
    TestSnapshotReceiver receiver;
    std::optional<GameClient> client;
    std::deque<PlayerControls> recent;
    std::int64_t drains = 0;

    void hello(std::uint32_t new_nonce) {
        nonce = new_nonce;
        stream.reset(new_nonce);
        channel->send(encodeHello(k_game_version, new_nonce));
    }

    void receive() {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : channel->receive()) {
            try {
                if (messageType(dg) == MessageType::k_snapshot_part) {
                    actions_received.push_back(decodeSnapshotPartHeader(dg).actions_received);
                    (void)receiver.receive(dg);
                }
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            switch (messageType(dg)) {
                case MessageType::k_welcome: {
                    (void)receiver.receive(dg);
                    welcome_floors.push_back(decodeWelcomeActionSeqFloor(dg));
                    map_generation = decodeWelcomeMapGeneration(dg);
                    std::uint64_t const id = decodeWelcomeAgentId(dg);
                    if (id != k_unspawned_agent_id) {
                        agent_id = id;
                    } else if (wants_body) {
                        requestBody();
                    }
                    break;
                }
                case MessageType::k_action_verdicts:
                    for (ActionVerdict const& v : decodeActionVerdicts(dg)) verdicts.push_back(v);
                    break;
                case MessageType::k_chat_line:
                    chat_texts.push_back(decodeChatLine(dg).text);
                    break;
                default:
                    break;
            }
        }
    }

    void requestBody() {
        channel->send(
            encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    }

    void speak() {
        for (std::int64_t t : receiver.takeAcks())
            channel->send(
                encodeInputs({}, {}, map_generation.value_or(0), {.snapshot_tick_ns = t}));
        std::vector<std::vector<std::byte>> out = stream.drainOutgoing(++drains);
        if (drop_next_drain && !out.empty()) {
            drop_next_drain = false;
            return;
        }
        for (std::vector<std::byte>& dg : out) channel->send(std::move(dg));
    }

    // Predicts the next tick; its stamped control joins the redundant batch.
    PredictedTick predict(PlayerInputState const& input) {
        PredictedTick predicted = client->predict(input);
        recent.push_back(predicted.controls);
        while (recent.size() > 8) recent.pop_front();
        return predicted;
    }

    // A k_inputs datagram: the recent controls and `actions`, stamped with `generation` (the
    // joiner's adopted one by default).
    [[nodiscard]] std::vector<std::byte> inputs(std::span<AgentAction const> actions,
                                                std::optional<std::uint32_t> generation = {}) {
        std::vector<PlayerControls> const controls(recent.begin(), recent.end());
        return encodeInputs(controls, actions, generation.value_or(map_generation.value_or(0)));
    }

    [[nodiscard]] std::size_t verdictsFor(std::uint64_t seq) const {
        return static_cast<std::size_t>(
            std::count_if(verdicts.begin(), verdicts.end(),
                          [&](ActionVerdict const& v) { return v.seq == seq; }));
    }
};

PlayerInputState idle() {
    PlayerInputState in;
    in.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 400000 * mm};
    return in;
}

PlayerInputState firing() {
    PlayerInputState in = idle();
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    return in;
}

PlayerInputState jumping() {
    PlayerInputState in = idle();
    in.intents.jump_pressed = true;
    return in;
}

struct Rig {
    explicit Rig(LinkConditions conditions = {}) : link(conditions) {
        joiners.emplace_back().channel = &link.client();
    }

    LoopbackLink link;
    GameMap map = makeFlatMap();
    GameHost host{map, egoWorld(), &link.server(), spawnBody, 256, 5};
    std::deque<Joiner> joiners;
    // Every projectile id seen in the host world, with the most copies seen in one tick.
    std::map<std::uint64_t, int> rounds;

    Joiner& add() {
        Joiner& j = joiners.emplace_back();
        j.channel = &link.addClient();
        return j;
    }

    void step() {
        link.advance();
        host.poll();
        host.tick();
        std::map<std::uint64_t, int> now;
        for (ProjectileState const& p : host.state().projectiles) ++now[p.spawn.id];
        for (auto const& [id, n] : now) rounds[id] = std::max(rounds[id], n);
        for (Joiner& j : joiners) {
            j.receive();
            j.speak();
        }
    }
    void run(int n) {
        for (int i = 0; i < n; ++i) step();
    }
    // Steps `n` ticks while every joiner with a client predicts an idle tick and sends its
    // controls first, so its prediction keeps its lead on the host.
    void idleRun(int n) {
        for (int i = 0; i < n; ++i) {
            for (Joiner& j : joiners) {
                if (!j.client) continue;
                (void)j.predict(idle());
                j.channel->send(j.inputs({}));
            }
            step();
        }
    }

    [[nodiscard]] bool hasRound(std::uint64_t id) const { return rounds.contains(id); }

    [[nodiscard]] PlayerState const* body(std::uint64_t id) const {
        for (PlayerState const& p : host.state().agents) {
            if (p.spawn.agent_id == id) return &p;
        }
        return nullptr;
    }

    // `j` Hellos with `nonce` and is spawned; its client starts from the host world, `lead`
    // ticks ahead (each lead tick's controls sent), with first seq `first_seq`.
    void join(Joiner& j, std::uint32_t nonce, int lead = 3, std::uint64_t first_seq = 1) {
        j.hello(nonce);
        for (int t = 0; t < 100 && !(j.agent_id && body(*j.agent_id)); ++t) step();
        ASSERT_TRUE(j.agent_id.has_value()) << "the joiner never spawned";
        startClient(j, lead, first_seq);
    }

    void startClient(Joiner& j, int lead, std::uint64_t first_seq) {
        j.client.emplace(map, *j.agent_id, host.state(), 64, first_seq);
        j.recent.clear();
        for (int k = 0; k < lead; ++k) {
            (void)j.predict(idle());
            j.channel->send(j.inputs({}));
        }
    }

    // Predicts with `input` and steps until the prediction performs an action of `kind`; every
    // tick's controls are sent (no actions). Returns that tick's actions and the datagram that
    // carries them, unsent.
    struct Acted {
        std::vector<AgentAction> actions;
        AgentAction action;
    };
    std::optional<Acted> predictUntil(Joiner& j, ActionKind kind, PlayerInputState const& input,
                                      int max_ticks = 300) {
        for (int t = 0; t < max_ticks; ++t) {
            PredictedTick const p = j.predict(input);
            for (AgentAction const& a : p.actions) {
                if (a.kind == kind) return Acted{p.actions, a};
            }
            j.channel->send(j.inputs(p.actions));
            step();
        }
        return std::nullopt;
    }
};

constexpr std::uint32_t k_nonce = 0xA11CE001U;
constexpr std::uint32_t k_other_nonce = 0xB0B0B002U;

// --- Exactly once ------------------------------------------------------------------------------

TEST(GameHostActionIntakeTest, OneFireRunDeliveredFourTimesSpawnsOnce) {
    for (int split = 0; split < 2; ++split) {
        SCOPED_TRACE(split);
        Rig rig;
        Joiner& j = rig.joiners[0];
        rig.join(j, k_nonce);
        std::optional<Rig::Acted> const fire = rig.predictUntil(j, ActionKind::k_fire, firing());
        ASSERT_TRUE(fire.has_value());
        std::vector<std::byte> const in = j.inputs(fire->actions);
        // Four copies of the k_inputs, in one poll or split across two.
        std::vector<std::vector<std::byte>> const sends{in, in, in, in};
        for (std::size_t i = 0; i < sends.size(); ++i) {
            j.channel->send(sends[i]);
            if (split == 1 && i == 1) rig.step();
        }
        rig.run(6);
        EXPECT_TRUE(rig.hasRound(fire->action.first_projectile_id)) << "the fire applied";
        EXPECT_EQ(rig.rounds[fire->action.first_projectile_id], 1);
        for (AgentAction const& a : fire->actions) EXPECT_EQ(j.verdictsFor(a.seq), 0U) << a.seq;
        ASSERT_FALSE(j.actions_received.empty());
        EXPECT_EQ(j.actions_received.back(), fire->actions.back().seq);
    }
}

// k_actions is recording-only: the host takes authored actions from k_inputs alone.
TEST(GameHostActionIntakeTest, ARawActionsDatagramIsIgnoredAndTheSameRunInInputsIsTaken) {
    Rig rig;
    Joiner& j = rig.joiners[0];
    rig.join(j, k_nonce);
    ASSERT_TRUE(j.agent_id.has_value());
    std::optional<Rig::Acted> const fire = rig.predictUntil(j, ActionKind::k_fire, firing());
    ASSERT_TRUE(fire.has_value());
    rig.run(2);
    ASSERT_FALSE(j.actions_received.empty());
    std::uint64_t const before = j.actions_received.back();
    ASSERT_LT(before, fire->actions.front().seq) << "test setup: the fire is not yet taken";

    j.channel->send(encodeActions(fire->actions));
    rig.run(6);
    EXPECT_FALSE(rig.hasRound(fire->action.first_projectile_id)) << "a raw k_actions applied";
    for (AgentAction const& a : fire->actions) EXPECT_EQ(j.verdictsFor(a.seq), 0U) << a.seq;
    EXPECT_EQ(j.actions_received.back(), before);

    j.channel->send(j.inputs(fire->actions));
    rig.run(6);
    EXPECT_TRUE(rig.hasRound(fire->action.first_projectile_id)) << "the k_inputs copy applied";
    EXPECT_EQ(j.actions_received.back(), fire->actions.back().seq);
}

TEST(GameHostActionIntakeTest, ADatagramWithTwoRunsBeforeOneWithTheFirstAloneAppliesEachOnce) {
    Rig rig;
    Joiner& j = rig.joiners[0];
    rig.join(j, k_nonce);
    // Run A: the fire's tick. Run B: a slot switch one tick later. Neither sent yet.
    PlayerState const* me = rig.body(*j.agent_id);
    ASSERT_NE(me, nullptr);
    std::vector<AgentAction> a_run;
    for (int t = 0; t < 300 && a_run.empty(); ++t) {
        PredictedTick const p = j.predict(firing());
        if (std::any_of(p.actions.begin(), p.actions.end(),
                        [](AgentAction const& x) { return x.kind == ActionKind::k_fire; })) {
            a_run = p.actions;
        } else {
            j.channel->send(j.inputs(p.actions));
            rig.step();
        }
    }
    ASSERT_FALSE(a_run.empty()) << "no fire predicted";
    PlayerInputState sw = idle();
    sw.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    std::vector<AgentAction> const b_run = j.predict(sw).actions;
    ASSERT_FALSE(b_run.empty()) << "the slot switch was not predicted";
    ASSERT_GT(toNanos(b_run.front().tick), toNanos(a_run.front().tick));
    std::vector<AgentAction> both = a_run;
    both.insert(both.end(), b_run.begin(), b_run.end());

    j.channel->send(j.inputs(both));
    j.channel->send(j.inputs(a_run));
    rig.run(6);
    EXPECT_EQ(rig.rounds[a_run.front().first_projectile_id], 1);
    for (AgentAction const& x : both) EXPECT_EQ(j.verdictsFor(x.seq), 0U) << x.seq;
    ASSERT_FALSE(j.actions_received.empty());
    EXPECT_EQ(j.actions_received.back(), b_run.back().seq);
    PlayerState const* after = rig.body(*j.agent_id);
    ASSERT_NE(after, nullptr);
    EXPECT_EQ(after->live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_1))
        << "run B applied";
}

TEST(GameHostActionIntakeTest, ARunBelowTheWatermarkIsDroppedWithoutAVerdict) {
    Rig rig;
    Joiner& j = rig.joiners[0];
    rig.join(j, k_nonce, 6);
    // An earlier fire, held back; then a later run, taken through k_inputs.
    std::vector<AgentAction> early;
    for (int t = 0; t < 300 && early.empty(); ++t) {
        PredictedTick const p = j.predict(firing());
        if (!p.actions.empty() &&
            std::any_of(p.actions.begin(), p.actions.end(),
                        [](AgentAction const& x) { return x.kind == ActionKind::k_fire; })) {
            early = p.actions;
        } else {
            j.channel->send(j.inputs(p.actions));
            rig.step();
        }
    }
    ASSERT_FALSE(early.empty());
    PlayerInputState sw = idle();
    sw.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    std::vector<AgentAction> const later = j.predict(sw).actions;
    ASSERT_FALSE(later.empty());
    j.channel->send(j.inputs(later));
    rig.step();
    j.channel->send(j.inputs(early));
    rig.run(8);
    EXPECT_FALSE(rig.hasRound(early.front().first_projectile_id)) << "the stale run applied";
    for (AgentAction const& x : early) EXPECT_EQ(j.verdictsFor(x.seq), 0U) << x.seq;
    ASSERT_FALSE(j.actions_received.empty());
    EXPECT_EQ(j.actions_received.back(), later.back().seq);
}

// --- Head of line ------------------------------------------------------------------------------

TEST(GameHostActionIntakeTest, AFireInInputsAppliesAtItsTickWhileALostChatLineWaitsForItsResend) {
    Rig rig;
    Joiner& j = rig.joiners[0];
    rig.join(j, k_nonce);
    rig.idleRun(10);
    std::optional<Rig::Acted> const fire = rig.predictUntil(j, ActionKind::k_fire, firing());
    ASSERT_TRUE(fire.has_value());
    j.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "held line"}));
    j.drop_next_drain = true;
    j.speak();  // the bundle carrying the chat line is lost
    ASSERT_FALSE(j.drop_next_drain) << "test setup: a bundle was drained and dropped";
    j.channel->send(j.inputs(fire->actions));
    bool applied_before_chat = false;
    for (int t = 0; t < 8; ++t) {
        rig.step();
        if (rig.hasRound(fire->action.first_projectile_id) && j.chat_texts.empty()) {
            applied_before_chat = true;
        }
    }
    EXPECT_TRUE(applied_before_chat) << "the fire waited for the lost chat line";
    for (AgentAction const& a : fire->actions) EXPECT_EQ(j.verdictsFor(a.seq), 0U) << a.seq;
    for (int t = 0; t < 400 && j.chat_texts.empty(); ++t) rig.step();
    EXPECT_EQ(std::count(j.chat_texts.begin(), j.chat_texts.end(), "held line"), 1)
        << "test setup: the chat line arrives on its resend";
}

// --- Map generation fence ----------------------------------------------------------------------

std::int64_t slackSamples(GameHost& host, std::uint64_t agent) {
    std::int64_t n = 0;
    for (JoinerInputTiming const& t : host.takeJoinerInputTimings()) {
        if (t.agent_id == agent) n += t.window.slack.count;
    }
    return n;
}

TEST(GameHostActionIntakeTest, InputsOfAnotherMapGenerationApplyTheirControlsOnly) {
    Rig rig;
    Joiner& j = rig.joiners[0];
    rig.join(j, k_nonce);
    ASSERT_TRUE(j.map_generation.has_value());
    std::uint32_t const stale = *j.map_generation + 1;
    rig.idleRun(5);
    (void)slackSamples(rig.host, *j.agent_id);

    // Controls only, of the other generation: they apply, and add no slack sample.
    PlayerInputState look = idle();
    look.controls.view_yaw = 12345;
    for (int t = 0; t < 8; ++t) {
        (void)j.predict(look);
        j.channel->send(j.inputs({}, stale));
        rig.step();
    }
    PlayerState const* me = rig.body(*j.agent_id);
    ASSERT_NE(me, nullptr);
    EXPECT_EQ(me->live.look.view_yaw, 12345) << "the controls applied";
    EXPECT_EQ(slackSamples(rig.host, *j.agent_id), 0);

    // The same with the host's generation: one sample per datagram.
    for (int t = 0; t < 5; ++t) {
        (void)j.predict(look);
        j.channel->send(j.inputs({}));
        rig.step();
    }
    EXPECT_EQ(slackSamples(rig.host, *j.agent_id), 5);

    // A fire of the other generation is not taken; a copy of the host's is.
    std::optional<Rig::Acted> const fire = rig.predictUntil(j, ActionKind::k_fire, firing());
    ASSERT_TRUE(fire.has_value());
    j.channel->send(j.inputs(fire->actions, stale));
    rig.step();
    EXPECT_FALSE(rig.hasRound(fire->action.first_projectile_id));
    for (AgentAction const& a : fire->actions) EXPECT_EQ(j.verdictsFor(a.seq), 0U);
    j.channel->send(j.inputs(fire->actions));
    rig.run(5);
    EXPECT_EQ(rig.rounds[fire->action.first_projectile_id], 1) << "the right generation's copy";
    for (AgentAction const& a : fire->actions) EXPECT_EQ(j.verdictsFor(a.seq), 0U);
}

// --- Watermark lifetime ------------------------------------------------------------------------

struct ReHelloOutcome {
    std::vector<std::int64_t> signature;
    std::uint64_t jump_seq = 0;
    std::optional<std::uint64_t> floor_after_hello;
    std::size_t verdicts = 0;
};

// A joiner jumps (taken), re-Hellos past the repeat interval with `nonce`, then, when
// `send_copy`, sends a copy of the jump's datagram while it is still within the late window.
ReHelloOutcome jumpThenReHello(std::uint32_t nonce, bool send_copy) {
    ReHelloOutcome out;
    Rig rig;
    Joiner& j = rig.joiners[0];
    rig.join(j, k_nonce);
    if (::testing::Test::HasFatalFailure()) return out;
    rig.idleRun(static_cast<int>(k_hello_repeat_min_ticks));
    std::optional<Rig::Acted> const jump = rig.predictUntil(j, ActionKind::k_jump, jumping());
    EXPECT_TRUE(jump.has_value());
    if (!jump) return out;
    out.jump_seq = jump->actions.back().seq;
    std::vector<std::byte> const dg = j.inputs(jump->actions);
    j.channel->send(dg);
    for (int t = 0; t < 4; ++t) {
        (void)j.predict(idle());
        j.channel->send(j.inputs({}));
        rig.step();
    }
    std::size_t const welcomes = j.welcome_floors.size();
    if (nonce == j.nonce) {
        j.channel->send(encodeHello(k_game_version, nonce));
    } else {
        j.hello(nonce);
    }
    for (int t = 0; t < 3; ++t) rig.step();
    if (j.welcome_floors.size() > welcomes) out.floor_after_hello = j.welcome_floors.back();
    if (send_copy) j.channel->send(dg);
    rig.run(10);
    out.signature = worldSignature(rig.host.state());
    out.verdicts = j.verdicts.size();
    return out;
}

TEST(GameHostActionIntakeTest, ASameNonceReHelloKeepsTheWatermarkAndAJumpCopyIsADuplicate) {
    ReHelloOutcome const with = jumpThenReHello(k_nonce, true);
    ReHelloOutcome const without = jumpThenReHello(k_nonce, false);
    ASSERT_GT(with.jump_seq, 0U);
    EXPECT_EQ(with.floor_after_hello, std::optional<std::uint64_t>{with.jump_seq + 1});
    EXPECT_EQ(with.verdicts, 0U);
    EXPECT_EQ(with.signature, without.signature) << "the copy changed the world: applied twice";
}

TEST(GameHostActionIntakeTest, AnotherNonceReHelloKeepsTheWatermarkAndAJumpCopyIsADuplicate) {
    ReHelloOutcome const with = jumpThenReHello(k_other_nonce, true);
    ReHelloOutcome const without = jumpThenReHello(k_other_nonce, false);
    ASSERT_GT(with.jump_seq, 0U);
    EXPECT_EQ(with.floor_after_hello, std::optional<std::uint64_t>{with.jump_seq + 1});
    EXPECT_EQ(with.verdicts, 0U);
    EXPECT_EQ(with.signature, without.signature) << "the copy changed the world: applied twice";
}

TEST(GameHostActionIntakeTest, AReleasedJoinersOldCopyIsNotTakenAndItsSuccessorStartsAtSeqOne) {
    Rig rig;
    Joiner& j = rig.joiners[0];
    rig.join(j, k_nonce);
    std::optional<Rig::Acted> const fire = rig.predictUntil(j, ActionKind::k_fire, firing());
    ASSERT_TRUE(fire.has_value());
    std::vector<std::byte> const old_copy = j.inputs(fire->actions);
    j.channel->send(old_copy);
    rig.run(6);
    ASSERT_TRUE(rig.hasRound(fire->action.first_projectile_id)) << "test setup: seq n applied";
    std::uint64_t const n = fire->actions.back().seq;
    ASSERT_EQ(j.actions_received.back(), n);

    // Leave, then at once a Hello with a new nonce; no body yet.
    j.channel->send(encodeLeave(j.nonce));
    j.wants_body = false;
    j.agent_id.reset();
    j.client.reset();
    j.verdicts.clear();
    std::size_t const welcomes = j.welcome_floors.size();
    j.hello(k_other_nonce);
    for (int t = 0; t < 10 && j.welcome_floors.size() == welcomes; ++t) rig.step();
    ASSERT_GT(j.welcome_floors.size(), welcomes) << "the new connection was welcomed";
    EXPECT_EQ(j.welcome_floors.back(), 1U);

    std::set<std::uint64_t> before;
    for (auto const& [id, count] : rig.rounds) before.insert(id);
    j.channel->send(old_copy);
    rig.run(6);
    for (auto const& [id, count] : rig.rounds) {
        EXPECT_TRUE(before.contains(id)) << "a round spawned from the old copy: " << id;
    }
    EXPECT_TRUE(j.verdicts.empty());

    // After the spawn, seq 1 applies.
    j.wants_body = true;
    j.requestBody();
    for (int t = 0; t < 100 && !(j.agent_id && rig.body(*j.agent_id)); ++t) rig.step();
    ASSERT_TRUE(j.agent_id.has_value());
    rig.startClient(j, 3, j.welcome_floors.back());
    std::optional<Rig::Acted> const again = rig.predictUntil(j, ActionKind::k_fire, firing());
    ASSERT_TRUE(again.has_value());
    ASSERT_EQ(again->actions.front().seq, 1U) << "test setup: the new session starts at seq 1";
    j.channel->send(j.inputs(again->actions));
    rig.run(6);
    EXPECT_TRUE(rig.hasRound(again->action.first_projectile_id));
    EXPECT_TRUE(j.verdicts.empty());
}

TEST(GameHostActionIntakeTest, AJoinerWithoutAnAgentTakesNoActionAndIsToldEveryActionReceived) {
    Rig rig;
    Joiner& j = rig.joiners[0];
    j.wants_body = false;
    j.hello(k_nonce);
    rig.run(10);
    ASSERT_FALSE(j.welcome_floors.empty());
    EXPECT_EQ(j.welcome_floors.back(), 1U);
    ASSERT_FALSE(j.agent_id.has_value());

    std::int64_t const now = toNanos(rig.host.state().tick);
    std::vector<AgentAction> actions;
    for (std::uint64_t seq : {5U, 6U}) {
        AgentAction a;
        a.kind = ActionKind::k_jump;
        a.seq = seq;
        a.tick = tickFromNanos(now + 2 * k_physics_tick_ns);
        actions.push_back(a);
    }
    PlayerControls c;
    c.tick = tickFromNanos(now + 2 * k_physics_tick_ns);
    j.channel->send(encodeInputs({c}, actions, *j.map_generation));
    rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 5);
    EXPECT_TRUE(j.verdicts.empty());
    ASSERT_FALSE(j.actions_received.empty());
    for (std::uint64_t r : j.actions_received) EXPECT_EQ(r, k_every_action_received);

    std::size_t const welcomes = j.welcome_floors.size();
    j.channel->send(encodeHello(k_game_version, k_nonce));
    rig.run(5);
    ASSERT_GT(j.welcome_floors.size(), welcomes);
    EXPECT_EQ(j.welcome_floors.back(), 1U) << "the actions raised nothing";
}

TEST(GameHostActionIntakeTest, AHostileTopSeqSaturatesOnlyItsOwnFloor) {
    Rig rig;
    Joiner& hostile = rig.joiners[0];
    Joiner& honest = rig.add();
    rig.join(hostile, k_nonce);
    rig.join(honest, k_other_nonce);
    rig.idleRun(static_cast<int>(k_hello_repeat_min_ticks));

    AgentAction top;
    top.kind = ActionKind::k_jump;
    top.seq = k_top_seq;
    top.tick = tickFromNanos(toNanos(rig.host.state().tick) + 2 * k_physics_tick_ns);
    (void)hostile.predict(idle());
    hostile.channel->send(hostile.inputs(std::vector<AgentAction>{top}));
    rig.idleRun(3);

    std::size_t const welcomes = hostile.welcome_floors.size();
    hostile.channel->send(encodeHello(k_game_version, hostile.nonce));
    rig.idleRun(5);
    ASSERT_GT(hostile.welcome_floors.size(), welcomes);
    EXPECT_EQ(hostile.welcome_floors.back(), k_top_seq) << "saturates instead of wrapping";

    std::optional<Rig::Acted> const fire = rig.predictUntil(honest, ActionKind::k_fire, firing());
    ASSERT_TRUE(fire.has_value());
    honest.channel->send(honest.inputs(fire->actions));
    rig.run(6);
    EXPECT_TRUE(rig.hasRound(fire->action.first_projectile_id)) << "the other joiner is unaffected";
    EXPECT_TRUE(honest.verdicts.empty());
}

// --- Smoke -------------------------------------------------------------------------------------

// A joiner predicting with GameClient holds the chaingun's fire for 200 ticks over a lossy link and
// idles for 60 more, so its last fires are sent more than once too; every k_inputs carries every
// action no snapshot has acknowledged yet (actions_received). Every predicted fire spawns its round
// exactly once, nothing is rejected, and no seq is judged late twice.
TEST(GameHostActionIntakeSmokeTest, AChaingunHeldOverALossyLinkFiresEveryPredictedRoundOnce) {
    Rig rig(LinkConditions{
        .latency_ticks = 2, .jitter_ticks = 1, .drop_probability = 0.2, .seed = 0x5EED0042ULL});
    Joiner& j = rig.joiners[0];
    j.hello(k_nonce);
    for (int t = 0; t < 600 && !(j.agent_id && rig.body(*j.agent_id)); ++t) {
        rig.step();
        if (t % 40 == 39 && j.welcome_floors.empty()) {
            j.channel->send(encodeHello(k_game_version, k_nonce));
        }
        if (t % 40 == 39 && !j.welcome_floors.empty() && !j.agent_id) j.requestBody();
    }
    ASSERT_TRUE(j.agent_id.has_value()) << "the joiner never spawned over the lossy link";
    rig.startClient(j, 5, j.welcome_floors.back());

    std::vector<AgentAction> unacked;
    std::vector<AgentAction> fires;
    for (int t = 0; t < 260; ++t) {
        PredictedTick const p = j.predict(t < 200 ? firing() : idle());
        for (AgentAction const& a : p.actions) {
            unacked.push_back(a);
            if (a.kind == ActionKind::k_fire) fires.push_back(a);
        }
        std::uint64_t const acked = j.actions_received.empty() ? 0 : j.actions_received.back();
        if (acked != k_every_action_received) {
            std::erase_if(unacked, [&](AgentAction const& a) { return a.seq <= acked; });
        }
        j.channel->send(j.inputs(unacked));
        rig.step();
    }
    rig.run(60);

    EXPECT_GE(fires.size(), 20U) << "the chaingun fired too rarely to judge";
    for (AgentAction const& f : fires) {
        ASSERT_NE(f.first_projectile_id, 0U);
        EXPECT_EQ(rig.rounds[f.first_projectile_id], 1) << "seq " << f.seq;
    }
    std::map<std::uint64_t, int> late;
    for (ActionVerdict const& v : j.verdicts) {
        EXPECT_NE(v.kind, VerdictKind::k_rejected) << "seq " << v.seq;
        if (v.kind == VerdictKind::k_applied_late) ++late[v.seq];
    }
    for (auto const& [seq, n] : late) EXPECT_LE(n, 1) << "seq " << seq;
}

}  // namespace
}  // namespace unbound
