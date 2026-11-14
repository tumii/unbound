#pragma once

#include <array>
#include <functional>

#include "src/unbound/render/entity_vertex.hpp"

// A deterministic surface-nets mesher: the zero set of a signed-distance function sampled on a
// regular grid, as an `EntityMeshData`. Pure; the mannequin meshes (render/mannequin_mesh.hpp) use
// it at start-up.
namespace unbound::render3d {

/// \brief The sampling grid: `cells[a]` cells of edge `cell_mm` along axis `a` from `min_mm`;
///   corner `(i, j, k)` (each in `[0, cells[a]]`) lies at `min_mm + cell_mm * (i, j, k)`.
struct SurfaceNetsGrid {
    std::array<double, 3> min_mm{};
    double cell_mm = 1.0;
    std::array<int, 3> cells{};
};

/// \brief The zero set of `sdf` (negative inside) over `grid` as a triangle mesh, all vertices
///   `tone`.
/// \pre `grid.cell_mm > 0`; every `cells[a] >= 1`; `sdf` finite on the grid's corners. When
///   `sdf > 0` on every corner of the grid's boundary the mesh is closed; otherwise the surface
///   is cut open at the boundary (allowed, not an error).
/// \detail Surface nets: `sdf` is sampled once per grid corner; a corner is inside when its value
///   is `< 0`. Each cell whose corners are not all inside or all outside gets one vertex at the
///   mean of the linear zero crossings on its sign-changing edges. Each sign-changing grid edge
///   with four cells around it (an edge on the grid's boundary has fewer and gives nothing) gives
///   one quad (two triangles, split on a fixed diagonal) over the vertices of those four cells,
///   counter-clockwise seen from the positive (outside) side. Every vertex lies in its cell; its
///   normal is the unit central-difference gradient of `sdf` (step `cell_mm / 2`; `(0, 0, 1)` where
///   the gradient vanishes). No sign change: empty mesh. Every geometric edge of a closed result
///   has exactly two triangles where the surface passes through each cell as one sheet (true at a
///   cell edge well below the solid's thinnest feature). Deterministic: the same `sdf` and grid
///   give the same vertices and indices.
/// \todo ISSUE 26-10-05-00 Fix joint ball patches and pod bridging
/// \todo ISSUE 26-11-02-16 Surface nets: ambiguous faces can open a mesh
[[nodiscard]] EntityMeshData buildSurfaceNets(
    std::function<double(std::array<double, 3>)> const& sdf, SurfaceNetsGrid const& grid,
    MeshTone tone);

}  // namespace unbound::render3d
