/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/sub_tick.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <optional>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/grapple_pose.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr NanosecondI64 k_tick = k_physics_tick_ns * ns;

// Every one of the five timers running at the same value.
PlayerState withTimers(NanosecondI64 value) {
    PlayerState state;
    state.live.arm.charge_ns = value;
    state.live.arm.cooldown_remaining = value;
    state.live.melee.cooldown_remaining = value;
    for (NanosecondI64& t : state.live.slots.cooldown_remaining) t = value;
    for (NanosecondI64& t : state.live.slots.magazine_reload_remaining) t = value;
    return state;
}

void expectShrinkingTimers(PlayerState const& out, NanosecondI64 expected) {
    EXPECT_QUANTITY_EQ(expected, out.live.arm.cooldown_remaining);
    EXPECT_QUANTITY_EQ(expected, out.live.melee.cooldown_remaining);
    for (std::size_t i = 0; i < out.live.slots.cooldown_remaining.size(); ++i) {
        EXPECT_QUANTITY_EQ(expected, out.live.slots.cooldown_remaining[i]) << i;
        EXPECT_QUANTITY_EQ(expected, out.live.slots.magazine_reload_remaining[i]) << i;
    }
}

TEST(SubTickPoseStateTest, RunningTimersShrinkByAheadWhenItIsSmaller) {
    NanosecondI64 const ahead = k_tick / 2;
    PlayerState const out = subTickPoseState(withTimers(3 * k_tick), ahead);
    expectShrinkingTimers(out, 3 * k_tick - ahead);
}

TEST(SubTickPoseStateTest, RunningTimersFloorAtZeroWhenAheadIsLarger) {
    PlayerState const out = subTickPoseState(withTimers(k_tick / 4), k_tick / 2);
    expectShrinkingTimers(out, 0 * ns);
}

TEST(SubTickPoseStateTest, ZeroTimersStayZero) {
    PlayerState const out = subTickPoseState(withTimers(0 * ns), k_tick / 2);
    expectShrinkingTimers(out, 0 * ns);
    EXPECT_QUANTITY_EQ(0 * ns, out.live.arm.charge_ns);
}

TEST(SubTickPoseStateTest, APositiveChargeGrowsByAhead) {
    NanosecondI64 const ahead = k_tick / 3;
    PlayerState const out = subTickPoseState(withTimers(2 * k_tick), ahead);
    EXPECT_QUANTITY_EQ(2 * k_tick + ahead, out.live.arm.charge_ns);
}

TEST(SubTickPoseStateTest, AFullTickAheadAdvancesEveryTimerByATick) {
    PlayerState const out = subTickPoseState(withTimers(5 * k_tick), k_tick);
    expectShrinkingTimers(out, 4 * k_tick);
    EXPECT_QUANTITY_EQ(6 * k_tick, out.live.arm.charge_ns);
}

TEST(SubTickPoseStateTest, ZeroAheadReturnsTheStateUnchanged) {
    PlayerState const in = withTimers(k_tick / 3);
    PlayerState const out = subTickPoseState(in, 0 * ns);
    EXPECT_QUANTITY_EQ(in.live.arm.charge_ns, out.live.arm.charge_ns);
    expectShrinkingTimers(out, k_tick / 3);
}

// Every field other than the five timers is copied unchanged.
TEST(SubTickPoseStateTest, NonTimerFieldsAreCopiedUnchanged) {
    PlayerState in = withTimers(2 * k_tick);
    in.spawn.agent_id = 42;
    in.spawn.team_id = 2;
    in.spawn.suit_type = suit::SuitType::k_heavy;
    in.live.projectiles_spawned = 17;
    in.live.body.position = Vec3Point<ExactLength>{1000 * mm, 2000 * mm, 3000 * mm};
    in.live.body.prev_position = Vec3Point<ExactLength>{900 * mm, 1900 * mm, 2900 * mm};
    in.live.vitals.energy = 555;
    in.live.slots.current = 2;
    in.live.slots.switched_at = tickFromNanos(123 * k_physics_tick_ns);
    in.live.slots.magazine_rounds[1] = 7;
    in.live.arm.items_ready = 2;
    in.live.arm.refill_remaining_ns = 3 * k_tick;
    in.live.grapple.remaining_ns = 4 * k_tick;
    in.live.grapple.attach_length_mm = 1234;
    in.live.melee.swing_remaining_ns = 2 * k_tick;
    in.live.melee.swing_yaw = 999;
    in.live.melee.swing_pitch = -77;

    PlayerState const out = subTickPoseState(in, k_tick / 2);

    EXPECT_EQ(out.spawn.agent_id, in.spawn.agent_id);
    EXPECT_EQ(out.spawn.team_id, in.spawn.team_id);
    EXPECT_EQ(out.spawn.suit_type, in.spawn.suit_type);
    EXPECT_EQ(out.live.projectiles_spawned, in.live.projectiles_spawned);
    EXPECT_EQ(out.spawn.loadout.weapons, in.spawn.loadout.weapons);
    EXPECT_QUANTITY_EQ(in.live.body.position.x, out.live.body.position.x);
    EXPECT_QUANTITY_EQ(in.live.body.position.y, out.live.body.position.y);
    EXPECT_QUANTITY_EQ(in.live.body.position.z, out.live.body.position.z);
    EXPECT_QUANTITY_EQ(in.live.body.prev_position.x, out.live.body.prev_position.x);
    EXPECT_EQ(out.live.vitals.energy, in.live.vitals.energy);
    EXPECT_EQ(out.live.slots.current, in.live.slots.current);
    EXPECT_EQ(out.live.slots.switched_at, in.live.slots.switched_at);
    EXPECT_EQ(out.live.slots.magazine_rounds, in.live.slots.magazine_rounds);
    EXPECT_EQ(out.live.arm.item, in.live.arm.item);
    EXPECT_EQ(out.spawn.arm_weapon, in.spawn.arm_weapon);
    EXPECT_EQ(out.live.arm.items_ready, in.live.arm.items_ready);
    EXPECT_QUANTITY_EQ(in.live.arm.refill_remaining_ns, out.live.arm.refill_remaining_ns);
    EXPECT_QUANTITY_EQ(in.live.grapple.remaining_ns, out.live.grapple.remaining_ns);
    EXPECT_EQ(out.live.grapple.attach_length_mm, in.live.grapple.attach_length_mm);
    EXPECT_QUANTITY_EQ(in.live.melee.swing_remaining_ns, out.live.melee.swing_remaining_ns);
    EXPECT_EQ(out.live.melee.swing_yaw, in.live.melee.swing_yaw);
    EXPECT_EQ(out.live.melee.swing_pitch, in.live.melee.swing_pitch);
}

// The drawn swap at `now + ahead` lies between the swap at the two ticks around it and is
// monotone in `ahead` (weapon_progress.hpp's slotSwitchProgress).
TEST(SubTickPoseStateTest, SlotSwitchProgressBetweenTicksIsMonotoneInAhead) {
    TickPoint const now = tickFromNanos(1000 * k_physics_tick_ns);
    PlayerState state = withTimers(10 * k_tick);
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.slots.switched_at = now - k_tick;
    ASSERT_LT(slotSwitchProgress(state, now + k_tick), 1.0) << "switch must still be running";

    double const at_now = slotSwitchProgress(state, now);
    double const at_next = slotSwitchProgress(state, now + k_tick);
    double previous = at_now;
    for (int quarter = 0; quarter <= 4; ++quarter) {
        NanosecondI64 const ahead = k_tick * quarter / 4;
        double const p = slotSwitchProgress(subTickPoseState(state, ahead), now + ahead);
        EXPECT_GE(p, at_now);
        EXPECT_LE(p, at_next);
        EXPECT_GE(p, previous);
        previous = p;
    }
}

// The drawn melee swing a part of a tick ahead lies between this tick's and the next tick's
// (meleeSwingProgress reads only the melee cooldown this function shrinks), monotone in `ahead`.
TEST(SubTickPoseStateTest, MeleeSwingProgressBetweenTicksIsMonotoneInAhead) {
    PlayerState state;
    NanosecondI64 const cooldown = meleeCooldown(
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
    ASSERT_GT(cooldown, 2 * k_tick);
    state.live.melee.cooldown_remaining = cooldown - k_tick;
    std::optional<double> const at_now = meleeSwingProgress(state);
    PlayerState next = state;
    next.live.melee.cooldown_remaining -= k_tick;
    std::optional<double> const at_next = meleeSwingProgress(next);
    ASSERT_TRUE(at_now.has_value());
    ASSERT_TRUE(at_next.has_value());

    double previous = *at_now;
    for (int quarter = 0; quarter <= 4; ++quarter) {
        std::optional<double> const p =
            meleeSwingProgress(subTickPoseState(state, k_tick * quarter / 4));
        ASSERT_TRUE(p.has_value());
        EXPECT_GE(*p, *at_now);
        EXPECT_LE(*p, *at_next);
        EXPECT_GE(*p, previous);
        previous = *p;
    }
}

// armMotion (arm_pose.hpp) of the drawn state a part of a tick ahead lies between this tick's
// and the next tick's (`next` is `state` one sim tick on) and does not fall as `ahead` grows.
void expectArmMotionBetweenTicks(PlayerState const& state, PlayerState const& next) {
    ArmMotion const at_now = armMotion(state);
    ArmMotion const at_next = armMotion(next);
    ASSERT_EQ(at_now.phase, at_next.phase) << "fixture must stay in one phase for the tick";
    double previous = at_now.progress;
    for (int quarter = 0; quarter <= 4; ++quarter) {
        ArmMotion const m = armMotion(subTickPoseState(state, k_tick * quarter / 4));
        ASSERT_EQ(m.phase, at_now.phase) << quarter;
        EXPECT_GE(m.progress, at_now.progress) << quarter;
        EXPECT_LE(m.progress, at_next.progress) << quarter;
        EXPECT_GE(m.progress, previous) << quarter;
        previous = m.progress;
    }
    EXPECT_LT(at_now.progress, at_next.progress) << "fixture must be mid-phase";
}

// The throw windup: charge_ns counts up toward k_arm_spinup_ns.
TEST(SubTickPoseStateTest, ArmWindupProgressBetweenTicksIsMonotoneInAhead) {
    ASSERT_GT(k_arm_spinup_ns, 4 * k_tick);
    PlayerState state;
    state.live.arm.item = ArmItem::k_grenade;
    state.live.arm.charge_ns = k_arm_spinup_ns / 2;
    PlayerState next = state;
    next.live.arm.charge_ns += k_tick;
    ASSERT_EQ(armMotion(state).phase, ArmPhase::k_windup);
    expectArmMotionBetweenTicks(state, next);
}

// The throw swing: the arm cooldown counts down from armFireCooldownNs(item).
TEST(SubTickPoseStateTest, ArmThrowProgressBetweenTicksIsMonotoneInAhead) {
    ASSERT_GT(k_arm_throw_swing_ns, 4 * k_tick);
    PlayerState state;
    state.live.arm.item = ArmItem::k_grenade;
    state.live.arm.cooldown_remaining =
        armFireCooldownNs(ArmItem::k_grenade) - k_arm_throw_swing_ns / 4;
    PlayerState next = state;
    next.live.arm.cooldown_remaining -= k_tick;
    ASSERT_EQ(armMotion(state).phase, ArmPhase::k_throw);
    expectArmMotionBetweenTicks(state, next);
}

// --- The retracting grapple's timer.

PlayerState grappleIn(GrapplePhase phase, NanosecondI64 remaining) {
    PlayerState state;
    state.live.grapple.phase = phase;
    state.live.grapple.remaining_ns = remaining;
    return state;
}

TEST(SubTickPoseStateTest, ARetractingGrappleTimerShrinksByAheadWhenItIsSmaller) {
    NanosecondI64 const ahead = k_tick / 3;
    PlayerState const out =
        subTickPoseState(grappleIn(GrapplePhase::k_retracting, 2 * k_tick), ahead);
    EXPECT_QUANTITY_EQ(2 * k_tick - ahead, out.live.grapple.remaining_ns);
    EXPECT_EQ(out.live.grapple.phase, GrapplePhase::k_retracting);
}

TEST(SubTickPoseStateTest, ARetractingGrappleTimerFloorsAtZeroWhenAheadIsLarger) {
    PlayerState const out =
        subTickPoseState(grappleIn(GrapplePhase::k_retracting, k_tick / 4), k_tick / 2);
    EXPECT_QUANTITY_EQ(0 * ns, out.live.grapple.remaining_ns);
}

TEST(SubTickPoseStateTest, ARetractingGrappleTimerIsUnchangedAtZeroAhead) {
    PlayerState const out =
        subTickPoseState(grappleIn(GrapplePhase::k_retracting, k_tick / 3), 0 * ns);
    EXPECT_QUANTITY_EQ(k_tick / 3, out.live.grapple.remaining_ns);
}

TEST(SubTickPoseStateTest, AGrappleTimerOutsideRetractIsCopiedUnchanged) {
    for (GrapplePhase const phase :
         {GrapplePhase::k_idle, GrapplePhase::k_flying, GrapplePhase::k_attached}) {
        PlayerState const out = subTickPoseState(grappleIn(phase, 3 * k_tick), k_tick / 2);
        EXPECT_QUANTITY_EQ(3 * k_tick, out.live.grapple.remaining_ns) << static_cast<int>(phase);
        EXPECT_EQ(out.live.grapple.phase, phase);
    }
}

// The other timers keep their rule while a grapple retracts.
TEST(SubTickPoseStateTest, TheOtherTimersShrinkAsBeforeWhileAGrappleRetracts) {
    PlayerState state = withTimers(3 * k_tick);
    state.live.grapple.phase = GrapplePhase::k_retracting;
    state.live.grapple.remaining_ns = 2 * k_tick;
    NanosecondI64 const ahead = k_tick / 2;
    PlayerState const out = subTickPoseState(state, ahead);
    expectShrinkingTimers(out, 3 * k_tick - ahead);
    EXPECT_QUANTITY_EQ(3 * k_tick + ahead, out.live.arm.charge_ns);
}

// grappleRopeGeometry (grapple_pose.hpp) of the drawn state: the rope end moves toward the hand
// monotonically as `ahead` grows within one tick.
TEST(SubTickPoseStateTest, RetractingRopeEndApproachesTheHandMonotonicallyInAhead) {
    NanosecondI64 const retract =
        extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract;
    ASSERT_GT(retract, 2 * k_tick);
    PlayerState state = grappleIn(GrapplePhase::k_retracting, retract / 2);
    state.live.grapple.anchor =
        Vec3Point<ExactLength>{exactLengthFromMm(4000), exactLengthFromMm(0), exactLengthFromMm(0)};
    Vec3<double> const hand{0.0, 0.0, 0.0};

    auto distance_to_hand = [&](NanosecondI64 ahead) {
        GrappleRope const rope = grappleRopeGeometry(subTickPoseState(state, ahead), {}, hand);
        EXPECT_EQ(rope.points_mm.size(), 2u);
        Vec3<double> const end = rope.points_mm.back();
        return std::sqrt(end.x * end.x + end.y * end.y + end.z * end.z);
    };
    double previous = distance_to_hand(0 * ns);
    for (int quarter = 1; quarter <= 4; ++quarter) {
        double const d = distance_to_hand(k_tick * quarter / 4);
        EXPECT_LT(d, previous) << quarter;
        previous = d;
    }
}

}  // namespace
}  // namespace unbound
