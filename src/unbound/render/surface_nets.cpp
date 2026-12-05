/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/surface_nets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unbound::render3d {

namespace {

/// \brief The corner offsets of a cell, bit `a` of the index the offset along axis `a`.
constexpr std::array<std::array<int, 3>, 8> k_cell_corners{
    {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}, {0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {1, 1, 1}}};

/// \brief The twelve edges of a cell as pairs of `k_cell_corners` indices.
constexpr std::array<std::array<int, 2>, 12> k_cell_edges{{{0, 1},
                                                           {2, 3},
                                                           {4, 5},
                                                           {6, 7},
                                                           {0, 2},
                                                           {1, 3},
                                                           {4, 6},
                                                           {5, 7},
                                                           {0, 4},
                                                           {1, 5},
                                                           {2, 6},
                                                           {3, 7}}};

/// \brief Marks a cell without a vertex.
constexpr std::uint32_t k_no_vertex = std::numeric_limits<std::uint32_t>::max();

/// \brief The point of grid position `(i, j, k)` (fractional allowed) in millimetres.
[[nodiscard]] std::array<double, 3> gridPoint(SurfaceNetsGrid const& grid, double i, double j,
                                              double k) {
    return {grid.min_mm[0] + (grid.cell_mm * i), grid.min_mm[1] + (grid.cell_mm * j),
            grid.min_mm[2] + (grid.cell_mm * k)};
}

/// \brief The vertex of cell `(i, j, k)` from its eight corner values `v` (indexed as
///   `k_cell_corners`), or false in `out`'s place when no corner differs in sign.
/// \detail The mean of the linear zero crossings on the sign-changing edges, with the unit
///   central-difference normal of `sdf` there (step `cell_mm / 2`; `(0, 0, 1)` where it vanishes).
[[nodiscard]] bool cellVertex(std::function<double(std::array<double, 3>)> const& sdf,
                              SurfaceNetsGrid const& grid, MeshTone tone, int i, int j, int k,
                              std::array<double, 8> const& v, EntityVertex& out) {
    int inside = 0;
    for (double const value : v) {
        if (value < 0.0) ++inside;
    }
    if (inside == 0 || inside == 8) return false;
    std::array<double, 3> sum{};
    int crossings = 0;
    for (std::array<int, 2> const& edge : k_cell_edges) {
        double const va = v[static_cast<std::size_t>(edge[0])];
        double const vb = v[static_cast<std::size_t>(edge[1])];
        if ((va < 0.0) == (vb < 0.0)) continue;
        double const t = va / (va - vb);
        std::array<int, 3> const& a = k_cell_corners[static_cast<std::size_t>(edge[0])];
        std::array<int, 3> const& b = k_cell_corners[static_cast<std::size_t>(edge[1])];
        for (std::size_t axis = 0; axis < 3; ++axis) {
            sum[axis] += a[axis] + (t * (b[axis] - a[axis]));
        }
        ++crossings;
    }
    std::array<double, 3> const p = gridPoint(grid, i + (sum[0] / crossings),
                                              j + (sum[1] / crossings), k + (sum[2] / crossings));
    std::array<double, 3> gradient{};
    double const step = grid.cell_mm * 0.5;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        std::array<double, 3> ahead = p;
        std::array<double, 3> behind = p;
        ahead[axis] += step;
        behind[axis] -= step;
        gradient[axis] = sdf(ahead) - sdf(behind);
    }
    double const length = std::sqrt((gradient[0] * gradient[0]) + (gradient[1] * gradient[1]) +
                                    (gradient[2] * gradient[2]));
    std::array<float, 3> normal{0.0f, 0.0f, 1.0f};
    if (length > 0.0 && std::isfinite(length)) {
        normal = {static_cast<float>(gradient[0] / length),
                  static_cast<float>(gradient[1] / length),
                  static_cast<float>(gradient[2] / length)};
    }
    out = EntityVertex{
        .position = {static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])},
        .normal = normal,
        .tone = static_cast<std::uint32_t>(tone)};
    return true;
}

/// \brief Appends the quad of one sign-changing edge as two triangles, counter-clockwise seen
///   from the outside.
/// \param quad The four cell vertices around the edge in the fixed order (-u -w, +u -w, +u +w,
///   -u +w) of the cell offsets.
/// \param start_inside Whether the edge's start corner is inside; an outside start flips the
///   winding.
void emitQuad(EntityMeshData& mesh, std::array<std::uint32_t, 4> quad, bool start_inside) {
    if (!start_inside) std::swap(quad[1], quad[3]);
    for (std::uint32_t const index : {quad[0], quad[1], quad[2], quad[0], quad[2], quad[3]}) {
        mesh.indices.push_back(index);
    }
}

/// \brief Whether the edge from `at` along `axis` has four cells around it inside the grid.
[[nodiscard]] bool edgeHasFourCells(SurfaceNetsGrid const& grid, std::array<int, 3> const& at,
                                    std::size_t axis) {
    std::size_t const u = (axis + 1) % 3;
    std::size_t const w = (axis + 2) % 3;
    if (at[axis] >= grid.cells[axis]) return false;
    if (at[u] < 1 || at[u] >= grid.cells[u]) return false;
    return at[w] >= 1 && at[w] < grid.cells[w];
}

/// \brief The linear index of cell `(i, j, k)`.
[[nodiscard]] std::uint64_t cellKey(SurfaceNetsGrid const& grid, std::array<int, 3> const& c) {
    return static_cast<std::uint64_t>(c[0]) +
           (static_cast<std::uint64_t>(grid.cells[0]) *
            (static_cast<std::uint64_t>(c[1]) +
             (static_cast<std::uint64_t>(grid.cells[1]) * static_cast<std::uint64_t>(c[2]))));
}

/// \brief The linear index of corner `(i, j, k)`.
[[nodiscard]] std::uint64_t cornerKey(SurfaceNetsGrid const& grid, int i, int j, int k) {
    return static_cast<std::uint64_t>(i) +
           (static_cast<std::uint64_t>(grid.cells[0] + 1) *
            (static_cast<std::uint64_t>(j) +
             (static_cast<std::uint64_t>(grid.cells[1] + 1) * static_cast<std::uint64_t>(k))));
}

}  // namespace

EntityMeshData buildSurfaceNets(std::function<double(std::array<double, 3>)> const& sdf,
                                SurfaceNetsGrid const& grid, MeshTone tone) {
    std::array<int, 3> const corners{grid.cells[0] + 1, grid.cells[1] + 1, grid.cells[2] + 1};
    auto const corner_index = [&](int i, int j, int k) {
        return static_cast<std::size_t>(cornerKey(grid, i, j, k));
    };
    auto const cell_index = [&](int i, int j, int k) {
        return static_cast<std::size_t>(cellKey(grid, {i, j, k}));
    };

    std::vector<double> values(static_cast<std::size_t>(corners[0]) *
                               static_cast<std::size_t>(corners[1]) *
                               static_cast<std::size_t>(corners[2]));
    for (int k = 0; k < corners[2]; ++k) {
        for (int j = 0; j < corners[1]; ++j) {
            for (int i = 0; i < corners[0]; ++i) {
                values[corner_index(i, j, k)] = sdf(gridPoint(grid, i, j, k));
            }
        }
    }

    EntityMeshData mesh;
    std::vector<std::uint32_t> cell_vertex(static_cast<std::size_t>(grid.cells[0]) *
                                               static_cast<std::size_t>(grid.cells[1]) *
                                               static_cast<std::size_t>(grid.cells[2]),
                                           k_no_vertex);
    for (int k = 0; k < grid.cells[2]; ++k) {
        for (int j = 0; j < grid.cells[1]; ++j) {
            for (int i = 0; i < grid.cells[0]; ++i) {
                std::array<double, 8> v{};
                for (std::size_t c = 0; c < k_cell_corners.size(); ++c) {
                    v[c] = values[corner_index(i + k_cell_corners[c][0], j + k_cell_corners[c][1],
                                               k + k_cell_corners[c][2])];
                }
                EntityVertex vertex;
                if (!cellVertex(sdf, grid, tone, i, j, k, v, vertex)) continue;
                cell_vertex[cell_index(i, j, k)] = static_cast<std::uint32_t>(mesh.vertices.size());
                mesh.vertices.push_back(vertex);
            }
        }
    }

    for (std::size_t axis = 0; axis < 3; ++axis) {
        std::size_t const u = (axis + 1) % 3;
        std::size_t const w = (axis + 2) % 3;
        for (int k = 0; k < corners[2]; ++k) {
            for (int j = 0; j < corners[1]; ++j) {
                for (int i = 0; i < corners[0]; ++i) {
                    std::array<int, 3> const at{i, j, k};
                    if (!edgeHasFourCells(grid, at, axis)) continue;
                    std::array<int, 3> end = at;
                    end[axis] += 1;
                    bool const start_inside = values[corner_index(i, j, k)] < 0.0;
                    bool const end_inside = values[corner_index(end[0], end[1], end[2])] < 0.0;
                    if (start_inside == end_inside) continue;
                    auto const vertex_of = [&](int du, int dw) {
                        std::array<int, 3> cell = at;
                        cell[u] -= du;
                        cell[w] -= dw;
                        return cell_vertex[cell_index(cell[0], cell[1], cell[2])];
                    };
                    emitQuad(mesh,
                             {vertex_of(1, 1), vertex_of(0, 1), vertex_of(0, 0), vertex_of(1, 0)},
                             start_inside);
                }
            }
        }
    }
    return mesh;
}

EntityMeshData buildSurfaceNetsBand(std::function<double(std::array<double, 3>)> const& sdf,
                                    SurfaceNetsGrid const& grid, double lipschitz, MeshTone tone) {
    constexpr int k_brick = k_surface_nets_brick_cells;
    std::array<int, 3> bricks{};
    for (std::size_t a = 0; a < 3; ++a) bricks[a] = (grid.cells[a] + k_brick - 1) / k_brick;
    auto const extent = [&](std::size_t axis, int b) {
        return std::min(k_brick, grid.cells[axis] - (b * k_brick));
    };
    std::vector<char> kept(static_cast<std::size_t>(bricks[0]) *
                           static_cast<std::size_t>(bricks[1]) *
                           static_cast<std::size_t>(bricks[2]));
    auto const brick_index = [&](int bi, int bj, int bk) {
        return static_cast<std::size_t>(bi) +
               (static_cast<std::size_t>(bricks[0]) *
                (static_cast<std::size_t>(bj) +
                 (static_cast<std::size_t>(bricks[1]) * static_cast<std::size_t>(bk))));
    };

    std::unordered_map<std::uint64_t, double> corner_value;
    for (int bk = 0; bk < bricks[2]; ++bk) {
        for (int bj = 0; bj < bricks[1]; ++bj) {
            for (int bi = 0; bi < bricks[0]; ++bi) {
                std::array<int, 3> const n{extent(0, bi), extent(1, bj), extent(2, bk)};
                std::array<double, 3> const centre =
                    gridPoint(grid, (bi * k_brick) + (0.5 * n[0]), (bj * k_brick) + (0.5 * n[1]),
                              (bk * k_brick) + (0.5 * n[2]));
                double const half_diagonal =
                    grid.cell_mm * 0.5 *
                    std::sqrt(static_cast<double>((n[0] * n[0]) + (n[1] * n[1]) + (n[2] * n[2])));
                if (std::abs(sdf(centre)) > lipschitz * half_diagonal) continue;
                kept[brick_index(bi, bj, bk)] = 1;
                for (int k = bk * k_brick; k <= (bk * k_brick) + n[2]; ++k) {
                    for (int j = bj * k_brick; j <= (bj * k_brick) + n[1]; ++j) {
                        for (int i = bi * k_brick; i <= (bi * k_brick) + n[0]; ++i) {
                            auto const [it, inserted] =
                                corner_value.try_emplace(cornerKey(grid, i, j, k), 0.0);
                            if (inserted) it->second = sdf(gridPoint(grid, i, j, k));
                        }
                    }
                }
            }
        }
    }

    EntityMeshData mesh;
    std::unordered_map<std::uint64_t, std::uint32_t> cell_vertex;
    auto const for_kept_cells = [&](auto&& visit) {
        for (int bk = 0; bk < bricks[2]; ++bk) {
            for (int bj = 0; bj < bricks[1]; ++bj) {
                for (int bi = 0; bi < bricks[0]; ++bi) {
                    if (kept[brick_index(bi, bj, bk)] == 0) continue;
                    for (int k = bk * k_brick; k < (bk * k_brick) + extent(2, bk); ++k) {
                        for (int j = bj * k_brick; j < (bj * k_brick) + extent(1, bj); ++j) {
                            for (int i = bi * k_brick; i < (bi * k_brick) + extent(0, bi); ++i) {
                                visit(i, j, k);
                            }
                        }
                    }
                }
            }
        }
    };
    for_kept_cells([&](int i, int j, int k) {
        std::array<double, 8> v{};
        for (std::size_t c = 0; c < k_cell_corners.size(); ++c) {
            v[c] = corner_value.at(cornerKey(grid, i + k_cell_corners[c][0],
                                             j + k_cell_corners[c][1], k + k_cell_corners[c][2]));
        }
        EntityVertex vertex;
        if (!cellVertex(sdf, grid, tone, i, j, k, v, vertex)) return;
        cell_vertex.emplace(cellKey(grid, {i, j, k}),
                            static_cast<std::uint32_t>(mesh.vertices.size()));
        mesh.vertices.push_back(vertex);
    });

    for (std::size_t axis = 0; axis < 3; ++axis) {
        std::size_t const u = (axis + 1) % 3;
        std::size_t const w = (axis + 2) % 3;
        for_kept_cells([&](int i, int j, int k) {
            std::array<int, 3> const at{i, j, k};
            if (!edgeHasFourCells(grid, at, axis)) return;
            std::array<int, 3> end = at;
            end[axis] += 1;
            bool const start_inside = corner_value.at(cornerKey(grid, i, j, k)) < 0.0;
            bool const end_inside = corner_value.at(cornerKey(grid, end[0], end[1], end[2])) < 0.0;
            if (start_inside == end_inside) return;
            auto const vertex_of = [&](int du, int dw) {
                std::array<int, 3> cell = at;
                cell[u] -= du;
                cell[w] -= dw;
                return cell_vertex.at(cellKey(grid, cell));
            };
            emitQuad(mesh, {vertex_of(1, 1), vertex_of(0, 1), vertex_of(0, 0), vertex_of(1, 0)},
                     start_inside);
        });
    }
    return mesh;
}

}  // namespace unbound::render3d
