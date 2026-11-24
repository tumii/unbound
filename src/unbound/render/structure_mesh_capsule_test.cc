#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_section.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

// The capsule's 3D mesh (structure_mesh.hpp) against its solid, and the capsule end to end on a
// flat map: mesh, spawn surface and 2D slice through the entry points the app uses.
namespace unbound::render3d {
namespace {

using V = Vec3<double>;
constexpr double k_pi = std::numbers::pi;
constexpr double k_surface_tol_mm = 0.05;  // float rounding at a few thousand mm

StructurePrimitive uprightCapsule() {
    StructurePrimitive s;
    s.kind = StructureKind::k_capsule;
    s.center_z_mm = 2500.0;
    s.radius_mm = 1000.0;
    s.half_z_mm = 1500.0;
    s.style.fill_color = LayerRgba{0.3f, 0.6f, 0.2f, 1.0f};
    return s;
}

StructurePrimitive tiltedCapsule() {
    StructurePrimitive s = uprightCapsule();
    s.yaw_rad = 0.7;
    s.pitch_rad = 0.6;
    return s;
}

StructurePrimitive lyingCapsule() {
    StructurePrimitive s = uprightCapsule();
    s.pitch_rad = k_pi / 2;
    return s;
}

StructurePrimitive sphereCapsule() {
    StructurePrimitive s = uprightCapsule();
    s.half_z_mm = 0.0;
    return s;
}

GameMap mapWith(std::vector<StructurePrimitive> prims) {
    GameMap map;
    map.structures = std::move(prims);
    return map;
}

V pos(StructureVertex const& v) {
    return V{static_cast<double>(v.position[0]), static_cast<double>(v.position[1]),
             static_cast<double>(v.position[2])};
}
V nrm(StructureVertex const& v) {
    return V{static_cast<double>(v.normal[0]), static_cast<double>(v.normal[1]),
             static_cast<double>(v.normal[2])};
}
V sub(V const& a, V const& b) { return V{a.x - b.x, a.y - b.y, a.z - b.z}; }
double dot(V const& a, V const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V const& a, V const& b) {
    return V{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// The point of the capsule's axis segment nearest `p`.
V nearestAxisPoint(StructurePrimitive const& s, V const& p) {
    V const a = structureAxes(s).z;
    V const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    double const t = std::clamp(dot(sub(p, c), a), -s.half_z_mm, s.half_z_mm);
    return V{c.x + t * a.x, c.y + t * a.y, c.z + t * a.z};
}

double distToAxis(StructurePrimitive const& s, V const& p) {
    V const d = sub(p, nearestAxisPoint(s, p));
    return std::sqrt(dot(d, d));
}

// Every triangle's geometric normal agrees with its stored normal; every normal is unit length.
void expectConsistentWindingAndUnitNormals(StructureMesh const& mesh) {
    ASSERT_EQ(mesh.indices.size() % 3, 0u);
    ASSERT_FALSE(mesh.vertices.empty());
    for (StructureVertex const& v : mesh.vertices) {
        EXPECT_NEAR(std::sqrt(dot(nrm(v), nrm(v))), 1.0, 1e-4);
    }
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        V const p0 = pos(mesh.vertices[mesh.indices[t]]);
        V const p1 = pos(mesh.vertices[mesh.indices[t + 1]]);
        V const p2 = pos(mesh.vertices[mesh.indices[t + 2]]);
        EXPECT_GT(dot(cross(sub(p1, p0), sub(p2, p0)), nrm(mesh.vertices[mesh.indices[t]])), 0.0)
            << "triangle " << t / 3;
    }
}

void expectOnSurface(StructureMesh const& mesh, StructurePrimitive const& s) {
    ASSERT_FALSE(mesh.vertices.empty());
    for (StructureVertex const& v : mesh.vertices) {
        EXPECT_NEAR(distToAxis(s, pos(v)), s.radius_mm, k_surface_tol_mm)
            << v.position[0] << "," << v.position[1] << "," << v.position[2];
    }
}

std::vector<StructurePrimitive> fixtures() {
    return {uprightCapsule(), tiltedCapsule(), lyingCapsule(), sphereCapsule()};
}

TEST(StructureMeshCapsuleTest, VerticesLieOnTheSurfaceWithConsistentWinding) {
    for (StructurePrimitive const& s : fixtures()) {
        for (std::optional<int> count : {std::optional<int>{}, std::optional<int>{16}}) {
            StructureMesh const mesh = buildStructureMesh(mapWith({s}), count);
            expectOnSurface(mesh, s);
            expectConsistentWindingAndUnitNormals(mesh);
        }
    }
}

TEST(StructureMeshCapsuleTest, NormalsPointAwayFromTheNearestAxisPoint) {
    for (StructurePrimitive const& s : fixtures()) {
        StructureMesh const mesh = buildStructureMesh(mapWith({s}));
        for (StructureVertex const& v : mesh.vertices) {
            EXPECT_GT(dot(nrm(v), sub(pos(v), nearestAxisPoint(s, pos(v)))), 0.0);
        }
    }
}

TEST(StructureMeshCapsuleTest, RuleCountIndexCountFollowsTheHeaderRule) {
    for (double radius : {300.0, 1000.0, 20000.0}) {
        for (double half_z : {1500.0, 0.0}) {
            StructurePrimitive s = uprightCapsule();
            s.radius_mm = radius;
            s.half_z_mm = half_z;
            StructureMesh const mesh = buildStructureMesh(mapWith({s}));
            ASSERT_EQ(mesh.batches.size(), 1u);
            int const n = structureArcSegments(radius, 2.0 * k_pi);
            int const side = half_z > 0.0 ? 1 : 0;
            int matches = 0;
            for (int l = n; l < n + 4; ++l) {
                if (l % 4 != 0) continue;
                std::uint32_t const expected = 6u * l * (l / 2 - 1 + side);
                matches += mesh.batches[0].index_count == expected ? 1 : 0;
            }
            EXPECT_EQ(matches, 1) << radius << " " << half_z << " " << mesh.batches[0].index_count;
        }
    }
}

TEST(StructureMeshCapsuleTest, FixedCountIndexCountFollowsTheHeaderRule) {
    for (double half_z : {1500.0, 0.0}) {
        StructurePrimitive s = uprightCapsule();
        s.half_z_mm = half_z;
        StructureMesh const mesh = buildStructureMesh(mapWith({s}), 16);
        ASSERT_EQ(mesh.batches.size(), 1u);
        std::uint32_t const side = half_z > 0.0 ? 1u : 0u;
        EXPECT_EQ(mesh.batches[0].index_count,
                  6u * 16u * (k_structure_fixed_sphere_rings - 1u + side))
            << half_z;
    }
}

int finiteSlots(StructureVertex const& v) {
    int n = 0;
    for (float e : v.edge_mm) n += e != k_no_edge_mm ? 1 : 0;
    return n;
}

// ISSUE 26-11-24-21 accepts a creased side seam: it checks only that finite edge_mm slots sit on
// rim vertices
TEST(StructureMeshCapsuleTest, OnlyTheRimEdgesCrease) {
    for (StructurePrimitive const& s : fixtures()) {
        StructureMesh const mesh = buildStructureMesh(mapWith({s}));
        auto const on_rim = [&](StructureVertex const& v) {
            double const z = structureLocalPoint(s, pos(v)).z;
            return std::abs(std::abs(z) - s.half_z_mm) <= k_surface_tol_mm;
        };
        bool any_finite = false;
        for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
            bool touches = false;
            for (int k = 0; k < 3; ++k)
                touches = touches || on_rim(mesh.vertices[mesh.indices[t + k]]);
            for (int k = 0; k < 3; ++k) {
                StructureVertex const& v = mesh.vertices[mesh.indices[t + k]];
                any_finite = any_finite || finiteSlots(v) > 0;
                if (!touches) EXPECT_EQ(finiteSlots(v), 0) << "triangle " << t / 3;
                for (float e : v.edge_mm) {
                    // A vertex at zero distance from a crease edge lies on that edge: a rim.
                    if (e != k_no_edge_mm && std::abs(e) <= k_surface_tol_mm) {
                        EXPECT_TRUE(on_rim(v)) << "triangle " << t / 3;
                    }
                }
            }
        }
        EXPECT_TRUE(any_finite);
    }
}

TEST(StructureMeshCapsuleTest, ZeroLengthUntiltedCapsuleIsTheSphere) {
    StructurePrimitive const c = sphereCapsule();
    StructurePrimitive sphere;
    sphere.kind = StructureKind::k_sphere;
    sphere.center_x_mm = c.center_x_mm;
    sphere.center_y_mm = c.center_y_mm;
    sphere.center_z_mm = c.center_z_mm;
    sphere.radius_mm = c.radius_mm;
    for (std::optional<int> count : {std::optional<int>{}, std::optional<int>{16}}) {
        StructureMesh const a = buildStructureMesh(mapWith({c}), count);
        StructureMesh const b = buildStructureMesh(mapWith({sphere}), count);
        ASSERT_EQ(a.vertices.size(), b.vertices.size());
        ASSERT_EQ(a.batches.size(), 1u);
        ASSERT_EQ(b.batches.size(), 1u);
        EXPECT_EQ(a.batches[0].index_count, b.batches[0].index_count);
        for (std::size_t i = 0; i < a.vertices.size(); ++i) {
            for (int k = 0; k < 3; ++k) {
                EXPECT_NEAR(a.vertices[i].position[k], b.vertices[i].position[k], 1e-3) << i;
            }
        }
    }
}

TEST(StructureMeshCapsuleTest, TiltedFarthestVertexAlongTheAxisIsItsTip) {
    StructurePrimitive const s = tiltedCapsule();
    StructureMesh const mesh = buildStructureMesh(mapWith({s}));
    V const a = structureAxes(s).z;
    V const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    double far = -1.0;
    for (StructureVertex const& v : mesh.vertices) far = std::max(far, dot(sub(pos(v), c), a));
    EXPECT_NEAR(far, s.half_z_mm + s.radius_mm, k_surface_tol_mm);
}

TEST(StructureMeshCapsuleTest, OneBatchPerStructureInOrderCarryingItsStyle) {
    StructurePrimitive const a = uprightCapsule();
    StructurePrimitive b = tiltedCapsule();
    b.center_x_mm = 6000.0;
    b.style.fill_color = LayerRgba{0.9f, 0.1f, 0.1f, 1.0f};
    StructureMesh const mesh = buildStructureMesh(mapWith({a, b}));
    ASSERT_EQ(mesh.batches.size(), 2u);
    EXPECT_EQ(mesh.batches[0].first_index, 0u);
    EXPECT_GT(mesh.batches[0].index_count, 0u);
    EXPECT_EQ(mesh.batches[0].style, a.style);
    EXPECT_EQ(mesh.batches[1].first_index, mesh.batches[0].index_count);
    EXPECT_GT(mesh.batches[1].index_count, 0u);
    EXPECT_EQ(mesh.batches[1].style, b.style);
    EXPECT_EQ(mesh.batches[0].index_count + mesh.batches[1].index_count, mesh.indices.size());
}

// --- end to end ------------------------------------------------------------------------------

TEST(CapsuleSmokeTest, FlatMapCapsulesMeshSpawnAndSlice) {
    StructurePrimitive const up = uprightCapsule();
    StructurePrimitive tilt = tiltedCapsule();
    tilt.center_x_mm = 6000.0;
    GameMap map = flatGroundMap(8);
    GameMap const ground = map;
    map.structures = {up, tilt};

    StructureMesh const mesh = buildStructureMesh(map);
    ASSERT_EQ(mesh.batches.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        StructureBatch const& batch = mesh.batches[i];
        ASSERT_GT(batch.index_count, 0u);
        for (std::uint32_t k = batch.first_index; k < batch.first_index + batch.index_count; ++k) {
            V const p = pos(mesh.vertices[mesh.indices[k]]);
            EXPECT_NEAR(distToAxis(map.structures[i], p), map.structures[i].radius_mm,
                        k_surface_tol_mm);
        }
    }

    for (StructurePrimitive const& s : map.structures) {
        double const x = s.center_x_mm;
        double const y = s.center_y_mm;
        double const h = spawnSurfaceHeight(map, x * mm, y * mm).numerical_value_in(mm);
        EXPECT_GT(h, spawnSurfaceHeight(ground, x * mm, y * mm).numerical_value_in(mm));
        std::optional<ColumnSpan> const span = structureColumnSpan(s, x, y);
        ASSERT_TRUE(span.has_value());
        EXPECT_NEAR(h, span->top_mm, 1e-6);

        Slice slice;
        slice.origin = Vec3d{x, y, 0.0};
        slice.direction = Vec3d{std::cos(0.4), std::sin(0.4), 0.0};
        EXPECT_FALSE(structureSlicePoints(slice, s).empty());
    }
}

}  // namespace
}  // namespace unbound::render3d
