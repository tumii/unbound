/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <set>
#include <string_view>

#include "src/unbound/physics/projectile.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/projectiles.hpp"

namespace unbound {
namespace {

TEST(ProjectileTypeTokenTest, RoundTripsEveryEnumerator) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        EXPECT_EQ(weapon::projectileTypeFromName(weapon::name(kind)), kind);
    }
}

TEST(ProjectileTypeTokenTest, TokensAreDistinctAndLowercase) {
    std::set<std::string_view> tokens;
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        std::string_view const token = weapon::name(static_cast<weapon::ProjectileType>(i));
        for (char c : token) {
            EXPECT_FALSE(c >= 'A' && c <= 'Z');
            EXPECT_NE(c, ' ');
        }
        EXPECT_TRUE(tokens.insert(token).second);
    }
}

TEST(ProjectileTypeTokenTest, FromTokenRejectsUnknownOrMistypedInput) {
    EXPECT_EQ(weapon::projectileTypeFromName(""), std::nullopt);
    EXPECT_EQ(weapon::projectileTypeFromName("Disc"), std::nullopt);
    EXPECT_EQ(weapon::projectileTypeFromName(" disc"), std::nullopt);
    EXPECT_EQ(weapon::projectileTypeFromName("disc "), std::nullopt);
}

TEST(IsSmallTest, BothBulletsAndTheRailSlugAreSmallTheDiscIsNot) {
    EXPECT_TRUE(isSmall(weapon::ProjectileType::k_bullet_light));
    EXPECT_TRUE(isSmall(weapon::ProjectileType::k_bullet_heavy));
    EXPECT_TRUE(isSmall(weapon::ProjectileType::k_rail_slug));
    EXPECT_FALSE(isSmall(weapon::ProjectileType::k_disc));
}

}  // namespace
}  // namespace unbound
