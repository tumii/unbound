/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/hand_weapons.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/physics/authored_actions.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// hand_weapons.hpp's slot, magazine and fire phases, from the header: relations to the weapon
// tables only, no tuning value restated.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr suit::SuitType k_suit = suit::SuitType::k_light;
constexpr std::uint64_t k_id = 3;
constexpr std::int64_t k_now_ns = 1000 * k_physics_tick_ns;
TickPoint const k_now = tickFromNanos(k_now_ns);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;

constexpr std::uint8_t k_pistol_slot = 1;    // the side-arm slot; the pistol by default
constexpr std::uint8_t k_auto_slot = 2;      // automatic, magazine, no spin-up
constexpr std::uint8_t k_chaingun_slot = 3;  // automatic with spin-up
constexpr std::uint8_t k_empty_slot = 4;
constexpr std::uint8_t k_arm_slot = 5;

PlayerState agent() {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = k_suit;
    p.spawn.loadout.weapons = {WeaponType::k_sword,     WeaponType::k_pistol,
                               WeaponType::k_impaler_s, WeaponType::k_chaingun_s,
                               WeaponType::k_none,      WeaponType::k_railgun};
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        p.live.slots.magazine_rounds[i] = magazineRounds(p.spawn.loadout.weapons[i]);
    }
    p.live.arm.items_ready = 2;
    p.live.vitals.energy = suit::describe(k_suit).energy;
    return p;
}

PlayerState equipped(std::uint8_t slot, WeaponType w = WeaponType::k_none) {
    PlayerState p = agent();
    if (w != WeaponType::k_none) {
        p.spawn.loadout.weapons[slot] = w;
        p.live.slots.magazine_rounds[slot] = magazineRounds(w);
    }
    p.live.slots.current = slot;
    return p;
}

AgentAction action(ActionKind kind, std::int64_t tick_ns, std::uint8_t slot, std::uint64_t seq) {
    AgentAction a;
    a.kind = kind;
    a.tick = tickFromNanos(tick_ns);
    a.slot = slot;
    a.seq = seq;
    return a;
}

PlayerInputState pressFire() {
    PlayerInputState in;
    in.controls.fire_held = true;
    in.intents.fire_pressed = true;
    return in;
}

struct HandRun {
    SlotsTick slots;
    FireTick fire;
    std::int32_t late_energy_spent = 0;
    std::int32_t energy = 0;
};

// The four phases in step()'s order.
HandRun runHand(PlayerState const& prev, PlayerInputState const& input,
                std::vector<AgentAction> const* actions, bool held = false,
                bool overcharged = false, bool melee_locks = false) {
    AuthoredActions authored(actions, k_now, k_id);
    HandRun r;
    r.energy = prev.live.vitals.energy;
    r.slots = takeSlotSwitch(prev, input, k_now, authored);
    decaySlotCooldowns(prev, k_now, &r.slots);
    takeMagazines(prev, input, held, authored, &r.slots);
    r.fire = takeFire(prev, input, held, overcharged, melee_locks, &r.slots, authored,
                      &r.late_energy_spent, &r.energy);
    return r;
}

// --- takeSlotSwitch ---

TEST(TakeSlotSwitchTest, NoSelectKeepsTheSlotAndItsStamp) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.switched_at = tickFromNanos(k_now_ns - 50 * k_physics_tick_ns);
    AuthoredActions authored(nullptr, k_now, k_id);
    SlotsTick const s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    EXPECT_EQ(s.current, k_pistol_slot);
    EXPECT_EQ(s.switched_at, prev.live.slots.switched_at);
    EXPECT_FALSE(s.switch_performed);
    EXPECT_FALSE(s.switch_triggered);
}

TEST(TakeSlotSwitchTest, SelectOfAnOccupiedSlotSwitchesAndStampsNow) {
    PlayerState prev = equipped(0);
    prev.live.slots.cooldown_remaining[k_auto_slot] = 7 * k_tick;
    PlayerInputState in;
    in.intents.select_slot = k_auto_slot;
    AuthoredActions authored(nullptr, k_now, k_id);
    SlotsTick const s = takeSlotSwitch(prev, in, k_now, authored);
    EXPECT_EQ(s.current, k_auto_slot);
    EXPECT_EQ(s.switched_at, k_now);
    EXPECT_TRUE(s.switch_performed);
    EXPECT_TRUE(s.switch_triggered);
    EXPECT_QUANTITY_EQ(s.cooldowns[k_auto_slot], 7 * k_tick);
    EXPECT_FALSE(s.manual_reload_started);
}

TEST(TakeSlotSwitchTest, SelectOfAnEmptyOrTheCurrentSlotIsRefused) {
    PlayerState const prev = equipped(k_pistol_slot);
    for (std::uint8_t const slot : {k_empty_slot, k_pistol_slot}) {
        PlayerInputState in;
        in.intents.select_slot = slot;
        AuthoredActions authored(nullptr, k_now, k_id);
        SlotsTick const s = takeSlotSwitch(prev, in, k_now, authored);
        EXPECT_EQ(s.current, k_pistol_slot) << int{slot};
        EXPECT_FALSE(s.switch_performed) << int{slot};
    }
}

TEST(TakeSlotSwitchTest, AppliedStepIgnoresTheSelectIntent) {
    PlayerState const prev = equipped(0);
    PlayerInputState in;
    in.intents.select_slot = k_pistol_slot;
    std::vector<AgentAction> const none;
    AuthoredActions authored(&none, k_now, k_id);
    SlotsTick const s = takeSlotSwitch(prev, in, k_now, authored);
    EXPECT_EQ(s.current, 0);
    EXPECT_FALSE(s.switch_performed);
}

TEST(TakeSlotSwitchTest, LateThenInTimeSwitchesChainAndTheLateOneIsBackDated) {
    PlayerState const prev = equipped(0);
    std::int64_t const late_ns = k_now_ns - 3 * k_physics_tick_ns;
    std::vector<AgentAction> const actions{
        action(ActionKind::k_slot_switch, late_ns, k_pistol_slot, 1)};
    AuthoredActions late_only(&actions, k_now, k_id);
    SlotsTick const s1 = takeSlotSwitch(prev, PlayerInputState{}, k_now, late_only);
    EXPECT_EQ(s1.current, k_pistol_slot);
    EXPECT_EQ(s1.switched_at, tickFromNanos(late_ns));

    std::vector<AgentAction> const chain{
        action(ActionKind::k_slot_switch, late_ns, k_pistol_slot, 1),
        action(ActionKind::k_slot_switch, k_now_ns, k_auto_slot, 2)};
    AuthoredActions authored(&chain, k_now, k_id);
    SlotsTick const s2 = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    EXPECT_EQ(s2.current, k_auto_slot);
    EXPECT_EQ(s2.switched_at, k_now);
    EXPECT_TRUE(s2.switch_triggered);
}

TEST(TakeSlotSwitchTest, AwayAndBackIsPerformedButNotTriggered) {
    PlayerState const prev = equipped(0);
    std::vector<AgentAction> const chain{
        action(ActionKind::k_slot_switch, k_now_ns - k_physics_tick_ns, k_pistol_slot, 1),
        action(ActionKind::k_slot_switch, k_now_ns, 0, 2)};
    AuthoredActions authored(&chain, k_now, k_id);
    SlotsTick const s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    EXPECT_EQ(s.current, 0);
    EXPECT_TRUE(s.switch_performed);
    EXPECT_FALSE(s.switch_triggered);
}

TEST(TakeSlotSwitchTest, LateSwitchToAnOccupiedSlotIsAdmittedOnTheChainNotOnTheRunningSlot) {
    // The second late switch names the slot the first one left: refused by the chained gate.
    PlayerState const prev = equipped(0);
    std::vector<AgentAction> const chain{
        action(ActionKind::k_slot_switch, k_now_ns - 2 * k_physics_tick_ns, k_pistol_slot, 1),
        action(ActionKind::k_slot_switch, k_now_ns - k_physics_tick_ns, k_pistol_slot, 2)};
    AuthoredActions authored(&chain, k_now, k_id);
    SlotsTick const s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    EXPECT_EQ(s.current, k_pistol_slot);
    EXPECT_EQ(s.switched_at, tickFromNanos(k_now_ns - 2 * k_physics_tick_ns));
}

// --- decaySlotCooldowns ---

TEST(DecaySlotCooldownsTest, EquippedSlotRecoversTwiceAsFastAsTheOthers) {
    PlayerState prev = equipped(k_pistol_slot);
    for (auto& c : prev.live.slots.cooldown_remaining) c = 100 * k_tick;
    AuthoredActions authored(nullptr, k_now, k_id);
    SlotsTick s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    decaySlotCooldowns(prev, k_now, &s);
    NanosecondI64 const equipped_loss = 100 * k_tick - s.cooldowns[k_pistol_slot];
    EXPECT_QUANTITY_EQ(equipped_loss, k_tick);
    for (std::uint8_t i = 0; i < k_inventory_slot_count; ++i) {
        if (i == k_pistol_slot) continue;
        EXPECT_QUANTITY_EQ(2 * (100 * k_tick - s.cooldowns[i]), equipped_loss) << int{i};
    }
}

TEST(DecaySlotCooldownsTest, NeverBelowZero) {
    PlayerState prev = equipped(k_pistol_slot);
    for (auto& c : prev.live.slots.cooldown_remaining) c = 1 * ns;
    AuthoredActions authored(nullptr, k_now, k_id);
    SlotsTick s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    decaySlotCooldowns(prev, k_now, &s);
    for (auto const c : s.cooldowns) EXPECT_QUANTITY_EQ(c, 0 * ns);
}

TEST(DecaySlotCooldownsTest, ASwitchRaisesTheEquippedSlotToTheSwitchDuration) {
    PlayerState const prev = equipped(0);
    PlayerInputState in;
    in.intents.select_slot = k_auto_slot;
    AuthoredActions authored(nullptr, k_now, k_id);
    SlotsTick s = takeSlotSwitch(prev, in, k_now, authored);
    decaySlotCooldowns(prev, k_now, &s);
    EXPECT_QUANTITY_EQ(s.cooldowns[k_auto_slot],
                       slotSwitchDuration(k_suit, prev.spawn.loadout.weapons,
                                          static_cast<InventorySlot>(k_auto_slot)));
}

TEST(DecaySlotCooldownsTest, ASwitchKeepsALargerRecoveredCooldown) {
    PlayerState prev = equipped(0);
    NanosecondI64 const duration = slotSwitchDuration(k_suit, prev.spawn.loadout.weapons,
                                                      static_cast<InventorySlot>(k_auto_slot));
    prev.live.slots.cooldown_remaining[k_auto_slot] = duration + 10 * k_tick;
    PlayerInputState in;
    in.intents.select_slot = k_auto_slot;
    AuthoredActions authored(nullptr, k_now, k_id);
    SlotsTick s = takeSlotSwitch(prev, in, k_now, authored);
    decaySlotCooldowns(prev, k_now, &s);
    EXPECT_QUANTITY_EQ(s.cooldowns[k_auto_slot], duration + 9 * k_tick);
}

TEST(DecaySlotCooldownsTest, ALateSwitchGatesForTheRemainderOfItsDuration) {
    PlayerState const prev = equipped(0);
    NanosecondI64 const duration = slotSwitchDuration(k_suit, prev.spawn.loadout.weapons,
                                                      static_cast<InventorySlot>(k_auto_slot));
    ASSERT_GT(duration, 2 * k_tick);
    std::vector<AgentAction> const actions{
        action(ActionKind::k_slot_switch, k_now_ns - 2 * k_physics_tick_ns, k_auto_slot, 1)};
    AuthoredActions authored(&actions, k_now, k_id);
    SlotsTick s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    decaySlotCooldowns(prev, k_now, &s);
    EXPECT_QUANTITY_EQ(s.cooldowns[k_auto_slot], duration - 2 * k_tick);
}

TEST(DecaySlotCooldownsTest, ALateSwitchOlderThanItsDurationDoesNotGate) {
    PlayerState const prev = equipped(0);
    NanosecondI64 const duration = slotSwitchDuration(k_suit, prev.spawn.loadout.weapons,
                                                      static_cast<InventorySlot>(k_auto_slot));
    std::vector<AgentAction> const actions{action(ActionKind::k_slot_switch,
                                                  k_now_ns - toNanos(duration) - k_physics_tick_ns,
                                                  k_auto_slot, 1)};
    AuthoredActions authored(&actions, k_now, k_id);
    SlotsTick s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    ASSERT_TRUE(s.switch_performed);
    decaySlotCooldowns(prev, k_now, &s);
    EXPECT_QUANTITY_EQ(s.cooldowns[k_auto_slot], 0 * ns);
}

TEST(DecaySlotCooldownsTest, ASwitchedSlotFiresFirstOnTheTickTheDurationEnds) {
    PlayerState prev = equipped(0);
    PlayerInputState select;
    select.intents.select_slot = k_pistol_slot;
    HandRun const first = runHand(prev, select, nullptr);
    ASSERT_EQ(first.slots.current, k_pistol_slot);
    std::int64_t const duration_ticks =
        toNanos(slotSwitchDuration(k_suit, prev.spawn.loadout.weapons,
                                   static_cast<InventorySlot>(k_pistol_slot))) /
        k_physics_tick_ns;
    // The tick of the switch fires nothing; later ticks are checked one by one.
    prev.live.slots.current = first.slots.current;
    prev.live.slots.switched_at = first.slots.switched_at;
    prev.live.slots.cooldown_remaining = first.slots.cooldowns;
    std::int64_t first_fire_tick = -1;
    for (std::int64_t k = 1; k <= duration_ticks + 2 && first_fire_tick < 0; ++k) {
        AuthoredActions authored(nullptr, tickFromNanos(k_now_ns + k * k_physics_tick_ns), k_id);
        TickPoint const now = tickFromNanos(k_now_ns + k * k_physics_tick_ns);
        SlotsTick s = takeSlotSwitch(prev, pressFire(), now, authored);
        decaySlotCooldowns(prev, now, &s);
        takeMagazines(prev, pressFire(), false, authored, &s);
        std::int32_t late = 0;
        std::int32_t energy = prev.live.vitals.energy;
        if (takeFire(prev, pressFire(), false, false, false, &s, authored, &late, &energy)
                .requested) {
            first_fire_tick = k;
        }
        prev.live.slots.cooldown_remaining = s.cooldowns;
    }
    EXPECT_EQ(first_fire_tick, duration_ticks);
}

// --- takeMagazines ---

TEST(TakeMagazinesTest, NonMagazineWeaponTicksToZeroAndCanFire) {
    PlayerState const prev = equipped(0);
    ASSERT_EQ(magazineRounds(WeaponType::k_sword), 0);
    AuthoredActions authored(nullptr, k_now, k_id);
    SlotsTick s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    decaySlotCooldowns(prev, k_now, &s);
    takeMagazines(prev, PlayerInputState{}, false, authored, &s);
    EXPECT_EQ(s.magazines[0].rounds, 0);
    EXPECT_QUANTITY_EQ(s.magazines[0].reload_remaining, 0 * ns);
    EXPECT_TRUE(s.magazines[0].can_fire);
}

TEST(TakeMagazinesTest, FiringTheLastRoundStartsTheReloadOnTheFollowingTick) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 1;
    HandRun const firing = runHand(prev, pressFire(), nullptr);
    ASSERT_TRUE(firing.fire.requested);
    EXPECT_EQ(firing.fire.magazine_rounds[k_pistol_slot], 0);
    EXPECT_QUANTITY_EQ(firing.fire.magazine_reload_remaining[k_pistol_slot], 0 * ns);

    prev.live.slots.magazine_rounds = firing.fire.magazine_rounds;
    prev.live.slots.magazine_reload_remaining = firing.fire.magazine_reload_remaining;
    prev.live.slots.cooldown_remaining = firing.slots.cooldowns;
    HandRun const next = runHand(prev, PlayerInputState{}, nullptr);
    EXPECT_QUANTITY_EQ(next.slots.magazines[k_pistol_slot].reload_remaining,
                       magazineReload(WeaponType::k_pistol));
    EXPECT_FALSE(next.slots.magazines[k_pistol_slot].can_fire);
}

TEST(TakeMagazinesTest, ReloadPressOnAFullMagazineStartsNothing) {
    PlayerState const prev = equipped(k_pistol_slot);
    PlayerInputState in;
    in.intents.reload_pressed = true;
    HandRun const r = runHand(prev, in, nullptr);
    EXPECT_FALSE(r.slots.manual_reload_started);
    EXPECT_QUANTITY_EQ(r.slots.magazines[k_pistol_slot].reload_remaining, 0 * ns);
    EXPECT_TRUE(r.slots.magazines[k_pistol_slot].can_fire);
}

TEST(TakeMagazinesTest, ReloadPressOnAPartialMagazineStartsTheReloadAndBlocksTheFire) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 1;
    PlayerInputState in = pressFire();
    in.intents.reload_pressed = true;
    HandRun const r = runHand(prev, in, nullptr);
    EXPECT_TRUE(r.slots.manual_reload_started);
    EXPECT_QUANTITY_EQ(r.slots.magazines[k_pistol_slot].reload_remaining,
                       magazineReload(WeaponType::k_pistol));
    EXPECT_FALSE(r.fire.requested);
}

TEST(TakeMagazinesTest, AppliedStepIgnoresTheReloadPress) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 1;
    PlayerInputState in;
    in.intents.reload_pressed = true;
    std::vector<AgentAction> const none;
    HandRun const r = runHand(prev, in, &none);
    EXPECT_FALSE(r.slots.manual_reload_started);
    EXPECT_QUANTITY_EQ(r.slots.magazines[k_pistol_slot].reload_remaining, 0 * ns);
}

TEST(TakeMagazinesTest, InTimeReloadStartsAFullReloadUnlessHeld) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 1;
    std::vector<AgentAction> const actions{
        action(ActionKind::k_reload, k_now_ns, k_pistol_slot, 1)};
    HandRun const r = runHand(prev, PlayerInputState{}, &actions);
    EXPECT_QUANTITY_EQ(r.slots.magazines[k_pistol_slot].reload_remaining,
                       magazineReload(WeaponType::k_pistol));
    EXPECT_FALSE(r.slots.magazines[k_pistol_slot].can_fire);

    HandRun const held = runHand(prev, PlayerInputState{}, &actions, /*held=*/true);
    EXPECT_QUANTITY_EQ(held.slots.magazines[k_pistol_slot].reload_remaining, 0 * ns);
}

TEST(TakeMagazinesTest, InTimeReloadOfANonCurrentSlotIsRefused) {
    PlayerState prev = equipped(0);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 1;
    std::vector<AgentAction> const actions{
        action(ActionKind::k_reload, k_now_ns, k_pistol_slot, 1)};
    AuthoredActions authored(&actions, k_now, k_id);
    SlotsTick s = takeSlotSwitch(prev, PlayerInputState{}, k_now, authored);
    decaySlotCooldowns(prev, k_now, &s);
    takeMagazines(prev, PlayerInputState{}, false, authored, &s);
    EXPECT_TRUE(authored.performed().empty());
    EXPECT_EQ(s.magazines[k_pistol_slot].rounds, 1);
    EXPECT_FALSE(s.manual_reload_started);
}

TEST(TakeMagazinesTest, LateReloadBackDatedPastTheFullReloadCompletesAndRefills) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 1;
    std::int64_t const back = toNanos(magazineReload(WeaponType::k_pistol)) + k_physics_tick_ns;
    std::vector<AgentAction> const actions{
        action(ActionKind::k_reload, k_now_ns - back, k_pistol_slot, 1)};
    HandRun const r = runHand(prev, PlayerInputState{}, &actions);
    EXPECT_EQ(r.slots.magazines[k_pistol_slot].rounds, magazineRounds(WeaponType::k_pistol));
    EXPECT_QUANTITY_EQ(r.slots.magazines[k_pistol_slot].reload_remaining, 0 * ns);
    EXPECT_TRUE(r.slots.magazines[k_pistol_slot].can_fire);
}

TEST(TakeMagazinesTest, LateReloadIsLessTheLagAndRefusedWhenHeld) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 1;
    std::vector<AgentAction> const actions{
        action(ActionKind::k_reload, k_now_ns - 2 * k_physics_tick_ns, k_pistol_slot, 1)};
    HandRun const r = runHand(prev, PlayerInputState{}, &actions);
    EXPECT_QUANTITY_EQ(r.slots.magazines[k_pistol_slot].reload_remaining,
                       magazineReload(WeaponType::k_pistol) - 2 * k_tick);

    HandRun const held = runHand(prev, PlayerInputState{}, &actions, /*held=*/true);
    EXPECT_QUANTITY_EQ(held.slots.magazines[k_pistol_slot].reload_remaining, 0 * ns);
}

// --- takeFire ---

TEST(TakeFireTest, SemiAutomaticFiresOnThePressEdgeOnly) {
    ASSERT_FALSE(weapon::describe(WeaponType::k_thumper).firing.automatic);
    ASSERT_TRUE(weaponSpinup(WeaponType::k_thumper) == 0 * ns);
    ASSERT_EQ(weapon::fireEnergyCost(WeaponType::k_thumper), 0);
    PlayerState const prev = equipped(k_pistol_slot, WeaponType::k_thumper);
    PlayerInputState held_only;
    held_only.controls.fire_held = true;
    EXPECT_FALSE(runHand(prev, held_only, nullptr).fire.requested);
    HandRun const r = runHand(prev, pressFire(), nullptr);
    EXPECT_TRUE(r.fire.requested);
    EXPECT_EQ(r.fire.fired_weapon, WeaponType::k_thumper);
    EXPECT_QUANTITY_EQ(r.slots.cooldowns[k_pistol_slot],
                       firingPropertiesForWeapon(WeaponType::k_thumper).fire_cooldown);
}

TEST(TakeFireTest, AutomaticFiresWhileHeld) {
    ASSERT_TRUE(weapon::describe(WeaponType::k_impaler_s).firing.automatic);
    ASSERT_TRUE(weaponSpinup(WeaponType::k_impaler_s) == 0 * ns);
    ASSERT_EQ(weapon::fireEnergyCost(WeaponType::k_impaler_s), 0);
    PlayerState const prev = equipped(k_auto_slot);
    PlayerInputState held_only;
    held_only.controls.fire_held = true;
    EXPECT_TRUE(runHand(prev, held_only, nullptr).fire.requested);
    EXPECT_FALSE(runHand(prev, PlayerInputState{}, nullptr).fire.requested);
}

TEST(TakeFireTest, MeleeLockRefuses) {
    PlayerState const prev = equipped(k_pistol_slot);
    EXPECT_FALSE(
        runHand(prev, pressFire(), nullptr, false, false, /*melee_locks=*/true).fire.requested);
}

TEST(TakeFireTest, EmptyMagazineRefuses) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 0;
    EXPECT_FALSE(runHand(prev, pressFire(), nullptr).fire.requested);
}

TEST(TakeFireTest, RunningCooldownRefuses) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.cooldown_remaining[k_pistol_slot] = 5 * k_tick;
    EXPECT_FALSE(runHand(prev, pressFire(), nullptr).fire.requested);
}

TEST(TakeFireTest, SpinBelowSpinupRefusesAndTheFirstRoundLeavesOnTheSpinupTick) {
    NanosecondI64 const spinup = weaponSpinup(WeaponType::k_chaingun_s);
    ASSERT_GT(spinup, 0 * ns);
    std::int64_t const spin_ticks = toNanos(spinup) / k_physics_tick_ns;
    PlayerState prev = equipped(k_chaingun_slot);
    PlayerInputState in;
    in.controls.fire_held = true;
    std::int64_t first = -1;
    for (std::int64_t k = 1; k <= spin_ticks + 1 && first < 0; ++k) {
        HandRun const r = runHand(prev, in, nullptr);
        EXPECT_LE(r.fire.spin, spinup);
        if (r.fire.requested) first = k;
        prev.live.slots.spin_ns = r.fire.spin;
    }
    EXPECT_EQ(first, spin_ticks);
}

TEST(TakeFireTest, SpinDecaysWithoutFireAndRestartsOnASwitch) {
    ASSERT_GE(weaponSpinup(WeaponType::k_chaingun_s), 6 * k_tick);
    PlayerState prev = equipped(k_chaingun_slot);
    prev.live.slots.spin_ns = 5 * k_tick;
    EXPECT_QUANTITY_EQ(runHand(prev, PlayerInputState{}, nullptr).fire.spin, 4 * k_tick);
    PlayerInputState in;
    in.controls.fire_held = true;
    EXPECT_QUANTITY_EQ(runHand(prev, in, nullptr, /*held=*/true).fire.spin, 4 * k_tick);
    std::vector<AgentAction> const none;
    EXPECT_QUANTITY_EQ(runHand(prev, in, &none).fire.spin, 6 * k_tick);

    PlayerState away = equipped(k_auto_slot);
    away.live.slots.spin_ns = 5 * k_tick;
    PlayerInputState sel = in;
    sel.intents.select_slot = k_chaingun_slot;
    EXPECT_QUANTITY_EQ(runHand(away, sel, nullptr).fire.spin, k_tick);
}

TEST(TakeFireTest, TooLittleEnergyRefusesAndAFirePaysItsCostOnce) {
    std::int32_t const cost = weapon::fireEnergyCost(WeaponType::k_boom_blaster);
    ASSERT_GT(cost, 0);
    PlayerState prev = equipped(k_auto_slot, WeaponType::k_boom_blaster);
    prev.live.vitals.energy = cost + 1;
    HandRun const r = runHand(prev, pressFire(), nullptr);
    ASSERT_TRUE(r.fire.requested);
    EXPECT_EQ(r.energy, 1);
    EXPECT_EQ(r.late_energy_spent, 0);

    prev.live.vitals.energy = cost - 1;
    HandRun const poor = runHand(prev, pressFire(), nullptr);
    EXPECT_FALSE(poor.fire.requested);
    EXPECT_EQ(poor.energy, cost - 1);
}

TEST(TakeFireTest, OverchargeRefusesTheArmSlotOnly) {
    PlayerState const arm = equipped(k_arm_slot);
    EXPECT_TRUE(runHand(arm, pressFire(), nullptr).fire.requested);
    EXPECT_FALSE(runHand(arm, pressFire(), nullptr, false, /*overcharged=*/true).fire.requested);
    PlayerState const hand = equipped(k_pistol_slot);
    EXPECT_TRUE(runHand(hand, pressFire(), nullptr, false, /*overcharged=*/true).fire.requested);
}

TEST(TakeFireTest, RailgunSpendsAPouchItemAndAnEmptyPouchRefuses) {
    PlayerState arm = equipped(k_arm_slot);
    HandRun const r = runHand(arm, pressFire(), nullptr);
    ASSERT_TRUE(r.fire.requested);
    EXPECT_EQ(r.fire.railgun_rounds_spent, 1);
    arm.live.arm.items_ready = 0;
    EXPECT_FALSE(runHand(arm, pressFire(), nullptr).fire.requested);
}

TEST(TakeFireTest, DecidingStepIgnoresHeld) {
    PlayerState const prev = equipped(k_pistol_slot);
    EXPECT_TRUE(runHand(prev, pressFire(), nullptr, /*held=*/true).fire.requested);
}

TEST(TakeFireTest, AppliedStepFiresOnlyAnInTimeActionOfTheCurrentSlot) {
    PlayerState const prev = equipped(k_pistol_slot);
    std::vector<AgentAction> const none;
    EXPECT_FALSE(runHand(prev, pressFire(), &none).fire.requested);

    std::vector<AgentAction> const fire{action(ActionKind::k_fire, k_now_ns, k_pistol_slot, 1)};
    EXPECT_TRUE(runHand(prev, PlayerInputState{}, &fire).fire.requested);
    EXPECT_FALSE(runHand(prev, PlayerInputState{}, &fire, /*held=*/true).fire.requested);

    std::vector<AgentAction> const other{action(ActionKind::k_fire, k_now_ns, k_auto_slot, 1)};
    EXPECT_FALSE(runHand(prev, PlayerInputState{}, &other).fire.requested);
}

TEST(TakeFireTest, LateFireSkipsMeleeLockCooldownAndOverchargeButNotHeld) {
    PlayerState prev = equipped(k_arm_slot);
    prev.live.slots.cooldown_remaining[k_pistol_slot] = 50 * k_tick;
    std::vector<AgentAction> const fire{
        action(ActionKind::k_fire, k_now_ns - 2 * k_physics_tick_ns, k_pistol_slot, 1)};
    HandRun const r = runHand(prev, PlayerInputState{}, &fire, false, /*overcharged=*/true,
                              /*melee_locks=*/true);
    EXPECT_FALSE(r.fire.requested);
    EXPECT_EQ(r.fire.fired_weapon, WeaponType::k_pistol);
    EXPECT_EQ(r.fire.magazine_rounds[k_pistol_slot], magazineRounds(WeaponType::k_pistol) - 1);
    EXPECT_GE(r.slots.cooldowns[k_pistol_slot],
              firingPropertiesForWeapon(WeaponType::k_pistol).fire_cooldown - 2 * k_tick);

    HandRun const held = runHand(prev, PlayerInputState{}, &fire, /*held=*/true);
    EXPECT_EQ(held.fire.fired_weapon, WeaponType::k_none);
}

TEST(TakeFireTest, LateFireOfAnEmptyMagazineOrANonProjectileWeaponIsRefused) {
    PlayerState prev = equipped(k_pistol_slot);
    prev.live.slots.magazine_rounds[k_pistol_slot] = 0;
    std::vector<AgentAction> const empty{
        action(ActionKind::k_fire, k_now_ns - k_physics_tick_ns, k_pistol_slot, 1)};
    EXPECT_EQ(runHand(prev, PlayerInputState{}, &empty).fire.fired_weapon, WeaponType::k_none);

    ASSERT_EQ(weapon::projectile(WeaponType::k_sword), weapon::ProjectileType::k_none);
    std::vector<AgentAction> const blade{
        action(ActionKind::k_fire, k_now_ns - k_physics_tick_ns, 0, 1)};
    EXPECT_EQ(runHand(equipped(k_pistol_slot), PlayerInputState{}, &blade).fire.fired_weapon,
              WeaponType::k_none);
}

TEST(TakeFireTest, LateFireCountsItsEnergyAndShortEnergyRefuses) {
    std::int32_t const cost = weapon::fireEnergyCost(WeaponType::k_boom_blaster);
    PlayerState prev = equipped(k_pistol_slot);
    prev.spawn.loadout.weapons[k_auto_slot] = WeaponType::k_boom_blaster;
    prev.live.slots.magazine_rounds[k_auto_slot] = magazineRounds(WeaponType::k_boom_blaster);
    prev.live.vitals.energy = cost;
    std::vector<AgentAction> const fire{
        action(ActionKind::k_fire, k_now_ns - k_physics_tick_ns, k_auto_slot, 1)};
    HandRun const r = runHand(prev, PlayerInputState{}, &fire);
    EXPECT_EQ(r.fire.fired_weapon, WeaponType::k_boom_blaster);
    EXPECT_EQ(r.late_energy_spent, cost);
    EXPECT_EQ(r.energy, 0);

    prev.live.vitals.energy = cost - 1;
    EXPECT_EQ(runHand(prev, PlayerInputState{}, &fire).fire.fired_weapon, WeaponType::k_none);
}

// --- takeFire: only a weapon that fires rounds fires ---

TEST(TakeFireTest, TheCurrentMeleeSlotRecordsNoFireOnEitherStep) {
    PlayerState const prev = equipped(0);
    ASSERT_EQ(prev.spawn.loadout.weapons[0], WeaponType::k_sword);
    HandRun const decided = runHand(prev, pressFire(), nullptr);
    EXPECT_FALSE(decided.fire.requested);
    EXPECT_EQ(decided.fire.fired_weapon, WeaponType::k_none);
    std::vector<AgentAction> const in_time{action(ActionKind::k_fire, k_now_ns, 0, 1)};
    HandRun const applied = runHand(prev, PlayerInputState{}, &in_time);
    EXPECT_FALSE(applied.fire.requested);
    EXPECT_EQ(applied.fire.fired_weapon, WeaponType::k_none);
}

TEST(TakeFireTest, AnEmptyCurrentSlotRecordsNoFireOnEitherStep) {
    PlayerState const prev = equipped(k_empty_slot);
    HandRun const decided = runHand(prev, pressFire(), nullptr);
    EXPECT_FALSE(decided.fire.requested);
    EXPECT_EQ(decided.fire.fired_weapon, WeaponType::k_none);
    std::vector<AgentAction> const in_time{action(ActionKind::k_fire, k_now_ns, k_empty_slot, 1)};
    HandRun const applied = runHand(prev, PlayerInputState{}, &in_time);
    EXPECT_FALSE(applied.fire.requested);
    EXPECT_EQ(applied.fire.fired_weapon, WeaponType::k_none);
}

TEST(TakeFireTest, ADiscLauncherFiresWithTheBucklerUp) {
    PlayerState prev = equipped(k_auto_slot, WeaponType::k_disc_launcher_s);
    prev.spawn.loadout.weapons[0] = WeaponType::k_buckler;
    prev.live.melee.deployed = true;
    prev.live.melee.deployed_at = tickFromNanos(k_now_ns - 10 * k_physics_tick_ns);
    HandRun const r = runHand(prev, pressFire(), nullptr);
    EXPECT_TRUE(r.fire.requested);
    EXPECT_EQ(r.fire.fired_weapon, WeaponType::k_disc_launcher_s);
}

}  // namespace
}  // namespace unbound
