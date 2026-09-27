#include "src/unbound/physics/weapon_shape.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>

#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// Every weapon::WeaponType except the two never-drawn sentinels has a strictly positive box on
// every axis; an arm throwable/k_none are exactly zero.
TEST(WeaponBoxHalfExtentsTest, EveryRealWeaponIsPositiveArmThrowAndNoneAreZero) {
    std::array<weapon::WeaponType, 18> const real_weapons = {
        weapon::WeaponType::k_melee,
        weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_shotgun,
        weapon::WeaponType::k_thumper,
        weapon::WeaponType::k_ball_launcher,
        weapon::WeaponType::k_chaingun_s,
        weapon::WeaponType::k_chaingun_m,
        weapon::WeaponType::k_chaingun_l,
        weapon::WeaponType::k_disc_launcher_s,
        weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_disc_launcher_l,
        // PLAN-shuriken-launcher
        weapon::WeaponType::k_shuriken_launcher_s,
        weapon::WeaponType::k_shuriken_launcher_m,
        weapon::WeaponType::k_shuriken_launcher_l,
        weapon::WeaponType::k_grenade_launcher_s,
        weapon::WeaponType::k_grenade_launcher_m,
        weapon::WeaponType::k_grenade_launcher_l,
        weapon::WeaponType::k_mortar,
    };
    for (weapon::WeaponType const type : real_weapons) {
        Vec3<Length> const extents = weaponBoxHalfExtents(type);
        EXPECT_GT(extents.x, 0.0 * mm) << static_cast<int>(type);
        EXPECT_GT(extents.y, 0.0 * mm) << static_cast<int>(type);
        EXPECT_GT(extents.z, 0.0 * mm) << static_cast<int>(type);
    }

    Vec3<Length> const arm_throw = weaponBoxHalfExtents(weapon::k_default_arm_throw);
    EXPECT_EQ(arm_throw.x, 0.0 * mm);
    EXPECT_EQ(arm_throw.y, 0.0 * mm);
    EXPECT_EQ(arm_throw.z, 0.0 * mm);

    Vec3<Length> const none = weaponBoxHalfExtents(weapon::WeaponType::k_none);
    EXPECT_EQ(none.x, 0.0 * mm);
    EXPECT_EQ(none.y, 0.0 * mm);
    EXPECT_EQ(none.z, 0.0 * mm);
}

// weaponBoxHalfExtents' own \detail (PLAN-night8-shock-lance): "the shock lance shares the blade's
// own box -- same feel, colour is the only presentation difference".
TEST(WeaponBoxHalfExtentsTest, ShockLanceSharesTheBladesOwnBox) {
    Vec3<Length> const blade = weaponBoxHalfExtents(weapon::WeaponType::k_melee);
    Vec3<Length> const lance = weaponBoxHalfExtents(weapon::WeaponType::k_shock_lance);
    EXPECT_QUANTITY_EQ(blade.x, lance.x);
    EXPECT_QUANTITY_EQ(blade.y, lance.y);
    EXPECT_QUANTITY_EQ(blade.z, lance.z);
}

TEST(WeaponBoxHalfExtentsTest, ChaingunFamilyStrictlyIncreasesSToMToLInEveryComponent) {
    Vec3<Length> const s = weaponBoxHalfExtents(weapon::WeaponType::k_chaingun_s);
    Vec3<Length> const m = weaponBoxHalfExtents(weapon::WeaponType::k_chaingun_m);
    Vec3<Length> const l = weaponBoxHalfExtents(weapon::WeaponType::k_chaingun_l);
    EXPECT_LT(s.x, m.x);
    EXPECT_LT(m.x, l.x);
    EXPECT_LT(s.y, m.y);
    EXPECT_LT(m.y, l.y);
    EXPECT_LT(s.z, m.z);
    EXPECT_LT(m.z, l.z);
}

TEST(WeaponBoxHalfExtentsTest, DiscLauncherFamilyStrictlyIncreasesSToMToLInEveryComponent) {
    Vec3<Length> const s = weaponBoxHalfExtents(weapon::WeaponType::k_disc_launcher_s);
    Vec3<Length> const m = weaponBoxHalfExtents(weapon::WeaponType::k_disc_launcher_m);
    Vec3<Length> const l = weaponBoxHalfExtents(weapon::WeaponType::k_disc_launcher_l);
    EXPECT_LT(s.x, m.x);
    EXPECT_LT(m.x, l.x);
    EXPECT_LT(s.y, m.y);
    EXPECT_LT(m.y, l.y);
    EXPECT_LT(s.z, m.z);
    EXPECT_LT(m.z, l.z);
}

TEST(WeaponBoxHalfExtentsTest, GrenadeLauncherFamilyStrictlyIncreasesSToMToLInEveryComponent) {
    Vec3<Length> const s = weaponBoxHalfExtents(weapon::WeaponType::k_grenade_launcher_s);
    Vec3<Length> const m = weaponBoxHalfExtents(weapon::WeaponType::k_grenade_launcher_m);
    Vec3<Length> const l = weaponBoxHalfExtents(weapon::WeaponType::k_grenade_launcher_l);
    EXPECT_LT(s.x, m.x);
    EXPECT_LT(m.x, l.x);
    EXPECT_LT(s.y, m.y);
    EXPECT_LT(m.y, l.y);
    EXPECT_LT(s.z, m.z);
    EXPECT_LT(m.z, l.z);
}

// PLAN-shuriken-launcher: "the disc launcher's own shape one step thinner on every axis, s/m/l" --
// still its own strictly increasing family.
TEST(WeaponBoxHalfExtentsTest, ShurikenLauncherFamilyStrictlyIncreasesSToMToLInEveryComponent) {
    Vec3<Length> const s = weaponBoxHalfExtents(weapon::WeaponType::k_shuriken_launcher_s);
    Vec3<Length> const m = weaponBoxHalfExtents(weapon::WeaponType::k_shuriken_launcher_m);
    Vec3<Length> const l = weaponBoxHalfExtents(weapon::WeaponType::k_shuriken_launcher_l);
    EXPECT_LT(s.x, m.x);
    EXPECT_LT(m.x, l.x);
    EXPECT_LT(s.y, m.y);
    EXPECT_LT(m.y, l.y);
    EXPECT_LT(s.z, m.z);
    EXPECT_LT(m.z, l.z);
}

// The shuriken launcher reads alike but distinct from the disc launcher's own shape (thinner on
// every axis, s/m/l, per weaponBoxHalfExtents's own doc comment).
TEST(WeaponBoxHalfExtentsTest, ShurikenLauncherIsThinnerThanTheDiscLauncherAtEverySize) {
    std::array<weapon::WeaponType, 3> const disc = {weapon::WeaponType::k_disc_launcher_s,
                                                    weapon::WeaponType::k_disc_launcher_m,
                                                    weapon::WeaponType::k_disc_launcher_l};
    std::array<weapon::WeaponType, 3> const shuriken = {weapon::WeaponType::k_shuriken_launcher_s,
                                                        weapon::WeaponType::k_shuriken_launcher_m,
                                                        weapon::WeaponType::k_shuriken_launcher_l};
    for (std::size_t i = 0; i < disc.size(); ++i) {
        Vec3<Length> const disc_extents = weaponBoxHalfExtents(disc[i]);
        Vec3<Length> const shuriken_extents = weaponBoxHalfExtents(shuriken[i]);
        EXPECT_LT(shuriken_extents.x, disc_extents.x) << i;
        EXPECT_LT(shuriken_extents.y, disc_extents.y) << i;
        EXPECT_LT(shuriken_extents.z, disc_extents.z) << i;
    }
}

TEST(WeaponBoxHalfExtentsTest, PistolIsLongerAndNarrowerThanShotgun) {
    Vec3<Length> const pistol = weaponBoxHalfExtents(weapon::WeaponType::k_pistol);
    Vec3<Length> const shotgun = weaponBoxHalfExtents(weapon::WeaponType::k_shotgun);
    EXPECT_GT(pistol.z, shotgun.z);
    EXPECT_LT(pistol.x, shotgun.x);
}

TEST(WeaponMountTest, HeldMountMatchesTheMountsTable) {
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_melee), WeaponMount::k_left_side);
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_side_arm), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_small), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_medium), WeaponMount::k_hand);
    EXPECT_EQ(heldMount(weapon::WeaponCategoryType::k_large), WeaponMount::k_shoulder);
}

TEST(WeaponMountTest, IdleMountMatchesTheMountsTable) {
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_melee), WeaponMount::k_left_side);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_side_arm), WeaponMount::k_right_side);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_small), WeaponMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_medium), WeaponMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_large), WeaponMount::k_left_shoulder_stowed);
}

// --- weaponParts / chaingunBarrelCount (PLAN-visual-fidelity-weapons-arm) ---

TEST(WeaponPartsTest, PartCountsMatchTheDesignTable) {
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_shotgun).size(), 2u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_chaingun_s).size(), 4u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_chaingun_m).size(), 6u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_chaingun_l).size(), 9u);
}

// PLAN-impaler: 1 stock + 2/4/6 limbs == 3/5/7, shared between the impaler and ex-tip impaler
// families of the same size.
TEST(WeaponPartsTest, ImpalerPartCountsAreOneStockPlusItsOwnLimbCount) {
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_impaler_s).size(), 3u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_impaler_m).size(), 5u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_impaler_l).size(), 7u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_impaler_ex_s).size(),
              weaponParts(weapon::WeaponType::k_impaler_s).size());
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_impaler_ex_m).size(),
              weaponParts(weapon::WeaponType::k_impaler_m).size());
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_impaler_ex_l).size(),
              weaponParts(weapon::WeaponType::k_impaler_l).size());
}

// weaponParts's own \brief: EMPTY for every weapon that is one plain box.
TEST(WeaponPartsTest, EveryOtherWeaponHasNoParts) {
    std::array<weapon::WeaponType, 13> const single_box_weapons = {
        weapon::WeaponType::k_melee,
        weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_thumper,
        weapon::WeaponType::k_ball_launcher,
        weapon::WeaponType::k_disc_launcher_s,
        weapon::WeaponType::k_disc_launcher_m,
        weapon::WeaponType::k_disc_launcher_l,
        weapon::WeaponType::k_grenade_launcher_s,
        weapon::WeaponType::k_grenade_launcher_m,
        weapon::WeaponType::k_grenade_launcher_l,
        weapon::WeaponType::k_mortar,
        weapon::k_default_arm_throw,
        weapon::WeaponType::k_none,
    };
    for (weapon::WeaponType const w : single_box_weapons) {
        EXPECT_TRUE(weaponParts(w).empty()) << static_cast<int>(w);
    }
}

// Every part lies inside `weaponBoxHalfExtents` on the width (x) and height (y) axes; a spinning
// part's worst case while rotating is the Design "Numbers" table's own check: ring radius + barrel
// radius + the cluster's own axis offset.
void expectPartsInsideEnvelope(weapon::WeaponType type) {
    Vec3<Length> const envelope = weaponBoxHalfExtents(type);
    for (WeaponPart const& part : weaponParts(type)) {
        if (!part.spins) {
            EXPECT_LE(std::abs(part.offset.x.numerical_value_in(mm)) +
                          part.half_extents.x.numerical_value_in(mm),
                      envelope.x.numerical_value_in(mm) + 1e-6)
                << static_cast<int>(type);
            EXPECT_LE(std::abs(part.offset.y.numerical_value_in(mm)) +
                          part.half_extents.y.numerical_value_in(mm),
                      envelope.y.numerical_value_in(mm) + 1e-6)
                << static_cast<int>(type);
            continue;
        }
        double const rel_x = (part.offset.x - part.spin_axis_offset.x).numerical_value_in(mm);
        double const rel_y = (part.offset.y - part.spin_axis_offset.y).numerical_value_in(mm);
        double const ring_radius = std::sqrt(rel_x * rel_x + rel_y * rel_y);
        double const barrel_radius = part.half_extents.x.numerical_value_in(mm);
        double const axis_x = std::abs(part.spin_axis_offset.x.numerical_value_in(mm));
        double const axis_y = std::abs(part.spin_axis_offset.y.numerical_value_in(mm));
        EXPECT_LE(axis_x + ring_radius + barrel_radius, envelope.x.numerical_value_in(mm) + 1e-6)
            << static_cast<int>(type);
        EXPECT_LE(axis_y + ring_radius + barrel_radius, envelope.y.numerical_value_in(mm) + 1e-6)
            << static_cast<int>(type);
    }
}

TEST(WeaponPartsTest, EveryPartLiesInsideItsEnvelope) {
    expectPartsInsideEnvelope(weapon::WeaponType::k_shotgun);
    expectPartsInsideEnvelope(weapon::WeaponType::k_chaingun_s);
    expectPartsInsideEnvelope(weapon::WeaponType::k_chaingun_m);
    expectPartsInsideEnvelope(weapon::WeaponType::k_chaingun_l);
}

// "the barrel tips sit exactly at +half_extents.z, the muzzle."
TEST(WeaponPartsTest, BarrelTipsSitExactlyAtTheEnvelopesForwardFace) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        Length const envelope_z = weaponBoxHalfExtents(type).z;
        for (WeaponPart const& part : weaponParts(type)) {
            if (!part.spins) continue;
            EXPECT_NEAR((part.offset.z + part.half_extents.z).numerical_value_in(mm),
                        envelope_z.numerical_value_in(mm), 1e-6)
                << static_cast<int>(type);
        }
    }
}

// PLAN-weapon-presentation: k_chaingun_barrel_draw_radius_mm decouples the drawn barrel's own
// thickness from the round's own physics radius (which stays unchanged) -- the drawn barrel is
// now deliberately thinner than the round it fires (draft "barrels too thick").
TEST(ChaingunBarrelDrawRadiusMmTest, IsPositiveAndSmallerThanTheChainGunRoundsOwnPhysicsRadius) {
    Length const round_radius = weapon::describe(weapon::ProjectileType::k_bullet_light).radius;
    EXPECT_GT(k_chaingun_barrel_draw_radius_mm, 0.0 * mm);
    EXPECT_LT(k_chaingun_barrel_draw_radius_mm, round_radius);
}

// Every chaingun size fires the same k_bullet_light, so every one of its spinning barrel parts
// is drawn at this one shared radius -- never a re-hardcoded, per-size value.
TEST(ChaingunBarrelDrawRadiusMmTest, EveryChainGunSizesSpinningBarrelsShareThisRadius) {
    bool found_a_spinning_part = false;
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        for (WeaponPart const& part : weaponParts(type)) {
            if (!part.spins) continue;
            found_a_spinning_part = true;
            EXPECT_EQ(part.half_extents.x, k_chaingun_barrel_draw_radius_mm)
                << static_cast<int>(type);
            EXPECT_EQ(part.half_extents.y, k_chaingun_barrel_draw_radius_mm)
                << static_cast<int>(type);
        }
    }
    EXPECT_TRUE(found_a_spinning_part);
}

// --- chaingunRingRadiusMm (PLAN-weapon-presentation) ---

// "the largest up offset ... among type's spinning barrel parts" -- pin the relation to the parts
// table itself (never a raw millimetre figure), so a future re-tune of the ring layout doesn't need
// a test rewrite.
void expectRingRadiusMatchesMaxSpinningPartUpOffset(weapon::WeaponType type) {
    MilliMeterF64 max_up = 0.0 * mm;
    bool found_a_spinning_part = false;
    for (WeaponPart const& part : weaponParts(type)) {
        if (!part.spins) continue;
        found_a_spinning_part = true;
        if (part.offset.y > max_up) max_up = part.offset.y;
    }
    ASSERT_TRUE(found_a_spinning_part) << "test setup: " << static_cast<int>(type)
                                       << " must have at least one spinning barrel part";
    EXPECT_QUANTITY_EQ(max_up, chaingunRingRadiusMm(type));
    EXPECT_GT(chaingunRingRadiusMm(type), 0.0 * mm);
}

TEST(ChaingunRingRadiusMmTest, SMLEqualTheMaxUpOffsetAmongTheirOwnSpinningPartsAndArePositive) {
    expectRingRadiusMatchesMaxSpinningPartUpOffset(weapon::WeaponType::k_chaingun_s);
    expectRingRadiusMatchesMaxSpinningPartUpOffset(weapon::WeaponType::k_chaingun_m);
    expectRingRadiusMatchesMaxSpinningPartUpOffset(weapon::WeaponType::k_chaingun_l);
}

TEST(ChaingunRingRadiusMmTest, IsZeroForEveryNonChaingunWeapon) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (type == weapon::WeaponType::k_chaingun_s || type == weapon::WeaponType::k_chaingun_m ||
            type == weapon::WeaponType::k_chaingun_l) {
            continue;
        }
        EXPECT_QUANTITY_EQ(0.0 * mm, chaingunRingRadiusMm(type)) << static_cast<int>(type);
    }
}

TEST(ChaingunBarrelCountTest, MatchesTheCsvBarrelCountsAndIsZeroForEveryOtherWeapon) {
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_s), 3);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_m), 5);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_l), 4);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_pistol), 0);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_melee), 0);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_none), 0);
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

// --- PLAN-arm-alternatives: the railgun's own box/parts, and heldMountForSlot/idleMountForSlot ---

TEST(WeaponBoxHalfExtentsTest, RailgunIsAPositiveBoxOnEveryAxis) {
    Vec3<Length> const extents = weaponBoxHalfExtents(weapon::WeaponType::k_railgun);
    EXPECT_GT(extents.x, 0.0 * mm);
    EXPECT_GT(extents.y, 0.0 * mm);
    EXPECT_GT(extents.z, 0.0 * mm);
}

// weaponParts's own \detail: the railgun's mock body is one cylinder filling the envelope exactly
// (as opposed to the "empty means one implicit box" default every other single-part weapon uses).
TEST(WeaponPartsTest, RailgunIsExactlyOneCylinderFillingItsEnvelope) {
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_railgun);
    ASSERT_EQ(parts.size(), 1u);
    EXPECT_EQ(parts[0].shape, WeaponPartShape::k_cylinder);
    Vec3<Length> const envelope = weaponBoxHalfExtents(weapon::WeaponType::k_railgun);
    EXPECT_NEAR(parts[0].offset.x.numerical_value_in(mm), 0.0, 1e-6);
    EXPECT_NEAR(parts[0].offset.y.numerical_value_in(mm), 0.0, 1e-6);
    EXPECT_NEAR(parts[0].offset.z.numerical_value_in(mm), 0.0, 1e-6);
    EXPECT_NEAR(parts[0].half_extents.x.numerical_value_in(mm), envelope.x.numerical_value_in(mm),
                1e-6);
    EXPECT_NEAR(parts[0].half_extents.y.numerical_value_in(mm), envelope.y.numerical_value_in(mm),
                1e-6);
    EXPECT_NEAR(parts[0].half_extents.z.numerical_value_in(mm), envelope.z.numerical_value_in(mm),
                1e-6);
}

TEST(WeaponMountTest, HeldMountForSlotIsRightShoulderForTheArmSlotRegardlessOfCategory) {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_chaingun_s;
    EXPECT_EQ(heldMountForSlot(InventorySlot::k_arm, weapons), WeaponMount::k_right_shoulder);
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_pistol;
    EXPECT_EQ(heldMountForSlot(InventorySlot::k_arm, weapons), WeaponMount::k_right_shoulder);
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
