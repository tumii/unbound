/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/rigid_blend.hpp"

#include <algorithm>

#include "src/unbound/render/entity_vertex.hpp"

namespace unbound::render3d {

namespace {

/// \brief `position` placed on `frame`. Pure.
Vec3 placed(RigidFrame const& frame, std::array<float, 3> const& position) {
    return frame.origin_mm + frame.right * static_cast<double>(position[0]) +
           frame.up * static_cast<double>(position[1]) +
           frame.forward * static_cast<double>(position[2]);
}

/// \brief `placedSphere` of `mesh_sphere` on `frame`. Pure.
BoundingSphere placedOn(BoundingSphere const& mesh_sphere, RigidFrame const& frame) {
    return placedSphere(mesh_sphere, frame.origin_mm, frame.right, frame.up, frame.forward);
}

}  // namespace

Vec3 blendedMeshPoint(RigidFrame const& frame, CarryFrames const& carry,
                      std::array<float, 3> const& position, std::uint32_t tone) {
    Vec3 const rigid = placed(frame, position);
    double const w = blendWeightOf(tone);
    if (w == 0.0) {
        return rigid;
    }
    Vec3 const carried = placed(blendLeftOf(tone) ? carry.left : carry.right, position);
    return rigid * (1.0 - w) + carried * w;
}

BoundingSphere blendedPlacedSphere(BoundingSphere const& mesh_sphere, RigidFrame const& frame,
                                   CarryFrames const& carry) {
    BoundingSphere const own = placedOn(mesh_sphere, frame);
    BoundingSphere const on_right = placedOn(mesh_sphere, carry.right);
    BoundingSphere const on_left = placedOn(mesh_sphere, carry.left);
    double const radius = std::max({own.radius_mm, on_right.radius_mm, on_left.radius_mm});
    double const reach = std::max(length(on_right.center_mm - own.center_mm),
                                  length(on_left.center_mm - own.center_mm));
    return BoundingSphere{own.center_mm, radius + reach};
}

}  // namespace unbound::render3d
