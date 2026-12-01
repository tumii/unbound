/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "src/unbound/render/entity_shader_uniforms.hpp"

// The written definition of the entity shader's lighting: what shaders/entity.frag computes per
// fragment before its emissive term, stated in C++ so it can be tested and read in one place. Pure,
// no SDL, no GPU.
namespace unbound::render3d {

/// \brief The soft cap's factor on a lit colour whose peak channel is `peak`:
///   `(1 + peak / white^2) / (1 + peak)`.
/// \pre `peak >= 0`; `white > 0`.
/// \detail For every `white > 0`: 1 at `peak == 0`; `peak * softCapScale(peak, white)` is
///   strictly increasing in `peak` and exactly 1 at `peak == white`. For `white > 1` also: strictly
///   decreasing in `peak`, above `1 / white^2`, so `peak * softCapScale(peak, white)` is at most
///   `peak`. With `white == 1` it is 1 for every `peak`; with `white < 1` it rises above 1. Pure.
[[nodiscard]] float softCapScale(float peak, float white);

/// \todo ISSUE 26-11-29-02 Heavy suit: large white specular blotches on chest, shoulder and knees
/// \brief The lit colour `shaders/entity.frag` computes before the emissive term, for a fragment
///   of `color` and tone `tone` with unit normal `normal`, unit light direction `light_dir` and
///   unit surface-to-camera direction `view_dir` (zero: no highlight).
/// \pre `normal` and `light_dir` unit; `view_dir` unit or zero; `0 <= tone < 4`;
///   `lighting.exposure > 0`. A non-unit normal or a tone outside 0..3 is undefined.
/// \detail `ambient = ambient_ground + (ambient_sky - ambient_ground) * (normal.z * 0.5 + 0.5)`
///   (so `ambient_ground` for a normal straight down, `ambient_sky` straight up);
///   `lambert = max(dot(normal, light_dir), 0)`; `x = color * (ambient + diffuse * lambert) *
///   exposure` per channel. With `white > 0` and `p = max(x.r, x.g, x.b) > 0`, `x` becomes `x *
///   softCapScale(p, white)`: one factor for the three channels, so their ratios are kept; with
///   `white <= 0` or `p == 0`, `x` stays. `highlight = tone_specular[tone] * pow(max(dot(normal,
///   normalize(light_dir + view_dir)), 0), shininess)`, which is 0 when `tone_specular[tone]` is 0
///   or less, when `view_dir` is zero and when `light_dir + view_dir` is zero; it is added after
///   the cap. The result is `min(x + highlight, 1)` per channel. With `exposure == 1` and `white
///   <= 0` it is `min(color * (ambient + diffuse * lambert) + highlight, 1)`, so with
///   `k_flat_entity_lighting` it is `color * (0.65 + 0.35 * lambert)` for every normal, view and
///   tone and every `color` within [0, 1]. Equal to the overload below with `scene_key` and
///   `scene_ambient` (1, 1, 1). Pure.
/// \todo ISSUE 26-07-16-00 Improve scene lighting and shading contrast
[[nodiscard]] std::array<float, 3> entityLitColor(EntityLighting const& lighting,
                                                  std::array<float, 3> const& color, int tone,
                                                  std::array<float, 3> const& normal,
                                                  std::array<float, 3> const& light_dir,
                                                  std::array<float, 3> const& view_dir);

/// \brief The lit colour `shaders/entity.frag` computes before the emissive term under a scene
///   light whose direction is `light_dir`, key colour `scene_key` and ambient colour
///   `scene_ambient`.
/// \pre As the overload above; `scene_key` and `scene_ambient` finite, no channel negative.
/// \detail With `lighting.scene_lit` false the result is the overload above's for the same
///   `light_dir`, whatever the two colours. With it true: `x = color * (ambient * scene_ambient +
///   diffuse * lambert * scene_key) * exposure` per channel, `ambient` and `lambert` as above; the
///   soft cap as above on `x`; the result is `min(x + highlight * scene_key, 1)` per channel,
///   `highlight` as above. So with both colours (1, 1, 1) it equals the overload above; a key of
///   (0, 0, 0) leaves the ambient part and no highlight; an ambient of (0, 0, 0) leaves a face
///   turned away from the light black; no channel exceeds 1 for any colours. Pure.
[[nodiscard]] std::array<float, 3> entityLitColor(EntityLighting const& lighting,
                                                  std::array<float, 3> const& color, int tone,
                                                  std::array<float, 3> const& normal,
                                                  std::array<float, 3> const& light_dir,
                                                  std::array<float, 3> const& view_dir,
                                                  std::array<float, 3> const& scene_key,
                                                  std::array<float, 3> const& scene_ambient);

}  // namespace unbound::render3d
