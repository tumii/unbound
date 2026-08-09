#include "src/unbound/render3d/structure_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/world/structure_primitive.hpp"

namespace unbound::render3d {

namespace {

struct Vec3d {
    double x = 0.0, y = 0.0, z = 0.0;
};

Vec3d operator-(Vec3d const& a, Vec3d const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3d cross(Vec3d const& a, Vec3d const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dot(Vec3d const& a, Vec3d const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec3d normalize(Vec3d const& v) {
    double const len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-9) return {0.0, 0.0, 1.0};
    return {v.x / len, v.y / len, v.z / len};
}

TerrainVertex makeVertex(Vec3d const& p, Vec3d const& n) {
    return TerrainVertex{
        {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)},
        {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)}};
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
// winding oriented so the geometric face normal agrees with `n`.
void addQuad(StructureMesh& mesh, Vec3d p0, Vec3d p1, Vec3d p2, Vec3d p3, Vec3d const& n) {
    if (dot(cross(p1 - p0, p2 - p0), n) < 0.0) std::swap(p1, p3);
    auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(p0, n));
    mesh.vertices.push_back(makeVertex(p1, n));
    mesh.vertices.push_back(makeVertex(p2, n));
    mesh.vertices.push_back(makeVertex(p3, n));
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + i);
}

void addTri(StructureMesh& mesh, Vec3d p0, Vec3d p1, Vec3d p2, Vec3d const& n) {
    if (dot(cross(p1 - p0, p2 - p0), n) < 0.0) std::swap(p1, p2);
    auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(p0, n));
    mesh.vertices.push_back(makeVertex(p1, n));
    mesh.vertices.push_back(makeVertex(p2, n));
    for (std::uint32_t i : {0u, 1u, 2u}) mesh.indices.push_back(base + i);
}

// Adds a quad given LOCAL corners + LOCAL outward normal, transformed to world.
void addLocalQuad(StructureMesh& mesh, LocalToWorld const& x, Vec3d const& l0, Vec3d const& l1,
                  Vec3d const& l2, Vec3d const& l3, Vec3d const& ln) {
    addQuad(mesh, x.point(l0), x.point(l1), x.point(l2), x.point(l3), x.normal(ln));
}

void addBox(StructureMesh& mesh, LocalToWorld const& x, double hx, double hy, double hz) {
    // Eight corners in the primitive's local frame.
    Vec3d const c000{-hx, -hy, -hz}, c100{hx, -hy, -hz}, c110{hx, hy, -hz}, c010{-hx, hy, -hz};
    Vec3d const c001{-hx, -hy, hz}, c101{hx, -hy, hz}, c111{hx, hy, hz}, c011{-hx, hy, hz};
    // addQuad auto-orients winding, so each face just needs its four coplanar
    // corners and its outward normal.
    addLocalQuad(mesh, x, c100, c110, c111, c101, {1, 0, 0});   // +x
    addLocalQuad(mesh, x, c000, c010, c011, c001, {-1, 0, 0});  // -x
    addLocalQuad(mesh, x, c010, c110, c111, c011, {0, 1, 0});   // +y
    addLocalQuad(mesh, x, c000, c100, c101, c001, {0, -1, 0});  // -y
    addLocalQuad(mesh, x, c001, c101, c111, c011, {0, 0, 1});   // +z top
    addLocalQuad(mesh, x, c000, c100, c110, c010, {0, 0, -1});  // -z bottom
}

// Wedge: box footprint whose top face slopes from z=-hz at local -x up to
// z=+hz at local +x (a ramp rising along local +x).
void addWedge(StructureMesh& mesh, LocalToWorld const& x, double hx, double hy, double hz) {
    Vec3d const a{-hx, -hy, -hz}, b{hx, -hy, -hz}, c{hx, hy, -hz}, d{-hx, hy, -hz};
    Vec3d const e{hx, -hy, hz}, f{hx, hy, hz};  // high edge at +x
    Vec3d const slope_n = normalize({-hz, 0.0, hx});
    addLocalQuad(mesh, x, a, b, c, d, {0, 0, -1});  // bottom
    addLocalQuad(mesh, x, a, e, f, d, slope_n);     // sloped ride surface
    addLocalQuad(mesh, x, b, c, f, e, {1, 0, 0});   // vertical back face (+x)
    addTri(mesh, x.point(a), x.point(b), x.point(e), x.normal({0, -1, 0}));  // -y side
    addTri(mesh, x.point(d), x.point(f), x.point(c), x.normal({0, 1, 0}));   // +y side
}

// Local radial unit direction at sweep angle `a`: angle 0 points straight down
// (-z), sweeping toward local +x/+z. The extrusion axis is local y.
Vec3d arcRadial(double a) { return {std::sin(a), 0.0, -std::cos(a)}; }
// Local tangent (increasing-angle) direction at sweep angle `a`.
Vec3d arcTangent(double a) { return {std::cos(a), 0.0, std::sin(a)}; }

// One cylindrical shell of a pipe at `radius`, its outward normal facing away
// from the axis when `sign` is +1, toward it when -1.
void addArcShell(StructureMesh& mesh, LocalToWorld const& x, double radius, double start,
                 double sweep, double half_len, int segs, double sign) {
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
        addLocalQuad(mesh, x, p0, p1, p2, p3, {sign * dm.x, 0.0, sign * dm.z});
    }
}

// One annular end face of a pipe at y == `y` (outward normal +y or -y per
// `sign`), the ring between the inner and outer shells across the sweep.
void addArcEndRing(StructureMesh& mesh, LocalToWorld const& x, double r_lo, double r_hi,
                   double start, double sweep, double y, int segs, double sign) {
    double const da = sweep / static_cast<double>(segs);
    Vec3d const n{0.0, sign, 0.0};
    for (int i = 0; i < segs; ++i) {
        Vec3d const d0 = arcRadial(start + static_cast<double>(i) * da);
        Vec3d const d1 = arcRadial(start + static_cast<double>(i + 1) * da);
        addLocalQuad(mesh, x, {r_lo * d0.x, y, r_lo * d0.z}, {r_hi * d0.x, y, r_hi * d0.z},
                     {r_hi * d1.x, y, r_hi * d1.z}, {r_lo * d1.x, y, r_lo * d1.z}, n);
    }
}

// The finished edge at one sweep end (angle `a`, whose outward tangent is
// `tan_sign * arcTangent(a)`): either a flat radial cut joining the two shells,
// or a rounded lip -- a half-cylinder of radius (r_hi-r_lo)/2 bulging outward.
void addArcEndCap(StructureMesh& mesh, LocalToWorld const& x, double a, double r_lo, double r_hi,
                  double half_len, double tan_sign, ArcEdge edge, int cap_segs) {
    Vec3d const rad = arcRadial(a);
    Vec3d const out_tan{tan_sign * arcTangent(a).x, 0.0, tan_sign * arcTangent(a).z};
    if (edge == ArcEdge::k_straight) {
        addLocalQuad(mesh, x, {r_lo * rad.x, -half_len, r_lo * rad.z},
                     {r_hi * rad.x, -half_len, r_hi * rad.z},
                     {r_hi * rad.x, half_len, r_hi * rad.z}, {r_lo * rad.x, half_len, r_lo * rad.z},
                     out_tan);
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
        addLocalQuad(mesh, x, {center.x + half_t * u0.x, -half_len, center.z + half_t * u0.z},
                     {center.x + half_t * u0.x, half_len, center.z + half_t * u0.z},
                     {center.x + half_t * u1.x, half_len, center.z + half_t * u1.z},
                     {center.x + half_t * u1.x, -half_len, center.z + half_t * u1.z}, nm);
    }
}

// Arc: a thick-walled pipe. The ride surface stays at `radius`; the wall's
// other shell sits `thickness` away on the non-ride side (outward for a concave
// ride, inward for convex). Inner + outer shells, two annular end faces, and a
// finished edge (flat or rounded) at each sweep end.
void addArc(StructureMesh& mesh, LocalToWorld const& x, StructurePrimitive const& arc,
            int segments) {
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
                    arc.arc_concave ? -1.0 : 1.0);
        return;
    }

    addArcShell(mesh, x, r_lo, start, sweep, half_len, segs, -1.0);  // inner
    addArcShell(mesh, x, r_hi, start, sweep, half_len, segs, 1.0);   // outer
    if (closed) return;  // a closed ring has no end faces or edge lips
    addArcEndRing(mesh, x, r_lo, r_hi, start, sweep, half_len, segs, 1.0);
    addArcEndRing(mesh, x, r_lo, r_hi, start, sweep, -half_len, segs, -1.0);
    int const cap_segs = std::max(2, k_arc_edge_segments);
    addArcEndCap(mesh, x, start, r_lo, r_hi, half_len, -1.0, arc.arc_edge, cap_segs);
    addArcEndCap(mesh, x, start + sweep, r_lo, r_hi, half_len, 1.0, arc.arc_edge, cap_segs);
}

}  // namespace

StructureMesh buildStructureMesh(GameMap const& map, int arc_segments) {
    StructureMesh mesh;
    for (StructurePrimitive const& s : map.structures) {
        LocalToWorld const x{std::cos(s.yaw_rad),
                             std::sin(s.yaw_rad),
                             {s.center_x_mm, s.center_y_mm, s.center_z_mm}};
        switch (s.kind) {
            case StructureKind::k_box:
                addBox(mesh, x, s.half_x_mm, s.half_y_mm, s.half_z_mm);
                break;
            case StructureKind::k_wedge:
                addWedge(mesh, x, s.half_x_mm, s.half_y_mm, s.half_z_mm);
                break;
            case StructureKind::k_arc:
                addArc(mesh, x, s, arc_segments);
                break;
        }
    }
    return mesh;
}

}  // namespace unbound::render3d
