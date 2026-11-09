#include "src/unbound/physics/melee_step.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/authored_actions.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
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

MeleeRun run(PlayerState const& prev, PlayerInputState const& input,
             std::vector<AgentAction> const* actions = nullptr, bool held = false,
             std::uint8_t current = k_other_slot) {
    AuthoredActions authored(actions, k_now, k_id);
    MeleeRun r;
    r.energy = prev.live.vitals.energy;
    r.tick =
        takeMelee(prev, input, held, current, k_now, authored, &r.late_energy_spent, &r.energy);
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
    PlayerState const prev = withMelee(WeaponType::k_sword);
    MeleeRun const r = run(prev, meleePress(16384, -200));
    EXPECT_TRUE(r.tick.commits);
    EXPECT_EQ(r.tick.swings, 1);
    EXPECT_QUANTITY_EQ(r.tick.swing, meleeOf(WeaponType::k_sword).swing);
    EXPECT_QUANTITY_EQ(r.tick.cooldown, meleeCooldown(WeaponType::k_sword));
    EXPECT_EQ(r.tick.swing_yaw, 16384);
    EXPECT_EQ(r.tick.swing_pitch, -200);
    EXPECT_TRUE(r.tick.locks_weapons);
    EXPECT_FALSE(r.tick.deployed);
}

TEST(TakeMeleeTest, FirePressCommitsOnlyWithTheMeleeSlotEquipped) {
    PlayerState const prev = withMelee(WeaponType::k_sword);
    PlayerInputState fire;
    fire.intents.fire_pressed = true;
    EXPECT_TRUE(run(prev, fire, nullptr, false, k_melee_slot).tick.commits);
    EXPECT_FALSE(run(prev, fire, nullptr, false, k_other_slot).tick.commits);
}

TEST(TakeMeleeTest, NoPressDecaysTheSwingAndCooldownAndKeepsTheAngles) {
    PlayerState prev = withMelee(WeaponType::k_sword);
    prev.live.melee.swing_remaining_ns = 5 * k_tick;
    prev.live.melee.cooldown_remaining = 1 * ns;
    prev.live.melee.swing_yaw = 77;
    prev.live.melee.swing_pitch = 9;
    MeleeRun const r = run(prev, PlayerInputState{});
    EXPECT_FALSE(r.tick.commits);
    EXPECT_QUANTITY_EQ(r.tick.swing, 4 * k_tick);
    EXPECT_QUANTITY_EQ(r.tick.cooldown, 0 * ns);
    EXPECT_EQ(r.tick.swing_yaw, 77);
    EXPECT_EQ(r.tick.swing_pitch, 9);
    EXPECT_TRUE(r.tick.locks_weapons);
}

TEST(TakeMeleeTest, PressOnCooldownIsRefusedAndAtItsEndCommits) {
    PlayerState prev = withMelee(WeaponType::k_sword);
    prev.live.melee.cooldown_remaining = 2 * k_tick;
    EXPECT_FALSE(run(prev, meleePress()).tick.commits);
    prev.live.melee.cooldown_remaining = k_tick;
    EXPECT_TRUE(run(prev, meleePress()).tick.commits);
}

TEST(TakeMeleeTest, ShortOfEnergyIsRefusedAndACommitPaysTheCost) {
    std::int32_t const cost = meleeOf(WeaponType::k_shock_baton).energy_cost;
    ASSERT_GT(cost, 0);
    PlayerState prev = withMelee(WeaponType::k_shock_baton);
    prev.live.vitals.energy = cost - 1;
    MeleeRun const poor = run(prev, meleePress());
    EXPECT_FALSE(poor.tick.commits);
    EXPECT_EQ(poor.energy, cost - 1);

    prev.live.vitals.energy = cost;
    MeleeRun const r = run(prev, meleePress());
    EXPECT_TRUE(r.tick.commits);
    EXPECT_EQ(r.energy, 0);
    EXPECT_EQ(r.late_energy_spent, 0);
}

TEST(TakeMeleeTest, DecidingStepDoesNotReadHeld) {
    PlayerState const prev = withMelee(WeaponType::k_sword);
    EXPECT_TRUE(run(prev, meleePress(), nullptr, /*held=*/true).tick.commits);
}

TEST(TakeMeleeTest, AppliedStepIgnoresPressesAndCommitsAnInTimeSwingUnlessHeld) {
    PlayerState const prev = withMelee(WeaponType::k_sword);
    std::vector<AgentAction> const none;
    EXPECT_FALSE(run(prev, meleePress(), &none).tick.commits);

    std::vector<AgentAction> const swing{swingAt(k_now_ns, 123, 45)};
    MeleeRun const r = run(prev, PlayerInputState{}, &swing);
    EXPECT_TRUE(r.tick.commits);
    EXPECT_EQ(r.tick.swing_yaw, 123);
    EXPECT_EQ(r.tick.swing_pitch, 45);
    EXPECT_QUANTITY_EQ(r.tick.swing, meleeOf(WeaponType::k_sword).swing);

    EXPECT_FALSE(run(prev, PlayerInputState{}, &swing, /*held=*/true).tick.commits);
}

TEST(TakeMeleeTest, InTimeSwingOnCooldownIsRefused) {
    PlayerState prev = withMelee(WeaponType::k_sword);
    prev.live.melee.cooldown_remaining = 3 * k_tick;
    std::vector<AgentAction> const swing{swingAt(k_now_ns, 0, 0)};
    EXPECT_FALSE(run(prev, PlayerInputState{}, &swing).tick.commits);
}

TEST(TakeMeleeTest, LateSwingIsBackDatedAndNotGatedOnTheCooldown) {
    PlayerState prev = withMelee(WeaponType::k_sword);
    prev.live.melee.cooldown_remaining = 3 * k_tick;
    std::vector<AgentAction> const swing{swingAt(k_now_ns - 2 * k_physics_tick_ns, 11, 22)};
    MeleeRun const r = run(prev, PlayerInputState{}, &swing);
    EXPECT_TRUE(r.tick.commits);
    EXPECT_GE(r.tick.swing, meleeOf(WeaponType::k_sword).swing - 2 * k_tick);
    EXPECT_GE(r.tick.cooldown, meleeCooldown(WeaponType::k_sword) - 2 * k_tick);
    EXPECT_EQ(r.tick.swing_yaw, 11);
    EXPECT_EQ(r.tick.swing_pitch, 22);
    EXPECT_FALSE(run(prev, PlayerInputState{}, &swing, /*held=*/true).tick.commits);
}

TEST(TakeMeleeTest, LateSwingCountsItsEnergy) {
    std::int32_t const cost = meleeOf(WeaponType::k_shock_baton).energy_cost;
    PlayerState prev = withMelee(WeaponType::k_shock_baton);
    prev.live.vitals.energy = cost;
    std::vector<AgentAction> const swing{swingAt(k_now_ns - k_physics_tick_ns, 0, 0)};
    MeleeRun const r = run(prev, PlayerInputState{}, &swing);
    EXPECT_TRUE(r.tick.commits);
    EXPECT_EQ(r.late_energy_spent, cost);
    EXPECT_EQ(r.energy, 0);
}

TEST(TakeMeleeTest, HoldToDeployStartsNoSwingAndStaysDeployedWhileTheLevelHolds) {
    ASSERT_TRUE(holdsToDeploy(WeaponType::k_speed_lance));
    PlayerState prev = withMelee(WeaponType::k_speed_lance);
    MeleeRun const commit = run(prev, meleePress());
    ASSERT_TRUE(commit.tick.commits);
    EXPECT_QUANTITY_EQ(commit.tick.swing, 0 * ns);
    EXPECT_TRUE(commit.tick.deployed);
    EXPECT_TRUE(commit.tick.locks_weapons);

    prev.live.melee.deployed = true;
    prev.live.melee.cooldown_remaining = commit.tick.cooldown;
    PlayerInputState level;
    level.controls.melee_held = true;
    EXPECT_TRUE(run(prev, level).tick.deployed);
    PlayerInputState fire_level;
    fire_level.controls.fire_held = true;
    EXPECT_TRUE(run(prev, fire_level, nullptr, false, k_melee_slot).tick.deployed);
    EXPECT_FALSE(run(prev, fire_level).tick.deployed);
    MeleeRun const released = run(prev, PlayerInputState{});
    EXPECT_FALSE(released.tick.deployed);
    EXPECT_FALSE(released.tick.locks_weapons);

    std::vector<AgentAction> const none;
    EXPECT_TRUE(run(prev, level, &none).tick.deployed);
}

TEST(TakeMeleeTest, AHeldKeyNeverRedeploysByItself) {
    PlayerState const prev = withMelee(WeaponType::k_speed_lance);
    PlayerInputState level;
    level.controls.melee_held = true;
    EXPECT_FALSE(run(prev, level).tick.deployed);
}

TEST(TakeMeleeTest, ANonMeleeWeaponInTheMeleeSlotSwingsWithTheBlade) {
    ASSERT_EQ(meleeWeapon(WeaponType::k_none), WeaponType::k_sword);
    PlayerState const prev = withMelee(WeaponType::k_none);
    MeleeRun const r = run(prev, meleePress());
    ASSERT_TRUE(r.tick.commits);
    EXPECT_QUANTITY_EQ(r.tick.swing, meleeOf(WeaponType::k_sword).swing);
    EXPECT_QUANTITY_EQ(r.tick.cooldown, meleeCooldown(WeaponType::k_sword));
    EXPECT_FALSE(r.tick.deployed);
}

TEST(TakeMeleeTest, SwungWeaponIsNeverDeployed) {
    PlayerState prev = withMelee(WeaponType::k_sword);
    prev.live.melee.deployed = true;
    PlayerInputState level;
    level.controls.melee_held = true;
    EXPECT_FALSE(run(prev, level).tick.deployed);
}

// ---- deployed_at: the tick of the latest hold-to-deploy commit ----

TickPoint const k_earlier = tickFromNanos(k_now_ns - 50 * k_physics_tick_ns);

TEST(TakeMeleeDeployedAtTest, DecidingCommitStampsNow) {
    for (std::optional<TickPoint> const before :
         {std::optional<TickPoint>{}, std::optional{k_earlier}}) {
        PlayerState prev = withMelee(WeaponType::k_speed_lance);
        prev.live.melee.deployed_at = before;
        MeleeRun const r = run(prev, meleePress());
        ASSERT_TRUE(r.tick.commits);
        EXPECT_EQ(r.tick.deployed_at, std::optional{k_now});
    }
}

TEST(TakeMeleeDeployedAtTest, PressOnCooldownLeavesItUnchanged) {
    for (std::optional<TickPoint> const before :
         {std::optional<TickPoint>{}, std::optional{k_earlier}}) {
        PlayerState prev = withMelee(WeaponType::k_speed_lance);
        prev.live.melee.cooldown_remaining = 3 * k_tick;
        prev.live.melee.deployed_at = before;
        MeleeRun const r = run(prev, meleePress());
        ASSERT_FALSE(r.tick.commits);
        EXPECT_EQ(r.tick.deployed_at, before);
    }
}

TEST(TakeMeleeDeployedAtTest, HeldLevelAndReleaseKeepTheCommitTick) {
    PlayerState prev = withMelee(WeaponType::k_speed_lance);
    MeleeRun const commit = run(prev, meleePress());
    ASSERT_TRUE(commit.tick.commits);
    prev.live.melee.deployed = commit.tick.deployed;
    prev.live.melee.deployed_at = commit.tick.deployed_at;
    prev.live.melee.cooldown_remaining = commit.tick.cooldown;

    PlayerInputState level;
    level.controls.melee_held = true;
    MeleeRun const held = run(prev, level);
    EXPECT_TRUE(held.tick.deployed);
    EXPECT_EQ(held.tick.deployed_at, commit.tick.deployed_at);

    MeleeRun const released = run(prev, PlayerInputState{});
    EXPECT_FALSE(released.tick.deployed);
    EXPECT_EQ(released.tick.deployed_at, commit.tick.deployed_at);
}

TEST(TakeMeleeDeployedAtTest, LateSwingStampsItsOwnTick) {
    std::int64_t const k = 2;
    ASSERT_LE(k, k_action_late_window_ticks);
    PlayerState const prev = withMelee(WeaponType::k_speed_lance);
    std::vector<AgentAction> const late{swingAt(k_now_ns - k * k_physics_tick_ns, 0, 0)};
    MeleeRun const r = run(prev, PlayerInputState{}, &late);
    ASSERT_TRUE(r.tick.commits);
    EXPECT_EQ(r.tick.deployed_at, std::optional{tickFromNanos(k_now_ns - k * k_physics_tick_ns)});
}

TEST(TakeMeleeDeployedAtTest, InTimeSwingStampsNow) {
    PlayerState prev = withMelee(WeaponType::k_speed_lance);
    prev.live.melee.deployed_at = k_earlier;
    std::vector<AgentAction> const swing{swingAt(k_now_ns, 0, 0)};
    MeleeRun const r = run(prev, PlayerInputState{}, &swing);
    ASSERT_TRUE(r.tick.commits);
    EXPECT_EQ(r.tick.deployed_at, std::optional{k_now});
}

// A late and an in-time lance swing both admitted on one tick cannot be built: the late swing
// raises the cooldown to meleeCooldown(k_speed_lance) - lag, which stays above 0 for every lag the
// late window allows, so the in-time one is refused by the documented gate.

TEST(TakeMeleeDeployedAtTest, SwungWeaponCommitLeavesItUnchanged) {
    for (std::optional<TickPoint> const before :
         {std::optional<TickPoint>{}, std::optional{k_earlier}}) {
        PlayerState prev = withMelee(WeaponType::k_sword);
        prev.live.melee.deployed_at = before;
        MeleeRun const r = run(prev, meleePress());
        ASSERT_TRUE(r.tick.commits);
        EXPECT_EQ(r.tick.deployed_at, before);
    }
}

// ---- the buckler: deploy gate on every commit path, no weapon lock ----

// A buckler wielder with `energy` in the pool, a pistol in slot 1 (the current slot), no timers.
PlayerState buckler(std::int32_t energy) {
    PlayerState p = withMelee(WeaponType::k_buckler);
    p.spawn.loadout.weapons[k_other_slot] = WeaponType::k_pistol;
    p.live.slots.magazine_rounds[k_other_slot] = magazineRounds(WeaponType::k_pistol);
    p.live.slots.current = k_other_slot;
    p.live.vitals.energy = energy;
    return p;
}

// The smallest pool the buckler's gate passes with: positive and covering its cost.
std::int32_t bucklerMinEnergy() { return std::max(1, meleeOf(WeaponType::k_buckler).energy_cost); }

// `prev` reloading its current pistol (the left hand busy with a magazine change).
PlayerState reloading(PlayerState p) {
    p.live.slots.magazine_reload_remaining[k_other_slot] = magazineReload(WeaponType::k_pistol);
    return p;
}

// takeMelee with `*late_energy_spent` entering at `spent` (what earlier phases' late actions
// already took this tick).
MeleeRun runSpent(PlayerState const& prev, PlayerInputState const& input,
                  std::vector<AgentAction> const* actions, std::int32_t spent) {
    AuthoredActions authored(actions, k_now, k_id);
    MeleeRun r;
    r.late_energy_spent = spent;
    r.energy = prev.live.vitals.energy;
    r.tick = takeMelee(prev, input, false, k_other_slot, k_now, authored, &r.late_energy_spent,
                       &r.energy);
    return r;
}

TEST(TakeMeleeBucklerTest, DecidingPressAtAnEmptyPoolDoesNotCommit) {
    MeleeRun const r = run(buckler(0), meleePress());
    EXPECT_FALSE(r.tick.commits);
    EXPECT_FALSE(r.tick.deployed);
    EXPECT_QUANTITY_EQ(r.tick.cooldown, 0 * ns);
    EXPECT_FALSE(r.tick.deployed_at.has_value());
}

TEST(TakeMeleeBucklerTest, DecidingPressWithEnergyCommitsAndLocksNoWeaponWhileHeld) {
    PlayerState prev = buckler(bucklerMinEnergy());
    MeleeRun const commit = run(prev, meleePress());
    ASSERT_TRUE(commit.tick.commits);
    EXPECT_TRUE(commit.tick.deployed);
    EXPECT_FALSE(commit.tick.locks_weapons);

    prev.live.melee.deployed = true;
    prev.live.melee.deployed_at = k_now;
    prev.live.melee.cooldown_remaining = commit.tick.cooldown;
    PlayerInputState level;
    level.controls.melee_held = true;
    for (int i = 0; i < 5; ++i) {
        MeleeRun const held = run(prev, level);
        EXPECT_TRUE(held.tick.deployed) << i;
        EXPECT_FALSE(held.tick.locks_weapons) << i;
    }
}

TEST(TakeMeleeBucklerTest, DecidingPressDuringACurrentSideArmReloadDoesNotCommit) {
    MeleeRun const r = run(reloading(buckler(suit::describe(k_suit).energy)), meleePress());
    EXPECT_FALSE(r.tick.commits);
    EXPECT_FALSE(r.tick.deployed);
}

TEST(TakeMeleeBucklerTest, LateSwingIsAdmittedOnlyWhileThePoolLessTheLateSpendIsPositive) {
    std::int32_t const pool = suit::describe(k_suit).energy;
    std::vector<AgentAction> const late{swingAt(k_now_ns - 2 * k_physics_tick_ns, 0, 0)};
    PlayerInputState level;
    level.controls.melee_held = true;
    MeleeRun const admitted = runSpent(buckler(pool), level, &late, pool - bucklerMinEnergy());
    EXPECT_TRUE(admitted.tick.commits);
    EXPECT_TRUE(admitted.tick.deployed);
    EXPECT_FALSE(admitted.tick.locks_weapons);

    MeleeRun const refused = runSpent(buckler(pool), level, &late, pool);
    EXPECT_FALSE(refused.tick.commits);
    EXPECT_FALSE(refused.tick.deployed);
    EXPECT_EQ(refused.late_energy_spent, pool);
}

TEST(TakeMeleeBucklerTest, LateSwingAtAnEmptyPoolOrDuringAReloadIsRefused) {
    std::vector<AgentAction> const late{swingAt(k_now_ns - 2 * k_physics_tick_ns, 0, 0)};
    PlayerInputState level;
    level.controls.melee_held = true;
    EXPECT_FALSE(run(buckler(0), level, &late).tick.commits);
    EXPECT_FALSE(run(reloading(buckler(suit::describe(k_suit).energy)), level, &late).tick.commits);
}

TEST(TakeMeleeBucklerTest, InTimeSwingFollowsTheSameGate) {
    std::int32_t const pool = suit::describe(k_suit).energy;
    std::vector<AgentAction> const now{swingAt(k_now_ns, 0, 0)};
    PlayerInputState level;
    level.controls.melee_held = true;
    MeleeRun const ok = run(buckler(bucklerMinEnergy()), level, &now);
    EXPECT_TRUE(ok.tick.commits);
    EXPECT_TRUE(ok.tick.deployed);
    EXPECT_FALSE(ok.tick.locks_weapons);
    EXPECT_FALSE(run(buckler(0), level, &now).tick.commits);
    EXPECT_FALSE(runSpent(buckler(pool), level, &now, pool).tick.commits);
    EXPECT_FALSE(run(reloading(buckler(pool)), level, &now).tick.commits);
}

TEST(TakeMeleeBucklerTest, TheLanceAndTheSwordStillLockTheWeapons) {
    PlayerState lance = withMelee(WeaponType::k_speed_lance);
    lance.live.melee.deployed = true;
    PlayerInputState level;
    level.controls.melee_held = true;
    MeleeRun const out = run(lance, level);
    ASSERT_TRUE(out.tick.deployed);
    EXPECT_TRUE(out.tick.locks_weapons);
    EXPECT_TRUE(run(withMelee(WeaponType::k_speed_lance), meleePress()).tick.locks_weapons);
    EXPECT_TRUE(run(withMelee(WeaponType::k_sword), meleePress()).tick.locks_weapons);
}

// --- bucklerAfterShot ---

// A raised buckler mid-hold with every field set to something recognizable.
MeleeTick raisedMelee(NanosecondI64 cooldown) {
    MeleeTick m;
    m.swing = 3 * k_tick;
    m.cooldown = cooldown;
    m.swing_yaw = 1234;
    m.swing_pitch = -321;
    m.swings = 1;
    m.commits = true;
    m.deployed = true;
    m.deployed_at = tickFromNanos(k_now_ns - 7 * k_physics_tick_ns);
    m.locks_weapons = true;
    return m;
}

void expectSameExceptDeployAndCooldown(MeleeTick const& got, MeleeTick const& in) {
    EXPECT_QUANTITY_EQ(got.swing, in.swing);
    EXPECT_EQ(got.swing_yaw, in.swing_yaw);
    EXPECT_EQ(got.swing_pitch, in.swing_pitch);
    EXPECT_EQ(got.swings, in.swings);
    EXPECT_EQ(got.commits, in.commits);
    EXPECT_EQ(got.deployed_at, in.deployed_at);
    EXPECT_EQ(got.locks_weapons, in.locks_weapons);
}

void expectSame(MeleeTick const& got, MeleeTick const& in) {
    expectSameExceptDeployAndCooldown(got, in);
    EXPECT_EQ(got.deployed, in.deployed);
    EXPECT_QUANTITY_EQ(got.cooldown, in.cooldown);
}

TEST(BucklerAfterShotTest, AShotDropsARaisedBucklerAndRaisesTheCooldownToTheBucklers) {
    NanosecondI64 const c = meleeCooldown(WeaponType::k_buckler);
    ASSERT_GT(c, k_tick);
    MeleeTick const in = raisedMelee(c - k_tick);
    MeleeTick const out = bucklerAfterShot(in, WeaponType::k_buckler, true);
    EXPECT_FALSE(out.deployed);
    EXPECT_QUANTITY_EQ(out.cooldown, c);
    expectSameExceptDeployAndCooldown(out, in);
}

TEST(BucklerAfterShotTest, AShotKeepsALongerCooldownThanTheBucklers) {
    NanosecondI64 const above = meleeCooldown(WeaponType::k_buckler) + k_tick;
    MeleeTick const in = raisedMelee(above);
    MeleeTick const out = bucklerAfterShot(in, WeaponType::k_buckler, true);
    EXPECT_FALSE(out.deployed);
    EXPECT_QUANTITY_EQ(out.cooldown, above);
    expectSameExceptDeployAndCooldown(out, in);
}

TEST(BucklerAfterShotTest, ARaisedBucklerWithoutAShotIsUnchanged) {
    MeleeTick const in = raisedMelee(k_tick);
    expectSame(bucklerAfterShot(in, WeaponType::k_buckler, false), in);
}

TEST(BucklerAfterShotTest, ALoweredBucklerIsUnchangedByAShotCooldownIncluded) {
    MeleeTick in = raisedMelee(k_tick);
    in.deployed = false;
    expectSame(bucklerAfterShot(in, WeaponType::k_buckler, true), in);
    in.cooldown = 0 * ns;
    expectSame(bucklerAfterShot(in, WeaponType::k_buckler, true), in);
}

TEST(BucklerAfterShotTest, OtherMeleeWeaponsAreUnchangedByAShot) {
    MeleeTick const lance = raisedMelee(k_tick);
    expectSame(bucklerAfterShot(lance, WeaponType::k_speed_lance, true), lance);
    MeleeTick sword = raisedMelee(k_tick);
    sword.deployed = false;
    expectSame(bucklerAfterShot(sword, WeaponType::k_sword, true), sword);
    // Even a (nonsensical) deployed flag on a swung weapon is left alone.
    expectSame(bucklerAfterShot(raisedMelee(k_tick), WeaponType::k_sword, true),
               raisedMelee(k_tick));
    for (bool const shot : {false, true}) {
        MeleeTick const baton = raisedMelee(k_tick);
        expectSame(bucklerAfterShot(baton, WeaponType::k_shock_baton, shot), baton);
    }
}

}  // namespace
}  // namespace unbound
