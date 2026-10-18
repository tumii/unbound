#include "src/unbound/world/color_resolve.hpp"

#include <optional>

#include "src/unbound/world/team_palette.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

/// \brief `team_id`'s canonical triple, or `k_no_team_colors` for a team that is not numbered.
TeamColors canonOf(std::uint8_t team_id) {
    return canonicalTeamColors(team_id).value_or(k_no_team_colors);
}

/// \brief The override side `relation` picks from `settings`; nullopt for neutral.
std::optional<SideOverrides> sideFor(ColorSettings const& settings, ColorRelation relation) {
    switch (relation) {
        case ColorRelation::k_own:
            return settings.own;
        case ColorRelation::k_enemy:
            return settings.enemy;
        case ColorRelation::k_neutral:
        default:
            return std::nullopt;
    }
}

/// \brief `colors` with each role mixed by its override in `side`.
ResolvedColors applySide(ResolvedColors const& colors, SideOverrides const& side) {
    return ResolvedColors{mixPercent(colors.team, side.team.color, side.team.percent),
                          mixPercent(colors.player, side.player.color, side.player.percent),
                          mixPercent(colors.effect, side.effect.color, side.effect.percent)};
}

}  // namespace

ColorRelation colorRelation(ColorViewer viewer, std::uint64_t agent_id, std::uint8_t agent_team) {
    if (viewer.agent_id != 0 && viewer.agent_id == agent_id) return ColorRelation::k_own;
    if (isNumberedTeam(viewer.team_id)) {
        return agent_team == viewer.team_id ? ColorRelation::k_own : ColorRelation::k_enemy;
    }
    if (viewer.team_id == 0) {
        return agent_team == 0 ? ColorRelation::k_enemy : ColorRelation::k_neutral;
    }
    return ColorRelation::k_neutral;
}

ColorRelation teamRelation(ColorViewer viewer, std::uint8_t team_id) {
    if (!isNumberedTeam(viewer.team_id)) return ColorRelation::k_neutral;
    return team_id == viewer.team_id ? ColorRelation::k_own : ColorRelation::k_enemy;
}

ResolvedColors resolveAgentColors(ColorSettings const& settings, ColorViewer viewer,
                                  ColorIdentity const& who) {
    TeamColors const canon = canonOf(who.team_id);
    ResolvedColors resolved{canon.team, who.player.value_or(canon.player),
                            who.effect.value_or(canon.effect)};
    if (settings.scheme == ColorScheme::k_default) return resolved;
    if (isNumberedTeam(who.team_id)) {
        resolved.player =
            who.player ? mixPercent(canon.player, *who.player, k_canonical_own_player_percent)
                       : canon.player;
        resolved.effect = canon.effect;
    }
    if (settings.scheme == ColorScheme::k_canonical) return resolved;
    std::optional<SideOverrides> const side =
        sideFor(settings, colorRelation(viewer, who.agent_id, who.team_id));
    return side ? applySide(resolved, *side) : resolved;
}

ResolvedColors resolveTeamColors(ColorSettings const& settings, ColorViewer viewer,
                                 std::uint8_t team_id) {
    TeamColors const canon = canonOf(team_id);
    ResolvedColors const resolved{canon.team, canon.player, canon.effect};
    if (settings.scheme != ColorScheme::k_override) return resolved;
    std::optional<SideOverrides> const side = sideFor(settings, teamRelation(viewer, team_id));
    return side ? applySide(resolved, *side) : resolved;
}

Color resolveProjectileColor(ColorSettings const& settings, ColorViewer viewer,
                             std::uint64_t owner_agent, std::uint8_t owner_team,
                             Color weapon_color) {
    if (settings.scheme != ColorScheme::k_override) return weapon_color;
    std::optional<SideOverrides> const side =
        sideFor(settings, colorRelation(viewer, owner_agent, owner_team));
    return side ? mixPercent(weapon_color, side->projectile.color, side->projectile.percent)
                : weapon_color;
}

}  // namespace unbound
