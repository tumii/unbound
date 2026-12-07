/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/color_settings.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/color.hpp"

namespace unbound::shell {
namespace {

GameConfig parsed(std::string const& text) {
    std::vector<std::string> warnings;
    GameConfig const config = parseGameConfig(text, &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? std::string{} : warnings.front());
    return config;
}

TEST(ColorSettingsFromConfigTest, DefaultConfigGivesValueInitialisedSettingsButSideProjectiles) {
    ColorSettings expected{};
    expected.own.projectile.color = canonicalTeamColors(1).player;
    expected.enemy.projectile.color = canonicalTeamColors(2).player;
    EXPECT_EQ(colorSettingsFromConfig(GameConfig{}), expected);
}

TEST(ColorSettingsFromConfigTest, SchemeWordReachesTheSchemeField) {
    EXPECT_EQ(colorSettingsFromConfig(parsed("color_scheme = canonical\n")).scheme,
              ColorScheme::k_canonical);
    EXPECT_EQ(colorSettingsFromConfig(parsed("color_scheme = override\n")).scheme,
              ColorScheme::k_override);
    EXPECT_EQ(colorSettingsFromConfig(parsed("color_scheme = default\n")).scheme,
              ColorScheme::k_default);
}

TEST(ColorSettingsFromConfigTest, HandSetUnknownSchemeWordReadsAsDefault) {
    GameConfig config;
    config.color_scheme = "bogus";
    EXPECT_EQ(colorSettingsFromConfig(config).scheme, ColorScheme::k_default);
}

TEST(ColorSettingsFromConfigTest, EachOverrideKeyReachesItsField) {
    ColorSettings const s = colorSettingsFromConfig(
        parsed("color_own_team = #010203\ncolor_own_team_percent = 11\n"
               "color_own_player = #040506\ncolor_own_player_percent = 12\n"
               "color_own_effect = #070809\ncolor_own_effect_percent = 13\n"
               "color_own_projectile = #0A0B0C\ncolor_own_projectile_percent = 14\n"
               "color_enemy_team = #0D0E0F\ncolor_enemy_team_percent = 15\n"
               "color_enemy_player = #101112\ncolor_enemy_player_percent = 16\n"
               "color_enemy_effect = #131415\ncolor_enemy_effect_percent = 17\n"
               "color_enemy_projectile = #161718\ncolor_enemy_projectile_percent = 18\n"));
    EXPECT_EQ(s.own.team, (ColorOverride{Color{1, 2, 3, 255}, 11}));
    EXPECT_EQ(s.own.player, (ColorOverride{Color{4, 5, 6, 255}, 12}));
    EXPECT_EQ(s.own.effect, (ColorOverride{Color{7, 8, 9, 255}, 13}));
    EXPECT_EQ(s.own.projectile, (ColorOverride{Color{10, 11, 12, 255}, 14}));
    EXPECT_EQ(s.enemy.team, (ColorOverride{Color{13, 14, 15, 255}, 15}));
    EXPECT_EQ(s.enemy.player, (ColorOverride{Color{16, 17, 18, 255}, 16}));
    EXPECT_EQ(s.enemy.effect, (ColorOverride{Color{19, 20, 21, 255}, 17}));
    EXPECT_EQ(s.enemy.projectile, (ColorOverride{Color{22, 23, 24, 255}, 18}));
}

}  // namespace
}  // namespace unbound::shell
