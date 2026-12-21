/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/view_cull.hpp"

// A blended rigid draw: a mesh placed on one frame whose weighted vertices (tone bits 8-16,
// render/entity_vertex.hpp) move toward one of two carry frames. The CPU statement of what
// shaders/entity.vert does with such a draw, and its bounding sphere. Pure; no SDL.

namespace unbound::render3d {

/// \brief A placement: a mesh point `(x, y, z)` lands on `origin_mm + right x + up y + forward z`.
struct RigidFrame {
    Vec3 origin_mm{};
    Vec3 right{};
    Vec3 up{};
    Vec3 forward{};
};

/// \brief The two frames a blended draw's weighted vertices follow: `right` for a vertex whose
///   `k_tone_blend_left_bit` is clear, `left` for one with it set.
struct CarryFrames {
    RigidFrame right;
    RigidFrame left;
};

/// \brief Where `EntityRenderer::addBlendedRigidMesh(…, frame, carry, …)` draws a mesh vertex at
///   `position` with `tone`: `(1 - w) P(frame) + w P(c)`, `P(f)` the vertex placed on frame `f`,
///   `w = blendWeightOf(tone)`, `c = carry.left` when `blendLeftOf(tone)` else `carry.right`.
///   Pure.
/// \detail `w == 0` gives `P(frame)` exactly, whatever `carry`; `carry.right == carry.left ==
///   frame` gives `P(frame)` for every tone (up to rounding).
[[nodiscard]] Vec3 blendedMeshPoint(RigidFrame const& frame, CarryFrames const& carry,
                                    std::array<float, 3> const& position, std::uint32_t tone);

/// \brief A sphere holding every `blendedMeshPoint(frame, carry, p, tone)` of every point `p`
///   within `mesh_sphere` and every tone: centre `c_0 = placedSphere(mesh_sphere, frame…)
///   .center_mm`, radius `R + max(|c_R - c_0|, |c_L - c_0|)`, `R` the largest radius
///   `placedSphere` gives on the three frames and `c_R`, `c_L` the placed centres on
///   `carry.right`, `carry.left`. Pure.
/// \pre The three frames' axes mutually orthogonal (as `placedSphere`).
/// \detail Equals `placedSphere(mesh_sphere, frame…)` when both carry frames equal `frame`.
[[nodiscard]] BoundingSphere blendedPlacedSphere(BoundingSphere const& mesh_sphere,
                                                 RigidFrame const& frame, CarryFrames const& carry);

}  // namespace unbound::render3d
