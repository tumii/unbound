/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <span>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mesh_quality.hpp"

// The loft builders every generated mesh is made of (kept out of render/suit_mesh.hpp
// so the thruster mounts can use them without a cycle): a smooth tube through elliptical rings and
// its hard-edged variant, and the segment count a smooth loft gets at a mesh quality. Pure; mesh
// convention as render/suit_mesh.hpp.
namespace unbound::render3d {

/// \brief One elliptical cross-section of a loft: its centre and its two half axes as vectors
///   (mm, model space). The ring's points are `center + axis_a cos t + axis_b sin t`.
struct LoftRing {
    std::array<float, 3> center{};
    std::array<float, 3> axis_a{};
    std::array<float, 3> axis_b{};
};

/// \brief A closed, smooth-shaded tube through `rings` in order, `segments` points per ring, both
///   ends closed by a fan to the end ring's centre, every vertex of tone `tone`.
/// \pre `rings.size() >= 2`; `segments >= 3`; every ring's axes non-zero and not parallel;
///   consecutive ring centres distinct; the rings wind the same way about the tube's axis (the
///   sign of `dot(cross(axis_a, axis_b), next centre - centre)` is the same along the tube).
///   Returns an empty mesh (no vertices, no indices) for fewer than 2 rings, fewer than 3
///   segments or a ring with a zero axis vector; the other conditions are not checked (the result
///   is then unspecified).
/// \detail `vertices = rings.size() * segments + 2`: ring `r`'s point `j` (at `t = 2 pi j /
///   segments`) is vertex `r * segments + j`, then the first ring's centre, then the last ring's
///   centre. `triangles = 2 * segments * (rings.size() - 1) + 2 * segments`: per pair of
///   consecutive rings one quad of two triangles per `j`, then one fan triangle per `j` at each
///   end. Neighbouring faces share their vertices. The faces of a loft are its side quads (a
///   quad's normal is the unit cross product of its two diagonals, pointing outward) and its fan
///   triangles; a vertex normal is the normalised sum of the normals of the faces around it, so on
///   a straight circular tube (equal circular rings along a line) every vertex of a ring that is
///   not an end ring has the radial normal, while an end ring's normals lean toward its cap. The
///   mesh is closed (every edge is shared by exactly two triangles) and wound counter-clockwise
///   seen from outside (positive enclosed volume) for either winding direction of the rings: the
///   triangle order follows the sign above.
[[nodiscard]] EntityMeshData buildLoft(std::span<LoftRing const> rings, int segments,
                                       MeshTone tone);

/// \brief As `buildLoft`, with hard-edged end caps: the wall is smooth, each end is a flat disc
///   with vertices of its own.
/// \pre as `buildLoft`; each end ring planar (it is: a ring is an ellipse). Returns an empty mesh
///   exactly when `buildLoft` does.
/// \detail `vertices = rings.size() * segments + 2 * segments + 2`: first the wall, ring `r`'s
///   point `j` at `r * segments + j` with `buildLoft`'s positions; then the first ring's points
///   again (`segments` of them, same order), the first ring's centre, the last ring's points
///   again, the last ring's centre. Triangles: `buildLoft`'s, in its order, the side quads on the
///   wall vertices and each end fan on that end's own ring copy and centre. A wall vertex's
///   normal is the normalised sum of the side quads around it (no cap face), so on a straight
///   circular tube every wall vertex, the end rings' included, has the radial normal. Every
///   vertex of a cap has that cap's normal: the unit normal of the end ring's plane pointing
///   away from the tube. Closed in the sense that every geometric edge has two faces; wound
///   counter-clockwise seen from outside for either winding of the rings; every vertex has
///   `tone`.
[[nodiscard]] EntityMeshData buildCappedLoft(std::span<LoftRing const> rings, int segments,
                                             MeshTone tone);

/// \brief As `buildLoft`, hard-edged: every triangle has its own three vertices, all with the
///   triangle's flat unit normal (the unit cross product of its second and third corner less its
///   first). `vertices = 3 * triangles`, `triangles` and their order and corner positions as
///   `buildLoft`'s for the same input. Closed in the sense that every geometric edge has two
///   faces; counter-clockwise seen from outside; every vertex has `tone`.
/// \pre as `buildLoft`. Returns an empty mesh exactly when `buildLoft` does.
[[nodiscard]] EntityMeshData buildFacetedLoft(std::span<LoftRing const> rings, int segments,
                                              MeshTone tone);

/// \brief The segment count a smooth loft through `rings` gets at `quality`:
///   `render::segmentsAround(r, quality)` with `r` the largest length of any ring's `axis_a` or
///   `axis_b`. Pure.
/// \pre `rings` not empty; otherwise the result is `render::k_mesh_min_segments`.
[[nodiscard]] int loftSegments(std::span<LoftRing const> rings, render::MeshQuality quality);

}  // namespace unbound::render3d
