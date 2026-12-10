/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/entity_vertex.hpp"

// Pure view-volume culling math for the 3D render path: a mesh's bounding sphere, the six planes of
// a view-projection matrix and the sphere-outside test. No third-party code (no SDL, no mp-units);
// doubles throughout, world distances in millimetres.

namespace unbound::render3d {

/// \brief A sphere that contains a set of points: centre and radius in millimetres.
struct BoundingSphere {
    Vec3 center_mm{};
    double radius_mm = 0.0;
};

/// \brief One bounding plane of a view volume: a point `p` (world mm) is on its inner side when
///   `dot(normal, p) + offset >= 0`. `normal` is unit, or zero for a plane that rejects nothing.
struct FrustumPlane {
    Vec3 normal{};
    double offset = 0.0;
};

/// \brief The six planes of a view volume in the order left, right, bottom, top, near, far.
///   A default-constructed one rejects nothing.
struct ViewFrustum {
    std::array<FrustumPlane, 6> planes{};
};

/// \brief The bounding sphere of `mesh`'s vertex positions, in the mesh's own space.
/// \detail The centre is the centre of the axis-aligned box of the positions and the radius the
///   largest distance from it to a position, so every vertex lies within `radius_mm` of
///   `center_mm` (up to rounding of the last bit) and at least one vertex lies on the sphere. The
///   indices are not read: a vertex no triangle uses still counts. A mesh without vertices gives
///   the default sphere (centre zero, radius 0); a mesh of one vertex gives that vertex and
///   radius 0.
[[nodiscard]] BoundingSphere meshBoundingSphere(EntityMeshData const& mesh);

/// \brief The view volume of `view_proj` (`projectionMatrix(camera, aspect) * viewMatrix(camera)`
///   of render/camera3d.hpp, perspective or orthographic) as six inward planes in world space.
/// \detail A world point is on the inner side of all six planes exactly when it projects inside
///   the viewport and its view depth is within `near_mm..far_mm`: the same points for which
///   `worldToScreen` gives a pixel within `[0, w] x [0, h]`, not `behind`, at a `depth` in that
///   range. With `r0..r3` the rows of `view_proj`, the planes are `r3 + r0`, `r3 - r0`, `r3 + r1`,
///   `r3 - r1`, `r3 - r2` (near: depth <= 1), `r2` (far: depth >= 0) in the order of
///   `ViewFrustum`, each scaled to a unit normal (the projection's depth is reversed, so the far
///   plane is `r2` alone). A plane whose normal has no length (a
///   degenerate matrix, e.g. all zero) becomes normal zero with offset 1 and rejects nothing.
///   `Mat4::identity()` gives the cube `-1 <= x, y <= 1`, `0 <= z <= 1`.
[[nodiscard]] ViewFrustum viewFrustum(Mat4 const& view_proj);

/// \brief `mesh_sphere` (in a mesh's own space) placed as `EntityRenderer::addRigidMesh` places
///   the mesh: a mesh point `(x, y, z)` lands on `origin_mm + right * x + up * y + forward * z`.
/// \pre `right`, `up`, `forward` mutually orthogonal. Any lengths and either handedness.
/// \detail The centre is the placed centre; the radius is `mesh_sphere.radius_mm` times the
///   longest of the three axes, so the result contains every placed point of the mesh sphere. For
///   unit axes the radius is unchanged. Axes that are not orthogonal give a sphere that may not
///   contain the placed mesh (not checked).
[[nodiscard]] BoundingSphere placedSphere(BoundingSphere const& mesh_sphere, Vec3 const& origin_mm,
                                          Vec3 const& right, Vec3 const& up, Vec3 const& forward);

/// \brief A sphere holding every point `model * (r * x, r * y, z)` (w = 1) of a mesh whose model-
///   space points lie within `local_radius_mm` of its origin, with r = `radial_scale` (the
///   per-ring radial scale the entity vertex shader applies to x and y before the model matrix).
/// \detail The centre is `model`'s translation column. With A `model`'s upper 3x3 with its x and
///   y columns times `radial_scale`, the radius is `local_radius_mm` times the square root of the
///   smaller of two bounds on the largest eigenvalue of A^T A: its trace (the squared Frobenius
///   norm of A) and its largest absolute row sum. Either bounds the length of A applied to any
///   vector of length 1 whatever the columns' lengths or angles; for mutually orthogonal columns
///   (rotations with any per-axis scales) the radius is `local_radius_mm` times the longest
///   column. Pure.
[[nodiscard]] BoundingSphere modelSphere(Mat4 const& model, double local_radius_mm,
                                         double radial_scale = 1.0);

/// \brief Whether the sphere of `radius_mm` about `center_mm` lies wholly on the outer side of at
///   least one plane of `frustum`: `dot(normal, center_mm) + offset < -radius_mm` for some plane.
/// \detail Conservative: true only when no point of the sphere is inside the view volume; false
///   for every sphere that touches or crosses it, and also for some spheres near an edge or
///   corner of the volume that miss it (they are outside no single plane). A sphere that exactly
///   touches a plane from outside (`== -radius_mm`) is not outside. A `radius_mm` below 0 counts
///   as 0, which makes this a point test. A NaN in `center_mm` or `radius_mm` gives false. A
///   default-constructed `frustum` gives false for every sphere.
[[nodiscard]] bool sphereOutside(ViewFrustum const& frustum, Vec3 const& center_mm,
                                 double radius_mm);

}  // namespace unbound::render3d
