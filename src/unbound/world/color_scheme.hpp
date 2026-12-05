/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "unbound/common/color.hpp"

namespace unbound {

/// \brief How roles resolve for this viewer: own colours, team canon, or canon plus mixins.
enum class ColorScheme : std::uint8_t { k_default, k_canonical, k_override };

/// \brief `name` ("default" | "canonical" | "override") as a scheme; nullopt for anything else
///   (case-sensitive).
[[nodiscard]] constexpr std::optional<ColorScheme> colorSchemeFromName(std::string_view name) {
    if (name == "default") return ColorScheme::k_default;
    if (name == "canonical") return ColorScheme::k_canonical;
    if (name == "override") return ColorScheme::k_override;
    return std::nullopt;
}

/// \brief The config word of `scheme`; `colorSchemeFromName(colorSchemeName(s)) == s` for all.
[[nodiscard]] constexpr std::string_view colorSchemeName(ColorScheme scheme) {
    switch (scheme) {
        case ColorScheme::k_canonical:
            return "canonical";
        case ColorScheme::k_override:
            return "override";
        case ColorScheme::k_default:
        default:
            return "default";
    }
}

/// \brief One override: mix `percent` % of `color` into the resolved role (0 = no change).
struct ColorOverride {
    Color color{255, 255, 255, 255};  ///< the mixin colour
    int percent = 0;                  ///< share of `color`, clamped to [0, 100] where applied
    friend bool operator==(ColorOverride const&, ColorOverride const&) = default;
};

/// \brief The overrides of one side (own or enemy).
struct SideOverrides {
    ColorOverride team;        ///< mixed into the team role
    ColorOverride player;      ///< mixed into the player role
    ColorOverride effect;      ///< mixed into the effect role
    ColorOverride projectile;  ///< mixed into a round's weapon colour
    friend bool operator==(SideOverrides const&, SideOverrides const&) = default;
};

/// \brief The local colour settings; value-initialised = `k_default`, every override 0 %.
struct ColorSettings {
    ColorScheme scheme = ColorScheme::k_default;  ///< how roles resolve
    SideOverrides own;                            ///< mixins for the viewer's own side
    SideOverrides enemy;                          ///< mixins for the enemy side
    friend bool operator==(ColorSettings const&, ColorSettings const&) = default;
};

/// \brief Who is looking: the local agent id and its team (0, numbered, or the spectator
///   sentinel).
struct ColorViewer {
    /// the local agent's id, nullopt when the local player has no agent (a joining client before
    /// its first spawn, a replay, the scene viewer); 0 is a real id (the local-play and
    /// listen-host ego)
    std::optional<std::uint64_t> agent_id;
    std::uint8_t team_id = 0;  ///< the local team
    friend bool operator==(ColorViewer const&, ColorViewer const&) = default;
};

/// \brief Whose colours are resolved: agent id, team, and the agent's configured player/effect
///   colours (nullopt for an agent without configured colours: a bot).
struct ColorIdentity {
    std::uint64_t agent_id = 0;   ///< the agent; any value, 0 is the local-play ego
    std::uint8_t team_id = 0;     ///< its team
    std::optional<Color> player;  ///< configured player colour, nullopt for a bot
    std::optional<Color> effect;  ///< configured effect colour, nullopt for a bot
};

/// \brief A viewer's relation to an agent or team: own side, enemy side, or neither.
enum class ColorRelation : std::uint8_t { k_own, k_enemy, k_neutral };

/// \brief The three resolved roles of one agent or team.
struct ResolvedColors {
    Color team;    ///< armour, deployables, HUD backgrounds
    Color player;  ///< emissives, lasers, names
    Color effect;  ///< thrusters, shields, flag, outlines, team marks
    friend bool operator==(ResolvedColors const&, ResolvedColors const&) = default;
};

}  // namespace unbound
