#include "src/unbound/physics/projectile_kind.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <set>
#include <string_view>

namespace unbound {
namespace {

TEST(ProjectileKindTokenTest, RoundTripsEveryEnumerator) {
    for (std::size_t i = 0; i < k_projectile_kind_count; ++i) {
        auto const kind = static_cast<ProjectileKind>(i);
        EXPECT_EQ(projectileKindFromToken(projectileKindToken(kind)), kind);
    }
}

TEST(ProjectileKindTokenTest, TokensAreDistinctAndLowercase) {
    std::set<std::string_view> tokens;
    for (std::size_t i = 0; i < k_projectile_kind_count; ++i) {
        std::string_view const token = projectileKindToken(static_cast<ProjectileKind>(i));
        for (char c : token) {
            EXPECT_FALSE(c >= 'A' && c <= 'Z');
            EXPECT_NE(c, ' ');
        }
        EXPECT_TRUE(tokens.insert(token).second);
    }
}

TEST(ProjectileKindTokenTest, FromTokenRejectsUnknownOrMistypedInput) {
    EXPECT_EQ(projectileKindFromToken(""), std::nullopt);
    EXPECT_EQ(projectileKindFromToken("Disc"), std::nullopt);
    EXPECT_EQ(projectileKindFromToken(" disc"), std::nullopt);
    EXPECT_EQ(projectileKindFromToken("disc "), std::nullopt);
}

}  // namespace
}  // namespace unbound
