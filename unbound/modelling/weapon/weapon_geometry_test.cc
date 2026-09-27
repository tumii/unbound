#include "unbound/modelling/weapon/weapon_geometry.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <span>

#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

double asMm(MilliMeterI32 length) { return static_cast<double>(length.numerical_value_in(mm)); }

void expectStrictlyIncreasing(weapon::WeaponType s_type, weapon::WeaponType m_type,
                              weapon::WeaponType l_type) {
    FrameOffsetMm const s = weaponBoxHalfExtents(s_type);
    FrameOffsetMm const m = weaponBoxHalfExtents(m_type);
    FrameOffsetMm const l = weaponBoxHalfExtents(l_type);
    EXPECT_LT(s.right, m.right);
    EXPECT_LT(m.right, l.right);
    EXPECT_LT(s.up, m.up);
    EXPECT_LT(m.up, l.up);
    EXPECT_LT(s.forward, m.forward);
    EXPECT_LT(m.forward, l.forward);
}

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
        weapon::WeaponType::k_shuriken_launcher_s,
        weapon::WeaponType::k_shuriken_launcher_m,
        weapon::WeaponType::k_shuriken_launcher_l,
        weapon::WeaponType::k_grenade_launcher_s,
        weapon::WeaponType::k_grenade_launcher_m,
        weapon::WeaponType::k_grenade_launcher_l,
        weapon::WeaponType::k_mortar,
    };
    for (weapon::WeaponType const type : real_weapons) {
        FrameOffsetMm const extents = weaponBoxHalfExtents(type);
        EXPECT_GT(extents.right, 0 * mm) << static_cast<int>(type);
        EXPECT_GT(extents.up, 0 * mm) << static_cast<int>(type);
        EXPECT_GT(extents.forward, 0 * mm) << static_cast<int>(type);
    }
    FrameOffsetMm const zero{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    EXPECT_EQ(weaponBoxHalfExtents(weapon::k_default_arm_throw), zero);
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_none), zero);
}

TEST(WeaponBoxHalfExtentsTest, ShockLanceSharesTheBladesOwnBox) {
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_melee),
              weaponBoxHalfExtents(weapon::WeaponType::k_shock_lance));
}

TEST(WeaponBoxHalfExtentsTest, FamiliesStrictlyIncreaseSToMToLInEveryComponent) {
    expectStrictlyIncreasing(weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
                             weapon::WeaponType::k_chaingun_l);
    expectStrictlyIncreasing(weapon::WeaponType::k_disc_launcher_s,
                             weapon::WeaponType::k_disc_launcher_m,
                             weapon::WeaponType::k_disc_launcher_l);
    expectStrictlyIncreasing(weapon::WeaponType::k_grenade_launcher_s,
                             weapon::WeaponType::k_grenade_launcher_m,
                             weapon::WeaponType::k_grenade_launcher_l);
    expectStrictlyIncreasing(weapon::WeaponType::k_shuriken_launcher_s,
                             weapon::WeaponType::k_shuriken_launcher_m,
                             weapon::WeaponType::k_shuriken_launcher_l);
}

TEST(WeaponBoxHalfExtentsTest, ShurikenLauncherIsThinnerThanTheDiscLauncherAtEverySize) {
    std::array<weapon::WeaponType, 3> const disc = {weapon::WeaponType::k_disc_launcher_s,
                                                    weapon::WeaponType::k_disc_launcher_m,
                                                    weapon::WeaponType::k_disc_launcher_l};
    std::array<weapon::WeaponType, 3> const shuriken = {weapon::WeaponType::k_shuriken_launcher_s,
                                                        weapon::WeaponType::k_shuriken_launcher_m,
                                                        weapon::WeaponType::k_shuriken_launcher_l};
    for (std::size_t i = 0; i < disc.size(); ++i) {
        FrameOffsetMm const disc_extents = weaponBoxHalfExtents(disc[i]);
        FrameOffsetMm const shuriken_extents = weaponBoxHalfExtents(shuriken[i]);
        EXPECT_LT(shuriken_extents.right, disc_extents.right) << i;
        EXPECT_LT(shuriken_extents.up, disc_extents.up) << i;
        EXPECT_LT(shuriken_extents.forward, disc_extents.forward) << i;
    }
}

TEST(WeaponBoxHalfExtentsTest, PistolIsLongerAndNarrowerThanShotgun) {
    FrameOffsetMm const pistol = weaponBoxHalfExtents(weapon::WeaponType::k_pistol);
    FrameOffsetMm const shotgun = weaponBoxHalfExtents(weapon::WeaponType::k_shotgun);
    EXPECT_GT(pistol.forward, shotgun.forward);
    EXPECT_LT(pistol.right, shotgun.right);
}

TEST(WeaponBoxHalfExtentsTest, RailgunIsAPositiveBoxOnEveryAxis) {
    FrameOffsetMm const extents = weaponBoxHalfExtents(weapon::WeaponType::k_railgun);
    EXPECT_GT(extents.right, 0 * mm);
    EXPECT_GT(extents.up, 0 * mm);
    EXPECT_GT(extents.forward, 0 * mm);
}

TEST(WeaponPartsTest, PartCountsMatchTheDesignTable) {
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_shotgun).size(), 2u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_chaingun_s).size(), 4u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_chaingun_m).size(), 6u);
    EXPECT_EQ(weaponParts(weapon::WeaponType::k_chaingun_l).size(), 9u);
}

TEST(WeaponPartsTest, ImpalerPartCountsAreOneStockPlusItsOwnLimbCount) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l, weapon::WeaponType::k_impaler_ex_s,
          weapon::WeaponType::k_impaler_ex_m, weapon::WeaponType::k_impaler_ex_l}) {
        EXPECT_EQ(weaponParts(type).size(), crossbowLimbCount(type) + 1u) << static_cast<int>(type);
    }
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_s), 2);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_m), 4);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_l), 6);
}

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

void expectPartsInsideEnvelope(weapon::WeaponType type) {
    FrameOffsetMm const envelope = weaponBoxHalfExtents(type);
    for (WeaponPart const& part : weaponParts(type)) {
        if (!part.spins) {
            EXPECT_LE(asMm(part.offset.right < 0 * mm ? -part.offset.right : part.offset.right) +
                          asMm(part.half_extents.right),
                      asMm(envelope.right))
                << static_cast<int>(type);
            EXPECT_LE(asMm(part.offset.up < 0 * mm ? -part.offset.up : part.offset.up) +
                          asMm(part.half_extents.up),
                      asMm(envelope.up))
                << static_cast<int>(type);
            continue;
        }
        double const rel_right = asMm(part.offset.right - part.spin_axis_offset.right);
        double const rel_up = asMm(part.offset.up - part.spin_axis_offset.up);
        double const ring_radius = std::sqrt(rel_right * rel_right + rel_up * rel_up);
        double const barrel_radius = asMm(part.half_extents.right);
        double const axis_right = std::abs(asMm(part.spin_axis_offset.right));
        EXPECT_LE(axis_right + ring_radius + barrel_radius, asMm(envelope.right) + 1.0)
            << static_cast<int>(type);
        EXPECT_LE(ring_radius + barrel_radius, asMm(envelope.up) + 1.0) << static_cast<int>(type);
    }
}

TEST(WeaponPartsTest, EveryPartLiesInsideItsEnvelope) {
    expectPartsInsideEnvelope(weapon::WeaponType::k_shotgun);
    expectPartsInsideEnvelope(weapon::WeaponType::k_chaingun_s);
    expectPartsInsideEnvelope(weapon::WeaponType::k_chaingun_m);
    expectPartsInsideEnvelope(weapon::WeaponType::k_chaingun_l);
}

TEST(WeaponPartsTest, BarrelTipsSitExactlyAtTheEnvelopesForwardFace) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        MilliMeterI32 const envelope_forward = weaponBoxHalfExtents(type).forward;
        for (WeaponPart const& part : weaponParts(type)) {
            if (!part.spins) continue;
            EXPECT_EQ(part.offset.forward + part.half_extents.forward, envelope_forward)
                << static_cast<int>(type);
        }
    }
}

TEST(WeaponPartsTest, RailgunIsExactlyOneCylinderFillingItsEnvelope) {
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_railgun);
    ASSERT_EQ(parts.size(), 1u);
    EXPECT_EQ(parts[0].shape, WeaponPartShape::k_cylinder);
    EXPECT_EQ(parts[0].offset, (FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm}));
    EXPECT_EQ(parts[0].half_extents, weaponBoxHalfExtents(weapon::WeaponType::k_railgun));
}

TEST(ChaingunBarrelDrawRadiusTest, IsPositiveAndSmallerThanTheChainGunRoundsOwnPhysicsRadius) {
    MilliMeterF64 const round_radius =
        weapon::describe(weapon::ProjectileType::k_bullet_light).radius;
    EXPECT_GT(k_chaingun_barrel_draw_radius, 0 * mm);
    EXPECT_LT(MilliMeterF64{k_chaingun_barrel_draw_radius}, round_radius);
}

TEST(ChaingunBarrelDrawRadiusTest, EveryChainGunSizesSpinningBarrelsShareThisRadius) {
    bool found_a_spinning_part = false;
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        for (WeaponPart const& part : weaponParts(type)) {
            if (!part.spins) continue;
            found_a_spinning_part = true;
            EXPECT_EQ(part.half_extents.right, k_chaingun_barrel_draw_radius)
                << static_cast<int>(type);
            EXPECT_EQ(part.half_extents.up, k_chaingun_barrel_draw_radius)
                << static_cast<int>(type);
        }
    }
    EXPECT_TRUE(found_a_spinning_part);
}

void expectMuzzleOffsetIsTheTopOfTheBarrelRing(weapon::WeaponType type) {
    MilliMeterI32 max_up = 0 * mm;
    bool found_a_spinning_part = false;
    for (WeaponPart const& part : weaponParts(type)) {
        if (!part.spins) continue;
        found_a_spinning_part = true;
        if (part.offset.up > max_up) max_up = part.offset.up;
    }
    ASSERT_TRUE(found_a_spinning_part) << static_cast<int>(type);
    EXPECT_EQ(weaponMuzzleOffset(type),
              (FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = max_up}));
    EXPECT_GT(weaponMuzzleOffset(type).up, 0 * mm);
}

TEST(WeaponMuzzleOffsetTest, ChaingunsLeaveAtTheTopOfTheirBarrelRing) {
    expectMuzzleOffsetIsTheTopOfTheBarrelRing(weapon::WeaponType::k_chaingun_s);
    expectMuzzleOffsetIsTheTopOfTheBarrelRing(weapon::WeaponType::k_chaingun_m);
    expectMuzzleOffsetIsTheTopOfTheBarrelRing(weapon::WeaponType::k_chaingun_l);
}

TEST(WeaponMuzzleOffsetTest, IsZeroForEveryNonChaingunWeapon) {
    FrameOffsetMm const zero{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (type == weapon::WeaponType::k_chaingun_s || type == weapon::WeaponType::k_chaingun_m ||
            type == weapon::WeaponType::k_chaingun_l) {
            continue;
        }
        EXPECT_EQ(weaponMuzzleOffset(type), zero) << static_cast<int>(type);
    }
}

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

TEST(ChaingunBarrelCountTest, MatchesTheCsvBarrelCountsAndIsZeroForEveryOtherWeapon) {
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_s), 3);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_m), 5);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_l), 4);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_pistol), 0);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_melee), 0);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_none), 0);
}

}  // namespace
}  // namespace unbound
