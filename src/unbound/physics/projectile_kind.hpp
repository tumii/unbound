#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "src/unbound/world/projectile_palette.hpp"

namespace unbound {

// DATA, not algorithm: the projectile taxonomy on its own, with no dependency
// on the step/collision functions that operate over it. Split out of
// projectile.hpp so neutral consumers -- events.hpp's FireEvent/ExplosionEvent,
// the wire (de)serializer, the render layer -- can name a ProjectileKind
// without pulling in (or cycling through) the physics algorithms. projectile.hpp
// includes this and adds the entity classes / step functions on top.

/// \brief The physical body a fired weapon becomes.
/// \detail Numbers sourced from "csvs/unbound - numbers - weapons.csv" where it gives one (muzzle
///   velocity), and otherwise an invented, clearly-flagged assumption. Named after the body, not
///   the weapon that fires it -- weapon.hpp's Chaingun/DiscLauncher/GrenadeLauncher reference
///   these, since multiple weapons can fire the same physical projectile.
enum class ProjectileKind {
    k_test_ball,
    k_chaingun_round,
    k_disc,
    k_grenade,
    k_mortar,
    /// PLAN-arm-alternatives: the railgun's slug -- a 5000 m/s, 100ms-lifetime, no-gravity/no-drag
    /// bullet (isSmall, projectile.hpp).
    k_rail_slug,
    /// PLAN-shuriken-launcher: a 500 km/h, no-gravity, non-bouncing, non-exploding disc -- flies
    /// exactly like `k_disc` but deals all of its damage on a direct hit, with no splash.
    k_shuriken,
    /// PLAN-impaler: the impaler's arrow -- a fast, arced, non-exploding bolt; all of its damage is
    /// on the direct hit, with no splash.
    k_bolt,
    /// PLAN-impaler: the ex-tip impaler's arrow -- the same flight as `k_bolt`, but explodes on
    /// impact with a small splash on top of its own (smaller) direct-hit damage.
    k_bolt_ex,
};

/// \brief Number of ProjectileKind values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_projectile_kind_count = 9;
static_assert(k_projectile_kind_count == k_projectile_hue_count,
              "world/projectile_palette.hpp's palette must cover every ProjectileKind");
static_assert(static_cast<std::uint8_t>(ProjectileKind::k_grenade) == k_grenade_kind_byte,
              "world/projectile_palette.hpp's k_grenade_kind_byte must equal "
              "ProjectileKind::k_grenade's own raw value");

/// \brief `k`'s lowercase snake_case token (`k_chaingun_round` -> "chaingun_round", `k_rail_slug`
///   -> "rail_slug"), one-to-one with the enumerator name; what a crosshair file's `kind:<token>`
///   selector spells (render/hud_layout.hpp).
/// \pre `k` is a valid ProjectileKind (`static_cast<std::size_t>(k) < k_projectile_kind_count`).
[[nodiscard]] constexpr std::string_view projectileKindToken(ProjectileKind k) {
    switch (k) {
        case ProjectileKind::k_test_ball:
            return "test_ball";
        case ProjectileKind::k_chaingun_round:
            return "chaingun_round";
        case ProjectileKind::k_disc:
            return "disc";
        case ProjectileKind::k_grenade:
            return "grenade";
        case ProjectileKind::k_mortar:
            return "mortar";
        case ProjectileKind::k_rail_slug:
            return "rail_slug";
        case ProjectileKind::k_shuriken:
            return "shuriken";
        case ProjectileKind::k_bolt:
            return "bolt";
        case ProjectileKind::k_bolt_ex:
            return "bolt_ex";
    }
    return "test_ball";
}

/// \brief `k`'s player-facing display name -- what a kill line (ui/event_log.hpp's
///   killWeaponName) or any other player-visible text names the weapon by.
/// \pre `k` is a valid ProjectileKind.
[[nodiscard]] constexpr std::string_view projectileKindName(ProjectileKind k) {
    switch (k) {
        case ProjectileKind::k_test_ball:
            return "ball";
        case ProjectileKind::k_chaingun_round:
            return "chaingun";
        case ProjectileKind::k_disc:
            return "disc";
        case ProjectileKind::k_grenade:
            return "grenade";
        case ProjectileKind::k_mortar:
            return "mortar";
        case ProjectileKind::k_rail_slug:
            return "rail slug";
        case ProjectileKind::k_shuriken:
            return "shuriken";
        case ProjectileKind::k_bolt:
            return "impaler";
        case ProjectileKind::k_bolt_ex:
            return "ex-tip impaler";
    }
    return "ball";
}

/// \brief The inverse of projectileKindToken: the kind whose token equals `token` exactly
///   (case-sensitive, no trimming), std::nullopt for any other string (including "").
[[nodiscard]] constexpr std::optional<ProjectileKind> projectileKindFromToken(
    std::string_view token) {
    for (std::size_t i = 0; i < k_projectile_kind_count; ++i) {
        auto const kind = static_cast<ProjectileKind>(i);
        if (projectileKindToken(kind) == token) return kind;
    }
    return std::nullopt;
}

}  // namespace unbound
