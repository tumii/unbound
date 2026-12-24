/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/input_lead.hpp"
#include "src/unbound/client/input_uplink.hpp"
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
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

// Smoke: a GameHost and a joiner driven like the joined client session -- predict, the outbox
// (ActionOutbox) filled with every predicted tick's actions, the controls history trimmed to
// inputRedundancyTicks, every k_inputs carrying outbox.held() and the adopted map generation,
// snapshots and verdicts acknowledging, snapshots expiring, the next seq raised to the floor of
// every adopted Welcome, the outbox cleared at a reconnect or map-change Welcome.
namespace unbound {
namespace {

constexpr std::uint32_t k_nonce = 0x0B0C0001U;
constexpr std::uint32_t k_other_nonce = 0x0B0C0002U;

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
    p.live.body.grounded = true;
    return p;
}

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

// The joined client session's network side, by hand.
struct Session {
    Channel* channel = nullptr;
    GameMap map;
    ReliableStream stream;
    std::uint32_t nonce = 0;
    bool use_floor = true;
    bool reconnecting = false;
    bool silent = false;
    bool awaiting_welcome = false;
    bool drop_next_drain = false;
    std::size_t depth = static_cast<std::size_t>(k_max_input_redundancy_ticks);
    std::optional<std::uint32_t> map_generation;
    std::optional<std::uint64_t> agent_id;
    std::uint64_t next_action_seq = 1;
    std::vector<std::uint64_t> welcome_floors;
    std::vector<ActionVerdict> verdicts;
    std::vector<std::string> chat_texts;
    TestSnapshotReceiver receiver;
    std::optional<GameClient> client;
    ActionOutbox outbox;
    std::deque<PlayerControls> history;
    std::int64_t drains = 0;

    void hello(std::uint32_t new_nonce) {
        nonce = new_nonce;
        awaiting_welcome = true;
        stream.reset(new_nonce);
        channel->send(encodeHello(k_game_version, new_nonce));
    }

    // A new session on the same peer: a fresh client state whose next seq starts at 1.
    void restart(std::uint32_t new_nonce, bool floor) {
        client.reset();
        outbox = ActionOutbox{};
        history.clear();
        agent_id.reset();
        next_action_seq = 1;
        use_floor = floor;
        hello(new_nonce);
    }

    void adoptWelcome(std::vector<std::byte> const& dg) {
        (void)receiver.receive(dg);
        std::uint32_t const generation = decodeWelcomeMapGeneration(dg);
        bool const map_change = map_generation.has_value() && generation != *map_generation;
        map_generation = generation;
        std::uint64_t const floor = decodeWelcomeActionSeqFloor(dg);
        welcome_floors.push_back(floor);
        awaiting_welcome = false;
        if (client) next_action_seq = client->nextActionSeq();
        if (use_floor) next_action_seq = std::max(next_action_seq, floor);
        if (reconnecting || map_change) outbox.clear();
        reconnecting = false;
        std::uint64_t const id = decodeWelcomeAgentId(dg);
        if (id == k_unspawned_agent_id) {
            client.reset();
            agent_id.reset();
            channel->send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            return;
        }
        agent_id = id;
        client.emplace(map, id, decodeWelcomeWorld(dg), 512, next_action_seq);
        history.clear();
    }

    void receive() {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : channel->receive()) {
            if (silent) continue;
            try {
                if (messageType(dg) == MessageType::k_snapshot_part) {
                    std::optional<ReceivedSnapshot> const s = receiver.receive(dg);
                    if (s && client) {
                        client->applySnapshot(
                            s->world, hasSection(s->sections, SnapshotSections::k_projectiles),
                            s->actions_received, s->complete);
                        outbox.acknowledge(s->actions_received);
                        outbox.expire(s->world.tick);
                    }
                }
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            switch (messageType(dg)) {
                case MessageType::k_welcome:
                    adoptWelcome(dg);
                    break;
                case MessageType::k_agent_loadouts:
                    if (!client) break;
                    for (AgentLoadoutEntryData const& row : decodeAgentLoadouts(dg)) {
                        client->setAgentLoadout(row.agent_id, row.loadout);
                    }
                    break;
                case MessageType::k_action_verdicts: {
                    std::vector<ActionVerdict> const vs = decodeActionVerdicts(dg);
                    std::uint64_t top = 0;
                    for (ActionVerdict const& v : vs) {
                        verdicts.push_back(v);
                        top = std::max(top, v.seq);
                    }
                    if (client) client->applyVerdicts(vs);
                    outbox.acknowledge(top);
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

    void speak() {
        if (silent) {
            (void)receiver.takeAcks();
            return;
        }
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

    // One predicted tick: its actions join the outbox, its control the trimmed history, and one
    // k_inputs leaves (unless the link is silent or a Hello awaits its Welcome). Returns the
    // tick's actions.
    std::vector<AgentAction> step(PlayerInputState const& input) {
        PredictedTick const p = client->predict(input);
        outbox.add(p.actions);
        history.push_back(p.controls);
        while (history.size() > depth) history.pop_front();
        if (!silent && !awaiting_welcome) {
            std::vector<PlayerControls> const controls(history.begin(), history.end());
            channel->send(encodeInputs(controls, outbox.held(), map_generation.value_or(0)));
        }
        return p.actions;
    }
};

struct Rig {
    explicit Rig(LinkConditions conditions = {}) : link(conditions) {
        session.channel = &link.client();
        session.map = map;
    }

    LoopbackLink link;
    GameMap map = makeFlatMap();
    GameHost host{map, egoWorld(), &link.server(), spawnBody, 256, 5};
    Session session;
    std::int64_t lead_ticks = 4;
    std::map<std::uint64_t, int> fires_of;  // projectile id -> host FireEvents
    std::map<std::uint64_t, int> applied;   // the session agent's action seq -> host applications
    std::map<std::uint64_t, int> first_fire_tick;  // projectile id -> rig tick of its first fire
    int ticks = 0;

    // Host tick, then the session receives and speaks.
    void hostStep() {
        link.advance();
        host.poll();
        host.tick();
        ++ticks;
        for (FireEvent const& f : host.events().fires) {
            if (session.agent_id && f.owner == *session.agent_id) {
                if (++fires_of[f.projectile_id] == 1) first_fire_tick[f.projectile_id] = ticks;
            }
        }
        for (AgentActionRecord const& r : host.events().actions) {
            if (session.agent_id && r.agent_id == *session.agent_id && r.action.seq != 0) {
                ++applied[r.action.seq];
            }
        }
        session.receive();
        session.speak();
    }

    // Predicts with `input(t)` until the client leads the host by lead_ticks, then steps the host.
    template <typename Input>
    std::vector<AgentAction> tick(Input const& input) {
        std::vector<AgentAction> acted;
        if (session.client) {
            while (toNanos(session.client->state().tick) <
                   toNanos(host.state().tick) + lead_ticks * k_physics_tick_ns) {
                for (AgentAction const& a : session.step(input())) acted.push_back(a);
            }
        }
        hostStep();
        return acted;
    }

    void idleRun(int n) {
        for (int i = 0; i < n; ++i) (void)tick([] { return idle(); });
    }

    // Hello (resent every 40 ticks until welcomed), spawn, a predicting client.
    bool join(std::uint32_t nonce) {
        session.hello(nonce);
        for (int t = 0; t < 600 && !(session.client && body(*session.agent_id)); ++t) {
            idleRun(1);
            if (t % 40 == 39 && session.welcome_floors.empty()) {
                session.channel->send(encodeHello(k_game_version, nonce));
            }
            if (t % 40 == 39 && !session.welcome_floors.empty() && !session.client) {
                session.channel->send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            }
        }
        return session.client.has_value();
    }

    [[nodiscard]] PlayerState const* body(std::uint64_t id) const {
        for (PlayerState const& p : host.state().agents) {
            if (p.spawn.agent_id == id) return &p;
        }
        return nullptr;
    }

    [[nodiscard]] std::size_t verdictsFor(std::uint64_t seq) const {
        return static_cast<std::size_t>(
            std::count_if(session.verdicts.begin(), session.verdicts.end(),
                          [&](ActionVerdict const& v) { return v.seq == seq; }));
    }
};

std::int64_t slackSamples(GameHost& host, std::uint64_t agent) {
    std::int64_t n = 0;
    for (JoinerInputTiming const& t : host.takeJoinerInputTimings()) {
        if (t.agent_id == agent) n += t.window.slack.count;
    }
    return n;
}

// 20 % loss both ways, a 10-tick one-way delay, a held chaingun and a jump every 50 ticks for 300
// ticks with a clean-link (4-control) history: every predicted action applies exactly once, none
// is rejected, and the outbox empties within 100 ticks of the input stopping.
TEST(ActionOutboxSmokeTest, AHeldChaingunAndJumpsOverALossySlowLinkApplyEachActionOnce) {
    Rig rig(LinkConditions{
        .latency_ticks = 10, .jitter_ticks = 0, .drop_probability = 0.2, .seed = 0x0B0C5EEDULL});
    rig.lead_ticks = 14;
    rig.session.depth = static_cast<std::size_t>(inputRedundancyTicks(RoundTripNs{200e6, 0.0}));
    ASSERT_EQ(rig.session.depth, 4U) << "test setup: a clean link carries 4 controls";
    ASSERT_TRUE(rig.join(k_nonce)) << "the joiner never spawned over the lossy link";
    rig.idleRun(30);

    std::vector<AgentAction> predicted;
    for (int t = 0; t < 300; ++t) {
        for (AgentAction const& a : rig.tick([t] {
                 PlayerInputState in = firing();
                 in.intents.fire_pressed = false;
                 if (t % 50 == 25) in.intents.jump_pressed = true;
                 return in;
             })) {
            predicted.push_back(a);
        }
    }
    std::optional<int> emptied_after;
    for (int t = 0; t < 100 && !emptied_after; ++t) {
        rig.idleRun(1);
        if (rig.session.outbox.held().empty()) emptied_after = t;
    }

    std::size_t fires = 0;
    std::size_t jumps = 0;
    for (AgentAction const& a : predicted) {
        if (a.kind == ActionKind::k_fire) {
            ++fires;
            ASSERT_NE(a.first_projectile_id, 0U);
            EXPECT_EQ(rig.fires_of[a.first_projectile_id], 1) << "fire seq " << a.seq;
        }
        if (a.kind == ActionKind::k_jump) {
            ++jumps;
            EXPECT_EQ(rig.applied[a.seq], 1) << "jump seq " << a.seq;
        }
    }
    EXPECT_GE(fires, 20U) << "the chaingun fired too rarely to judge";
    EXPECT_GE(jumps, 3U) << "too few jumps to judge";
    for (auto const& [seq, n] : rig.applied) EXPECT_EQ(n, 1) << "seq " << seq;
    for (ActionVerdict const& v : rig.session.verdicts) {
        EXPECT_NE(v.kind, VerdictKind::k_rejected) << "seq " << v.seq;
    }
    EXPECT_TRUE(emptied_after.has_value()) << rig.session.outbox.held().size() << " still held";
}

// A chat line goes into the reliable stream one tick before a fire and its bundle is lost: the
// fire, carried by k_inputs from the outbox, applies at its own tick before the line arrives.
TEST(ActionOutboxSmokeTest, ALostChatLineDoesNotDelayTheNextFire) {
    Rig rig;
    ASSERT_TRUE(rig.join(k_nonce));
    rig.idleRun(30);
    // Spin the chaingun up, so it fires on the tick after the chat line.
    for (int t = 0; t < 300 && rig.fires_of.empty(); ++t) (void)rig.tick([] { return firing(); });
    ASSERT_FALSE(rig.fires_of.empty()) << "test setup: the chaingun fires";
    rig.session.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "held line"}));
    rig.session.drop_next_drain = true;
    rig.session.speak();  // the bundle carrying the chat line is lost
    ASSERT_FALSE(rig.session.drop_next_drain) << "test setup: a bundle was drained and dropped";

    std::vector<AgentAction> fire;
    bool applied_before_chat = false;
    for (int t = 0; t < 30; ++t) {
        for (AgentAction const& a : rig.tick([] { return firing(); })) {
            if (fire.empty() && a.kind == ActionKind::k_fire) fire.push_back(a);
        }
        if (!fire.empty() && rig.fires_of.contains(fire.front().first_projectile_id)) {
            applied_before_chat = rig.session.chat_texts.empty();
            break;
        }
    }
    ASSERT_FALSE(fire.empty()) << "no fire predicted after the chat line";
    EXPECT_TRUE(applied_before_chat) << "the fire waited for the lost chat line";
    EXPECT_EQ(rig.verdictsFor(fire.front().seq), 0U) << "the fire applied at its own tick";
    for (int t = 0; t < 400 && rig.session.chat_texts.empty(); ++t) rig.idleRun(1);
    EXPECT_EQ(std::count(rig.session.chat_texts.begin(), rig.session.chat_texts.end(), "held line"),
              1)
        << "test setup: the chat line arrives on its resend";
}

// The link goes silent while the joiner keeps firing, then it re-Hellos with a new nonce: the
// reconnect Welcome clears the outbox, and no action authored before it applies on the host
// afterwards.
TEST(ActionOutboxSmokeTest, AReconnectWelcomeClearsTheOutboxAndNoOldActionAppliesAfterIt) {
    Rig rig;
    ASSERT_TRUE(rig.join(k_nonce));
    rig.idleRun(static_cast<int>(k_hello_repeat_min_ticks) + 5);

    // Spin the chaingun up on the open link, then keep firing while silent.
    for (int t = 0; t < 300 && rig.fires_of.empty(); ++t) (void)rig.tick([] { return firing(); });
    ASSERT_FALSE(rig.fires_of.empty()) << "test setup: the chaingun fires";
    rig.session.silent = true;
    std::set<std::uint64_t> old_rounds;
    std::uint64_t old_top_seq = 0;
    for (int t = 0; t < 15; ++t) {
        for (AgentAction const& a : rig.tick([] { return firing(); })) {
            old_top_seq = std::max(old_top_seq, a.seq);
            if (a.first_projectile_id != 0) old_rounds.insert(a.first_projectile_id);
        }
    }
    ASSERT_FALSE(old_rounds.empty()) << "test setup: fires authored while silent";
    ASSERT_FALSE(rig.session.outbox.held().empty()) << "test setup: the outbox holds them";

    rig.session.silent = false;
    rig.session.reconnecting = true;
    std::size_t const welcomes = rig.session.welcome_floors.size();
    rig.session.hello(k_other_nonce);
    std::optional<int> welcomed_at;
    for (int t = 0; t < 40 && !welcomed_at; ++t) {
        rig.idleRun(1);
        if (rig.session.welcome_floors.size() > welcomes) welcomed_at = rig.ticks;
    }
    ASSERT_TRUE(welcomed_at.has_value()) << "the reconnect was never welcomed";
    for (AgentAction const& a : rig.session.outbox.held()) {
        EXPECT_GT(a.seq, old_top_seq) << "an old action survived the reconnect Welcome";
    }

    rig.idleRun(40);
    for (std::uint64_t const id : old_rounds) {
        auto const it = rig.first_fire_tick.find(id);
        if (it != rig.first_fire_tick.end()) {
            EXPECT_LT(it->second, *welcomed_at) << "old round " << id << " applied after";
        }
    }
}

// A second session on the same peer while the first's joiner is still held: its next seq starts at
// 1 and is raised to the floor of the Welcome answering its Hello, so its fires apply; without the
// floor, none applies until its seqs pass the first session's.
TEST(ActionOutboxSmokeTest, ASecondSessionOnTheSamePeerAppliesItsActionsThroughTheWelcomeFloor) {
    for (bool const floor : {true, false}) {
        SCOPED_TRACE(floor ? "with the floor" : "without the floor");
        Rig rig;
        ASSERT_TRUE(rig.join(k_nonce));
        rig.idleRun(10);
        std::uint64_t first_top = 0;
        for (int t = 0; t < 300 && rig.fires_of.size() < 5; ++t) {
            for (AgentAction const& a : rig.tick([] { return firing(); })) {
                first_top = std::max(first_top, a.seq);
            }
        }
        rig.idleRun(static_cast<int>(k_hello_repeat_min_ticks) + 10);
        ASSERT_GE(first_top, 5U) << "test setup: the first session applied several actions";
        ASSERT_EQ(rig.applied[first_top], 1) << "test setup: its last action applied";

        std::size_t const welcomes = rig.session.welcome_floors.size();
        rig.session.restart(k_other_nonce, floor);
        // The second session's seqs repeat the first's: count afresh.
        rig.applied.clear();
        for (int t = 0; t < 40 && !rig.session.client; ++t) rig.idleRun(1);
        ASSERT_TRUE(rig.session.client.has_value()) << "the second session never got its client";
        ASSERT_GT(rig.session.welcome_floors.size(), welcomes);
        EXPECT_GT(rig.session.welcome_floors.back(), first_top)
            << "the floor is above the watermark";
        rig.idleRun(10);

        std::vector<AgentAction> fires;
        for (int t = 0; t < 400; ++t) {
            for (AgentAction const& a : rig.tick([] { return firing(); })) {
                if (a.kind == ActionKind::k_fire) fires.push_back(a);
            }
        }
        rig.idleRun(30);
        ASSERT_FALSE(fires.empty());
        if (floor) {
            EXPECT_GT(fires.front().seq, first_top);
            for (AgentAction const& f : fires) {
                EXPECT_EQ(rig.applied[f.seq], 1) << "seq " << f.seq;
            }
        } else {
            ASSERT_LE(fires.front().seq, first_top) << "test setup: seqs restart below the mark";
            bool passed = false;
            for (AgentAction const& f : fires) {
                if (f.seq <= first_top) {
                    EXPECT_EQ(rig.applied[f.seq], 0) << "seq " << f.seq;
                } else {
                    passed = true;
                }
            }
            ASSERT_TRUE(passed) << "test setup: the seqs passed the first session's";
            EXPECT_EQ(rig.applied[fires.back().seq], 1) << "a fire above the mark applies";
        }
    }
}

// After a map change the joiner adopts the new Welcome's generation and stamps every k_inputs with
// it, so the host's uplink slack samples resume; a joiner that kept the old generation adds none.
TEST(ActionOutboxSmokeTest,
     InputsStampedWithTheAdoptedGenerationResumeSlackSamplesAfterAMapChange) {
    for (bool const adopt : {true, false}) {
        SCOPED_TRACE(adopt ? "adopted generation" : "stale generation");
        Rig rig;
        ASSERT_TRUE(rig.join(k_nonce));
        rig.idleRun(10);
        ASSERT_GT(slackSamples(rig.host, *rig.session.agent_id), 0) << "test setup: samples flow";

        std::optional<std::uint32_t> const old_generation = rig.session.map_generation;
        rig.host.changeMap("flat", rig.map, egoWorld());
        for (int t = 0; t < 200 && !(rig.session.map_generation != old_generation &&
                                     rig.session.client && rig.body(*rig.session.agent_id));
             ++t) {
            rig.idleRun(1);
        }
        ASSERT_NE(rig.session.map_generation, old_generation) << "the map-change Welcome arrived";
        ASSERT_TRUE(rig.session.client.has_value()) << "the joiner respawned";
        if (!adopt) rig.session.map_generation = old_generation;
        (void)slackSamples(rig.host, *rig.session.agent_id);
        rig.idleRun(20);
        std::int64_t const samples = slackSamples(rig.host, *rig.session.agent_id);
        if (adopt) {
            EXPECT_GT(samples, 0);
        } else {
            EXPECT_EQ(samples, 0);
        }
    }
}

}  // namespace
}  // namespace unbound
