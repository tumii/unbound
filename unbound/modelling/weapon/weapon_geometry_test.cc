/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/modelling/weapon/weapon_geometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/drawn_weapon_parts.hpp"
#include "unbound/modelling/weapon/round_size.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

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

// weaponBoxHalfExtents' family contract: `forward` strictly increases, `right` never decreases,
// `up` never decreases unless `up_may_drop_to_l` (the chaingun L's side-by-side clusters).
void expectFamilyGrows(weapon::WeaponType s_type, weapon::WeaponType m_type,
                       weapon::WeaponType l_type, bool up_may_drop_to_l = false) {
    FrameOffsetMm const s = weaponBoxHalfExtents(s_type);
    FrameOffsetMm const m = weaponBoxHalfExtents(m_type);
    FrameOffsetMm const l = weaponBoxHalfExtents(l_type);
    EXPECT_LE(s.right, m.right);
    EXPECT_LE(m.right, l.right);
    EXPECT_LE(s.up, m.up);
    if (!up_may_drop_to_l) EXPECT_LE(m.up, l.up);
    EXPECT_LT(s.forward, m.forward);
    EXPECT_LT(m.forward, l.forward);
}

TEST(WeaponBoxHalfExtentsTest, EveryRealWeaponIsPositiveArmThrowAndNoneAreZero) {
    std::array<weapon::WeaponType, 20> const real_weapons = {
        weapon::WeaponType::k_sword,
        weapon::WeaponType::k_pistol,
        weapon::WeaponType::k_shotgun,
        weapon::WeaponType::k_thumper,
        weapon::WeaponType::k_ball_launcher,
        weapon::WeaponType::k_impaler_xs,
        weapon::WeaponType::k_imploder_xs,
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

TEST(WeaponBoxHalfExtentsTest, ShockBatonSharesTheBladesOwnBox) {
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_sword),
              weaponBoxHalfExtents(weapon::WeaponType::k_shock_baton));
}

TEST(WeaponBoxHalfExtentsTest, FamiliesGrowLongerAndNeverNarrowerSToMToL) {
    expectFamilyGrows(weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
                      weapon::WeaponType::k_chaingun_l, true);
    expectFamilyGrows(weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
                      weapon::WeaponType::k_disc_launcher_l);
    expectFamilyGrows(weapon::WeaponType::k_grenade_launcher_s,
                      weapon::WeaponType::k_grenade_launcher_m,
                      weapon::WeaponType::k_grenade_launcher_l);
    expectFamilyGrows(weapon::WeaponType::k_shuriken_launcher_s,
                      weapon::WeaponType::k_shuriken_launcher_m,
                      weapon::WeaponType::k_shuriken_launcher_l);
    expectFamilyGrows(weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
                      weapon::WeaponType::k_impaler_l);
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

TEST(WeaponPartsTest, ImpalerPartCountsAreOneStockPlusTwoHalvesPerLimb) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l, weapon::WeaponType::k_imploder_s,
          weapon::WeaponType::k_imploder_m, weapon::WeaponType::k_imploder_l}) {
        EXPECT_EQ(weaponParts(type).size(), (2u * crossbowLimbCount(type)) + 1u)
            << static_cast<int>(type);
    }
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_s), 2);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_m), 4);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_l), 6);
}

TEST(WeaponPartsTest, EveryOtherWeaponHasNoParts) {
    std::array<weapon::WeaponType, 6> const single_box_weapons = {
        weapon::WeaponType::k_sword,           weapon::WeaponType::k_disc_launcher_s,
        weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_disc_launcher_l,
        weapon::k_default_arm_throw,           weapon::WeaponType::k_none,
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

void expectSingleMuzzleIsTheTopOfTheBarrelRing(weapon::WeaponType type) {
    MilliMeterI32 max_up = 0 * mm;
    bool found_a_spinning_part = false;
    for (WeaponPart const& part : weaponParts(type)) {
        if (!part.spins) continue;
        found_a_spinning_part = true;
        if (part.offset.up > max_up) max_up = part.offset.up;
    }
    ASSERT_TRUE(found_a_spinning_part) << static_cast<int>(type);
    std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(type);
    ASSERT_EQ(muzzles.size(), 1u) << static_cast<int>(type);
    EXPECT_EQ(muzzles[0].right, 0 * mm);
    EXPECT_EQ(muzzles[0].up, max_up);
    EXPECT_GT(muzzles[0].up, 0 * mm);
    EXPECT_LE(muzzles[0].forward, 0 * mm);
}

TEST(WeaponMuzzlesTest, SmallAndMediumChaingunsLeaveAtTheTopOfTheirBarrelRing) {
    expectSingleMuzzleIsTheTopOfTheBarrelRing(weapon::WeaponType::k_chaingun_s);
    expectSingleMuzzleIsTheTopOfTheBarrelRing(weapon::WeaponType::k_chaingun_m);
}

TEST(WeaponMuzzlesTest, LargeChaingunLeavesAtTheRingTopOfEachClusterMirrored) {
    std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(weapon::WeaponType::k_chaingun_l);
    ASSERT_EQ(muzzles.size(), 2u);
    EXPECT_LT(muzzles[0].right, 0 * mm);
    EXPECT_EQ(muzzles[1].right, -muzzles[0].right);
    EXPECT_EQ(muzzles[0].up, muzzles[1].up);
    EXPECT_EQ(muzzles[0].forward, muzzles[1].forward);
    EXPECT_LE(muzzles[0].forward, 0 * mm);
    std::int64_t const up = muzzles[0].up.numerical_value_in(mm);
    for (WeaponPart const& part : weaponParts(weapon::WeaponType::k_chaingun_l)) {
        if (!part.spins) continue;
        FrameOffsetMm const& muzzle =
            part.spin_axis_offset.right < 0 * mm ? muzzles[0] : muzzles[1];
        EXPECT_EQ(muzzle.right, part.spin_axis_offset.right);
        std::int64_t const dr =
            (part.offset.right - part.spin_axis_offset.right).numerical_value_in(mm);
        std::int64_t const du = (part.offset.up - part.spin_axis_offset.up).numerical_value_in(mm);
        std::int64_t const ring_squared = dr * dr + du * du;
        EXPECT_LT((up - 1) * (up - 1), ring_squared);
        EXPECT_LE(ring_squared, (up + 1) * (up + 1));
    }
}

TEST(WeaponMuzzlesTest, EveryOtherSingleMuzzleWeaponLeavesOnTheEnvelopeAxis) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (type == weapon::WeaponType::k_chaingun_s || type == weapon::WeaponType::k_chaingun_m ||
            type == weapon::WeaponType::k_chaingun_l || type == weapon::WeaponType::k_shotgun ||
            type == weapon::WeaponType::k_revolver) {
            continue;
        }
        std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(type);
        ASSERT_EQ(muzzles.size(), 1u) << static_cast<int>(type);
        EXPECT_EQ(muzzles[0].right, 0 * mm) << static_cast<int>(type);
        EXPECT_EQ(muzzles[0].up, 0 * mm) << static_cast<int>(type);
        EXPECT_LE(muzzles[0].forward, 0 * mm) << static_cast<int>(type);
        if (weaponBoxHalfExtents(type).forward == 0 * mm) {
            EXPECT_EQ(muzzles[0].forward, 0 * mm) << static_cast<int>(type);
        }
        EXPECT_EQ(weaponMuzzleAnchor(type), muzzles[0]) << static_cast<int>(type);
    }
}

TEST(CrossbowLimbCountTest, MatchesTheCsvLimbCountsForBothFamiliesAndIsZeroForEveryOtherWeapon) {
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_s), 2);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_m), 4);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_impaler_l), 6);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_imploder_s), 2);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_imploder_m), 4);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_imploder_l), 6);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_chaingun_s), 0);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_pistol), 0);
    EXPECT_EQ(crossbowLimbCount(weapon::WeaponType::k_none), 0);
}

TEST(ChaingunBarrelCountTest, MatchesTheCsvBarrelCountsAndIsZeroForEveryOtherWeapon) {
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_s), 3);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_m), 5);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_chaingun_l), 4);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_pistol), 0);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_sword), 0);
    EXPECT_EQ(chaingunBarrelCount(weapon::WeaponType::k_none), 0);
}

bool isChaingun(weapon::WeaponType type) {
    return type == weapon::WeaponType::k_chaingun_s || type == weapon::WeaponType::k_chaingun_m ||
           type == weapon::WeaponType::k_chaingun_l;
}

bool isImpaler(weapon::WeaponType type) {
    return type == weapon::WeaponType::k_impaler_s || type == weapon::WeaponType::k_impaler_m ||
           type == weapon::WeaponType::k_impaler_l || type == weapon::WeaponType::k_imploder_s ||
           type == weapon::WeaponType::k_imploder_m || type == weapon::WeaponType::k_imploder_l ||
           type == weapon::WeaponType::k_impaler_xs || type == weapon::WeaponType::k_imploder_xs;
}

MilliMeterI32 absMm(MilliMeterI32 v) { return v < 0 * mm ? -v : v; }

TEST(MirroredAcrossRightTest, IsAnInvolutionThatOnlyNegatesRight) {
    for (FrameOffsetMm const offset :
         {FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm},
          FrameOffsetMm{.right = 12 * mm, .forward = 34 * mm, .up = 56 * mm},
          FrameOffsetMm{.right = -7 * mm, .forward = -8 * mm, .up = -9 * mm}}) {
        FrameOffsetMm const mirrored = mirroredAcrossRight(offset);
        EXPECT_EQ(mirrored.right, -offset.right);
        EXPECT_EQ(mirrored.forward, offset.forward);
        EXPECT_EQ(mirrored.up, offset.up);
        EXPECT_EQ(mirroredAcrossRight(mirrored), offset);
    }
}

TEST(WeaponBoxHalfExtentsTest, ZeroExactlyForNoneAndNonRailgunArmWeaponsOverTheWholeRange) {
    FrameOffsetMm const zero{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        FrameOffsetMm const extents = weaponBoxHalfExtents(type);
        bool const zero_class = type == weapon::WeaponType::k_none ||
                                (weapon::category(type) == weapon::WeaponCategoryType::k_arm &&
                                 type != weapon::WeaponType::k_railgun);
        if (zero_class) {
            EXPECT_EQ(extents, zero) << weapon::name(type);
        } else {
            EXPECT_GT(extents.right, 0 * mm) << weapon::name(type);
            EXPECT_GT(extents.forward, 0 * mm) << weapon::name(type);
            EXPECT_GT(extents.up, 0 * mm) << weapon::name(type);
        }
    }
}

TEST(WeaponBoxHalfExtentsTest, ImpalerFamilyGrowsWithSizeAndSharesTheExTipEnvelope) {
    expectStrictlyIncreasing(weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
                             weapon::WeaponType::k_impaler_l);
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_impaler_s),
              weaponBoxHalfExtents(weapon::WeaponType::k_imploder_s));
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_impaler_m),
              weaponBoxHalfExtents(weapon::WeaponType::k_imploder_m));
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_impaler_l),
              weaponBoxHalfExtents(weapon::WeaponType::k_imploder_l));
}

TEST(WeaponPartsTest, EverySizeIsAtMostThePartMaximum) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        EXPECT_LE(weaponParts(type).size(), k_weapon_part_max) << weapon::name(type);
    }
}

TEST(WeaponPartsTest, NonEmptyExactlyForTheListedFamilies) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        bool const listed =
            type == weapon::WeaponType::k_pistol || type == weapon::WeaponType::k_revolver ||
            type == weapon::WeaponType::k_shotgun || isChaingun(type) ||
            type == weapon::WeaponType::k_railgun || type == weapon::WeaponType::k_ball_launcher ||
            type == weapon::WeaponType::k_mortar || type == weapon::WeaponType::k_thumper ||
            type == weapon::WeaponType::k_grenade_launcher_s ||
            type == weapon::WeaponType::k_grenade_launcher_m ||
            type == weapon::WeaponType::k_grenade_launcher_l || isImpaler(type);
        EXPECT_EQ(!weaponParts(type).empty(), listed) << weapon::name(type);
    }
}

TEST(WeaponPartsTest, UnrolledStaticPartsLieInsideTheEnvelopeOnEveryAxis) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        FrameOffsetMm const envelope = weaponBoxHalfExtents(type);
        for (WeaponPart const& part : weaponParts(type)) {
            if (part.spins || part.roll != 0 * deg) continue;
            EXPECT_LE(absMm(part.offset.right) + part.half_extents.right, envelope.right)
                << weapon::name(type);
            EXPECT_LE(absMm(part.offset.forward) + part.half_extents.forward, envelope.forward)
                << weapon::name(type);
            EXPECT_LE(absMm(part.offset.up) + part.half_extents.up, envelope.up)
                << weapon::name(type);
        }
    }
}

TEST(WeaponPartsTest, CrossbowLimbsFitTheEnvelopeAtEveryRoll) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (crossbowLimbCount(type) < 2) continue;
        FrameOffsetMm const envelope = weaponBoxHalfExtents(type);
        int limbs = 0;
        for (WeaponPart const& part : weaponParts(type)) {
            if (!part.spins) continue;
            ++limbs;
            double const s = std::abs(asMm(part.offset.right)) + asMm(part.half_extents.right);
            double const rt = asMm(part.offset.up) + asMm(part.half_extents.up);
            double const reach = std::sqrt((s * s) + (rt * rt));
            EXPECT_LE(reach, asMm(envelope.right)) << weapon::name(type);
            EXPECT_LE(reach, asMm(envelope.up)) << weapon::name(type);
        }
        EXPECT_EQ(limbs, 2 * crossbowLimbCount(type)) << weapon::name(type);
    }
}

// Every cluster (the spinning parts sharing one spin_axis_offset) holds chaingunBarrelCount
// barrels; s and m have one cluster, l two.
TEST(WeaponPartsTest, EachChaingunClusterHoldsItsBarrelCount) {
    for (auto const [type, clusters] :
         {std::pair{weapon::WeaponType::k_chaingun_s, std::size_t{1}},
          std::pair{weapon::WeaponType::k_chaingun_m, std::size_t{1}},
          std::pair{weapon::WeaponType::k_chaingun_l, std::size_t{2}}}) {
        std::vector<std::pair<FrameOffsetMm, int>> per_axis;
        for (WeaponPart const& part : weaponParts(type)) {
            if (!part.spins) continue;
            auto it = std::find_if(per_axis.begin(), per_axis.end(),
                                   [&](auto const& e) { return e.first == part.spin_axis_offset; });
            if (it == per_axis.end()) {
                per_axis.emplace_back(part.spin_axis_offset, 1);
            } else {
                ++it->second;
            }
        }
        EXPECT_EQ(per_axis.size(), clusters) << weapon::name(type);
        for (auto const& [axis, count] : per_axis) {
            EXPECT_EQ(count, chaingunBarrelCount(type)) << weapon::name(type);
        }
    }
}

TEST(ChaingunBarrelCountTest, BarrelAndLimbCountsAreZeroOutsideTheirFamilies) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (!isChaingun(type)) EXPECT_EQ(chaingunBarrelCount(type), 0) << weapon::name(type);
        if (!isImpaler(type)) EXPECT_EQ(crossbowLimbCount(type), 0) << weapon::name(type);
    }
}

TEST(WeaponMuzzlesTest, ShotgunLeavesFromItsTwoBarrelBoxesOrderedLeftToRight) {
    std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(weapon::WeaponType::k_shotgun);
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_shotgun);
    ASSERT_EQ(muzzles.size(), 2u);
    ASSERT_EQ(parts.size(), 2u);
    EXPECT_LT(muzzles[0].right, muzzles[1].right);
    EXPECT_EQ(muzzles[0].forward, muzzles[1].forward);
    for (FrameOffsetMm const& muzzle : muzzles) {
        bool matches_a_barrel = false;
        for (WeaponPart const& part : parts) {
            if (part.offset.right == muzzle.right && part.offset.up == muzzle.up) {
                matches_a_barrel = true;
            }
        }
        EXPECT_TRUE(matches_a_barrel);
    }
    EXPECT_NE(muzzles[0].right, muzzles[1].right);
}

// Every muzzle of every weapon: at most k_weapon_muzzle_max entries, one shared `forward`, `<= 0`
// and strictly inside the model (the barrel length for a chaingun, the envelope otherwise).
TEST(WeaponMuzzlesTest, EveryWeaponsMuzzlesShareOneForwardStrictlyInsideTheModel) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(type);
        ASSERT_GE(muzzles.size(), 1u) << static_cast<int>(type);
        EXPECT_LE(muzzles.size(), k_weapon_muzzle_max) << static_cast<int>(type);
        MilliMeterI32 model_length = 2 * weaponBoxHalfExtents(type).forward;
        if (chaingunBarrelCount(type) > 0) {
            for (WeaponPart const& part : weaponParts(type)) {
                if (part.spins) model_length = 2 * part.half_extents.forward;
            }
        }
        for (FrameOffsetMm const& muzzle : muzzles) {
            EXPECT_EQ(muzzle.forward, muzzles[0].forward) << static_cast<int>(type);
            EXPECT_LE(muzzle.forward, 0 * mm) << static_cast<int>(type);
            if (model_length > 0 * mm) {
                EXPECT_LT(-muzzle.forward, model_length) << static_cast<int>(type);
            } else {
                EXPECT_EQ(muzzle.forward, 0 * mm) << static_cast<int>(type);
            }
        }
    }
}

TEST(WeaponMuzzlesTest, TwoMuzzleWeaponsAreExactlyTheLargeChaingunAndTheShotgun) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        bool const two =
            type == weapon::WeaponType::k_chaingun_l || type == weapon::WeaponType::k_shotgun;
        EXPECT_EQ(weaponMuzzles(type).size(), two ? 2u : 1u) << static_cast<int>(type);
    }
}

TEST(WeaponMuzzleAnchorTest, IsTheComponentwiseMeanOfTheMuzzlesForEveryWeapon) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(type);
        FrameOffsetMm sum{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
        for (FrameOffsetMm const& m : muzzles) {
            sum.right += m.right;
            sum.forward += m.forward;
            sum.up += m.up;
        }
        auto const n = static_cast<std::int32_t>(muzzles.size());
        FrameOffsetMm const anchor = weaponMuzzleAnchor(type);
        EXPECT_EQ(anchor.right * n, sum.right) << static_cast<int>(type);
        EXPECT_EQ(anchor.forward * n, sum.forward) << static_cast<int>(type);
        EXPECT_EQ(anchor.up * n, sum.up) << static_cast<int>(type);
    }
}

TEST(WeaponMuzzleAnchorTest, MirroredPairsAnchorOnTheCentreLine) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_l, weapon::WeaponType::k_shotgun}) {
        std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(type);
        ASSERT_EQ(muzzles.size(), 2u);
        EXPECT_EQ(muzzles[0].right, -muzzles[1].right) << static_cast<int>(type);
        EXPECT_EQ(weaponMuzzleAnchor(type).right, 0 * mm) << static_cast<int>(type);
        EXPECT_EQ(weaponMuzzleAnchor(type).forward, muzzles[0].forward) << static_cast<int>(type);
    }
}

// --- folding weapons ---

weapon::WeaponType typeAt(std::size_t i) { return static_cast<weapon::WeaponType>(i); }

constexpr std::size_t k_type_count = static_cast<std::size_t>(weapon::WeaponType::k_count);

TEST(WeaponPartsTest, OnlyImpalerHalfLimbsFoldAndTheSpineDoesNot) {
    for (std::size_t i = 0; i < k_type_count; ++i) {
        weapon::WeaponType const type = typeAt(i);
        std::span<WeaponPart const> const parts = weaponParts(type);
        for (std::size_t p = 0; p < parts.size(); ++p) {
            bool const should_fold = isImpaler(type) && p > 0;
            EXPECT_EQ(parts[p].folds, should_fold) << weapon::name(type) << " part " << p;
        }
    }
}

// The hinge (0, f, r) is the inner end: |offset.right| equals half_extents.right.
TEST(WeaponPartsTest, ImpalerHalfLimbsComeInMirroredPairsHingedOnTheCentreLine) {
    for (std::size_t i = 0; i < k_type_count; ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (!isImpaler(type)) continue;
        std::span<WeaponPart const> const parts = weaponParts(type);
        ASSERT_EQ(parts.size() % 2, 1u) << weapon::name(type);
        for (std::size_t p = 1; p + 1 < parts.size(); p += 2) {
            WeaponPart const& a = parts[p];
            WeaponPart const& b = parts[p + 1];
            SCOPED_TRACE(std::string(weapon::name(type)) + " pair " + std::to_string(p));
            EXPECT_EQ(a.offset, mirroredAcrossRight(b.offset));
            EXPECT_NE(a.offset.right, 0 * mm);
            EXPECT_EQ(a.half_extents, b.half_extents);
            EXPECT_EQ(a.roll, b.roll);
            EXPECT_EQ(a.offset.right < 0 * mm ? -a.offset.right : a.offset.right,
                      a.half_extents.right);
        }
    }
}

// weaponParts' \detail: folded back from its hinge, a half-limb stays within the spine's length.
TEST(WeaponPartsTest, EveryHalfLimbFoldsBackWithinTheSpinesLength) {
    for (std::size_t i = 0; i < k_type_count; ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (!isImpaler(type)) continue;
        std::span<WeaponPart const> const parts = weaponParts(type);
        MilliMeterI32 const spine = parts[0].half_extents.forward;
        for (WeaponPart const& part : parts) {
            if (!part.folds) continue;
            EXPECT_GE(part.offset.forward - (2 * part.half_extents.right), -spine)
                << weapon::name(type);
            EXPECT_LE(part.offset.forward, spine) << weapon::name(type);
        }
    }
}

TEST(WeaponFoldedHalfExtentsTest, NeverLargerThanTheBoxOnAnyAxis) {
    for (std::size_t i = 0; i < k_type_count; ++i) {
        FrameOffsetMm const folded = weaponFoldedHalfExtents(typeAt(i));
        FrameOffsetMm const box = weaponBoxHalfExtents(typeAt(i));
        EXPECT_LE(folded.right, box.right) << weapon::name(typeAt(i));
        EXPECT_LE(folded.forward, box.forward) << weapon::name(typeAt(i));
        EXPECT_LE(folded.up, box.up) << weapon::name(typeAt(i));
    }
}

TEST(WeaponFoldedHalfExtentsTest, EqualsTheBoxForEveryNonImpalerNonMeleeWeapon) {
    for (std::size_t i = 0; i < k_type_count; ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (isImpaler(type) || type == weapon::WeaponType::k_sword ||
            type == weapon::WeaponType::k_shock_baton ||
            type == weapon::WeaponType::k_speed_lance || type == weapon::WeaponType::k_buckler) {
            continue;
        }
        EXPECT_EQ(weaponFoldedHalfExtents(type), weaponBoxHalfExtents(type)) << weapon::name(type);
    }
}

TEST(WeaponFoldedHalfExtentsTest, MeleeWeaponsAreStrappedAtTheFoldedLength) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton}) {
        EXPECT_EQ(weaponFoldedHalfExtents(type).forward * 2, k_melee_folded_length)
            << weapon::name(type);
    }
}

// `(R, spine.forward, R)` with R the smallest integer mm >= spine.right whose square is >= (r +
// t)^2 + w^2 for every folding part: R satisfies the rule and R - 1 does not.
TEST(WeaponFoldedHalfExtentsTest, ImpalerRadiusIsTheSmallestWholeMmThatHoldsEveryFoldedHalf) {
    auto const holds = [](std::span<WeaponPart const> parts, std::int64_t radius) {
        if (radius < parts[0].half_extents.right.numerical_value_in(mm)) return false;
        if (radius < parts[0].half_extents.up.numerical_value_in(mm)) return false;
        for (WeaponPart const& part : parts) {
            if (!part.folds) continue;
            std::int64_t const rt = std::abs(part.offset.up.numerical_value_in(mm)) +
                                    part.half_extents.up.numerical_value_in(mm);
            std::int64_t const w = part.half_extents.forward.numerical_value_in(mm);
            if (radius * radius < (rt * rt) + (w * w)) return false;
        }
        return true;
    };
    for (std::size_t i = 0; i < k_type_count; ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (crossbowLimbCount(type) < 2) continue;
        std::span<WeaponPart const> const parts = weaponParts(type);
        FrameOffsetMm const folded = weaponFoldedHalfExtents(type);
        std::int64_t const radius = folded.right.numerical_value_in(mm);
        EXPECT_EQ(folded.up, folded.right) << weapon::name(type);
        EXPECT_EQ(folded.forward, parts[0].half_extents.forward) << weapon::name(type);
        EXPECT_TRUE(holds(parts, radius)) << weapon::name(type);
        EXPECT_FALSE(holds(parts, radius - 1)) << weapon::name(type);
    }
}

TEST(WeaponGripHalfExtentsTest, IsTheSpineForImpalersTheLauncherForTheGrappleAndTheBoxOtherwise) {
    for (std::size_t i = 0; i < k_type_count; ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (isImpaler(type)) {
            WeaponPart const& spine = weaponParts(type)[0];
            EXPECT_EQ(spine.offset, (FrameOffsetMm{0 * mm, 0 * mm, 0 * mm})) << weapon::name(type);
            EXPECT_EQ(weaponGripHalfExtents(type), spine.half_extents) << weapon::name(type);
        } else if (type == weapon::WeaponType::k_grapple) {
            EXPECT_EQ(weaponGripHalfExtents(type), k_grapple_launcher_half_extents);
        } else {
            EXPECT_EQ(weaponGripHalfExtents(type), weaponBoxHalfExtents(type))
                << weapon::name(type);
        }
    }
}

TEST(WeaponMuzzlesTest, SmallAndMediumChaingunMuzzleSitsAtTheRingRadius) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m}) {
        std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(type);
        ASSERT_EQ(muzzles.size(), 1u) << weapon::name(type);
        EXPECT_EQ(muzzles[0].up, chaingunRingRadius(type)) << weapon::name(type);
    }
}

// The stated rule: R >= max(spine.right, spine.up) and R^2 >= (spine.up + standoff + t)^2 + w^2,
// R the smallest such whole mm.
TEST(ImpalerFoldedRadiusTest, IsTheSmallestWholeMmMeetingTheStatedRule) {
    auto const holds = [](weapon::WeaponType type, std::int64_t radius) {
        FrameOffsetMm const spine = detail::classRuleHalfExtents(type);
        if (radius < std::max(spine.right, spine.up).numerical_value_in(mm)) return false;
        std::int64_t const rt =
            (spine.up + detail::k_impaler_hinge_standoff + detail::k_impaler_limb_half_thickness)
                .numerical_value_in(mm);
        std::int64_t const w = detail::k_impaler_limb_half_width.numerical_value_in(mm);
        return radius * radius >= (rt * rt) + (w * w);
    };
    int checked = 0;
    for (std::size_t i = 0; i < k_type_count; ++i) {
        weapon::WeaponType const type = typeAt(i);
        if (crossbowLimbCount(type) <= 1) continue;
        ++checked;
        std::int64_t const radius = detail::impalerFoldedRadius(type).numerical_value_in(mm);
        FrameOffsetMm const spine = detail::classRuleHalfExtents(type);
        EXPECT_GE(detail::impalerFoldedRadius(type), std::max(spine.right, spine.up))
            << weapon::name(type);
        EXPECT_TRUE(holds(type, radius)) << weapon::name(type);
        EXPECT_FALSE(holds(type, radius - 1)) << weapon::name(type);
        EXPECT_EQ(weaponFoldedHalfExtents(type).right, detail::impalerFoldedRadius(type))
            << weapon::name(type);
    }
    EXPECT_EQ(checked, 6);
}

// --- Class targets, bores, chaingun rings, the class rule, the trigger ---

using Category = weapon::WeaponCategoryType;

bool isGunCategory(Category c) {
    return c == Category::k_side_arm || c == Category::k_small || c == Category::k_medium ||
           c == Category::k_large;
}

std::vector<weapon::WeaponType> allTypes() {
    std::vector<weapon::WeaponType> types;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        types.push_back(static_cast<weapon::WeaponType>(i));
    }
    return types;
}

std::vector<Category> allCarriers() {
    std::vector<Category> carriers;
    for (std::size_t i = 0; i <= toUnderlying(Category::k_count); ++i) {
        carriers.push_back(static_cast<Category>(i));
    }
    return carriers;
}

bool handHeld(Category c) {
    return c == Category::k_side_arm || c == Category::k_small || c == Category::k_medium;
}

bool railGun(weapon::WeaponType type) {
    Category const c = weapon::describe(type).category;
    return handHeld(c) || c == Category::k_large || type == weapon::WeaponType::k_railgun ||
           type == weapon::WeaponType::k_grapple;
}

std::optional<WeaponPart> ownTriggerBox(weapon::WeaponType type) {
    return weaponTriggerBox(type, weapon::describe(type).category);
}

TEST(WeaponClassTargetTest, StrictlyIncreasesOnEveryAxisFromSideArmToLarge) {
    std::array<Category, 4> const order = {Category::k_side_arm, Category::k_small,
                                           Category::k_medium, Category::k_large};
    for (std::size_t i = 0; i + 1 < order.size(); ++i) {
        FrameOffsetMm const a = weaponClassTarget(order[i]);
        FrameOffsetMm const b = weaponClassTarget(order[i + 1]);
        EXPECT_GT(a.right, 0 * mm);
        EXPECT_GT(a.forward, 0 * mm);
        EXPECT_GT(a.up, 0 * mm);
        EXPECT_LT(a.right, b.right) << i;
        EXPECT_LT(a.forward, b.forward) << i;
        EXPECT_LT(a.up, b.up) << i;
    }
}

TEST(WeaponClassTargetTest, IsZeroForMeleeArmAndNone) {
    FrameOffsetMm const zero{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    EXPECT_EQ(weaponClassTarget(Category::k_melee), zero);
    EXPECT_EQ(weaponClassTarget(Category::k_arm), zero);
    EXPECT_EQ(weaponClassTarget(Category::k_none), zero);
}

TEST(WeaponBoreHalfExtentsTest, ASingleBoreHoldsItsRoundWithTheWallOnBothAxes) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_thumper,
          weapon::WeaponType::k_grenade_launcher_s, weapon::WeaponType::k_grenade_launcher_m,
          weapon::WeaponType::k_grenade_launcher_l, weapon::WeaponType::k_mortar,
          weapon::WeaponType::k_railgun, weapon::WeaponType::k_impaler_s,
          weapon::WeaponType::k_imploder_m, weapon::WeaponType::k_impaler_l}) {
        MilliMeterI32 const bore = drawnRoundRadius(type) + k_weapon_bore_wall;
        FrameOffsetMm const b = weaponBoreHalfExtents(type);
        EXPECT_GT(drawnRoundRadius(type), 0 * mm) << weapon::name(type);
        EXPECT_EQ(b.right, bore) << weapon::name(type);
        EXPECT_EQ(b.up, bore) << weapon::name(type);
        EXPECT_EQ(b.forward, 0 * mm) << weapon::name(type);
    }
}

TEST(WeaponBoreHalfExtentsTest, TheShotgunHoldsTwoBoresSideBySide) {
    weapon::WeaponType const type = weapon::WeaponType::k_shotgun;
    MilliMeterI32 const bore = drawnRoundRadius(type) + k_weapon_bore_wall;
    FrameOffsetMm const b = weaponBoreHalfExtents(type);
    EXPECT_EQ(b.right, (2 * bore) + k_shotgun_barrel_gap);
    EXPECT_EQ(b.up, bore);
}

TEST(WeaponBoreHalfExtentsTest, ADiscSlotIsAsWideAsTheDiscAndAsTallAsItsThickness) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_disc_launcher_m,
          weapon::WeaponType::k_disc_launcher_l, weapon::WeaponType::k_shuriken_launcher_s,
          weapon::WeaponType::k_shuriken_launcher_m, weapon::WeaponType::k_shuriken_launcher_l}) {
        MilliMeterI32 const r = drawnRoundRadius(type);
        FrameOffsetMm const b = weaponBoreHalfExtents(type);
        EXPECT_EQ(b.right, r + k_weapon_bore_wall) << weapon::name(type);
        EXPECT_EQ(b.up, (r * k_disc_half_thickness_percent / 100) + k_weapon_bore_wall)
            << weapon::name(type);
        EXPECT_LT(b.up, b.right) << "a flat slot: " << weapon::name(type);
    }
}

TEST(WeaponBoreHalfExtentsTest, AChaingunBoreBoundsItsBarrelClusters) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m}) {
        MilliMeterI32 const c = chaingunRingRadius(type) + k_chaingun_barrel_draw_radius;
        FrameOffsetMm const b = weaponBoreHalfExtents(type);
        EXPECT_EQ(b.right, c) << weapon::name(type);
        EXPECT_EQ(b.up, c) << weapon::name(type);
    }
    weapon::WeaponType const large = weapon::WeaponType::k_chaingun_l;
    MilliMeterI32 const c = chaingunRingRadius(large) + k_chaingun_barrel_draw_radius;
    FrameOffsetMm const b = weaponBoreHalfExtents(large);
    EXPECT_EQ(b.right, (2 * c) + (k_chaingun_cluster_gap / 2));
    EXPECT_EQ(b.up, c);
}

TEST(WeaponBoreHalfExtentsTest, IsZeroForEveryTypeWithoutABore) {
    FrameOffsetMm const zero{.right = 0 * mm, .forward = 0 * mm, .up = 0 * mm};
    for (weapon::WeaponType const type : allTypes()) {
        Category const c = weapon::describe(type).category;
        if (isGunCategory(c) || type == weapon::WeaponType::k_railgun) continue;
        EXPECT_EQ(weaponBoreHalfExtents(type), zero) << weapon::name(type);
    }
}

TEST(WeaponBoreHalfExtentsTest, EveryBoreHoldsItsDrawnRound) {
    for (weapon::WeaponType const type : allTypes()) {
        if (drawnRoundRadius(type) == 0 * mm) continue;
        Category const c = weapon::describe(type).category;
        if (!isGunCategory(c) && type != weapon::WeaponType::k_railgun) continue;
        FrameOffsetMm const b = weaponBoreHalfExtents(type);
        if (chaingunBarrelCount(type) > 0) continue;  // barrels, not a bore around the tracer
        if (type == weapon::WeaponType::k_ball_launcher ||
            type == weapon::WeaponType::k_impaler_xs || type == weapon::WeaponType::k_imploder_xs) {
            continue;
        }
        EXPECT_GE(b.right, drawnRoundRadius(type) + k_weapon_bore_wall) << weapon::name(type);
        EXPECT_GT(b.up, k_weapon_bore_wall) << weapon::name(type);
    }
}

// The chord between neighbouring barrels, 2 R sin(pi / n), at ring radius `radius`.
double chord(MilliMeterI32 radius, int n) {
    return 2.0 * asMm(radius) * std::sin(std::numbers::pi / n);
}

TEST(ChaingunRingRadiusTest, IsTheSmallestWholeMmRingThatKeepsTheBarrelGap) {
    double const needed = asMm((2 * k_chaingun_barrel_draw_radius) + k_chaingun_barrel_gap);
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        int const n = chaingunBarrelCount(type);
        MilliMeterI32 const r = chaingunRingRadius(type);
        EXPECT_GE(chord(r, n), needed - 1e-9) << weapon::name(type);
        EXPECT_LT(chord(r - 1 * mm, n), needed) << weapon::name(type);
    }
}

// The drawn barrels keep the ring's gap after weaponParts rounds their offsets to whole mm:
// neighbouring barrels of one cluster (chaingunParts' order: barrel k next to k + 1, cyclically)
// sit at least two draw radii plus k_chaingun_barrel_gap apart, centre to centre.
TEST(ChaingunRingRadiusTest, NeighbouringDrawnBarrelsKeepTheGapAfterRounding) {
    double const needed = asMm((2 * k_chaingun_barrel_draw_radius) + k_chaingun_barrel_gap);
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        std::vector<WeaponPart> barrels;
        for (WeaponPart const& part : weaponParts(type)) {
            if (part.spins) barrels.push_back(part);
        }
        std::size_t const n = chaingunBarrelCount(type);
        ASSERT_GT(n, 1u) << weapon::name(type);
        ASSERT_EQ(barrels.size() % n, 0u) << weapon::name(type);
        for (std::size_t first = 0; first < barrels.size(); first += n) {
            for (std::size_t k = 0; k < n; ++k) {
                FrameOffsetMm const a = barrels[first + k].offset;
                FrameOffsetMm const b = barrels[first + ((k + 1) % n)].offset;
                double const dr = asMm(a.right - b.right);
                double const du = asMm(a.up - b.up);
                EXPECT_GE(std::sqrt((dr * dr) + (du * du)), needed)
                    << weapon::name(type) << " barrel " << first + k;
            }
        }
    }
}

TEST(ChaingunRingRadiusTest, IsZeroForEveryNonChaingun) {
    for (weapon::WeaponType const type : allTypes()) {
        if (chaingunBarrelCount(type) > 0) continue;
        EXPECT_EQ(chaingunRingRadius(type), 0 * mm) << weapon::name(type);
    }
}

// weaponBoxHalfExtents' \detail: the class rule for every gun but the impalers and the grenade
// launchers (their own sections).
// The class length; the cross-section just big enough for the bore and a valid grip.
TEST(WeaponBoxHalfExtentsTest, EveryNonImpalerGunFollowsTheBoreAndGripRule) {
    int checked = 0;
    for (weapon::WeaponType const type : allTypes()) {
        Category const c = weapon::describe(type).category;
        if (!isGunCategory(c) || crossbowLimbCount(type) > 0) continue;
        if (type == weapon::WeaponType::k_pistol || type == weapon::WeaponType::k_revolver)
            continue;
        if (type == weapon::WeaponType::k_grenade_launcher_s ||
            type == weapon::WeaponType::k_grenade_launcher_m ||
            type == weapon::WeaponType::k_grenade_launcher_l) {
            continue;
        }
        FrameOffsetMm const target = weaponClassTarget(c);
        FrameOffsetMm const bore = weaponBoreHalfExtents(type);
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        FrameOffsetMm const grip = c == Category::k_side_arm
                                       ? k_weapon_side_arm_grip_min_half_section
                                       : k_weapon_grip_min_half_section;
        if (type == weapon::WeaponType::k_thumper) {
            EXPECT_LT(box.forward, target.forward) << weapon::name(type);
        } else {
            EXPECT_EQ(box.forward, target.forward) << weapon::name(type);
        }
        EXPECT_EQ(box.right, std::max(grip.right, bore.right)) << weapon::name(type);
        EXPECT_EQ(box.up, std::max(grip.up, bore.up)) << weapon::name(type);
        ++checked;
    }
    EXPECT_GT(checked, 10);
}

TEST(WeaponBoxHalfExtentsTest, ImpalerSpinesFollowTheBoreAndGripRuleAndTheEnvelopeBoundsThem) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l, weapon::WeaponType::k_imploder_s,
          weapon::WeaponType::k_imploder_m, weapon::WeaponType::k_imploder_l}) {
        Category const c = weapon::describe(type).category;
        ASSERT_TRUE(isGunCategory(c)) << weapon::name(type);
        FrameOffsetMm const target = weaponClassTarget(c);
        FrameOffsetMm const bore = weaponBoreHalfExtents(type);
        FrameOffsetMm const spine = weaponGripHalfExtents(type);
        EXPECT_EQ(spine.forward, target.forward) << weapon::name(type);
        EXPECT_EQ(spine.right, std::max(k_weapon_grip_min_half_section.right, bore.right))
            << weapon::name(type);
        EXPECT_EQ(spine.up, std::max(k_weapon_grip_min_half_section.up, bore.up))
            << weapon::name(type);
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        EXPECT_EQ(box.forward, target.forward) << weapon::name(type);
        EXPECT_EQ(box.right, box.up) << weapon::name(type);
        EXPECT_GE(box.right, std::max(spine.right, spine.up)) << weapon::name(type);
    }
}

// Every gun of a class has its class length, except the thumper (its shell plus the bore wall)
// and the light pistol, which are shorter.
TEST(WeaponBoxHalfExtentsTest, EveryGunButTheThumperAndThePistolHasItsClassLength) {
    for (Category const c :
         {Category::k_side_arm, Category::k_small, Category::k_medium, Category::k_large}) {
        for (weapon::WeaponType const type : allTypes()) {
            if (weapon::describe(type).category != c) continue;
            if (type == weapon::WeaponType::k_thumper || type == weapon::WeaponType::k_pistol) {
                EXPECT_LT(weaponGripHalfExtents(type).forward, weaponClassTarget(c).forward)
                    << weapon::name(type);
                continue;
            }
            EXPECT_EQ(weaponGripHalfExtents(type).forward, weaponClassTarget(c).forward)
                << weapon::name(type);
        }
    }
}

TEST(WeaponBoxHalfExtentsTest, EveryWeaponsCrossSectionHoldsItsBore) {
    for (weapon::WeaponType const type : allTypes()) {
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        FrameOffsetMm const bore = weaponBoreHalfExtents(type);
        EXPECT_GE(box.right, bore.right) << weapon::name(type);
        EXPECT_GE(box.up, bore.up) << weapon::name(type);
    }
}

// The class target is a maximum: a gun's cross-section exceeds it only where its bore does.
TEST(WeaponBoxHalfExtentsTest, TheClassTargetBoundsEveryGunWhoseBoreFitsIt) {
    for (weapon::WeaponType const type : allTypes()) {
        Category const c = weapon::describe(type).category;
        if (!isGunCategory(c)) continue;
        FrameOffsetMm const target = weaponClassTarget(c);
        FrameOffsetMm const bore = weaponBoreHalfExtents(type);
        FrameOffsetMm const grip = weaponGripHalfExtents(type);
        EXPECT_LE(grip.right, std::max(target.right, bore.right)) << weapon::name(type);
        EXPECT_LE(grip.up, std::max(target.up, bore.up)) << weapon::name(type);
        EXPECT_GE(grip.right, k_weapon_grip_min_half_section.right) << weapon::name(type);
        EXPECT_GE(grip.up, k_weapon_grip_min_half_section.up) << weapon::name(type);
    }
}

TEST(WeaponGripMinHalfSectionTest, IsWiderThanTheTriggerBox) {
    EXPECT_GT(k_weapon_grip_min_half_section.right, k_weapon_trigger_half_extents.right);
}

// The rear block reaches from the envelope's rear face to the barrels' rear end, S/M/L.
TEST(WeaponPartsTest, TheChaingunRearBlockMeetsTheBarrels) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        std::span<WeaponPart const> const parts = weaponParts(type);
        ASSERT_FALSE(parts.empty());
        FrameOffsetMm const e = weaponBoxHalfExtents(type);
        WeaponPart const& block = parts[0];
        EXPECT_FALSE(block.spins) << weapon::name(type);
        EXPECT_EQ(block.offset.forward - block.half_extents.forward, -e.forward)
            << weapon::name(type);
        EXPECT_EQ(block.half_extents.right, e.right) << weapon::name(type);
        EXPECT_EQ(block.half_extents.up, e.up) << weapon::name(type);
        MilliMeterI32 const block_front = block.offset.forward + block.half_extents.forward;
        int barrels = 0;
        for (WeaponPart const& part : parts) {
            if (!part.spins) continue;
            ++barrels;
            EXPECT_EQ(part.offset.forward - part.half_extents.forward, block_front)
                << weapon::name(type);
        }
        EXPECT_GT(barrels, 0);
    }
}

// weaponBoxHalfExtents' \detail states these values as the contract (the railgun's 80 cm length
// is fixed).
TEST(WeaponBoxHalfExtentsTest, RailgunAndMeleeKeepTheirDocumentedBoxes) {
    FrameOffsetMm const railgun{.right = 60 * mm, .forward = 400 * mm, .up = 60 * mm};
    FrameOffsetMm const blade{.right = 15 * mm, .forward = 350 * mm, .up = 50 * mm};
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_railgun), railgun);
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_sword), blade);
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_shock_baton), blade);
}

TEST(WeaponTriggerBoxTest, EngagedExactlyForHandHeldGunsOnHandHeldCarriers) {
    for (weapon::WeaponType const type : allTypes()) {
        for (Category const carrier : allCarriers()) {
            bool const expected = handHeld(carrier) && handHeld(weapon::describe(type).category);
            EXPECT_EQ(weaponTriggerBox(type, carrier).has_value(), expected)
                << weapon::name(type) << " on carrier " << static_cast<int>(carrier);
        }
    }
}

TEST(WeaponTriggerBoxTest, SameBoxOnEveryHandHeldCarrier) {
    for (weapon::WeaponType const type : allTypes()) {
        std::optional<WeaponPart> const own = ownTriggerBox(type);
        if (!own.has_value()) continue;
        for (Category const carrier :
             {Category::k_side_arm, Category::k_small, Category::k_medium}) {
            std::optional<WeaponPart> const other = weaponTriggerBox(type, carrier);
            ASSERT_TRUE(other.has_value()) << weapon::name(type);
            EXPECT_EQ(other->offset, own->offset) << weapon::name(type);
            EXPECT_EQ(other->half_extents, own->half_extents) << weapon::name(type);
        }
    }
}

// Top face on the grip box's bottom face.
TEST(WeaponTriggerBoxTest, HangsUnderTheRearThirdOfTheGripTouchingItsBottomFace) {
    for (weapon::WeaponType const type : allTypes()) {
        std::optional<WeaponPart> const trigger = ownTriggerBox(type);
        if (!trigger.has_value()) continue;
        FrameOffsetMm const g = weaponGripHalfExtents(type);
        EXPECT_EQ(trigger->shape, WeaponPartShape::k_box) << weapon::name(type);
        EXPECT_EQ(trigger->half_extents, k_weapon_trigger_half_extents) << weapon::name(type);
        EXPECT_EQ(trigger->offset.right, 0 * mm) << weapon::name(type);
        I32 const rear_sixths = crossbowLimbCount(type) > 1 ? 3 : 4;
        EXPECT_EQ(trigger->offset.forward, -(g.forward * rear_sixths / 6)) << weapon::name(type);
        EXPECT_EQ(trigger->offset.up + trigger->half_extents.up, -g.up) << weapon::name(type);
        EXPECT_LT(trigger->offset.forward, 0 * mm) << "behind the centre: " << weapon::name(type);
        EXPECT_FALSE(trigger->spins) << weapon::name(type);
        EXPECT_FALSE(trigger->folds) << weapon::name(type);
        EXPECT_EQ(trigger->roll, 0 * deg) << weapon::name(type);
    }
}

TEST(WeaponTriggerBoxTest, LiesBelowTheEnvelopeForEveryNonImpaler) {
    for (weapon::WeaponType const type : allTypes()) {
        std::optional<WeaponPart> const trigger = ownTriggerBox(type);
        if (!trigger.has_value() || crossbowLimbCount(type) > 0) continue;
        if (type == weapon::WeaponType::k_ball_launcher) continue;
        EXPECT_LE(trigger->offset.up + trigger->half_extents.up, -weaponBoxHalfExtents(type).up)
            << weapon::name(type);
    }
}

TEST(WeaponTriggerBoxTest, IsNotOneOfTheWeaponsParts) {
    for (weapon::WeaponType const type : allTypes()) {
        std::optional<WeaponPart> const trigger = ownTriggerBox(type);
        if (!trigger.has_value()) continue;
        for (WeaponPart const& part : weaponParts(type)) {
            EXPECT_FALSE(part.offset == trigger->offset &&
                         part.half_extents == trigger->half_extents)
                << weapon::name(type);
        }
    }
}

// body.hpp: the drawn hand is an ellipsoid of semi-axes hand_half + inflation.
TEST(WeaponTriggerBoxTest, EverySuitsDrawnHandEllipsoidsInnerSphereContainsIt) {
    double const x = asMm(k_weapon_trigger_half_extents.right);
    double const y = asMm(k_weapon_trigger_half_extents.forward);
    double const z = asMm(k_weapon_trigger_half_extents.up);
    double const half_diagonal = std::sqrt((x * x) + (y * y) + (z * z));
    for (SuitGeometry const& row : k_suit_geometries) {
        BodyProportions const& p = row.body_proportions;
        double const hand =
            asMm(std::min({p.hand_half.right, p.hand_half.forward, p.hand_half.up}) + p.inflation);
        EXPECT_LT(half_diagonal, hand) << suit::name(row.type);
    }
}

TEST(WeaponRailTest, EngagedExactlyForRailGunsOnRobotCarriers) {
    int rails = 0;
    for (weapon::WeaponType const type : allTypes()) {
        for (Category const carrier : allCarriers()) {
            bool const robot = carrier == Category::k_large || carrier == Category::k_arm;
            EXPECT_EQ(carrierRidesRail(carrier), robot) << static_cast<int>(carrier);
            bool const expected = robot && railGun(type);
            EXPECT_EQ(weaponRail(type, carrier).has_value(), expected)
                << weapon::name(type) << " on carrier " << static_cast<int>(carrier);
            if (expected) ++rails;
        }
    }
    EXPECT_GT(rails, 0);
}

TEST(WeaponRailTest, AtMostOneOfTriggerAndRailOnEveryCarrier) {
    for (weapon::WeaponType const type : allTypes()) {
        for (Category const carrier : allCarriers()) {
            int const engaged = (weaponTriggerBox(type, carrier).has_value() ? 1 : 0) +
                                (weaponRail(type, carrier).has_value() ? 1 : 0);
            EXPECT_LE(engaged, 1) << weapon::name(type) << " on " << static_cast<int>(carrier);
        }
    }
}

TEST(WeaponRailTest, GrappleGripIsTheLauncherEnvelope) {
    EXPECT_EQ(weaponGripHalfExtents(weapon::WeaponType::k_grapple),
              k_grapple_launcher_half_extents);
}

TEST(WeaponRailTest, RunsTheGripsLengthOrTheFoldedLimbWithItsTopFaceOnTheGripsBottomFace) {
    for (weapon::WeaponType const type : allTypes()) {
        std::optional<WeaponPart> const rail = weaponRail(type, Category::k_arm);
        if (!rail.has_value()) continue;
        FrameOffsetMm const g = weaponGripHalfExtents(type);
        EXPECT_EQ(rail->shape, WeaponPartShape::k_box) << weapon::name(type);
        EXPECT_EQ(rail->half_extents.right, k_weapon_rail_half_section.right) << weapon::name(type);
        EXPECT_EQ(rail->half_extents.up, k_weapon_rail_half_section.up) << weapon::name(type);
        EXPECT_EQ(rail->offset.right, 0 * mm) << weapon::name(type);
        if (crossbowLimbCount(type) > 1) {
            EXPECT_EQ(rail->half_extents.forward, detail::impalerLimbHalfSpan(type))
                << weapon::name(type);
            EXPECT_EQ(rail->offset.forward + rail->half_extents.forward, g.forward * 3 / 5)
                << weapon::name(type);
            EXPECT_GE(rail->offset.forward - rail->half_extents.forward, -g.forward)
                << weapon::name(type);
        } else {
            EXPECT_EQ(rail->half_extents.forward, g.forward) << weapon::name(type);
            EXPECT_EQ(rail->offset.forward, 0 * mm) << weapon::name(type);
        }
        EXPECT_EQ(rail->offset.up + rail->half_extents.up, -g.up) << weapon::name(type);
        EXPECT_FALSE(rail->spins) << weapon::name(type);
        EXPECT_FALSE(rail->folds) << weapon::name(type);
        EXPECT_FALSE(rail->breaks) << weapon::name(type);
        EXPECT_EQ(rail->roll, 0 * deg) << weapon::name(type);
    }
}

TEST(WeaponRailTest, IsNotOneOfTheWeaponsParts) {
    for (weapon::WeaponType const type : allTypes()) {
        std::optional<WeaponPart> const rail = weaponRail(type, Category::k_arm);
        if (!rail.has_value()) continue;
        for (WeaponPart const& part : weaponParts(type)) {
            EXPECT_FALSE(part.offset == rail->offset && part.half_extents == rail->half_extents)
                << weapon::name(type);
        }
    }
}

TEST(WeaponClassTargetTest, SideArmTargetIsTheDocumentedMaximumBelowTheSmallClass) {
    FrameOffsetMm const side = weaponClassTarget(Category::k_side_arm);
    EXPECT_EQ(side.forward, weaponBoxHalfExtents(weapon::WeaponType::k_revolver).forward);
    EXPECT_LT(weaponBoxHalfExtents(weapon::WeaponType::k_pistol).forward, side.forward);
    FrameOffsetMm const small = weaponClassTarget(Category::k_small);
    EXPECT_LT(side.right, small.right);
    EXPECT_LT(side.forward, small.forward);
    EXPECT_LT(side.up, small.up);
}

TEST(WeaponBoxHalfExtentsTest, SideArmGripFloorIsWiderThanTheGeneralOneAndBoundsTheClassRule) {
    EXPECT_GT(k_weapon_side_arm_grip_min_half_section.right, k_weapon_grip_min_half_section.right);
    EXPECT_GT(k_weapon_side_arm_grip_min_half_section.up, k_weapon_grip_min_half_section.up);
    FrameOffsetMm const rule = detail::classRuleHalfExtents(weapon::WeaponType::k_pistol);
    EXPECT_GE(rule.right, k_weapon_side_arm_grip_min_half_section.right);
    EXPECT_GE(rule.up, k_weapon_side_arm_grip_min_half_section.up);
    EXPECT_EQ(rule.forward, weaponClassTarget(Category::k_side_arm).forward);
}

TEST(WeaponBoxHalfExtentsTest, ThumperIsShorterThanItsClassButHoldsItsBore) {
    FrameOffsetMm const box = weaponBoxHalfExtents(weapon::WeaponType::k_thumper);
    FrameOffsetMm const bore = weaponBoreHalfExtents(weapon::WeaponType::k_thumper);
    EXPECT_GT(box.forward, 0 * mm);
    EXPECT_LT(box.forward, weaponClassTarget(Category::k_side_arm).forward);
    EXPECT_GE(box.right, bore.right);
    EXPECT_GE(box.up, bore.up);
}

TEST(WeaponBoxHalfExtentsTest, ThumperSectionIsItsBoreAndLengthHoldsItsShellPlusWall) {
    FrameOffsetMm const box = weaponBoxHalfExtents(weapon::WeaponType::k_thumper);
    FrameOffsetMm const bore = weaponBoreHalfExtents(weapon::WeaponType::k_thumper);
    EXPECT_EQ(box.right, bore.right);
    EXPECT_EQ(box.up, bore.up);
    EXPECT_EQ(box.forward, k_thumper_half_length);
    EXPECT_EQ(k_thumper_half_length, weapon::k_launcher_grenade_half_length + k_weapon_bore_wall);
}

TEST(WeaponBoxHalfExtentsTest, GrenadeLauncherSectionsAreTheirOwnAboveTheBoreAtClassLength) {
    std::array<weapon::WeaponType, 3> const launchers{weapon::WeaponType::k_grenade_launcher_s,
                                                      weapon::WeaponType::k_grenade_launcher_m,
                                                      weapon::WeaponType::k_grenade_launcher_l};
    for (std::size_t i = 0; i < launchers.size(); ++i) {
        weapon::WeaponType const type = launchers[i];
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        FrameOffsetMm const bore = weaponBoreHalfExtents(type);
        EXPECT_EQ(box.right, k_grenade_launcher_half_section[i]) << weapon::name(type);
        EXPECT_EQ(box.up, k_grenade_launcher_half_section[i]) << weapon::name(type);
        EXPECT_GT(box.right, bore.right) << weapon::name(type);
        EXPECT_GT(box.up, bore.up) << weapon::name(type);
        EXPECT_EQ(box.forward, weaponClassTarget(weapon::describe(type).category).forward)
            << weapon::name(type);
        if (i > 0) {
            EXPECT_GT(k_grenade_launcher_half_section[i], k_grenade_launcher_half_section[i - 1]);
        }
    }
}

TEST(WeaponPartTest, ThumperAndGrenadeLaunchersAreOneRoundedBoxFillingTheEnvelope) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_thumper, weapon::WeaponType::k_grenade_launcher_s,
          weapon::WeaponType::k_grenade_launcher_m, weapon::WeaponType::k_grenade_launcher_l}) {
        std::span<WeaponPart const> const parts = weaponParts(type);
        ASSERT_EQ(parts.size(), 1U) << weapon::name(type);
        FrameOffsetMm const envelope = weaponBoxHalfExtents(type);
        EXPECT_EQ(parts[0].shape, WeaponPartShape::k_rounded_box) << weapon::name(type);
        EXPECT_EQ(parts[0].offset, (FrameOffsetMm{0 * mm, 0 * mm, 0 * mm})) << weapon::name(type);
        EXPECT_EQ(parts[0].half_extents, envelope) << weapon::name(type);
        EXPECT_EQ(parts[0].corner_radius, roundedCornerRadius(envelope)) << weapon::name(type);
        EXPECT_GT(parts[0].corner_radius, 0 * mm) << weapon::name(type);
    }
}

// --- roundedCornerRadius ---

TEST(RoundedCornerRadiusTest, DocumentedExamples) {
    EXPECT_EQ(roundedCornerRadius({.right = 155 * mm, .forward = 300 * mm, .up = 155 * mm}),
              50 * mm);
    EXPECT_EQ(roundedCornerRadius({.right = 45 * mm, .forward = 110 * mm, .up = 45 * mm}), 15 * mm);
}

TEST(RoundedCornerRadiusTest, IsTheLargestMultipleOfFiveWithinAThirdOfTheSmallerCrossAxis) {
    for (int right = 0; right <= 200; right += 7) {
        for (int up = 0; up <= 200; up += 11) {
            FrameOffsetMm const half{.right = right * mm, .forward = 100 * mm, .up = up * mm};
            MilliMeterI32 const r = roundedCornerRadius(half);
            MilliMeterI32 const smaller = std::min(half.right, half.up);
            EXPECT_EQ(r.numerical_value_in(mm) % 5, 0) << right << " " << up;
            EXPECT_LE(3 * r, smaller) << right << " " << up;
            EXPECT_GT(3 * (r + 5 * mm), smaller) << right << " " << up;
            if (smaller >= 15 * mm) {
                EXPECT_GT(r, 0 * mm) << right << " " << up;
            } else {
                EXPECT_EQ(r, 0 * mm) << right << " " << up;
            }
        }
    }
}

TEST(RoundedCornerRadiusTest, ForwardIsUnread) {
    FrameOffsetMm short_box{.right = 60 * mm, .forward = 10 * mm, .up = 70 * mm};
    FrameOffsetMm long_box = short_box;
    long_box.forward = 900 * mm;
    EXPECT_EQ(roundedCornerRadius(short_box), roundedCornerRadius(long_box));
}

TEST(BallLauncherTest, EnvelopeIsTheSideArmClassRules) {
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_ball_launcher),
              detail::classRuleHalfExtents(weapon::WeaponType::k_pistol));
}

TEST(BallLauncherTest, BoreIsTheSideArmGripFloorAndNarrowerThanTheBall) {
    FrameOffsetMm const bore = weaponBoreHalfExtents(weapon::WeaponType::k_ball_launcher);
    EXPECT_EQ(bore.right, k_weapon_side_arm_grip_min_half_section.right);
    EXPECT_EQ(bore.up, k_weapon_side_arm_grip_min_half_section.up);
    EXPECT_LT(bore.right, drawnRoundRadius(weapon::WeaponType::k_ball_launcher));
}

TEST(BallLauncherTest, IsOneCylinderFillingItsEnvelope) {
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_ball_launcher);
    ASSERT_EQ(parts.size(), 1U);
    EXPECT_EQ(parts[0].shape, WeaponPartShape::k_cylinder);
    EXPECT_EQ(parts[0].offset, (FrameOffsetMm{0 * mm, 0 * mm, 0 * mm}));
    EXPECT_EQ(parts[0].half_extents, weaponBoxHalfExtents(weapon::WeaponType::k_ball_launcher));
    EXPECT_FALSE(parts[0].spins);
    EXPECT_FALSE(parts[0].folds);
    EXPECT_FALSE(parts[0].breaks);
}

TEST(BallLauncherTest, TriggerHangsUnderTheEnvelope) {
    std::optional<WeaponPart> const trigger = ownTriggerBox(weapon::WeaponType::k_ball_launcher);
    ASSERT_TRUE(trigger.has_value());
    EXPECT_EQ(trigger->offset.up + trigger->half_extents.up,
              -weaponBoxHalfExtents(weapon::WeaponType::k_ball_launcher).up);
}

// --- muzzleIndexForShot ---

static_assert(muzzleIndexForShot(weapon::WeaponType::k_none, 0) == 0);

TEST(MuzzleIndexForShotTest, IsZeroForEverySingleMuzzleWeapon) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weaponMuzzles(w).size() != 1) continue;
        for (std::uint64_t const n : {0ULL, 1ULL, 2ULL, 7ULL, 12345ULL}) {
            EXPECT_EQ(muzzleIndexForShot(w, n), 0U) << static_cast<int>(w) << " " << n;
        }
    }
}

TEST(MuzzleIndexForShotTest, ConsecutiveShotsOfATwoMuzzleWeaponAlternateAndStayInRange) {
    int checked = 0;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weaponMuzzles(w).size() != 2) continue;
        ++checked;
        std::uint64_t const p = std::max<std::uint64_t>(1, weapon::describe(w).firing.pellets);
        for (std::uint64_t shot = 0; shot < 6; ++shot) {
            std::uint64_t const n = shot * p;
            std::size_t const a = muzzleIndexForShot(w, n);
            std::size_t const b = muzzleIndexForShot(w, n + p);
            EXPECT_LT(a, weaponMuzzles(w).size());
            EXPECT_LT(b, weaponMuzzles(w).size());
            EXPECT_NE(a, b) << static_cast<int>(w) << " shot " << shot;
        }
        EXPECT_LT(muzzleIndexForShot(w, 0), weaponMuzzles(w).size());
    }
    EXPECT_GT(checked, 0);
}

/// \brief The spawn counts one shot of `w` takes in the muzzle cycle: its `firing.pellets`, at
///   least 1 (a weapon with 0 pellets, melee or a placed item, counts as one per shot).
std::uint64_t pelletsPerShot(weapon::WeaponType w) {
    return std::max<std::uint64_t>(1, weapon::describe(w).firing.pellets);
}

// \detail: "Always below weaponMuzzles(weapon).size()", from the first spawn to the last
// representable one, for every valid weapon (k_none included).
TEST(MuzzleIndexForShotTest, IsInRangeForEveryWeaponAtTheFirstAndTheLargestSpawnCount) {
    std::uint64_t const largest = std::numeric_limits<std::uint64_t>::max();
    for (weapon::WeaponType const w : allTypes()) {
        std::size_t const size = weaponMuzzles(w).size();
        for (std::uint64_t const n : {std::uint64_t{0}, std::uint64_t{1}, largest - 1, largest}) {
            EXPECT_LT(muzzleIndexForShot(w, n), size) << weapon::name(w) << " " << n;
        }
    }
    EXPECT_EQ(muzzleIndexForShot(weapon::WeaponType::k_none, 0), 0U);
}

TEST(MuzzleIndexForShotTest, SingleMuzzleWeaponsStayAtZeroForTheLargestSpawnCount) {
    for (weapon::WeaponType const w : allTypes()) {
        if (weaponMuzzles(w).size() != 1) continue;
        EXPECT_EQ(muzzleIndexForShot(w, std::numeric_limits<std::uint64_t>::max()), 0U)
            << weapon::name(w);
    }
}

// The index depends on `spawned_before / p` only, so every pellet of one shot (spawn counts
// `[k * p, (k + 1) * p)`) leaves from the same muzzle. Trivially true where `p == 1`, so at least
// one weapon must fire more than one pellet per shot.
TEST(MuzzleIndexForShotTest, EveryPelletOfOneShotLeavesFromTheSameMuzzle) {
    int multi_pellet_weapons = 0;
    for (weapon::WeaponType const w : allTypes()) {
        std::uint64_t const p = pelletsPerShot(w);
        if (p > 1) ++multi_pellet_weapons;
        for (std::uint64_t shot = 0; shot < 5; ++shot) {
            std::size_t const first = muzzleIndexForShot(w, shot * p);
            for (std::uint64_t pellet = 1; pellet < p; ++pellet) {
                EXPECT_EQ(muzzleIndexForShot(w, (shot * p) + pellet), first)
                    << weapon::name(w) << " shot " << shot << " pellet " << pellet;
            }
        }
    }
    EXPECT_GT(multi_pellet_weapons, 0);
}

// The boundary between two shots: the last pellet of one and the first of the next differ on a
// two-muzzle weapon, whatever the pellet count.
TEST(MuzzleIndexForShotTest, TheMuzzleChangesExactlyAtTheShotBoundaryOfATwoMuzzleWeapon) {
    for (weapon::WeaponType const w : allTypes()) {
        if (weaponMuzzles(w).size() != 2) continue;
        std::uint64_t const p = pelletsPerShot(w);
        for (std::uint64_t shot = 1; shot < 5; ++shot) {
            EXPECT_NE(muzzleIndexForShot(w, (shot * p) - 1), muzzleIndexForShot(w, shot * p))
                << weapon::name(w) << " shot " << shot;
        }
    }
}

// \brief: the first shot leaves from `weaponMuzzles(weapon)[0]`, and shots two apart share a
// muzzle on a two-muzzle weapon.
TEST(MuzzleIndexForShotTest, StartsAtTheFirstMuzzleAndRepeatsEverySecondShot) {
    for (weapon::WeaponType const w : allTypes()) {
        EXPECT_EQ(muzzleIndexForShot(w, 0), 0U) << weapon::name(w);
        if (weaponMuzzles(w).size() != 2) continue;
        std::uint64_t const p = pelletsPerShot(w);
        for (std::uint64_t shot = 0; shot < 5; ++shot) {
            EXPECT_EQ(muzzleIndexForShot(w, shot * p), muzzleIndexForShot(w, (shot + 2) * p))
                << weapon::name(w) << " shot " << shot;
        }
    }
}

// The grip point moved into the envelope frame (front-face centre at the origin): `grip + a`.
FrameOffsetMm gripFromFrontFace(weapon::WeaponType type, weapon::WeaponCategoryType carrier) {
    FrameOffsetMm const g = weaponGripPoint(type, carrier);
    FrameOffsetMm const a = weaponMuzzleAnchor(type);
    return {.right = g.right + a.right, .forward = g.forward + a.forward, .up = g.up + a.up};
}

FrameOffsetMm envelopeOf(weapon::WeaponType type) {
    return type == weapon::WeaponType::k_grapple ? k_grapple_launcher_half_extents
                                                 : weaponBoxHalfExtents(type);
}

constexpr std::array k_all_carriers{
    weapon::WeaponCategoryType::k_side_arm, weapon::WeaponCategoryType::k_small,
    weapon::WeaponCategoryType::k_medium,   weapon::WeaponCategoryType::k_large,
    weapon::WeaponCategoryType::k_arm,      weapon::WeaponCategoryType::k_melee,
    weapon::WeaponCategoryType::k_none};

TEST(WeaponGripPointTest, HandHeldGripLiesInsideTheTriggerBox) {
    int engaged = 0;
    for (auto const carrier : k_all_carriers) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const type = static_cast<weapon::WeaponType>(i);
            std::optional<WeaponPart> const t = weaponTriggerBox(type, carrier);
            if (!t) {
                continue;
            }
            ++engaged;
            FrameOffsetMm const p = gripFromFrontFace(type, carrier);
            FrameOffsetMm const centre{.right = t->offset.right,
                                       .forward = t->offset.forward - envelopeOf(type).forward,
                                       .up = t->offset.up};
            EXPECT_LE(std::abs(asMm(p.right - centre.right)), asMm(t->half_extents.right))
                << static_cast<int>(type);
            EXPECT_LE(std::abs(asMm(p.forward - centre.forward)), asMm(t->half_extents.forward))
                << static_cast<int>(type);
            EXPECT_LE(std::abs(asMm(p.up - centre.up)), asMm(t->half_extents.up))
                << static_cast<int>(type);
        }
    }
    EXPECT_GT(engaged, 0);
}

TEST(WeaponGripPointTest, RailGripLiesOnTheRailBottomFaceAlongItsLength) {
    int engaged = 0;
    for (auto const carrier : k_all_carriers) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const type = static_cast<weapon::WeaponType>(i);
            std::optional<WeaponPart> const q = weaponRail(type, carrier);
            if (!q) {
                continue;
            }
            ++engaged;
            EXPECT_FALSE(weaponTriggerBox(type, carrier).has_value()) << static_cast<int>(type);
            FrameOffsetMm const p = gripFromFrontFace(type, carrier);
            double const centre_forward = asMm(q->offset.forward - envelopeOf(type).forward);
            EXPECT_EQ(p.right, q->offset.right) << static_cast<int>(type);
            EXPECT_EQ(p.up, q->offset.up - q->half_extents.up) << static_cast<int>(type);
            EXPECT_LE(std::abs(asMm(p.forward) - centre_forward), asMm(q->half_extents.forward))
                << static_cast<int>(type);
            EXPECT_LE(asMm(p.forward), centre_forward) << static_cast<int>(type);
        }
    }
    EXPECT_GT(engaged, 0);
}

TEST(WeaponGripPointTest, NoHoldGivesTheMuzzleAnchor) {
    for (auto const carrier : k_all_carriers) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const type = static_cast<weapon::WeaponType>(i);
            if (weaponTriggerBox(type, carrier) || weaponRail(type, carrier)) {
                continue;
            }
            EXPECT_EQ(weaponGripPoint(type, carrier), (FrameOffsetMm{})) << static_cast<int>(type);
        }
    }
    EXPECT_EQ(weaponGripPoint(weapon::WeaponType::k_none, weapon::WeaponCategoryType::k_small),
              (FrameOffsetMm{}));
}

TEST(RailGripSlideTest, SaddleStaysOnEveryRailAtItsRearmostPlace) {
    for (auto const carrier :
         {weapon::WeaponCategoryType::k_large, weapon::WeaponCategoryType::k_arm}) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const type = static_cast<weapon::WeaponType>(i);
            std::optional<WeaponPart> const q = weaponRail(type, carrier);
            if (!q) {
                continue;
            }
            double const h = asMm(q->half_extents.forward);
            double const slide = asMm(railGripSlide(*q));
            EXPECT_GE(slide, -h) << static_cast<int>(type);
            EXPECT_LE(slide, 0.0) << static_cast<int>(type);
            EXPECT_DOUBLE_EQ(slide - asMm(k_rail_grip_saddle_half_length), -h)
                << static_cast<int>(type);
        }
    }
}

TEST(BoomBlasterGeometryTest, BoxIsAFlatSlabOfTheLargeClassLengthWithinTheWidthBand) {
    FrameOffsetMm const box = weaponBoxHalfExtents(weapon::WeaponType::k_boom_blaster);
    EXPECT_EQ(box.right, k_boom_blaster_half_width);
    EXPECT_EQ(box.forward, weaponClassTarget(weapon::WeaponCategoryType::k_large).forward);
    EXPECT_EQ(box.up, k_boom_blaster_half_thickness);
    EXPECT_GE(k_boom_blaster_half_width, 130 * mm);
    EXPECT_LE(k_boom_blaster_half_width, 400 * mm);
    EXPECT_EQ(k_boom_blaster_half_width.numerical_value_in(mm) % 10, 0);
    EXPECT_LT(k_boom_blaster_half_thickness, k_boom_blaster_half_width);
}

TEST(BoomBlasterGeometryTest, BoreIsTheWholeBoxSection) {
    FrameOffsetMm const bore = weaponBoreHalfExtents(weapon::WeaponType::k_boom_blaster);
    EXPECT_EQ(bore.right, k_boom_blaster_half_width);
    EXPECT_EQ(bore.up, k_boom_blaster_half_thickness);
}

TEST(MortarGeometryTest, SinglePartIsARoundedBoxEqualToItsEnvelope) {
    auto const parts = weaponParts(weapon::WeaponType::k_mortar);
    ASSERT_EQ(parts.size(), 1U);
    FrameOffsetMm const envelope = weaponBoxHalfExtents(weapon::WeaponType::k_mortar);
    EXPECT_EQ(parts[0].shape, WeaponPartShape::k_rounded_box);
    EXPECT_EQ(parts[0].half_extents.right, envelope.right);
    EXPECT_EQ(parts[0].half_extents.forward, envelope.forward);
    EXPECT_EQ(parts[0].half_extents.up, envelope.up);
    EXPECT_EQ(parts[0].offset.right, 0 * mm);
    EXPECT_EQ(parts[0].offset.forward, 0 * mm);
    EXPECT_EQ(parts[0].offset.up, 0 * mm);
    EXPECT_EQ(parts[0].corner_radius, roundedCornerRadius(envelope));
}

TEST(WeaponPartTest, CornerRadiusIsPositiveAndFitsExactlyOnRoundedBoxes) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        for (WeaponPart const& p : weaponParts(type)) {
            if (p.shape == WeaponPartShape::k_rounded_box) {
                EXPECT_GT(p.corner_radius, 0 * mm) << weapon::name(type);
                EXPECT_LE(p.corner_radius, std::min(p.half_extents.right, p.half_extents.up))
                    << weapon::name(type);
            } else {
                EXPECT_EQ(p.corner_radius, 0 * mm) << weapon::name(type);
            }
        }
    }
}

TEST(WeaponPartTest, CheckersSeeARoundedBoxAsABox) {
    EXPECT_EQ(checkedShape(WeaponPartShape::k_rounded_box), WeaponPartShape::k_box);
    for (WeaponPartShape const s : {WeaponPartShape::k_box, WeaponPartShape::k_cylinder}) {
        EXPECT_EQ(checkedShape(s), s);
    }
}

// --- The impaler XS: one bar on the pistol's body. ---

constexpr std::array<weapon::WeaponType, 2> k_impaler_xss = {weapon::WeaponType::k_impaler_xs,
                                                             weapon::WeaponType::k_imploder_xs};

TEST(ImpalerXsGeometryTest, HasOneBarOfTwoMirroredFoldingHalfLimbsOnASpine) {
    for (weapon::WeaponType const type : k_impaler_xss) {
        EXPECT_EQ(crossbowLimbCount(type), 1) << weapon::name(type);
        std::span<WeaponPart const> const parts = weaponParts(type);
        ASSERT_EQ(parts.size(), 3u) << weapon::name(type);
        EXPECT_EQ(parts[1].roll, parts[2].roll) << weapon::name(type);
        EXPECT_EQ(parts[1].roll, DegreeI32{}) << weapon::name(type);
        EXPECT_EQ(parts[1].offset.right, -parts[2].offset.right) << weapon::name(type);
        EXPECT_NE(parts[1].offset.right, 0 * mm) << weapon::name(type);
        for (WeaponPart const& limb : parts.subspan(1)) {
            EXPECT_TRUE(limb.folds) << weapon::name(type);
            EXPECT_FALSE(limb.spins) << weapon::name(type);
        }
    }
}

TEST(ImpalerXsGeometryTest, BothGunsShareOneEnvelopeAndOneSetOfParts) {
    weapon::WeaponType const plain = weapon::WeaponType::k_impaler_xs;
    weapon::WeaponType const ex = weapon::WeaponType::k_imploder_xs;
    EXPECT_EQ(weaponBoxHalfExtents(plain), weaponBoxHalfExtents(ex));
    EXPECT_EQ(weaponParts(plain).data(), weaponParts(ex).data());
}

TEST(ImpalerXsGeometryTest, EnvelopeHoldsEveryPartIsNoLongerThanTheClassRuleAndSpansTheBar) {
    FrameOffsetMm const pistol = detail::classRuleHalfExtents(weapon::WeaponType::k_pistol);
    for (weapon::WeaponType const type : k_impaler_xss) {
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        EXPECT_LE(box.forward, pistol.forward) << weapon::name(type);
        EXPECT_EQ(box.right, 2 * detail::impalerLimbHalfSpan(type)) << weapon::name(type);
        for (WeaponPart const& part : weaponParts(type)) {
            EXPECT_LE(absMm(part.offset.right) + part.half_extents.right, box.right);
            EXPECT_LE(absMm(part.offset.forward) + part.half_extents.forward, box.forward);
            EXPECT_LE(absMm(part.offset.up) + part.half_extents.up, box.up);
        }
    }
}

TEST(ImpalerXsGeometryTest, BoreIsTheBallLaunchersAndGripTheClassRules) {
    for (weapon::WeaponType const type : k_impaler_xss) {
        EXPECT_EQ(weaponBoreHalfExtents(type),
                  weaponBoreHalfExtents(weapon::WeaponType::k_ball_launcher));
        EXPECT_EQ(weaponGripHalfExtents(type),
                  detail::classRuleHalfExtents(weapon::WeaponType::k_pistol));
    }
}

TEST(ImpalerXsGeometryTest, FoldedIsInsideTheBoxTheClassRulesWidthAndTheSideArmClassTarget) {
    FrameOffsetMm const pistol = detail::classRuleHalfExtents(weapon::WeaponType::k_pistol);
    FrameOffsetMm const target = weaponClassTarget(weapon::WeaponCategoryType::k_side_arm);
    for (weapon::WeaponType const type : k_impaler_xss) {
        FrameOffsetMm const folded = weaponFoldedHalfExtents(type);
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        EXPECT_LT(folded.right, box.right) << weapon::name(type);
        EXPECT_LE(folded.forward, box.forward) << weapon::name(type);
        EXPECT_LE(folded.up, box.up) << weapon::name(type);
        EXPECT_LE(folded.right, pistol.right) << weapon::name(type);
        EXPECT_LE(folded.right, target.right) << weapon::name(type);
        EXPECT_LE(folded.forward, target.forward) << weapon::name(type);
        EXPECT_LE(folded.up, target.up) << weapon::name(type);
    }
}

TEST(ImpalerXsGeometryTest, HalfSpanIsTheNamedConstantAndTheImpalersKeepTheirs) {
    for (weapon::WeaponType const type : k_impaler_xss) {
        EXPECT_EQ(detail::impalerLimbHalfSpan(type), detail::k_impaler_xs_limb_half_span);
    }
    EXPECT_EQ(detail::impalerLimbHalfSpan(weapon::WeaponType::k_impaler_s), 90 * mm);
    EXPECT_EQ(detail::impalerLimbHalfSpan(weapon::WeaponType::k_impaler_m), 110 * mm);
    EXPECT_EQ(detail::impalerLimbHalfSpan(weapon::WeaponType::k_impaler_l), 130 * mm);
}

TEST(ImpalerXsGeometryTest, TriggerIsTheClassRuleGunsOnTheSideArmCarrier) {
    weapon::WeaponCategoryType const carrier = weapon::WeaponCategoryType::k_side_arm;
    auto const pistol = weaponTriggerBox(weapon::WeaponType::k_ball_launcher, carrier);
    ASSERT_TRUE(pistol.has_value());
    for (weapon::WeaponType const type : k_impaler_xss) {
        auto const trigger = weaponTriggerBox(type, carrier);
        ASSERT_TRUE(trigger.has_value()) << weapon::name(type);
        EXPECT_EQ(trigger->offset, pistol->offset) << weapon::name(type);
    }
}

TEST(WeaponBoxHalfExtentsTest, SpeedLanceEqualsTheBladeBoxAndFoldedBox) {
    EXPECT_EQ(weaponBoxHalfExtents(weapon::WeaponType::k_speed_lance),
              weaponBoxHalfExtents(weapon::WeaponType::k_sword));
    EXPECT_EQ(weaponFoldedHalfExtents(weapon::WeaponType::k_speed_lance),
              weaponFoldedHalfExtents(weapon::WeaponType::k_sword));
}

TEST(WeaponBoxHalfExtentsTest,
     EverySideArmButTheThumperAndThePistolHasTheClassLengthAndTheyAreShorter) {
    MilliMeterI32 const length = weaponClassTarget(Category::k_side_arm).forward;
    for (weapon::WeaponType const type : allTypes()) {
        if (weapon::describe(type).category != Category::k_side_arm) continue;
        if (type == weapon::WeaponType::k_thumper || type == weapon::WeaponType::k_pistol) {
            EXPECT_LT(weaponBoxHalfExtents(type).forward, length) << weapon::name(type);
            continue;
        }
        EXPECT_EQ(weaponBoxHalfExtents(type).forward, length) << weapon::name(type);
    }
}

TEST(ImpalerXsGeometryTest, BoxIsTheSpinesLengthAndGrowsToTheOpenBarOnRight) {
    FrameOffsetMm const spine = detail::classRuleHalfExtents(weapon::WeaponType::k_pistol);
    for (weapon::WeaponType const type : k_impaler_xss) {
        MilliMeterI32 const bar = 2 * detail::impalerLimbHalfSpan(type);
        FrameOffsetMm const box = weaponBoxHalfExtents(type);
        EXPECT_EQ(box.forward, spine.forward) << weapon::name(type);
        EXPECT_EQ(box.right, std::max(spine.right, bar)) << weapon::name(type);
    }
}

// --- Side-arm envelopes: the light pistol and the revolver drum ---

TEST(SideArmEnvelopeTest, LightPistolIsShorterThanTheClassBelowTheGripFloorAndHoldsItsBore) {
    FrameOffsetMm const pistol = weaponBoxHalfExtents(weapon::WeaponType::k_pistol);
    FrameOffsetMm const bore = weaponBoreHalfExtents(weapon::WeaponType::k_pistol);
    EXPECT_EQ(pistol, k_pistol_half_extents);
    EXPECT_LT(pistol.forward, weaponClassTarget(Category::k_side_arm).forward);
    EXPECT_LT(pistol.right, k_weapon_side_arm_grip_min_half_section.right);
    EXPECT_LT(pistol.up, k_weapon_side_arm_grip_min_half_section.up);
    EXPECT_GE(pistol.right, bore.right);
    EXPECT_GE(pistol.up, bore.up);
}

TEST(SideArmEnvelopeTest, LightPistolIsSmallerThanTheSideArmClassRuleOnEveryAxis) {
    FrameOffsetMm const pistol = weaponBoxHalfExtents(weapon::WeaponType::k_pistol);
    FrameOffsetMm const rule = detail::classRuleHalfExtents(weapon::WeaponType::k_pistol);
    EXPECT_LT(pistol.right, rule.right);
    EXPECT_LT(pistol.forward, rule.forward);
    EXPECT_LT(pistol.up, rule.up);
}

TEST(SideArmEnvelopeTest, RevolverIsCentredOnItsDrumWithTheBarrelAboveIt) {
    FrameOffsetMm const revolver = weaponBoxHalfExtents(weapon::WeaponType::k_revolver);
    EXPECT_EQ(revolver.right, k_revolver_drum_radius);
    EXPECT_EQ(revolver.up, k_revolver_chamber_ring_radius +
                               weaponBoreHalfExtents(weapon::WeaponType::k_revolver).up);
    EXPECT_EQ(revolver.forward, weaponClassTarget(Category::k_side_arm).forward);
}

TEST(SideArmEnvelopeTest, RevolverIsWiderAndTallerThanTheLightPistol) {
    FrameOffsetMm const revolver = weaponBoxHalfExtents(weapon::WeaponType::k_revolver);
    FrameOffsetMm const pistol = weaponBoxHalfExtents(weapon::WeaponType::k_pistol);
    EXPECT_GT(revolver.right, pistol.right);
    EXPECT_GT(revolver.up, pistol.up);
}

// Six chambers 60 degrees apart on a ring of radius R are R apart (2 R sin 30).
TEST(SideArmEnvelopeTest, SixDrawnRoundsFitTheChamberRingAndTheDrumHoldsThem) {
    EXPECT_GE(k_revolver_chamber_ring_radius, 2 * k_bullet_draw_radius);
    EXPECT_GT(k_revolver_drum_radius, k_revolver_chamber_ring_radius + k_bullet_draw_radius);
}

TEST(SideArmEnvelopeTest, RevolverLeavesFromTheTopChambersLine) {
    std::span<FrameOffsetMm const> const muzzles = weaponMuzzles(weapon::WeaponType::k_revolver);
    ASSERT_EQ(muzzles.size(), 1u);
    EXPECT_EQ(muzzles[0].right, 0 * mm);
    EXPECT_EQ(muzzles[0].up, k_revolver_chamber_ring_radius);
    EXPECT_EQ(weaponMuzzleAnchor(weapon::WeaponType::k_revolver), muzzles[0]);
}

// The revolver's bore sits on the top chamber's line, where its muzzle is, and the envelope holds
// it there: its top reaches the envelope's top face and its section stays inside the drum.
TEST(SideArmEnvelopeTest, RevolverBoreOnTheMuzzleLineFitsTheEnvelope) {
    FrameOffsetMm const e = weaponBoxHalfExtents(weapon::WeaponType::k_revolver);
    FrameOffsetMm const bore = weaponBoreHalfExtents(weapon::WeaponType::k_revolver);
    FrameOffsetMm const muzzle = weaponMuzzles(weapon::WeaponType::k_revolver)[0];
    EXPECT_EQ(muzzle.up + bore.up, e.up);
    EXPECT_GE(muzzle.up - bore.up, -e.up);
    EXPECT_LE(bore.right, e.right);
    EXPECT_GT(muzzle.up, 0 * mm);
}

TEST(SideArmEnvelopeTest, PistolAndRevolverGripPointsFollowTheTriggerBoxFormula) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_revolver}) {
        std::optional<WeaponPart> const trigger = weaponTriggerBox(type, Category::k_side_arm);
        ASSERT_TRUE(trigger.has_value()) << weapon::name(type);
        FrameOffsetMm const e = weaponBoxHalfExtents(type);
        FrameOffsetMm const a = weaponMuzzleAnchor(type);
        FrameOffsetMm const expected{.right = trigger->offset.right - a.right,
                                     .forward = trigger->offset.forward - e.forward - a.forward,
                                     .up = trigger->offset.up - a.up};
        EXPECT_EQ(weaponGripPoint(type, Category::k_side_arm), expected) << weapon::name(type);
    }
}

// Gun frame: the trigger box's top face touches the envelope's bottom face, so its centre is
// `E.up + k_weapon_trigger_half_extents.up` below the axis; the revolver's muzzle is on the top
// chamber's line, the pistol's on the axis.
TEST(SideArmEnvelopeTest, MuzzleHeightAboveTheTriggerBoxCentre) {
    auto const rise = [](weapon::WeaponType type) {
        FrameOffsetMm const muzzle = weaponMuzzles(type)[0];
        FrameOffsetMm const grip = weaponGripPoint(type, Category::k_side_arm);
        FrameOffsetMm const a = weaponMuzzleAnchor(type);
        return muzzle.up - (grip.up + a.up);
    };
    EXPECT_EQ(
        rise(weapon::WeaponType::k_pistol),
        weaponBoxHalfExtents(weapon::WeaponType::k_pistol).up + k_weapon_trigger_half_extents.up);
    EXPECT_EQ(rise(weapon::WeaponType::k_revolver),
              weaponBoxHalfExtents(weapon::WeaponType::k_revolver).up +
                  k_weapon_trigger_half_extents.up + k_revolver_chamber_ring_radius);
}

// --- The light pistol's and the revolver's part tables, the seated magazine ---

MilliMeterI32 frontFace(WeaponPart const& p) { return p.offset.forward + p.half_extents.forward; }
MilliMeterI32 rearFace(WeaponPart const& p) { return p.offset.forward - p.half_extents.forward; }

void expectInsideEnvelope(WeaponPart const& p, FrameOffsetMm const& e) {
    EXPECT_LE(absMm(p.offset.right) + p.half_extents.right, e.right);
    EXPECT_LE(absMm(p.offset.forward) + p.half_extents.forward, e.forward);
    EXPECT_LE(absMm(p.offset.up) + p.half_extents.up, e.up);
}

bool samePart(WeaponPart const& a, WeaponPart const& b) {
    return a.shape == b.shape && a.offset == b.offset && a.half_extents == b.half_extents;
}

TEST(SidearmPartsTest, LightPistolHasTwoPartsInsideItsEnvelope) {
    FrameOffsetMm const e = weaponBoxHalfExtents(weapon::WeaponType::k_pistol);
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_pistol);
    ASSERT_EQ(parts.size(), 2U);
    for (WeaponPart const& p : parts) expectInsideEnvelope(p, e);
}

TEST(SidearmPartsTest, LightPistolBarrelIsOneRoundCylinderOnTheAxisAtTheMuzzlePlane) {
    weapon::WeaponType const w = weapon::WeaponType::k_pistol;
    FrameOffsetMm const e = weaponBoxHalfExtents(w);
    FrameOffsetMm const m = weaponMuzzles(w)[0];
    int barrels = 0;
    for (WeaponPart const& p : weaponParts(w)) {
        if (p.shape != WeaponPartShape::k_cylinder) continue;
        ++barrels;
        EXPECT_EQ(p.offset.right, m.right);
        EXPECT_EQ(p.offset.up, m.up);
        EXPECT_EQ(p.half_extents.right, weaponBoreHalfExtents(w).right);
        EXPECT_EQ(frontFace(p), e.forward);
    }
    EXPECT_EQ(barrels, 1);
}

TEST(SidearmPartsTest, LightPistolReceiverCoversTheRearAndTheTriggerBoxSpan) {
    weapon::WeaponType const w = weapon::WeaponType::k_pistol;
    FrameOffsetMm const e = weaponBoxHalfExtents(w);
    std::optional<WeaponPart> const t = weaponTriggerBox(w, weapon::WeaponCategoryType::k_side_arm);
    ASSERT_TRUE(t.has_value());
    int boxes = 0;
    for (WeaponPart const& p : weaponParts(w)) {
        if (p.shape != WeaponPartShape::k_box) continue;
        ++boxes;
        EXPECT_EQ(rearFace(p), -e.forward);
        EXPECT_EQ(p.half_extents.right, e.right);
        EXPECT_EQ(p.half_extents.up, e.up);
        EXPECT_LE(rearFace(p), rearFace(*t));
        EXPECT_GE(frontFace(p), frontFace(*t));
    }
    EXPECT_EQ(boxes, 1);
}

TEST(SidearmPartsTest, RevolverHasFivePartsInsideItsEnvelope) {
    FrameOffsetMm const e = weaponBoxHalfExtents(weapon::WeaponType::k_revolver);
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_revolver);
    ASSERT_EQ(parts.size(), 5U);
    for (WeaponPart const& p : parts) expectInsideEnvelope(p, e);
}

// The revolver's only cylinder, or nullopt when there is none or more than one.
std::optional<WeaponPart> revolverDrum() {
    std::optional<WeaponPart> drum;
    for (WeaponPart const& p : weaponParts(weapon::WeaponType::k_revolver)) {
        if (p.shape != WeaponPartShape::k_cylinder) continue;
        if (drum.has_value()) return std::nullopt;
        drum = p;
    }
    return drum;
}

TEST(SidearmPartsTest, RevolverDrumIsTheOnlyCylinderOnTheEnvelopeAxis) {
    std::optional<WeaponPart> const drum = revolverDrum();
    ASSERT_TRUE(drum.has_value());
    EXPECT_EQ(drum->offset.right, 0 * mm);
    EXPECT_EQ(drum->offset.up, 0 * mm);
    EXPECT_EQ(drum->half_extents.right, k_revolver_drum_radius);
}

TEST(SidearmPartsTest, RevolverBarrelRunsFromTheDrumFrontFaceToTheMuzzlePlane) {
    weapon::WeaponType const w = weapon::WeaponType::k_revolver;
    FrameOffsetMm const e = weaponBoxHalfExtents(w);
    std::optional<WeaponPart> const drum = revolverDrum();
    ASSERT_TRUE(drum.has_value());
    int barrels = 0;
    for (WeaponPart const& p : weaponParts(w)) {
        if (p.shape != WeaponPartShape::k_box || p.offset.up != k_revolver_chamber_ring_radius) {
            continue;
        }
        ++barrels;
        EXPECT_EQ(frontFace(p), e.forward);
        EXPECT_EQ(rearFace(p), frontFace(*drum));
    }
    EXPECT_EQ(barrels, 1);
}

TEST(SidearmPartsTest, LightPistolReceiverBoxIsPartZeroAndTheBarrelCylinderPartOne) {
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_pistol);
    ASSERT_EQ(parts.size(), 2U);
    EXPECT_EQ(parts[0].shape, WeaponPartShape::k_box);
    EXPECT_EQ(parts[1].shape, WeaponPartShape::k_cylinder);
}

TEST(SidearmPartsTest, RevolverDrumIsPartFour) {
    std::optional<WeaponPart> const drum = revolverDrum();
    ASSERT_TRUE(drum.has_value());
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_revolver);
    ASSERT_EQ(parts.size(), 5U);
    EXPECT_TRUE(samePart(parts[4], *drum));
}

TEST(SidearmPartsTest, OnlyTheRevolverDrumBulgesPastTheFrameWidth) {
    std::optional<WeaponPart> const drum = revolverDrum();
    ASSERT_TRUE(drum.has_value());
    for (WeaponPart const& p : weaponParts(weapon::WeaponType::k_revolver)) {
        if (samePart(p, *drum)) continue;
        EXPECT_LE(absMm(p.offset.right) + p.half_extents.right, k_revolver_frame_half_width);
    }
    EXPECT_GT(drum->offset.right + drum->half_extents.right, k_revolver_frame_half_width);
    EXPECT_LT(drum->offset.right - drum->half_extents.right, -k_revolver_frame_half_width);
}

TEST(WeaponMagazineBoxTest, EngagedOnlyForTheLightPistolOnAHandHeldCarrier) {
    using C = weapon::WeaponCategoryType;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        for (std::size_t c = 0; c < toUnderlying(C::k_count); ++c) {
            auto const carrier = static_cast<C>(c);
            bool const expected =
                type == weapon::WeaponType::k_pistol &&
                (carrier == C::k_side_arm || carrier == C::k_small || carrier == C::k_medium);
            EXPECT_EQ(weaponMagazineBox(type, carrier).has_value(), expected) << i << " " << c;
        }
    }
}

TEST(WeaponMagazineBoxTest, SitsUnderTheGripTopFlushAndSticksOutBelowIt) {
    using C = weapon::WeaponCategoryType;
    weapon::WeaponType const w = weapon::WeaponType::k_pistol;
    for (C const carrier : {C::k_side_arm, C::k_small, C::k_medium}) {
        std::optional<WeaponPart> const mag = weaponMagazineBox(w, carrier);
        std::optional<WeaponPart> const t = weaponTriggerBox(w, carrier);
        ASSERT_TRUE(mag.has_value());
        ASSERT_TRUE(t.has_value());
        EXPECT_EQ(mag->shape, WeaponPartShape::k_box);
        EXPECT_EQ(mag->offset.right, t->offset.right);
        EXPECT_EQ(mag->offset.forward, t->offset.forward);
        EXPECT_EQ(mag->offset.up + mag->half_extents.up, t->offset.up + t->half_extents.up);
        EXPECT_EQ(mag->offset.up - mag->half_extents.up,
                  t->offset.up - t->half_extents.up - (2 * k_pistol_magazine_seat_drop));
        EXPECT_LT(mag->half_extents.right, t->half_extents.right);
        EXPECT_LT(mag->half_extents.forward, t->half_extents.forward);
    }
}

}  // namespace
}  // namespace unbound
