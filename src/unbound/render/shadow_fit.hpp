/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// Where a map's sun shadow map lies and how a fragment reads it: which maps cast a shadow, the
// one matrix that lays the map over a map's geometry for its sun, the texel size, the bias and
// the lit test, and the environment switch. Pure; no GPU object.

#include <array>
#include <cstdint>

#include "src/unbound/world/map_data.hpp"

namespace unbound::render {

/// \brief The environment variable that switches sun shadows off.
inline constexpr char const* k_no_sun_shadows_env = "UNBOUND_NO_SUN_SHADOWS";

/// \brief The lowest sun elevation that casts a shadow (5 degrees, in radians).
inline constexpr double k_shadow_min_elevation_rad = 0.0872664625997165;

/// \brief The world size (mm) a shadow texel aims for.
inline constexpr float k_shadow_target_texel_mm = 250.0f;

/// \brief The shadow map sizes (texels per side), smallest first.
inline constexpr std::array<std::uint32_t, 3> k_shadow_sizes = {1024, 2048, 4096};

/// \brief The height (mm) added below and above the geometry's bounds in the depth range.
inline constexpr float k_shadow_height_margin_mm = 1000.0f;

/// \brief The border texels left empty on each side of the map.
inline constexpr std::uint32_t k_shadow_edge_texels = 2;

/// \brief The constant part of the bias (mm of height).
inline constexpr float k_shadow_bias_base_mm = 30.0f;

/// \brief The slope part of the bias, in texels of the sheared map.
inline constexpr float k_shadow_bias_texels = 1.5f;

/// \brief The lowest facing value (dot of normal and light direction) the slope term divides by.
inline constexpr float k_shadow_min_facing = 0.1f;

/// \brief Whether the value of `k_no_sun_shadows_env` switches sun shadows off: false for a null
///   pointer, the empty string and exactly "0"; true for every other string. Pure, constexpr.
/// \param value The variable's value as returned by `std::getenv`, or null when unset.
[[nodiscard]] constexpr bool sunShadowsDisabled(char const* value) {
    if (value == nullptr || value[0] == '\0') {
        return false;
    }
    return !(value[0] == '0' && value[1] == '\0');
}

/// \brief Whether `map`'s light casts shadows in a frame; `overview` is the map-select camera.
/// \detail True iff `overview` is false, `map.sky_color` is empty and `map.skybox.sun` has a value
///   with `diameter_rad > 0`, `intensity > 0` and `elevation_rad >= k_shadow_min_elevation_rad`.
///   Independent of `map.skybox.face_size` and `map.skybox.stars`. Pure.
[[nodiscard]] bool castsSunShadow(GameMap const& map, bool overview);

/// \brief An axis-aligned box in world millimetres.
struct ShadowBounds {
    std::array<float, 3> min{};
    std::array<float, 3> max{};
};

/// \brief The smallest box holding both; a box with `min[i] > max[i]` on any axis counts as
///   empty and the other is returned (two empty boxes give an empty box). Pure.
[[nodiscard]] ShadowBounds unionBounds(ShadowBounds const& a, ShadowBounds const& b);

/// \brief A map's shadow map: `matrix` (column-major, world mm (x, y, z, 1) to clip) and its size.
/// \detail `size` is texels per side; `texel_mm` the world x and y size of one texel;
///   `height_range_mm` the world height that clip depth 0..1 spans.
struct ShadowFit {
    std::array<float, 16> matrix{};
    std::uint32_t size = 0;
    float texel_mm = 0.0f;
    float height_range_mm = 0.0f;
};

/// \brief The shadow map for geometry inside `bounds` lit from `direction`.
/// \pre `bounds` not empty; `direction` unit with `direction[2] >=
/// sin(k_shadow_min_elevation_rad)`.
/// \detail With `k = direction.xy / direction.z`, `z0 = bounds.min.z - k_shadow_height_margin_mm`,
///   `R = bounds.max.z - bounds.min.z + 2 * k_shadow_height_margin_mm` (`height_range_mm`): a point
///   `p` has ground point `s = p.xy - k * (p.z - z0)`. Over the box, `s` spans a rectangle; `side`
///   is its longer extent. `size` is the first of `k_shadow_sizes` with `side / (size - 2 *
///   k_shadow_edge_texels) <= k_shadow_target_texel_mm`, else the last; `texel_mm = side / (size -
///   2 * k_shadow_edge_texels)`. The matrix maps `s` minus the rectangle's centre, divided by
///   `texel_mm * size / 2`, to clip x and y, `(p.z - z0) / R` to clip z, and w to 1. So every
///   point of the box lands with clip x, y in (-1, 1) and z in (0, 1); two points on one line
///   along `direction` get the same x and y, the one nearer the light the larger z; a horizontal
///   step of `texel_mm` moves x or y by `2 / size`. Pure.
[[nodiscard]] ShadowFit shadowFit(ShadowBounds const& bounds,
                                  std::array<float, 3> const& direction);

/// \brief A point's place in the shadow map: texture coordinate `uv` (origin top-left) and depth.
struct ShadowCoord {
    std::array<float, 2> uv{};
    float depth = 0.0f;
};

/// \brief Where `point_mm` reads `fit`'s map: with `c = fit.matrix * (point, 1)`, `uv = (0.5 +
///   0.5 c.x, 0.5 - 0.5 c.y)` and `depth = c.z`. Pure.
[[nodiscard]] ShadowCoord shadowCoord(ShadowFit const& fit, std::array<float, 3> const& point_mm);

/// \brief How much height (mm) a fragment's depth is raised before the comparison, so a lit
///   surface does not shadow itself: `k_shadow_bias_base_mm + k_shadow_bias_texels * fit.texel_mm
///   * |normal.xy| * direction.z / max(dot(normal, direction), k_shadow_min_facing)`.
/// \pre `normal` and `direction` unit; `dot(normal, direction) > 0`.
/// \detail The second term is the height a plane with that normal rises over one texel of the
///   sheared map, times `k_shadow_bias_texels`. So a horizontal surface gets the base alone and
///   the bias grows as the surface turns edge-on to the light, up to the cap. Pure.
[[nodiscard]] float shadowBiasMm(ShadowFit const& fit, std::array<float, 3> const& normal,
                                 std::array<float, 3> const& direction);

/// \brief Whether a fragment is lit against one stored depth: `depth + bias_mm /
///   fit.height_range_mm >= stored_depth`. The shaders' comparison (`GREATER_OR_EQUAL`), stated
///   for one texel. Pure.
[[nodiscard]] bool shadowLit(ShadowFit const& fit, float depth, float bias_mm, float stored_depth);

/// \brief The shadow part of the terrain and structure shaders' `FragParams`, std140-trivial
///   (five vec4, 80 bytes): `matrix` (a mat4) and `params` (x: 1 / size, y: texel_mm, z:
///   height_range_mm, w: 1 when shadows are on, 0 when off).
struct ShadowFragUniforms {
    float matrix[16];
    float params[4];
};
static_assert(sizeof(ShadowFragUniforms) == 80);

/// \brief `fit` as the block, shadows on.
[[nodiscard]] ShadowFragUniforms packShadow(ShadowFit const& fit);

/// \brief The block that switches shadows off: an identity matrix and `params` (1, 0, 1, 0).
[[nodiscard]] ShadowFragUniforms noShadow();

}  // namespace unbound::render
