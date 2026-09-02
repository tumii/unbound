#include "src/unbound/physics/loadout.hpp"

#include <gtest/gtest.h>

#include <array>

#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_table.hpp"

namespace unbound {
namespace {

// --- suitHasSlot: per the armors CSV -- light melee/sidearm/small, medium
// adds medium, heavy adds large. ---

TEST(SuitHasSlotTest, LightHasMeleeSidearmAndSmallOnly) {
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_melee));
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_sidearm));
    EXPECT_TRUE(suitHasSlot(SuitType::k_light, InventorySlot::k_small));
    EXPECT_FALSE(suitHasSlot(SuitType::k_light, InventorySlot::k_medium));
    EXPECT_FALSE(suitHasSlot(SuitType::k_light, InventorySlot::k_large));
}

TEST(SuitHasSlotTest, MediumAddsTheMediumSlotOnly) {
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_melee));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_sidearm));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_small));
    EXPECT_TRUE(suitHasSlot(SuitType::k_medium, InventorySlot::k_medium));
    EXPECT_FALSE(suitHasSlot(SuitType::k_medium, InventorySlot::k_large));
}

TEST(SuitHasSlotTest, HeavyHasAllFiveSlots) {
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_TRUE(suitHasSlot(SuitType::k_heavy, static_cast<InventorySlot>(i)))
            << "slot index " << i;
    }
}

// --- validateLoadout ---

TEST(ValidateLoadoutTest, EveryDefaultLoadoutValidates) {
    EXPECT_TRUE(validateLoadout(defaultLoadout(SuitType::k_light)));
    EXPECT_TRUE(validateLoadout(defaultLoadout(SuitType::k_medium)));
    EXPECT_TRUE(validateLoadout(defaultLoadout(SuitType::k_heavy)));
}

TEST(ValidateLoadoutTest, LightCarryingAWeaponInASlotItLacksIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_medium)] = WeaponType::k_chaingun_m;
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest, AnEmptyMeleeSlotIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = WeaponType::k_none;
    EXPECT_FALSE(validateLoadout(loadout));
}

TEST(ValidateLoadoutTest, ArmThrowInAnySlotIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        Loadout with_arm = loadout;
        with_arm.weapons[i] = WeaponType::k_arm_throw;
        EXPECT_FALSE(validateLoadout(with_arm)) << "slot index " << i;
    }
}

TEST(ValidateLoadoutTest, AWeaponByteAtOrPastKWeaponTypeCountIsRejected) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_small)] =
        static_cast<WeaponType>(k_weapon_type_count);
    EXPECT_FALSE(validateLoadout(loadout));
}

}  // namespace
}  // namespace unbound
