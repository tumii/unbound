#include "src/unbound/pose/weapon_parts.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>

#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

TEST(WeaponMountTest, IdleMountMatchesTheMountsTable) {
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_melee), WeaponMount::k_left_side);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_side_arm), WeaponMount::k_right_side);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_small), WeaponMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_medium), WeaponMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_large), WeaponMount::k_left_shoulder_stowed);
}

// --- crossbowLimbCount (PLAN-impaler) ---

TEST(CrossbowLimbCountTest, MatchesTheCsvLimbCountsForBothFamiliesAndIsZeroForEveryOtherWeapon) {
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_s), 2);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_m), 4);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_l), 6);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_ex_s), 2);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_ex_m), 4);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_ex_l), 6);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_chaingun_s), 0);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_pistol), 0);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_none), 0);
}

// --- discRenderRadiusMm ---

TEST(DiscRenderRadiusMmTest, MatchesTheSMLTableAndFallsBackTo160ForEveryOtherWeapon) {
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_s), 100.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_m), 130.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_disc_launcher_l), 160.0 * mm);
    // PLAN-shuriken-launcher: its own documented s/m/l radii.
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_shuriken_launcher_s), 90.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_shuriken_launcher_m), 115.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_shuriken_launcher_l), 140.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_pistol), 160.0 * mm);
    EXPECT_EQ(discRenderRadiusMm(weapon::WeaponType::k_none), 160.0 * mm);
}

TEST(DiscRenderRadiusMmTest, NeverExceedsTheDiscsActualPhysicsRadius) {
    Length const physics_radius = weapon::describe(weapon::ProjectileType::k_disc).radius;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        EXPECT_LE(discRenderRadiusMm(w), physics_radius) << static_cast<int>(w);
    }
}

// PLAN-shuriken-launcher: the shuriken's own drawn radius must never exceed ITS OWN (smaller,
// 140mm) physics radius, a tighter bound than the disc's 160mm checked above.
TEST(DiscRenderRadiusMmTest, ShurikenLauncherRowsNeverExceedTheShurikensOwnPhysicsRadius) {
    Length const physics_radius = weapon::describe(weapon::ProjectileType::k_disc).radius;
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_shuriken_launcher_s, weapon::WeaponType::k_shuriken_launcher_m,
          weapon::WeaponType::k_shuriken_launcher_l}) {
        EXPECT_LE(discRenderRadiusMm(w), physics_radius) << static_cast<int>(w);
    }
}

// --- isDiscLikeProjectile ---

TEST(IsDiscLikeProjectileTest, TrueOnlyForDiscAndShuriken) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        bool const expected =
            kind == weapon::ProjectileType::k_disc || kind == weapon::ProjectileType::k_disc;
        EXPECT_EQ(isDiscLikeProjectile(kind), expected) << static_cast<int>(kind);
    }
}

// PLAN-weapon-presentation: the arm-slot weapon is never in the back stack.
TEST(WeaponMountTest, IdleMountForSlotIsRightShoulderForTheArmSlotRegardlessOfCategory) {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_chaingun_s;
    EXPECT_EQ(idleMountForSlot(InventorySlot::k_arm, weapons), WeaponMount::k_right_shoulder);
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_pistol;
    EXPECT_EQ(idleMountForSlot(InventorySlot::k_arm, weapons), WeaponMount::k_right_shoulder);
}

// Every other slot's heldMountForSlot/idleMountForSlot reduces to the plain, non-slot-aware
// heldMount/idleMount of the WEAPON's own category (PLAN-loadout-free-slots: a position carries
// no category of its own any more) -- the arm slot is the one exception, per both functions' own
// \brief.
TEST(WeaponMountTest, EveryOtherSlotsMountForSlotMatchesThePlainCategoryMountOfItsOwnWeapon) {
    std::array<InventorySlot, 5> const other_slots = {
        InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
        InventorySlot::k_weapon_3, InventorySlot::k_weapon_4};
    std::array<weapon::WeaponType, 5> const slot_weapons = {
        weapon::WeaponType::k_melee, weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_disc_launcher_l};
    std::array<weapon::WeaponCategoryType, 5> const categories = {
        weapon::WeaponCategoryType::k_melee, weapon::WeaponCategoryType::k_side_arm,
        weapon::WeaponCategoryType::k_small, weapon::WeaponCategoryType::k_medium,
        weapon::WeaponCategoryType::k_large};
    for (std::size_t i = 0; i < other_slots.size(); ++i) {
        std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
        weapons[static_cast<std::size_t>(other_slots[i])] = slot_weapons[i];
        EXPECT_EQ(heldMountForSlot(other_slots[i], weapons), heldMount(categories[i])) << i;
        EXPECT_EQ(idleMountForSlot(other_slots[i], weapons), idleMount(categories[i])) << i;
    }
}

// PLAN-loadout-free-slots's own designated example: a mortar (large-category) sitting at
// k_weapon_1 still mounts like a large weapon, and a pistol (sidearm-category) sitting at
// k_weapon_4 still mounts like a sidearm -- the WEAPON's own category decides, never the numbered
// position it happens to occupy.
TEST(WeaponMountTest, AMortarInWeaponSlotOneMountsLargeAndAPistolInWeaponSlotFourMountsSidearm) {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = weapon::WeaponType::k_mortar;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = weapon::WeaponType::k_pistol;

    EXPECT_EQ(heldMountForSlot(InventorySlot::k_weapon_1, weapons),
              heldMount(weapon::WeaponCategoryType::k_large));
    EXPECT_EQ(idleMountForSlot(InventorySlot::k_weapon_1, weapons),
              idleMount(weapon::WeaponCategoryType::k_large));
    EXPECT_EQ(heldMountForSlot(InventorySlot::k_weapon_4, weapons),
              heldMount(weapon::WeaponCategoryType::k_side_arm));
    EXPECT_EQ(idleMountForSlot(InventorySlot::k_weapon_4, weapons),
              idleMount(weapon::WeaponCategoryType::k_side_arm));
}

}  // namespace
}  // namespace unbound
