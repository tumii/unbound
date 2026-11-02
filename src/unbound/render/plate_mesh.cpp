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
EntityMeshData shellHexahedron(std::array<P3, 8> const& corner, HexahedronTones const& tones) {
    P3 centroid{};
    for (P3 const& c : corner) centroid = centroid + (c * (1.0 / 8.0));
    std::vector<FacetedFace> faces;
    for (std::size_t f = 0; f < k_hexahedron_faces.size(); ++f) {
        std::array<std::size_t, 4> const& q = k_hexahedron_faces[f];
        std::array<P3, 4> const quad{corner[q[0]], corner[q[1]], corner[q[2]], corner[q[3]]};
        appendQuadTriangles(faces, quad, centroid, tones[f]);
    }
    return buildFacetedSolid(faces);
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
    double const thickness = shape.thickness;
    bool const bevelled = shape.lip_edge_thickness.has_value();
    double const row_zero_thickness =
        bevelled ? static_cast<double>(*shape.lip_edge_thickness) : thickness;
    EntityMeshData mesh;
    auto const layer = [&](std::vector<P3> const& point, std::vector<P3> const& normal,
                           bool inner_layer) {
        for (int i = 0; i + 1 < rows; ++i) {
            for (int j = 0; j + 1 < cols; ++j) {
                std::array<P3, 8> corner{};
                for (std::size_t bits = 0; bits < corner.size(); ++bits) {
                    std::size_t const index =
                        (static_cast<std::size_t>(i + ((bits & 2U) != 0U ? 1 : 0)) *
                         static_cast<std::size_t>(cols)) +
                        static_cast<std::size_t>(j + ((bits & 1U) != 0U ? 1 : 0));
                    bool const tapered = inner_layer && i == 0 && (bits & 2U) == 0U;
                    double const outer_thickness = tapered ? row_zero_thickness : thickness;
                    corner[bits] = point[index] +
                                   (normal[index] * ((bits & 4U) != 0U ? outer_thickness : 0.0));
                }
                HexahedronTones tones = uniformTones(shape.tone);
                if (inner_layer && shape.underside_tone.has_value()) {
                    tones[k_hexahedron_inner_face] = *shape.underside_tone;
                }
                if (inner_layer && i == 0) {
                    tones[bevelled ? k_hexahedron_outer_face : k_hexahedron_bottom_face] =
                        shape.lip_tone;
                }
                appendInto(mesh, shellHexahedron(corner, tones));
            }
        }
    };
    std::vector<P3> inner_points;
    std::vector<P3> inner_normals;
    for (std::size_t k = 0; k < count; ++k) {
        inner_points.push_back(toP3(shape.inner[k]));
        inner_normals.push_back(toP3(shape.normal[k]));
    }
    layer(inner_points, inner_normals, true);
    double const inset = shape.inset;
    if (shape.double_layer) {
        std::vector<P3> outer_points;
        std::vector<P3> outer_normals;
        for (int i = 0; i < rows; ++i) {
            double const u = inset + ((1.0 - (2.0 * inset)) * i / (rows - 1));
            for (int j = 0; j < cols; ++j) {
                double const v = inset + ((1.0 - (2.0 * inset)) * j / (cols - 1));
                P3 const n = unitOrZero(bilinear(shape.normal, u, v));
                outer_normals.push_back(n);
                outer_points.push_back(bilinear(shape.inner, u, v) +
                                       (n * (thickness + shape.layer_gap)));
            }
        }
        layer(outer_points, outer_normals, false);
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
            appendInto(mesh, shellHexahedron(corner, uniformTones(shape.standoff_tone)));
        }
    }
    return mesh;
}

}  // namespace unbound::render3d
