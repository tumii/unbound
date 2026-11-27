#include "src/unbound/render/structure_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::render3d {

namespace {

struct Vec3d {
    double x = 0.0, y = 0.0, z = 0.0;
};

Vec3d operator-(Vec3d const& a, Vec3d const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3d operator+(Vec3d const& a, Vec3d const& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3d operator*(Vec3d const& v, double s) { return {v.x * s, v.y * s, v.z * s}; }
Vec3d cross(Vec3d const& a, Vec3d const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dot(Vec3d const& a, Vec3d const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec3d normalize(Vec3d const& v) {
    double const len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-9) return {0.0, 0.0, 1.0};
    return {v.x / len, v.y / len, v.z / len};
}

// Perpendicular distance from `p` to the infinite line through `a`, `b`
// (mm). Affine across a planar polygon, so a linear interpolation of this
// value at the polygon's vertices is exact at every interior point.
double distToLine(Vec3d const& p, Vec3d const& a, Vec3d const& b) {
    Vec3d const ab = b - a;
    double const len2 = dot(ab, ab);
    if (len2 < 1e-12) return std::sqrt(dot(p - a, p - a));
    double const t = dot(p - a, ab) / len2;
    Vec3d const closest{a.x + t * ab.x, a.y + t * ab.y, a.z + t * ab.z};
    return std::sqrt(dot(p - closest, p - closest));
}

constexpr std::array<bool, 4> k_all_edges4{true, true, true, true};
constexpr std::array<bool, 3> k_all_edges3{true, true, true};

// Per-vertex edge_mm for a quad p0,p1,p2,p3 (edge j runs from corner j to
// corner (j+1)%4): component j is k_no_edge_mm when `crease[j]` is false,
// else the distance from that vertex to edge j's infinite line (0 for the
// two edges the vertex lies on).
std::array<std::array<float, 4>, 4> quadEdgeMm(Vec3d const& p0, Vec3d const& p1, Vec3d const& p2,
                                               Vec3d const& p3, std::array<bool, 4> const& crease) {
    std::array<Vec3d, 4> const corners{p0, p1, p2, p3};
    std::array<Vec3d, 4> const next{p1, p2, p3, p0};
    std::array<std::array<float, 4>, 4> out{};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            out[i][j] = crease[j] ? static_cast<float>(distToLine(corners[i], corners[j], next[j]))
                                  : k_no_edge_mm;
        }
    }
    return out;
}

// Per-vertex edge_mm for a triangle p0,p1,p2 (edge j runs from corner j to
// corner (j+1)%3); component 3 is always k_no_edge_mm (a triangle has no
// fourth edge).
std::array<std::array<float, 4>, 3> triEdgeMm(Vec3d const& p0, Vec3d const& p1, Vec3d const& p2,
                                              std::array<bool, 3> const& crease) {
    std::array<Vec3d, 3> const corners{p0, p1, p2};
    std::array<Vec3d, 3> const next{p1, p2, p0};
    std::array<std::array<float, 4>, 3> out{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            out[i][j] = crease[j] ? static_cast<float>(distToLine(corners[i], corners[j], next[j]))
                                  : k_no_edge_mm;
        }
        out[i][3] = k_no_edge_mm;
    }
    return out;
}

StructureVertex makeVertex(Vec3d const& p, Vec3d const& n, Vec3d const& g,
                           std::array<float, 4> const& edge_mm, Vec3d const& smooth) {
    return StructureVertex{
        {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)},
        {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)},
        {static_cast<float>(g.x), static_cast<float>(g.y), static_cast<float>(g.z)},
        edge_mm,
        {static_cast<float>(smooth.x), static_cast<float>(smooth.y), static_cast<float>(smooth.z)}};
}

// Yaw-about-+z transform from a primitive's local frame to world millimetres, after the shear z +=
// slope * y (non-zero only for a sloped arc); `grid_offset` is added to a local point to give its
// grid-local coordinate (a cut box's or wedge's grid_offset_*, an arc's grid_offset_y_mm alone);
// or, for a tilted box or wedge (structureTilted), its full frame (structureAxes).
struct LocalToWorld {
    double cos_yaw = 1.0;
    double sin_yaw = 0.0;
    Vec3d center{};
    Vec3d grid_offset{};
    double slope = 0.0;
    bool tilted = false;
    Vec3d axis_x{1.0, 0.0, 0.0};
    Vec3d axis_y{0.0, 1.0, 0.0};
    Vec3d axis_z{0.0, 0.0, 1.0};

    Vec3d point(Vec3d const& l) const {
        if (tilted) return center + axis_x * l.x + axis_y * l.y + axis_z * l.z;
        double const z = slope == 0.0 ? l.z : l.z + slope * l.y;
        return {cos_yaw * l.x - sin_yaw * l.y + center.x, sin_yaw * l.x + cos_yaw * l.y + center.y,
                z + center.z};
    }
    Vec3d normal(Vec3d const& n) const {
        if (tilted) return axis_x * n.x + axis_y * n.y + axis_z * n.z;
        Vec3d const sheared = slope == 0.0 ? n : normalize({n.x, n.y - slope * n.z, n.z});
        return {cos_yaw * sheared.x - sin_yaw * sheared.y,
                sin_yaw * sheared.x + cos_yaw * sheared.y, sheared.z};
    }
};

// Emits a flat-shaded quad (two triangles) with `n` on all four vertices,
// winding oriented so the geometric face normal agrees with `n`, and reports
// whether that required swapping the winding. `crease` says which of the
// quad's four polygon edges (0: p0-p1, 1: p1-p2, 2: p2-p3, 3: p3-p0, as
// originally passed) are a crease; edge_mm is computed before any winding
// swap and the whole vertex (position + local grid coordinate + edge_mm) is
// swapped alongside it, so each vertex's own attribute stays consistent and
// component j of every emitted vertex always means "distance to the
// originally-passed edge j", regardless of the swap. `g0..g3` are each
// corner's structure-local grid coordinate (StructureVertex::local_position);
// ordered the same as p0..p3. `smooth` is each corner's StructureVertex::smooth_normal, ordered the
// same and swapped with its vertex.
bool addQuad(StructureMesh& mesh, Vec3d p0, Vec3d p1, Vec3d p2, Vec3d p3, Vec3d const& n,
             std::array<Vec3d, 4> smooth, Vec3d g0, Vec3d g1, Vec3d g2, Vec3d g3,
             std::array<bool, 4> const& crease = k_all_edges4) {
    std::array<std::array<float, 4>, 4> edge = quadEdgeMm(p0, p1, p2, p3, crease);
    bool const swapped = dot(cross(p1 - p0, p2 - p0), n) < 0.0;
    if (swapped) {
        std::swap(p1, p3);
        std::swap(g1, g3);
        std::swap(edge[1], edge[3]);
        std::swap(smooth[1], smooth[3]);
    }
    auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(p0, n, g0, edge[0], smooth[0]));
    mesh.vertices.push_back(makeVertex(p1, n, g1, edge[1], smooth[1]));
    mesh.vertices.push_back(makeVertex(p2, n, g2, edge[2], smooth[2]));
    mesh.vertices.push_back(makeVertex(p3, n, g3, edge[3], smooth[3]));
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + i);
    return swapped;
}

// addQuad for a planar face: every corner's smooth normal is `n`.
bool addQuad(StructureMesh& mesh, Vec3d p0, Vec3d p1, Vec3d p2, Vec3d p3, Vec3d const& n, Vec3d g0,
             Vec3d g1, Vec3d g2, Vec3d g3, std::array<bool, 4> const& crease = k_all_edges4) {
    return addQuad(mesh, p0, p1, p2, p3, n, std::array<Vec3d, 4>{n, n, n, n}, g0, g1, g2, g3,
                   crease);
}

// Same as addQuad but for a triangle (no fourth edge/corner). `g0..g2` are
// each corner's structure-local grid coordinate, `smooth` each corner's smooth normal.
bool addTri(StructureMesh& mesh, Vec3d p0, Vec3d p1, Vec3d p2, Vec3d const& n,
            std::array<Vec3d, 3> smooth, Vec3d g0, Vec3d g1, Vec3d g2,
            std::array<bool, 3> const& crease = k_all_edges3) {
    std::array<std::array<float, 4>, 3> edge = triEdgeMm(p0, p1, p2, crease);
    bool const swapped = dot(cross(p1 - p0, p2 - p0), n) < 0.0;
    if (swapped) {
        std::swap(p1, p2);
        std::swap(g1, g2);
        std::swap(edge[1], edge[2]);
        std::swap(smooth[1], smooth[2]);
    }
    auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(p0, n, g0, edge[0], smooth[0]));
    mesh.vertices.push_back(makeVertex(p1, n, g1, edge[1], smooth[1]));
    mesh.vertices.push_back(makeVertex(p2, n, g2, edge[2], smooth[2]));
    for (std::uint32_t i : {0u, 1u, 2u}) mesh.indices.push_back(base + i);
    return swapped;
}

// addTri for a planar face: every corner's smooth normal is `n`.
bool addTri(StructureMesh& mesh, Vec3d p0, Vec3d p1, Vec3d p2, Vec3d const& n, Vec3d g0, Vec3d g1,
            Vec3d g2, std::array<bool, 3> const& crease = k_all_edges3) {
    return addTri(mesh, p0, p1, p2, n, std::array<Vec3d, 3>{n, n, n}, g0, g1, g2, crease);
}

// Adds a quad given LOCAL corners + LOCAL outward normal, transformed to world, reporting the same
// winding-swap flag as addQuad. The grid-local coordinate baked into each vertex is the corner's
// own local Cartesian position plus x.grid_offset (box/wedge and every flat arc feature use this
// identity mapping; addArcLocalQuad below overrides it for an arc's curved shells).
bool addLocalQuad(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                  Vec3d const& l2, Vec3d const& l3, Vec3d const& ln,
                  std::array<bool, 4> const& crease = k_all_edges4) {
    return addQuad(mesh, x.point(l0), x.point(l1), x.point(l2), x.point(l3), x.normal(ln),
                   l0 + x.grid_offset, l1 + x.grid_offset, l2 + x.grid_offset, l3 + x.grid_offset,
                   crease);
}

// Adds a triangle given LOCAL corners + LOCAL outward normal, transformed to world, reporting the
// same winding-swap flag as addTri; grid-local coordinate is the identity mapping (see
// addLocalQuad).
bool addLocalTri(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                 Vec3d const& l2, Vec3d const& ln,
                 std::array<bool, 3> const& crease = k_all_edges3) {
    return addTri(mesh, x.point(l0), x.point(l1), x.point(l2), x.normal(ln), l0 + x.grid_offset,
                  l1 + x.grid_offset, l2 + x.grid_offset, crease);
}

// Maps a local Cartesian point on an arc's own surface to the grid-local coordinate structure.frag
// grids: x is the developed arc length (mm) from `start` (the primitive's sweep-start angle, or a
// feature's own reference angle for the end caps -- see call sites), recovered via atan2 so it
// agrees exactly with the angle the point was placed at; y is the local axis position, unchanged;
// z is the radial distance from the axis. A sweep whose local-frame angle range straddles the
// atan2 branch cut (+-pi) shows a one-line artifact at the seam -- rare (most arcs sweep well under
// pi), cosmetic only, accepted rather than threading the exact generation angle through every call
// site.
Vec3d arcGridLocal(Vec3d const& l, double start) {
    double const radial = std::sqrt(l.x * l.x + l.z * l.z);
    double const angle = std::atan2(l.x, -l.z);
    return {radial * (angle - start), l.y, radial};
}

// Adds a quad given LOCAL corners + LOCAL outward normal, transformed to world, with the
// arc-specific grid-local coordinate (arcGridLocal) instead of the identity mapping; reports the
// same winding-swap flag as addQuad.
bool addArcLocalQuad(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                     Vec3d const& l2, Vec3d const& l3, Vec3d const& ln, double start,
                     std::array<bool, 4> const& crease = k_all_edges4) {
    return addQuad(mesh, x.point(l0), x.point(l1), x.point(l2), x.point(l3), x.normal(ln),
                   arcGridLocal(l0, start) + x.grid_offset, arcGridLocal(l1, start) + x.grid_offset,
                   arcGridLocal(l2, start) + x.grid_offset, arcGridLocal(l3, start) + x.grid_offset,
                   crease);
}

// addArcLocalQuad for a curved surface: `ls` holds each corner's LOCAL smooth normal, transformed
// to world like `ln`.
bool addArcLocalQuad(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                     Vec3d const& l2, Vec3d const& l3, Vec3d const& ln,
                     std::array<Vec3d, 4> const& ls, double start,
                     std::array<bool, 4> const& crease) {
    return addQuad(
        mesh, x.point(l0), x.point(l1), x.point(l2), x.point(l3), x.normal(ln),
        std::array<Vec3d, 4>{x.normal(ls[0]), x.normal(ls[1]), x.normal(ls[2]), x.normal(ls[3])},
        arcGridLocal(l0, start) + x.grid_offset, arcGridLocal(l1, start) + x.grid_offset,
        arcGridLocal(l2, start) + x.grid_offset, arcGridLocal(l3, start) + x.grid_offset, crease);
}

// Per-face bookkeeping alongside a collected StructurePlanarFace: where its corners' vertices sit
// in StructureMesh::vertices, and which edge_mm component to write when suppressing the crease
// running from canonical corner i to corner (i+1) % corners.size() -- addQuad/addTri's winding-fix
// swap can permute which physical edge lands in which component (see addQuad's own comment); this
// undoes that permutation once, at collection time, so suppressContinuedCreases can index directly.
struct FaceEdgeSlots {
    std::uint32_t vertex_base = 0;
    std::array<std::uint8_t, 4> component{};
};

// Appends the just-emitted quad at StructureMesh::vertices[base, base + 4) as a
// StructurePlanarFace (world corners read back from the mesh, already CCW from `normal` by
// construction) plus its FaceEdgeSlots. `swapped` is addQuad/addLocalQuad's own winding-swap
// report for this quad; canonical edge i corresponds to originally-passed edge (3 - i) % 4 when
// swapped, i unchanged otherwise (a swap reverses the quad's traversal direction).
void collectPlanarQuadFace(StructureMesh const& mesh, std::uint32_t base, bool swapped,
                           std::size_t structure_index, std::vector<StructurePlanarFace>* faces,
                           std::vector<FaceEdgeSlots>* slots) {
    StructurePlanarFace face;
    face.normal = mesh.vertices[base].normal;
    face.structure_index = structure_index;
    face.corners.reserve(4);
    for (std::uint32_t i = 0; i < 4; ++i) face.corners.push_back(mesh.vertices[base + i].position);
    faces->push_back(std::move(face));

    FaceEdgeSlots edge_slots;
    edge_slots.vertex_base = base;
    for (std::uint32_t i = 0; i < 4; ++i) {
        edge_slots.component[i] =
            swapped ? static_cast<std::uint8_t>((3 - i) % 4) : static_cast<std::uint8_t>(i);
    }
    slots->push_back(edge_slots);
}

// Same as collectPlanarQuadFace but for the just-emitted triangle at
// StructureMesh::vertices[base, base + 3): canonical edge i corresponds to originally-passed edge
// (2 - i) % 3 when swapped.
void collectPlanarTriFace(StructureMesh const& mesh, std::uint32_t base, bool swapped,
                          std::size_t structure_index, std::vector<StructurePlanarFace>* faces,
                          std::vector<FaceEdgeSlots>* slots) {
    StructurePlanarFace face;
    face.normal = mesh.vertices[base].normal;
    face.structure_index = structure_index;
    face.corners.reserve(3);
    for (std::uint32_t i = 0; i < 3; ++i) face.corners.push_back(mesh.vertices[base + i].position);
    faces->push_back(std::move(face));

    FaceEdgeSlots edge_slots;
    edge_slots.vertex_base = base;
    for (std::uint32_t i = 0; i < 3; ++i) {
        edge_slots.component[i] =
            swapped ? static_cast<std::uint8_t>((2 - i) % 3) : static_cast<std::uint8_t>(i);
    }
    slots->push_back(edge_slots);
}

// Adds a box-or-wedge local quad and collects its StructurePlanarFace/FaceEdgeSlots.
bool addFacetedQuad(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                    Vec3d const& l2, Vec3d const& l3, Vec3d const& ln, std::size_t structure_index,
                    std::vector<StructurePlanarFace>* faces, std::vector<FaceEdgeSlots>* slots) {
    auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
    bool const swapped = addLocalQuad(mesh, x, l0, l1, l2, l3, ln);
    collectPlanarQuadFace(mesh, base, swapped, structure_index, faces, slots);
    return swapped;
}

// Adds a box-or-wedge local triangle and collects its StructurePlanarFace/FaceEdgeSlots.
bool addFacetedTri(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                   Vec3d const& l2, Vec3d const& ln, std::size_t structure_index,
                   std::vector<StructurePlanarFace>* faces, std::vector<FaceEdgeSlots>* slots) {
    auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
    bool const swapped = addLocalTri(mesh, x, l0, l1, l2, ln);
    collectPlanarTriFace(mesh, base, swapped, structure_index, faces, slots);
    return swapped;
}

// ISSUE 26-11-22-07 hairline cracks along seams between coplanar structure faces
void addBox(StructureMesh& mesh, LocalToWorld const& x, StructurePrimitive const& box,
            std::size_t structure_index, std::vector<StructurePlanarFace>* faces,
            std::vector<FaceEdgeSlots>* slots) {
    double const hz = box.half_z_mm;
    BoxSectionMm const lo = boxSectionAt(box, -hz);
    BoxSectionMm const hi = boxSectionAt(box, hz);
    Vec3d const c000{lo.min_x_mm, lo.min_y_mm, -hz}, c100{lo.max_x_mm, lo.min_y_mm, -hz};
    Vec3d const c110{lo.max_x_mm, lo.max_y_mm, -hz}, c010{lo.min_x_mm, lo.max_y_mm, -hz};
    Vec3d const c001{hi.min_x_mm, hi.min_y_mm, hz}, c101{hi.max_x_mm, hi.min_y_mm, hz};
    Vec3d const c111{hi.max_x_mm, hi.max_y_mm, hz}, c011{hi.min_x_mm, hi.max_y_mm, hz};
    double const rise = 2.0 * hz;
    Vec3d const n_pos_x = box.top_inset_pos_x_mm == 0.0
                              ? Vec3d{1, 0, 0}
                              : normalize({1.0, 0.0, box.top_inset_pos_x_mm / rise});
    Vec3d const n_neg_x = box.top_inset_neg_x_mm == 0.0
                              ? Vec3d{-1, 0, 0}
                              : normalize({-1.0, 0.0, box.top_inset_neg_x_mm / rise});
    Vec3d const n_pos_y = box.top_inset_pos_y_mm == 0.0
                              ? Vec3d{0, 1, 0}
                              : normalize({0.0, 1.0, box.top_inset_pos_y_mm / rise});
    Vec3d const n_neg_y = box.top_inset_neg_y_mm == 0.0
                              ? Vec3d{0, -1, 0}
                              : normalize({0.0, -1.0, box.top_inset_neg_y_mm / rise});
    addFacetedQuad(mesh, x, c100, c110, c111, c101, n_pos_x, structure_index, faces, slots);
    addFacetedQuad(mesh, x, c000, c010, c011, c001, n_neg_x, structure_index, faces, slots);
    addFacetedQuad(mesh, x, c010, c110, c111, c011, n_pos_y, structure_index, faces, slots);
    addFacetedQuad(mesh, x, c000, c100, c101, c001, n_neg_y, structure_index, faces, slots);
    addFacetedQuad(mesh, x, c001, c101, c111, c011, {0, 0, 1}, structure_index, faces, slots);
    addFacetedQuad(mesh, x, c000, c100, c110, c010, {0, 0, -1}, structure_index, faces, slots);
}

// Wedge: box footprint whose top face slopes from z=-hz at local -x up to
// z=+hz at local +x (a ramp rising along local +x). Every quad/tri edge is a
// crease.
void addWedge(StructureMesh& mesh, LocalToWorld const& x, double hx, double hy, double hz,
              std::size_t structure_index, std::vector<StructurePlanarFace>* faces,
              std::vector<FaceEdgeSlots>* slots) {
    Vec3d const a{-hx, -hy, -hz}, b{hx, -hy, -hz}, c{hx, hy, -hz}, d{-hx, hy, -hz};
    Vec3d const e{hx, -hy, hz}, f{hx, hy, hz};  // high edge at +x
    Vec3d const slope_n = normalize({-hz, 0.0, hx});
    addFacetedQuad(mesh, x, a, b, c, d, {0, 0, -1}, structure_index, faces, slots);  // bottom
    addFacetedQuad(mesh, x, a, e, f, d, slope_n, structure_index, faces, slots);  // sloped surface
    addFacetedQuad(mesh, x, b, c, f, e, {1, 0, 0}, structure_index, faces, slots);  // vertical back
    addFacetedTri(mesh, x, a, b, e, {0, -1, 0}, structure_index, faces, slots);     // -y side
    addFacetedTri(mesh, x, d, f, c, {0, 1, 0}, structure_index, faces, slots);      // +y side
}

// Local radial unit direction at sweep angle `a`: angle 0 points straight down
// (-z), sweeping toward local +x/+z. The extrusion axis is local y.
Vec3d arcRadial(double a) { return {std::sin(a), 0.0, -std::cos(a)}; }
// Local tangent (increasing-angle) direction at sweep angle `a`.
Vec3d arcTangent(double a) { return {std::cos(a), 0.0, std::sin(a)}; }

// One cylindrical shell of a pipe at `radius`, its outward normal facing away
// from the axis when `sign` is +1, toward it when -1. The rim edges at
// y = -half_len / +half_len are a crease when `rim_neg` / `rim_pos` (false at a
// joined end); the seams between segments are not,
// except the two sweep-end edges (segment 0's start, the last segment's end)
// which are a crease unless the pipe is `closed` (no sweep ends then). Each corner's smooth
// normal is the radial direction at its own angle, times `sign`.
void addArcShell(StructureMesh& mesh, LocalToWorld const& x, double radius, double start,
                 double sweep, double half_len, int segs, double sign, bool closed, bool rim_neg,
                 bool rim_pos) {
    double const da = sweep / static_cast<double>(segs);
    for (int i = 0; i < segs; ++i) {
        double const a0 = start + static_cast<double>(i) * da;
        double const a1 = start + static_cast<double>(i + 1) * da;
        Vec3d const d0 = arcRadial(a0);
        Vec3d const d1 = arcRadial(a1);
        Vec3d const p0{radius * d0.x, -half_len, radius * d0.z};
        Vec3d const p1{radius * d0.x, half_len, radius * d0.z};
        Vec3d const p2{radius * d1.x, half_len, radius * d1.z};
        Vec3d const p3{radius * d1.x, -half_len, radius * d1.z};
        Vec3d const dm = arcRadial((a0 + a1) * 0.5);
        std::array<bool, 4> const crease{i == 0 && !closed, rim_pos, i == segs - 1 && !closed,
                                         rim_neg};
        Vec3d const s0 = d0 * sign;
        Vec3d const s1 = d1 * sign;
        addArcLocalQuad(mesh, x, p0, p1, p2, p3, {sign * dm.x, 0.0, sign * dm.z}, {s0, s0, s1, s1},
                        start, crease);
    }
}

// One annular end face of a pipe at y == `y` (outward normal +y or -y per
// `sign`), the ring between the inner and outer shells across the sweep. The
// r_lo/r_hi arc edges are always a crease; the radial seams between quads are
// not, except the first quad's start and the last quad's end (the sweep-end
// radial edges) when the pipe is not `closed`.
void addArcEndRing(StructureMesh& mesh, LocalToWorld const& x, double r_lo, double r_hi,
                   double start, double sweep, double y, int segs, double sign, bool closed) {
    double const da = sweep / static_cast<double>(segs);
    Vec3d const n{0.0, sign, 0.0};
    for (int i = 0; i < segs; ++i) {
        Vec3d const d0 = arcRadial(start + static_cast<double>(i) * da);
        Vec3d const d1 = arcRadial(start + static_cast<double>(i + 1) * da);
        std::array<bool, 4> const crease{i == 0 && !closed, true, i == segs - 1 && !closed, true};
        addArcLocalQuad(mesh, x, {r_lo * d0.x, y, r_lo * d0.z}, {r_hi * d0.x, y, r_hi * d0.z},
                        {r_hi * d1.x, y, r_hi * d1.z}, {r_lo * d1.x, y, r_lo * d1.z}, n, start,
                        crease);
    }
}

// The finished edge at one sweep end (angle `a`, whose outward tangent is
// `tan_sign * arcTangent(a)`): either a flat radial cut joining the two
// shells (its edges along the length a crease, its rims at y = -/+half_len
// when `rim_neg` / `rim_pos`), or a rounded lip -- a half-cylinder of radius
// (r_hi-r_lo)/2 bulging outward (its rims likewise, the profile seams between
// quads not, except where the first/last quad meets a shell; each corner's smooth normal is the
// direction from the lip profile's centre).
void addArcEndCap(StructureMesh& mesh, LocalToWorld const& x, double a, double r_lo, double r_hi,
                  double half_len, double tan_sign, ArcEdge edge, int cap_segs, bool rim_neg,
                  bool rim_pos, std::size_t structure_index,
                  std::vector<StructurePlanarFace>* faces, std::vector<FaceEdgeSlots>* slots) {
    Vec3d const rad = arcRadial(a);
    Vec3d const out_tan{tan_sign * arcTangent(a).x, 0.0, tan_sign * arcTangent(a).z};
    if (edge == ArcEdge::k_straight) {
        auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
        bool const swapped = addArcLocalQuad(
            mesh, x, {r_lo * rad.x, -half_len, r_lo * rad.z},
            {r_hi * rad.x, -half_len, r_hi * rad.z}, {r_hi * rad.x, half_len, r_hi * rad.z},
            {r_lo * rad.x, half_len, r_lo * rad.z}, out_tan, a, {rim_neg, true, rim_pos, true});
        collectPlanarQuadFace(mesh, base, swapped, structure_index, faces, slots);
        return;
    }
    // Rounded lip: sweep a profile point from the outer shell edge (phi 0) to the
    // inner one (phi pi), bulging along out_tan, extruded across the length.
    double const r_mid = 0.5 * (r_lo + r_hi);
    double const half_t = 0.5 * (r_hi - r_lo);
    Vec3d const center{r_mid * rad.x, 0.0, r_mid * rad.z};
    auto profile = [&](double phi) {
        return Vec3d{std::cos(phi) * rad.x + std::sin(phi) * out_tan.x, 0.0,
                     std::cos(phi) * rad.z + std::sin(phi) * out_tan.z};
    };
    double const dphi = std::numbers::pi / static_cast<double>(cap_segs);
    for (int i = 0; i < cap_segs; ++i) {
        Vec3d const u0 = profile(static_cast<double>(i) * dphi);
        Vec3d const u1 = profile(static_cast<double>(i + 1) * dphi);
        Vec3d const nm = profile((static_cast<double>(i) + 0.5) * dphi);
        std::array<bool, 4> const crease{i == 0, rim_pos, i == cap_segs - 1, rim_neg};
        addArcLocalQuad(mesh, x, {center.x + half_t * u0.x, -half_len, center.z + half_t * u0.z},
                        {center.x + half_t * u0.x, half_len, center.z + half_t * u0.z},
                        {center.x + half_t * u1.x, half_len, center.z + half_t * u1.z},
                        {center.x + half_t * u1.x, -half_len, center.z + half_t * u1.z}, nm,
                        {u0, u0, u1, u1}, a, crease);
    }
}

/// \brief The outer shell's radius of an arc or bend: radius_mm + max(0, thickness_mm) for a
///   concave ride, else radius_mm.
double outerShellRadius(StructurePrimitive const& s) {
    return s.arc_concave ? s.radius_mm + std::max(0.0, s.thickness_mm) : s.radius_mm;
}

/// \brief The segment count across an arc's or corner's sweep: max(2, `fixed`) when given, else
///   structureArcSegments(outerShellRadius, min(sweep_rad, 2 pi)).
int arcSweepSegments(StructurePrimitive const& s, std::optional<int> fixed) {
    if (fixed) return std::max(2, *fixed);
    return structureArcSegments(outerShellRadius(s), std::min(s.sweep_rad, 2.0 * std::numbers::pi));
}

/// \brief A bend's section count across its sweep: a corner (bend_radius_mm > 0) as an arc
///   (arcSweepSegments); a bowl with `fixed` (max(2, *fixed) + 1) / 2, else half the rule count of
///   the arc it closes, whose sweep is twice the bowl's (bowlEndsFor).
int bendSectionSegments(StructurePrimitive const& b, std::optional<int> fixed) {
    if (b.bend_radius_mm > 0.0) return arcSweepSegments(b, fixed);
    if (fixed) return (std::max(2, *fixed) + 1) / 2;
    return structureArcSegments(outerShellRadius(b),
                                std::min(2.0 * b.sweep_rad, 2.0 * std::numbers::pi)) /
           2;
}

// Arc: a thick-walled pipe. The ride surface stays at `radius`; the wall's
// other shell sits `thickness` away on the non-ride side (outward for a concave
// ride, inward for convex). Inner + outer shells, two annular end faces (none at
// a joined end, whose rims are no crease either; a closed ring's are full
// annuli), and a finished edge (flat or rounded) at each sweep end (none on a
// closed ring). A non-positive sweep
// contributes no geometry.
void addArc(StructureMesh& mesh, LocalToWorld const& x, StructurePrimitive const& arc, int segments,
            std::size_t structure_index, std::vector<StructurePlanarFace>* faces,
            std::vector<FaceEdgeSlots>* slots) {
    if (arc.sweep_rad <= 0.0) return;
    int const segs = std::max(2, segments);
    double const half_len = arc.length_mm * 0.5;
    double const start = arc.sweep_start_rad;
    double const sweep = arc.sweep_rad;
    bool const closed = sweep >= 2.0 * std::numbers::pi - 1e-9;
    double const thickness = std::max(0.0, arc.thickness_mm);
    double const r_lo = arc.arc_concave ? arc.radius_mm : std::max(0.0, arc.radius_mm - thickness);
    double const r_hi = arc.arc_concave ? arc.radius_mm + thickness : arc.radius_mm;

    bool const rim_neg = !arc.start_joined;
    bool const rim_pos = !arc.end_joined;

    // Degenerate (zero) wall: a single ride shell, normal on the ride side.
    if (r_hi - r_lo < 1e-6) {
        addArcShell(mesh, x, arc.radius_mm, start, sweep, half_len, segs,
                    arc.arc_concave ? -1.0 : 1.0, closed, rim_neg, rim_pos);
        return;
    }

    addArcShell(mesh, x, r_lo, start, sweep, half_len, segs, -1.0, closed, rim_neg, rim_pos);
    addArcShell(mesh, x, r_hi, start, sweep, half_len, segs, 1.0, closed, rim_neg, rim_pos);
    if (!arc.end_joined) {
        addArcEndRing(mesh, x, r_lo, r_hi, start, sweep, half_len, segs, 1.0, closed);
    }
    if (!arc.start_joined) {
        addArcEndRing(mesh, x, r_lo, r_hi, start, sweep, -half_len, segs, -1.0, closed);
    }
    if (closed) return;  // a closed ring has no sweep ends, so no edge lips
    int const cap_segs = std::max(2, k_arc_edge_segments);
    addArcEndCap(mesh, x, start, r_lo, r_hi, half_len, -1.0, arc.arc_edge, cap_segs, rim_neg,
                 rim_pos, structure_index, faces, slots);
    addArcEndCap(mesh, x, start + sweep, r_lo, r_hi, half_len, 1.0, arc.arc_edge, cap_segs, rim_neg,
                 rim_pos, structure_index, faces, slots);
}

Vec3d toVec3d(std::array<float, 3> const& a) {
    return {static_cast<double>(a[0]), static_cast<double>(a[1]), static_cast<double>(a[2])};
}

// An edge shorter than this (mm) is degenerate and skipped by pointOnFacePlaneAndInside.
constexpr double k_degenerate_edge_len_mm = 1e-9;
// How far outside an edge line (mm, signed distance) a point may sit and still count as inside.
constexpr double k_face_side_tolerance_mm = 1e-6;

// Whether `p` lies within k_outline_coplanar_plane_tol_mm of `g`'s plane and inside (inclusive) its
// convex polygon, tested via the signed distance of `p` from each of `g`'s edge lines (in `g`'s own
// plane, using its stored normal for orientation) all agreeing in sign -- `g.corners` is CCW as
// seen from `g.normal`, so every signed distance is non-negative for an interior/boundary point.
bool pointOnFacePlaneAndInside(Vec3d const& p, StructurePlanarFace const& g) {
    Vec3d const n = toVec3d(g.normal);
    Vec3d const p0 = toVec3d(g.corners.front());
    if (std::abs(dot(p - p0, n)) > k_outline_coplanar_plane_tol_mm) return false;
    std::size_t const count = g.corners.size();
    for (std::size_t i = 0; i < count; ++i) {
        Vec3d const vi = toVec3d(g.corners[i]);
        Vec3d const vj = toVec3d(g.corners[(i + 1) % count]);
        Vec3d const edge = vj - vi;
        double const edge_len = std::sqrt(dot(edge, edge));
        if (edge_len < k_degenerate_edge_len_mm) continue;
        double const side = dot(cross(edge, p - vi), n) / edge_len;
        if (side < -k_face_side_tolerance_mm) return false;
    }
    return true;
}

// Whether `p` lies inside (surface inclusive) any primitive of `solids`.
bool insideAnySolid(Vec3d const& p, std::span<StructurePrimitive const> solids) {
    return std::ranges::any_of(solids, [&](StructurePrimitive const& s) {
        return structureContainsPoint(s, Vec3<double>{p.x, p.y, p.z});
    });
}

// Whether some face of `faces`, belonging to a structure other than `own_structure_index` and
// whose normal agrees with `n_f` within k_outline_coplanar_normal_tol, covers sample point `p`
// (pointOnFacePlaneAndInside) and is visible there: `p` moved k_outline_touch_tolerance_mm along
// `n_f` is inside no primitive of `solids`.
bool sampleCoveredByAnyOtherFace(Vec3d const& p, std::size_t own_structure_index,
                                 std::span<StructurePlanarFace const> faces, Vec3d const& n_f,
                                 std::span<StructurePrimitive const> solids) {
    for (StructurePlanarFace const& g : faces) {
        if (g.structure_index == own_structure_index) continue;
        if (dot(toVec3d(g.normal), n_f) <= 1.0 - k_outline_coplanar_normal_tol) continue;
        if (!pointOnFacePlaneAndInside(p, g)) continue;
        if (insideAnySolid(p + n_f * k_outline_touch_tolerance_mm, solids)) return false;
        return true;
    }
    return false;
}

// Suppresses (sets to k_no_edge_mm) every collected face's edge for which creaseContinues holds,
// on that edge's component across every vertex of that face.
// ISSUE 26-11-25-08 An edge lying partly on a frustum cap keeps its whole crease outline
void suppressContinuedCreases(std::vector<StructurePlanarFace> const& faces,
                              std::span<StructurePrimitive const> solids,
                              std::vector<FaceEdgeSlots> const& slots,
                              std::vector<StructureVertex>* vertices) {
    std::span<StructurePlanarFace const> const all_faces(faces);
    for (std::size_t f = 0; f < faces.size(); ++f) {
        StructurePlanarFace const& face = faces[f];
        FaceEdgeSlots const& edge_slots = slots[f];
        std::size_t const count = face.corners.size();
        for (std::size_t i = 0; i < count; ++i) {
            if (!creaseContinues(face, face.corners[i], face.corners[(i + 1) % count], all_faces,
                                 solids)) {
                continue;
            }
            std::uint8_t const component = edge_slots.component[i];
            for (std::size_t v = 0; v < count; ++v) {
                (*vertices)[edge_slots.vertex_base + v].edge_mm[component] = k_no_edge_mm;
            }
        }
    }
}

/// \brief The outward unit normal of the flat facet through `p0`, `p1`, `p2`, flipped when needed
///   so it points along `outward_hint` (any vector with a positive component along the true
///   outward direction).
Vec3d facetNormal(Vec3d const& p0, Vec3d const& p1, Vec3d const& p2, Vec3d const& outward_hint) {
    Vec3d const n = normalize(cross(p1 - p0, p2 - p0));
    return dot(n, outward_hint) < 0.0 ? n * -1.0 : n;
}

/// \brief Emits a k_frustum: `segments` side facets starting at world +x, CCW seen from +z, plus a
///   bottom cap and (when top_radius_mm > 0) a top cap fan of `segments` triangles.
/// \detail Side facet i joins the rims at angles 2*pi*i/segments and 2*pi*(i+1)/segments; with a
///   zero top radius it is a triangle up to the apex. Crease edges are the bottom rim and the top
///   rim (top_radius_mm > 0); seams and cap spokes are not. local_position: side (theta * (r_b +
///   r_t) / 2, rho, z - z0), caps (x - cx, y - cy, z - z0). Yaw ignored. A side vertex's smooth
///   normal is normalize(cos(theta) H, sin(theta) H, r_b - r_t) at its own angle theta, H the
///   height; the apex vertex takes its facet's normal; caps carry their flat normal. Every cap
///   triangle (the
///   top fan when r_t > 0, the bottom fan always) is also collected through collectPlanarTriFace as
///   a StructurePlanarFace of `structure_index` with its FaceEdgeSlots; side facets are not.
/// \pre `faces` and `slots` are non-null.
void addFrustum(StructureMesh& mesh, StructurePrimitive const& s, int segments,
                std::size_t structure_index, std::vector<StructurePlanarFace>* faces,
                std::vector<FaceEdgeSlots>* slots) {
    double const r_b = s.radius_mm;
    double const r_t = s.top_radius_mm;
    double const z0 = s.center_z_mm - s.half_z_mm;
    double const z1 = s.center_z_mm + s.half_z_mm;
    double const mean_radius = 0.5 * (r_b + r_t);
    bool const apex = r_t <= 0.0;
    Vec3d const bottom_center{s.center_x_mm, s.center_y_mm, z0};
    Vec3d const top_center{s.center_x_mm, s.center_y_mm, z1};
    auto const angle_of = [&](int i) {
        return 2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(segments);
    };
    auto const rim = [&](double theta, double radius, double z) {
        return Vec3d{s.center_x_mm + radius * std::cos(theta),
                     s.center_y_mm + radius * std::sin(theta), z};
    };
    auto const cap_local = [&](Vec3d const& p) {
        return Vec3d{p.x - s.center_x_mm, p.y - s.center_y_mm, p.z - z0};
    };
    auto const side_normal = [&](double theta) {
        return normalize(
            Vec3d{std::cos(theta) * (z1 - z0), std::sin(theta) * (z1 - z0), r_b - r_t});
    };
    for (int i = 0; i < segments; ++i) {
        double const a0 = angle_of(i);
        double const a1 = angle_of(i + 1);
        Vec3d const b0 = rim(a0, r_b, z0);
        Vec3d const b1 = rim(a1, r_b, z0);
        double const mid = 0.5 * (a0 + a1);
        Vec3d const radial_hint{std::cos(mid), std::sin(mid), 0.0};
        Vec3d const gb0{a0 * mean_radius, r_b, 0.0};
        Vec3d const gb1{a1 * mean_radius, r_b, 0.0};
        Vec3d const s0 = side_normal(a0);
        Vec3d const s1 = side_normal(a1);
        if (apex) {
            Vec3d const n = facetNormal(b0, b1, top_center, radial_hint);
            addTri(mesh, b0, b1, top_center, n, {s0, s1, n}, gb0, gb1,
                   Vec3d{mid * mean_radius, 0.0, z1 - z0}, {true, false, false});
        } else {
            Vec3d const t1 = rim(a1, r_t, z1);
            Vec3d const t0 = rim(a0, r_t, z1);
            Vec3d const n = facetNormal(b0, b1, t1, radial_hint);
            addQuad(mesh, b0, b1, t1, t0, n, {s0, s1, s1, s0}, gb0, gb1,
                    Vec3d{a1 * mean_radius, r_t, z1 - z0}, Vec3d{a0 * mean_radius, r_t, z1 - z0},
                    {true, false, true, false});
            auto const top_base = static_cast<std::uint32_t>(mesh.vertices.size());
            bool const top_swapped =
                addTri(mesh, top_center, t0, t1, Vec3d{0.0, 0.0, 1.0}, cap_local(top_center),
                       cap_local(t0), cap_local(t1), {false, true, false});
            collectPlanarTriFace(mesh, top_base, top_swapped, structure_index, faces, slots);
        }
        auto const bottom_base = static_cast<std::uint32_t>(mesh.vertices.size());
        bool const bottom_swapped =
            addTri(mesh, bottom_center, b0, b1, Vec3d{0.0, 0.0, -1.0}, cap_local(bottom_center),
                   cap_local(b0), cap_local(b1), {false, true, false});
        collectPlanarTriFace(mesh, bottom_base, bottom_swapped, structure_index, faces, slots);
    }
}

/// \brief Emits a round solid in the frame (`lx`, `ly`, `lz`) about `center`: a bottom
///   hemisphere of radius R centred at -h * lz, a side band (only when h > 0) and a top hemisphere
///   centred at +h * lz, each hemisphere `bands` latitude bands, by `segments` longitudes starting
///   at local +x and running toward local +y.
/// \detail Emission order: the bottom hemisphere's bands from the south pole to its rim, the side
///   band (one quad per longitude), the top hemisphere's bands from its rim to the north pole. Each
///   polar band is a triangle fan whose pole vertex sits at the band's mid-longitude; every other
///   band is quads. Band boundary latitudes are -pi/2 + pi * i / (2 * bands), i = 0 .. 2 * bands.
///   The crease edges are the edges on the rim circles (local z = -+h); with h == 0 the two rims
///   are one circle. local_position is (longitude * R, m, R), m = latitude * R - h on the bottom
///   hemisphere, the local z on the side and latitude * R + h on the top. Normals are the flat
///   facets' outward normals (facetNormal with the local outward direction at the facet's mid
///   angles). Each vertex's smooth normal is the outward direction at its own latitude and
///   longitude: from the hemisphere's centre on a hemisphere, from the axis on the side band.
/// \pre `lx`, `ly`, `lz` orthonormal and right-handed, R > 0, h >= 0, `segments` >= 3,
///   `bands` >= 1.
void addRound(StructureMesh& mesh, Vec3d const& center, Vec3d const& lx, Vec3d const& ly,
              Vec3d const& lz, double radius, double h, int segments, int bands) {
    int const rings = 2 * bands;
    auto const latitude_of = [rings](int ring) {
        return -0.5 * std::numbers::pi +
               std::numbers::pi * static_cast<double>(ring) / static_cast<double>(rings);
    };
    auto const longitude_of = [&](int i) {
        return 2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(segments);
    };
    auto const to_world = [&](Vec3d const& l) {
        return Vec3d{center.x + l.x * lx.x + l.y * ly.x + l.z * lz.x,
                     center.y + l.x * lx.y + l.y * ly.y + l.z * lz.y,
                     center.z + l.x * lx.z + l.y * ly.z + l.z * lz.z};
    };
    auto const direction = [&](Vec3d const& l) {
        return Vec3d{l.x * lx.x + l.y * ly.x + l.z * lz.x, l.x * lx.y + l.y * ly.y + l.z * lz.y,
                     l.x * lx.z + l.y * ly.z + l.z * lz.z};
    };
    auto const surface = [&](double latitude, double longitude, double offset) {
        return to_world(Vec3d{radius * std::cos(latitude) * std::cos(longitude),
                              radius * std::cos(latitude) * std::sin(longitude),
                              offset + radius * std::sin(latitude)});
    };
    auto const grid = [&](double latitude, double longitude, double offset) {
        return Vec3d{longitude * radius, latitude * radius + offset, radius};
    };
    auto const smooth = [&](double latitude, double longitude) {
        return direction(Vec3d{std::cos(latitude) * std::cos(longitude),
                               std::cos(latitude) * std::sin(longitude), std::sin(latitude)});
    };
    auto const hemisphere_band = [&](int ring) {
        double const offset = ring < bands ? -h : h;
        double const lat0 = latitude_of(ring);
        double const lat1 = latitude_of(ring + 1);
        bool const lower_is_rim = ring == bands;
        bool const upper_is_rim = ring + 1 == bands;
        for (int i = 0; i < segments; ++i) {
            double const lon0 = longitude_of(i);
            double const lon1 = longitude_of(i + 1);
            double const lat_mid = 0.5 * (lat0 + lat1);
            double const lon_mid = 0.5 * (lon0 + lon1);
            Vec3d const hint =
                direction(Vec3d{std::cos(lat_mid) * std::cos(lon_mid),
                                std::cos(lat_mid) * std::sin(lon_mid), std::sin(lat_mid)});
            if (ring == 0) {
                Vec3d const pole = surface(lat0, lon_mid, offset);
                Vec3d const p1 = surface(lat1, lon1, offset);
                Vec3d const p2 = surface(lat1, lon0, offset);
                addTri(mesh, pole, p1, p2, facetNormal(pole, p1, p2, hint),
                       {smooth(lat0, lon_mid), smooth(lat1, lon1), smooth(lat1, lon0)},
                       grid(lat0, lon_mid, offset), grid(lat1, lon1, offset),
                       grid(lat1, lon0, offset), {false, upper_is_rim, false});
            } else if (ring == rings - 1) {
                Vec3d const p0 = surface(lat0, lon0, offset);
                Vec3d const p1 = surface(lat0, lon1, offset);
                Vec3d const pole = surface(lat1, lon_mid, offset);
                addTri(mesh, p0, p1, pole, facetNormal(p0, p1, pole, hint),
                       {smooth(lat0, lon0), smooth(lat0, lon1), smooth(lat1, lon_mid)},
                       grid(lat0, lon0, offset), grid(lat0, lon1, offset),
                       grid(lat1, lon_mid, offset), {lower_is_rim, false, false});
            } else {
                Vec3d const p0 = surface(lat0, lon0, offset);
                Vec3d const p1 = surface(lat0, lon1, offset);
                Vec3d const p2 = surface(lat1, lon1, offset);
                Vec3d const p3 = surface(lat1, lon0, offset);
                addQuad(mesh, p0, p1, p2, p3, facetNormal(p0, p1, p2, hint),
                        {smooth(lat0, lon0), smooth(lat0, lon1), smooth(lat1, lon1),
                         smooth(lat1, lon0)},
                        grid(lat0, lon0, offset), grid(lat0, lon1, offset),
                        grid(lat1, lon1, offset), grid(lat1, lon0, offset),
                        {lower_is_rim, false, upper_is_rim, false});
            }
        }
    };
    for (int ring = 0; ring < bands; ++ring) hemisphere_band(ring);
    if (h > 0.0) {
        for (int i = 0; i < segments; ++i) {
            double const lon0 = longitude_of(i);
            double const lon1 = longitude_of(i + 1);
            double const lon_mid = 0.5 * (lon0 + lon1);
            Vec3d const hint = direction(Vec3d{std::cos(lon_mid), std::sin(lon_mid), 0.0});
            Vec3d const p0 = surface(0.0, lon0, -h);
            Vec3d const p1 = surface(0.0, lon1, -h);
            Vec3d const p2 = surface(0.0, lon1, h);
            Vec3d const p3 = surface(0.0, lon0, h);
            addQuad(mesh, p0, p1, p2, p3, facetNormal(p0, p1, p2, hint),
                    {smooth(0.0, lon0), smooth(0.0, lon1), smooth(0.0, lon1), smooth(0.0, lon0)},
                    Vec3d{lon0 * radius, -h, radius}, Vec3d{lon1 * radius, -h, radius},
                    Vec3d{lon1 * radius, h, radius}, Vec3d{lon0 * radius, h, radius},
                    {true, false, true, false});
        }
    }
    for (int ring = bands; ring < rings; ++ring) hemisphere_band(ring);
}

/// \brief Emits a k_sphere: `rings` latitude bands (south pole to north pole) by
///   `segments` longitudes starting at world +x, CCW seen from +z; the two polar bands are
///   triangle fans, every other band quads.
/// \detail addRound in the world frame with h = 0 and rings / 2 bands per hemisphere. The only
///   crease is the equator. local_position is (longitude * R, latitude * R, R). Yaw ignored.
/// \pre `rings` is even and at least 2.
void addSphere(StructureMesh& mesh, StructurePrimitive const& s, int segments, int rings) {
    addRound(mesh, Vec3d{s.center_x_mm, s.center_y_mm, s.center_z_mm}, Vec3d{1.0, 0.0, 0.0},
             Vec3d{0.0, 1.0, 0.0}, Vec3d{0.0, 0.0, 1.0}, s.radius_mm, 0.0, segments, rings / 2);
}

/// \brief One polyline of a bend's cross-section, in the section plane (x = s along u(phi), z up,
///   both relative to the centreline), to be revolved.
/// \detail `hints[i]` is an in-plane direction with a positive component along segment i's
///   outward normal. `normals[i]` is the in-plane unit normal of the untessellated profile at
///   point i. `crease_first`/`crease_last`: whether the revolution edge through the first /
///   last point is a crease. `lip_ref`: the grid reference angle of a sweep-end lip or cut (its end
///   angle); empty for a shell, which grids from the sweep start.
struct BendProfile {
    std::vector<Vec3d> points;
    std::vector<Vec3d> hints;
    std::vector<Vec3d> normals;
    bool crease_first = false;
    bool crease_last = false;
    std::optional<double> lip_ref;
};

/// \brief A bend's frame: world placement of a section point at revolution angle phi, and its
///   grid-local coordinate.
struct BendFrame {
    StructurePrimitive const& bend;
    double side = 1.0;

    /// \brief The world horizontal unit direction u(phi) = (cos(yaw + phi), sin(yaw + phi), 0).
    Vec3d u(double phi) const {
        return {std::cos(bend.yaw_rad + phi), std::sin(bend.yaw_rad + phi), 0.0};
    }
    /// \brief u(phi) turned +90 degrees about +z: the direction of increasing phi.
    Vec3d tangent(double phi) const {
        return {-std::sin(bend.yaw_rad + phi), std::cos(bend.yaw_rad + phi), 0.0};
    }
    /// \brief The world position of in-plane section point (x = s, z) at angle phi: centre +
    ///   (bend_radius_mm + s) * u(phi), height center_z + z.
    Vec3d point(double phi, Vec3d const& section) const {
        Vec3d const dir = u(phi);
        double const reach = bend.bend_radius_mm + section.x;
        return {bend.center_x_mm + reach * dir.x, bend.center_y_mm + reach * dir.y,
                bend.center_z_mm + section.z};
    }
    /// \brief In-plane direction `hint` (x along u, z up) as a world vector at angle phi.
    Vec3d liftHint(double phi, Vec3d const& hint) const {
        Vec3d const dir = u(phi);
        return {hint.x * dir.x, hint.x * dir.y, hint.z};
    }

    /// \brief The grid coordinate of section point `section` at angle `phi`.
    /// \detail Corner: (r * (angle - ref), bend_radius_mm * phi + grid_offset_y_mm, r) with r and
    ///   angle the point's radial distance and arc angle about the tube centre (as arcGridLocal)
    ///   and ref the lip's end angle or the sweep start. Bowl, with h = bend_rad / 2, the point's
    ///   horizontal offset p = s * u(phi) and the reference directions e1 = u(h - pi/2), e2 = u(h):
    ///   angle = atan2(p . e1, -z), (r * (angle - ref), grid_offset_y_mm + p . e2, r), ref =
    ///   min(sweep_start, -(sweep_start + sweep)) for a shell and lip_ref * sin(h - phi) for a lip
    ///   -- the grid of the level arc whose cross-section is the bowl's mirrored about its axis,
    ///   continued past that arc's end.
    /// \todo ISSUE 26-11-03-25 The bowl's apex cell shows a hatched grid patch.
    Vec3d grid(double phi, Vec3d const& section, std::optional<double> lip_ref) const {
        double const radial = std::sqrt(section.x * section.x + section.z * section.z);
        if (bend.bend_radius_mm > 0.0) {
            double const angle = std::atan2(section.x, -section.z);
            double const ref = lip_ref.value_or(bend.sweep_start_rad);
            return {radial * (angle - ref), bend.bend_radius_mm * phi + bend.grid_offset_y_mm,
                    radial};
        }
        double const half = 0.5 * bend.bend_rad;
        double const across = section.x * std::sin(half - phi);
        double const along = section.x * std::cos(phi - half);
        double const angle = std::atan2(across, -section.z);
        double const ref = lip_ref.has_value() ? *lip_ref * std::sin(half - phi)
                                               : std::min(bend.sweep_start_rad,
                                                          -(bend.sweep_start_rad + bend.sweep_rad));
        return {radial * (angle - ref), bend.grid_offset_y_mm + along, radial};
    }
};

/// \brief Revolves `profile` over [0, bend_rad] in `steps` equal steps: one flat quad per
///   profile segment and step (a triangle where a profile point lies on the bend axis), each
///   normal the facet's outward normal, each vertex's smooth normal its profile point's
///   `normals` entry lifted into the section plane at the vertex's own revolution angle.
/// \detail Crease edges: the revolution edges through the profile's first / last point when
///   `crease_first` / `crease_last`, and the profile edges at phi = 0 / bend_rad (the rims) unless
///   that end is joined; never a revolution or profile seam.
void revolveBendProfile(StructureMesh& mesh, BendFrame const& f, BendProfile const& profile,
                        int steps) {
    StructurePrimitive const& b = f.bend;
    std::size_t const last = profile.points.size() - 1;
    for (int j = 0; j < steps; ++j) {
        double const phi0 = b.bend_rad * static_cast<double>(j) / static_cast<double>(steps);
        double const phi1 = b.bend_rad * static_cast<double>(j + 1) / static_cast<double>(steps);
        double const phi_mid = 0.5 * (phi0 + phi1);
        bool const rim_start = j == 0 && !b.start_joined;
        bool const rim_end = j == steps - 1 && !b.end_joined;
        for (std::size_t i = 0; i < last; ++i) {
            Vec3d const& s0 = profile.points[i];
            Vec3d const& s1 = profile.points[i + 1];
            Vec3d const c00 = f.point(phi0, s0);
            Vec3d const c01 = f.point(phi1, s0);
            Vec3d const c11 = f.point(phi1, s1);
            Vec3d const c10 = f.point(phi0, s1);
            Vec3d const g00 = f.grid(phi0, s0, profile.lip_ref);
            Vec3d const g01 = f.grid(phi1, s0, profile.lip_ref);
            Vec3d const g11 = f.grid(phi1, s1, profile.lip_ref);
            Vec3d const g10 = f.grid(phi0, s1, profile.lip_ref);
            Vec3d const hint = f.liftHint(phi_mid, profile.hints[i]);
            Vec3d const n00 = f.liftHint(phi0, profile.normals[i]);
            Vec3d const n01 = f.liftHint(phi1, profile.normals[i]);
            Vec3d const n11 = f.liftHint(phi1, profile.normals[i + 1]);
            Vec3d const n10 = f.liftHint(phi0, profile.normals[i + 1]);
            bool const first_crease = i == 0 && profile.crease_first;
            bool const last_crease = i + 1 == last && profile.crease_last;
            bool const s0_on_axis = std::abs(b.bend_radius_mm + s0.x) < 1e-9;
            bool const s1_on_axis = std::abs(b.bend_radius_mm + s1.x) < 1e-9;
            if (s0_on_axis && s1_on_axis) continue;
            if (s0_on_axis) {
                addTri(mesh, c01, c11, c10, facetNormal(c01, c11, c10, hint), {n01, n11, n10}, g01,
                       g11, g10, {rim_end, last_crease, rim_start});
            } else if (s1_on_axis) {
                addTri(mesh, c00, c01, c11, facetNormal(c00, c01, c11, hint), {n00, n01, n11}, g00,
                       g01, g11, {first_crease, rim_end, rim_start});
            } else {
                Vec3d const n = normalize(cross(c11 - c00, c10 - c01));
                addQuad(mesh, c00, c01, c11, c10, dot(n, hint) < 0.0 ? n * -1.0 : n,
                        {n00, n01, n11, n10}, g00, g01, g11, g10,
                        {first_crease, rim_end, last_crease, rim_start});
            }
        }
    }
}

/// \brief The planar end cross-section of a bend at `phi` (0 or bend_rad): the ring between the
///   two shells across the sweep, its normal pointing out of the solid along -/+ side *
///   tangent(phi), the r_lo/r_hi arcs and the faced sweep-end radials a crease.
void addBendEndRing(StructureMesh& mesh, BendFrame const& f, double r_lo, double r_hi, int segs,
                    double phi, double out_sign, bool start_faced, bool end_faced) {
    StructurePrimitive const& b = f.bend;
    double const da = b.sweep_rad / static_cast<double>(segs);
    Vec3d const t = f.tangent(phi);
    Vec3d const hint = t * (out_sign * f.side);
    for (int i = 0; i < segs; ++i) {
        Vec3d const d0 = arcRadial(b.sweep_start_rad + static_cast<double>(i) * da);
        Vec3d const d1 = arcRadial(b.sweep_start_rad + static_cast<double>(i + 1) * da);
        std::array<Vec3d, 4> const section{
            Vec3d{r_lo * d0.x, 0.0, r_lo * d0.z}, Vec3d{r_hi * d0.x, 0.0, r_hi * d0.z},
            Vec3d{r_hi * d1.x, 0.0, r_hi * d1.z}, Vec3d{r_lo * d1.x, 0.0, r_lo * d1.z}};
        std::array<Vec3d, 4> p{};
        std::array<Vec3d, 4> g{};
        for (std::size_t k = 0; k < 4; ++k) {
            p[k] = f.point(phi, section[k]);
            g[k] = f.grid(phi, section[k], std::nullopt);
        }
        addQuad(mesh, p[0], p[1], p[2], p[3], hint, g[0], g[1], g[2], g[3],
                {i == 0 && start_faced, true, i == segs - 1 && end_faced, true});
    }
}

/// \brief The profile of a bend's finished sweep end at angle `a` (outward tangent `tan_sign *
///   arcTangent(a)`): a straight radial cut from r_lo to r_hi, or a rounded lip's semicircle of
///   `cap_segs` segments bulging along the outward tangent; both edges where it meets the shells
///   a crease.
BendProfile bendEndCapProfile(double a, double r_lo, double r_hi, double tan_sign, ArcEdge edge,
                              int cap_segs) {
    Vec3d const rad = arcRadial(a);
    Vec3d const out_tan{tan_sign * arcTangent(a).x, 0.0, tan_sign * arcTangent(a).z};
    BendProfile profile;
    profile.crease_first = true;
    profile.crease_last = true;
    profile.lip_ref = a;
    if (edge == ArcEdge::k_straight) {
        profile.points = {rad * r_lo, rad * r_hi};
        profile.hints = {out_tan};
        profile.normals = {out_tan, out_tan};
        return profile;
    }
    double const r_mid = 0.5 * (r_lo + r_hi);
    double const half_t = 0.5 * (r_hi - r_lo);
    auto const dir = [&](double phi) { return rad * std::cos(phi) + out_tan * std::sin(phi); };
    double const dphi = std::numbers::pi / static_cast<double>(cap_segs);
    for (int i = 0; i <= cap_segs; ++i) {
        profile.points.push_back(rad * r_mid + dir(static_cast<double>(i) * dphi) * half_t);
        profile.normals.push_back(dir(static_cast<double>(i) * dphi));
    }
    for (int i = 0; i < cap_segs; ++i) {
        profile.hints.push_back(dir((static_cast<double>(i) + 0.5) * dphi));
    }
    return profile;
}

/// \brief A cylindrical shell's profile at `radius` across the sweep in `segs` segments, its
///   outward side away from the tube axis for `sign` +1, toward it for -1.
BendProfile bendShellProfile(StructurePrimitive const& b, double radius, int segs, double sign,
                             bool crease_first, bool crease_last) {
    BendProfile profile;
    profile.crease_first = crease_first;
    profile.crease_last = crease_last;
    double const da = b.sweep_rad / static_cast<double>(segs);
    for (int i = 0; i <= segs; ++i) {
        Vec3d const radial = arcRadial(b.sweep_start_rad + static_cast<double>(i) * da);
        profile.points.push_back(radial * radius);
        profile.normals.push_back(radial * sign);
    }
    for (int i = 0; i < segs; ++i) {
        profile.hints.push_back(arcRadial(b.sweep_start_rad + (static_cast<double>(i) + 0.5) * da) *
                                sign);
    }
    return profile;
}

/// \brief Emits a k_bend: the cross-section's shells, faced sweep-end cuts or lips, and the end
///   cross-sections at phi = 0 and bend_rad unless joined, revolved in
///   bendRevolutionSteps(b, segments) steps. A non-positive sweep or revolution contributes no
///   geometry.
/// \detail The section count is bendSectionSegments(b, segments): a bowl covers half of the
///   mirrored cross-section an arc it closes carries and takes half that arc's count, so its
///   section points fall on the arc's and the shells meet without T-junctions at the join plane.
// ISSUE 26-10-11-11 Pipes and bends: join and mesh leftovers
void addBend(StructureMesh& mesh, StructurePrimitive const& b, std::optional<int> segments) {
    if (b.sweep_rad <= 0.0 || b.bend_rad <= 0.0) return;
    int const segs = bendSectionSegments(b, segments);
    int const steps = bendRevolutionSteps(b, segments);
    BendFrame const f{b, bendSectionSide(b)};
    bool const closed = b.sweep_rad >= 2.0 * std::numbers::pi - 1e-9;
    double const end_angle = b.sweep_start_rad + b.sweep_rad;
    bool const start_faced = !closed && bendSweepEndFaced(b, b.sweep_start_rad);
    bool const end_faced = !closed && bendSweepEndFaced(b, end_angle);
    double const thickness = std::max(0.0, b.thickness_mm);
    double const r_lo = b.arc_concave ? b.radius_mm : std::max(0.0, b.radius_mm - thickness);
    double const r_hi = b.arc_concave ? b.radius_mm + thickness : b.radius_mm;

    if (r_hi - r_lo < 1e-6) {
        revolveBendProfile(mesh, f,
                           bendShellProfile(b, b.radius_mm, segs, b.arc_concave ? -1.0 : 1.0,
                                            start_faced, end_faced),
                           steps);
        return;
    }
    revolveBendProfile(mesh, f, bendShellProfile(b, r_lo, segs, -1.0, start_faced, end_faced),
                       steps);
    revolveBendProfile(mesh, f, bendShellProfile(b, r_hi, segs, 1.0, start_faced, end_faced),
                       steps);
    int const cap_segs = std::max(2, k_arc_edge_segments);
    if (start_faced) {
        revolveBendProfile(
            mesh, f, bendEndCapProfile(b.sweep_start_rad, r_lo, r_hi, -1.0, b.arc_edge, cap_segs),
            steps);
    }
    if (end_faced) {
        revolveBendProfile(
            mesh, f, bendEndCapProfile(end_angle, r_lo, r_hi, 1.0, b.arc_edge, cap_segs), steps);
    }
    if (!b.start_joined) {
        addBendEndRing(mesh, f, r_lo, r_hi, segs, 0.0, -1.0, start_faced, end_faced);
    }
    if (!b.end_joined) {
        addBendEndRing(mesh, f, r_lo, r_hi, segs, b.bend_rad, 1.0, start_faced, end_faced);
    }
}

}  // namespace

int structureArcSegments(double radius_mm, double sweep_rad) {
    if (!(radius_mm > 0.0) || !(sweep_rad > 0.0) || !std::isfinite(radius_mm) ||
        !std::isfinite(sweep_rad)) {
        return 2;
    }
    double theta = k_structure_turn_rad;
    if (radius_mm > k_structure_gap_mm) {
        theta = std::min(theta, 2.0 * std::acos(1.0 - k_structure_gap_mm / radius_mm));
    }
    double const wanted = std::ceil(sweep_rad / theta);
    int const n = wanted >= static_cast<double>(k_structure_max_segments)
                      ? k_structure_max_segments
                      : std::max(2, static_cast<int>(wanted));
    return n + (n % 2);
}

int bendRevolutionSteps(StructurePrimitive const& bend, std::optional<int> arc_segments) {
    int const segs = bendSectionSegments(bend, arc_segments);
    double const r_hi = outerShellRadius(bend);
    double const chord = 2.0 * r_hi * std::sin(bend.sweep_rad / (2.0 * segs));
    double const reach = bend.bend_radius_mm + r_hi;
    int const by_angle = static_cast<int>(std::ceil(bend.bend_rad / k_bend_step_rad));
    double const by_length_d = std::ceil(bend.bend_rad * reach / chord);
    int const by_length =
        by_length_d >= k_bend_max_steps ? k_bend_max_steps : static_cast<int>(by_length_d);
    return std::min(k_bend_max_steps, std::max({2, by_angle, by_length}));
}

// ISSUE 26-10-11-09 Box cuts: export, order and flag-tunnel readability
bool creaseContinues(StructurePlanarFace const& face, std::array<float, 3> const& a,
                     std::array<float, 3> const& b, std::span<StructurePlanarFace const> faces,
                     std::span<StructurePrimitive const> solids) {
    Vec3d const va = toVec3d(a);
    Vec3d const vb = toVec3d(b);
    Vec3d const n_f = toVec3d(face.normal);
    Vec3d const midpoint = (va + vb) * 0.5;

    Vec3d centroid{};
    for (std::array<float, 3> const& corner : face.corners) centroid = centroid + toVec3d(corner);
    centroid = centroid * (1.0 / static_cast<double>(face.corners.size()));

    Vec3d const edge_dir = normalize(vb - va);
    Vec3d outward = normalize(cross(n_f, edge_dir));
    if (dot(outward, midpoint - centroid) < 0.0) outward = outward * -1.0;

    auto inset_toward = [&](Vec3d const& endpoint) {
        return endpoint + normalize(midpoint - endpoint) * k_outline_edge_inset_mm;
    };
    std::array<Vec3d, 3> const sample_bases{midpoint, inset_toward(va), inset_toward(vb)};
    for (Vec3d const& base : sample_bases) {
        Vec3d const sample = base + outward * k_outline_touch_tolerance_mm;
        if (!sampleCoveredByAnyOtherFace(sample, face.structure_index, faces, n_f, solids)) {
            return false;
        }
    }
    return true;
}

StructureMesh buildStructureMesh(GameMap const& map, std::optional<int> arc_segments) {
    StructureMesh mesh;
    mesh.batches.reserve(map.structures.size());
    std::vector<StructurePlanarFace> planar_faces;
    std::vector<FaceEdgeSlots> planar_face_slots;
    std::vector<bool> in_feature(map.structures.size(), false);
    for (MapFeature const& feature : map.features) {
        std::size_t const run_end =
            std::min(map.structures.size(),
                     static_cast<std::size_t>(feature.first_structure) + feature.structure_count);
        for (std::size_t i = feature.first_structure; i < run_end; ++i) in_feature[i] = true;
    }
    for (std::size_t s_idx = 0; s_idx < map.structures.size(); ++s_idx) {
        StructurePrimitive const& s = map.structures[s_idx];
        auto const first_index = static_cast<std::uint32_t>(mesh.indices.size());
        if (in_feature[s_idx]) {
            mesh.batches.push_back(StructureBatch{first_index, 0, s.style});
            continue;
        }
        bool const has_grid_offset =
            s.kind == StructureKind::k_box || s.kind == StructureKind::k_wedge;
        Vec3d const grid_offset =
            has_grid_offset ? Vec3d{s.grid_offset_x_mm, s.grid_offset_y_mm, s.grid_offset_z_mm}
            : s.kind == StructureKind::k_arc ? Vec3d{0.0, s.grid_offset_y_mm, 0.0}
                                             : Vec3d{};
        LocalToWorld x{std::cos(s.yaw_rad),
                       std::sin(s.yaw_rad),
                       {s.center_x_mm, s.center_y_mm, s.center_z_mm},
                       grid_offset,
                       s.kind == StructureKind::k_arc ? s.slope : 0.0};
        if (structureTilted(s)) {
            StructureAxes const a = structureAxes(s);
            x.tilted = true;
            x.axis_x = Vec3d{a.x.x, a.x.y, a.x.z};
            x.axis_y = Vec3d{a.y.x, a.y.y, a.y.z};
            x.axis_z = Vec3d{a.z.x, a.z.y, a.z.z};
        }
        switch (s.kind) {
            case StructureKind::k_box:
                addBox(mesh, x, s, s_idx, &planar_faces, &planar_face_slots);
                break;
            case StructureKind::k_wedge:
                addWedge(mesh, x, s.half_x_mm, s.half_y_mm, s.half_z_mm, s_idx, &planar_faces,
                         &planar_face_slots);
                break;
            case StructureKind::k_arc:
                addArc(mesh, x, s, arcSweepSegments(s, arc_segments), s_idx, &planar_faces,
                       &planar_face_slots);
                break;
            case StructureKind::k_frustum:
                addFrustum(mesh, s,
                           arc_segments
                               ? std::max(3, *arc_segments)
                               : structureArcSegments(std::max(s.radius_mm, s.top_radius_mm),
                                                      2.0 * std::numbers::pi),
                           s_idx, &planar_faces, &planar_face_slots);
                break;
            case StructureKind::k_sphere:
                if (arc_segments) {
                    addSphere(mesh, s, std::max(3, *arc_segments), k_structure_fixed_sphere_rings);
                } else {
                    int const n = structureArcSegments(s.radius_mm, 2.0 * std::numbers::pi);
                    int const longitudes = (n + 3) / 4 * 4;
                    addSphere(mesh, s, longitudes, longitudes / 2);
                }
                break;
            case StructureKind::k_capsule: {
                StructureAxes const axes = structureAxes(s);
                Vec3d const center{s.center_x_mm, s.center_y_mm, s.center_z_mm};
                int longitudes = 0;
                int bands = 0;
                if (arc_segments) {
                    longitudes = std::max(3, *arc_segments);
                    bands = k_structure_fixed_sphere_rings / 2;
                } else {
                    int const n = structureArcSegments(s.radius_mm, 2.0 * std::numbers::pi);
                    longitudes = (n + 3) / 4 * 4;
                    bands = longitudes / 4;
                }
                addRound(mesh, center, Vec3d{axes.x.x, axes.x.y, axes.x.z},
                         Vec3d{axes.y.x, axes.y.y, axes.y.z}, Vec3d{axes.z.x, axes.z.y, axes.z.z},
                         s.radius_mm, s.half_z_mm, longitudes, bands);
                break;
            }
            case StructureKind::k_bend:
                addBend(mesh, s, arc_segments);
                break;
        }
        auto const index_count = static_cast<std::uint32_t>(mesh.indices.size()) - first_index;
        mesh.batches.push_back(StructureBatch{first_index, index_count, s.style});
    }
    suppressContinuedCreases(planar_faces, map.structures, planar_face_slots, &mesh.vertices);
    return mesh;
}

}  // namespace unbound::render3d
