#include "src/unbound/render/visuals.hpp"

#include <gtest/gtest.h>

#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/team_palette.hpp"

namespace unbound {
namespace {

bool sameColor(SDL_FColor a, SDL_FColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

TEST(WeaponColorTest, MeleeIsWhite) {
    SDL_FColor const c = weaponColor(WeaponType::k_melee);
    EXPECT_EQ(c.r, 1.0f);
    EXPECT_EQ(c.g, 1.0f);
    EXPECT_EQ(c.b, 1.0f);
    EXPECT_EQ(c.a, 1.0f);
}

TEST(WeaponColorTest, EveryProjectileWeaponMatchesItsOwnProjectileColor) {
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const type = static_cast<WeaponType>(i);
        WeaponSpec const& spec = weaponSpec(type);
        if (spec.pellets == 0) continue;
        if (spec.kind == ProjectileKind::k_test_ball) continue;
        EXPECT_TRUE(sameColor(weaponColor(type), colorForProjectileKind(spec.kind)))
            << "weapon index " << i;
    }
}

TEST(WeaponColorTest, ArmThrowEqualsTheGrenadeColor) {
    EXPECT_TRUE(sameColor(weaponColor(WeaponType::k_arm_throw),
                          colorForProjectileKind(ProjectileKind::k_grenade)));
}

TEST(TeamColorTest, MatchesTeamHueForEveryRelevantTeamId) {
    for (std::uint8_t const team_id : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2},
                                       std::uint8_t{3}, std::uint8_t{4}, k_spectator_team}) {
        std::optional<TeamHue> const hue = teamHue(team_id);
        std::optional<SDL_FColor> const color = teamColor(team_id);
        EXPECT_EQ(hue.has_value(), color.has_value()) << "team " << static_cast<int>(team_id);
        if (hue && color) {
            EXPECT_EQ(color->r, hue->r);
            EXPECT_EQ(color->g, hue->g);
            EXPECT_EQ(color->b, hue->b);
        }
    }
}

TEST(TeamColorTest, SpawnZoneUnboundColorEqualsNoTeamHue) {
    EXPECT_EQ(k_spawn_zone_unbound_color.r, k_no_team_hue.r);
    EXPECT_EQ(k_spawn_zone_unbound_color.g, k_no_team_hue.g);
    EXPECT_EQ(k_spawn_zone_unbound_color.b, k_no_team_hue.b);
}

}  // namespace
}  // namespace unbound
