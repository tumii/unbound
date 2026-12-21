/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

// The vertex every entity-shader draw reads (shaders/entity.vert, locations 0..5) and the
// standalone mesh built from it. Data leaf, no deps: the suit mesh builders produce it,
// `EntityRenderer` and `SpawnZoneRenderer` upload it.
namespace unbound::render3d {

/// \brief Which palette entry a mesh vertex takes its colour from.
enum class MeshTone : std::uint32_t {
    k_primary = 0,
    k_secondary = 1,
    k_undersuit = 2,
    k_emissive = 3,
    /// The emissive palette entry at the dim ember level (`k_tone_ember_bit`).
    k_ember = 3u | 0x80u
};

/// \brief A signed model axis: the direction the scale mail's rows run along (`mailTone`).
enum class MeshAxis : std::uint32_t { k_pos_x, k_neg_x, k_pos_y, k_neg_y, k_pos_z, k_neg_z };

/// \brief The mask of a tone's palette index (bits 0-1, a `MeshTone`). Bit 2 is the mail flag
///   (`k_tone_mail_bit`), bits 3-5 the mail's `MeshAxis` (`k_tone_mail_axis_shift`), bit 6 the
///   self-glow (`k_tone_self_glow_bit`), bit 7 the ember (`k_tone_ember_bit`), bits 8-15 the blend
///   weight (`k_tone_blend_shift`), bit 16 the blend side (`k_tone_blend_left_bit`); every other
///   bit is zero.
inline constexpr std::uint32_t k_tone_palette_mask = 0x3u;
/// \brief The tone bit that marks a scale-mail vertex.
inline constexpr std::uint32_t k_tone_mail_bit = 0x4u;
/// \brief The shift of a mail tone's `MeshAxis` (bits 3-5).
inline constexpr std::uint32_t k_tone_mail_axis_shift = 3u;
/// \brief The mask of a mail tone's `MeshAxis` once shifted down.
inline constexpr std::uint32_t k_tone_mail_axis_mask = 0x7u;
/// \brief The tone bit that makes a vertex glow faintly in its own palette colour: the entity
///   shader adds `hue(palette[tone]) * emissive_glow * k_tone_self_glow_weight` to such a
///   fragment's emissive term. Independent of the palette index and the mail bits.
inline constexpr std::uint32_t k_tone_self_glow_bit = 0x40u;
/// \brief The share of a draw's emissive glow a self-glow vertex adds (mirrored in
///   shaders/entity.frag). Engineering, tuned in playtest.
inline constexpr float k_tone_self_glow_weight = 0.1f;

/// \brief The tone bit that dims a vertex to an ember: the entity shader multiplies its palette
///   colour and its emissive term by `k_tone_ember_weight`, so it keeps the hue, well below the
///   full glow and above a dark plate.
inline constexpr std::uint32_t k_tone_ember_bit = 0x80u;
/// \brief The share of colour and glow an ember vertex keeps (mirrored in shaders/entity.frag).
///   Engineering, tuned in playtest.
inline constexpr float k_tone_ember_weight = 0.2f;

/// \brief The tone of a mail vertex of palette `palette` whose rows run along `along`:
///   `palette | k_tone_mail_bit | (along << k_tone_mail_axis_shift)`. Pure.
[[nodiscard]] constexpr std::uint32_t mailTone(MeshTone palette, MeshAxis along) {
    return static_cast<std::uint32_t>(palette) | k_tone_mail_bit |
           (static_cast<std::uint32_t>(along) << k_tone_mail_axis_shift);
}

/// \brief The palette index of `tone`: `tone & k_tone_palette_mask`. Pure.
[[nodiscard]] constexpr MeshTone paletteToneOf(std::uint32_t tone) {
    return static_cast<MeshTone>(tone & k_tone_palette_mask);
}

/// \brief The mail axis of `tone`, or nothing when its mail bit is clear. Pure.
/// \pre bits 3-5 of a mail tone hold a `MeshAxis` value (0..5); others are unspecified.
[[nodiscard]] constexpr std::optional<MeshAxis> mailAxisOf(std::uint32_t tone) {
    if ((tone & k_tone_mail_bit) == 0u) {
        return std::nullopt;
    }
    return static_cast<MeshAxis>((tone >> k_tone_mail_axis_shift) & k_tone_mail_axis_mask);
}

/// \brief The shift of a tone's blend weight byte (bits 8-15): `round(255 w)` of the weight `w`
///   in [0, 1] with which the vertex follows its draw's carry frame (`EntityRenderer::
///   addBlendedRigidMesh`); 0 on every vertex of every draw that is not blended.
inline constexpr std::uint32_t k_tone_blend_shift = 8u;
/// \brief The mask of the blend weight byte once shifted down.
inline constexpr std::uint32_t k_tone_blend_mask = 0xFFu;
/// \brief The tone bit that makes a weighted vertex follow the left carry frame; clear: the right.
///   Set only together with a non-zero weight byte.
inline constexpr std::uint32_t k_tone_blend_left_bit = 0x10000u;

/// \brief `tone` with bits 8-16 replaced: weight byte `q = round(255 clamp(weight, 0, 1))` and
///   `k_tone_blend_left_bit` set exactly when `left` and `q > 0`. Every other bit of `tone` is
///   kept. Pure.
/// \pre `weight` finite.
/// \detail So `blendTone(t, 0.0, l) == (t & ~0x1FF00u)` for either `l`, and a weight below
///   `0.5 / 255` gives the same. `blendWeightOf(blendTone(t, w, l))` is within `0.5 / 255` of
///   `clamp(w, 0, 1)`.
[[nodiscard]] constexpr std::uint32_t blendTone(std::uint32_t tone, double weight, bool left) {
    double const clamped = weight < 0.0 ? 0.0 : (weight > 1.0 ? 1.0 : weight);
    auto const q = static_cast<std::uint32_t>(clamped * 255.0 + 0.5);
    std::uint32_t const kept =
        tone & ~((k_tone_blend_mask << k_tone_blend_shift) | k_tone_blend_left_bit);
    if (q == 0u) {
        return kept;
    }
    return kept | (q << k_tone_blend_shift) | (left ? k_tone_blend_left_bit : 0u);
}

/// \brief The blend weight of `tone`: its weight byte divided by 255, in [0, 1]. Pure.
[[nodiscard]] constexpr double blendWeightOf(std::uint32_t tone) {
    return static_cast<double>((tone >> k_tone_blend_shift) & k_tone_blend_mask) / 255.0;
}

/// \brief Whether `tone` follows the left carry frame (`k_tone_blend_left_bit` set). Pure.
[[nodiscard]] constexpr bool blendLeftOf(std::uint32_t tone) {
    return (tone & k_tone_blend_left_bit) != 0u;
}

/// \brief The unit vector of `axis` in model axes `(x, y, z)`. Pure.
[[nodiscard]] constexpr std::array<float, 3> meshAxisVector(MeshAxis axis) {
    switch (axis) {
        case MeshAxis::k_pos_x:
            return {1.0f, 0.0f, 0.0f};
        case MeshAxis::k_neg_x:
            return {-1.0f, 0.0f, 0.0f};
        case MeshAxis::k_pos_y:
            return {0.0f, 1.0f, 0.0f};
        case MeshAxis::k_neg_y:
            return {0.0f, -1.0f, 0.0f};
        case MeshAxis::k_pos_z:
            return {0.0f, 0.0f, 1.0f};
        case MeshAxis::k_neg_z:
            return {0.0f, 0.0f, -1.0f};
    }
    return {0.0f, 0.0f, 0.0f};
}

/// \brief One entity mesh vertex: position (mm, model space), unit normal, tone (palette index
///   and mail bits, `mailTone`), and the skin ring (`bakeSkinRing`): `skin_ring` the unit vector
///   `(cos phi, sin phi)` of the vertex's angle `phi` around its part, proportional to the
///   distance walked along the part's surface, and `skin_girth_mm` the part's girth; zero on every
///   vertex no ring was baked for; `skin_t_mm` the vertex's place along its part's axis, zero on
///   the same vertices, continued across the parts of the torso and of a leg (`buildSuitMeshes`;
///   the arms are not joined). A vertex mapped flat (`planeSkinVertex`, render/skin_plane.hpp)
///   carries a plane instead of a ring: `skin_girth_mm` the plane's period, `phi` and `skin_t_mm`
///   its two plane coordinates. On a dome shell (`buildDomeShell`) `skin_t_mm` is not millimetres
///   but the dimensionless `ring / rings`, 1 on the rim. 44 bytes, no padding (static_asserted).
struct EntityVertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::uint32_t tone = 0;
    std::array<float, 2> skin_ring{};
    float skin_girth_mm = 0.0f;
    float skin_t_mm = 0.0f;
};
static_assert(sizeof(EntityVertex) == 44);

/// \brief A standalone entity mesh: triangle-list indices (3 per triangle, into `vertices`),
///   counter-clockwise seen from outside.
struct EntityMeshData {
    std::vector<EntityVertex> vertices;
    std::vector<std::uint32_t> indices;
};

}  // namespace unbound::render3d
