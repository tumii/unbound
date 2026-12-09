/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/plate_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace unbound::render3d {

namespace {

struct P3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

P3 operator+(P3 const& a, P3 const& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(P3 const& a, P3 const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(P3 const& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dotP(P3 const& a, P3 const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 crossP(P3 const& a, P3 const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
P3 unitOrZero(P3 const& a) {
    double const len = std::sqrt(dotP(a, a));
    return len > 0.0 ? a * (1.0 / len) : P3{};
}

P3 toP3(std::array<float, 3> const& v) {
    return {static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2])};
}

std::array<float, 3> toFloat3(P3 const& v) {
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

/// \brief The six quads of a hexahedron of corners `corner[bits]` (bit 0: `+x` side, bit 1: `+y`
///   side, bit 2: `+z` side), each counter-clockwise seen from outside.
constexpr std::array<std::array<std::size_t, 4>, 6> k_hexahedron_faces{{
    {0, 4, 6, 2},
    {1, 3, 7, 5},
    {0, 1, 5, 4},
    {2, 6, 7, 3},
    {0, 2, 3, 1},
    {4, 5, 7, 6},
}};

/// \brief The side quads' indices in `k_hexahedron_faces`: toward the previous and the next
///   column, the next row (the previous row's is `k_hexahedron_bottom_face`).
constexpr std::size_t k_hexahedron_prev_column_face = 0;
constexpr std::size_t k_hexahedron_next_column_face = 1;
constexpr std::size_t k_hexahedron_next_row_face = 3;
/// \brief The bottom (`-y`) quad's index in `k_hexahedron_faces`.
constexpr std::size_t k_hexahedron_bottom_face = 2;
/// \brief The inner (`-z`) quad's index in `k_hexahedron_faces`.
constexpr std::size_t k_hexahedron_inner_face = 4;
/// \brief The outer (`+z`) quad's index in `k_hexahedron_faces`.
constexpr std::size_t k_hexahedron_outer_face = 5;

void appendInto(EntityMeshData& into, EntityMeshData const& mesh) {
    auto const offset = static_cast<std::uint32_t>(into.vertices.size());
    into.vertices.insert(into.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    for (std::uint32_t const index : mesh.indices) into.indices.push_back(index + offset);
}

/// \brief The quad `q` (four points of a planar or near-planar face) as two triangle faces of
///   `tone`, `(q0, q1, q2)` and `(q0, q2, q3)`, wound so their normal points away from `centroid`.
void appendQuadTriangles(std::vector<FacetedFace>& faces, std::array<P3, 4> q, P3 const& centroid,
                         MeshTone tone) {
    P3 const face_normal = crossP(q[2] - q[0], q[3] - q[1]);
    P3 const face_center = (q[0] + q[1] + q[2] + q[3]) * 0.25;
    if (dotP(face_normal, face_center - centroid) < 0.0) std::reverse(q.begin(), q.end());
    faces.push_back(
        FacetedFace{.corners = {toFloat3(q[0]), toFloat3(q[1]), toFloat3(q[2])}, .tone = tone});
    faces.push_back(
        FacetedFace{.corners = {toFloat3(q[0]), toFloat3(q[2]), toFloat3(q[3])}, .tone = tone});
}

/// \brief The tones of a hexahedron's six sides, by index in `k_hexahedron_faces`.
using HexahedronTones = std::array<MeshTone, k_hexahedron_faces.size()>;

/// \brief A closed hexahedron of `corner[bits]` (bit 0: next column, bit 1: next row, bit 2:
///   outer), each side two triangles wound outward, side `f` of `k_hexahedron_faces` in `tones[f]`.
///   With `ridge_fold` the inner and outer faces split on the same diagonal, the one that makes a
///   non-planar outer face a ridge, which does not depend on the grid's direction: mirrored cells
///   fold alike.
EntityMeshData shellHexahedron(std::array<P3, 8> const& corner, HexahedronTones const& tones,
                               bool ridge_fold) {
    P3 centroid{};
    for (P3 const& c : corner) centroid = centroid + (c * (1.0 / 8.0));
    P3 const outer_normal = crossP(corner[7] - corner[4], corner[6] - corner[5]);
    bool const other_diagonal =
        ridge_fold && dotP((corner[5] + corner[6]) - (corner[4] + corner[7]), outer_normal) > 0.0;
    std::vector<FacetedFace> faces;
    for (std::size_t f = 0; f < k_hexahedron_faces.size(); ++f) {
        std::array<std::size_t, 4> q = k_hexahedron_faces[f];
        if (other_diagonal && (f == k_hexahedron_inner_face || f == k_hexahedron_outer_face)) {
            std::rotate(q.begin(), q.begin() + 1, q.end());
        }
        std::array<P3, 4> const quad{corner[q[0]], corner[q[1]], corner[q[2]], corner[q[3]]};
        appendQuadTriangles(faces, quad, centroid, tones[f]);
    }
    return buildFacetedSolid(faces);
}

/// \brief A grid of points and unit normals, row-major.
struct DrapedGrid {
    std::vector<P3> point;
    std::vector<P3> normal;
    int rows = 0;
    int cols = 0;
};

/// \brief `grid` with rows and columns swapped.
DrapedGrid transposed(DrapedGrid const& grid) {
    DrapedGrid out{.rows = grid.cols, .cols = grid.rows};
    for (int j = 0; j < grid.cols; ++j) {
        for (int i = 0; i < grid.rows; ++i) {
            auto const k = static_cast<std::size_t>((i * grid.cols) + j);
            out.point.push_back(grid.point[k]);
            out.normal.push_back(grid.normal[k]);
        }
    }
    return out;
}

/// \brief `grid` with one more row `band` from its first and from its last row: on each column,
///   the point on the chord to the neighbouring row, its normal interpolated linearly and
///   renormalised.
DrapedGrid withBandRows(DrapedGrid const& grid, double band) {
    DrapedGrid out{.rows = grid.rows + 2, .cols = grid.cols};
    auto const index = [&](int i, int j) { return static_cast<std::size_t>((i * grid.cols) + j); };
    auto const append_row = [&](int i) {
        for (int j = 0; j < grid.cols; ++j) {
            out.point.push_back(grid.point[index(i, j)]);
            out.normal.push_back(grid.normal[index(i, j)]);
        }
    };
    auto const append_band = [&](int edge, int neighbour) {
        for (int j = 0; j < grid.cols; ++j) {
            P3 const from = grid.point[index(edge, j)];
            P3 const to = grid.point[index(neighbour, j)];
            P3 const chord = to - from;
            double const share = band / std::sqrt(dotP(chord, chord));
            P3 const n = (grid.normal[index(edge, j)] * (1.0 - share)) +
                         (grid.normal[index(neighbour, j)] * share);
            out.point.push_back(from + (chord * share));
            out.normal.push_back(unitOrZero(n));
        }
    };
    append_row(0);
    append_band(0, 1);
    for (int i = 1; i + 1 < grid.rows; ++i) append_row(i);
    append_band(grid.rows - 1, grid.rows - 2);
    append_row(grid.rows - 1);
    return out;
}

/// \brief All six sides of a hexahedron in `tone`.
HexahedronTones uniformTones(MeshTone tone) {
    HexahedronTones tones{};
    tones.fill(tone);
    return tones;
}

}  // namespace

EntityMeshData buildFacetedSolid(std::span<FacetedFace const> faces) {
    EntityMeshData mesh;
    for (FacetedFace const& face : faces) {
        std::size_t const corner_count = face.corners.size();
        if (corner_count < 3) continue;
        P3 newell{};
        for (std::size_t i = 0; i < corner_count; ++i) {
            P3 const current = toP3(face.corners[i]);
            P3 const next = toP3(face.corners[(i + 1) % corner_count]);
            newell = newell + P3{(current.y - next.y) * (current.z + next.z),
                                 (current.z - next.z) * (current.x + next.x),
                                 (current.x - next.x) * (current.y + next.y)};
        }
        std::array<float, 3> const normal = toFloat3(unitOrZero(newell));
        auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
        for (std::array<float, 3> const& corner : face.corners) {
            mesh.vertices.push_back(EntityVertex{.position = corner,
                                                 .normal = normal,
                                                 .tone = static_cast<std::uint32_t>(face.tone)});
        }
        for (std::size_t k = 1; k + 1 < corner_count; ++k) {
            mesh.indices.push_back(base);
            mesh.indices.push_back(base + static_cast<std::uint32_t>(k));
            mesh.indices.push_back(base + static_cast<std::uint32_t>(k + 1));
        }
    }
    return mesh;
}

EntityMeshData buildShellPlate(ShellPlateShape const& shape) {
    int const rows = shape.rows;
    int const cols = shape.cols;
    if (rows < 2 || cols < 2) return {};
    auto const count = static_cast<std::size_t>(rows) * static_cast<std::size_t>(cols);
    if (shape.inner.size() != count || shape.normal.size() != count || !(shape.thickness > 0.0f) ||
        !(shape.standoff_half > 0.0f)) {
        return {};
    }
    if (shape.lip_edge_thickness.has_value() &&
        (!(*shape.lip_edge_thickness > 0.0f) || !(*shape.lip_edge_thickness <= shape.thickness))) {
        return {};
    }
    double const band = shape.rim_band_mm;
    bool const rimmed = band > 0.0;
    if (!(band >= 0.0) || !(shape.rim_side_band_mm >= 0.0f) ||
        (rimmed && !shape.lip_edge_thickness.has_value())) {
        return {};
    }
    auto const at = [&](std::vector<std::array<float, 3>> const& grid, int i, int j) {
        return toP3(grid[(static_cast<std::size_t>(i) * static_cast<std::size_t>(cols)) +
                         static_cast<std::size_t>(j)]);
    };
    auto const bilinear = [&](std::vector<std::array<float, 3>> const& grid, double u, double v) {
        double const fi = u * (rows - 1);
        double const fj = v * (cols - 1);
        int const i0 = std::clamp(static_cast<int>(std::floor(fi)), 0, rows - 2);
        int const j0 = std::clamp(static_cast<int>(std::floor(fj)), 0, cols - 2);
        double const du = fi - i0;
        double const dv = fj - j0;
        return (at(grid, i0, j0) * ((1.0 - du) * (1.0 - dv))) +
               (at(grid, i0, j0 + 1) * ((1.0 - du) * dv)) +
               (at(grid, i0 + 1, j0) * (du * (1.0 - dv))) + (at(grid, i0 + 1, j0 + 1) * (du * dv));
    };
    DrapedGrid grid{.rows = rows, .cols = cols};
    for (std::size_t k = 0; k < count; ++k) {
        grid.point.push_back(toP3(shape.inner[k]));
        grid.normal.push_back(toP3(shape.normal[k]));
    }
    if (rimmed) {
        double const side_band = shape.rim_side_band_mm > 0.0f ? shape.rim_side_band_mm : band;
        double const column_limit =
            shape.rim_side_band_mm > 0.0f && cols > 2 ? side_band : 2.0 * side_band;
        auto const chord = [](P3 const& p, P3 const& q) { return std::sqrt(dotP(q - p, q - p)); };
        for (int i = 0; i + 1 < rows; ++i) {
            for (int j = 0; j < cols; ++j) {
                if (chord(at(shape.inner, i, j), at(shape.inner, i + 1, j)) <= 2.0 * band)
                    return {};
            }
        }
        DrapedGrid const banded = withBandRows(grid, band);
        for (int i = 0; i < banded.rows; ++i) {
            for (int j = 0; j + 1 < cols; ++j) {
                auto const k = static_cast<std::size_t>((i * cols) + j);
                if (chord(banded.point[k], banded.point[k + 1]) <= column_limit) return {};
            }
        }
        grid = transposed(withBandRows(transposed(banded), side_band));
    }
    double const thickness = shape.thickness;
    bool const bevelled = shape.lip_edge_thickness.has_value();
    double const edge_thickness =
        bevelled ? static_cast<double>(*shape.lip_edge_thickness) : thickness;
    EntityMeshData mesh;
    auto const layer = [&](DrapedGrid const& drape, bool inner_layer) {
        int const last_row = drape.rows - 1;
        int const last_col = drape.cols - 1;
        for (int i = 0; i < last_row; ++i) {
            for (int j = 0; j < last_col; ++j) {
                std::array<P3, 8> corner{};
                for (std::size_t bits = 0; bits < corner.size(); ++bits) {
                    int const row = i + ((bits & 2U) != 0U ? 1 : 0);
                    int const col = j + ((bits & 1U) != 0U ? 1 : 0);
                    bool const tapered = inner_layer && (rimmed ? row == 0 || row == last_row ||
                                                                      col == 0 || col == last_col
                                                                : row == 0);
                    double const outer_thickness = tapered ? edge_thickness : thickness;
                    std::size_t const index =
                        (static_cast<std::size_t>(row) * static_cast<std::size_t>(drape.cols)) +
                        static_cast<std::size_t>(col);
                    corner[bits] =
                        drape.point[index] +
                        (drape.normal[index] * ((bits & 4U) != 0U ? outer_thickness : 0.0));
                }
                HexahedronTones tones = uniformTones(shape.tone);
                if (inner_layer && shape.underside_tone.has_value()) {
                    tones[k_hexahedron_inner_face] = *shape.underside_tone;
                }
                if (inner_layer && rimmed) {
                    bool const first_row = i == 0;
                    bool const end_row = i + 1 == last_row;
                    bool const first_col = j == 0;
                    bool const end_col = j + 1 == last_col;
                    if (first_row) tones[k_hexahedron_bottom_face] = shape.lip_tone;
                    if (end_row) tones[k_hexahedron_next_row_face] = shape.lip_tone;
                    if (first_col) tones[k_hexahedron_prev_column_face] = shape.lip_tone;
                    if (end_col) tones[k_hexahedron_next_column_face] = shape.lip_tone;
                    if (first_row || end_row || first_col || end_col) {
                        tones[k_hexahedron_outer_face] = shape.lip_tone;
                        if (shape.underside_tone.has_value()) {
                            tones[k_hexahedron_inner_face] = shape.lip_tone;
                        }
                    }
                } else if (inner_layer && i == 0) {
                    tones[bevelled ? k_hexahedron_outer_face : k_hexahedron_bottom_face] =
                        shape.lip_tone;
                }
                appendInto(mesh, shellHexahedron(corner, tones, rimmed));
            }
        }
    };
    layer(grid, true);
    double const inset = shape.inset;
    if (shape.double_layer) {
        DrapedGrid outer{.rows = rows, .cols = cols};
        for (int i = 0; i < rows; ++i) {
            double const u = inset + ((1.0 - (2.0 * inset)) * i / (rows - 1));
            for (int j = 0; j < cols; ++j) {
                double const v = inset + ((1.0 - (2.0 * inset)) * j / (cols - 1));
                P3 const n = unitOrZero(bilinear(shape.normal, u, v));
                outer.normal.push_back(n);
                outer.point.push_back(bilinear(shape.inner, u, v) +
                                      (n * (thickness + shape.layer_gap)));
            }
        }
        layer(outer, false);
    }
    if (shape.standoff > 0.0f) {
        double const half = shape.standoff_half;
        for (auto const [u, v] :
             {std::pair{inset, inset}, std::pair{inset, 1.0 - inset}, std::pair{1.0 - inset, inset},
              std::pair{1.0 - inset, 1.0 - inset}}) {
            P3 const base = bilinear(shape.inner, u, v);
            P3 const n = unitOrZero(bilinear(shape.normal, u, v));
            P3 const along_row = bilinear(shape.inner, u, std::min(1.0, v + 0.5)) -
                                 bilinear(shape.inner, u, std::max(0.0, v - 0.5));
            P3 const side = unitOrZero(along_row - (n * dotP(along_row, n)));
            P3 const other = crossP(n, side);
            std::array<P3, 8> corner{};
            for (std::size_t bits = 0; bits < corner.size(); ++bits) {
                double const a = (bits & 1U) != 0U ? half : -half;
                double const b = (bits & 2U) != 0U ? half : -half;
                double const c = (bits & 4U) != 0U ? 0.0 : -static_cast<double>(shape.standoff);
                corner[bits] = base + (side * a) + (other * b) + (n * c);
            }
            appendInto(mesh, shellHexahedron(corner, uniformTones(shape.standoff_tone), false));
        }
    }
    return mesh;
}

}  // namespace unbound::render3d
