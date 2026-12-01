/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// left_hand.hpp (speedLanceOut, slotSwitchInProgress, leftHandReloading, leftHandBusy) and the
// busy gate of wrist_laser.hpp's laserWanted and nextLaserWarmup. Every duration is read from the
// tables (slotSwitchDuration, magazineReload, weapon::describe(...).cooldown, k_laser_warmup_ns),
// never written as a literal.

#include "unbound/kinematics/left_hand.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponCategoryType;
using weapon::WeaponType;

constexpr TickPoint k_now = tickFromNanos(5'000'000'000);
constexpr NanosecondI64 k_tick = k_physics_tick_ns * ns;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::size_t idx(InventorySlot s) { return static_cast<std::size_t>(s); }

// `suit` with melee `melee`, a pistol (side arm) in slot 1, chainguns S and M in slots 2 and 3, a
// mortar in slot 4 on a heavy (empty otherwise), the railgun on the arm slot; slot 1 current, no
// switch, no timers.
PlayerState agentOf(suit::SuitType suit, WeaponType melee = WeaponType::k_sword) {
    PlayerState p;
    p.spawn.suit_type = suit;
    p.spawn.loadout.weapons[idx(InventorySlot::k_melee)] = melee;
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_2)] = WeaponType::k_chaingun_s;
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_3)] = WeaponType::k_chaingun_m;
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_4)] =
        suit == suit::SuitType::k_heavy ? WeaponType::k_mortar : WeaponType::k_none;
    p.spawn.loadout.weapons[idx(InventorySlot::k_arm)] = WeaponType::k_railgun;
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    return p;
}

// `suit` with `w` alone in slot 1, current.
PlayerState holding(suit::SuitType suit, WeaponType w) {
    PlayerState p = agentOf(suit);
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_1)] = w;
    return p;
}

PlayerState pistolReloading(suit::SuitType suit) {
    PlayerState p = holding(suit, WeaponType::k_pistol);
    p.live.slots.magazine_reload_remaining[idx(InventorySlot::k_weapon_1)] =
        magazineReload(WeaponType::k_pistol);
    return p;
}

PlayerState shotgunBreaking(suit::SuitType suit) {
    PlayerState p = holding(suit, WeaponType::k_shotgun);
    p.live.slots.cooldown_remaining[idx(InventorySlot::k_weapon_1)] =
        weapon::describe(WeaponType::k_shotgun).cooldown;
    return p;
}

NanosecondI64 drawOf(PlayerState const& p) {
    return slotSwitchDuration(p.spawn.suit_type, p.spawn.loadout.weapons,
                              static_cast<InventorySlot>(p.live.slots.current));
}

// --- speedLanceOut ---

TEST(SpeedLanceOutTest, TrueOnlyForADeployedSpeedLance) {
    for (WeaponType const melee : {WeaponType::k_speed_lance, WeaponType::k_sword,
                                   WeaponType::k_shock_baton, WeaponType::k_buckler}) {
        for (bool const deployed : {false, true}) {
            PlayerState p = agentOf(suit::SuitType::k_heavy, melee);
            p.live.melee.deployed = deployed;
            EXPECT_EQ(speedLanceOut(p), deployed && melee == WeaponType::k_speed_lance)
                << weapon::name(melee) << " deployed " << deployed;
        }
    }
}

TEST(SpeedLanceOutTest, ADeployedBucklerIsNoLance) {
    PlayerState p = agentOf(suit::SuitType::k_medium, WeaponType::k_buckler);
    p.live.melee.deployed = true;
    EXPECT_FALSE(speedLanceOut(p));
}

// --- slotSwitchInProgress ---

TEST(SlotSwitchInProgressTest, FalseWithoutASwitch) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const p = agentOf(suit);
        ASSERT_FALSE(p.live.slots.switched_at.has_value());
        EXPECT_FALSE(slotSwitchInProgress(p, k_now)) << suit::name(suit);
    }
}

TEST(SlotSwitchInProgressTest, RunsFromTheSwitchTickToJustBeforeTheDrawEndsOnEveryCarrier) {
    std::set<WeaponCategoryType> covered;
    for (suit::SuitType const suit : k_suits) {
        for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
            PlayerState p = agentOf(suit);
            p.live.slots.current = static_cast<std::uint8_t>(s);
            p.live.slots.switched_at = k_now;
            covered.insert(
                carrierClass(suit, p.spawn.loadout.weapons, static_cast<InventorySlot>(s)));
            NanosecondI64 const d = drawOf(p);
            ASSERT_GT(d, 0 * ns);
            SCOPED_TRACE(std::string(suit::name(suit)) + " slot " + std::to_string(s));
            EXPECT_TRUE(slotSwitchInProgress(p, k_now));
            EXPECT_TRUE(slotSwitchInProgress(p, k_now + d - 1 * ns));
            EXPECT_FALSE(slotSwitchInProgress(p, k_now + d));
            EXPECT_FALSE(slotSwitchInProgress(p, k_now + d + k_tick));
        }
    }
    for (WeaponCategoryType const c :
         {WeaponCategoryType::k_side_arm, WeaponCategoryType::k_small, WeaponCategoryType::k_medium,
          WeaponCategoryType::k_large, WeaponCategoryType::k_arm, WeaponCategoryType::k_melee,
          WeaponCategoryType::k_none}) {
        EXPECT_TRUE(covered.contains(c)) << "test setup: carrier class " << static_cast<int>(c);
    }
}

TEST(SlotSwitchInProgressTest, ANowBeforeTheSwitchCountsAsInProgress) {
    PlayerState p = agentOf(suit::SuitType::k_medium);
    p.live.slots.switched_at = k_now;
    EXPECT_TRUE(slotSwitchInProgress(p, k_now - k_tick));
}

// --- leftHandReloading ---

TEST(LeftHandReloadingTest, APistolMagazineChangeAndAShotgunBreakInTheCurrentSlot) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(leftHandReloading(pistolReloading(suit), k_now)) << suit::name(suit);
        EXPECT_TRUE(leftHandReloading(shotgunBreaking(suit), k_now)) << suit::name(suit);
    }
}

TEST(LeftHandReloadingTest, OneNanosecondLeftCountsAndZeroDoesNot) {
    constexpr std::size_t k_s = idx(InventorySlot::k_weapon_1);
    PlayerState pistol = pistolReloading(suit::SuitType::k_medium);
    pistol.live.slots.magazine_reload_remaining[k_s] = 1 * ns;
    EXPECT_TRUE(leftHandReloading(pistol, k_now));
    pistol.live.slots.magazine_reload_remaining[k_s] = 0 * ns;
    EXPECT_FALSE(leftHandReloading(pistol, k_now));
    PlayerState shotgun = shotgunBreaking(suit::SuitType::k_medium);
    shotgun.live.slots.cooldown_remaining[k_s] = 1 * ns;
    EXPECT_TRUE(leftHandReloading(shotgun, k_now));
    shotgun.live.slots.cooldown_remaining[k_s] = 0 * ns;
    EXPECT_FALSE(leftHandReloading(shotgun, k_now));
}

TEST(LeftHandReloadingTest, APistolWithOnlyItsFireCooldownIsNotReloading) {
    PlayerState p = holding(suit::SuitType::k_medium, WeaponType::k_pistol);
    p.live.slots.cooldown_remaining[idx(InventorySlot::k_weapon_1)] =
        weapon::describe(WeaponType::k_pistol).cooldown + k_tick;
    EXPECT_FALSE(leftHandReloading(p, k_now));
}

TEST(LeftHandReloadingTest, AReadyShotgunIsNotReloading) {
    EXPECT_FALSE(
        leftHandReloading(holding(suit::SuitType::k_medium, WeaponType::k_shotgun), k_now));
}

TEST(LeftHandReloadingTest, AnyOtherWeaponOrAnEmptySlotIsNotReloadingWhateverItsTimers) {
    for (WeaponType const w :
         {WeaponType::k_disc_launcher_s, WeaponType::k_chaingun_s, WeaponType::k_none}) {
        PlayerState p = holding(suit::SuitType::k_medium, w);
        p.live.slots.cooldown_remaining[idx(InventorySlot::k_weapon_1)] = 100 * k_tick;
        p.live.slots.magazine_reload_remaining[idx(InventorySlot::k_weapon_1)] = 100 * k_tick;
        EXPECT_FALSE(leftHandReloading(p, k_now)) << weapon::name(w);
    }
}

TEST(LeftHandReloadingTest, ATimerOnASlotThatIsNotCurrentDoesNotCount) {
    for (PlayerState p :
         {pistolReloading(suit::SuitType::k_medium), shotgunBreaking(suit::SuitType::k_medium)}) {
        p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        EXPECT_FALSE(leftHandReloading(p, k_now));
    }
}

TEST(LeftHandReloadingTest, NotWhileASwitchIsInProgressNorWhileTheLanceIsOut) {
    for (PlayerState const& reloading :
         {pistolReloading(suit::SuitType::k_heavy), shotgunBreaking(suit::SuitType::k_heavy)}) {
        PlayerState switching = reloading;
        switching.live.slots.switched_at = k_now;
        ASSERT_TRUE(slotSwitchInProgress(switching, k_now));
        EXPECT_FALSE(leftHandReloading(switching, k_now));
        switching.live.slots.switched_at = k_now - drawOf(switching);
        EXPECT_TRUE(leftHandReloading(switching, k_now)) << "the draw is done";

        PlayerState lance = reloading;
        lance.spawn.loadout.weapons[idx(InventorySlot::k_melee)] = WeaponType::k_speed_lance;
        lance.live.melee.deployed = true;
        ASSERT_TRUE(speedLanceOut(lance));
        EXPECT_FALSE(leftHandReloading(lance, k_now));
    }
}

// --- leftHandReloading: the revolver ---

PlayerState revolverReloading(suit::SuitType suit) {
    PlayerState p = holding(suit, WeaponType::k_revolver);
    p.live.slots.magazine_reload_remaining[idx(InventorySlot::k_weapon_1)] =
        magazineReload(WeaponType::k_revolver);
    return p;
}

TEST(LeftHandReloadingTest, ARevolverMagazineChangeInTheCurrentSlotWithoutASwitch) {
    ASSERT_GT(magazineReload(WeaponType::k_revolver), 0 * ns);
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(leftHandReloading(revolverReloading(suit), k_now)) << suit::name(suit);
    }
}

TEST(LeftHandReloadingTest, ARevolverWithNoReloadRunningIsNotReloadingEvenWhileItCoolsDown) {
    PlayerState p = holding(suit::SuitType::k_light, WeaponType::k_revolver);
    EXPECT_FALSE(leftHandReloading(p, k_now));
    p.live.slots.cooldown_remaining[idx(InventorySlot::k_weapon_1)] =
        weapon::describe(WeaponType::k_revolver).cooldown;
    EXPECT_FALSE(leftHandReloading(p, k_now));
}

TEST(LeftHandReloadingTest, ARevolverReloadIsHiddenByASwitchOrTheLance) {
    PlayerState switching = revolverReloading(suit::SuitType::k_light);
    switching.live.slots.switched_at = k_now;
    ASSERT_TRUE(slotSwitchInProgress(switching, k_now));
    EXPECT_FALSE(leftHandReloading(switching, k_now));

    PlayerState lance = revolverReloading(suit::SuitType::k_heavy);
    lance.spawn.loadout.weapons[idx(InventorySlot::k_melee)] = WeaponType::k_speed_lance;
    lance.live.melee.deployed = true;
    ASSERT_TRUE(speedLanceOut(lance));
    EXPECT_FALSE(leftHandReloading(lance, k_now));
}

TEST(LeftHandReloadingTest, ARevolverOneNanosecondLeftCountsAndZeroDoesNot) {
    PlayerState p = revolverReloading(suit::SuitType::k_light);
    p.live.slots.magazine_reload_remaining[idx(InventorySlot::k_weapon_1)] = 1 * ns;
    EXPECT_TRUE(leftHandReloading(p, k_now));
    p.live.slots.magazine_reload_remaining[idx(InventorySlot::k_weapon_1)] = 0 * ns;
    EXPECT_FALSE(leftHandReloading(p, k_now));
}

TEST(LeftHandReloadingTest, APistolReloadStillCountsBesideTheRevolver) {
    EXPECT_TRUE(leftHandReloading(pistolReloading(suit::SuitType::k_light), k_now));
}

TEST(LaserWantedBusyTest, ARevolverReloadStopsTheLaserLikeAPistolReload) {
    for (PlayerState p :
         {revolverReloading(suit::SuitType::k_light), pistolReloading(suit::SuitType::k_light)}) {
        p.live.look.laser_on = true;
        ASSERT_TRUE(leftHandBusy(p, k_now));
        EXPECT_FALSE(laserWanted(p, k_now));
        p.live.slots.magazine_reload_remaining[idx(InventorySlot::k_weapon_1)] = 0 * ns;
        EXPECT_TRUE(laserWanted(p, k_now)) << "the laser returns once the reload is done";
    }
}

// --- leftHandBusy ---

// A free agent and one state per busy term, each with that term alone.
struct BusyCase {
    char const* name;
    PlayerState state;
};

std::array<BusyCase, 4> busyCases(PlayerState const& free_state) {
    PlayerState lance = free_state;
    lance.spawn.loadout.weapons[idx(InventorySlot::k_melee)] = WeaponType::k_speed_lance;
    lance.live.melee.deployed = true;
    PlayerState swing = free_state;
    swing.live.melee.swing_remaining_ns = 1 * ns;
    PlayerState drawing = free_state;
    drawing.live.slots.switched_at = k_now;
    PlayerState reloading = free_state;
    std::size_t const s = reloading.live.slots.current;
    reloading.spawn.loadout.weapons[s] = WeaponType::k_shotgun;
    reloading.live.slots.cooldown_remaining[s] = weapon::describe(WeaponType::k_shotgun).cooldown;
    return {BusyCase{"lance", lance}, BusyCase{"swing", swing}, BusyCase{"draw", drawing},
            BusyCase{"reload", reloading}};
}

TEST(LeftHandBusyTest, EachTermAloneMakesItBusyAndNoneLeavesItFree) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const free_state = agentOf(suit);
        EXPECT_FALSE(leftHandBusy(free_state, k_now)) << suit::name(suit);
        for (BusyCase const& c : busyCases(free_state)) {
            EXPECT_TRUE(leftHandBusy(c.state, k_now)) << suit::name(suit) << " " << c.name;
        }
    }
}

TEST(LeftHandBusyTest, ASwingCountsFromOneNanosecondAlsoOffTheMeleeSlot) {
    for (InventorySlot const current : {InventorySlot::k_melee, InventorySlot::k_weapon_2}) {
        PlayerState p = agentOf(suit::SuitType::k_medium);
        p.live.slots.current = static_cast<std::uint8_t>(current);
        p.live.melee.swing_remaining_ns = 1 * ns;
        EXPECT_TRUE(leftHandBusy(p, k_now)) << static_cast<int>(current);
        p.live.melee.swing_remaining_ns = 0 * ns;
        EXPECT_FALSE(leftHandBusy(p, k_now)) << static_cast<int>(current);
    }
}

TEST(LeftHandBusyTest, ARaisedBucklerAloneMakesItBusyALoweredOneDoesNot) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState p = agentOf(suit, WeaponType::k_buckler);
        ASSERT_FALSE(leftHandBusy(p, k_now)) << suit::name(suit);
        p.live.melee.deployed = true;
        EXPECT_TRUE(leftHandBusy(p, k_now)) << suit::name(suit);
        p.live.melee.deployed = false;
        EXPECT_FALSE(leftHandBusy(p, k_now)) << suit::name(suit);
    }
}

TEST(LeftHandBusyTest, IndependentOfTheLookFlags) {
    PlayerState const free_state = agentOf(suit::SuitType::k_heavy);
    for (bool const on : {false, true}) {
        for (bool const off : {false, true}) {
            PlayerState p = free_state;
            p.live.look.laser_on = on;
            p.live.look.large_laser_off = off;
            EXPECT_FALSE(leftHandBusy(p, k_now)) << on << off;
            for (BusyCase c : busyCases(free_state)) {
                c.state.live.look.laser_on = on;
                c.state.live.look.large_laser_off = off;
                EXPECT_TRUE(leftHandBusy(c.state, k_now)) << c.name << on << off;
            }
        }
    }
}

// --- laserWanted / nextLaserWarmup under a busy hand ---

TEST(LaserWantedBusyTest, ABusyHandWantsNoLaserOnAnyCarrierWhateverTheFlags) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const current :
             {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_4}) {
            PlayerState free_state = agentOf(suit);
            free_state.live.slots.current = static_cast<std::uint8_t>(current);
            if (current == InventorySlot::k_weapon_4 && !largeCarrierCurrent(free_state)) continue;
            for (BusyCase c : busyCases(free_state)) {
                for (bool const on : {false, true}) {
                    for (bool const off : {false, true}) {
                        c.state.live.look.laser_on = on;
                        c.state.live.look.large_laser_off = off;
                        EXPECT_FALSE(laserWanted(c.state, k_now))
                            << suit::name(suit) << " slot " << static_cast<int>(current) << " "
                            << c.name << on << off;
                    }
                }
            }
        }
    }
}

TEST(LaserWantedBusyTest, AFreeHandKeepsTheLargeAndSmallRules) {
    PlayerState p = agentOf(suit::SuitType::k_heavy);
    for (InventorySlot const current :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_4}) {
        p.live.slots.current = static_cast<std::uint8_t>(current);
        bool const large = largeCarrierCurrent(p);
        ASSERT_EQ(large, current == InventorySlot::k_weapon_4);
        ASSERT_FALSE(leftHandBusy(p, k_now));
        for (bool const on : {false, true}) {
            for (bool const off : {false, true}) {
                p.live.look.laser_on = on;
                p.live.look.large_laser_off = off;
                EXPECT_EQ(laserWanted(p, k_now), large ? !off : on)
                    << static_cast<int>(current) << on << off;
            }
        }
    }
}

TEST(NextLaserWarmupBusyTest, ABusyHandDropsAFullWarmupToZero) {
    for (InventorySlot const current : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_4}) {
        PlayerState free_state = agentOf(suit::SuitType::k_heavy);
        free_state.live.slots.current = static_cast<std::uint8_t>(current);
        for (BusyCase c : busyCases(free_state)) {
            c.state.live.look.laser_on = true;
            c.state.live.look.laser_warmup_ns = k_laser_warmup_ns;
            EXPECT_QUANTITY_EQ(nextLaserWarmup(c.state, k_now, k_tick), 0 * ns)
                << static_cast<int>(current) << " " << c.name;
        }
    }
}

TEST(NextLaserWarmupBusyTest, AFreeWantedHandGrowsByDtCappedAtTheWarmup) {
    PlayerState p = agentOf(suit::SuitType::k_medium);
    p.live.look.laser_on = true;
    p.live.look.laser_warmup_ns = 0 * ns;
    EXPECT_QUANTITY_EQ(nextLaserWarmup(p, k_now, k_tick), k_tick);
    p.live.look.laser_warmup_ns = k_laser_warmup_ns - 1 * ns;
    EXPECT_QUANTITY_EQ(nextLaserWarmup(p, k_now, k_tick), k_laser_warmup_ns);
    p.live.look.laser_warmup_ns = k_laser_warmup_ns;
    EXPECT_QUANTITY_EQ(nextLaserWarmup(p, k_now, k_tick), k_laser_warmup_ns);
}

}  // namespace
}  // namespace unbound
