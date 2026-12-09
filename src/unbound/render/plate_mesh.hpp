/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"

// The hard-edged plate builders every suit layer's armour is made of: a solid from planar faces
// and a double-layer appliqué shell plate draped on a grid. Pure, no suit data; mesh convention as
// render/suit_mesh.hpp.
namespace unbound::render3d {

/// \brief Facets per wing of every chevron of a suit mesh (`ChevronShape::facets`): enough that a
///   wing follows the curve of the part it sits on.
inline constexpr int k_chevron_facets = 4;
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

/// \brief How far (mm) a lit chevron's bevel rises from its top edge to its row 1, capped at half
///   the plate's thickness: with the 6 mm lip band the lit slant shows about 4 mm from 80 degrees
///   above, 2 to 2.5 pixels at 1.5 m, an unbroken line; the rest of the top edge stays a dark step
///   between lines.
inline constexpr float k_chevron_lip_rise_mm = 3.0f;

/// \brief The band (mm) of a shell plate's glowing rim, seen from the front: as heavy as the
///   chevrons' lines at 3 m. From 80 degrees above the slant and the lit side face hold the plate's
///   thickness plus about a fifth of the band.
inline constexpr float k_shell_rim_band_mm = 12.0f;

/// \brief How far the outer layer of a shell plate is inset from the inner layer's edges, as a
///   share of the grid's parameter range at every edge (engineering).
inline constexpr float k_shell_outer_inset = 0.15f;
/// \brief A standoff's half section as a share of the shell layer thickness (engineering).
inline constexpr float k_shell_standoff_half_share = 0.4f;

/// \brief A double-layer appliqué plate draped on a grid: `inner` holds `rows * cols` points of
///   the inner layer's inner face (mm), row-major (row `i`, column `j` at `i * cols + j`),
///   `normal` the unit outward normal at each. `double_layer` false: the inner layer alone (a
///   single draped plate). `lip_tone`: the lip's tone (a chevron's seam). `lip_edge_thickness`:
///   unset, the lip is the row-0 edge face alone; set, the inner layer tapers to this thickness at
///   row 0 and the lip is the outer face of every row-0 cell alone, a slant reading as one line
///   from the front and from above, the edge face under it keeping `tone`. `underside_tone`: set,
///   the tone of the inner layer's inner face, the side a shell turns to the body (with a rim,
///   inside the rim's ring). `rim_band_mm`: above 0, the whole outline is a lip (see
///   `buildShellPlate`).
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
    std::optional<float> lip_edge_thickness;
    std::optional<MeshTone> underside_tone;
    float rim_band_mm = 0.0f;
    /// Above 0, the rim's width on the first and last column instead of `rim_band_mm`, for a plate
    /// whose side edges turn away from the view it is read from.
    float rim_side_band_mm = 0.0f;
};

/// \brief The two layers and four standoffs of `shape`, each a closed hard-edged piece.
/// \pre `rows >= 2`, `cols >= 2`, `inner.size() == normal.size() == rows * cols`, normals unit;
///   `thickness > 0`, `layer_gap >= 0`, `0 <= inset < 0.5`, `standoff >= 0`, `standoff_half > 0`;
///   when set, `0 < lip_edge_thickness <= thickness`; `rim_band_mm >= 0`, and `rim_band_mm > 0`
///   needs `lip_edge_thickness` set and a band below half of every chord between neighbouring grid
///   points; `rim_side_band_mm >= 0`, and when above 0 it replaces the band on the chords between
///   neighbouring columns and needs only lie below each of them with `cols > 2` (the two lines
///   then lie in different chords), below half of them with `cols == 2`. The chords between
///   neighbouring columns are those of every row of the grid with the two band rows added (see
///   Rim below), whose chords can be shorter than the grid's own. Returns an empty mesh when
///   a size, `thickness`, `standoff_half`, `lip_edge_thickness` or `rim_band_mm` condition is
///   violated; a violated `layer_gap`, `inset`, `standoff` or normal condition gives an unspecified
///   mesh.
/// \detail Inner layer: `(rows - 1)(cols - 1)` hexahedra, cell `(i, j)` with inner corners
///   `p_ij, p_i(j+1), p_(i+1)j, p_(i+1)(j+1)` and outer corners each plus `thickness` times its
///   normal (a row-0 grid point `lip_edge_thickness` times it, when that is set); each of its six
///   sides two triangles of their own vertices with flat normals, wound so the normal points away
///   from the cell's corner centroid; 36 vertices per cell, `tone`. Outer layer: the grid
///   re-sampled bilinearly at `u = inset + (1 - 2 inset) i / (rows - 1)` (along the rows), `v =
///   inset + (1 - 2 inset) j / (cols - 1)` (along the columns), points and normals (normals
///   renormalised), moved `thickness + layer_gap` along the normal, then hexahedra as the inner
///   layer's; `tone`. Standoffs: four boxes at the inner grid's bilinear points of parameters `(u,
///   v)` = `(inset, inset)`, `(inset, 1 - inset)`, `(1 - inset, inset)`, `(1 - inset, 1 - inset)`
///   in that order, each from that point to `standoff` along minus its (interpolated, renormalised)
///   normal, square section of half size `standoff_half` about that line (its sides along the row
///   direction there, the bilinear grid's chord at that `u` from `v - 1/2` to `v + 1/2` clamped to
///   `[0, 1]`, made orthogonal to the normal and unit, and the normal's cross product with it), 36
///   vertices each, `standoff_tone`; none when `standoff == 0`. Order: inner layer cells row by
///   row, outer layer cells row by row, standoffs. With `double_layer == false` there is no outer
///   layer. Lip: in every inner-layer cell of row 0, the side face through the row-0 edge (its
///   inner corners `p_0j`, `p_0(j+1)` and their outer corners) has `lip_tone`, 6 vertices; with
///   `lip_edge_thickness` set the outer face of that cell has it instead, 6 vertices. Nothing else
///   has `lip_tone`, so no face is split. Underside: with `underside_tone` set, the inner face of
///   every inner-layer cell (the side through `p_ij`, `p_i(j+1)`, `p_(i+1)j`, `p_(i+1)(j+1)`) has
///   that tone, 6 vertices per cell; the vertex count is unchanged, the outer layer and the
///   standoffs keep theirs. The outer layer is built on `thickness` whatever the lip.
///   `lip_edge_thickness == thickness` gives the geometry of the unset case. Every triangle's area
///   is positive when the grid's own cells are. `vertices = 36 (rows - 1)(cols - 1) L + 144
///   [standoff > 0]`, `L = 2` for a double layer and 1 otherwise; three indices per three vertices
///   (every triangle has its own vertices). Every vertex lies within `standoff + standoff_half`
///   inside and `2 thickness + layer_gap` (double layer) or `thickness` (single) outside of the
///   inner grid along the normals (on a grid whose normals are those of a smooth surface).
///   Deterministic.
///
///   Rim, `rim_band_mm > 0`: the grid of the inner layer is first refined, the outer layer and
///   the standoffs stay on the unrefined parameters. One new row `rim_band_mm` from row 0 and one
///   from the last row, each point on its column's chord to the neighbouring row; then on the grid
///   so made one new column `rim_band_mm` (or `rim_side_band_mm`) from column 0 and one from the
///   last, each point on its row's chord to the neighbouring column; normals interpolated linearly
///   along the same chord and renormalised. So `rows' = rows + 2`, `cols' = cols + 2`, and the
///   inner layer is built on them. Every boundary point of the refined grid has its outer corner
///   `lip_edge_thickness` out. In every cell with a boundary point the outer face and every side
///   face on the boundary have `lip_tone`, and with `underside_tone` set its inner face too (so
///   `underside_tone` holds only the cells inside the ring); row 0 is no longer special and nothing
///   else has `lip_tone`. So the outline is one closed lit line, at most `rim_band_mm` wide seen
///   from the front (on the first and last column `rim_side_band_mm` when that is above 0), that
///   turns over the lit edge into a band as wide on the inner face. Every
///   inner-layer cell's inner and outer faces split on the same diagonal, the one that makes a
///   non-planar outer face a ridge, so a grid and its mirror image fold alike. An unrimmed plate's
///   split is the fixed corner order above: it is not mirror-invariant. `vertices = 36 (rows' -
///   1)(cols' - 1) + 36 (rows - 1)(cols - 1) [double layer] + 144 [standoff > 0]`. `rim_band_mm ==
///   0` gives the unrefined mesh.
/// \todo ISSUE 26-10-21-19 Heavy shin shape; light ankle cuff
/// \todo ISSUE 26-11-02-15 DEEP shell leftovers
[[nodiscard]] EntityMeshData buildShellPlate(ShellPlateShape const& shape);

}  // namespace unbound::render3d
