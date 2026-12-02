/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/arm_step.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/physics/authored_actions.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// arm_step.hpp's refillPouch, takeArm and carriedGrapple, from the header: relations to the arm
// tables (game/arm.hpp) and stepArm's documented rule only.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr suit::SuitType k_suit = suit::SuitType::k_light;
constexpr std::uint64_t k_id = 5;
constexpr std::int64_t k_now_ns = 1000 * k_physics_tick_ns;
TickPoint const k_now = tickFromNanos(k_now_ns);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;

PlayerState agent(ArmItem item = ArmItem::k_grenade) {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = k_suit;
    p.live.vitals.energy = suit::describe(k_suit).energy;
    p.live.arm.item = item;
    p.live.arm.items_ready = armCapacity(k_suit, item);
    return p;
}

std::uint8_t cap(ArmItem item = ArmItem::k_grenade) { return armCapacity(k_suit, item); }

AgentAction actionAt(ActionKind kind, std::int64_t tick_ns, std::uint64_t seq = 1) {
    AgentAction a;
    a.kind = kind;
    a.tick = tickFromNanos(tick_ns);
    a.seq = seq;
    return a;
}

PlayerInputState throwKey(bool down = true) {
    PlayerInputState in;
    in.intents.throw_held = down;
    return in;
}

struct ArmRun {
    PouchTick pouch;
    ArmStep arm;
};

// The step()-order pipeline the \pre asks for: the pouch of this tick, `overcharged` read from
// `prev`.
ArmRun run(PlayerState const& prev, PlayerInputState const& input,
           std::vector<AgentAction> const* actions = nullptr, bool held = false,
           bool melee_locks = false) {
    AuthoredActions authored(actions, k_now, k_id);
    ArmRun r;
    r.pouch = refillPouch(prev, 0, 0);
    r.arm = takeArm(prev, input, held, isOvercharged(prev), melee_locks, r.pouch, authored);
    return r;
}

// A grenade arm whose throw swing reaches its release this tick (armThrowGate's crossing).
PlayerState onThrowCrossing() {
    PlayerState p = agent();
    p.live.arm.cooldown_remaining =
        armFireCooldownNs(ArmItem::k_grenade) - k_arm_throw_swing_ns + k_tick;
    return p;
}

// --- refillPouch ---

TEST(RefillPouchTest, PlainPouchIsNotTiedToPlacedItems) {
    PlayerState const p = agent();
    ASSERT_FALSE(armCarriesMines(ArmItem::k_grenade, p.spawn.arm_weapon));
    ASSERT_GE(cap(), 2);
}

TEST(RefillPouchTest, FullPouchHasNoRefillRunning) {
    PlayerState prev = agent();
    prev.live.arm.refill_remaining_ns = 4 * k_tick;
    PouchTick const t = refillPouch(prev, 0, 0);
    EXPECT_EQ(t.items_ready, cap());
    EXPECT_QUANTITY_EQ(t.refill_remaining, 0 * ns);
    EXPECT_EQ(t.full_capacity, cap());
}

TEST(RefillPouchTest, ShortPouchStartsACountdownWithoutGrantingAnItem) {
    PlayerState prev = agent();
    prev.live.arm.items_ready = cap() - 2;
    PouchTick const t = refillPouch(prev, 0, 0);
    EXPECT_EQ(t.items_ready, cap() - 2);
    EXPECT_QUANTITY_EQ(t.refill_remaining, armReloadNs(ArmItem::k_grenade));
}

TEST(RefillPouchTest, RunningCountdownDecaysThenGrantsOneItemAndStaysAtZero) {
    PlayerState prev = agent();
    prev.live.arm.items_ready = cap() - 2;
    prev.live.arm.refill_remaining_ns = 3 * k_tick;
    PouchTick const running = refillPouch(prev, 0, 0);
    EXPECT_EQ(running.items_ready, cap() - 2);
    EXPECT_QUANTITY_EQ(running.refill_remaining, 2 * k_tick);

    prev.live.arm.refill_remaining_ns = k_tick;
    PouchTick const granted = refillPouch(prev, 0, 0);
    EXPECT_EQ(granted.items_ready, cap() - 1);
    EXPECT_QUANTITY_EQ(granted.refill_remaining, 0 * ns);

    // The next tick, still short, starts the next countdown.
    prev.live.arm.items_ready = granted.items_ready;
    prev.live.arm.refill_remaining_ns = granted.refill_remaining;
    PouchTick const next = refillPouch(prev, 0, 0);
    EXPECT_EQ(next.items_ready, cap() - 1);
    EXPECT_QUANTITY_EQ(next.refill_remaining, armReloadNs(ArmItem::k_grenade));
}

TEST(RefillPouchTest, PlainPouchIgnoresThePlacedCount) {
    PlayerState prev = agent();
    prev.live.arm.items_ready = cap() - 1;
    PouchTick const t = refillPouch(prev, 1, 0);
    EXPECT_QUANTITY_EQ(t.refill_remaining, armReloadNs(ArmItem::k_grenade));
}

TEST(RefillPouchTest, TurretPouchCountsLivePlacedItemsAgainstTheCapacity) {
    ArmItem const item = ArmItem::k_marker_turret;
    ASSERT_GE(cap(item), 1);
    PlayerState prev = agent(item);
    prev.live.arm.items_ready = cap(item) - 1;
    PouchTick const tied = refillPouch(prev, 1, 0);
    EXPECT_EQ(tied.items_ready, cap(item) - 1);
    EXPECT_QUANTITY_EQ(tied.refill_remaining, 0 * ns);
    EXPECT_EQ(tied.full_capacity, cap(item));

    PouchTick const free = refillPouch(prev, 0, 0);
    EXPECT_QUANTITY_EQ(free.refill_remaining, armReloadNs(item));
}

TEST(RefillPouchTest, MinePouchCountsLivePlacedItemsAndFloorsTheCapacityAtZero) {
    PlayerState prev = agent();
    prev.spawn.arm_weapon = WeaponType::k_mine_explosive;
    ASSERT_TRUE(armCarriesMines(ArmItem::k_grenade, prev.spawn.arm_weapon));
    prev.live.arm.items_ready = 0;
    prev.live.arm.refill_remaining_ns = 0 * ns;
    PouchTick const all_out = refillPouch(prev, static_cast<std::uint8_t>(cap() + 3), 0);
    EXPECT_EQ(all_out.items_ready, 0);
    EXPECT_QUANTITY_EQ(all_out.refill_remaining, 0 * ns);

    PouchTick const one_out = refillPouch(prev, static_cast<std::uint8_t>(cap() - 1), 0);
    EXPECT_QUANTITY_EQ(one_out.refill_remaining, armReloadNs(ArmItem::k_grenade));
}

TEST(RefillPouchTest, PouchAboveAReducedCapacityKeepsItsItems) {
    PlayerState prev = agent();
    prev.spawn.arm_weapon = WeaponType::k_mine_explosive;
    ASSERT_TRUE(armCarriesMines(ArmItem::k_grenade, prev.spawn.arm_weapon));
    prev.live.arm.refill_remaining_ns = 5 * k_tick;
    PouchTick const t = refillPouch(prev, 1, 0);
    EXPECT_EQ(t.items_ready, cap());
    EXPECT_QUANTITY_EQ(t.refill_remaining, 0 * ns);
}

TEST(RefillPouchTest, RailgunRoundsSpendItemsNeverBelowZero) {
    PlayerState prev = agent(ArmItem::k_weapon);
    ASSERT_GE(cap(ArmItem::k_weapon), 2);
    PouchTick const one = refillPouch(prev, 0, 1);
    EXPECT_EQ(one.items_ready, cap(ArmItem::k_weapon) - 1);
    EXPECT_QUANTITY_EQ(one.refill_remaining, 0 * ns);  // full before the spend

    prev.live.arm.items_ready = 1;
    prev.live.arm.refill_remaining_ns = 5 * k_tick;
    EXPECT_EQ(refillPouch(prev, 0, 3).items_ready, 0);
}

TEST(RefillPouchTest, HeldBodiesRefillAlike) {
    PlayerState prev = agent();
    prev.live.arm.items_ready = cap() - 1;
    prev.live.arm.refill_remaining_ns = k_tick;
    PouchTick const free = refillPouch(prev, 0, 0);
    prev.live.vitals.spawn_hold_remaining_ns = 10 * k_tick;
    PouchTick const held = refillPouch(prev, 0, 0);
    EXPECT_EQ(held.items_ready, free.items_ready);
    EXPECT_QUANTITY_EQ(held.refill_remaining, free.refill_remaining);
}

// --- takeArm: deciding ---

TEST(TakeArmTest, ThrowKeyOnAnIdleArmWithAnItemCommits) {
    ASSERT_GT(armSpinupNs(ArmItem::k_grenade), k_tick);
    ArmRun const r = run(agent(), throwKey());
    EXPECT_TRUE(r.arm.committed);
    EXPECT_GT(r.arm.charge, 0 * ns);
    EXPECT_FALSE(r.arm.launched);
    EXPECT_FALSE(r.arm.grapple_out);
    EXPECT_FALSE(r.arm.grapple_cut);
    EXPECT_EQ(r.arm.items_ready, cap());
}

TEST(TakeArmTest, NoKeyDoesNotCommit) {
    ArmRun const r = run(agent(), throwKey(false));
    EXPECT_FALSE(r.arm.committed);
    EXPECT_QUANTITY_EQ(r.arm.charge, 0 * ns);
}

TEST(TakeArmTest, EmptyPouchNeverCommits) {
    PlayerState prev = agent();
    prev.live.arm.items_ready = 0;
    ArmRun const r = run(prev, throwKey());
    ASSERT_EQ(r.pouch.items_ready, 0);
    EXPECT_FALSE(r.arm.committed);
    EXPECT_QUANTITY_EQ(r.arm.charge, 0 * ns);
}

TEST(TakeArmTest, OverchargeForcesNoCommitAndCancelsARunningCharge) {
    PlayerState prev = agent();
    prev.live.vitals.overcharge_remaining_ns = 10 * k_tick;
    ArmRun const press = run(prev, throwKey());
    EXPECT_FALSE(press.arm.committed);
    EXPECT_QUANTITY_EQ(press.arm.charge, 0 * ns);

    prev.live.arm.charge_ns = 3 * k_tick;
    ArmRun const charging = run(prev, throwKey());
    EXPECT_QUANTITY_EQ(charging.arm.charge, 0 * ns);
    EXPECT_FALSE(charging.arm.launched);
}

TEST(TakeArmTest, DecidingStepDoesNotReadHeldForTheCommit) {
    EXPECT_TRUE(run(agent(), throwKey(), nullptr, /*held=*/true).arm.committed);
}

TEST(TakeArmTest, ReleaseAfterSpinupLaunchesSpendsAnItemAndStartsTheReload) {
    PlayerState prev = agent();
    prev.live.arm.charge_ns = armSpinupNs(ArmItem::k_grenade);
    ArmRun const r = run(prev, throwKey(false));
    EXPECT_TRUE(r.arm.launched);
    EXPECT_FALSE(r.arm.launches_grapple);
    EXPECT_QUANTITY_EQ(r.arm.charge, 0 * ns);
    EXPECT_QUANTITY_EQ(r.arm.cooldown, armFireCooldownNs(ArmItem::k_grenade));
    EXPECT_EQ(r.arm.items_ready, cap() - 1);
}

TEST(TakeArmTest, MeleeLockWithholdsTheLaunch) {
    PlayerState prev = agent();
    prev.live.arm.charge_ns = armSpinupNs(ArmItem::k_grenade);
    ArmRun const r = run(prev, throwKey(false), nullptr, false, /*melee_locks=*/true);
    EXPECT_FALSE(r.arm.launched);
    EXPECT_EQ(r.arm.items_ready, cap());
}

TEST(TakeArmTest, GrappleLaunchIsFlagged) {
    PlayerState prev = agent(ArmItem::k_grapple);
    prev.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple);
    ArmRun const r = run(prev, throwKey(false));
    EXPECT_TRUE(r.arm.launched);
    EXPECT_TRUE(r.arm.launches_grapple);
}

TEST(TakeArmTest, ThrowKeyWithAGrappleOutCutsAndDoesNotCommit) {
    ArmItem const g = ArmItem::k_grapple;
    for (GrapplePhase const phase : {GrapplePhase::k_flying, GrapplePhase::k_attached}) {
        PlayerState prev = agent(g);
        prev.live.grapple.phase = phase;
        prev.live.arm.charge_ns = 0 * ns;
        ArmRun const r = run(prev, throwKey());
        EXPECT_TRUE(r.arm.grapple_out);
        EXPECT_TRUE(r.arm.grapple_cut);
        EXPECT_QUANTITY_EQ(r.arm.cut_lag, 0 * ns);
        EXPECT_FALSE(r.arm.committed);
        EXPECT_QUANTITY_EQ(r.arm.charge, 0 * ns);
        EXPECT_GE(r.arm.cooldown, weapon::describe(WeaponType::k_grapple).cooldown);
    }
}

TEST(TakeArmTest, IdleOrRetractingGrappleIsNotOutAndAKeyCommits) {
    for (GrapplePhase const phase : {GrapplePhase::k_idle, GrapplePhase::k_retracting}) {
        PlayerState prev = agent(ArmItem::k_grapple);
        prev.live.grapple.phase = phase;
        ArmRun const r = run(prev, throwKey());
        EXPECT_FALSE(r.arm.grapple_out);
        EXPECT_FALSE(r.arm.grapple_cut);
        EXPECT_TRUE(r.arm.committed);
    }
}

TEST(TakeArmTest, OverchargedTickCutsAnOutRopeWithoutARequestHeldOrNot) {
    PlayerState prev = agent(ArmItem::k_grapple);
    prev.live.grapple.phase = GrapplePhase::k_attached;
    prev.live.vitals.overcharge_remaining_ns = 5 * k_tick;
    EXPECT_TRUE(run(prev, throwKey(false)).arm.grapple_cut);
    std::vector<AgentAction> const none;
    EXPECT_TRUE(run(prev, PlayerInputState{}, &none, /*held=*/true).arm.grapple_cut);
}

TEST(TakeArmTest, ThrowSwingCrossingReleasesWhenNotOvercharged) {
    ASSERT_GT(armFireCooldownNs(ArmItem::k_grenade), k_arm_throw_swing_ns + k_tick);
    ArmRun const r = run(onThrowCrossing(), throwKey(false));
    EXPECT_TRUE(r.arm.releases);
    EXPECT_FALSE(r.arm.throw_refunded);
    EXPECT_GT(r.arm.cooldown, 0 * ns);
}

TEST(TakeArmTest, RefundTickReturnsTheItemAndClearsTheCooldown) {
    ASSERT_GT(armFireCooldownNs(ArmItem::k_grenade), k_arm_throw_swing_ns + k_tick);
    PlayerState prev = onThrowCrossing();
    prev.live.vitals.overcharge_remaining_ns = 5 * k_tick;
    prev.live.arm.items_ready = cap() - 2;
    ArmRun const r = run(prev, throwKey(false));
    EXPECT_TRUE(r.arm.throw_refunded);
    EXPECT_FALSE(r.arm.releases);
    EXPECT_QUANTITY_EQ(r.arm.cooldown, 0 * ns);
    EXPECT_EQ(r.arm.items_ready, r.pouch.items_ready + 1);
}

TEST(TakeArmTest, RefundIsCappedAtTheFullCapacity) {
    PlayerState prev = onThrowCrossing();
    prev.live.vitals.overcharge_remaining_ns = 5 * k_tick;
    ArmRun const r = run(prev, throwKey(false));
    ASSERT_TRUE(r.arm.throw_refunded);
    EXPECT_EQ(r.arm.items_ready, r.pouch.full_capacity);
}

// --- takeArm: applied ---

TEST(TakeArmTest, AppliedStepIgnoresTheKeyAndAnEmptyListDoesNothing) {
    std::vector<AgentAction> const none;
    ArmRun const r = run(agent(), throwKey(), &none);
    EXPECT_FALSE(r.arm.committed);
    EXPECT_QUANTITY_EQ(r.arm.charge, 0 * ns);

    ArmRun const crossing = run(onThrowCrossing(), PlayerInputState{}, &none);
    EXPECT_FALSE(crossing.arm.releases);

    PlayerState out = agent(ArmItem::k_grapple);
    out.live.grapple.phase = GrapplePhase::k_flying;
    EXPECT_FALSE(run(out, throwKey(), &none).arm.grapple_cut);
}

TEST(TakeArmTest, AppliedInTimeCommitCommitsUnlessHeld) {
    std::vector<AgentAction> const commit{actionAt(ActionKind::k_arm_commit, k_now_ns)};
    ArmRun const r = run(agent(), PlayerInputState{}, &commit);
    EXPECT_TRUE(r.arm.committed);
    EXPECT_GT(r.arm.charge, 0 * ns);
    EXPECT_FALSE(run(agent(), PlayerInputState{}, &commit, /*held=*/true).arm.committed);
}

TEST(TakeArmTest, AppliedInTimeReleaseLaunchesARunningCharge) {
    PlayerState prev = agent();
    prev.live.arm.charge_ns = armSpinupNs(ArmItem::k_grenade);
    std::vector<AgentAction> const release{actionAt(ActionKind::k_arm_release, k_now_ns)};
    ArmRun const r = run(prev, PlayerInputState{}, &release);
    EXPECT_TRUE(r.arm.launched);
    EXPECT_EQ(r.arm.items_ready, cap() - 1);
    EXPECT_QUANTITY_EQ(r.arm.charge, 0 * ns);
}

TEST(TakeArmTest, LateCommitStartsTheChargeAtItsLagAndIsRefusedOnAHeldBody) {
    ASSERT_GT(armSpinupNs(ArmItem::k_grenade), 4 * k_tick);
    std::vector<AgentAction> const late{
        actionAt(ActionKind::k_arm_commit, k_now_ns - 2 * k_physics_tick_ns)};
    ArmRun const r = run(agent(), PlayerInputState{}, &late);
    // The late commit makes the running charge its lag; stepArm then advances it by a tick.
    EXPECT_QUANTITY_EQ(r.arm.charge, 3 * k_tick);
    EXPECT_FALSE(r.arm.launched);

    EXPECT_QUANTITY_EQ(run(agent(), PlayerInputState{}, &late, /*held=*/true).arm.charge, 0 * ns);
}

TEST(TakeArmTest, LateCommitIsGatedOnThisTicksPouchButTheInTimeCommitOnPrevsCount) {
    // prev's pouch is empty and the refill lands this tick: the running pouch count (from
    // refillPouch) is 1, the count stepArm sees (prev's, less late releases) is 0.
    PlayerState prev = agent();
    prev.live.arm.items_ready = 0;
    prev.live.arm.refill_remaining_ns = k_tick;
    std::vector<AgentAction> const late{
        actionAt(ActionKind::k_arm_commit, k_now_ns - 2 * k_physics_tick_ns)};
    ArmRun const l = run(prev, PlayerInputState{}, &late);
    ASSERT_EQ(l.pouch.items_ready, 1);
    EXPECT_GT(l.arm.charge, 0 * ns);

    std::vector<AgentAction> const in_time{actionAt(ActionKind::k_arm_commit, k_now_ns)};
    ArmRun const i = run(prev, PlayerInputState{}, &in_time);
    EXPECT_FALSE(i.arm.committed);
    EXPECT_QUANTITY_EQ(i.arm.charge, 0 * ns);
}

TEST(TakeArmTest, LateReleaseLaunchesAndSpendsAnItem) {
    PlayerState prev = agent();
    prev.live.arm.charge_ns = armSpinupNs(ArmItem::k_grenade);
    std::vector<AgentAction> const late{
        actionAt(ActionKind::k_arm_release, k_now_ns - k_physics_tick_ns)};
    ArmRun const r = run(prev, PlayerInputState{}, &late);
    EXPECT_TRUE(r.arm.launched);
    EXPECT_QUANTITY_EQ(r.arm.charge, 0 * ns);
    EXPECT_GT(r.arm.cooldown, 0 * ns);
    EXPECT_EQ(r.arm.items_ready, cap() - 1);
}

TEST(TakeArmTest, LateCutIsAdmittedWithItsLagUnlessHeld) {
    ASSERT_GT(weapon::describe(WeaponType::k_grapple).cooldown, 2 * k_tick);
    PlayerState prev = agent(ArmItem::k_grapple);
    prev.live.grapple.phase = GrapplePhase::k_flying;
    std::vector<AgentAction> const late{
        actionAt(ActionKind::k_grapple_cut, k_now_ns - 2 * k_physics_tick_ns)};
    ArmRun const r = run(prev, PlayerInputState{}, &late);
    EXPECT_TRUE(r.arm.grapple_cut);
    EXPECT_QUANTITY_EQ(r.arm.cut_lag, 2 * k_tick);
    EXPECT_GE(r.arm.cooldown, weapon::describe(WeaponType::k_grapple).cooldown - 2 * k_tick);
    EXPECT_QUANTITY_EQ(r.arm.charge, 0 * ns);

    EXPECT_FALSE(run(prev, PlayerInputState{}, &late, /*held=*/true).arm.grapple_cut);

    std::vector<AgentAction> const in_time{actionAt(ActionKind::k_grapple_cut, k_now_ns)};
    ArmRun const i = run(prev, PlayerInputState{}, &in_time);
    EXPECT_TRUE(i.arm.grapple_cut);
    EXPECT_QUANTITY_EQ(i.arm.cut_lag, 0 * ns);
}

TEST(TakeArmTest, InTimeThrowReleasesOnlyOnTheCrossing) {
    std::vector<AgentAction> const thr{actionAt(ActionKind::k_arm_throw, k_now_ns)};
    EXPECT_TRUE(run(onThrowCrossing(), PlayerInputState{}, &thr).arm.releases);
    EXPECT_FALSE(run(agent(), PlayerInputState{}, &thr).arm.releases);
}

TEST(TakeArmTest, LateThrowReleasesAlsoOnAHeldBodyButNeverForTheGrappleOrOvercharged) {
    std::vector<AgentAction> const late{
        actionAt(ActionKind::k_arm_throw, k_now_ns - 2 * k_physics_tick_ns)};
    EXPECT_TRUE(run(agent(), PlayerInputState{}, &late, /*held=*/true).arm.releases);
    EXPECT_FALSE(run(agent(ArmItem::k_grapple), PlayerInputState{}, &late).arm.releases);
    PlayerState over = agent();
    over.live.vitals.overcharge_remaining_ns = 5 * k_tick;
    EXPECT_FALSE(run(over, PlayerInputState{}, &late).arm.releases);
}

TEST(TakeArmTest, LateThrowForAnAlreadyRefundedTickIsAdmittedOnceOverchargeHasEnded) {
    // The throw's own tick was a refund tick: the item came back and the cooldown was cleared.
    PlayerState refunded = onThrowCrossing();
    refunded.live.vitals.overcharge_remaining_ns = 5 * k_tick;
    ArmRun const refund = run(refunded, PlayerInputState{});
    ASSERT_TRUE(refund.arm.throw_refunded);

    // Two ticks later overcharge has ended and the late throw for that tick arrives.
    PlayerState prev = agent();
    prev.live.arm.items_ready = refund.arm.items_ready;
    prev.live.arm.cooldown_remaining = refund.arm.cooldown;
    prev.live.arm.charge_ns = refund.arm.charge;
    ASSERT_FALSE(isOvercharged(prev));
    std::vector<AgentAction> const late{
        actionAt(ActionKind::k_arm_throw, k_now_ns - 2 * k_physics_tick_ns)};
    ArmRun const r = run(prev, PlayerInputState{}, &late);
    EXPECT_TRUE(r.arm.releases);
    EXPECT_FALSE(r.arm.throw_refunded);
}

// --- carriedGrapple ---

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

void expectAnchor(AgentGrapple const& g, Vec3Point<ExactLength> const& a) {
    EXPECT_EQ(toMillimeters(g.anchor.x), toMillimeters(a.x));
    EXPECT_EQ(toMillimeters(g.anchor.y), toMillimeters(a.y));
    EXPECT_EQ(toMillimeters(g.anchor.z), toMillimeters(a.z));
}

void expectCleared(AgentGrapple const& g) {
    EXPECT_EQ(g.phase, GrapplePhase::k_idle);
    EXPECT_EQ(g.target, GrappleTargetKind::k_none);
    EXPECT_EQ(g.target_id, 0u);
    EXPECT_EQ(g.attach_length_mm, 0);
    EXPECT_QUANTITY_EQ(g.remaining_ns, 0 * ns);
    EXPECT_EQ(g.pivot_count, 0);
}

TEST(CarriedGrappleTest, IdleGrappleCarriesUnchanged) {
    PlayerState prev = agent(ArmItem::k_grapple);
    prev.live.grapple.anchor = pointMm(100, -200, 300);
    AgentGrapple const g = carriedGrapple(prev, false);
    expectCleared(g);
    expectAnchor(g, prev.live.grapple.anchor);
}

TEST(CarriedGrappleTest, FlyingAndRetractingDecayTheirTimeAndAttachedKeepsIt) {
    PlayerState prev = agent(ArmItem::k_grapple);
    prev.live.grapple.remaining_ns = 5 * k_tick;
    prev.live.grapple.phase = GrapplePhase::k_flying;
    AgentGrapple const flying = carriedGrapple(prev, false);
    EXPECT_EQ(flying.phase, GrapplePhase::k_flying);
    EXPECT_QUANTITY_EQ(flying.remaining_ns, 4 * k_tick);

    prev.live.grapple.phase = GrapplePhase::k_retracting;
    AgentGrapple const retracting = carriedGrapple(prev, false);
    EXPECT_EQ(retracting.phase, GrapplePhase::k_retracting);
    EXPECT_QUANTITY_EQ(retracting.remaining_ns, 4 * k_tick);

    prev.live.grapple.phase = GrapplePhase::k_attached;
    EXPECT_QUANTITY_EQ(carriedGrapple(prev, false).remaining_ns, 5 * k_tick);
}

TEST(CarriedGrappleTest, FlyingTimeFloorsAtZero) {
    PlayerState prev = agent(ArmItem::k_grapple);
    prev.live.grapple.phase = GrapplePhase::k_flying;
    prev.live.grapple.remaining_ns = k_tick / 2;
    EXPECT_QUANTITY_EQ(carriedGrapple(prev, false).remaining_ns, 0 * ns);
}

TEST(CarriedGrappleTest, RetractingHookReachingZeroClearsAndKeepsTheAnchor) {
    PlayerState prev = agent(ArmItem::k_grapple);
    prev.live.grapple.phase = GrapplePhase::k_retracting;
    prev.live.grapple.remaining_ns = k_tick;
    prev.live.grapple.anchor = pointMm(10, 20, 30);
    AgentGrapple const g = carriedGrapple(prev, false);
    expectCleared(g);
    expectAnchor(g, prev.live.grapple.anchor);
}

TEST(CarriedGrappleTest, CutClearsAllButTheAnchor) {
    PlayerState prev = agent(ArmItem::k_grapple);
    prev.live.grapple.phase = GrapplePhase::k_attached;
    prev.live.grapple.target = GrappleTargetKind::k_world;
    prev.live.grapple.target_id = 3;
    prev.live.grapple.attach_length_mm = 4000;
    prev.live.grapple.remaining_ns = 7 * k_tick;
    prev.live.grapple.pivot_count = 1;
    prev.live.grapple.anchor = pointMm(-500, 600, 700);
    AgentGrapple const g = carriedGrapple(prev, true);
    expectCleared(g);
    expectAnchor(g, prev.live.grapple.anchor);
}

}  // namespace
}  // namespace unbound
