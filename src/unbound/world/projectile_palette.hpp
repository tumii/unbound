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

/// \brief The raw `ProjectileKind` byte (physics/projectile_kind.hpp) that `projectileDisplayHue`
///   redirects to `payloadHue` instead of `projectileHue` -- the grenade kind, whose colour is its
///   payload's, not a fixed per-kind hue. Kept as a named constant (rather than a bare `3`) since
///   both `projectileHue`'s own switch and `projectileDisplayHue` must agree on it.
inline constexpr std::uint8_t k_grenade_kind_byte = 3;

/// \brief `kind`'s hue, indexed by the raw `ProjectileKind` byte (physics/projectile_kind.hpp:
///   0 test_ball, 1 chaingun_round, 2 disc, 3 grenade, 4 mortar, 5 rail_slug, 6 shuriken, 7 bolt,
///   8 bolt_ex). Any other byte falls back to test_ball's colour, the same fallback
///   `colorForProjectileKind` used before this split.
/// \detail THE palette: render/visuals.hpp's `colorForProjectileKind` (tracer/explosion colour)
///   and the browser watch view's JS colour table are both derived from this, never re-hardcoded.
///   Grenade (`k_grenade_kind_byte`) is returned here as a NEUTRAL placeholder only -- every real
///   draw site uses `projectileDisplayHue`, which redirects a grenade to `payloadHue` instead of
///   this row (PLAN-night2-color-redesign: "payload determines the grenade/mine color").
/// \detail Rail (`5`): bright yellow-green `{0.55, 1.0, 0.35}` (PLAN-night2-color-redesign,
///   developer "rail becomes distinguishbly brighter green than mortar") -- its relative luminance
///   (`0.2126*0.55 + 0.7152*1.0 + 0.0722*0.35` ~= 0.855) exceeds mortar's own (`0.25`/`0.8`/`0.35`
///   ~= 0.634) by well over the design's 0.1 margin, and the shift toward yellow (mortar stays
///   pure green) makes the two differ in hue as well as brightness.
[[nodiscard]] constexpr ProjectileHue projectileHue(std::uint8_t kind) {
    switch (kind) {
        case 1:
            return ProjectileHue{1.0f, 0.9f, 0.2f};  // chaingun_round, yellow tracer
        case 2:
            return ProjectileHue{0.2f, 0.4f, 1.0f};  // disc, blue
        case k_grenade_kind_byte:
            return ProjectileHue{1.0f, 0.55f, 0.1f};  // grenade placeholder, orange (see doc above)
        case 4:
            return ProjectileHue{0.25f, 0.8f, 0.35f};  // mortar, green
        case 5:
            return ProjectileHue{0.55f, 1.0f, 0.35f};  // rail_slug, bright yellow-green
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

/// \brief Number of rows in the payload palette below -- must match physics/grenade.hpp's
///   `k_grenade_payload_count` (checked there: physics depends on world, not the reverse), the
///   same mirrored static_assert pattern `projectile_kind.hpp` uses against `projectileHue`.
inline constexpr std::uint8_t k_payload_hue_count = 3;

/// \brief The colour that means "shock / overcharge" everywhere a shock effect is drawn: a
///   grenade/mine carrying the shock payload, the shock blast flash, the overcharged-suit
///   indicator and its HUD pulse, and (later) any shock weapon -- one literal, never a second one
///   (PLAN-night2-color-redesign, developer "shock weapons ... become cyan/electric blue").
inline constexpr ProjectileHue k_shock_hue{0.2f, 0.95f, 1.0f};

/// \brief The hue of a grenade or mine carrying `payload`, indexed by the raw `GrenadePayload`
///   byte (physics/grenade.hpp: 0 explosive, 1 kinetic, 2 shock). Any other byte (including a
///   corrupt wire value past `k_payload_hue_count`) falls back to row 0, explosive red.
/// \detail `1` (kinetic) is orange `{1.0, 0.55, 0.1}` -- the same literal `projectileHue`'s own
///   grenade placeholder row used, so a kinetic grenade/launcher round/thumper round reads exactly
///   as today's plain grenade did. `2` (shock) is `k_shock_hue`, never a second cyan literal.
[[nodiscard]] constexpr ProjectileHue payloadHue(std::uint8_t payload) {
    switch (payload) {
        case 1:
            return ProjectileHue{1.0f, 0.55f, 0.1f};  // kinetic, orange
        case 2:
            return k_shock_hue;  // shock, cyan
        default:
            return ProjectileHue{0.9f, 0.12f, 0.1f};  // explosive (and any other byte), red
    }
}

/// \brief The hue a projectile of `kind` carrying `payload` is drawn with: `payloadHue(payload)`
///   when `kind` is the grenade kind (`k_grenade_kind_byte`), else `projectileHue(kind)` --
///   `payload` is ignored for every non-grenade kind. The one entry point both renderers and the
///   HUD use for a projectile/mine/explosion body's colour (PLAN-night2-color-redesign): never call
///   `projectileHue` directly on a grenade any more.
[[nodiscard]] constexpr ProjectileHue projectileDisplayHue(std::uint8_t kind,
                                                           std::uint8_t payload) {
    if (kind == k_grenade_kind_byte) return payloadHue(payload);
    return projectileHue(kind);
}

}  // namespace unbound
