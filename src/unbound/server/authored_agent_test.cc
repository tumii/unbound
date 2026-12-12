/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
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
    GameServer server;
    std::uint64_t shooter = 0;
    std::uint64_t other = 0;
    explicit Rig(GameMap map = flatFloor())
        : server(std::move(map), Slice{}, k_server_history_capacity) {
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

// --- late judgement against the history ---

auto poolsOf(WorldState const& w, std::uint64_t id) {
    PlayerState const* a = findAgent(w, id);
    EXPECT_NE(a, nullptr);
    return a == nullptr ? 0 : a->live.vitals.armor + a->live.vitals.shield;
}

// A shot straight at `other` standing at +2 m (chest high, so a round that misses flies on far
// past it instead of bursting at its feet).
PlayerInputState aimedFireInput() {
    PlayerInputState in = fireInput();
    in.controls.aim_target = Vec3Point<ExactLength>{2000 * mm, 0 * mm, 1200 * mm};
    return in;
}

// Moves `id` by `offset` in place, keeping everything else of its body.
void displace(GameServer& server, std::uint64_t id, Vec3<ExactLength> offset) {
    PlayerState const* now = findAgent(server.state(), id);
    ASSERT_NE(now, nullptr);
    PlayerState p = *now;
    p.live.body.position = p.live.body.position + offset;
    p.live.body.prev_position = p.live.body.position;
    ASSERT_TRUE(server.resetAgent(id, p));
}

enum class Delivery : std::uint8_t { k_in_time, k_late, k_never };

struct LateRun {
    WorldState at_action;     // the server at T, the action's own tick
    WorldState before_apply;  // the server at T + L, before the late action arrives
    WorldState applied;       // the server at T + L + 1, the late action's applied tick
    std::vector<std::pair<std::uint64_t, ActionVerdict>> verdicts;
};

// The shooter predicts two idle ticks, then `input` at T; the server gets the resulting action
// as `delivery` says (late: after producing T + L). Before the arrival `before_arrival` runs
// on the server (on every delivery, so twins stay comparable).
template <typename Hook>
LateRun runLate(Rig& rig, PlayerInputState input, ActionKind kind, Delivery delivery, int lateness,
                Hook before_arrival) {
    Author author(rig.server, rig.shooter);
    for (int t = 0; t < 2; ++t) {
        (void)author.predict(PlayerInputState{});
        rig.server.tick();
    }
    std::optional<AgentAction> const action = firstOfKind(author.predict(input), kind);
    EXPECT_TRUE(action.has_value());
    if (!action.has_value()) return {};
    if (delivery == Delivery::k_in_time) rig.server.queueActions(rig.shooter, {*action});
    LateRun out;
    for (int t = 0; t <= lateness; ++t) {
        if (t > 0) (void)author.predict(PlayerInputState{});
        rig.server.tick();
        if (t == 0) out.at_action = rig.server.state();
    }
    EXPECT_EQ(ticksBetween(action->tick, rig.server.state().tick), lateness);
    out.before_apply = rig.server.state();
    before_arrival(rig.server);
    if (delivery == Delivery::k_late) rig.server.queueActions(rig.shooter, {*action});
    out.verdicts = rig.server.takeActionVerdicts();
    (void)author.predict(PlayerInputState{});
    rig.server.tick();
    out.applied = rig.server.state();
    return out;
}

void noHook(GameServer& /*server*/) {}

TEST(LateJudgementTest, ALateJumpEndsNearTheInTimeJumpsPosition) {
    PlayerInputState jump;
    jump.intents.jump_pressed = true;
    for (int const lateness : {3, 10}) {
        Rig in_time_rig;
        Rig late_rig;
        LateRun const in_time =
            runLate(in_time_rig, jump, ActionKind::k_jump, Delivery::k_in_time, lateness, noHook);
        LateRun const late =
            runLate(late_rig, jump, ActionKind::k_jump, Delivery::k_late, lateness, noHook);
        ASSERT_EQ(late.verdicts.size(), 1U) << "lateness " << lateness;
        EXPECT_EQ(late.verdicts[0].second.kind, VerdictKind::k_applied_late);

        // The in-time jump's velocity gain at its own tick, against the twin that has not jumped.
        PlayerState const* a_in = findAgent(in_time.at_action, in_time_rig.shooter);
        PlayerState const* a_late = findAgent(late.at_action, late_rig.shooter);
        ASSERT_NE(a_in, nullptr);
        ASSERT_NE(a_late, nullptr);
        Vec3<Speed> const dv(a_in->live.body.velocity - a_late->live.body.velocity);
        ASSERT_GT(magnitude(dv), 0.0 * m / s) << "test setup: the in-time jump moved the author";

        PlayerState const* p_in = findAgent(in_time.applied, in_time_rig.shooter);
        PlayerState const* p_late = findAgent(late.applied, late_rig.shooter);
        ASSERT_NE(p_in, nullptr);
        ASSERT_NE(p_late, nullptr);
        Length const off =
            magnitude(Vec3<Length>(p_late->live.body.position - p_in->live.body.position));
        Length const bound =
            Length(0.1 * magnitude(dv) * (lateness * k_physics_tick_ns * ns)) + Length(5.0 * mm);
        EXPECT_LE(off, bound) << "lateness " << lateness;
    }
}

TEST(LateJudgementTest, ALateShotHitsATargetThatStoodOnItsLineAtTheCatchUpTicks) {
    int const lateness = k_action_late_window_ticks - 1;
    // Once the shot is in the past the target rises 5 m, far off the round's line: the live
    // target stands where no round flies, the history's target where the round flew.
    auto const lift = [](std::uint64_t id) {
        return [id](GameServer& server) {
            displace(server, id, Vec3<ExactLength>{0 * mm, 0 * mm, 5000 * mm});
        };
    };
    Rig in_time_rig;
    Rig late_rig;
    Rig never_rig;
    LateRun const in_time = runLate(in_time_rig, aimedFireInput(), ActionKind::k_fire,
                                    Delivery::k_in_time, lateness, lift(in_time_rig.other));
    LateRun const late = runLate(late_rig, aimedFireInput(), ActionKind::k_fire, Delivery::k_late,
                                 lateness, lift(late_rig.other));
    LateRun const never = runLate(never_rig, aimedFireInput(), ActionKind::k_fire,
                                  Delivery::k_never, lateness, lift(never_rig.other));
    ASSERT_LT(poolsOf(in_time.before_apply, in_time_rig.other),
              poolsOf(never.before_apply, never_rig.other))
        << "test setup: the in-time round reaches the target within the late window";
    ASSERT_EQ(late.verdicts.size(), 1U);
    EXPECT_EQ(late.verdicts[0].second.kind, VerdictKind::k_applied_late);

    EXPECT_LT(poolsOf(late.applied, late_rig.other), poolsOf(never.applied, never_rig.other));
    EXPECT_LT(poolsOf(in_time.applied, in_time_rig.other), poolsOf(never.applied, never_rig.other));
}

TEST(LateJudgementTest, ALateShotDoesNotJudgeAnAgentAbsentFromTheHistorysWorlds) {
    int const lateness = k_action_late_window_ticks - 1;
    // The target is gone while the round flies its catch-up and stands on the line again (a new
    // body) when the shot arrives: no history world holds it, so no catch-up step hits it.
    std::uint64_t late_target = 0;
    std::uint64_t never_target = 0;
    auto const returns = [](std::uint64_t* out) {
        return [out](GameServer& server) { *out = server.addAgent(standingAgent(2000.0)); };
    };
    Rig late_rig;
    late_rig.server.removeAgent(late_rig.other);
    Rig never_rig;
    never_rig.server.removeAgent(never_rig.other);
    LateRun const late = runLate(late_rig, aimedFireInput(), ActionKind::k_fire, Delivery::k_late,
                                 lateness, returns(&late_target));
    LateRun const never = runLate(never_rig, aimedFireInput(), ActionKind::k_fire,
                                  Delivery::k_never, lateness, returns(&never_target));
    ASSERT_EQ(late.verdicts.size(), 1U);
    EXPECT_EQ(late.verdicts[0].second.kind, VerdictKind::k_applied_late);
    EXPECT_EQ(poolsOf(late.applied, late_target), poolsOf(never.applied, never_target));
}

TEST(LateJudgementTest, ALateShotAfterAResetWorldStillApplies) {
    Rig rig;
    rig.server.tick();
    rig.server.resetWorld(flatFloor(), rig.server.state());
    rig.server.setAuthored(rig.shooter);
    rig.server.setAuthored(rig.other);
    int const lateness = 3;
    LateRun const late =
        runLate(rig, fireInput(), ActionKind::k_fire, Delivery::k_late, lateness, noHook);
    ASSERT_EQ(late.verdicts.size(), 1U);
    EXPECT_EQ(late.verdicts[0].second.kind, VerdictKind::k_applied_late);
    PlayerState const* shooter = findAgent(late.applied, rig.shooter);
    ASSERT_NE(shooter, nullptr);
    bool any_round = false;
    for (ProjectileState const& p : late.applied.projectiles)
        any_round |= p.spawn.owner == rig.shooter;
    EXPECT_TRUE(any_round);
}

TEST(LateJudgementTest, ALateRoundStartsWhereTheInTimeRoundStartedAfterTheAuthorPassedAWall) {
    int const lateness = 3;
    // The shooter stands before the wall's face, shoots up and away from it, and is then moved
    // past the wall before the shot arrives.
    auto const setup = [](Rig& rig) {
        PlayerState p = standingAgent(k_fixture_wall_face_x_mm - 1000.0);
        p.spawn.agent_id = rig.shooter;
        ASSERT_TRUE(rig.server.resetAgent(rig.shooter, p));
    };
    auto const pass_wall = [](std::uint64_t id) {
        return [id](GameServer& server) {
            displace(server, id, Vec3<ExactLength>{4000 * mm, 0 * mm, 0 * mm});
        };
    };
    Rig in_time_rig(flatFloorWithWall());
    Rig late_rig(flatFloorWithWall());
    setup(in_time_rig);
    setup(late_rig);
    LateRun const in_time = runLate(in_time_rig, fireInput(), ActionKind::k_fire,
                                    Delivery::k_in_time, lateness, pass_wall(in_time_rig.shooter));
    LateRun const late = runLate(late_rig, fireInput(), ActionKind::k_fire, Delivery::k_late,
                                 lateness, pass_wall(late_rig.shooter));
    ASSERT_EQ(late.verdicts.size(), 1U);
    EXPECT_EQ(late.verdicts[0].second.kind, VerdictKind::k_applied_late);
    PlayerState const* moved = findAgent(late.applied, late_rig.shooter);
    ASSERT_NE(moved, nullptr);
    ASSERT_GT(moved->live.body.position.x, k_fixture_wall_face_x_mm * mm + 2000 * mm)
        << "test setup: the shooter stands past the wall";

    ProjectileState const* in_round = nullptr;
    ProjectileState const* late_round = nullptr;
    for (ProjectileState const& p : in_time.applied.projectiles) {
        if (p.spawn.owner == in_time_rig.shooter) in_round = &p;
    }
    for (ProjectileState const& p : late.applied.projectiles) {
        if (p.spawn.owner == late_rig.shooter) late_round = &p;
    }
    ASSERT_NE(in_round, nullptr);
    ASSERT_NE(late_round, nullptr);
    EXPECT_EQ(late_round->live.position.x, in_round->live.position.x);
    EXPECT_EQ(late_round->live.position.y, in_round->live.position.y);
    EXPECT_EQ(late_round->live.position.z, in_round->live.position.z);
}

// --- blindWindowTicks and the blind window W queueActions takes (game_server.hpp) ---

TickPoint ticksAfter(TickPoint t, std::int64_t n) { return t + n * k_physics_tick_ns * ns; }

TEST(BlindWindowTicksTest, NothingAckedIsTheCap) {
    for (std::int64_t const t : {std::int64_t{0}, std::int64_t{1000}, std::int64_t{-5}}) {
        EXPECT_EQ(blindWindowTicks(ticksAfter(tickFromNanos(0), t), std::nullopt),
                  k_action_blind_window_cap_ticks);
    }
}

TEST(BlindWindowTicksTest, AnActionAtOrBeforeItsAckHasNoBlindWindow) {
    TickPoint const ack = ticksAfter(tickFromNanos(0), 100);
    EXPECT_EQ(blindWindowTicks(ack, ack), 0);
    EXPECT_EQ(blindWindowTicks(ticksAfter(ack, -1), ack), 0);
    EXPECT_EQ(blindWindowTicks(ticksAfter(ack, -1000), ack), 0);
}

TEST(BlindWindowTicksTest, CountsWholeTicksAfterTheAckUpToTheCap) {
    TickPoint const ack = ticksAfter(tickFromNanos(0), 100);
    for (std::int64_t const n : {std::int64_t{1}, std::int64_t{5}}) {
        EXPECT_EQ(blindWindowTicks(ticksAfter(ack, n), ack), n);
    }
    EXPECT_EQ(blindWindowTicks(ticksAfter(ack, k_action_blind_window_cap_ticks), ack),
              k_action_blind_window_cap_ticks);
    EXPECT_EQ(blindWindowTicks(ticksAfter(ack, k_action_blind_window_cap_ticks + 1), ack),
              k_action_blind_window_cap_ticks);
}

TEST(BlindWindowTicksTest, APartialTickFloors) {
    TickPoint const ack = ticksAfter(tickFromNanos(0), 100);
    TickPoint const action = ticksAfter(ack, 3) + (k_physics_tick_ns / 2) * ns;
    EXPECT_EQ(blindWindowTicks(action, ack), 3);
    EXPECT_EQ(blindWindowTicks(ack + 1 * ns, ack), 0);
    EXPECT_EQ(blindWindowTicks(ticksAfter(ack, 1) - 1 * ns, ack), 0);
}

TEST(BlindWindowTicksTest, ExtremeTicksDoNotOverflow) {
    constexpr std::int64_t k_min = std::numeric_limits<std::int64_t>::min();
    constexpr std::int64_t k_max = std::numeric_limits<std::int64_t>::max();
    TickPoint const small = ticksAfter(tickFromNanos(0), 5);
    EXPECT_EQ(blindWindowTicks(tickFromNanos(k_min), small), 0);
    EXPECT_EQ(blindWindowTicks(tickFromNanos(k_max), small), k_action_blind_window_cap_ticks);
    // A hostile ack at the far ends against an ordinary action tick.
    EXPECT_EQ(blindWindowTicks(small, tickFromNanos(k_max)), 0);
    EXPECT_EQ(blindWindowTicks(small, tickFromNanos(k_min)), k_action_blind_window_cap_ticks);
    EXPECT_EQ(blindWindowTicks(tickFromNanos(k_max), tickFromNanos(k_min)),
              k_action_blind_window_cap_ticks);
    EXPECT_EQ(blindWindowTicks(tickFromNanos(k_min), tickFromNanos(k_max)), 0);
}

// A fire whose claimed origin lies 5 m above the shooter's muzzle: beyond the W = 0 tolerance,
// within the W = 15 one.
constexpr std::int64_t k_far_w = 15;

AgentAction fiveMetresOff(AgentAction shot) {
    shot.basis.origin.z = shot.basis.origin.z + 5000 * mm;
    return shot;
}

ProjectileState const* roundOf(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

TEST(BlindWindowActionsTest, TheFiveMetreOffsetLiesBetweenTheZeroAndTheFarTolerance) {
    EXPECT_GT(5000 * mm, actionOriginTolerance(0));
    EXPECT_LE(5000 * mm, actionOriginTolerance(k_far_w));
}

TEST(BlindWindowActionsTest, ALateFireFarOffIsAppliedLateAndReBasedOnlyWithoutABlindWindow) {
    for (std::int64_t const w : {std::int64_t{0}, k_far_w}) {
        Rig rig;
        Author author(rig.server, rig.shooter);
        AgentAction const shot = predictShotAfter(rig, author, 2);
        for (int t = 0; t <= 3; ++t) {
            (void)author.predict(PlayerInputState{});
            rig.server.tick();
        }
        ASSERT_EQ(ticksBetween(shot.tick, rig.server.state().tick), 3);
        AgentAction const off = fiveMetresOff(shot);
        rig.server.queueActions(rig.shooter, {off}, w);
        std::vector<std::pair<std::uint64_t, ActionVerdict>> verdicts =
            rig.server.takeActionVerdicts();
        ASSERT_EQ(verdicts.size(), 1U) << w;
        EXPECT_EQ(verdicts[0].second.kind, VerdictKind::k_applied_late) << w;
        rig.server.tick();
        for (auto const& v : rig.server.takeActionVerdicts()) {
            EXPECT_NE(v.second.kind, VerdictKind::k_rejected) << w;
        }
        ProjectileState const* round = roundOf(rig.server.state(), shot.first_projectile_id);
        ASSERT_NE(round, nullptr) << w;
        Vec3Point<ExactLength> const& expected = w == 0 ? shot.basis.origin : off.basis.origin;
        EXPECT_TRUE(samePoint(round->spawn.origin, expected)) << w;
    }
}

TEST(BlindWindowActionsTest, AnInTimeFireFarOffSpawnsFromTheClaimOnlyWithABlindWindow) {
    for (std::int64_t const w : {std::int64_t{0}, k_far_w}) {
        Rig rig;
        Author author(rig.server, rig.shooter);
        AgentAction const shot = predictShotAfter(rig, author, 2);
        for (int t = 0; t < 3; ++t) (void)author.predict(PlayerInputState{});
        AgentAction const off = fiveMetresOff(shot);
        rig.server.queueActions(rig.shooter, {off}, w);
        EXPECT_TRUE(rig.server.takeActionVerdicts().empty()) << w;
        while (rig.server.state().tick < shot.tick) rig.server.tick();
        EXPECT_TRUE(rig.server.takeActionVerdicts().empty()) << w;
        ProjectileState const* round = roundOf(rig.server.state(), shot.first_projectile_id);
        ASSERT_NE(round, nullptr) << w;
        Vec3Point<ExactLength> const& expected = w == 0 ? shot.basis.origin : off.basis.origin;
        EXPECT_TRUE(samePoint(round->spawn.origin, expected)) << w;
    }
}

TEST(BlindWindowActionsTest, TwoListsForOneFutureTickJudgeWithTheLargerBlindWindow) {
    // The fire's list and a second list for the same tick, in either order and either W.
    for (bool const fire_first : {true, false}) {
        for (std::int64_t const fire_w : {std::int64_t{0}, k_far_w}) {
            Rig rig;
            Author author(rig.server, rig.shooter);
            (void)author.predict(PlayerInputState{});
            rig.server.tick();
            PlayerInputState in = fireInput();
            in.intents.jump_pressed = true;
            std::vector<AgentAction> const actions = author.predict(in);
            std::optional<AgentAction> const shot = firstOfKind(actions, ActionKind::k_fire);
            std::optional<AgentAction> const hop = firstOfKind(actions, ActionKind::k_jump);
            ASSERT_TRUE(shot.has_value() && hop.has_value());
            AgentAction const off = fiveMetresOff(*shot);
            std::int64_t const other_w = fire_w == 0 ? k_far_w : 0;
            if (fire_first) {
                rig.server.queueActions(rig.shooter, {off}, fire_w);
                rig.server.queueActions(rig.shooter, {*hop}, other_w);
            } else {
                rig.server.queueActions(rig.shooter, {*hop}, other_w);
                rig.server.queueActions(rig.shooter, {off}, fire_w);
            }
            while (rig.server.state().tick < shot->tick) rig.server.tick();
            EXPECT_TRUE(rig.server.takeActionVerdicts().empty());
            ProjectileState const* round = roundOf(rig.server.state(), shot->first_projectile_id);
            ASSERT_NE(round, nullptr);
            EXPECT_TRUE(samePoint(round->spawn.origin, off.basis.origin))
                << "fire first " << fire_first << " fire W " << fire_w;
        }
    }
}

TEST(BlindWindowActionsTest, ADroppedQueueWithABlindWindowStillRejectsNoBody) {
    for (bool const remove : {false, true}) {
        Rig rig;
        Author author(rig.server, rig.shooter);
        AgentAction const shot = predictShotAfter(rig, author, 2);
        rig.server.queueActions(rig.shooter, {fiveMetresOff(shot)}, k_far_w);
        if (remove) {
            rig.server.removeAgent(rig.shooter);
        } else {
            PlayerState p = standingAgent(-2000.0);
            p.spawn.agent_id = rig.shooter;
            ASSERT_TRUE(rig.server.resetAgent(rig.shooter, p));
        }
        std::vector<std::pair<std::uint64_t, ActionVerdict>> const verdicts =
            rig.server.takeActionVerdicts();
        ASSERT_EQ(verdicts.size(), 1U) << remove;
        EXPECT_EQ(verdicts[0].second.kind, VerdictKind::k_rejected) << remove;
        EXPECT_EQ(verdicts[0].second.reason, ActionRejectReason::k_no_body) << remove;
    }
}

// --- lateCoastedTicks ---

// A server with one authored agent and nothing else, so lateControlsDropped() is its count alone.
struct SoloRig {
    GameServer server;
    std::uint64_t id = 0;
    SoloRig() : server(flatFloor(), Slice{}, k_server_history_capacity) {
        id = server.addAgent(standingAgent(0.0));
        server.setAuthored(id);
    }
    // Queues controls tagged for the next produced tick, then produces it.
    void fed() {
        PlayerControls c;
        c.tick = nextTick(server.state().tick);
        server.queueControls(id, c);
        server.tick();
    }
    // Produces `n` ticks without controls for them.
    void skip(int n) {
        for (int t = 0; t < n; ++t) server.tick();
    }
};

TEST(LateCoastedTicksTest, AnAgentNeverFedCountsNothingWhileTheGlobalCountRises) {
    SoloRig rig;
    std::int64_t const dropped_before = rig.server.lateControlsDropped();
    rig.skip(7);
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.id), 0);
    EXPECT_EQ(rig.server.lateControlsDropped() - dropped_before, 7);
}

TEST(LateCoastedTicksTest, TicksSkippedAfterFeedingEachCountOnce) {
    SoloRig rig;
    for (int t = 0; t < 3; ++t) rig.fed();
    rig.skip(4);
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.id), 4);
}

TEST(LateCoastedTicksTest, AnAgentFedEveryTickCountsNothing) {
    SoloRig rig;
    for (int t = 0; t < 20; ++t) rig.fed();
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.id), 0);
}

TEST(LateCoastedTicksTest, ALateCopyOfAProducedTickAddsNothing) {
    SoloRig rig;
    rig.fed();
    rig.skip(1);
    ASSERT_EQ(rig.server.lateCoastedTicks(rig.id), 1);
    PlayerControls late;
    late.tick = rig.server.state().tick;  // already produced
    rig.server.queueControls(rig.id, late);
    rig.server.queueControls(rig.id, late);  // and a re-send
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.id), 1);
    rig.fed();
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.id), 1);
}

TEST(LateCoastedTicksTest, NonAuthoredAndUnknownAgentsReadZero) {
    GameServer server(flatFloor(), Slice{}, k_server_history_capacity);
    std::uint64_t const staged = server.addAgent(standingAgent(0.0));
    server.setInput(staged, PlayerInputState{});
    server.tick();
    for (int t = 0; t < 5; ++t) server.tick();
    EXPECT_EQ(server.lateCoastedTicks(staged), 0);
    EXPECT_EQ(server.lateCoastedTicks(staged + 1000), 0);
}

TEST(LateCoastedTicksTest, ResetAgentKeepsTheCountAndItsFreshBodyStartsUncounted) {
    SoloRig rig;
    rig.fed();
    rig.skip(3);
    std::int64_t const k = rig.server.lateCoastedTicks(rig.id);
    ASSERT_EQ(k, 3);
    PlayerState fresh = standingAgent(500.0);
    fresh.spawn.agent_id = rig.id;
    ASSERT_TRUE(rig.server.resetAgent(rig.id, fresh));
    rig.skip(5);  // the spawn's round trip: not late
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.id), k);
    rig.fed();
    rig.skip(2);
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.id), k + 2);
}

TEST(LateCoastedTicksTest, RemoveAgentClearsItsCount) {
    SoloRig rig;
    rig.fed();
    rig.skip(3);
    ASSERT_GT(rig.server.lateCoastedTicks(rig.id), 0);
    rig.server.removeAgent(rig.id);
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.id), 0);
}

TEST(LateCoastedTicksTest, ResetWorldClearsEveryCount) {
    Rig rig;
    for (std::uint64_t const id : {rig.shooter, rig.other}) {
        PlayerControls c;
        c.tick = nextTick(rig.server.state().tick);
        rig.server.queueControls(id, c);
    }
    rig.server.tick();
    for (int t = 0; t < 3; ++t) rig.server.tick();
    ASSERT_GT(rig.server.lateCoastedTicks(rig.shooter), 0);
    ASSERT_GT(rig.server.lateCoastedTicks(rig.other), 0);
    rig.server.resetWorld(flatFloor(), WorldState{});
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.shooter), 0);
    EXPECT_EQ(rig.server.lateCoastedTicks(rig.other), 0);
}

TEST(LateCoastedTicksTest, NeverExceedsTheGlobalDroppedCount) {
    SoloRig rig;
    rig.skip(2);
    for (int round = 0; round < 6; ++round) {
        for (int t = 0; t <= round % 3; ++t) rig.fed();
        rig.skip(round);
        EXPECT_LE(rig.server.lateCoastedTicks(rig.id), rig.server.lateControlsDropped());
    }
}

}  // namespace
}  // namespace unbound
