#include "unbound/common/weapon/projectile_properties.hpp"

#include <cstddef>

#include "gtest/gtest.h"
#include "unbound/common/weapon/projectile_type.hpp"

namespace unbound {
namespace {

// isBeamProjectile is the one place the beam-kind list is spelled out. True only for k_rail_slug,
// false for every other weapon::ProjectileType.
TEST(IsBeamProjectileTest, TrueOnlyForTheRailSlugAcrossEveryProjectileKind) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        EXPECT_EQ(isBeamProjectile(kind), kind == weapon::ProjectileType::k_rail_slug)
            << "kind index " << i;
    }
}

}  // namespace
}  // namespace unbound
