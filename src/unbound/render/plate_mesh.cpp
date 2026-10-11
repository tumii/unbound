#include "src/unbound/render/plate_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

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
/// \brief The top (`+y`) quad's index in `k_hexahedron_faces`.
constexpr std::size_t k_hexahedron_top_face = 3;

void appendInto(EntityMeshData& into, EntityMeshData const& mesh) {
    auto const offset = static_cast<std::uint32_t>(into.vertices.size());
    into.vertices.insert(into.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    for (std::uint32_t const index : mesh.indices) into.indices.push_back(index + offset);
}

/// \brief Quad `q` of `corner` reordered so that its diagonals' cross product points away from
///   `centroid`.
std::array<std::size_t, 4> outwardQuad(std::array<P3, 8> const& corner,
                                       std::array<std::size_t, 4> q, P3 const& centroid) {
    P3 const face_normal = crossP(corner[q[2]] - corner[q[0]], corner[q[3]] - corner[q[1]]);
    P3 const face_center = (corner[q[0]] + corner[q[1]] + corner[q[2]] + corner[q[3]]) * 0.25;
    if (dotP(face_normal, face_center - centroid) < 0.0) std::reverse(q.begin(), q.end());
    return q;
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

EntityMeshData buildSurfaceChevron(SurfaceChevron const& chevron) {
    if (!(chevron.width > 0.0f) || !(chevron.length > 0.0f) || !(chevron.thickness > 0.0f) ||
        !(chevron.lift >= 0.0f) || !(chevron.point_share >= 0.0f) ||
        !(chevron.point_share <= 0.5f)) {
        return {};
    }
    P3 const tip = toP3(chevron.tip);
    P3 const toward = toP3(chevron.toward);
    P3 const normal = toP3(chevron.normal);
    P3 const across = crossP(normal, toward);
    double const length = chevron.length;
    double const point_depth = static_cast<double>(chevron.point_share) * length;
    double const half_width = static_cast<double>(chevron.width) / 2.0;
    auto const point = [&](double a, double y, bool outer) {
        double const n = (static_cast<double>(chevron.lift) * (-y / length)) +
                         (outer ? chevron.thickness : 0.0f);
        return tip + (across * a) + (toward * y) + (normal * n);
    };
    EntityMeshData mesh;
    for (double const side : {1.0, -1.0}) {
        std::array<P3, 8> corner{};
        for (std::size_t bits = 0; bits < corner.size(); ++bits) {
            bool const at_end = (bits & 1U) != 0U;
            bool const leading = (bits & 2U) != 0U;
            bool const outer = (bits & 4U) != 0U;
            double const a = at_end ? side * half_width : 0.0;
            double const y = (at_end ? -point_depth : 0.0) - (leading ? 0.0 : length - point_depth);
            corner[bits] = point(a, y, outer);
        }
        P3 centroid{};
        for (P3 const& c : corner) centroid = centroid + (c * (1.0 / 8.0));
        std::array<FacetedFace, 6> faces{};
        for (std::size_t f = 0; f < k_hexahedron_faces.size(); ++f) {
            std::array<std::size_t, 4> q = k_hexahedron_faces[f];
            P3 const face_normal = crossP(corner[q[1]] - corner[q[0]], corner[q[2]] - corner[q[0]]);
            P3 const face_center =
                (corner[q[0]] + corner[q[1]] + corner[q[2]] + corner[q[3]]) * 0.25;
            if (dotP(face_normal, face_center - centroid) < 0.0) std::reverse(q.begin(), q.end());
            for (std::size_t const index : q) faces[f].corners.push_back(toFloat3(corner[index]));
            bool const trailing = f == k_hexahedron_bottom_face;
            faces[f].tone = trailing ? chevron.lip_tone : chevron.tone;
        }
        appendInto(mesh, buildFacetedSolid(faces));
    }
    return mesh;
}

EntityMeshData buildDrapedChevron(DrapedChevron const& chevron) {
    std::size_t const columns = chevron.leading.size();
    if (columns < 3 || columns % 2 == 0 || chevron.trailing.size() != columns ||
        chevron.leading_normal.size() != columns || chevron.trailing_normal.size() != columns ||
        !(chevron.thickness > 0.0f)) {
        return {};
    }
    double const thickness = chevron.thickness;
    auto const corner_at = [&](std::size_t column, bool trailing, bool outer) {
        P3 const inner = toP3(trailing ? chevron.trailing[column] : chevron.leading[column]);
        if (!outer) return inner;
        P3 const normal =
            toP3(trailing ? chevron.trailing_normal[column] : chevron.leading_normal[column]);
        return inner + (normal * thickness);
    };
    EntityMeshData mesh;
    for (std::size_t m = 0; m + 1 < columns; ++m) {
        std::array<P3, 8> corner{};
        for (std::size_t bits = 0; bits < corner.size(); ++bits) {
            corner[bits] = corner_at(m + (bits & 1U), (bits & 2U) != 0U, (bits & 4U) != 0U);
        }
        P3 centroid{};
        for (P3 const& c : corner) centroid = centroid + (c * (1.0 / 8.0));
        std::array<FacetedFace, 12> faces{};
        for (std::size_t f = 0; f < k_hexahedron_faces.size(); ++f) {
            std::array<std::size_t, 4> const q =
                outwardQuad(corner, k_hexahedron_faces[f], centroid);
            MeshTone const tone = f == k_hexahedron_top_face ? chevron.lip_tone : chevron.tone;
            faces[2 * f].corners = {toFloat3(corner[q[0]]), toFloat3(corner[q[1]]),
                                    toFloat3(corner[q[2]])};
            faces[(2 * f) + 1].corners = {toFloat3(corner[q[0]]), toFloat3(corner[q[2]]),
                                          toFloat3(corner[q[3]])};
            faces[2 * f].tone = tone;
            faces[(2 * f) + 1].tone = tone;
        }
        appendInto(mesh, buildFacetedSolid(faces));
    }
    return mesh;
}

}  // namespace unbound::render3d
