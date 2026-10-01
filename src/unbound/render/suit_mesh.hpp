#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"

// Generated suit meshes (PLAN-suit-mesh-pipeline): the two mesh builders every suit layer is made
// of -- a smooth loft through elliptical rings and a hard-edged solid from planar faces -- and
// the first layer built with them, one mesh per body part of a suit (the smooth undersuit figure
// with the backpack and visor as hard-edged equipment). Built in code at start-up; no SDL, no file
// format. Mesh convention (EntityRenderer::addRigidMesh): local axes `(x, y, z) = (right, up,
// forward)`, millimetres at true size, counter-clockwise winding seen from outside in that
// coordinate space.
namespace unbound::render3d {

/// \brief Points per loft ring of every suit mesh loft.
inline constexpr int k_loft_segments = 12;
/// \brief Rings per suit mesh loft.
inline constexpr int k_loft_rings = 6;
/// \brief A limb segment's radius at its far joint as a share of its radius at its near joint.
inline constexpr double k_limb_taper = 4.0 / 5.0;
/// \brief The most vertices one body part's mesh may have.
inline constexpr std::size_t k_suit_mesh_vertex_max = 400;
/// \brief How far (mm) a suit mesh vertex may lie outside its part's primitive solid: the float
///   rounding of integer-mm solids.
inline constexpr float k_suit_mesh_envelope_tolerance_mm = 0.5f;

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

/// \brief One planar, convex face of a faceted solid: its corners in order, counter-clockwise
///   seen from outside, and its tone.
struct FacetedFace {
    std::vector<std::array<float, 3>> corners;
    MeshTone tone = MeshTone::k_primary;
};

/// \brief A hard-edged mesh of `faces`: every face has its own vertices, all with the face's
///   flat normal and tone, fanned from its first corner.
/// \pre every face planar and convex, its corners counter-clockwise seen from outside. A face
///   with fewer than 3 corners is skipped (it adds nothing).
/// \detail Faces are emitted in order. A face of `n` corners gives `n` vertices (its corners in
///   order, each with the face's unit normal, the direction from which the corners run
///   counter-clockwise, and the face's tone) and `n - 2` triangles `(0, k, k + 1)` for `k = 1 ..
///   n - 2` of its own vertices, each counter-clockwise seen from outside. When the faces enclose
///   a solid the mesh is closed in the sense that every geometric edge has two faces (vertices
///   are not shared between faces), and its enclosed volume is positive.
[[nodiscard]] EntityMeshData buildFacetedSolid(std::span<FacetedFace const> faces);

/// \brief One mesh per part of `suitBody(suit)`, in its order, each in the rest frame of the
///   part's bone (`bodyPartBones(kind, side).bone`): local `(x, y, z) = (right, up, forward)` of
///   the body frame, origin on `suitSkeleton(suit).joint[bone]`, millimetres.
/// \pre `suit` valid.
/// \detail For every part:
///   - not empty, at most `k_suit_mesh_vertex_max` vertices, unit normals, every tone a
///     `MeshTone` value, counter-clockwise seen from outside (positive enclosed volume; each
///     triangle's geometric normal agrees in sign with its vertices' normals);
///   - every vertex, moved back into the body frame by adding the bone's rest joint, lies inside
///     or within `k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid (sphere;
///     capsule; cylinder; box; the backpack's box narrowed at each height to its
///     `backpackHalfRightAt` half width, the linear taper from `half_extents.right` at the top
///     face to `taper_bottom_half_right` at the bottom face);
///   - `k_visor` and `k_backpack` are faceted (`buildFacetedSolid`: each triangle's three vertex
///     normals equal its face normal), the visor the part's box and the backpack the tapered box
///     (a trapezoid prism, its eight corners the box's with the bottom face narrowed), of tone
///     `k_secondary` and `k_primary`; every other part is a loft (`buildLoft` with
///     `k_loft_rings` rings of `k_loft_segments` points: closed, shared vertices) of tone
///     `k_undersuit`;
///   - the joint spheres (`k_shoulder_joint`, `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint`,
///     `k_knee_joint`) are lofts whose ring points lie on the part's sphere;
///   - a limb segment's (`k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`) rings are circles about
///     the segment `a`-`b`, centred on it and perpendicular to it: all points of one ring are
///     equally far from the line through `a` and `b`, and the two cap centres lie on `a` and on
///     `b`, so the drawn limb looks the same at any roll about that segment. The ring at `a` has
///     the part's radius, the ring at `b` `k_limb_taper` of it, and no ring is wider than the
///     part's radius;
///   - `k_neck` is a straight circular loft of the part's radius from `a` to `b`;
///   - `k_foot` is a loft along local `forward` from the box's rear face to its front face whose
///     every ring's lowest point lies on the box's bottom face (the flat sole);
///   - a left part's mesh is its right twin's (the same kind on `k_right`) mirrored in `x`: the
///     same vertices in the same order with `position.x` and `normal.x` negated, and every
///     triangle's second and third index swapped.
///   The chest's lowest ring and the abdomen's highest ring coincide in the body frame (the same
///   centre and the same half axes): the torso is one continuous form across the two parts.
///   Deterministic: two calls give identical meshes.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildSuitMeshes(suit::SuitType suit);

}  // namespace unbound::render3d
