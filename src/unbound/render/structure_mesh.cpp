#include "src/unbound/render/structure_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/world/structure_primitive.hpp"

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
                           std::array<float, 4> const& edge_mm) {
    return StructureVertex{
        {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)},
        {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)},
        {static_cast<float>(g.x), static_cast<float>(g.y), static_cast<float>(g.z)},
        edge_mm};
}

// Yaw-about-+z transform from a primitive's local frame to world millimetres.
struct LocalToWorld {
    double cos_yaw = 1.0;
    double sin_yaw = 0.0;
    Vec3d center{};

    Vec3d point(Vec3d const& l) const {
        return {cos_yaw * l.x - sin_yaw * l.y + center.x, sin_yaw * l.x + cos_yaw * l.y + center.y,
                l.z + center.z};
    }
    Vec3d normal(Vec3d const& n) const {
        return {cos_yaw * n.x - sin_yaw * n.y, sin_yaw * n.x + cos_yaw * n.y, n.z};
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
// ordered the same as p0..p3.
bool addQuad(StructureMesh& mesh, Vec3d p0, Vec3d p1, Vec3d p2, Vec3d p3, Vec3d const& n, Vec3d g0,
             Vec3d g1, Vec3d g2, Vec3d g3, std::array<bool, 4> const& crease = k_all_edges4) {
    std::array<std::array<float, 4>, 4> edge = quadEdgeMm(p0, p1, p2, p3, crease);
    bool const swapped = dot(cross(p1 - p0, p2 - p0), n) < 0.0;
    if (swapped) {
        std::swap(p1, p3);
        std::swap(g1, g3);
        std::swap(edge[1], edge[3]);
    }
    auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(p0, n, g0, edge[0]));
    mesh.vertices.push_back(makeVertex(p1, n, g1, edge[1]));
    mesh.vertices.push_back(makeVertex(p2, n, g2, edge[2]));
    mesh.vertices.push_back(makeVertex(p3, n, g3, edge[3]));
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + i);
    return swapped;
}

// Same as addQuad but for a triangle (no fourth edge/corner). `g0..g2` are
// each corner's structure-local grid coordinate.
bool addTri(StructureMesh& mesh, Vec3d p0, Vec3d p1, Vec3d p2, Vec3d const& n, Vec3d g0, Vec3d g1,
            Vec3d g2, std::array<bool, 3> const& crease = k_all_edges3) {
    std::array<std::array<float, 4>, 3> edge = triEdgeMm(p0, p1, p2, crease);
    bool const swapped = dot(cross(p1 - p0, p2 - p0), n) < 0.0;
    if (swapped) {
        std::swap(p1, p2);
        std::swap(g1, g2);
        std::swap(edge[1], edge[2]);
    }
    auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(p0, n, g0, edge[0]));
    mesh.vertices.push_back(makeVertex(p1, n, g1, edge[1]));
    mesh.vertices.push_back(makeVertex(p2, n, g2, edge[2]));
    for (std::uint32_t i : {0u, 1u, 2u}) mesh.indices.push_back(base + i);
    return swapped;
}

// Adds a quad given LOCAL corners + LOCAL outward normal, transformed to world, reporting the same
// winding-swap flag as addQuad. The grid-local coordinate baked into each vertex is the corner's
// own local Cartesian position (box/wedge and every flat arc feature use this identity mapping;
// addArcLocalQuad below overrides it for an arc's curved shells).
bool addLocalQuad(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                  Vec3d const& l2, Vec3d const& l3, Vec3d const& ln,
                  std::array<bool, 4> const& crease = k_all_edges4) {
    return addQuad(mesh, x.point(l0), x.point(l1), x.point(l2), x.point(l3), x.normal(ln), l0, l1,
                   l2, l3, crease);
}

// Adds a triangle given LOCAL corners + LOCAL outward normal, transformed to world, reporting the
// same winding-swap flag as addTri; grid-local coordinate is the identity mapping (see
// addLocalQuad).
bool addLocalTri(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                 Vec3d const& l2, Vec3d const& ln,
                 std::array<bool, 3> const& crease = k_all_edges3) {
    return addTri(mesh, x.point(l0), x.point(l1), x.point(l2), x.normal(ln), l0, l1, l2, crease);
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
                   arcGridLocal(l0, start), arcGridLocal(l1, start), arcGridLocal(l2, start),
                   arcGridLocal(l3, start), crease);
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

void addBox(StructureMesh& mesh, LocalToWorld const& x, double hx, double hy, double hz,
            std::size_t structure_index, std::vector<StructurePlanarFace>* faces,
            std::vector<FaceEdgeSlots>* slots) {
    // Eight corners in the primitive's local frame.
    Vec3d const c000{-hx, -hy, -hz}, c100{hx, -hy, -hz}, c110{hx, hy, -hz}, c010{-hx, hy, -hz};
    Vec3d const c001{-hx, -hy, hz}, c101{hx, -hy, hz}, c111{hx, hy, hz}, c011{-hx, hy, hz};
    // addQuad auto-orients winding, so each face just needs its four coplanar
    // corners and its outward normal. Every box edge is a crease.
    addFacetedQuad(mesh, x, c100, c110, c111, c101, {1, 0, 0}, structure_index, faces,
                   slots);  // +x
    addFacetedQuad(mesh, x, c000, c010, c011, c001, {-1, 0, 0}, structure_index, faces,
                   slots);  // -x
    addFacetedQuad(mesh, x, c010, c110, c111, c011, {0, 1, 0}, structure_index, faces,
                   slots);  // +y
    addFacetedQuad(mesh, x, c000, c100, c101, c001, {0, -1, 0}, structure_index, faces,
                   slots);  // -y
    addFacetedQuad(mesh, x, c001, c101, c111, c011, {0, 0, 1}, structure_index, faces,
                   slots);  // +z top
    addFacetedQuad(mesh, x, c000, c100, c110, c010, {0, 0, -1}, structure_index, faces,
                   slots);  // -z bottom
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
// from the axis when `sign` is +1, toward it when -1. The two rim edges
// (y = +-half_len) are always a crease; the seams between segments are not,
// except the two sweep-end edges (segment 0's start, the last segment's end)
// which are a crease unless the pipe is `closed` (no sweep ends then).
void addArcShell(StructureMesh& mesh, LocalToWorld const& x, double radius, double start,
                 double sweep, double half_len, int segs, double sign, bool closed) {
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
        std::array<bool, 4> const crease{i == 0 && !closed, true, i == segs - 1 && !closed, true};
        addArcLocalQuad(mesh, x, p0, p1, p2, p3, {sign * dm.x, 0.0, sign * dm.z}, start, crease);
    }
}

// One annular end face of a pipe at y == `y` (outward normal +y or -y per
// `sign`), the ring between the inner and outer shells across the sweep. The
// r_lo/r_hi arc edges are always a crease; the radial seams between quads are
// not, except the first quad's start and the last quad's end (the sweep-end
// radial edges).
void addArcEndRing(StructureMesh& mesh, LocalToWorld const& x, double r_lo, double r_hi,
                   double start, double sweep, double y, int segs, double sign) {
    double const da = sweep / static_cast<double>(segs);
    Vec3d const n{0.0, sign, 0.0};
    for (int i = 0; i < segs; ++i) {
        Vec3d const d0 = arcRadial(start + static_cast<double>(i) * da);
        Vec3d const d1 = arcRadial(start + static_cast<double>(i + 1) * da);
        std::array<bool, 4> const crease{i == 0, true, i == segs - 1, true};
        addArcLocalQuad(mesh, x, {r_lo * d0.x, y, r_lo * d0.z}, {r_hi * d0.x, y, r_hi * d0.z},
                        {r_hi * d1.x, y, r_hi * d1.z}, {r_lo * d1.x, y, r_lo * d1.z}, n, start,
                        crease);
    }
}

// The finished edge at one sweep end (angle `a`, whose outward tangent is
// `tan_sign * arcTangent(a)`): either a flat radial cut joining the two
// shells (all four edges a crease), or a rounded lip -- a half-cylinder of
// radius (r_hi-r_lo)/2 bulging outward (its two rim edges a crease, the
// profile seams between quads not, except where the first/last quad meets a
// shell).
void addArcEndCap(StructureMesh& mesh, LocalToWorld const& x, double a, double r_lo, double r_hi,
                  double half_len, double tan_sign, ArcEdge edge, int cap_segs,
                  std::size_t structure_index, std::vector<StructurePlanarFace>* faces,
                  std::vector<FaceEdgeSlots>* slots) {
    Vec3d const rad = arcRadial(a);
    Vec3d const out_tan{tan_sign * arcTangent(a).x, 0.0, tan_sign * arcTangent(a).z};
    if (edge == ArcEdge::k_straight) {
        auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
        bool const swapped = addArcLocalQuad(mesh, x, {r_lo * rad.x, -half_len, r_lo * rad.z},
                                             {r_hi * rad.x, -half_len, r_hi * rad.z},
                                             {r_hi * rad.x, half_len, r_hi * rad.z},
                                             {r_lo * rad.x, half_len, r_lo * rad.z}, out_tan, a);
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
        std::array<bool, 4> const crease{i == 0, true, i == cap_segs - 1, true};
        addArcLocalQuad(mesh, x, {center.x + half_t * u0.x, -half_len, center.z + half_t * u0.z},
                        {center.x + half_t * u0.x, half_len, center.z + half_t * u0.z},
                        {center.x + half_t * u1.x, half_len, center.z + half_t * u1.z},
                        {center.x + half_t * u1.x, -half_len, center.z + half_t * u1.z}, nm, a,
                        crease);
    }
}

// Arc: a thick-walled pipe. The ride surface stays at `radius`; the wall's
// other shell sits `thickness` away on the non-ride side (outward for a concave
// ride, inward for convex). Inner + outer shells, two annular end faces, and a
// finished edge (flat or rounded) at each sweep end. A non-positive sweep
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

    // Degenerate (zero) wall: a single ride shell, normal on the ride side.
    if (r_hi - r_lo < 1e-6) {
        addArcShell(mesh, x, arc.radius_mm, start, sweep, half_len, segs,
                    arc.arc_concave ? -1.0 : 1.0, closed);
        return;
    }

    addArcShell(mesh, x, r_lo, start, sweep, half_len, segs, -1.0, closed);  // inner
    addArcShell(mesh, x, r_hi, start, sweep, half_len, segs, 1.0, closed);   // outer
    if (closed) return;  // a closed ring has no end faces or edge lips
    addArcEndRing(mesh, x, r_lo, r_hi, start, sweep, half_len, segs, 1.0);
    addArcEndRing(mesh, x, r_lo, r_hi, start, sweep, -half_len, segs, -1.0);
    int const cap_segs = std::max(2, k_arc_edge_segments);
    addArcEndCap(mesh, x, start, r_lo, r_hi, half_len, -1.0, arc.arc_edge, cap_segs,
                 structure_index, faces, slots);
    addArcEndCap(mesh, x, start + sweep, r_lo, r_hi, half_len, 1.0, arc.arc_edge, cap_segs,
                 structure_index, faces, slots);
}

Vec3d toVec3d(std::array<float, 3> const& a) {
    return {static_cast<double>(a[0]), static_cast<double>(a[1]), static_cast<double>(a[2])};
}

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
        if (edge_len < 1e-9) continue;
        double const side = dot(cross(edge, p - vi), n) / edge_len;
        if (side < -1e-6) return false;
    }
    return true;
}

// Whether some face of `faces`, belonging to a structure other than `own_structure_index` and
// whose normal agrees with `n_f` within k_outline_coplanar_normal_tol, covers sample point `p`
// (pointOnFacePlaneAndInside).
bool sampleCoveredByAnyOtherFace(Vec3d const& p, std::size_t own_structure_index,
                                 std::span<StructurePlanarFace const> faces, Vec3d const& n_f) {
    for (StructurePlanarFace const& g : faces) {
        if (g.structure_index == own_structure_index) continue;
        if (dot(toVec3d(g.normal), n_f) <= 1.0 - k_outline_coplanar_normal_tol) continue;
        if (pointOnFacePlaneAndInside(p, g)) return true;
    }
    return false;
}

// Suppresses (sets to k_no_edge_mm) every collected face's edge for which creaseContinues holds,
// on that edge's component across every vertex of that face.
void suppressContinuedCreases(std::vector<StructurePlanarFace> const& faces,
                              std::vector<FaceEdgeSlots> const& slots,
                              std::vector<StructureVertex>* vertices) {
    std::span<StructurePlanarFace const> const all_faces(faces);
    for (std::size_t f = 0; f < faces.size(); ++f) {
        StructurePlanarFace const& face = faces[f];
        FaceEdgeSlots const& edge_slots = slots[f];
        std::size_t const count = face.corners.size();
        for (std::size_t i = 0; i < count; ++i) {
            if (!creaseContinues(face, face.corners[i], face.corners[(i + 1) % count], all_faces)) {
                continue;
            }
            std::uint8_t const component = edge_slots.component[i];
            for (std::size_t v = 0; v < count; ++v) {
                (*vertices)[edge_slots.vertex_base + v].edge_mm[component] = k_no_edge_mm;
            }
        }
    }
}

}  // namespace

bool creaseContinues(StructurePlanarFace const& face, std::array<float, 3> const& a,
                     std::array<float, 3> const& b, std::span<StructurePlanarFace const> faces) {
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
        if (!sampleCoveredByAnyOtherFace(sample, face.structure_index, faces, n_f)) return false;
    }
    return true;
}

StructureMesh buildStructureMesh(GameMap const& map, int arc_segments) {
    StructureMesh mesh;
    mesh.batches.reserve(map.structures.size());
    std::vector<StructurePlanarFace> planar_faces;
    std::vector<FaceEdgeSlots> planar_face_slots;
    for (std::size_t s_idx = 0; s_idx < map.structures.size(); ++s_idx) {
        StructurePrimitive const& s = map.structures[s_idx];
        auto const first_index = static_cast<std::uint32_t>(mesh.indices.size());
        LocalToWorld const x{std::cos(s.yaw_rad),
                             std::sin(s.yaw_rad),
                             {s.center_x_mm, s.center_y_mm, s.center_z_mm}};
        switch (s.kind) {
            case StructureKind::k_box:
                addBox(mesh, x, s.half_x_mm, s.half_y_mm, s.half_z_mm, s_idx, &planar_faces,
                       &planar_face_slots);
                break;
            case StructureKind::k_wedge:
                addWedge(mesh, x, s.half_x_mm, s.half_y_mm, s.half_z_mm, s_idx, &planar_faces,
                         &planar_face_slots);
                break;
            case StructureKind::k_arc:
                addArc(mesh, x, s, arc_segments, s_idx, &planar_faces, &planar_face_slots);
                break;
            case StructureKind::k_frustum:
            case StructureKind::k_sphere:
                break;
        }
        auto const index_count = static_cast<std::uint32_t>(mesh.indices.size()) - first_index;
        mesh.batches.push_back(StructureBatch{first_index, index_count, s.style});
    }
    suppressContinuedCreases(planar_faces, planar_face_slots, &mesh.vertices);
    return mesh;
}

}  // namespace unbound::render3d
