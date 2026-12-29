/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameClient's reconciliation of its own actions (game_client.hpp: the predicted history,
// applySnapshot's history hit and miss, applyVerdicts, endRound), each against an uninterrupted
// twin client that predicted the same inputs and never applied a snapshot.
namespace unbound {
namespace {

// Nonzero ids: an own round of agent 0's first shot would have id 0, which counts no rounds.
constexpr std::uint64_t k_ego = 1;
constexpr std::uint64_t k_other = 2;
constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
constexpr int k_ticks = 60;
constexpr int k_fire_tick = 30;

using InputFn = std::function<PlayerInputState(int)>;

/// One uninterrupted prediction: the world after every predicted tick (`held[0]` the initial one)
/// and every predicted tick's result.
struct Prediction {
    std::vector<WorldState> held;
    std::vector<PredictedTick> ticks;
};

GameClient predicted(WorldState const& initial, InputFn const& input, int n,
                     Prediction* run = nullptr, std::size_t capacity = 512) {
    GameClient client(makeFlatMap(), k_ego, initial, capacity);
    if (run != nullptr) run->held = {client.state()};
    for (int t = 1; t <= n; ++t) {
        PredictedTick const tick = client.predict(input(t));
        if (run != nullptr) {
            run->held.push_back(client.state());
            run->ticks.push_back(tick);
        }
    }
    return client;
}

WorldState withoutRounds(WorldState w) {
    w.projectiles.clear();
    w.explosions.clear();
    return w;
}

void dropAgent(WorldState& w, std::uint64_t id) {
    std::erase_if(w.agents, [id](PlayerState const& a) { return a.spawn.agent_id == id; });
}

PlayerState& agentIn(WorldState& w, std::uint64_t id) {
    for (PlayerState& a : w.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "no agent " << id;
    return w.agents.front();
}

bool hasRound(WorldState const& w, std::uint64_t id) {
    return std::ranges::any_of(w.projectiles,
                               [id](ProjectileState const& p) { return p.spawn.id == id; });
}

std::size_t roundCount(WorldState const& w, std::uint64_t id) {
    return static_cast<std::size_t>(std::ranges::count_if(
        w.projectiles, [id](ProjectileState const& p) { return p.spawn.id == id; }));
}

std::vector<std::uint64_t> roundIds(WorldState const& w) {
    std::vector<std::uint64_t> ids;
    for (ProjectileState const& p : w.projectiles) ids.push_back(p.spawn.id);
    return ids;
}

void expectNoIdTwice(WorldState const& w) {
    std::vector<std::uint64_t> const ids = roundIds(w);
    EXPECT_EQ(std::set<std::uint64_t>(ids.begin(), ids.end()).size(), ids.size())
        << "a round id is in flight twice";
}

void expectSameRounds(std::vector<ProjectileState> const& got,
                      std::vector<ProjectileState> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_EQ(got[i].spawn.id, want[i].spawn.id);
        EXPECT_QUANTITY_EQ(got[i].live.position.x, want[i].live.position.x);
        EXPECT_QUANTITY_EQ(got[i].live.position.y, want[i].live.position.y);
        EXPECT_QUANTITY_EQ(got[i].live.position.z, want[i].live.position.z);
        EXPECT_QUANTITY_EQ(got[i].live.velocity.z, want[i].live.velocity.z);
    }
}

void expectSameWorld(WorldState const& got, WorldState const& want) {
    EXPECT_EQ(worldSignature(got), worldSignature(want));
    EXPECT_TRUE(serializeWorldState(got) == serializeWorldState(want)) << "a wire field differs";
}

/// The ego's logged k_fire of the run (the first one), or nullopt.
std::optional<AgentAction> firstFire(Prediction const& run) {
    for (PredictedTick const& t : run.ticks) {
        for (AgentAction const& a : t.actions) {
            if (a.kind == ActionKind::k_fire) return a;
        }
    }
    return std::nullopt;
}

int tickIndex(TickPoint t) { return static_cast<int>(toNanos(t) / k_test_tick_ns); }

WorldState twoAgents() {
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 0.0, k_ego));
    w.agents.push_back(makeAgent(6000.0, 0.0, k_other));
    return w;
}

/// The ego alone (or with `with_other` a remote 6 m away) holding `weapon` in k_weapon_2.
WorldState egoWith(weapon::WeaponType weapon, bool with_other = true) {
    WorldState w;
    PlayerState ego = makeAgent(0.0, 0.0, k_ego);
    ego.spawn.loadout.weapons[k_w2] = weapon;
    w.agents.push_back(ego);
    if (with_other) w.agents.push_back(makeAgent(6000.0, 0.0, k_other));
    return w;
}

/// Selects k_weapon_2 every tick, aims at `aim`, presses fire once at k_fire_tick.
InputFn fireOnceAt(Vec3Point<ExactLength> aim) {
    return [aim](int t) {
        PlayerInputState in;
        in.intents.select_slot = k_w2;
        in.controls.aim_target = aim;
        in.intents.fire_pressed = t == k_fire_tick;
        in.controls.fire_held = t == k_fire_tick;
        return in;
    };
}

Vec3Point<ExactLength> const k_feet{300 * mm, 0 * mm, 0 * mm};
Vec3Point<ExactLength> const k_up{200 * mm, 0 * mm, 9000 * mm};

/// The ego fires one disc at its feet (a disc jump), a remote stands by.
struct DiscJump {
    WorldState initial = egoWith(weapon::WeaponType::k_disc_launcher_s);
    InputFn input = fireOnceAt(k_feet);
    Prediction run;
    GameClient twin = predicted(initial, input, k_ticks, &run);
};

/// The ego fires one `weapon` shot steeply up, so its rounds stay in flight to the end.
struct ShotUp {
    explicit ShotUp(weapon::WeaponType weapon = weapon::WeaponType::k_disc_launcher_s)
        : initial(egoWith(weapon)), twin(predicted(initial, input, k_ticks, &run)) {
        std::optional<AgentAction> const f = firstFire(run);
        EXPECT_TRUE(f.has_value()) << "test setup: the ego fired";
        if (f.has_value()) fire = *f;
        fire_tick = tickIndex(fire.tick);
    }
    WorldState initial;
    InputFn input = fireOnceAt(k_up);
    Prediction run;
    GameClient twin;
    AgentAction fire;
    int fire_tick = 0;

    GameClient client(std::size_t capacity = 512) const {
        return predicted(initial, input, k_ticks, nullptr, capacity);
    }
};

/// The server's world at tick `s` when it has not taken the logged action `missing` yet: the
/// prediction's world before that action's tick stepped with the logged controls and every other
/// logged action of the ego, the remote idle.
WorldState serverWithout(Prediction const& run, AgentAction const& missing, int s) {
    GameMap const map = makeFlatMap();
    int const from = tickIndex(missing.tick) - 1;
    WorldState w = run.held[static_cast<std::size_t>(from)];
    for (int t = from + 1; t <= s; ++t) {
        PredictedTick const& tick = run.ticks[static_cast<std::size_t>(t - 1)];
        std::vector<AgentAction> actions;
        for (AgentAction const& a : tick.actions) {
            if (a.seq != missing.seq) actions.push_back(a);
        }
        WorldInput wi;
        wi.agent_inputs.push_back(AgentInput{tick.controls, actions});
        while (wi.agent_inputs.size() < w.agents.size()) {
            wi.agent_inputs.push_back(AgentInput{PlayerControls{}, std::vector<AgentAction>{}});
        }
        w = stepWorld(w, wi, map);
    }
    return w;
}

// ---- applySnapshot: the equivalence of a seeded replay with the uninterrupted prediction ------

TEST(OwnReconcileTest, ADiscJumpScenarioFiresAndLifts) {
    DiscJump const d;
    std::optional<AgentAction> const fire = firstFire(d.run);
    ASSERT_TRUE(fire.has_value()) << "test setup: the ego fired its disc";
    bool lifted = false;
    for (int t = tickIndex(fire->tick); t <= k_ticks; ++t) {
        PlayerState const& ego = d.run.held[static_cast<std::size_t>(t)].agents[0];
        if (ego.live.body.velocity.z > 0 * mm / s) lifted = true;
    }
    EXPECT_TRUE(lifted) << "test setup: the disc's blast lifts the ego";
}

TEST(OwnReconcileTest, AnIncompleteApplyOfThePredictedWorldChangesNothingAtEveryTick) {
    DiscJump const d;
    for (int s = 1; s <= k_ticks; ++s) {
        SCOPED_TRACE(s);
        GameClient client = predicted(d.initial, d.input, k_ticks);
        client.applySnapshot(withoutRounds(d.run.held[static_cast<std::size_t>(s)]),
                             /*complete=*/false);
        expectSameWorld(client.state(), d.twin.state());
    }
}

TEST(OwnReconcileTest, ACompleteApplyOfThePredictedWorldGivesTheSameStateAsTheIncompleteApply) {
    DiscJump const d;
    for (int s = 1; s <= k_ticks; ++s) {
        SCOPED_TRACE(s);
        GameClient complete = predicted(d.initial, d.input, k_ticks);
        GameClient incomplete = predicted(d.initial, d.input, k_ticks);
        complete.applySnapshot(d.run.held[static_cast<std::size_t>(s)]);
        incomplete.applySnapshot(withoutRounds(d.run.held[static_cast<std::size_t>(s)]),
                                 /*complete=*/false);
        expectSameWorld(complete.state(), incomplete.state());
        expectSameWorld(complete.state(), d.twin.state());
    }
}

TEST(OwnReconcileTest, AnIncompleteApplyMissingARemoteOrTheEgoChangesNothing) {
    DiscJump const d;
    for (std::uint64_t const missing : {k_other, k_ego}) {
        for (int s = 1; s <= k_ticks; ++s) {
            SCOPED_TRACE(::testing::Message() << "missing " << missing << " at " << s);
            GameClient client = predicted(d.initial, d.input, k_ticks);
            WorldState auth = withoutRounds(d.run.held[static_cast<std::size_t>(s)]);
            dropAgent(auth, missing);
            client.applySnapshot(auth, /*complete=*/false);
            expectSameWorld(client.state(), d.twin.state());
        }
    }
}

// The ego's chaingun kills a shieldless 1-armour remote during the prediction; an incomplete apply
// of any earlier predicted tick replays that kill: the remote is gone, as in the twin.
TEST(OwnReconcileTest, AnIncompleteApplyBeforeAnOwnKillReplaysTheKill) {
    WorldState initial;
    initial.agents.push_back(makeAgent(0.0, 0.0, k_ego));
    PlayerState fragile = makeAgent(6000.0, 0.0, k_other);
    fragile.live.vitals.shield = 0;
    fragile.live.vitals.armor = 1;
    initial.agents.push_back(fragile);
    InputFn const input = [](int t) { return egoInput(t); };
    Prediction run;
    GameClient const twin = predicted(initial, input, k_ticks, &run);
    ASSERT_FALSE(hasAgent(twin.state(), k_other)) << "test setup: the ego kills the remote";
    int kill = 0;
    while (hasAgent(run.held[static_cast<std::size_t>(kill + 1)], k_other)) ++kill;
    ASSERT_GT(kill, 1);
    for (int s = 1; s <= kill; ++s) {
        SCOPED_TRACE(s);
        GameClient client = predicted(initial, input, k_ticks);
        client.applySnapshot(withoutRounds(run.held[static_cast<std::size_t>(s)]),
                             /*complete=*/false);
        EXPECT_FALSE(hasAgent(client.state(), k_other));
        expectSameWorld(client.state(), twin.state());
    }
}

// ---- applySnapshot: actions in flight and applied late under a history seed --------------------

TEST(OwnReconcileTest, AnInFlightActionUnderAnIncompleteSeedHasOneRoundPerId) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_shotgun}) {
        ShotUp const up(w);
        ASSERT_TRUE(hasRound(up.twin.state(), up.fire.first_projectile_id)) << "test setup";
        for (int s = up.fire_tick; s <= k_ticks; ++s) {
            SCOPED_TRACE(s);
            GameClient client = up.client();
            client.applySnapshot(withoutRounds(serverWithout(up.run, up.fire, s)),
                                 /*complete=*/false, up.fire.seq - 1);
            expectNoIdTwice(client.state());
            for (std::uint64_t const id : roundIds(up.twin.state())) {
                EXPECT_EQ(roundCount(client.state(), id), 1U) << id;
            }
        }
    }
}

TEST(OwnReconcileTest, AnAppliedLateActionUnderAnIncompleteSeedHasOneRoundPerId) {
    ShotUp const up;
    for (int applied = up.fire_tick + 1; applied <= k_ticks; applied += 7) {
        for (int s = up.fire_tick; s < applied; s += 3) {
            SCOPED_TRACE(::testing::Message() << "applied " << applied << " S " << s);
            GameClient client = up.client();
            client.applyVerdicts(
                {ActionVerdict{up.fire.seq, VerdictKind::k_applied_late,
                               tickFromNanos(static_cast<std::int64_t>(applied) * k_test_tick_ns),
                               ActionRejectReason::k_gate_closed}});
            client.applySnapshot(withoutRounds(serverWithout(up.run, up.fire, s)),
                                 /*complete=*/false);
            expectNoIdTwice(client.state());
            EXPECT_EQ(roundCount(client.state(), up.fire.first_projectile_id), 1U);
        }
    }
}

TEST(OwnReconcileTest, AnInFlightActionUnderAnIncompleteApplyAtTheNewestTickKeepsItsRounds) {
    ShotUp const up;
    GameClient client = up.client();
    client.applySnapshot(withoutRounds(serverWithout(up.run, up.fire, k_ticks)), /*complete=*/false,
                         up.fire.seq - 1);
    EXPECT_EQ(roundCount(client.state(), up.fire.first_projectile_id), 1U);
    EXPECT_EQ(roundIds(client.state()), roundIds(up.twin.state()));
}

TEST(OwnReconcileTest, AnIncompleteApplyMissingTheEgoWithAnActionInFlightKeepsItsRoundsOnce) {
    ShotUp const up;
    for (int s = up.fire_tick; s <= k_ticks; s += 5) {
        SCOPED_TRACE(s);
        GameClient client = up.client();
        WorldState auth = withoutRounds(up.run.held[static_cast<std::size_t>(s)]);
        dropAgent(auth, k_ego);
        client.applySnapshot(auth, /*complete=*/false, up.fire.seq - 1);
        EXPECT_EQ(roundIds(client.state()), roundIds(up.twin.state()));
    }
}

// ---- applySnapshot: a reconcile that moves the ego never refuses its own logged action ---------

TEST(OwnReconcileTest, AReconcileMovingTheEgoKeepsTheRoundsOfItsLoggedInTimeAction) {
    ShotUp const up;
    struct Shift {
        char const* name;
        std::function<void(PlayerState&)> apply;
    };
    std::vector<Shift> const shifts{
        {"position 3 m",
         [](PlayerState& p) {
             p.live.body.position.x += 3000 * mm;
             p.live.body.prev_position.x += 3000 * mm;
         }},
        {"velocity 30 m/s", [](PlayerState& p) { p.live.body.velocity.x += 30'000 * mm / s; }},
    };
    for (Shift const& shift : shifts) {
        for (bool const complete : {true, false}) {
            SCOPED_TRACE(::testing::Message()
                         << shift.name << (complete ? " complete" : " incomplete"));
            GameClient client = up.client();
            WorldState auth = up.run.held[static_cast<std::size_t>(up.fire_tick - 1)];
            if (!complete) auth = withoutRounds(auth);
            shift.apply(agentIn(auth, k_ego));
            client.applySnapshot(auth, complete);
            EXPECT_EQ(roundCount(client.state(), up.fire.first_projectile_id), 1U);
        }
    }
}

// ---- applySnapshot: a history miss --------------------------------------------------------------

TEST(OwnReconcileTest, AnIncompleteApplyOlderThanTheHistoryKeepsThePreCallRounds) {
    constexpr std::size_t k_capacity = 8;
    ShotUp const up;
    ASSERT_TRUE(hasRound(up.twin.state(), up.fire.first_projectile_id)) << "test setup";
    GameClient client = up.client(k_capacity);
    std::vector<ProjectileState> const before = client.state().projectiles;

    client.applySnapshot(withoutRounds(up.run.held[5]), /*complete=*/false);
    expectSameRounds(client.state().projectiles, before);

    // The miss emptied the history: an incomplete apply of a recent tick misses as well.
    client.applySnapshot(withoutRounds(up.run.held[k_ticks - 2]), /*complete=*/false);
    expectSameRounds(client.state().projectiles, before);

    // A complete apply repopulates it: the next incomplete apply is equivalent to the prediction
    // again.
    client.applySnapshot(up.run.held[k_ticks - 1]);
    client.applySnapshot(withoutRounds(up.run.held[k_ticks]), /*complete=*/false);
    expectSameWorld(client.state(), up.twin.state());
}

// ---- applySnapshot: a flag the ego threw --------------------------------------------------------

WorldState egoCarryingTheFlag() {
    WorldState w;
    w.rules.flag_return_ns = 60'000'000'000 * ns;
    PlayerState ego = makeAgent(0.0, 0.0, k_ego);
    ego.live.arm.item = ArmItem::k_flag;
    ego.live.arm.items_ready = 1;
    w.agents.push_back(ego);
    w.agents.push_back(makeAgent(6000.0, 0.0, k_other));
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand = Vec3Point<ExactLength>{20'000 * mm, 20'000 * mm, 0 * mm};
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = k_ego;
    flag.live.position = ego.live.body.position;
    w.flags = {flag};
    return w;
}

PlayerInputState throwFlag(int t) {
    PlayerInputState in;
    in.controls.aim_target = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 6000 * mm};
    in.intents.throw_held = t >= 5 && t < 45;
    return in;
}

TEST(OwnReconcileTest, AFlagTheEgoThrewKeepsItsRoundAndIsNotCaughtAgainAfterAnIncompleteApply) {
    Prediction run;
    InputFn const input = throwFlag;
    GameClient twin = predicted(egoCarryingTheFlag(), input, 80, &run);
    int thrown = 0;
    while (thrown < 80 &&
           run.held[static_cast<std::size_t>(thrown)].flags[0].live.phase != FlagPhase::k_flying) {
        ++thrown;
    }
    ASSERT_LT(thrown, 80) << "test setup: the ego threw the flag";
    WorldState const& at_throw = run.held[static_cast<std::size_t>(thrown)];
    std::uint64_t const id = flagProjectileId(0, at_throw.flags[0].live.launches);
    ProjectileState const* round = nullptr;
    for (ProjectileState const& p : at_throw.projectiles) {
        if (p.spawn.id == id) round = &p;
    }
    ASSERT_NE(round, nullptr);
    ASSERT_EQ(round->spawn.owner, k_ego) << "test setup";
    int const s = thrown + 2;
    ASSERT_EQ(run.held[static_cast<std::size_t>(s)].flags[0].live.phase, FlagPhase::k_flying);

    GameClient client = predicted(egoCarryingTheFlag(), input, 80);
    client.applySnapshot(withoutRounds(run.held[static_cast<std::size_t>(s)]), /*complete=*/false);
    EXPECT_EQ(roundCount(client.state(), id), 1U);
    for (ProjectileState const& p : client.state().projectiles) {
        if (p.spawn.id != id) continue;
        EXPECT_EQ(p.spawn.owner, k_ego);
        EXPECT_EQ(p.spawn.spawn_timestamp, round->spawn.spawn_timestamp);
    }
    for (int t = 81; t <= 86; ++t) {
        (void)client.predict(input(t));
        (void)twin.predict(input(t));
        EXPECT_EQ(client.state().flags[0].live.phase, twin.state().flags[0].live.phase) << t;
        EXPECT_EQ(client.state().agents[0].live.arm.item, twin.state().agents[0].live.arm.item)
            << t;
    }
}

// ---- applyVerdicts ------------------------------------------------------------------------------

ActionVerdict rejected(std::uint64_t seq) {
    return ActionVerdict{seq, VerdictKind::k_rejected, tickFromNanos(0),
                         ActionRejectReason::k_gate_closed};
}

TEST(OwnReconcileTest, ARejectedRoundLeavesAtOnceAndNoLaterIncompleteApplyBringsItBack) {
    ShotUp const up;
    for (int const s : {up.fire_tick - 3, up.fire_tick, up.fire_tick + 4}) {
        SCOPED_TRACE(s);
        GameClient client = up.client();
        ASSERT_TRUE(hasRound(client.state(), up.fire.first_projectile_id));
        client.applyVerdicts({rejected(up.fire.seq)});
        EXPECT_FALSE(hasRound(client.state(), up.fire.first_projectile_id));
        client.applySnapshot(withoutRounds(up.run.held[static_cast<std::size_t>(s)]),
                             /*complete=*/false);
        EXPECT_FALSE(hasRound(client.state(), up.fire.first_projectile_id));
        (void)client.predict(up.input(k_ticks + 1));
        EXPECT_FALSE(hasRound(client.state(), up.fire.first_projectile_id));
    }
}

TEST(OwnReconcileTest, AVerdictForAnUnknownSeqChangesNothing) {
    ShotUp const up;
    GameClient client = up.client();
    client.applyVerdicts({rejected(up.fire.seq + 10'000)});
    expectSameWorld(client.state(), up.twin.state());
    client.applyVerdicts({ActionVerdict{up.fire.seq + 10'000, VerdictKind::k_applied_late,
                                        up.twin.state().tick, ActionRejectReason::k_gate_closed}});
    expectSameWorld(client.state(), up.twin.state());
}

WorldState egoWithProtector() {
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 0.0, k_ego, suit::SuitType::k_heavy));
    w.agents.push_back(makeAgent(6000.0, 0.0, k_other));
    PlayerState& ego = w.agents[0];
    ego.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_protector;
    ego.spawn.arm_weapon = weapon::WeaponType::k_protector;
    ego.live.arm.item = armItemForWeapon(weapon::WeaponType::k_protector);
    ego.live.arm.items_ready = armCapacity(ego.spawn.suit_type, ego.live.arm.item);
    EXPECT_GT(ego.live.arm.items_ready, 0) << "test setup: the suit carries a protector";
    return w;
}

PlayerInputState placeAhead(int t) {
    PlayerInputState in;
    in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 0 * mm};
    in.intents.throw_held = t >= 5 && t < 35;
    return in;
}

TEST(OwnReconcileTest, ARejectedPlacementsDeployableLeavesAtOnce) {
    Prediction run;
    GameClient client = predicted(egoWithProtector(), placeAhead, k_ticks, &run);
    std::optional<AgentAction> placement;
    for (PredictedTick const& t : run.ticks) {
        for (AgentAction const& a : t.actions) {
            if (a.kind == ActionKind::k_arm_throw) placement = a;
        }
    }
    ASSERT_TRUE(placement.has_value()) << "test setup: the ego placed its protector";
    ASSERT_EQ(client.state().deployables.size(), 1U) << "test setup";
    std::uint64_t const placed = client.state().deployables[0].spawn.id;
    client.applyVerdicts({rejected(placement->seq)});
    EXPECT_TRUE(
        std::ranges::none_of(client.state().deployables,
                             [placed](DeployableState const& d) { return d.spawn.id == placed; }));
}

// ---- endRound --------------------------------------------------------------------------------

TickPoint tickAt(int t) { return tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns); }

TEST(OwnReconcileTest, AnEndedRoundLeavesAtOnceAndNoEarlierSnapshotBringsItBack) {
    ShotUp const up;
    std::uint64_t const id = up.fire.first_projectile_id;
    int const end = up.fire_tick + 5;
    for (bool const complete : {false, true}) {
        SCOPED_TRACE(complete ? "complete" : "incomplete");
        GameClient client = up.client();
        client.endRound(id, tickAt(end));
        EXPECT_FALSE(hasRound(client.state(), id));
        WorldState auth = up.run.held[static_cast<std::size_t>(end - 2)];
        ASSERT_TRUE(hasRound(auth, id)) << "test setup: the snapshot carries the round";
        client.applySnapshot(complete ? auth : withoutRounds(auth), complete);
        EXPECT_FALSE(hasRound(client.state(), id));
        (void)client.predict(up.input(k_ticks + 1));
        EXPECT_FALSE(hasRound(client.state(), id));
    }
}

TEST(OwnReconcileTest, AnEndTickAheadOfThePredictionKeepsTheRoundUntilPredictPassesIt) {
    ShotUp const up;
    std::uint64_t const id = up.fire.first_projectile_id;
    GameClient client = up.client();
    client.endRound(id, tickAt(k_ticks + 2));
    EXPECT_TRUE(hasRound(client.state(), id));
    (void)client.predict(up.input(k_ticks + 1));
    (void)client.predict(up.input(k_ticks + 2));
    EXPECT_TRUE(hasRound(client.state(), id)) << "at the end tick the round still exists";
    (void)client.predict(up.input(k_ticks + 3));
    EXPECT_FALSE(hasRound(client.state(), id));
}

TEST(OwnReconcileTest, ASecondCallKeepsTheEarlierEndTick) {
    ShotUp const up;
    std::uint64_t const id = up.fire.first_projectile_id;
    GameClient client = up.client();
    client.endRound(id, tickAt(k_ticks + 1));
    client.endRound(id, tickAt(k_ticks + 5));
    (void)client.predict(up.input(k_ticks + 1));
    (void)client.predict(up.input(k_ticks + 2));
    EXPECT_FALSE(hasRound(client.state(), id));
}

TEST(OwnReconcileTest, EndingARoundThePredictionAlsoEndedChangesNothing) {
    DiscJump const d;
    std::optional<AgentAction> const fire = firstFire(d.run);
    ASSERT_TRUE(fire.has_value());
    std::uint64_t const id = fire->first_projectile_id;
    int last = tickIndex(fire->tick);
    while (last < k_ticks && hasRound(d.run.held[static_cast<std::size_t>(last + 1)], id)) ++last;
    ASSERT_LT(last, k_ticks) << "test setup: the disc burst during the prediction";
    for (int s = tickIndex(fire->tick); s <= last; ++s) {
        SCOPED_TRACE(s);
        GameClient client = predicted(d.initial, d.input, k_ticks);
        client.endRound(id, tickAt(last));
        expectSameWorld(client.state(), d.twin.state());
        client.applySnapshot(withoutRounds(d.run.held[static_cast<std::size_t>(s)]),
                             /*complete=*/false);
        expectSameWorld(client.state(), d.twin.state());
    }
}

TEST(OwnReconcileTest, ACompleteApplyAtOrAfterTheEndTickForgetsTheEndedRound) {
    ShotUp const up;
    std::uint64_t const id = up.fire.first_projectile_id;
    GameClient client = up.client();
    int const end = up.fire_tick + 3;
    client.endRound(id, tickAt(end));
    client.applySnapshot(up.run.held[static_cast<std::size_t>(end)]);
    // A later complete snapshot that carries a round of that id again keeps it: the id is
    // forgotten.
    client.applySnapshot(up.run.held[k_ticks]);
    EXPECT_TRUE(hasRound(client.state(), id));
    (void)client.predict(up.input(k_ticks + 1));
    EXPECT_TRUE(hasRound(client.state(), id));
}

}  // namespace
}  // namespace unbound
