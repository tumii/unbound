/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"

// MERC's flat faceted plates: which plates a suit wears, the ridge rule of its grid plates, the
// edged tube of its limbs and how far they reach. Pure, no suit-mesh internals; `buildSuitMeshes`
// (render/suit_mesh.hpp) seats them. Mesh convention as render/suit_mesh.hpp.
namespace unbound::render3d {

/// \brief Which plates a MERC suit wears.
struct MercArmour {
    bool forearms = false;
    bool shins = false;
    bool chest_plate = false;
    bool upper_arms = false;
    bool thighs = false;
    bool abdomen_plate = false;
    bool pelvis_plate = false;
    bool shoulder_plates = false;
    bool chest_shell = false;
    bool shoulder_shell = false;
    bool shin_shell = false;
    bool boot_shell = false;
    friend constexpr bool operator==(MercArmour const&, MercArmour const&) = default;
};

/// \brief The MERC plate sets in `SuitType` order.
inline constexpr std::array<MercArmour, 3> k_merc_armour{
    MercArmour{.forearms = true, .shins = true, .chest_plate = true},
    MercArmour{.forearms = true,
               .shins = true,
               .chest_plate = true,
               .upper_arms = true,
               .thighs = true,
               .abdomen_plate = true,
               .pelvis_plate = true,
               .shoulder_plates = true},
    MercArmour{.forearms = true,
               .shins = true,
               .chest_plate = true,
               .upper_arms = true,
               .thighs = true,
               .abdomen_plate = true,
               .pelvis_plate = true,
               .shoulder_plates = true,
               .chest_shell = true,
               .shoulder_shell = true,
               .shin_shell = true,
               .boot_shell = true},
};

/// \brief `suit`'s MERC plate set: light forearms, shins, chest plate; medium adds upper arms,
///   thighs, abdomen and pelvis plates and shoulder plates; heavy adds the four shells. Every flag
///   of a lighter suit is set on every heavier suit (static_asserted). Pure.
/// \pre `suit` valid.
/// \todo ISSUE 26-12-01-07 MERC heavy: the pack's white bars poke through the back plate
[[nodiscard]] constexpr MercArmour mercArmour(suit::SuitType suit) {
    return k_merc_armour[static_cast<std::size_t>(suit)];
}

/// \brief Whether `heavier` has every flag of `lighter`. Pure.
[[nodiscard]] constexpr bool mercArmourExtends(MercArmour const& heavier,
                                               MercArmour const& lighter) {
    auto const has = [](bool wide, bool narrow) { return wide || !narrow; };
    return has(heavier.forearms, lighter.forearms) && has(heavier.shins, lighter.shins) &&
           has(heavier.chest_plate, lighter.chest_plate) &&
           has(heavier.upper_arms, lighter.upper_arms) && has(heavier.thighs, lighter.thighs) &&
           has(heavier.abdomen_plate, lighter.abdomen_plate) &&
           has(heavier.pelvis_plate, lighter.pelvis_plate) &&
           has(heavier.shoulder_plates, lighter.shoulder_plates) &&
           has(heavier.chest_shell, lighter.chest_shell) &&
           has(heavier.shoulder_shell, lighter.shoulder_shell) &&
           has(heavier.shin_shell, lighter.shin_shell) &&
           has(heavier.boot_shell, lighter.boot_shell);
}
static_assert(mercArmourExtends(k_merc_armour[1], k_merc_armour[0]));
static_assert(mercArmourExtends(k_merc_armour[2], k_merc_armour[1]));

/// \brief How far an edged tube's ridge apex stands out, as a share of the round radius.
///   Engineering. The forearm's mounts sit on the hull ridge 45 degrees from the tube's ridge and
///   stay on the round part while the tangent half angle `acos(1 / (1 + e))` is under 40 degrees
///   (static_asserted).
inline constexpr float k_merc_edge_share = 0.25f;
static_assert(1.0f / (1.0f + k_merc_edge_share) > 0.766045f);

/// \brief A MERC grid plate's offset (mm) at one grid point by the ridge rule: `base + rise (1 -
///   |sigma| / sigma_max) + (with_ridge_row ? rise (1 - |y - y_ridge| / half_span) : 0)`. `sigma`
///   is the point's across share (0 on the ridge column), `y - y_ridge` its distance from the ridge
///   row, `half_span` the distance from the ridge row to the plate's edge on that point's side.
///   The result is linear in `|sigma|` and in `|y - y_ridge|` on each side of the ridges, so each
///   facet between a ridge and an edge is flat in offset. Without `with_ridge_row`, `y`, `y_ridge`
///   and `half_span` are not read. Pure.
/// \pre `rise >= 0`; `sigma_max > 0` and `|sigma| <= sigma_max`; with `with_ridge_row`, `half_span
///   > 0` and `|y - y_ridge| <= half_span`.
[[nodiscard]] constexpr float mercRidgeOffset(float base, float rise, float sigma, float sigma_max,
                                              float y, float y_ridge, float half_span,
                                              bool with_ridge_row) {
    float const across = sigma < 0.0f ? -sigma : sigma;
    float const offset = base + (rise * (1.0f - (across / sigma_max)));
    if (!with_ridge_row) return offset;
    float const down = y < y_ridge ? y_ridge - y : y - y_ridge;
    return offset + (rise * (1.0f - (down / half_span)));
}

/// \brief A conic tube with one sharp outward ridge (`buildEdgedTube`).
struct EdgedTubeShape {
    std::array<float, 3> start{};
    std::array<float, 3> end{};
    std::array<float, 3> edge{};  ///< unit, orthogonal to the segment: where the ridge points
    float radius = 0.0f;          ///< outer round radius at `start`
    float end_radius = 0.0f;      ///< outer round radius at `end`; 0: equal to `radius`
    float edge_share = k_merc_edge_share;
    float thickness = 0.0f;
    float arc = 1.0f;   ///< share of the circumference kept, (0, 1]; open side centred on -edge
    int segments = 24;  ///< round-part segments over the full circle
    MeshTone tone = MeshTone::k_primary;
    bool self_glow = false;  ///< every vertex's tone is `tone | k_tone_self_glow_bit`
};

/// \brief The tube of `shape`: a closed solid between an outer and an inner profile.
/// \pre `start != end`; `edge` unit and orthogonal to the segment; `radius > thickness > 0` (and
///   `end_radius' > thickness`, `end_radius'` = `end_radius` or `radius` when 0); `0 < edge_share`;
///   `0 < arc <= 1`, with `π arc > θ_e`; `segments >= 8`. Returns an empty mesh when `start ==
///   end`, `thickness <= 0`, a radius `<= thickness`, `edge_share <= 0`, `arc` outside (0, 1], `π
///   arc <= θ_e` (the kept arc would end on the tangent faces) or `segments < 8`; a non-unit or
///   non-orthogonal `edge` is unspecified.
/// \detail With `u` the unit segment direction, `L` its length, `r(x)` the outer round radius
///   linear in the along-coordinate `x ∈ [0, L]`, `e = edge_share`, `θ_e = acos(1 / (1 + e))` and
///   angles measured about the segment from `edge` toward `cross(u, edge)`: the outer surface at
///   `x` is the circle of radius `r(x)` for `|θ| >= θ_e` and the two segments from the apex `(1 +
///   e) r(x) edge` to the circle's points at `±θ_e` (tangent there) for `|θ| < θ_e`; the inner
///   surface the same with `r(x) - thickness`. Kept angles `|θ| <= π arc`; with `arc < 1` two flat
///   side faces join outer and inner at `θ = ±π arc`. Two flat end faces at `x = 0` and `x = L`.
///   Round samples run in equal steps from `θ_e` to `2π - θ_e` (`arc = 1`, one round part) or from
///   `±θ_e` to `±π arc` (`arc < 1`, two round parts), `max(1, round(segments * sweep / 2π))` steps
///   over a sweep, smooth (shared vertices along the round part, unit radial normals: the normals
///   do not lean with the cone); the tangent and side faces hard (own vertices, flat normals), the
///   end faces own vertices with the radial normal of the wall they close, so they light as the
///   wall and draw no bright line, the flat faces first, then the round parts' outer and inner
///   strips. Consequences: every outer vertex lies at distance `r(x)` from the axis (round part) or
///   on a tangent face, the two apex lines at exactly `(1 + e) r(x)` (1e-3 mm); every vertex within
///   `(1 + e) r(x)` of the axis and at along-coordinate in `[0, L]`; closed (every geometric edge
///   has two faces, up to shared positions), counter-clockwise seen from outside, positive volume;
///   mirror-symmetric in the plane through the segment and `edge`; all vertices `tone`, with
///   `self_glow` also `k_tone_self_glow_bit`; deterministic.
[[nodiscard]] EntityMeshData buildEdgedTube(EdgedTubeShape const& shape);

/// \brief How much further (mm) than the plates' own stack the planes of the chest and of the
///   abdomen and pelvis may stand off their part: flat facets span the part's curve. Bounds on
///   every shipped suit.
inline constexpr double k_merc_chest_stand_off_mm = 32.0;
inline constexpr double k_merc_lower_torso_stand_off_mm = 18.0;
/// \brief The same for the shoulder plate: its roof clears the upper-arm tube.
// ISSUE 26-11-02-01 The heavy's shoulder shell crosses the helmet line in a side view.
inline constexpr double k_merc_shoulder_stand_off_mm = 22.0;

/// \brief How far (mm) `suit`'s MERC armour of a part of `kind` may reach outside the part's
///   primitive solid: forearm `t + e (r_e + t)`; shin `t + e (R_a + t)` plus, with `shin_shell`,
///   `k_shell_gap + k_shell_layer_gap + 3 t`; upper arm and thigh `g_s + t + e (r_a + g_s + t)`
///   when set, else 0; chest `g_s + 3 t + k_merc_chest_stand_off_mm` plus, with `chest_shell`,
///   `k_shell_gap + t + 2 k_chest_shell_layer`; abdomen and pelvis `g_s + 3 t +
///   k_merc_lower_torso_stand_off_mm` when set, else 0; shoulder joint `g_s + 2 t +
///   k_merc_shoulder_stand_off_mm` when set, else 0, plus, with `shoulder_shell`, `k_shell_gap + 2
///   t`; 0 for every other kind, `k_head` and `k_foot` included: their armour is bounded by the
///   helmet and drawn-foot clauses of `buildSuitMeshes` (`t = armorLayout(suit).plate_thickness`,
///   `g_s = k_plate_seat_gap`, `e = k_merc_edge_share`, `r_e`, `R_a`, `r_a` the part's radius in
///   `suitCoreBody(suit)` at its near joint). Pure.
/// \pre `suit` valid.
[[nodiscard]] float mercArmourReachMm(suit::SuitType suit, BodyPartKind kind);

}  // namespace unbound::render3d
