#pragma once

#include <array>
#include <span>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"

// The hard-edged plate builders every suit layer's armour is made of: a solid from planar faces
// and a small chevron laid flat on a surface (the harness's strap runs and breast band). Pure, no
// suit data; mesh convention as render/suit_mesh.hpp.
namespace unbound::render3d {

/// \brief Facets per wing of every chevron of a suit mesh (`ChevronShape::facets`): enough that a
///   wing follows the curve of the part it sits on.
inline constexpr int k_chevron_facets = 4;
/// \brief How deep a surface chevron's V is, as a share of its length (`buildSurfaceChevron`):
///   shallow enough that a chevron covers `length (1 - 2 k_surface_chevron_point_share)` along its
///   run everywhere, more than a scale-mail row's pitch, so neighbouring rows and runs lap.
inline constexpr double k_surface_chevron_point_share = 1.0 / 8.0;
/// \brief The V depth share of the chevrons of a single-column run (the harness runs and breast
///   band, the frontal stack), which only need `length (1 - k_run_chevron_point_share)` of cover
///   per pitch: deeper, so the run reads as chevrons.
inline constexpr double k_run_chevron_point_share = 1.0 / 4.0;
/// \brief A joint sphere's drawn radius as a share of its primitive radius (the suit meshes' joint
///   balls; the mail's flex rings start past it).
inline constexpr float k_joint_draw_share = 3.0f / 5.0f;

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
/// \todo ISSUE 26-09-28-07 Close mesh-mode test gaps and code nits
[[nodiscard]] EntityMeshData buildFacetedSolid(std::span<FacetedFace const> faces);

/// \brief A small chevron laid on a surface: its leading point `tip` (mm), pointing along the unit
///   tangent `toward`, the surface's outward unit normal `normal` at the tip (orthogonal to
///   `toward`), `width` across, `length` along, `thickness`, `lift`.
struct SurfaceChevron {
    std::array<float, 3> tip{};
    std::array<float, 3> toward{};
    std::array<float, 3> normal{};
    float width = 0.0f;
    float length = 0.0f;
    float thickness = 0.0f;
    float lift = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone lip_tone = MeshTone::k_primary;
    float point_share = static_cast<float>(k_surface_chevron_point_share);
};

/// \brief Two closed, hard-edged wings meeting at the tip.
/// \pre `width`, `length`, `thickness` positive, `lift >= 0`, `0 <= point_share <= 1/2`;
///   `toward`, `normal` unit and orthogonal. Returns an empty mesh when `width`, `length` or
///   `thickness` is not positive, `lift < 0` or `point_share` is outside [0, 1/2]; non-unit or
///   non-orthogonal axes give an unspecified result.
/// \detail In the tip's frame (`A = cross(normal, toward)` across, `T = toward`, `N = normal`),
///   with `d = point_share * length`: the leading V runs from the tip `(0, 0)`
///   to the ends `(+-width / 2, -d)`, the trailing V is the leading one moved `-(length - d)`
///   along `T`, so the chevron spans `[-length, 0]` along `T` and covers `length - d` along `T`
///   at every across position (`length - 2 d` between any two across positions' covers). A corner
///   at along-coordinate `y` has its inner face at `lift * (-y / length)` along `N` (0 at the tip,
///   `lift` at the trailing ends) and its outer face `thickness` further out. Each wing is
///   `buildFacetedSolid` of its 6 planar quads (24 vertices, 12 triangles); the `+A` wing first.
///   The trailing quad of each wing (4 vertices) has `lip_tone`, the others `tone`. `vertices =
///   48`, `triangles = 24`. Every vertex's `N`-coordinate is in `[0, lift + thickness]`; every
///   inner-face vertex's is `lift * (-y / length)` exactly (1e-3 mm). Mirror-symmetric in the
///   plane through the tip spanned by `T` and `N`. Each wing is closed and wound counter-clockwise
///   seen from outside.
[[nodiscard]] EntityMeshData buildSurfaceChevron(SurfaceChevron const& chevron);

}  // namespace unbound::render3d
