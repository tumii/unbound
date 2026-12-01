/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <vector>

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The mesh of a cut host -- a tapered, yawed box with a tunnel through local y, split by
// expandBoxCuts -- with every piece gridded in the host's own frame.
namespace unbound {
namespace {

using render3d::StructureMesh;
using render3d::StructureVertex;

struct V {
    double x = 0.0, y = 0.0, z = 0.0;
};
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
