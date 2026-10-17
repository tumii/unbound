#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The mesh of a cut host -- a tapered, yawed box with a tunnel through local y, split by
// expandBoxCuts -- read as one solid: outlines only on the solid's real creases (the host's
// silhouette, the tunnel's rims and its concave inside edges), none on the seams between pieces,
// and every piece gridded in the host's own frame.
namespace unbound {
namespace {

using render3d::StructureMesh;
using render3d::StructureVertex;

struct V {
    double x = 0.0, y = 0.0, z = 0.0;
};
V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator*(double k, V a) { return {k * a.x, k * a.y, k * a.z}; }
double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V unit(V a) { return (1.0 / std::sqrt(dot(a, a))) * a; }

StructurePrimitive taperedHost() {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = 1000.0;
    s.center_y_mm = -2000.0;
    s.center_z_mm = 3000.0;
    s.yaw_rad = 0.4;
    s.half_x_mm = 2000.0;
    s.half_y_mm = 1500.0;
    s.half_z_mm = 1000.0;
    s.top_inset_neg_x_mm = 200.0;
    s.top_inset_pos_x_mm = 300.0;
    s.top_inset_neg_y_mm = 150.0;
    s.top_inset_pos_y_mm = 100.0;
    return s;
}

BoxCut const k_tunnel{{0.0, 0.0, 0.0}, {600.0, 3000.0, 400.0}};

V toLocal(StructurePrimitive const& h, V w) {
    double const c = std::cos(h.yaw_rad);
    double const s = std::sin(h.yaw_rad);
    double const dx = w.x - h.center_x_mm;
    double const dy = w.y - h.center_y_mm;
    return {c * dx + s * dy, -s * dx + c * dy, w.z - h.center_z_mm};
}

V toWorld(StructurePrimitive const& h, V l) {
    double const c = std::cos(h.yaw_rad);
    double const s = std::sin(h.yaw_rad);
    return {h.center_x_mm + c * l.x - s * l.y, h.center_y_mm + s * l.x + c * l.y,
            h.center_z_mm + l.z};
}

V fromFloat(std::array<float, 3> const& a) {
    return {static_cast<double>(a[0]), static_cast<double>(a[1]), static_cast<double>(a[2])};
}

struct CutHostMesh {
    StructurePrimitive host;
    std::vector<StructurePrimitive> pieces;
    StructureMesh mesh;
};

CutHostMesh buildCutHost() {
    CutHostMesh out;
    out.host = taperedHost();
    out.pieces = expandBoxCuts(out.host, {k_tunnel}, 0);
    GameMap map;
    map.structures = out.pieces;
    out.mesh = render3d::buildStructureMesh(map);
    return out;
}

bool solidAt(CutHostMesh const& m, V local);

// Host-local segments of every outlined edge of a visible face (one whose outward side is air,
// not a face buried against a neighbouring piece): two vertices of one triangle that both lie
// (edge distance 0) on the same finite edge slot of their face.
struct Segment {
    V a, b;
};
std::vector<Segment> outlinedSegments(CutHostMesh const& m) {
    std::vector<Segment> out;
    for (std::size_t t = 0; t + 2 < m.mesh.indices.size(); t += 3) {
        V centroid{};
        for (int i = 0; i < 3; ++i) {
            centroid =
                centroid +
                (1.0 / 3.0) *
                    toLocal(m.host, fromFloat(m.mesh.vertices[m.mesh.indices[t + i]].position));
        }
        V const n = fromFloat(m.mesh.vertices[m.mesh.indices[t]].normal);
        double const c = std::cos(m.host.yaw_rad);
        double const s = std::sin(m.host.yaw_rad);
        V const local_n{c * n.x + s * n.y, -s * n.x + c * n.y, n.z};
        if (solidAt(m, centroid + 20.0 * local_n)) continue;
        for (int i = 0; i < 3; ++i) {
            StructureVertex const& va = m.mesh.vertices[m.mesh.indices[t + i]];
            StructureVertex const& vb = m.mesh.vertices[m.mesh.indices[t + (i + 1) % 3]];
            for (int k = 0; k < 4; ++k) {
                if (std::abs(va.edge_mm[k]) < 0.01f && std::abs(vb.edge_mm[k]) < 0.01f) {
                    out.push_back({toLocal(m.host, fromFloat(va.position)),
                                   toLocal(m.host, fromFloat(vb.position))});
                }
            }
        }
    }
    return out;
}

bool solidAt(CutHostMesh const& m, V local) {
    V const w = toWorld(m.host, local);
    for (StructurePrimitive const& p : m.pieces) {
        if (structureContainsPoint(p, {w.x, w.y, w.z})) return true;
    }
    return false;
}

// How many of 16 directions around the line through `p` along `d` (30 mm out, half a step off
// any axis) are solid: 8 on a flat stretch of surface, anything else on a crease.
int solidDirectionsAround(CutHostMesh const& m, V p, V d) {
    V const ref = std::abs(d.z) < 0.9 ? V{0.0, 0.0, 1.0} : V{1.0, 0.0, 0.0};
    V const u = unit(cross(d, ref));
    V const w = unit(cross(d, u));
    int n = 0;
    for (int i = 0; i < 16; ++i) {
        double const a = (i + 0.5) * 2.0 * std::numbers::pi / 16.0;
        n += solidAt(m, p + 30.0 * (std::cos(a) * u + std::sin(a) * w)) ? 1 : 0;
    }
    return n;
}

double distanceToSegment(V p, Segment const& s) {
    V const ab = s.b - s.a;
    double const len2 = dot(ab, ab);
    double t = len2 > 0.0 ? dot(p - s.a, ab) / len2 : 0.0;
    t = std::fmax(0.0, std::fmin(1.0, t));
    V const q = s.a + t * ab;
    return std::sqrt(dot(p - q, p - q));
}

TEST(CutHostMeshTest, NoOutlineLiesOnASeamBetweenPieces) {
    CutHostMesh const m = buildCutHost();
    ASSERT_GT(m.pieces.size(), 1u);
    std::vector<Segment> const segments = outlinedSegments(m);
    ASSERT_FALSE(segments.empty());
    int seams = 0;
    for (Segment const& s : segments) {
        V const mid = 0.5 * (s.a + s.b);
        if (solidDirectionsAround(m, mid, unit(s.b - s.a)) == 8 && ++seams <= 5) {
            ADD_FAILURE() << "outlined seam at host-local (" << mid.x << ", " << mid.y << ", "
                          << mid.z << ")";
        }
    }
    EXPECT_EQ(seams, 0);
}

TEST(CutHostMeshTest, TheHostsSilhouetteAndTheTunnelsRimsAndInsideEdgesKeepTheirOutline) {
    CutHostMesh const m = buildCutHost();
    std::vector<Segment> const segments = outlinedSegments(m);
    StructurePrimitive const& h = m.host;
    BoxSectionMm const lo = boxSectionAt(h, -h.half_z_mm);
    BoxSectionMm const hi = boxSectionAt(h, h.half_z_mm);
    auto const side_y = [&](double z, bool pos) {
        BoxSectionMm const s = boxSectionAt(h, z);
        return pos ? s.max_y_mm : s.min_y_mm;
    };
    double const zb = -h.half_z_mm;
    double const zt = h.half_z_mm;
    std::vector<Segment> creases;
    for (bool top : {false, true}) {
        BoxSectionMm const& s = top ? hi : lo;
        double const z = top ? zt : zb;
        creases.push_back({{s.min_x_mm, s.min_y_mm, z}, {s.max_x_mm, s.min_y_mm, z}});
        creases.push_back({{s.min_x_mm, s.max_y_mm, z}, {s.max_x_mm, s.max_y_mm, z}});
        creases.push_back({{s.min_x_mm, s.min_y_mm, z}, {s.min_x_mm, s.max_y_mm, z}});
        creases.push_back({{s.max_x_mm, s.min_y_mm, z}, {s.max_x_mm, s.max_y_mm, z}});
    }
    creases.push_back({{lo.min_x_mm, lo.min_y_mm, zb}, {hi.min_x_mm, hi.min_y_mm, zt}});
    creases.push_back({{lo.max_x_mm, lo.min_y_mm, zb}, {hi.max_x_mm, hi.min_y_mm, zt}});
    creases.push_back({{lo.min_x_mm, lo.max_y_mm, zb}, {hi.min_x_mm, hi.max_y_mm, zt}});
    creases.push_back({{lo.max_x_mm, lo.max_y_mm, zb}, {hi.max_x_mm, hi.max_y_mm, zt}});
    double const cx0 = k_tunnel.center_mm[0] - k_tunnel.half_mm[0];
    double const cx1 = k_tunnel.center_mm[0] + k_tunnel.half_mm[0];
    double const cz0 = k_tunnel.center_mm[2] - k_tunnel.half_mm[2];
    double const cz1 = k_tunnel.center_mm[2] + k_tunnel.half_mm[2];
    for (bool pos : {false, true}) {
        creases.push_back({{cx0, side_y(cz0, pos), cz0}, {cx1, side_y(cz0, pos), cz0}});
        creases.push_back({{cx0, side_y(cz1, pos), cz1}, {cx1, side_y(cz1, pos), cz1}});
        creases.push_back({{cx0, side_y(cz0, pos), cz0}, {cx0, side_y(cz1, pos), cz1}});
        creases.push_back({{cx1, side_y(cz0, pos), cz0}, {cx1, side_y(cz1, pos), cz1}});
    }
    for (double x : {cx0, cx1}) {
        for (double z : {cz0, cz1}) {
            creases.push_back({{x, side_y(z, false), z}, {x, side_y(z, true), z}});
        }
    }
    for (Segment const& c : creases) {
        for (double f : {0.3, 0.7}) {
            V const p = c.a + f * (c.b - c.a);
            double best = 1e18;
            for (Segment const& s : segments) best = std::fmin(best, distanceToSegment(p, s));
            EXPECT_LT(best, 0.5) << "no outline at host-local (" << p.x << ", " << p.y << ", "
                                 << p.z << ")";
        }
    }
}

TEST(CutHostMeshTest, EveryPieceVertexIsGriddedInTheHostsFrame) {
    CutHostMesh const m = buildCutHost();
    ASSERT_FALSE(m.mesh.vertices.empty());
    for (StructureVertex const& v : m.mesh.vertices) {
        V const want = toLocal(m.host, fromFloat(v.position));
        V const got = fromFloat(v.local_position);
        EXPECT_NEAR(got.x, want.x, 0.01);
        EXPECT_NEAR(got.y, want.y, 0.01);
        EXPECT_NEAR(got.z, want.z, 0.01);
    }
}

}  // namespace
}  // namespace unbound
