/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

// GameServer's authored agents -- queueActions' in-time and late paths, its verdicts and
// counters, the weapon grant under authored controls -- and loadoutChanges.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr auto k_w2 = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);

TickPoint nextTick(TickPoint t) { return t + k_physics_tick_ns * ns; }

int ticksBetween(TickPoint from, TickPoint to) {
    return static_cast<int>((to - from).numerical_value_in(ns) / k_physics_tick_ns);
}

PlayerState const* findAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// A client predicting one authored agent: it steps its own copy of the world with the intents
// it is given (other agents idle), records the author's decided actions with fresh seqs, and
// hands the server the controls in time. What it does with the actions is the test's choice.
class Author {
   public:
    Author(GameServer& server, std::uint64_t id)
        : m_server(server), m_id(id), m_predicted(server.state()) {}

    std::vector<AgentAction> predict(PlayerInputState in) {
        in.controls.tick = nextTick(m_predicted.tick);
        WorldInput wi;
        wi.agent_inputs.resize(m_predicted.agents.size());
        for (std::size_t i = 0; i < m_predicted.agents.size(); ++i) {
            if (m_predicted.agents[i].spawn.agent_id == m_id) wi.agent_inputs[i] = AgentInput(in);
        }
        WorldStepEvents events;
        m_predicted = stepWorld(m_predicted, wi, m_server.map(), nullptr, &events);
        std::vector<AgentAction> actions;
        for (AgentActionRecord const& r : events.actions) {
            if (r.agent_id != m_id) continue;
            actions.push_back(r.action);
            actions.back().seq = m_next_seq++;
        }
        m_server.queueControls(m_id, in.controls);
        return actions;
    }

    std::uint64_t mintSeq() { return m_next_seq++; }
    WorldState const& predicted() const { return m_predicted; }

   private:
    GameServer& m_server;
    std::uint64_t m_id;
    WorldState m_predicted;
    std::uint64_t m_next_seq = 1;
};

PlayerState standingAgent(double x_mm) {
    PlayerState p = makeAgent(x_mm, 0.0);
    p.live.body.grounded = true;
    p.spawn.loadout.weapons[k_w2] = WeaponType::k_disc_launcher_s;
    p.live.slots.current = k_w2;
    return p;
}

PlayerInputState fireInput() {
    PlayerInputState in;
    in.intents.fire_pressed = true;
    in.controls.fire_held = true;
    in.controls.aim_target = Vec3Point<ExactLength>{500 * mm, 0 * mm, 8000 * mm};
    return in;
}

bool hasRound(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return true;
    }
    return false;
}

std::optional<AgentAction> firstOfKind(std::vector<AgentAction> const& actions, ActionKind kind) {
    for (AgentAction const& a : actions) {
        if (a.kind == kind) return a;
    }
    return std::nullopt;
}

struct Rig {
    GameServer server{flatFloor(), Slice{}, k_server_history_capacity};
    std::uint64_t shooter = 0;
    std::uint64_t other = 0;
    Rig() {
        shooter = server.addAgent(standingAgent(-2000.0));
        other = server.addAgent(standingAgent(2000.0));
        server.setAuthored(shooter);
        server.setAuthored(other);
    }
};

// The client predicts `lead` idle ticks, then a shot, while the server keeps up with the
// controls; returns the shot (not yet queued) and leaves the server at the shot's tick - 1.
AgentAction predictShotAfter(Rig& rig, Author& author, int lead) {
    for (int t = 0; t < lead; ++t) {
        EXPECT_TRUE(author.predict(PlayerInputState{}).empty());
        rig.server.tick();
    }
    std::optional<AgentAction> const shot =
        firstOfKind(author.predict(fireInput()), ActionKind::k_fire);
    EXPECT_TRUE(shot.has_value());
    return shot.value_or(AgentAction{});
}

TEST(AuthoredActionsTest, AFutureActionAppliesAtItsTickWithoutAVerdict) {
    Rig rig;
    Author author(rig.server, rig.shooter);
    AgentAction const shot = predictShotAfter(rig, author, 2);
    for (int t = 0; t < 3; ++t) (void)author.predict(PlayerInputState{});
    rig.server.queueActions(rig.shooter, {shot});

    while (nextTick(rig.server.state().tick) < shot.tick) {
        rig.server.tick();
        EXPECT_FALSE(hasRound(rig.server.state(), shot.first_projectile_id));
    }
    rig.server.tick();
    EXPECT_EQ(rig.server.state().tick, shot.tick);
    EXPECT_TRUE(hasRound(rig.server.state(), shot.first_projectile_id));
    EXPECT_TRUE(rig.server.takeActionVerdicts().empty());
    EXPECT_EQ(rig.server.lateActionsApplied(), 0);
    EXPECT_EQ(rig.server.actionsRejected(), 0);
}

TEST(AuthoredActionsTest, ALateActionWithinTheWindowIsAppliedNextTickWithAnAppliedLateVerdict) {
    for (int const lateness : {0, k_action_late_window_ticks - 1}) {
        Rig rig;
        Author author(rig.server, rig.shooter);
        AgentAction const shot = predictShotAfter(rig, author, 2);
        // The server produces the shot's tick and `lateness` more before the action arrives.
        for (int t = 0; t <= lateness; ++t) {
            (void)author.predict(PlayerInputState{});
            rig.server.tick();
        }
        ASSERT_EQ(ticksBetween(shot.tick, rig.server.state().tick), lateness);
        EXPECT_FALSE(hasRound(rig.server.state(), shot.first_projectile_id));

        rig.server.queueActions(rig.shooter, {shot});
        std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
            rig.server.takeActionVerdicts();
        ASSERT_EQ(verdicts.size(), 1U) << "lateness " << lateness;
        EXPECT_EQ(verdicts[0].first, rig.shooter);
        EXPECT_EQ(verdicts[0].second.seq, shot.seq);
        EXPECT_EQ(verdicts[0].second.kind, VerdictKind::k_applied_late);
        TickPoint const next = nextTick(rig.server.state().tick);
        EXPECT_EQ(verdicts[0].second.applied_at, next);
        EXPECT_EQ(rig.server.lateActionsApplied(), 1);

        rig.server.tick();
        EXPECT_TRUE(hasRound(rig.server.state(), shot.first_projectile_id))
            << "lateness " << lateness;
        EXPECT_TRUE(rig.server.takeActionVerdicts().empty());
        EXPECT_EQ(rig.server.actionsRejected(), 0);
    }
}

TEST(AuthoredActionsTest, AnActionAtTheLateWindowIsRejectedTooLate) {
    Rig rig;
    Author author(rig.server, rig.shooter);
    AgentAction const shot = predictShotAfter(rig, author, 2);
    for (int t = 0; t <= k_action_late_window_ticks; ++t) {
        (void)author.predict(PlayerInputState{});
        rig.server.tick();
    }
    ASSERT_EQ(ticksBetween(shot.tick, rig.server.state().tick), k_action_late_window_ticks);

    rig.server.queueActions(rig.shooter, {shot});
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
        rig.server.takeActionVerdicts();
    ASSERT_EQ(verdicts.size(), 1U);
    EXPECT_EQ(verdicts[0].first, rig.shooter);
    EXPECT_EQ(verdicts[0].second.seq, shot.seq);
    EXPECT_EQ(verdicts[0].second.kind, VerdictKind::k_rejected);
    EXPECT_EQ(verdicts[0].second.reason, ActionRejectReason::k_too_late);
    EXPECT_EQ(rig.server.actionsRejected(), 1);
    EXPECT_EQ(rig.server.lateActionsApplied(), 0);
    rig.server.tick();
    EXPECT_FALSE(hasRound(rig.server.state(), shot.first_projectile_id));
}

// A hand weapon without spin-up whose fire cooldown spans more than two ticks and ends well
// inside the late window, read from the table.
std::optional<WeaponType> shortCooldownWeapon() {
    for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
        auto const w = static_cast<WeaponType>(i);
        if (weapon::describe(w).firing.pellets == 0 ||
            weapon::projectile(w) == weapon::ProjectileType::k_none || weapon::isArmItemWeapon(w) ||
            magazineRounds(w) > 0 || weaponSpinup(w) > 0 * ns) {
            continue;
        }
        std::int64_t const ticks =
            weapon::describe(w).cooldown.numerical_value_in(ns) / k_physics_tick_ns;
        if (ticks > 2 && ticks < k_action_late_window_ticks - 4) return w;
    }
    return std::nullopt;
}

TEST(AuthoredActionsTest, ALateActionWhoseGateWasClosedAtItsTickIsRejectedEvenIfOpenNow) {
    std::optional<WeaponType> const w = shortCooldownWeapon();
    if (!w.has_value()) GTEST_SKIP() << "no weapon with a cooldown inside the late window";
    Rig rig;
    rig.server.resetAgent(rig.shooter, [&] {
        PlayerState p = standingAgent(-2000.0);
        p.spawn.agent_id = rig.shooter;
        p.spawn.loadout.weapons[k_w2] = *w;
        return p;
    }());
    Author author(rig.server, rig.shooter);
    AgentAction const first = predictShotAfter(rig, author, 1);
    rig.server.queueActions(rig.shooter, {first});
    rig.server.tick();  // the first shot, in time
    ASSERT_TRUE(hasRound(rig.server.state(), first.first_projectile_id));

    // A second shot claimed for the very next tick, while the first one's cooldown still ran.
    AgentAction second = first;
    second.tick = nextTick(first.tick);
    second.seq = author.mintSeq();
    second.first_projectile_id = first.first_projectile_id + 1;
    int const cooldown_ticks =
        static_cast<int>(weapon::describe(*w).cooldown.numerical_value_in(ns) / k_physics_tick_ns);
    for (int t = 0; t < cooldown_ticks + 2; ++t) {
        (void)author.predict(PlayerInputState{});
        rig.server.tick();
    }
    ASSERT_LT(ticksBetween(second.tick, rig.server.state().tick), k_action_late_window_ticks);
    PlayerState const* now = findAgent(rig.server.state(), rig.shooter);
    ASSERT_NE(now, nullptr);
    ASSERT_LE(now->live.slots.cooldown_remaining[k_w2], 0 * ns) << "the gate is open now";

    std::int64_t const rejected_before = rig.server.actionsRejected();
    rig.server.queueActions(rig.shooter, {second});
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
        rig.server.takeActionVerdicts();
    ASSERT_EQ(verdicts.size(), 1U);
    EXPECT_EQ(verdicts[0].second.kind, VerdictKind::k_rejected);
    EXPECT_EQ(verdicts[0].second.reason, ActionRejectReason::k_gate_closed);
    EXPECT_EQ(rig.server.actionsRejected(), rejected_before + 1);
    rig.server.tick();
    EXPECT_FALSE(hasRound(rig.server.state(), second.first_projectile_id));
}

TEST(AuthoredActionsTest, ALateJumpOpenAtItsTickIsAppliedAfterTheAuthorLeftTheGround) {
    Rig rig;
    Author author(rig.server, rig.shooter);
    (void)author.predict(PlayerInputState{});
    rig.server.tick();
    PlayerInputState jump;
    jump.intents.jump_pressed = true;
    std::optional<AgentAction> const hop = firstOfKind(author.predict(jump), ActionKind::k_jump);
    ASSERT_TRUE(hop.has_value());
    // The server steps the jump tick without the jump; the author then jets up on its controls.
    PlayerInputState jet;
    jet.controls.jet_held = true;
    jet.controls.thrust_z = 1;
    rig.server.tick();
    for (int t = 0; t < 6; ++t) {
        (void)author.predict(jet);
        rig.server.tick();
    }
    PlayerState const* airborne = findAgent(rig.server.state(), rig.shooter);
    ASSERT_NE(airborne, nullptr);
    // Every tick so far is a coast of `other` alone, which never sends controls: the author's
    // controls all applied on time.
    ASSERT_EQ(rig.server.lateControlsDropped(),
              toNanos(rig.server.state().tick) / k_physics_tick_ns);
    ASSERT_FALSE(airborne->live.body.grounded) << "test setup: the author has left the ground";
    ASSERT_EQ(airborne->live.body.jump_cooldown_remaining, 0 * ns);

    rig.server.queueActions(rig.shooter, {*hop});
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
        rig.server.takeActionVerdicts();
    ASSERT_EQ(verdicts.size(), 1U);
    EXPECT_EQ(verdicts[0].second.kind, VerdictKind::k_applied_late);
    rig.server.tick();
    PlayerState const* after = findAgent(rig.server.state(), rig.shooter);
    ASSERT_NE(after, nullptr);
    EXPECT_GT(after->live.body.jump_cooldown_remaining, 0 * ns) << "the jump was performed";
}

TEST(AuthoredActionsTest, AnAuthorWithoutABodyGetsNoBodyVerdicts) {
    Rig rig;
    Author author(rig.server, rig.shooter);
    AgentAction const shot = predictShotAfter(rig, author, 1);
    ASSERT_TRUE(rig.server.killAgent(rig.shooter));
    rig.server.tick();
    ASSERT_EQ(findAgent(rig.server.state(), rig.shooter), nullptr);
    (void)rig.server.takeActionVerdicts();

    AgentAction future = shot;
    future.tick = nextTick(nextTick(rig.server.state().tick));
    future.seq = author.mintSeq();
    rig.server.queueActions(rig.shooter, {future});
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
        rig.server.takeActionVerdicts();
    ASSERT_EQ(verdicts.size(), 1U);
    EXPECT_EQ(verdicts[0].first, rig.shooter);
    EXPECT_EQ(verdicts[0].second.seq, future.seq);
    EXPECT_EQ(verdicts[0].second.kind, VerdictKind::k_rejected);
    EXPECT_EQ(verdicts[0].second.reason, ActionRejectReason::k_no_body);
}

// A tick past the lead bound is refused k_gate_closed and one at the far end of the int64 range
// k_too_late, each with one verdict per action and nothing queued (no arithmetic overflows).
TEST(AuthoredActionsTest, ActionTicksOutsideTheAcceptedRangeAreRefusedAndNotQueued) {
    Rig rig;
    Author author(rig.server, rig.shooter);
    AgentAction const shot = predictShotAfter(rig, author, 1);
    struct Case {
        std::int64_t tick_ns;
        ActionRejectReason reason;
    };
    std::int64_t const world_ns = toNanos(rig.server.state().tick);
    for (Case const c :
         {Case{world_ns + (k_max_authored_lead_ticks + 1) * k_physics_tick_ns,
               ActionRejectReason::k_gate_closed},
          Case{std::numeric_limits<std::int64_t>::max(), ActionRejectReason::k_gate_closed},
          Case{std::numeric_limits<std::int64_t>::min() + 1, ActionRejectReason::k_too_late}}) {
        AgentAction hostile = shot;
        hostile.tick = tickFromNanos(c.tick_ns);
        hostile.seq = author.mintSeq();
        rig.server.queueActions(rig.shooter, {hostile});
        std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
            rig.server.takeActionVerdicts();
        ASSERT_EQ(verdicts.size(), 1U);
        EXPECT_EQ(verdicts[0].second.seq, hostile.seq);
        EXPECT_EQ(verdicts[0].second.kind, VerdictKind::k_rejected);
        EXPECT_EQ(verdicts[0].second.reason, c.reason);
    }
    // Nothing waits for those ticks: later ticks produce no verdict for them.
    for (int t = 0; t < k_max_authored_lead_ticks + 2; ++t) rig.server.tick();
    EXPECT_TRUE(rig.server.takeActionVerdicts().empty());
}

// Lists for one action tick are taken up to k_max_authored_actions_per_tick actions in total;
// a list that would pass it is refused k_gate_closed whole, for a future tick and a late one.
TEST(AuthoredActionsTest, ActionsPerAgentAndTickAreCapped) {
    Rig rig;
    Author author(rig.server, rig.shooter);
    AgentAction const shot = predictShotAfter(rig, author, 1);
    auto const list_of = [&](std::size_t count) {
        std::vector<AgentAction> list;
        for (std::size_t i = 0; i < count; ++i) {
            list.push_back(shot);
            list.back().seq = author.mintSeq();
        }
        return list;
    };
    auto const expect_capped = [&](std::vector<AgentAction> const& list) {
        std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
            rig.server.takeActionVerdicts();
        ASSERT_EQ(verdicts.size(), list.size());
        for (std::size_t i = 0; i < list.size(); ++i) {
            EXPECT_EQ(verdicts[i].second.seq, list[i].seq);
            EXPECT_EQ(verdicts[i].second.kind, VerdictKind::k_rejected);
            EXPECT_EQ(verdicts[i].second.reason, ActionRejectReason::k_gate_closed);
        }
    };
    // Future: the lists up to the cap wait silently; the one past it is refused.
    rig.server.queueActions(rig.shooter, list_of(k_max_authored_actions_per_tick - 1));
    rig.server.queueActions(rig.shooter, list_of(1));
    EXPECT_TRUE(rig.server.takeActionVerdicts().empty());
    std::vector<AgentAction> const over = list_of(2);
    rig.server.queueActions(rig.shooter, over);
    expect_capped(over);

    // Late: a lone copy of the shot would be applied late, but the full tick refuses it.
    Rig late_rig;
    Author late_author(late_rig.server, late_rig.shooter);
    AgentAction const late_shot = predictShotAfter(late_rig, late_author, 1);
    late_rig.server.tick();
    late_rig.server.tick();
    std::vector<AgentAction> filler(k_max_authored_actions_per_tick, late_shot);
    for (AgentAction& action : filler) action.seq = late_author.mintSeq();
    late_rig.server.queueActions(late_rig.shooter, filler);
    (void)late_rig.server.takeActionVerdicts();
    AgentAction lone = late_shot;
    lone.seq = late_author.mintSeq();
    late_rig.server.queueActions(late_rig.shooter, {lone});
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const late_verdicts =
        late_rig.server.takeActionVerdicts();
    ASSERT_EQ(late_verdicts.size(), 1U);
    EXPECT_EQ(late_verdicts[0].second.kind, VerdictKind::k_rejected);
    EXPECT_EQ(late_verdicts[0].second.reason, ActionRejectReason::k_gate_closed);
}

// Controls tagged past the lead bound are dropped, never applied.
TEST(AuthoredControlsTest, ControlsTaggedPastTheLeadBoundAreDropped) {
    Rig rig;
    PlayerControls far;
    far.laser_held = true;
    far.tick = tickFromNanos(toNanos(rig.server.state().tick) +
                             (k_max_authored_lead_ticks + 1) * k_physics_tick_ns);
    rig.server.queueControls(rig.shooter, far);
    for (int t = 0; t < k_max_authored_lead_ticks + 1; ++t) rig.server.tick();
    PlayerState const* agent = findAgent(rig.server.state(), rig.shooter);
    ASSERT_NE(agent, nullptr);
    EXPECT_FALSE(agent->live.look.laser_on);
}

TEST(AuthoredActionsTest, EachVerdictNamesTheAgentWhoseActionItJudged) {
    Rig rig;
    Author shooter(rig.server, rig.shooter);
    Author other(rig.server, rig.other);
    for (int t = 0; t < 2; ++t) {
        (void)shooter.predict(PlayerInputState{});
        (void)other.predict(PlayerInputState{});
        rig.server.tick();
    }
    std::optional<AgentAction> const a =
        firstOfKind(shooter.predict(fireInput()), ActionKind::k_fire);
    std::optional<AgentAction> const b =
        firstOfKind(other.predict(fireInput()), ActionKind::k_fire);
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    for (int t = 0; t < 3; ++t) {
        (void)shooter.predict(PlayerInputState{});
        (void)other.predict(PlayerInputState{});
        rig.server.tick();
    }
    // Both late: the shooter's in the window, the other's one past it (a different verdict).
    rig.server.queueActions(rig.shooter, {*a});
    for (int t = 0; t < k_action_late_window_ticks; ++t) {
        (void)shooter.predict(PlayerInputState{});
        (void)other.predict(PlayerInputState{});
        rig.server.tick();
    }
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const first =
        rig.server.takeActionVerdicts();
    ASSERT_EQ(first.size(), 1U);
    EXPECT_EQ(first[0].first, rig.shooter);
    EXPECT_EQ(first[0].second.kind, VerdictKind::k_applied_late);

    rig.server.queueActions(rig.other, {*b});
    std::vector<std::pair<std::uint64_t, ActionVerdict>> const second =
        rig.server.takeActionVerdicts();
    ASSERT_EQ(second.size(), 1U);
    EXPECT_EQ(second[0].first, rig.other);
    EXPECT_EQ(second[0].second.reason, ActionRejectReason::k_too_late);
}

// --- The weapon grant under authored controls ---

TEST(AuthoredActionsTest, AGrantedSlotHoldsAcrossTheAuthorsNextControls) {
    Rig rig;
    Author author(rig.server, rig.shooter);
    std::array<WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
    weapons[1] = WeaponType::k_ball_launcher;
    weapons[2] = WeaponType::k_chaingun_s;
    weapons[3] = WeaponType::k_none;
    weapons[4] = WeaponType::k_none;
    weapons[5] = WeaponType::k_none;
    ASSERT_TRUE(rig.server.setAgentWeapons(rig.shooter, weapons, 1));
    PlayerInputState moving;
    moving.controls.move_right = true;
    for (int t = 0; t < 3; ++t) {
        (void)author.predict(moving);
        rig.server.tick();
        PlayerState const* a = findAgent(rig.server.state(), rig.shooter);
        ASSERT_NE(a, nullptr);
        EXPECT_EQ(a->live.slots.current, 1) << "tick " << t;
    }
}

// --- loadoutChanges ---

std::size_t rowsFor(GameServer const& server, std::uint64_t id) {
    std::size_t n = 0;
    for (AgentLoadoutEntryData const& row : server.loadoutChanges()) n += row.agent_id == id;
    return n;
}

AgentLoadout loadoutOf(GameServer const& server, std::uint64_t id) {
    for (AgentLoadoutEntryData const& row : server.loadoutChanges()) {
        if (row.agent_id == id) return row.loadout;
    }
    return AgentLoadout{};
}

TEST(LoadoutChangesTest, AnAddedAgentIsListedOnceOnTheNextTickThenNoMore) {
    GameServer server(flatFloor(), Slice{}, 16);
    PlayerState const p = standingAgent(0.0);
    std::uint64_t const id = server.addAgent(p);
    server.tick();
    EXPECT_EQ(rowsFor(server, id), 1U);
    EXPECT_EQ(loadoutOf(server, id).weapons, p.spawn.loadout.weapons);
    server.tick();
    EXPECT_TRUE(server.loadoutChanges().empty());
}

TEST(LoadoutChangesTest, AResetListsTheNewLoadout) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(standingAgent(0.0));
    server.tick();
    server.tick();
    ASSERT_TRUE(server.loadoutChanges().empty());
    PlayerState respawn = standingAgent(0.0);
    respawn.spawn.agent_id = id;
    respawn.spawn.loadout.weapons[k_w2] = WeaponType::k_shotgun;
    server.resetAgent(id, respawn);
    server.tick();
    EXPECT_EQ(rowsFor(server, id), 1U);
    EXPECT_EQ(loadoutOf(server, id).weapons, respawn.spawn.loadout.weapons);
}

TEST(LoadoutChangesTest, TwoGrantsBeforeOneTickListOneRowWithTheLatest) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(standingAgent(0.0));
    server.tick();
    server.tick();
    ASSERT_TRUE(server.loadoutChanges().empty());
    std::array<WeaponType, k_inventory_slot_count> first = k_all_melee_weapons;
    first[1] = WeaponType::k_ball_launcher;
    for (std::size_t s = 2; s < k_inventory_slot_count; ++s) first[s] = WeaponType::k_none;
    std::array<WeaponType, k_inventory_slot_count> second = first;
    second[2] = WeaponType::k_chaingun_s;
    ASSERT_TRUE(server.setAgentWeapons(id, first, 1));
    ASSERT_TRUE(server.setAgentWeapons(id, second, 2));
    server.tick();
    EXPECT_EQ(rowsFor(server, id), 1U);
    EXPECT_EQ(loadoutOf(server, id).weapons, second);
    server.tick();
    EXPECT_TRUE(server.loadoutChanges().empty());
}

// An authored agent's look.laser_on follows its applied controls' laser_held,
// and a tick with no controls queued coasts on the last applied ones, laser included.
TEST(AuthoredControlsTest, LaserOnFollowsTheControlsAndCoastsAcrossAMissingTick) {
    Rig rig;
    PlayerControls on;
    on.laser_held = true;
    on.tick = nextTick(rig.server.state().tick);
    rig.server.queueControls(rig.shooter, on);
    rig.server.tick();
    ASSERT_NE(findAgent(rig.server.state(), rig.shooter), nullptr);
    EXPECT_TRUE(findAgent(rig.server.state(), rig.shooter)->live.look.laser_on);
    EXPECT_FALSE(findAgent(rig.server.state(), rig.other)->live.look.laser_on);

    // Nothing queued for this tick: the last applied controls coast.
    rig.server.tick();
    EXPECT_TRUE(findAgent(rig.server.state(), rig.shooter)->live.look.laser_on);

    PlayerControls off;
    off.tick = nextTick(rig.server.state().tick);
    rig.server.queueControls(rig.shooter, off);
    rig.server.tick();
    EXPECT_FALSE(findAgent(rig.server.state(), rig.shooter)->live.look.laser_on);
}

}  // namespace
}  // namespace unbound
