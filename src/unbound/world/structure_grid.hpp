/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief How far every face of a structure's grid box lies outside the solid's own bounds, in mm.
inline constexpr double k_structure_grid_box_pad_mm = 2.0;

/// \brief The grid's nominal cell side in mm; a map wider than k_structure_grid_max_cells cells
///   gets wider cells.
inline constexpr double k_structure_grid_cell_mm = 8000.0;

/// \brief The most cells along either plan axis.
inline constexpr std::int32_t k_structure_grid_max_cells = 1024;

/// \brief An axis-aligned world box in mm, closed on every face.
struct StructureBox {
    Vec3<double> min_mm;
    Vec3<double> max_mm;
};

/// \brief A uniform plan-view grid over one box per structure: the broad phase of the queries
///   that would otherwise visit every structure of a map.
/// \detail `boxes[i]` is structure i's box (structureGridBox). Column cx covers x in
///   [origin_x_mm + cx * cell_mm, origin_x_mm + (cx + 1) * cell_mm), row cy likewise in y; the
///   cell of a coordinate is clamped into [0, cells - 1], so the edge cells also hold everything
///   beyond the grid. Cell c = cy * cells_x + cx lists `cell_ids[cell_offsets[c] ..
///   cell_offsets[c + 1])`, ascending: every i whose box's x and y ranges meet the cell.
///   `first_cell_x[i]`/`first_cell_y[i]` are the column and row of `boxes[i].min_mm`. A
///   default-constructed grid has no boxes and no cells. Plain data; buildStructureGrid is the one
///   way to fill it.
struct StructureGrid {
    std::vector<StructureBox> boxes;
    double cell_mm = 0.0;
    double origin_x_mm = 0.0;
    double origin_y_mm = 0.0;
    std::int32_t cells_x = 0;
    std::int32_t cells_y = 0;
    std::vector<std::uint32_t> cell_offsets;
    std::vector<std::uint32_t> cell_ids;
    std::vector<std::int32_t> first_cell_x;
    std::vector<std::int32_t> first_cell_y;
};

/// \brief The box structure `s` is filed under: a conservative box that contains the solid.
/// \pre every field of `s` is finite, and structureBounds' preconditions hold for `s`.
/// \detail On each axis the overlap of two ranges that both contain the solid: boundingSphere(s)'s
///   centre ± (radius + k_structure_grid_box_pad_mm), and structureBounds(s) with each face moved
///   out by k_structure_grid_box_pad_mm. Every point p with structureContainsPoint(s, p) lies
///   inside it, at least k_structure_grid_box_pad_mm (up to rounding) away from every face; min_mm
///   <= max_mm on each axis, also for a zero-extent primitive. The bounding sphere itself need not
///   lie inside. Pure.
[[nodiscard]] StructureBox structureGridBox(StructurePrimitive const& s);

/// \brief The grid over `structures`, structure i at position i of the span. Pure and
///   deterministic.
/// \pre structureGridBox's preconditions hold for every structure.
/// \detail Empty span: the default grid. Otherwise: boxes[i] = structureGridBox(structures[i]);
///   origin = the least min_mm.x and min_mm.y over all boxes; with extent = the larger of
///   (greatest max_mm.x - origin_x_mm) and (greatest max_mm.y - origin_y_mm), cell_mm =
///   max(k_structure_grid_cell_mm, extent / k_structure_grid_max_cells); cells_x = clamp(ceil((
///   greatest max_mm.x - origin_x_mm) / cell_mm), 1, k_structure_grid_max_cells), cells_y likewise.
///   The column of x is clamp(floor((x - origin_x_mm) / cell_mm), 0, cells_x - 1), the row of y
///   likewise. Box i is listed in every cell from (column of min x, row of min y) to (column of
///   max x, row of max y). cell_offsets has cells_x * cells_y + 1 entries, the first 0.
[[nodiscard]] StructureGrid buildStructureGrid(std::span<StructurePrimitive const> structures);

/// \brief Whether `grid` was built over `structure_count` structures (one box each). A
///   default grid covers 0. Pure.
[[nodiscard]] bool structureGridCovers(StructureGrid const& grid, std::size_t structure_count);

/// \brief Replaces `*out` with every index i whose `grid.boxes[i]` meets `query`, ascending,
///   each once.
/// \pre `out` non-null; `query` finite with min_mm <= max_mm on each axis.
/// \detail Two boxes meet when their closed ranges overlap on all three axes (a shared face, edge
///   or corner counts). The result equals filtering every box, but only the cells the query's x
///   and y ranges meet are visited. A query wholly outside the grid's plan extent visits the
///   nearest edge cells and returns only boxes it meets. A default grid returns nothing. Safe to
///   call from several threads at once on one grid.
void structureGridCandidates(StructureGrid const& grid, StructureBox const& query,
                             std::vector<std::uint32_t>* out);

/// \brief Whether some point start_mm + direction * t with t in [0, t_max] lies in `box`
///   (closed). Pure.
/// \pre every argument finite; `t_max >= 0`; `box.min_mm <= box.max_mm` on each axis.
///   `direction` need not be unit.
/// \detail The slab test: on each axis with a non-zero direction component, t is narrowed to the
///   parameters inside [min, max]; on an axis with a zero component the start must lie in
///   [min, max]. True when the narrowed interval is non-empty. t_max = 0 tests the point start_mm
///   alone. Exact up to the rounding of the slab parameters. A caller that must not miss a
///   touching box grows the box first (clearanceAlong grows it by 1 mm per face).
[[nodiscard]] bool segmentMeetsBox(StructureBox const& box, Vec3<double> const& start_mm,
                                   Vec3<double> const& direction, double t_max);

}  // namespace unbound
