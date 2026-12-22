/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_grid.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_sphere.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

namespace {

/// \brief The clamped cell index of `v` along one axis: clamp(floor((v - origin) / cell_mm), 0,
///   cells - 1).
/// \pre `cells >= 1`, `cell_mm > 0`.
std::int32_t cellOf(double v, double origin, double cell_mm, std::int32_t cells) {
    double const f = std::floor((v - origin) / cell_mm);
    if (!(f > 0.0)) return 0;
    if (f >= static_cast<double>(cells - 1)) return cells - 1;
    return static_cast<std::int32_t>(f);
}

/// \brief Whether the closed boxes `a` and `b` overlap on all three axes.
bool boxesMeet(StructureBox const& a, StructureBox const& b) {
    return a.min_mm.x <= b.max_mm.x && b.min_mm.x <= a.max_mm.x && a.min_mm.y <= b.max_mm.y &&
           b.min_mm.y <= a.max_mm.y && a.min_mm.z <= b.max_mm.z && b.min_mm.z <= a.max_mm.z;
}

/// \brief Narrows `[t_enter, t_exit]` to the parameters at which `start + direction * t` lies in
///   `[lo, hi]` on one axis; a zero `direction` keeps the interval only if `start` is in it.
bool narrowSlab(double start, double direction, double lo, double hi, double& t_enter,
                double& t_exit) {
    if (direction == 0.0) return start >= lo && start <= hi;
    double const t_a = (lo - start) / direction;
    double const t_b = (hi - start) / direction;
    t_enter = std::max(t_enter, std::min(t_a, t_b));
    t_exit = std::min(t_exit, std::max(t_a, t_b));
    return t_enter <= t_exit;
}

}  // namespace

StructureBox structureGridBox(StructurePrimitive const& s) {
    BoundingSphere const sphere = boundingSphere(s);
    double const reach = sphere.radius.numerical_value_in(mm) + k_structure_grid_box_pad_mm;
    Vec3<double> const c{sphere.center.x.numerical_value_in(mm),
                         sphere.center.y.numerical_value_in(mm),
                         sphere.center.z.numerical_value_in(mm)};
    double const pad = k_structure_grid_box_pad_mm;
    StructureBounds const bounds = structureBounds(s);
    return {
        {std::max(c.x - reach, bounds.min_mm.x - pad), std::max(c.y - reach, bounds.min_mm.y - pad),
         std::max(c.z - reach, bounds.min_mm.z - pad)},
        {std::min(c.x + reach, bounds.max_mm.x + pad), std::min(c.y + reach, bounds.max_mm.y + pad),
         std::min(c.z + reach, bounds.max_mm.z + pad)}};
}

StructureGrid buildStructureGrid(std::span<StructurePrimitive const> structures) {
    StructureGrid grid;
    if (structures.empty()) return grid;
    grid.boxes.reserve(structures.size());
    for (StructurePrimitive const& s : structures) grid.boxes.push_back(structureGridBox(s));

    double min_x = grid.boxes.front().min_mm.x;
    double min_y = grid.boxes.front().min_mm.y;
    double max_x = grid.boxes.front().max_mm.x;
    double max_y = grid.boxes.front().max_mm.y;
    for (StructureBox const& box : grid.boxes) {
        min_x = std::min(min_x, box.min_mm.x);
        min_y = std::min(min_y, box.min_mm.y);
        max_x = std::max(max_x, box.max_mm.x);
        max_y = std::max(max_y, box.max_mm.y);
    }
    grid.origin_x_mm = min_x;
    grid.origin_y_mm = min_y;
    double const extent = std::max(max_x - min_x, max_y - min_y);
    grid.cell_mm = std::max(k_structure_grid_cell_mm,
                            extent / static_cast<double>(k_structure_grid_max_cells));
    auto const cells_along = [&](double span_mm) {
        double const n = std::ceil(span_mm / grid.cell_mm);
        if (!(n > 1.0)) return std::int32_t{1};
        if (n >= static_cast<double>(k_structure_grid_max_cells)) return k_structure_grid_max_cells;
        return static_cast<std::int32_t>(n);
    };
    grid.cells_x = cells_along(max_x - min_x);
    grid.cells_y = cells_along(max_y - min_y);

    std::size_t const n = grid.boxes.size();
    std::vector<std::int32_t> last_x(n);
    std::vector<std::int32_t> last_y(n);
    grid.first_cell_x.resize(n);
    grid.first_cell_y.resize(n);
    std::size_t const cell_count =
        static_cast<std::size_t>(grid.cells_x) * static_cast<std::size_t>(grid.cells_y);
    grid.cell_offsets.assign(cell_count + 1, 0);
    for (std::size_t i = 0; i < n; ++i) {
        StructureBox const& box = grid.boxes[i];
        grid.first_cell_x[i] = cellOf(box.min_mm.x, grid.origin_x_mm, grid.cell_mm, grid.cells_x);
        grid.first_cell_y[i] = cellOf(box.min_mm.y, grid.origin_y_mm, grid.cell_mm, grid.cells_y);
        last_x[i] = cellOf(box.max_mm.x, grid.origin_x_mm, grid.cell_mm, grid.cells_x);
        last_y[i] = cellOf(box.max_mm.y, grid.origin_y_mm, grid.cell_mm, grid.cells_y);
        for (std::int32_t cy = grid.first_cell_y[i]; cy <= last_y[i]; ++cy) {
            for (std::int32_t cx = grid.first_cell_x[i]; cx <= last_x[i]; ++cx) {
                ++grid.cell_offsets[static_cast<std::size_t>(cy) *
                                        static_cast<std::size_t>(grid.cells_x) +
                                    static_cast<std::size_t>(cx) + 1];
            }
        }
    }
    for (std::size_t c = 0; c < cell_count; ++c) grid.cell_offsets[c + 1] += grid.cell_offsets[c];
    grid.cell_ids.resize(grid.cell_offsets.back());
    std::vector<std::uint32_t> cursor(grid.cell_offsets.begin(), grid.cell_offsets.end() - 1);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::int32_t cy = grid.first_cell_y[i]; cy <= last_y[i]; ++cy) {
            for (std::int32_t cx = grid.first_cell_x[i]; cx <= last_x[i]; ++cx) {
                std::size_t const c =
                    static_cast<std::size_t>(cy) * static_cast<std::size_t>(grid.cells_x) +
                    static_cast<std::size_t>(cx);
                grid.cell_ids[cursor[c]++] = static_cast<std::uint32_t>(i);
            }
        }
    }
    return grid;
}

bool structureGridCovers(StructureGrid const& grid, std::size_t structure_count) {
    return grid.boxes.size() == structure_count;
}

void structureGridCandidates(StructureGrid const& grid, StructureBox const& query,
                             std::vector<std::uint32_t>* out) {
    out->clear();
    if (grid.boxes.empty()) return;
    std::int32_t const qx0 = cellOf(query.min_mm.x, grid.origin_x_mm, grid.cell_mm, grid.cells_x);
    std::int32_t const qy0 = cellOf(query.min_mm.y, grid.origin_y_mm, grid.cell_mm, grid.cells_y);
    std::int32_t const qx1 = cellOf(query.max_mm.x, grid.origin_x_mm, grid.cell_mm, grid.cells_x);
    std::int32_t const qy1 = cellOf(query.max_mm.y, grid.origin_y_mm, grid.cell_mm, grid.cells_y);
    for (std::int32_t cy = qy0; cy <= qy1; ++cy) {
        for (std::int32_t cx = qx0; cx <= qx1; ++cx) {
            std::size_t const c =
                static_cast<std::size_t>(cy) * static_cast<std::size_t>(grid.cells_x) +
                static_cast<std::size_t>(cx);
            for (std::uint32_t k = grid.cell_offsets[c]; k < grid.cell_offsets[c + 1]; ++k) {
                std::uint32_t const id = grid.cell_ids[k];
                if (std::max(qx0, grid.first_cell_x[id]) != cx) continue;
                if (std::max(qy0, grid.first_cell_y[id]) != cy) continue;
                if (boxesMeet(grid.boxes[id], query)) out->push_back(id);
            }
        }
    }
    std::sort(out->begin(), out->end());
}

bool segmentMeetsBox(StructureBox const& box, Vec3<double> const& start_mm,
                     Vec3<double> const& direction, double t_max) {
    double t_enter = 0.0;
    double t_exit = t_max;
    return narrowSlab(start_mm.x, direction.x, box.min_mm.x, box.max_mm.x, t_enter, t_exit) &&
           narrowSlab(start_mm.y, direction.y, box.min_mm.y, box.max_mm.y, t_enter, t_exit) &&
           narrowSlab(start_mm.z, direction.z, box.min_mm.z, box.max_mm.z, t_enter, t_exit);
}

}  // namespace unbound
