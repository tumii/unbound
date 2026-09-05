#include "src/unbound/physics/weapon_shape.hpp"

#include <gtest/gtest.h>

#include <array>

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// Every WeaponType except the two never-drawn sentinels has a strictly positive box on every
// axis; k_arm_throw/k_none are exactly zero.
TEST(WeaponBoxHalfExtentsTest, EveryRealWeaponIsPositiveArmThrowAndNoneAreZero) {
    std::array<WeaponType, 15> const real_weapons = {
        WeaponType::k_melee,
        WeaponType::k_pistol,
        WeaponType::k_shotgun,
        WeaponType::k_thumper,
        WeaponType::k_ball_launcher,
        WeaponType::k_chaingun_s,
        WeaponType::k_chaingun_m,
        WeaponType::k_chaingun_l,
        WeaponType::k_disc_launcher_s,
        WeaponType::k_disc_launcher_m,
        WeaponType::k_disc_launcher_l,
        WeaponType::k_grenade_launcher_s,
        WeaponType::k_grenade_launcher_m,
        WeaponType::k_grenade_launcher_l,
        WeaponType::k_mortar,
    };
    for (WeaponType const type : real_weapons) {
        Vec3<Length> const extents = weaponBoxHalfExtents(type);
        EXPECT_GT(extents.x, 0.0 * mm) << static_cast<int>(type);
        EXPECT_GT(extents.y, 0.0 * mm) << static_cast<int>(type);
        EXPECT_GT(extents.z, 0.0 * mm) << static_cast<int>(type);
    }

    Vec3<Length> const arm_throw = weaponBoxHalfExtents(WeaponType::k_arm_throw);
    EXPECT_EQ(arm_throw.x, 0.0 * mm);
    EXPECT_EQ(arm_throw.y, 0.0 * mm);
    EXPECT_EQ(arm_throw.z, 0.0 * mm);

    Vec3<Length> const none = weaponBoxHalfExtents(WeaponType::k_none);
    EXPECT_EQ(none.x, 0.0 * mm);
    EXPECT_EQ(none.y, 0.0 * mm);
    EXPECT_EQ(none.z, 0.0 * mm);
}

TEST(WeaponBoxHalfExtentsTest, ChaingunFamilyStrictlyIncreasesSToMToLInEveryComponent) {
    Vec3<Length> const s = weaponBoxHalfExtents(WeaponType::k_chaingun_s);
    Vec3<Length> const m = weaponBoxHalfExtents(WeaponType::k_chaingun_m);
    Vec3<Length> const l = weaponBoxHalfExtents(WeaponType::k_chaingun_l);
    EXPECT_LT(s.x, m.x);
    EXPECT_LT(m.x, l.x);
    EXPECT_LT(s.y, m.y);
    EXPECT_LT(m.y, l.y);
    EXPECT_LT(s.z, m.z);
    EXPECT_LT(m.z, l.z);
}

TEST(WeaponBoxHalfExtentsTest, DiscLauncherFamilyStrictlyIncreasesSToMToLInEveryComponent) {
    Vec3<Length> const s = weaponBoxHalfExtents(WeaponType::k_disc_launcher_s);
    Vec3<Length> const m = weaponBoxHalfExtents(WeaponType::k_disc_launcher_m);
    Vec3<Length> const l = weaponBoxHalfExtents(WeaponType::k_disc_launcher_l);
    EXPECT_LT(s.x, m.x);
    EXPECT_LT(m.x, l.x);
    EXPECT_LT(s.y, m.y);
    EXPECT_LT(m.y, l.y);
    EXPECT_LT(s.z, m.z);
    EXPECT_LT(m.z, l.z);
}

TEST(WeaponBoxHalfExtentsTest, GrenadeLauncherFamilyStrictlyIncreasesSToMToLInEveryComponent) {
    Vec3<Length> const s = weaponBoxHalfExtents(WeaponType::k_grenade_launcher_s);
    Vec3<Length> const m = weaponBoxHalfExtents(WeaponType::k_grenade_launcher_m);
    Vec3<Length> const l = weaponBoxHalfExtents(WeaponType::k_grenade_launcher_l);
    EXPECT_LT(s.x, m.x);
    EXPECT_LT(m.x, l.x);
    EXPECT_LT(s.y, m.y);
    EXPECT_LT(m.y, l.y);
    EXPECT_LT(s.z, m.z);
    EXPECT_LT(m.z, l.z);
}

TEST(WeaponBoxHalfExtentsTest, PistolIsLongerAndNarrowerThanShotgun) {
    Vec3<Length> const pistol = weaponBoxHalfExtents(WeaponType::k_pistol);
    Vec3<Length> const shotgun = weaponBoxHalfExtents(WeaponType::k_shotgun);
    EXPECT_GT(pistol.z, shotgun.z);
    EXPECT_LT(pistol.x, shotgun.x);
}

TEST(WeaponMountTest, HeldMountMatchesTheMountsTable) {
    EXPECT_EQ(heldMount(SlotCategory::k_melee), WeaponMount::k_left_side);
    EXPECT_EQ(heldMount(SlotCategory::k_sidearm), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(SlotCategory::k_small), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(SlotCategory::k_medium), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(SlotCategory::k_large), WeaponMount::k_shoulder);
}

TEST(WeaponMountTest, IdleMountMatchesTheMountsTable) {
    EXPECT_EQ(idleMount(SlotCategory::k_melee), WeaponMount::k_left_side);
    EXPECT_EQ(idleMount(SlotCategory::k_sidearm), WeaponMount::k_right_side);
    EXPECT_EQ(idleMount(SlotCategory::k_small), WeaponMount::k_back);
    EXPECT_EQ(idleMount(SlotCategory::k_medium), WeaponMount::k_back);
    EXPECT_EQ(idleMount(SlotCategory::k_large), WeaponMount::k_back);
}

}  // namespace
}  // namespace unbound
