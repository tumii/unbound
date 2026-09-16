#pragma once

#include <cstdint>

// The one projectile-body palette, SDL-free so the dedicated server and the
// browser panel can name the same colours the renderers draw without linking
// SDL. render/visuals.hpp's colorForProjectileKind derives from this, and
// serve/config_server.cpp's browser watch view builds its JS colour table
// from it -- never a second, hand-duplicated table.

namespace unbound {

/// \brief One projectile body's colour as linear RGB in [0, 1].
struct ProjectileHue {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    friend bool operator==(ProjectileHue const&, ProjectileHue const&) = default;
};

/// \brief Number of rows in the palette below -- must match physics/projectile_kind.hpp's
///   `k_projectile_kind_count` (checked there: physics depends on world, not the reverse).
inline constexpr std::uint8_t k_projectile_hue_count = 9;

/// \brief `kind`'s hue, indexed by the raw `ProjectileKind` byte (physics/projectile_kind.hpp:
///   0 test_ball, 1 chaingun_round, 2 disc, 3 grenade, 4 mortar, 5 rail_slug, 6 shuriken, 7 bolt,
///   8 bolt_ex). Any other byte falls back to test_ball's colour, the same fallback
///   `colorForProjectileKind` used before this split.
/// \detail THE palette: render/visuals.hpp's `colorForProjectileKind` (tracer/explosion colour)
///   and the browser watch view's JS colour table are both derived from this, never re-hardcoded.
[[nodiscard]] constexpr ProjectileHue projectileHue(std::uint8_t kind) {
    switch (kind) {
        case 1:
            return ProjectileHue{1.0f, 0.9f, 0.2f};  // chaingun_round, yellow tracer
        case 2:
            return ProjectileHue{0.2f, 0.4f, 1.0f};  // disc, blue
        case 3:
            return ProjectileHue{1.0f, 0.55f, 0.1f};  // grenade, orange
        case 4:
            return ProjectileHue{0.25f, 0.8f, 0.35f};  // mortar, green
        case 5:
            return ProjectileHue{0.2f, 0.95f, 1.0f};  // rail_slug, cyan (draft "cyan")
        case 6:
            // shuriken, white-blue (draft "very bright blue, almost white").
            return ProjectileHue{0.85f, 0.95f, 1.0f};
        case 7:
            // bolt (PLAN-impaler), white-red (draft "white-red for direct-hit variant").
            return ProjectileHue{1.0f, 0.85f, 0.85f};
        case 8:
            // bolt_ex (PLAN-impaler), red (draft "use red for ex-tip").
            return ProjectileHue{0.9f, 0.1f, 0.1f};
        default:
            return ProjectileHue{0.85f, 0.15f, 0.15f};  // test_ball / fallback, original red
    }
}

}  // namespace unbound
