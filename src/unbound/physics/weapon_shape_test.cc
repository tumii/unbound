#include "src/unbound/physics/weapon_shape.hpp"

#include <gtest/gtest.h>

#include <array>

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

TEST(WeaponMountTest, HeldMountMatchesTheMountsTable) {
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_melee), WeaponMount::k_left_side);
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_side_arm), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_small), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_medium), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_large), WeaponMount::k_shoulder);
}

TEST(WeaponMountTest, HeldMountForSlotIsRightShoulderForTheArmSlotRegardlessOfCategory) {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_chaingun_s;
    EXPECT_EQ(heldMountForSlot(InventorySlot::k_arm, weapons), WeaponMount::k_right_shoulder);
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_pistol;
    EXPECT_EQ(heldMountForSlot(InventorySlot::k_arm, weapons), WeaponMount::k_right_shoulder);
}

}  // namespace
}  // namespace unbound
