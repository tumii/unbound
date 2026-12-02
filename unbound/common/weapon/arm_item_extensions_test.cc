/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound::weapon {
namespace {

Grapple const& grapple() { return *extension<Grapple>(WeaponType::k_grapple); }
Protector const& protector() { return *extension<Protector>(WeaponType::k_protector); }

TEST(ProtectorExtensionTest, GunIsAWeaponThatFiresAProjectile) {
    EXPECT_NE(protector().gun, WeaponType::k_none);
    EXPECT_NE(projectile(protector().gun), ProjectileType::k_none);
}

TEST(ProtectorExtensionTest, TracksFartherThanItsOwnRadius) {
    EXPECT_GT(protector().track_radius, protector().radius);
}

TEST(GrappleExtensionTest, ReachesFartherThanItsFlagHitRadius) {
    EXPECT_GT(grapple().range, grapple().flag_hit_radius);
}

}  // namespace
}  // namespace unbound::weapon
