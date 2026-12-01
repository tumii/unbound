/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/color_settings.hpp"

#include "unbound/common/color.hpp"

namespace unbound::shell {
namespace {

/// \brief One override from a config colour's three channels and its percent.
ColorOverride overrideOf(int r, int g, int b, int percent) {
    return ColorOverride{Color{static_cast<U8>(r), static_cast<U8>(g), static_cast<U8>(b), 255},
                         percent};
}

}  // namespace

ColorSettings colorSettingsFromConfig(GameConfig const& config) {
    GameConfig const& c = config;
    return ColorSettings{
        colorSchemeFromName(c.color_scheme).value_or(ColorScheme::k_default),
        SideOverrides{overrideOf(c.color_own_team_r, c.color_own_team_g, c.color_own_team_b,
                                 c.color_own_team_percent),
                      overrideOf(c.color_own_player_r, c.color_own_player_g, c.color_own_player_b,
                                 c.color_own_player_percent),
                      overrideOf(c.color_own_effect_r, c.color_own_effect_g, c.color_own_effect_b,
                                 c.color_own_effect_percent),
                      overrideOf(c.color_own_projectile_r, c.color_own_projectile_g,
                                 c.color_own_projectile_b, c.color_own_projectile_percent)},
        SideOverrides{overrideOf(c.color_enemy_team_r, c.color_enemy_team_g, c.color_enemy_team_b,
                                 c.color_enemy_team_percent),
                      overrideOf(c.color_enemy_player_r, c.color_enemy_player_g,
                                 c.color_enemy_player_b, c.color_enemy_player_percent),
                      overrideOf(c.color_enemy_effect_r, c.color_enemy_effect_g,
                                 c.color_enemy_effect_b, c.color_enemy_effect_percent),
                      overrideOf(c.color_enemy_projectile_r, c.color_enemy_projectile_g,
                                 c.color_enemy_projectile_b, c.color_enemy_projectile_percent)}};
}

}  // namespace unbound::shell
