#pragma once

#include <array>

#include "src/unbound/render/entity_shader_uniforms.hpp"

// The written definition of the entity shader's lighting: what shaders/entity.frag computes per
// fragment before its emissive term, stated in C++ so it can be tested and read in one place. Pure,
// no SDL, no GPU.
namespace unbound::render3d {

/// \brief The lit colour `shaders/entity.frag` computes before the emissive term, for a fragment
///   of `color` and tone `tone` with unit normal `normal`, unit light direction `light_dir` and
///   unit surface-to-camera direction `view_dir` (zero: no highlight).
/// \pre `normal` and `light_dir` unit; `view_dir` unit or zero; `0 <= tone < 4`. A non-unit
///   normal or a tone outside 0..3 is undefined.
/// \detail `ambient = ambient_ground + (ambient_sky - ambient_ground) * (normal.z * 0.5 + 0.5)`
///   (so `ambient_ground` for a normal straight down, `ambient_sky` straight up);
///   `lambert = max(dot(normal, light_dir), 0)`; `highlight = tone_specular[tone] *
///   pow(max(dot(normal, normalize(light_dir + view_dir)), 0), shininess)`, which is 0 when
///   `tone_specular[tone]` is 0 or less, when `view_dir` is zero and when `light_dir + view_dir`
///   is zero. The result is `min(color * (ambient + diffuse * lambert) + highlight, 1)` per
///   channel. With `k_flat_entity_lighting` it is `color * (0.65 + 0.35 * lambert)` for every
///   normal, view and tone and every `color` within [0, 1]. Pure.
/// \todo ISSUE 26-07-16-00 Improve scene lighting and shading contrast
[[nodiscard]] std::array<float, 3> entityLitColor(EntityLighting const& lighting,
                                                  std::array<float, 3> const& color, int tone,
                                                  std::array<float, 3> const& normal,
                                                  std::array<float, 3> const& light_dir,
                                                  std::array<float, 3> const& view_dir);

}  // namespace unbound::render3d
