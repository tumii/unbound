/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Which slots are guided carriers (guidedCarrierSlot, guidedCarrierCurrent,
// guidedCarrierAfterSelect), and the wrist laser's wanted/shown rule on guided and hand-held
// carriers (laserWanted, laserShown).

#include "unbound/kinematics/wrist_laser.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)
using weapon::WeaponCategoryType;
using weapon::WeaponType;

constexpr TickPoint k_now = tickFromNanos(10'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<InventorySlot, 4> k_positions = {
    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
    InventorySlot::k_weapon_4};

std::size_t idx(InventorySlot s) { return static_cast<std::size_t>(s); }

// `suit` with a sword, no numbered weapon and an arm that throws grenades; melee current.
PlayerState bare(suit::SuitType suit) {
    PlayerState p;
    p.spawn.suit_type = suit;
    p.spawn.loadout.weapons.fill(WeaponType::k_none);
    p.spawn.loadout.weapons[idx(InventorySlot::k_melee)] = WeaponType::k_sword;
    p.live.arm.item = ArmItem::k_grenade;
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    return p;
}

// A heavy with a pistol, a small chaingun, a medium chaingun and a mortar in positions 1..4.
PlayerState fullHeavy() {
    PlayerState p = bare(suit::SuitType::k_heavy);
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_2)] = WeaponType::k_chaingun_s;
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_3)] = WeaponType::k_chaingun_m;
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_4)] = WeaponType::k_mortar;
    return p;
}

void armFires(PlayerState& p, WeaponType w) {
    p.spawn.loadout.weapons[idx(InventorySlot::k_arm)] = w;
    p.live.arm.item = ArmItem::k_weapon;
}

void select(PlayerState& p, InventorySlot s) {
    p.live.slots.current = static_cast<std::uint8_t>(s);
}

std::string label(suit::SuitType suit, InventorySlot s) {
    return std::string(suit::name(suit)) + " slot " + std::to_string(static_cast<int>(s));
}

// --- guidedCarrierSlot ---

TEST(GuidedCarrierSlotTest, TheHeavysOwnLargeWeaponSlotIsAGuidedCarrier) {
    PlayerState const p = fullHeavy();
    ASSERT_TRUE(capacityHolds(p.spawn.suit_type, p.spawn.loadout.weapons));
    ASSERT_EQ(carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, InventorySlot::k_weapon_4),
              WeaponCategoryType::k_large);
    EXPECT_TRUE(guidedCarrierSlot(p, InventorySlot::k_weapon_4));
}

TEST(GuidedCarrierSlotTest, AMediumRidingTheHeavysLargeCarrierIsAGuidedCarrier) {
    PlayerState p = bare(suit::SuitType::k_heavy);
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_3)] = WeaponType::k_chaingun_m;
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_4)] = WeaponType::k_grenade_launcher_m;
    ASSERT_TRUE(capacityHolds(p.spawn.suit_type, p.spawn.loadout.weapons));
    ASSERT_EQ(carrierClass(p.spawn.suit_type, p.spawn.loadout.weapons, InventorySlot::k_weapon_4),
              WeaponCategoryType::k_large);
    EXPECT_TRUE(guidedCarrierSlot(p, InventorySlot::k_weapon_4));
    EXPECT_FALSE(guidedCarrierSlot(p, InventorySlot::k_weapon_3));
}

TEST(GuidedCarrierSlotTest, TheHeavysHandHeldSlotsAreNotGuidedCarriers) {
    PlayerState const p = fullHeavy();
    for (InventorySlot const s :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        EXPECT_FALSE(guidedCarrierSlot(p, s)) << static_cast<int>(s);
    }
}

// Every admitted single-weapon loadout of a light or medium suit: no numbered slot is a guided
// carrier; on the heavy exactly the slot the large carrier carries is.
TEST(GuidedCarrierSlotTest, OnAdmittedLoadoutsOnlyTheHeavysLargeCarrierIsGuided) {
    int light_or_medium = 0;
    int heavy_large = 0;
    for (suit::SuitType const suit : k_suits) {
        for (auto i = 1U; i < toUnderlying(WeaponType::k_count); ++i) {
            auto const w = static_cast<WeaponType>(i);
            for (InventorySlot const s : k_positions) {
                PlayerState p = bare(suit);
                p.spawn.loadout.weapons[idx(s)] = w;
                if (!capacityHolds(suit, p.spawn.loadout.weapons)) continue;
                bool const large =
                    carrierClass(suit, p.spawn.loadout.weapons, s) == WeaponCategoryType::k_large;
                if (suit == suit::SuitType::k_heavy) {
                    heavy_large += large ? 1 : 0;
                    EXPECT_EQ(guidedCarrierSlot(p, s), large)
                        << label(suit, s) << " " << weapon::name(w);
                } else {
                    ++light_or_medium;
                    EXPECT_FALSE(guidedCarrierSlot(p, s))
                        << label(suit, s) << " " << weapon::name(w);
                }
            }
        }
    }
    EXPECT_GT(light_or_medium, 0);
    EXPECT_GT(heavy_large, 0);
}

TEST(GuidedCarrierSlotTest, TheMeleeSlotAndAnEmptySlotAreNotGuidedCarriers) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const p = bare(suit);
        EXPECT_FALSE(guidedCarrierSlot(p, InventorySlot::k_melee)) << suit::name(suit);
        for (InventorySlot const s : k_positions) {
            EXPECT_FALSE(guidedCarrierSlot(p, s)) << label(suit, s);
        }
    }
}

TEST(GuidedCarrierSlotTest, TheArmSlotFiringAWeaponIsAGuidedCarrierOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        for (WeaponType const w :
             {WeaponType::k_railgun, WeaponType::k_grenade_launcher_s, WeaponType::k_chaingun_s}) {
            PlayerState p = bare(suit);
            armFires(p, w);
            EXPECT_TRUE(guidedCarrierSlot(p, InventorySlot::k_arm))
                << suit::name(suit) << " " << weapon::name(w);
        }
    }
}

TEST(GuidedCarrierSlotTest, TheArmSlotHoldingANonWeaponItemIsNotAGuidedCarrier) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmItem const item :
             {ArmItem::k_grenade, ArmItem::k_grapple, ArmItem::k_protector_turret,
              ArmItem::k_marker_turret, ArmItem::k_flag}) {
            PlayerState p = bare(suit);
            p.live.arm.item = item;
            EXPECT_FALSE(guidedCarrierSlot(p, InventorySlot::k_arm))
                << suit::name(suit) << " item " << static_cast<int>(item);
        }
    }
}

TEST(GuidedCarrierCurrentTest, IsGuidedCarrierSlotOfTheCurrentSlot) {
    PlayerState p = fullHeavy();
    armFires(p, WeaponType::k_grenade_launcher_s);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        select(p, static_cast<InventorySlot>(s));
        EXPECT_EQ(guidedCarrierCurrent(p), guidedCarrierSlot(p, static_cast<InventorySlot>(s)))
            << s;
    }
}

// --- guidedCarrierAfterSelect ---

TEST(GuidedCarrierAfterSelectTest, NoRequestIsTheCurrentSlot) {
    PlayerState p = fullHeavy();
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_4}) {
        select(p, s);
        EXPECT_EQ(guidedCarrierAfterSelect(p, std::nullopt), guidedCarrierCurrent(p));
    }
}

TEST(GuidedCarrierAfterSelectTest, AnOccupiedTargetDecidesNotTheCurrentSlot) {
    PlayerState p = fullHeavy();
    armFires(p, WeaponType::k_grenade_launcher_s);
    select(p, InventorySlot::k_weapon_1);
    EXPECT_TRUE(guidedCarrierAfterSelect(p, static_cast<std::uint8_t>(InventorySlot::k_weapon_4)));
    EXPECT_TRUE(guidedCarrierAfterSelect(p, static_cast<std::uint8_t>(InventorySlot::k_arm)));
    select(p, InventorySlot::k_weapon_4);
    EXPECT_FALSE(guidedCarrierAfterSelect(p, static_cast<std::uint8_t>(InventorySlot::k_weapon_2)));
    EXPECT_FALSE(guidedCarrierAfterSelect(p, static_cast<std::uint8_t>(InventorySlot::k_melee)));
}

TEST(GuidedCarrierAfterSelectTest, AnEmptyOrOutOfRangeTargetKeepsTheCurrentSlot) {
    PlayerState p = bare(suit::SuitType::k_heavy);
    p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_4)] = WeaponType::k_mortar;
    for (bool const on_large : {false, true}) {
        select(p, on_large ? InventorySlot::k_weapon_4 : InventorySlot::k_melee);
        EXPECT_EQ(guidedCarrierAfterSelect(p, static_cast<std::uint8_t>(InventorySlot::k_weapon_1)),
                  on_large);
        EXPECT_EQ(guidedCarrierAfterSelect(p, static_cast<std::uint8_t>(k_inventory_slot_count)),
                  on_large);
    }
}

// --- laserWanted / laserShown ---

// The guided carriers the matrix walks: the heavy's large slot and a light's arm firing a small
// grenade launcher, both with a free left hand.
std::array<PlayerState, 2> guidedCarriers() {
    PlayerState heavy = fullHeavy();
    select(heavy, InventorySlot::k_weapon_4);
    PlayerState light = bare(suit::SuitType::k_light);
    armFires(light, WeaponType::k_grenade_launcher_s);
    select(light, InventorySlot::k_arm);
    return {heavy, light};
}

TEST(LaserWantedTest, OnAGuidedCarrierItIsTheLatchWhateverTheKey) {
    for (PlayerState p : guidedCarriers()) {
        ASSERT_TRUE(guidedCarrierCurrent(p));
        ASSERT_FALSE(leftHandBusy(p, k_now));
        for (bool const guided : {false, true}) {
            for (bool const on : {false, true}) {
                p.live.look.guided = guided;
                p.live.look.laser_on = on;
                EXPECT_EQ(laserWanted(p, k_now), guided)
                    << suit::name(p.spawn.suit_type) << " guided " << guided << " on " << on;
            }
        }
    }
}

TEST(LaserShownTest, OnAGuidedCarrierItIsTheLatchOnceWarmAndFalseWhileCold) {
    for (PlayerState p : guidedCarriers()) {
        for (bool const guided : {false, true}) {
            for (bool const on : {false, true}) {
                for (bool const warm : {false, true}) {
                    p.live.look.guided = guided;
                    p.live.look.laser_on = on;
                    p.live.look.laser_warmup_ns =
                        warm ? k_laser_warmup_ns : k_laser_warmup_ns - 1 * ns;
                    EXPECT_EQ(laserShown(p), warm && guided)
                        << suit::name(p.spawn.suit_type) << " guided " << guided << " on " << on
                        << " warm " << warm;
                }
            }
        }
    }
}

TEST(LaserWantedTest, OnAHandHeldCarrierItIsTheKeyWhateverTheLatch) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState p = bare(suit);
        p.spawn.loadout.weapons[idx(InventorySlot::k_weapon_1)] = WeaponType::k_pistol;
        armFires(p, WeaponType::k_railgun);
        select(p, InventorySlot::k_weapon_1);
        ASSERT_FALSE(guidedCarrierCurrent(p));
        ASSERT_FALSE(leftHandBusy(p, k_now));
        for (bool const guided : {false, true}) {
            for (bool const on : {false, true}) {
                for (bool const warm : {false, true}) {
                    p.live.look.guided = guided;
                    p.live.look.laser_on = on;
                    p.live.look.laser_warmup_ns = warm ? k_laser_warmup_ns : NanosecondI64{0 * ns};
                    EXPECT_EQ(laserWanted(p, k_now), on) << suit::name(suit) << guided << on;
                    EXPECT_EQ(laserShown(p), warm && on) << suit::name(suit) << guided << on;
                }
            }
        }
    }
}

TEST(LaserWantedTest, AnArmSlotThatDoesNotFireAWeaponFollowsTheKey) {
    PlayerState p = bare(suit::SuitType::k_medium);
    p.live.arm.item = ArmItem::k_grapple;
    select(p, InventorySlot::k_melee);
    p.live.look.guided = true;
    p.live.look.laser_on = false;
    EXPECT_FALSE(laserWanted(p, k_now));
    p.live.look.laser_on = true;
    EXPECT_TRUE(laserWanted(p, k_now));
}

TEST(LaserWantedTest, ABusyLeftHandWantsNoLaserOnAGuidedCarrier) {
    for (PlayerState p : guidedCarriers()) {
        // A switch onto the current slot that has just begun: its draw is running.
        p.live.slots.switched_at = k_now;
        ASSERT_TRUE(leftHandBusy(p, k_now));
        for (bool const guided : {false, true}) {
            for (bool const on : {false, true}) {
                p.live.look.guided = guided;
                p.live.look.laser_on = on;
                EXPECT_FALSE(laserWanted(p, k_now)) << suit::name(p.spawn.suit_type);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
