#pragma once

#include <array>
#include <span>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"

// The hard-edged plate builders every suit layer's armour is made of: a solid from planar faces
// a small chevron laid flat on a surface (the harness's strap runs and breast band) and a
// double-layer appliqué shell plate draped on a grid. Pure, no suit data; mesh convention as
// render/suit_mesh.hpp.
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

/// \brief How far the outer layer of a shell plate is inset from the inner layer's edges, as a
///   share of the grid's parameter range at every edge (engineering).
inline constexpr float k_shell_outer_inset = 0.15f;
/// \brief A standoff's half section as a share of the shell layer thickness (engineering).
inline constexpr float k_shell_standoff_half_share = 0.4f;

/// \brief A double-layer appliqué plate draped on a grid: `inner` holds `rows * cols` points of
///   the inner layer's inner face (mm), row-major (row `i`, column `j` at `i * cols + j`),
///   `normal` the unit outward normal at each. `double_layer` false: the inner layer alone (a
///   single draped plate). `lip_tone`: the row-0 edge strip's tone (a chevron's lip);
///   `lip_share`: how much of the row-0 edge face, from its inner edge, is the lip.
struct ShellPlateShape {
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    int rows = 0;
    int cols = 0;
    float thickness = 0.0f;
    float layer_gap = 0.0f;
    float inset = k_shell_outer_inset;
    float standoff = 0.0f;
    float standoff_half = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone standoff_tone = MeshTone::k_undersuit;
    bool double_layer = true;
    MeshTone lip_tone = MeshTone::k_primary;
    float lip_share = 1.0f;
};

/// \brief The two layers and four standoffs of `shape`, each a closed hard-edged piece.
/// \pre `rows >= 2`, `cols >= 2`, `inner.size() == normal.size() == rows * cols`, normals unit;
///   `thickness > 0`, `layer_gap >= 0`, `0 <= inset < 0.5`, `standoff >= 0`, `standoff_half > 0`,
///   `0 < lip_share <= 1`. Returns an empty mesh when a size, `thickness`, `standoff_half` or
///   `lip_share` condition is violated; a violated `layer_gap`, `inset`, `standoff` or normal
///   condition gives an unspecified mesh.
/// \detail Inner layer: `(rows - 1)(cols - 1)` hexahedra, cell `(i, j)` with inner corners
///   `p_ij, p_i(j+1), p_(i+1)j, p_(i+1)(j+1)` and outer corners each plus `thickness` times its
///   normal; each of its six sides two triangles of their own vertices with flat normals, wound
///   so the normal points away from the cell's corner centroid; 36 vertices per cell, `tone`.
///   Outer layer: the grid re-sampled bilinearly at `u = inset + (1 - 2 inset) i / (rows - 1)`
///   (along the rows), `v = inset + (1 - 2 inset) j / (cols - 1)` (along the columns), points and
///   normals (normals renormalised), moved `thickness + layer_gap` along the normal, then
///   hexahedra as the inner layer's; `tone`. Standoffs: four boxes at the inner grid's bilinear
///   points of parameters `(u, v)` = `(inset, inset)`, `(inset, 1 - inset)`, `(1 - inset,
///   inset)`, `(1 - inset, 1 - inset)` in that order, each from that point to `standoff` along
///   minus its (interpolated, renormalised) normal, square section of half size `standoff_half`
///   about that line (its sides along the row direction there, the bilinear grid's chord at
///   that `u` from `v - 1/2` to `v + 1/2` clamped to `[0, 1]`, made orthogonal to the normal and
///   unit, and the normal's cross product with it), 36 vertices
///   each, `standoff_tone`; none when `standoff == 0`. Order: inner layer cells row by row, outer
///   layer cells row by row, standoffs. With `double_layer == false` there is no outer layer.
///   Lip: in every inner-layer cell of row 0, the side face through the row-0 edge (its inner
///   corners `p_0j`, `p_0(j+1)` and their outer corners) is split along the thickness at
///   `lip_share` from its inner edge: the inner strip has `lip_tone`, the outer strip `tone`
///   (each two triangles). With `lip_share == 1` the whole face is `lip_tone` and it is not
///   split; with `lip_tone == tone` nothing is split. `vertices = 36 (rows - 1)(cols - 1) L + 6
///   (cols - 1) [split] + 144 [standoff > 0]`, `L = 2` for a double layer and 1 otherwise; three
///   indices per three vertices (every triangle has its own vertices). Every vertex lies within
///   `standoff + standoff_half` inside and `2 thickness + layer_gap` (double layer) or `thickness`
///   (single) outside of the inner grid along the normals (on a grid whose normals are those of
///   a smooth surface). Deterministic.
/// \todo ISSUE 26-10-21-19 Heavy shin plates read as one slab; light ankle cuff
[[nodiscard]] EntityMeshData buildShellPlate(ShellPlateShape const& shape);

}  // namespace unbound::render3d
