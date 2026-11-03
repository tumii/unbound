#pragma once

#include <array>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"

// Each faction's flag model: the pole, the T-bar and the faction marks as one rigid mesh in the
// flag's frame, and the skin and glow it is drawn with. The cloth is drawn apart. Pure.
namespace unbound::render3d {

/// \brief Points around every round tube of a flag mesh (the CORE pole and arms, the DEEP rod,
///   sleeves and rings).
inline constexpr int k_flag_mesh_segments = 16;

/// \brief Side (mm) of the square section of a MERC flag's glowing edge strips.
inline constexpr float k_merc_flag_edge_mm = 6.0f;
/// \brief Radius (mm) of the ball on top of a MERC flag's T.
inline constexpr float k_merc_flag_ball_radius_mm = 90.0f;
/// \brief Latitude rings of the MERC flag's faceted ball.
inline constexpr int k_merc_flag_ball_rings = 8;

/// \brief Radius (mm) of the bend by which each CORE flag arm turns from the pole into the bar.
inline constexpr float k_core_flag_bend_radius_mm = 60.0f;
/// \brief Radius (mm) of each of a CORE flag's two arms: half the pole's radius.
inline constexpr float k_core_flag_arm_radius_mm =
    static_cast<float>(toMillimetersF64(k_flag_pole_radius_mm)) / 2.0f;
/// \brief Gap (mm) between a CORE flag's two arms where they leave the pole.
inline constexpr float k_core_flag_split_gap_mm = 4.0f;
/// \brief Steps along which a CORE flag arm's quarter-circle bend is sampled.
inline constexpr int k_core_flag_bend_steps = 8;
/// \brief Radius (mm) of a CORE flag's glowing stripes.
inline constexpr float k_core_flag_stripe_radius_mm = 4.0f;
/// \brief Glowing stripes along a CORE flag's pole.
inline constexpr int k_core_flag_pole_stripes = 6;
/// \brief Glowing stripes along each CORE flag arm.
inline constexpr int k_core_flag_arm_stripes = 3;

/// \brief Radii (mm) of a DEEP flag bar arm's two telescoping sleeves, inner then outer.
inline constexpr std::array<float, 2> k_deep_flag_sleeve_radius_mm{36.0f, 28.0f};
/// \brief How far (mm) a DEEP flag's glowing rings stand proud of their sleeve.
inline constexpr float k_deep_flag_ring_proud_mm = 4.0f;
/// \brief Length (mm) of a DEEP flag's glowing rings along the bar.
inline constexpr float k_deep_flag_ring_length_mm = 20.0f;
/// \brief Half span (mm) along the bar of a DEEP flag's chevron plates.
inline constexpr float k_deep_flag_chevron_half_span_mm = 130.0f;
/// \brief Height (mm) of a DEEP flag chevron's band, from its top edge to its bottom edge.
inline constexpr float k_deep_flag_chevron_band_mm = 70.0f;
/// \brief Gap (mm) between the pole's surface and a DEEP flag chevron plate's inner face.
inline constexpr float k_deep_flag_chevron_standoff_mm = 20.0f;
/// \brief Thickness (mm) of a DEEP flag's chevron plates.
inline constexpr float k_deep_flag_chevron_thickness_mm = 12.0f;

/// \brief The pole, the T-bar and the faction marks of a flag drawn as `faction`, as one rigid mesh
///   in the flag frame: mm, x along the T-bar, y up the pole from the pole base (y = 0), z along
///   the patch normal; the bar's centre line is y = k_flag_pole_height_mm, z = 0, |x| <=
///   k_flag_tbar_width_mm / 2. The cloth is not part of it. Every vertex lies within |x| <=
///   k_flag_tbar_width_mm / 2 + 10, -10 <= y <= k_flag_pole_height_mm + 100, |z| <= 100. The pole
///   reaches its base (some vertex with y <= 1 within k_flag_pole_radius_mm + 10 of the y axis) and
///   the bar both tips (some vertex with x >= W/2 - 1 and some with x <= -(W/2 - 1), each within
///   2 k_flag_pole_radius_mm of the bar's centre line). Every faction has emissive
///   (`MeshTone::k_emissive`) vertices.
/// \detail By faction (H = k_flag_pole_height_mm, W = k_flag_tbar_width_mm):
///   - `k_merc`: hard-edged throughout (every triangle's three vertices carry that triangle's flat
///     normal). Tones `k_primary` and `k_emissive` only, no mail bit. The pole and bar are
///     hexagonal prisms of circumradius k_flag_pole_radius_mm; at mid-pole (y in [H/4, 3H/4]) the
///     emissive vertices lie within k_merc_flag_edge_mm of the six edge lines at angles 30° + k·60°
///     around +y (from +x toward +z). A ball of radius k_merc_flag_ball_radius_mm is centred on
///     (0, H, 0): some vertex lies at y >= H + 0.9 k_merc_flag_ball_radius_mm.
///   - `k_core`: every non-emissive vertex has tone `mailTone(k_primary, MeshAxis::k_pos_y)` and a
///     baked skin ring (`bakeSkinRing`: the pole about +y, each arm about +x). The pole ends at
///     y = H - k_core_flag_bend_radius_mm; two arms of radius k_core_flag_arm_radius_mm leave its
///     top side by side and bend out into the bar, with a gap between them: no vertex with |x| <
///     k_core_flag_split_gap_mm / 2 lies above y = H - k_core_flag_bend_radius_mm + 1. At mid-pole
///     the emissive vertices fall into exactly 6 angular groups around +y centred on 30° + k·60°
///     (each within 10°); on each arm's straight part (|x| in [W/4 - 50, W/4 + 50]) into exactly 3
///     groups around the arm's axis centred on 90°, 210° and 330° from +z toward +y.
///   - `k_deep`: tones `k_primary` and `k_emissive` only, no mail bit. The pole is a round rod of
///     radius k_flag_pole_radius_mm to y = H. Emissive rings sit on each bar arm at |x| = W/4 and
///     at its tip. A chevron plate covers the joint in front and behind: vertices exist with z >=
///     k_flag_pole_radius_mm + k_deep_flag_chevron_standoff_mm and with z <= -(that), all of them
///     within |x| <= k_deep_flag_chevron_half_span_mm and H - 150 <= y <= H + 70; every emissive
///     vertex with |z| > k_flag_pole_radius_mm + k_deep_flag_chevron_standoff_mm / 2 has a normal
///     whose z points toward the pole (sign(normal.z) == -sign(z)): the plates glow inward.
///   Deterministic: the same faction gives the same mesh. Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] EntityMeshData buildFlagMesh(render::Faction faction);

/// \brief The skin pattern a flag of `faction` is drawn with: `SkinPattern::k_rough_skin` for
///   `k_core`, `SkinPattern::k_none` for `k_merc` and `k_deep`. Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] constexpr SkinPattern flagSkinPattern(render::Faction faction) {
    switch (faction) {
        case render::Faction::k_merc:
        case render::Faction::k_deep:
            return SkinPattern::k_none;
        case render::Faction::k_core:
            return SkinPattern::k_rough_skin;
    }
    return SkinPattern::k_none;
}

/// \brief The emissive glow a flag of `faction` is drawn with, its suit counterpart's:
///   `k_glow_peak_suit_seam` for `k_merc` (the hex seams), `k_glow_peak_tentacle_stripe` for
///   `k_core` (the tentacle stripes), `k_glow_peak_telescope_ring` for `k_deep` (the antenna
///   rings). Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] constexpr float flagMarkGlow(render::Faction faction) {
    switch (faction) {
        case render::Faction::k_merc:
            return render::k_glow_peak_suit_seam;
        case render::Faction::k_core:
            return render::k_glow_peak_tentacle_stripe;
        case render::Faction::k_deep:
            return render::k_glow_peak_telescope_ring;
    }
    return 0.0f;
}

}  // namespace unbound::render3d
