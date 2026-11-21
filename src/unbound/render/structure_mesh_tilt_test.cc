#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// A tilted box, tapered box or wedge through buildStructureMesh: the untilted twin's mesh placed
// by the structure's full frame, and its top agreeing with the spawn surface.
namespace unbound::render3d {
namespace {

using V = Vec3<double>;
constexpr double k_pi = std::numbers::pi;
constexpr double k_position_tol_mm = 1e-3;
constexpr double k_normal_tol = 1e-5;

V toV(std::array<float, 3> const& a) { return V{a[0], a[1], a[2]}; }

StructurePrimitive box(double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    s.grid_offset_x_mm = 250.0;
    s.grid_offset_y_mm = -400.0;
    s.grid_offset_z_mm = 125.0;
    return s;
}

StructurePrimitive taperedBox(double inset) {
    StructurePrimitive s = box(2000.0, 1500.0, 1000.0);
    s.top_inset_neg_x_mm = inset;
    s.top_inset_pos_x_mm = inset * 0.5;
    s.top_inset_neg_y_mm = inset * 0.75;
    s.top_inset_pos_y_mm = inset;
    return s;
}

StructurePrimitive wedge(double hx, double hy, double hz) {
    StructurePrimitive s = box(hx, hy, hz);
    s.kind = StructureKind::k_wedge;
    return s;
}

// The twin at the origin with no orientation, then placed and tilted.
StructurePrimitive placed(StructurePrimitive s, double yaw, double pitch, double roll) {
    s.center_x_mm = 1200.0;
    s.center_y_mm = -700.0;
    s.center_z_mm = 3000.0;
    s.yaw_rad = yaw;
    s.pitch_rad = pitch;
    s.roll_rad = roll;
    return s;
}

StructureMesh meshOf(StructurePrimitive const& s) {
    GameMap map = flatGroundMap();
    map.structures = {s};
    return buildStructureMesh(map);
}

struct Angles {
    double yaw;
    double pitch;
    double roll;
};

std::vector<Angles> angles() {
    return {
        {0.0, 10.0 * k_pi / 180.0, 0.0}, {0.4, 0.7, -0.5},  {-1.3, -0.9, 2.4}, {0.3, k_pi / 2, 0.0},
        {2.0, -k_pi / 2, k_pi},          {-0.8, 0.0, -k_pi}};
}

std::vector<StructurePrimitive> twins() {
    return {box(2000.0, 1500.0, 1000.0), taperedBox(400.0), taperedBox(-300.0),
            wedge(2000.0, 1500.0, 1000.0)};
}

TEST(StructureMeshTilted, IsTheUntiltedTwinPlacedByTheFrame) {
    for (StructurePrimitive const& twin : twins()) {
        StructureMesh const base = meshOf(twin);
        ASSERT_FALSE(base.vertices.empty());
        for (Angles const& a : angles()) {
            StructurePrimitive const s = placed(twin, a.yaw, a.pitch, a.roll);
            ASSERT_TRUE(structureTilted(s));
            StructureMesh const mesh = meshOf(s);
            ASSERT_EQ(mesh.vertices.size(), base.vertices.size());
            ASSERT_EQ(mesh.indices, base.indices);
            StructureAxes const ax = structureAxes(s);
            for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
                StructureVertex const& v = mesh.vertices[i];
                StructureVertex const& t = base.vertices[i];
                V const want = structureWorldPoint(s, toV(t.position));
                V const got = toV(v.position);
                EXPECT_NEAR(got.x, want.x, k_position_tol_mm) << i;
                EXPECT_NEAR(got.y, want.y, k_position_tol_mm) << i;
                EXPECT_NEAR(got.z, want.z, k_position_tol_mm) << i;
                V const tn = toV(t.normal);
                V const turned = ax.x * tn.x + ax.y * tn.y + ax.z * tn.z;
                V const n = toV(v.normal);
                EXPECT_NEAR(n.x, turned.x, k_normal_tol) << i;
                EXPECT_NEAR(n.y, turned.y, k_normal_tol) << i;
                EXPECT_NEAR(n.z, turned.z, k_normal_tol) << i;
                for (std::size_t k = 0; k < 3; ++k) {
                    EXPECT_FLOAT_EQ(v.local_position[k], t.local_position[k]) << i;
                }
                for (std::size_t k = 0; k < 4; ++k) {
                    // A distance in mm, measured after placement: equal to float rounding.
                    if (t.edge_mm[k] == k_no_edge_mm) {
                        EXPECT_EQ(v.edge_mm[k], k_no_edge_mm) << i;
                    } else {
                        EXPECT_NEAR(v.edge_mm[k], t.edge_mm[k], k_position_tol_mm) << i;
                    }
                }
            }
        }
    }
}

TEST(StructureMeshTilted, FaceNormalsPointOutOfTheSolid) {
    for (StructurePrimitive const& twin : twins()) {
        for (Angles const& a : angles()) {
            StructurePrimitive const s = placed(twin, a.yaw, a.pitch, a.roll);
            StructureMesh const mesh = meshOf(s);
            ASSERT_EQ(mesh.indices.size() % 3, 0u);
            for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
                StructureVertex const& v0 = mesh.vertices[mesh.indices[i]];
                V const c = (toV(v0.position) + toV(mesh.vertices[mesh.indices[i + 1]].position) +
                             toV(mesh.vertices[mesh.indices[i + 2]].position)) /
                            3.0;
                EXPECT_FALSE(structureContainsPoint(s, c + toV(v0.normal) * 1.0)) << i;
            }
        }
    }
}

// --- Smoke: mesh top and spawn surface agree on a tilted box and wedge -----------------------

// The z of the batch's triangle covering plan point (x, y) whose normal has the greatest z, on
// that triangle's plane; NaN when none covers it.
double meshTopAt(StructureMesh const& mesh, StructureBatch const& batch, double x, double y) {
    double best_nz = -std::numeric_limits<double>::infinity();
    double z = std::numeric_limits<double>::quiet_NaN();
    for (std::uint32_t i = batch.first_index; i < batch.first_index + batch.index_count; i += 3) {
        V const a = toV(mesh.vertices[mesh.indices[i]].position);
        V const b = toV(mesh.vertices[mesh.indices[i + 1]].position);
        V const c = toV(mesh.vertices[mesh.indices[i + 2]].position);
        double const d = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(d) < 1e-6) continue;
        double const u = ((x - a.x) * (c.y - a.y) - (y - a.y) * (c.x - a.x)) / d;
        double const w = ((b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x)) / d;
        if (u < 0.0 || w < 0.0 || u + w > 1.0) continue;
        V const n = cross(b - a, c - a);
        V const unit = n / std::sqrt(dot(n, n));
        if (unit.z <= best_nz) continue;
        best_nz = unit.z;
        z = a.z + u * (b.z - a.z) + w * (c.z - a.z);
    }
    return z;
}

TEST(StructureMeshTiltedSmoke, MeshTopMatchesSpawnSurface) {
    GameMap map = flatGroundMap(8);
    StructurePrimitive b = placed(box(2000.0, 1500.0, 1000.0), 0.3, 10.0 * k_pi / 180.0, 0.0);
    b.center_x_mm = -6000.0;
    b.center_y_mm = 0.0;
    StructurePrimitive w = placed(wedge(2000.0, 1500.0, 1000.0), -0.6, 0.4, 0.5);
    w.center_x_mm = 6000.0;
    w.center_y_mm = 0.0;
    map.structures = {b, w};
    StructureMesh const mesh = buildStructureMesh(map);
    ASSERT_EQ(mesh.batches.size(), 2u);

    V const box_top = structureWorldPoint(b, V{0.0, 0.0, b.half_z_mm});
    double const box_mesh = meshTopAt(mesh, mesh.batches[0], box_top.x, box_top.y);
    ASSERT_FALSE(std::isnan(box_mesh));
    EXPECT_NEAR(box_mesh,
                spawnSurfaceHeight(map, box_top.x * mm, box_top.y * mm).numerical_value_in(mm),
                1e-2);

    V const wedge_mid = structureWorldPoint(w, V{0.0, 0.0, 0.0});
    double const wedge_mesh = meshTopAt(mesh, mesh.batches[1], wedge_mid.x, wedge_mid.y);
    ASSERT_FALSE(std::isnan(wedge_mesh));
    EXPECT_NEAR(wedge_mesh,
                spawnSurfaceHeight(map, wedge_mid.x * mm, wedge_mid.y * mm).numerical_value_in(mm),
                1e-2);
}

}  // namespace
}  // namespace unbound::render3d
