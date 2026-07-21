#include "src/fpsz/render3d/structure_mesh.hpp"

#include <algorithm>
#include <cmath>

#include "src/fpsz/world/structure_primitive.hpp"

namespace fpsz::render3d {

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

// Arc: a circular arc about the local-y axis, extruded by `length` along y.
// Angle 0 sits directly below the axis and sweeps toward local +x/+z.
void addArc(StructureMesh& mesh, LocalToWorld const& x, double radius, double sweep, double length,
            bool concave, int segments) {
    int const segs = std::max(2, segments);
    double const half_len = length * 0.5;
    double const da = sweep / static_cast<double>(segs);
    // Outward normal faces the axis for a concave ride, away for convex.
    double const facing = concave ? -1.0 : 1.0;

    auto radial = [&](double a) { return Vec3d{std::sin(a), 0.0, -std::cos(a)}; };
    for (int i = 0; i < segs; ++i) {
        double const a0 = static_cast<double>(i) * da;
        double const a1 = static_cast<double>(i + 1) * da;
        Vec3d const d0 = radial(a0);
        Vec3d const d1 = radial(a1);
        Vec3d const p0{radius * d0.x, -half_len, radius * d0.z};
        Vec3d const p1{radius * d0.x, half_len, radius * d0.z};
        Vec3d const p2{radius * d1.x, half_len, radius * d1.z};
        Vec3d const p3{radius * d1.x, -half_len, radius * d1.z};
        Vec3d const dm = radial((a0 + a1) * 0.5);
        Vec3d const n{facing * dm.x, 0.0, facing * dm.z};
        addLocalQuad(mesh, x, p0, p1, p2, p3, n);
    }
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
                addArc(mesh, x, s.radius_mm, s.sweep_rad, s.length_mm, s.arc_concave, arc_segments);
                break;
        }
    }
    return mesh;
}

}  // namespace fpsz::render3d
