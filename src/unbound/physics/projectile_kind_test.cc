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

// PLAN-shuriken-launcher: the new kind's own token/name and a near-miss token that must not
// resolve to it (or anything else).
TEST(ProjectileKindTokenTest, ShurikenTokenNameAndNearMissRejected) {
    EXPECT_EQ(projectileKindToken(ProjectileKind::k_shuriken), "shuriken");
    EXPECT_EQ(projectileKindName(ProjectileKind::k_shuriken), "shuriken");
    EXPECT_EQ(projectileKindFromToken("shuriken"), ProjectileKind::k_shuriken);
    EXPECT_EQ(projectileKindFromToken("shurikens"), std::nullopt);
}

// PLAN-impaler: the two new kinds' own tokens/names, distinct from each other and from every
// other kind, and a near-miss token that must not resolve to either.
TEST(ProjectileKindTokenTest, BoltAndBoltExTokensNamesAndNearMissRejected) {
    EXPECT_EQ(projectileKindToken(ProjectileKind::k_bolt), "bolt");
    EXPECT_EQ(projectileKindToken(ProjectileKind::k_bolt_ex), "bolt_ex");
    EXPECT_EQ(projectileKindName(ProjectileKind::k_bolt), "impaler");
    EXPECT_EQ(projectileKindName(ProjectileKind::k_bolt_ex), "ex-tip impaler");
    EXPECT_EQ(projectileKindFromToken("bolt"), ProjectileKind::k_bolt);
    EXPECT_EQ(projectileKindFromToken("bolt_ex"), ProjectileKind::k_bolt_ex);
    EXPECT_EQ(projectileKindFromToken("bolts"), std::nullopt);
    EXPECT_NE(projectileKindName(ProjectileKind::k_bolt),
              projectileKindName(ProjectileKind::k_bolt_ex));
}

}  // namespace
}  // namespace unbound
