/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/physics/late_action.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

// GameClient's authored-action side -- predict's stamped controls and seqs,
// remotes that never act, applyVerdicts, the apply-mode replay rule of applySnapshot, and
// setAgentLoadout.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_local = 3;
constexpr std::uint64_t k_remote = 4;
constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

TickPoint nextTick(TickPoint t) { return t + k_physics_tick_ns * ns; }

PlayerState standing(std::uint64_t id, double x_mm) {
    PlayerState p = makeAgent(x_mm, 0.0, id);
    p.live.body.grounded = true;
    p.spawn.loadout.weapons[k_w2] = WeaponType::k_disc_launcher_s;
    p.live.slots.current = k_w2;
    return p;
}

WorldState twoAgents() {
    WorldState w;
    w.agents = {standing(k_local, -2000.0), standing(k_remote, 2000.0)};
    return w;
}

PlayerInputState fireInput() {
    PlayerInputState in;
    in.intents.fire_pressed = true;
    in.controls.fire_held = true;
    in.controls.aim_target = Vec3Point<ExactLength>{-1500 * mm, 0 * mm, 9000 * mm};
    return in;
}

bool hasRound(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return true;
    }
    return false;
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

AgentAction const* firstFire(PredictedTick const& t) {
    for (AgentAction const& a : t.actions) {
        if (a.kind == ActionKind::k_fire) return &a;
    }
    return nullptr;
}

std::vector<std::byte> bytesOf(WorldState const& w) {
    return serializeWorldState(w, SnapshotSections::k_full | SnapshotSections::k_loadouts);
}

// --- predict ---

TEST(ClientActionsTest, PredictStampsTheProducedTickAndNumbersActionsFromTheFirstSeq) {
    GameClient client(flatFloor(), k_local, twoAgents(), 256, 100);
    EXPECT_EQ(client.nextActionSeq(), 100U);
    PlayerInputState in = fireInput();
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    in.intents.jump_pressed = true;
    PredictedTick const t = client.predict(in);
    EXPECT_EQ(t.controls.tick, client.state().tick);
    ASSERT_GE(t.actions.size(), 2U) << "a jump and a switch at least";
    for (std::size_t i = 0; i < t.actions.size(); ++i) {
        EXPECT_EQ(t.actions[i].seq, 100U + i);
        EXPECT_EQ(t.actions[i].tick, t.controls.tick);
    }
    EXPECT_EQ(client.nextActionSeq(), 100U + t.actions.size());

    PredictedTick const idle = client.predict(PlayerInputState{});
    EXPECT_EQ(idle.controls.tick, nextTick(t.controls.tick));
    EXPECT_TRUE(idle.actions.empty());
    EXPECT_EQ(client.nextActionSeq(), 100U + t.actions.size());
}

TEST(ClientActionsTest, ARemoteNeverActsInPrediction) {
    // A remote whose arm charge is past any spin-up with the throw key up: the deciding path
    // would release it. Prediction must not.
    WorldState w = twoAgents();
    w.agents[1].live.arm.charge_ns = 3'000'000'000 * ns;
    GameMap const map = flatFloor();

    WorldState decided = w;
    bool decide_acts = false;
    for (int t = 0; t < 60; ++t) {
        WorldInput wi;
        wi.agent_inputs = {AgentInput(PlayerInputState{}), AgentInput(PlayerInputState{})};
        WorldStepEvents events;
        decided = stepWorld(decided, wi, map, nullptr, &events);
        for (AgentActionRecord const& r : events.actions) decide_acts |= r.agent_id == k_remote;
    }
    ASSERT_TRUE(decide_acts) << "test setup: the deciding path would act for this remote";

    GameClient client(map, k_local, w, 256);
    for (int t = 0; t < 60; ++t) (void)client.predict(PlayerInputState{});
    PlayerState const* remote = findAgent(client.state(), k_remote);
    ASSERT_NE(remote, nullptr);
    EXPECT_EQ(remote->live.arm.items_ready, w.agents[1].live.arm.items_ready);
    EXPECT_EQ(remote->live.projectiles_spawned, w.agents[1].live.projectiles_spawned);
    for (ProjectileState const& p : client.state().projectiles) EXPECT_NE(p.spawn.owner, k_remote);
}

// --- applyVerdicts ---

TEST(ClientActionsTest, ARejectedShotLeavesStateNowAndIsNotReplayed) {
    WorldState const w0 = twoAgents();
    GameClient client(flatFloor(), k_local, w0, 256);
    PredictedTick const shot_tick = client.predict(fireInput());
    AgentAction const* shot = firstFire(shot_tick);
    ASSERT_NE(shot, nullptr);
    for (int t = 0; t < 4; ++t) (void)client.predict(PlayerInputState{});
    ASSERT_TRUE(hasRound(client.state(), shot->first_projectile_id));

    ActionVerdict v;
    v.seq = shot->seq;
    v.kind = VerdictKind::k_rejected;
    v.reason = ActionRejectReason::k_gate_closed;
    client.applyVerdicts({v});
    EXPECT_FALSE(hasRound(client.state(), shot->first_projectile_id));

    client.applySnapshot(w0);  // older than the shot: a replay from tick 0
    EXPECT_FALSE(hasRound(client.state(), shot->first_projectile_id));
}

TEST(ClientActionsTest, AnAppliedLateShotIsReplayedAtItsAppliedTick) {
    GameMap const map = flatFloor();
    WorldState const w0 = twoAgents();
    GameClient client(map, k_local, w0, 256);
    std::vector<PredictedTick> ticks;
    ticks.push_back(client.predict(fireInput()));
    for (int t = 0; t < 6; ++t) ticks.push_back(client.predict(PlayerInputState{}));
    AgentAction const* shot = firstFire(ticks[0]);
    ASSERT_NE(shot, nullptr);

    ActionVerdict v;
    v.seq = shot->seq;
    v.kind = VerdictKind::k_applied_late;
    v.applied_at = ticks[3].controls.tick;
    client.applyVerdicts({v});
    client.applySnapshot(w0);

    // Independently: from w0, the local agent applies each tick's other actions in time and the
    // shot late at applied_at; the remote gets the controls its state carries and no actions --
    // here default controls, since it never turned its view or held a key.
    WorldState expected = w0;
    for (PredictedTick const& t : ticks) {
        std::vector<AgentAction> actions;
        for (AgentAction const& a : t.actions) {
            if (a.seq != shot->seq) actions.push_back(a);
        }
        if (t.controls.tick == v.applied_at) actions.push_back(*shot);
        WorldInput wi;
        wi.agent_inputs = {AgentInput(t.controls, actions),
                           AgentInput(PlayerControls{}, std::vector<AgentAction>{})};
        expected = stepWorld(expected, wi, map);
    }
    EXPECT_EQ(bytesOf(client.state()), bytesOf(expected));
    EXPECT_TRUE(hasRound(client.state(), shot->first_projectile_id));
}

TEST(ClientActionsTest, AVerdictForAnUnknownSeqChangesNothing) {
    GameClient client(flatFloor(), k_local, twoAgents(), 256);
    PredictedTick const t = client.predict(fireInput());
    ASSERT_NE(firstFire(t), nullptr);
    std::vector<std::byte> const before = bytesOf(client.state());
    ActionVerdict v;
    v.seq = client.nextActionSeq() + 1000;
    v.kind = VerdictKind::k_rejected;
    client.applyVerdicts({v});
    EXPECT_EQ(bytesOf(client.state()), before);
}

// --- applySnapshot ---

TEST(ClientActionsTest, APerfectPredictionWithActionsReconcilesAsANoOp) {
    GameMap const map = flatFloor();
    GameServer server(map, Slice{}, 256);
    std::uint64_t const id = server.addAgent(standing(0, -2000.0));
    server.setAuthored(id);
    GameClient client(map, id, server.state(), 256);
    for (int t = 1; t <= 40; ++t) {
        PlayerInputState in = t % 7 == 1 ? fireInput() : PlayerInputState{};
        in.intents.jump_pressed = t == 12;
        PredictedTick const p = client.predict(in);
        server.queueControls(id, p.controls);
        if (!p.actions.empty()) server.queueActions(id, p.actions);
        server.tick();
        if (t % 10 == 0) {
            std::vector<std::byte> const before = bytesOf(client.state());
            client.applySnapshot(deserializeWorldState(server.snapshot()));
            EXPECT_EQ(bytesOf(client.state()), before) << "tick " << t;
        }
    }
    EXPECT_TRUE(server.takeActionVerdicts().empty());
}

TEST(ClientActionsTest, ANoVerdictActionAtOrBeforeTheSnapshotIsNotReplayed) {
    WorldState const w0 = twoAgents();
    GameMap const map = flatFloor();
    GameClient client(map, k_local, w0, 256);
    PredictedTick const shot_tick = client.predict(fireInput());
    AgentAction const* shot = firstFire(shot_tick);
    ASSERT_NE(shot, nullptr);
    for (int t = 0; t < 4; ++t) (void)client.predict(PlayerInputState{});

    // A server that never saw the shot, two ticks in: the shot's tick is at/before its tick.
    WorldState snapshot = w0;
    for (int t = 0; t < 2; ++t) {
        WorldInput wi;
        wi.agent_inputs = {AgentInput(PlayerInputState{}), AgentInput(PlayerInputState{})};
        snapshot = stepWorld(snapshot, wi, map);
    }
    ASSERT_GE(snapshot.tick, shot->tick);
    client.applySnapshot(snapshot);
    EXPECT_FALSE(hasRound(client.state(), shot->first_projectile_id));
}

TEST(ClientActionsTest, AnActionAboveTheMarkerIsReplayedLateAtTheTickAfterTheSnapshot) {
    WorldState const w0 = twoAgents();
    GameMap const map = flatFloor();
    GameClient client(map, k_local, w0, 256);
    std::vector<PredictedTick> ticks;
    ticks.push_back(client.predict(fireInput()));
    for (int t = 0; t < 4; ++t) ticks.push_back(client.predict(PlayerInputState{}));
    AgentAction const* shot = firstFire(ticks[0]);
    ASSERT_NE(shot, nullptr);

    // The server has not received the shot yet when it produces S (two ticks in).
    WorldState snapshot = w0;
    for (int t = 0; t < 2; ++t) {
        WorldInput wi;
        wi.agent_inputs = {
            AgentInput(ticks[static_cast<std::size_t>(t)].controls, std::vector<AgentAction>{}),
            AgentInput(PlayerControls{}, std::vector<AgentAction>{})};
        snapshot = stepWorld(snapshot, wi, map);
    }
    ASSERT_GE(snapshot.tick, shot->tick);
    client.applySnapshot(snapshot, true, shot->seq - 1);

    // Independently: from S, the shot late at S + 1 with that tick's controls, then the rest.
    WorldState expected = snapshot;
    for (std::size_t i = 2; i < ticks.size(); ++i) {
        std::vector<AgentAction> actions;
        if (i == 2) actions.push_back(*shot);
        WorldInput wi;
        wi.agent_inputs = {AgentInput(ticks[i].controls, actions),
                           AgentInput(PlayerControls{}, std::vector<AgentAction>{})};
        expected = stepWorld(expected, wi, map);
    }
    EXPECT_TRUE(hasRound(client.state(), shot->first_projectile_id));
    EXPECT_EQ(bytesOf(client.state()), bytesOf(expected));

    // The marker at or above the seq: the same snapshot holds no replayed shot.
    GameClient other(map, k_local, w0, 256);
    (void)other.predict(fireInput());
    for (int t = 0; t < 4; ++t) (void)other.predict(PlayerInputState{});
    other.applySnapshot(snapshot, true, shot->seq);
    EXPECT_FALSE(hasRound(other.state(), shot->first_projectile_id));
}

// --- setAgentLoadout ---

AgentLoadout heavyLoadout() {
    AgentLoadout l;
    l.weapons[1] = WeaponType::k_shotgun;
    l.weapons[2] = WeaponType::k_mortar;
    return l;
}

WorldState withoutLoadouts(WorldState const& w) {
    return deserializeWorldState(serializeWorldState(w, SnapshotSections::k_full));
}

TEST(ClientActionsTest, ASetLoadoutTakesEffectNowAndSurvivesFullAndLeanSnapshots) {
    WorldState const w0 = twoAgents();
    GameClient client(flatFloor(), k_local, w0, 256);
    AgentLoadout const l = heavyLoadout();
    client.setAgentLoadout(k_remote, l);
    ASSERT_NE(findAgent(client.state(), k_remote), nullptr);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, l.weapons);

    (void)client.predict(PlayerInputState{});
    client.applySnapshot(withoutLoadouts(client.state()), true);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, l.weapons);
    (void)client.predict(PlayerInputState{});
    client.applySnapshot(withoutLoadouts(client.state()), false);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, l.weapons);
}

TEST(ClientActionsTest, AFullSnapshotWithoutTheAgentKeepsItsLoadout) {
    WorldState const w0 = twoAgents();
    GameClient client(flatFloor(), k_local, w0, 256);
    client.setAgentLoadout(k_remote, heavyLoadout());

    WorldState gone = withoutLoadouts(w0);
    gone.agents.pop_back();
    client.applySnapshot(gone, true);
    ASSERT_EQ(findAgent(client.state(), k_remote), nullptr);

    client.applySnapshot(withoutLoadouts(w0), true);
    ASSERT_NE(findAgent(client.state(), k_remote), nullptr);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, heavyLoadout().weapons);
    client.applySnapshot(withoutLoadouts(w0), false);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, heavyLoadout().weapons);
}

AgentLoadout lightLoadout() {
    AgentLoadout l;
    l.weapons[1] = WeaponType::k_disc_launcher_s;
    return l;
}

TEST(ClientActionsTest, ALoadoutSetWhileTheAgentIsAbsentReachesItsFirstAppearance) {
    WorldState const w0 = twoAgents();
    WorldState gone = withoutLoadouts(w0);
    gone.agents.pop_back();
    GameClient client(flatFloor(), k_local, gone, 256);
    client.setAgentLoadout(k_remote, heavyLoadout());
    EXPECT_EQ(findAgent(client.state(), k_remote), nullptr);

    client.applySnapshot(withoutLoadouts(w0), false);
    ASSERT_NE(findAgent(client.state(), k_remote), nullptr);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, heavyLoadout().weapons);
}

TEST(ClientActionsTest, AnOlderSnapshotAppliedAfterTheCallDoesNotLoseTheLoadout) {
    // The race: S0 was captured while the agent was dead, the respawn's loadout arrives first,
    // then S0, then a snapshot holding the respawned agent.
    WorldState const w0 = twoAgents();
    GameClient client(flatFloor(), k_local, w0, 256);
    WorldState s0 = withoutLoadouts(w0);
    s0.agents.pop_back();

    client.setAgentLoadout(k_remote, heavyLoadout());
    client.applySnapshot(s0, true);
    client.applySnapshot(withoutLoadouts(w0), true);
    ASSERT_NE(findAgent(client.state(), k_remote), nullptr);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, heavyLoadout().weapons);
}

TEST(ClientActionsTest, ANewerSetLoadoutReplacesTheRememberedOne) {
    WorldState const w0 = twoAgents();
    GameClient client(flatFloor(), k_local, w0, 256);
    client.setAgentLoadout(k_remote, heavyLoadout());
    client.setAgentLoadout(k_remote, lightLoadout());
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, lightLoadout().weapons);

    WorldState gone = withoutLoadouts(w0);
    gone.agents.pop_back();
    client.applySnapshot(gone, true);
    client.applySnapshot(withoutLoadouts(w0), true);
    ASSERT_NE(findAgent(client.state(), k_remote), nullptr);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons, lightLoadout().weapons);
}

TEST(ClientActionsTest, AnAgentWithoutARememberedLoadoutKeepsTheSnapshotsOwn) {
    WorldState const w0 = twoAgents();
    WorldState gone = w0;
    gone.agents.pop_back();
    GameClient client(flatFloor(), k_local, gone, 256);  // never told the remote's loadout
    WorldState const bare = withoutLoadouts(w0);
    client.applySnapshot(bare, true);
    ASSERT_NE(findAgent(client.state(), k_remote), nullptr);
    EXPECT_EQ(findAgent(client.state(), k_remote)->spawn.loadout.weapons,
              findAgent(bare, k_remote)->spawn.loadout.weapons);
}

std::size_t dashCount(PredictedTick const& t) {
    std::size_t n = 0;
    for (AgentAction const& a : t.actions) n += a.kind == ActionKind::k_dash ? 1 : 0;
    return n;
}

PlayerInputState dashInput() {
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.move_right = true;
    in.intents.dash_pressed = true;
    return in;
}

TEST(ClientActionsTest, AnInputReusedForTwoPredictStepsDashesOnce) {
    GameClient client(flatFloor(), k_local, twoAgents(), 256);
    PlayerInputState const in = dashInput();
    std::size_t const first = dashCount(client.predict(in));
    std::size_t const second = dashCount(client.predict(in));
    EXPECT_EQ(first, 1U);
    EXPECT_EQ(second, 0U);
}

// --- late judgement in the replay ---

PlayerInputState aimedFireInput() {
    PlayerInputState in = fireInput();
    in.controls.aim_target = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 1200 * mm};
    return in;
}

auto poolsOf(WorldState const& w, std::uint64_t id) {
    PlayerState const* a = findAgent(w, id);
    EXPECT_NE(a, nullptr);
    return a == nullptr ? 0 : a->live.vitals.armor + a->live.vitals.shield;
}

std::vector<LateJudgeFrame> framesOf(std::vector<WorldState> const& worlds) {
    std::vector<LateJudgeFrame> frames;
    for (WorldState const& w : worlds) frames.push_back(LateJudgeFrame{w.tick, w.agents});
    return frames;
}

// The server rule, independently: from `start`, step every predicted tick with its controls,
// its actions in time except `late`, which applies at `applied_at`; the remote (if any) idles.
// The step that applies `late` is judged against every world of the chain before it.
WorldState serverRuleChain(GameMap const& map, WorldState const& start,
                           std::vector<PredictedTick> const& ticks, AgentAction const& late,
                           TickPoint applied_at) {
    std::vector<WorldState> worlds{start};
    for (PredictedTick const& t : ticks) {
        if (t.controls.tick <= start.tick) continue;
        std::vector<AgentAction> actions;
        for (AgentAction const& a : t.actions) {
            if (a.seq != late.seq) actions.push_back(a);
        }
        std::vector<LateJudgeFrame> frames;
        if (t.controls.tick == applied_at) {
            actions.push_back(late);
            frames = framesOf(worlds);
        }
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput(t.controls, actions));
        if (worlds.back().agents.size() > 1) {
            wi.agent_inputs.push_back(AgentInput(PlayerControls{}, std::vector<AgentAction>{}));
        }
        worlds.push_back(
            stepWorld(worlds.back(), wi, map, nullptr, nullptr, nullptr, std::nullopt, frames));
    }
    return worlds.back();
}

TEST(ClientLateJudgementTest, AnAppliedLateJumpOfALoneAuthorReplaysAsTheServerRuleSteps) {
    GameMap const map = flatFloor();
    WorldState w0;
    w0.agents = {standing(k_local, -2000.0)};
    GameClient client(map, k_local, w0, 256);
    std::vector<PredictedTick> ticks;
    ticks.push_back(client.predict(PlayerInputState{}));
    PlayerInputState jump;
    jump.intents.jump_pressed = true;
    ticks.push_back(client.predict(jump));
    for (int t = 0; t < 8; ++t) ticks.push_back(client.predict(PlayerInputState{}));
    AgentAction const* hop = nullptr;
    for (AgentAction const& a : ticks[1].actions) {
        if (a.kind == ActionKind::k_jump) hop = &a;
    }
    ASSERT_NE(hop, nullptr);

    ActionVerdict v;
    v.seq = hop->seq;
    v.kind = VerdictKind::k_applied_late;
    v.applied_at = ticks[5].controls.tick;
    client.applyVerdicts({v});
    ASSERT_LT(w0.tick, hop->tick);
    client.applySnapshot(w0);

    EXPECT_EQ(bytesOf(client.state()),
              bytesOf(serverRuleChain(map, w0, ticks, *hop, v.applied_at)));
}

TEST(ClientLateJudgementTest, AnAppliedLateShotAtAStillRemoteReplaysAsTheServerRuleSteps) {
    GameMap const map = flatFloor();
    WorldState const w0 = twoAgents();
    GameClient client(map, k_local, w0, 256);
    std::vector<PredictedTick> ticks;
    ticks.push_back(client.predict(PlayerInputState{}));
    ticks.push_back(client.predict(aimedFireInput()));
    for (int t = 0; t < 10; ++t) ticks.push_back(client.predict(PlayerInputState{}));
    AgentAction const* shot = firstFire(ticks[1]);
    ASSERT_NE(shot, nullptr);

    ActionVerdict v;
    v.seq = shot->seq;
    v.kind = VerdictKind::k_applied_late;
    v.applied_at = ticks[7].controls.tick;
    client.applyVerdicts({v});
    ASSERT_LT(w0.tick, shot->tick);
    client.applySnapshot(w0);

    WorldState const expected = serverRuleChain(map, w0, ticks, *shot, v.applied_at);
    EXPECT_EQ(bytesOf(client.state()), bytesOf(expected));
    EXPECT_LT(poolsOf(client.state(), k_remote), poolsOf(w0, k_remote)) << "the remote was hit";
}

TEST(ClientLateJudgementTest,
     AnInFlightLateShotIsJudgedAgainstThePredictedWorldsBeforeTheSnapshot) {
    GameMap const map = flatFloor();
    WorldState const w0 = twoAgents();
    GameClient client(map, k_local, w0, 256);
    std::vector<PredictedTick> ticks;
    std::vector<WorldState> predicted;
    for (int t = 0; t < 12; ++t) {
        ticks.push_back(client.predict(t == 2 ? aimedFireInput() : PlayerInputState{}));
        predicted.push_back(client.state());
    }
    AgentAction const* shot = firstFire(ticks[2]);
    ASSERT_NE(shot, nullptr);

    // The server has not received the shot when it produces S, several ticks after the shot.
    constexpr std::size_t k_snapshot_ticks = 6;
    WorldState snapshot = w0;
    for (std::size_t t = 0; t < k_snapshot_ticks; ++t) {
        WorldInput wi;
        wi.agent_inputs = {AgentInput(ticks[t].controls, std::vector<AgentAction>{}),
                           AgentInput(PlayerControls{}, std::vector<AgentAction>{})};
        snapshot = stepWorld(snapshot, wi, map);
    }
    ASSERT_GT(snapshot.tick, shot->tick);
    client.applySnapshot(snapshot, true, shot->seq - 1);

    // Independently: from S, the shot late at S + 1 judged against the predicted worlds before S
    // (the client's own, in which the shot hit in time) and S itself; then the rest.
    std::vector<WorldState> frames_before;
    for (WorldState const& w : predicted) {
        if (w.tick < snapshot.tick) frames_before.push_back(w);
    }
    std::vector<WorldState> worlds{snapshot};
    for (std::size_t i = k_snapshot_ticks; i < ticks.size(); ++i) {
        std::vector<AgentAction> actions;
        std::vector<LateJudgeFrame> frames;
        std::vector<WorldState> judged;
        if (i == k_snapshot_ticks) {
            actions.push_back(*shot);
            judged = frames_before;
            judged.push_back(snapshot);
            frames = framesOf(judged);
        }
        WorldInput wi;
        wi.agent_inputs = {AgentInput(ticks[i].controls, actions),
                           AgentInput(PlayerControls{}, std::vector<AgentAction>{})};
        worlds.push_back(
            stepWorld(worlds.back(), wi, map, nullptr, nullptr, nullptr, std::nullopt, frames));
    }
    EXPECT_EQ(bytesOf(client.state()), bytesOf(worlds.back()));
}

TEST(ClientLateJudgementTest, ALateShotTheServerAppliedReconcilesAsANoOpOnceTheServerPassedIt) {
    GameMap const map = flatFloor();
    GameServer server(map, Slice{}, k_server_history_capacity);
    std::uint64_t const local = server.addAgent(standing(0, -2000.0));
    std::uint64_t const remote = server.addAgent(standing(0, 2000.0));
    server.setAuthored(local);
    GameClient client(map, local, server.state(), 256);
    // Snapshots carry no loadouts; the app hands them to the client as the server lists them.
    for (PlayerState const& a : server.state().agents) {
        client.setAgentLoadout(a.spawn.agent_id, a.spawn.loadout);
    }
    auto const pools0 = poolsOf(server.state(), remote);

    std::vector<PredictedTick> ticks;
    auto const step = [&](PlayerInputState in) {
        PredictedTick const p = client.predict(in);
        ticks.push_back(p);
        server.queueControls(local, p.controls);
        server.tick();
        return p;
    };
    for (int t = 0; t < 2; ++t) ASSERT_TRUE(step(PlayerInputState{}).actions.empty());
    WorldState const before_shot = deserializeWorldState(server.snapshot());
    PredictedTick const shot_tick = step(aimedFireInput());
    AgentAction const* shot = firstFire(shot_tick);
    ASSERT_NE(shot, nullptr);
    constexpr int k_lateness = 5;
    for (int t = 0; t < k_lateness; ++t) (void)step(PlayerInputState{});

    server.queueActions(local, {*shot});
    // As the app does, verdicts are taken after the server tick that applies them.
    (void)step(PlayerInputState{});
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
        server.takeActionVerdicts();
    ASSERT_EQ(verdicts.size(), 1U);
    ASSERT_EQ(verdicts[0].second.kind, VerdictKind::k_applied_late);
    client.applyVerdicts({verdicts[0].second});
    client.applySnapshot(before_shot);
    for (int t = 0; t < 2; ++t) (void)step(PlayerInputState{});
    ASSERT_GT(server.state().tick, verdicts[0].second.applied_at);

    std::vector<std::byte> const before = bytesOf(client.state());
    // The server rule from the same snapshot (loadouts as the client holds them).
    WorldState start = before_shot;
    for (PlayerState& a : start.agents) {
        PlayerState const* now = findAgent(server.state(), a.spawn.agent_id);
        ASSERT_NE(now, nullptr);
        a.spawn.loadout = now->spawn.loadout;
    }
    EXPECT_EQ(bytesOf(client.state()),
              bytesOf(serverRuleChain(map, start, ticks, *shot, verdicts[0].second.applied_at)));
    EXPECT_LT(poolsOf(client.state(), remote), pools0);
    client.applySnapshot(deserializeWorldState(server.snapshot()));
    EXPECT_EQ(bytesOf(client.state()), before);
    EXPECT_LT(poolsOf(client.state(), remote), pools0);
}

}  // namespace
}  // namespace unbound
