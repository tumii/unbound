#include "src/unbound/physics/melee_step.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/physics/authored_actions.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// melee_step.hpp's takeMelee, from the header: relations to the melee table only.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr suit::SuitType k_suit = suit::SuitType::k_light;
constexpr std::uint64_t k_id = 3;
constexpr std::int64_t k_now_ns = 1000 * k_physics_tick_ns;
TickPoint const k_now = tickFromNanos(k_now_ns);
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
constexpr auto k_melee_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
constexpr auto k_other_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

PlayerState agent() {
    PlayerState p;
    p.spawn.agent_id = k_id;
    p.spawn.suit_type = k_suit;
    p.live.vitals.energy = suit::describe(k_suit).energy;
    return p;
}

struct MeleeRun {
    MeleeTick tick;
    std::int32_t late_energy_spent = 0;
    std::int32_t energy = 0;
};

MeleeRun run(PlayerState const& prev, PlayerInputState const& input, WeaponType w,
             std::vector<AgentAction> const* actions = nullptr, bool held = false,
             std::uint8_t current = k_other_slot) {
    (void)w;
    AuthoredActions authored(actions, k_now, k_id);
    MeleeRun r;
    r.energy = prev.live.vitals.energy;
    r.tick = takeMelee(prev, input, held, current, authored, &r.late_energy_spent, &r.energy);
    return r;
}

PlayerState withMelee(WeaponType w) {
    PlayerState p = agent();
    p.spawn.loadout.weapons[k_melee_slot] = w;
    return p;
}

PlayerInputState meleePress(std::uint16_t yaw = 0, std::int16_t pitch = 0) {
    PlayerInputState in;
    in.intents.melee_pressed = true;
    in.controls.melee_held = true;
    in.controls.view_yaw = yaw;
    in.controls.view_pitch = pitch;
    return in;
}

AgentAction swingAt(std::int64_t tick_ns, std::uint16_t yaw, std::int16_t pitch,
                    std::uint64_t seq = 1) {
    AgentAction a;
    a.kind = ActionKind::k_melee_swing;
    a.tick = tickFromNanos(tick_ns);
    a.slot = k_melee_slot;
    a.seq = seq;
    a.basis.yaw = yaw;
    a.basis.pitch = pitch;
    return a;
}

TEST(TakeMeleeTest, MeleePressCommitsASwingAndLatchesTheAngles) {
    PlayerState const prev = withMelee(WeaponType::k_melee);
    MeleeRun const r = run(prev, meleePress(16384, -200), WeaponType::k_melee);
    EXPECT_TRUE(r.tick.commits);
    EXPECT_EQ(r.tick.swings, 1);
    EXPECT_QUANTITY_EQ(r.tick.swing, meleeOf(WeaponType::k_melee).swing);
    EXPECT_QUANTITY_EQ(r.tick.cooldown, meleeCooldown(WeaponType::k_melee));
    EXPECT_EQ(r.tick.swing_yaw, 16384);
    EXPECT_EQ(r.tick.swing_pitch, -200);
    EXPECT_TRUE(r.tick.locks_weapons);
    EXPECT_FALSE(r.tick.deployed);
}

TEST(TakeMeleeTest, FirePressCommitsOnlyWithTheMeleeSlotEquipped) {
    PlayerState const prev = withMelee(WeaponType::k_melee);
    PlayerInputState fire;
    fire.intents.fire_pressed = true;
    EXPECT_TRUE(run(prev, fire, WeaponType::k_melee, nullptr, false, k_melee_slot).tick.commits);
    EXPECT_FALSE(run(prev, fire, WeaponType::k_melee, nullptr, false, k_other_slot).tick.commits);
}

TEST(TakeMeleeTest, NoPressDecaysTheSwingAndCooldownAndKeepsTheAngles) {
    PlayerState prev = withMelee(WeaponType::k_melee);
    prev.live.melee.swing_remaining_ns = 5 * k_tick;
    prev.live.melee.cooldown_remaining = 1 * ns;
    prev.live.melee.swing_yaw = 77;
    prev.live.melee.swing_pitch = 9;
    MeleeRun const r = run(prev, PlayerInputState{}, WeaponType::k_melee);
    EXPECT_FALSE(r.tick.commits);
    EXPECT_QUANTITY_EQ(r.tick.swing, 4 * k_tick);
    EXPECT_QUANTITY_EQ(r.tick.cooldown, 0 * ns);
    EXPECT_EQ(r.tick.swing_yaw, 77);
    EXPECT_EQ(r.tick.swing_pitch, 9);
    EXPECT_TRUE(r.tick.locks_weapons);
}

TEST(TakeMeleeTest, PressOnCooldownIsRefusedAndAtItsEndCommits) {
    PlayerState prev = withMelee(WeaponType::k_melee);
    prev.live.melee.cooldown_remaining = 2 * k_tick;
    EXPECT_FALSE(run(prev, meleePress(), WeaponType::k_melee).tick.commits);
    prev.live.melee.cooldown_remaining = k_tick;
    EXPECT_TRUE(run(prev, meleePress(), WeaponType::k_melee).tick.commits);
}

TEST(TakeMeleeTest, ShortOfEnergyIsRefusedAndACommitPaysTheCost) {
    std::int32_t const cost = meleeOf(WeaponType::k_shock_lance).energy_cost;
    ASSERT_GT(cost, 0);
    PlayerState prev = withMelee(WeaponType::k_shock_lance);
    prev.live.vitals.energy = cost - 1;
    MeleeRun const poor = run(prev, meleePress(), WeaponType::k_shock_lance);
    EXPECT_FALSE(poor.tick.commits);
    EXPECT_EQ(poor.energy, cost - 1);

    prev.live.vitals.energy = cost;
    MeleeRun const r = run(prev, meleePress(), WeaponType::k_shock_lance);
    EXPECT_TRUE(r.tick.commits);
    EXPECT_EQ(r.energy, 0);
    EXPECT_EQ(r.late_energy_spent, 0);
}

TEST(TakeMeleeTest, DecidingStepDoesNotReadHeld) {
    PlayerState const prev = withMelee(WeaponType::k_melee);
    EXPECT_TRUE(run(prev, meleePress(), WeaponType::k_melee, nullptr, /*held=*/true).tick.commits);
}

TEST(TakeMeleeTest, AppliedStepIgnoresPressesAndCommitsAnInTimeSwingUnlessHeld) {
    PlayerState const prev = withMelee(WeaponType::k_melee);
    std::vector<AgentAction> const none;
    EXPECT_FALSE(run(prev, meleePress(), WeaponType::k_melee, &none).tick.commits);

    std::vector<AgentAction> const swing{swingAt(k_now_ns, 123, 45)};
    MeleeRun const r = run(prev, PlayerInputState{}, WeaponType::k_melee, &swing);
    EXPECT_TRUE(r.tick.commits);
    EXPECT_EQ(r.tick.swing_yaw, 123);
    EXPECT_EQ(r.tick.swing_pitch, 45);
    EXPECT_QUANTITY_EQ(r.tick.swing, meleeOf(WeaponType::k_melee).swing);

    EXPECT_FALSE(
        run(prev, PlayerInputState{}, WeaponType::k_melee, &swing, /*held=*/true).tick.commits);
}

TEST(TakeMeleeTest, InTimeSwingOnCooldownIsRefused) {
    PlayerState prev = withMelee(WeaponType::k_melee);
    prev.live.melee.cooldown_remaining = 3 * k_tick;
    std::vector<AgentAction> const swing{swingAt(k_now_ns, 0, 0)};
    EXPECT_FALSE(run(prev, PlayerInputState{}, WeaponType::k_melee, &swing).tick.commits);
}

TEST(TakeMeleeTest, LateSwingIsBackDatedAndNotGatedOnTheCooldown) {
    PlayerState prev = withMelee(WeaponType::k_melee);
    prev.live.melee.cooldown_remaining = 3 * k_tick;
    std::vector<AgentAction> const swing{swingAt(k_now_ns - 2 * k_physics_tick_ns, 11, 22)};
    MeleeRun const r = run(prev, PlayerInputState{}, WeaponType::k_melee, &swing);
    EXPECT_TRUE(r.tick.commits);
    EXPECT_GE(r.tick.swing, meleeOf(WeaponType::k_melee).swing - 2 * k_tick);
    EXPECT_LT(r.tick.swing, meleeOf(WeaponType::k_melee).swing);
    EXPECT_GE(r.tick.cooldown, meleeCooldown(WeaponType::k_melee) - 2 * k_tick);
    EXPECT_EQ(r.tick.swing_yaw, 11);
    EXPECT_EQ(r.tick.swing_pitch, 22);
    EXPECT_FALSE(
        run(prev, PlayerInputState{}, WeaponType::k_melee, &swing, /*held=*/true).tick.commits);
}

TEST(TakeMeleeTest, LateSwingCountsItsEnergy) {
    std::int32_t const cost = meleeOf(WeaponType::k_shock_lance).energy_cost;
    PlayerState prev = withMelee(WeaponType::k_shock_lance);
    prev.live.vitals.energy = cost;
    std::vector<AgentAction> const swing{swingAt(k_now_ns - k_physics_tick_ns, 0, 0)};
    MeleeRun const r = run(prev, PlayerInputState{}, WeaponType::k_shock_lance, &swing);
    EXPECT_TRUE(r.tick.commits);
    EXPECT_EQ(r.late_energy_spent, cost);
    EXPECT_EQ(r.energy, 0);
}

TEST(TakeMeleeTest, HoldToDeployStartsNoSwingAndStaysDeployedWhileTheLevelHolds) {
    ASSERT_TRUE(holdsToDeploy(WeaponType::k_speed_lance));
    PlayerState prev = withMelee(WeaponType::k_speed_lance);
    MeleeRun const commit = run(prev, meleePress(), WeaponType::k_speed_lance);
    ASSERT_TRUE(commit.tick.commits);
    EXPECT_QUANTITY_EQ(commit.tick.swing, 0 * ns);
    EXPECT_TRUE(commit.tick.deployed);
    EXPECT_TRUE(commit.tick.locks_weapons);

    prev.live.melee.deployed = true;
    prev.live.melee.cooldown_remaining = commit.tick.cooldown;
    PlayerInputState level;
    level.controls.melee_held = true;
    EXPECT_TRUE(run(prev, level, WeaponType::k_speed_lance).tick.deployed);
    PlayerInputState fire_level;
    fire_level.controls.fire_held = true;
    EXPECT_TRUE(run(prev, fire_level, WeaponType::k_speed_lance, nullptr, false, k_melee_slot)
                    .tick.deployed);
    EXPECT_FALSE(run(prev, fire_level, WeaponType::k_speed_lance).tick.deployed);
    MeleeRun const released = run(prev, PlayerInputState{}, WeaponType::k_speed_lance);
    EXPECT_FALSE(released.tick.deployed);
    EXPECT_FALSE(released.tick.locks_weapons);

    std::vector<AgentAction> const none;
    EXPECT_TRUE(run(prev, level, WeaponType::k_speed_lance, &none).tick.deployed);
}

TEST(TakeMeleeTest, AHeldKeyNeverRedeploysByItself) {
    PlayerState const prev = withMelee(WeaponType::k_speed_lance);
    PlayerInputState level;
    level.controls.melee_held = true;
    EXPECT_FALSE(run(prev, level, WeaponType::k_speed_lance).tick.deployed);
}

TEST(TakeMeleeTest, SwungWeaponIsNeverDeployed) {
    PlayerState prev = withMelee(WeaponType::k_melee);
    prev.live.melee.deployed = true;
    PlayerInputState level;
    level.controls.melee_held = true;
    EXPECT_FALSE(run(prev, level, WeaponType::k_melee).tick.deployed);
}

}  // namespace
}  // namespace unbound
