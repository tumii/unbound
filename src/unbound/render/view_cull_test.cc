/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/view_cull.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <random>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/entity_vertex.hpp"

namespace unbound::render3d {
namespace {

EntityVertex vertexAt(float x, float y, float z) {
    EntityVertex v{};
    v.position = {x, y, z};
    return v;
}

Vec3 positionOf(EntityVertex const& v) {
    return {static_cast<double>(v.position[0]), static_cast<double>(v.position[1]),
            static_cast<double>(v.position[2])};
}

double distance(Vec3 const& a, Vec3 const& b) { return length(a - b); }

/// Checks the documented containment, touching vertex and box-centre properties.
void expectBoundsMesh(EntityMeshData const& mesh) {
    BoundingSphere const s = meshBoundingSphere(mesh);
    Vec3 lo = positionOf(mesh.vertices.front());
    Vec3 hi = lo;
    double max_coord = 0.0;
    for (EntityVertex const& v : mesh.vertices) {
        Vec3 const p = positionOf(v);
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        max_coord = std::max({max_coord, std::abs(p.x), std::abs(p.y), std::abs(p.z)});
    }
    double const tol = 8.0 * std::numeric_limits<float>::epsilon() * std::max(1.0, max_coord);
    Vec3 const box_centre = (lo + hi) * 0.5;
    EXPECT_NEAR(s.center_mm.x, box_centre.x, tol);
    EXPECT_NEAR(s.center_mm.y, box_centre.y, tol);
    EXPECT_NEAR(s.center_mm.z, box_centre.z, tol);
    double farthest = 0.0;
    for (EntityVertex const& v : mesh.vertices) {
        double const d = distance(positionOf(v), s.center_mm);
        EXPECT_LE(d, s.radius_mm + tol);
        farthest = std::max(farthest, d);
    }
    EXPECT_NEAR(farthest, s.radius_mm, tol);
}

TEST(MeshBoundingSphereTest, EmptyMeshGivesDefaultSphere) {
    BoundingSphere const s = meshBoundingSphere(EntityMeshData{});
    EXPECT_EQ(s.center_mm.x, 0.0);
    EXPECT_EQ(s.center_mm.y, 0.0);
    EXPECT_EQ(s.center_mm.z, 0.0);
    EXPECT_EQ(s.radius_mm, 0.0);
}

TEST(MeshBoundingSphereTest, OneVertexGivesThatVertexAndRadiusZero) {
    EntityMeshData mesh;
    mesh.vertices.push_back(vertexAt(12.5f, -3.0f, 700.0f));
    BoundingSphere const s = meshBoundingSphere(mesh);
    EXPECT_DOUBLE_EQ(s.center_mm.x, 12.5);
    EXPECT_DOUBLE_EQ(s.center_mm.y, -3.0);
    EXPECT_DOUBLE_EQ(s.center_mm.z, 700.0);
    EXPECT_EQ(s.radius_mm, 0.0);
}

TEST(MeshBoundingSphereTest, SymmetricVerticesCentreOnTheirPoint) {
    EntityMeshData mesh;
    for (float sx : {-1.0f, 1.0f}) {
        for (float sy : {-1.0f, 1.0f}) {
            for (float sz : {-1.0f, 1.0f}) {
                mesh.vertices.push_back(
                    vertexAt(50.0f + sx * 20.0f, -30.0f + sy * 10.0f, 5.0f + sz * 40.0f));
            }
        }
    }
    mesh.indices = {0, 1, 2};
    expectBoundsMesh(mesh);
    BoundingSphere const s = meshBoundingSphere(mesh);
    EXPECT_NEAR(s.center_mm.x, 50.0, 1e-6);
    EXPECT_NEAR(s.center_mm.y, -30.0, 1e-6);
    EXPECT_NEAR(s.center_mm.z, 5.0, 1e-6);
}

TEST(MeshBoundingSphereTest, AsymmetricCloudFarFromOriginIsContained) {
    EntityMeshData mesh;
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> dx(-300.0f, 100.0f);
    std::uniform_real_distribution<float> dy(0.0f, 50.0f);
    std::uniform_real_distribution<float> dz(-20.0f, 400.0f);
    for (int i = 0; i < 200; ++i) {
        mesh.vertices.push_back(
            vertexAt(250000.0f + dx(rng), -180000.0f + dy(rng), 90000.0f + dz(rng)));
    }
    mesh.vertices.push_back(vertexAt(250000.0f + 900.0f, -180000.0f, 90000.0f));
    for (std::uint32_t i = 0; i + 2 < mesh.vertices.size(); i += 3) {
        mesh.indices.insert(mesh.indices.end(), {i, i + 1, i + 2});
    }
    expectBoundsMesh(mesh);
}

TEST(MeshBoundingSphereTest, VertexNoIndexUsesStillCounts) {
    EntityMeshData mesh;
    mesh.vertices = {vertexAt(0, 0, 0), vertexAt(10, 0, 0), vertexAt(0, 10, 0),
                     vertexAt(0, 0, 5000)};
    mesh.indices = {0, 1, 2};
    expectBoundsMesh(mesh);
    BoundingSphere const s = meshBoundingSphere(mesh);
    EXPECT_LE(distance({0, 0, 5000}, s.center_mm), s.radius_mm + 1e-6);
}

// --- viewFrustum point test --------------------------------------------------------------------

bool pointInside(ViewFrustum const& f, Vec3 const& p) { return !sphereOutside(f, p, 0.0); }

bool visibleByScreen(Camera3D const& cam, double w, double h, Vec3 const& p) {
    ScreenPoint const s = worldToScreen(cam, w, h, p);
    return !s.behind && s.x >= 0.0 && s.x <= w && s.y >= 0.0 && s.y <= h &&
           s.depth >= cam.near_mm && s.depth <= cam.far_mm;
}

/// The world point on pixel `(px, py)`'s ray at view depth `depth`.
Vec3 pointAt(Camera3D const& cam, double w, double h, double px, double py, double depth) {
    Ray const ray = screenRay(cam, px, py, w, h);
    Vec3 const fwd = cameraBasis(cam).forward;
    return ray.origin + ray.direction * (depth / dot(ray.direction, fwd));
}

struct CamCase {
    Camera3D cam;
    double w;
    double h;
};

std::vector<CamCase> cameras() {
    std::vector<CamCase> out;
    Camera3D persp;
    persp.position = {12000.0, -4000.0, 3500.0};
    persp.yaw = 0.7;
    persp.pitch = -0.25;
    persp.far_mm = 200000.0;
    out.push_back({persp, 1280.0, 720.0});
    Camera3D rolled = persp;
    rolled.roll = 0.4;
    rolled.vertical_fov = 0.3;
    out.push_back({rolled, 800.0, 600.0});
    Camera3D ortho;
    ortho.orthographic = true;
    ortho.position = {-5000.0, 8000.0, 60000.0};
    ortho.yaw = -1.1;
    ortho.pitch = -1.2;
    ortho.near_mm = 500.0;
    ortho.far_mm = 150000.0;
    ortho.ortho_half_height_mm = 30000.0;
    out.push_back({ortho, 1280.0, 720.0});
    Camera3D ortho_rolled = ortho;
    ortho_rolled.roll = -0.6;
    out.push_back({ortho_rolled, 2520.0, 1080.0});
    return out;
}

TEST(ViewFrustumTest, PointInsideAllPlanesExactlyWhenOnScreenWithinDepthRange) {
    for (CamCase const& c : cameras()) {
        ViewFrustum const f = viewFrustum(projectionMatrix(c.cam, c.w / c.h) * viewMatrix(c.cam));
        double const n = c.cam.near_mm;
        double const fa = c.cam.far_mm;
        std::vector<double> const depths = {n - 1.0, n + 1.0, 0.5 * (n + fa), fa - 1.0, fa + 1.0};
        std::vector<double> const xs = {-0.05 * c.w, 0.05 * c.w, 0.5 * c.w, 0.95 * c.w, 1.05 * c.w};
        std::vector<double> const ys = {-0.05 * c.h, 0.05 * c.h, 0.5 * c.h, 0.95 * c.h, 1.05 * c.h};
        int inside_count = 0;
        int outside_count = 0;
        for (double d : depths) {
            for (double px : xs) {
                for (double py : ys) {
                    Vec3 const p = pointAt(c.cam, c.w, c.h, px, py, d);
                    bool const expected = visibleByScreen(c.cam, c.w, c.h, p);
                    EXPECT_EQ(pointInside(f, p), expected)
                        << "px " << px << " py " << py << " depth " << d << " ortho "
                        << c.cam.orthographic << " roll " << c.cam.roll;
                    (expected ? inside_count : outside_count) += 1;
                }
            }
        }
        EXPECT_GT(inside_count, 0);
        EXPECT_GT(outside_count, 0);
    }
}

TEST(ViewFrustumTest, PointBehindCameraIsOutside) {
    for (CamCase const& c : cameras()) {
        ViewFrustum const f = viewFrustum(projectionMatrix(c.cam, c.w / c.h) * viewMatrix(c.cam));
        Vec3 const p = pointAt(c.cam, c.w, c.h, 0.5 * c.w, 0.5 * c.h, -5000.0);
        EXPECT_FALSE(visibleByScreen(c.cam, c.w, c.h, p));
        EXPECT_FALSE(pointInside(f, p));
    }
}

bool onInnerSide(FrustumPlane const& plane, Vec3 const& p) {
    return dot(plane.normal, p) + plane.offset >= 0.0;
}

TEST(ViewFrustumTest, EachPlaneAloneRejectsAPointBeyondIt) {
    enum { k_left, k_right, k_bottom, k_top, k_near, k_far };
    for (CamCase const& c : cameras()) {
        ViewFrustum const f = viewFrustum(projectionMatrix(c.cam, c.w / c.h) * viewMatrix(c.cam));
        double const mid = 0.5 * (c.cam.near_mm + c.cam.far_mm);
        struct Probe {
            int plane;
            Vec3 point;
        };
        Probe const probes[] = {
            {k_left, pointAt(c.cam, c.w, c.h, -0.05 * c.w, 0.5 * c.h, mid)},
            {k_right, pointAt(c.cam, c.w, c.h, 1.05 * c.w, 0.5 * c.h, mid)},
            {k_bottom, pointAt(c.cam, c.w, c.h, 0.5 * c.w, 1.05 * c.h, mid)},
            {k_top, pointAt(c.cam, c.w, c.h, 0.5 * c.w, -0.05 * c.h, mid)},
            {k_near, pointAt(c.cam, c.w, c.h, 0.5 * c.w, 0.5 * c.h, c.cam.near_mm - 1.0)},
            {k_far, pointAt(c.cam, c.w, c.h, 0.5 * c.w, 0.5 * c.h, c.cam.far_mm + 1.0)},
        };
        for (Probe const& probe : probes) {
            for (int i = 0; i < 6; ++i) {
                EXPECT_EQ(onInnerSide(f.planes[static_cast<std::size_t>(i)], probe.point),
                          i != probe.plane)
                    << "probe for plane " << probe.plane << ", plane " << i << ", ortho "
                    << c.cam.orthographic;
            }
            EXPECT_TRUE(sphereOutside(f, probe.point, 0.0));
        }
    }
}

TEST(ViewFrustumTest, JustInsideNearAndFarIsInsideAndOneMmBeyondIsOutside) {
    for (CamCase const& c : cameras()) {
        ViewFrustum const f = viewFrustum(projectionMatrix(c.cam, c.w / c.h) * viewMatrix(c.cam));
        double const n = c.cam.near_mm;
        double const fa = c.cam.far_mm;
        auto centre = [&](double depth) {
            return pointAt(c.cam, c.w, c.h, 0.5 * c.w, 0.5 * c.h, depth);
        };
        EXPECT_TRUE(pointInside(f, centre(n + 1.0))) << "ortho " << c.cam.orthographic;
        EXPECT_TRUE(pointInside(f, centre(fa - 1.0))) << "ortho " << c.cam.orthographic;
        EXPECT_FALSE(pointInside(f, centre(n - 1.0))) << "ortho " << c.cam.orthographic;
        EXPECT_FALSE(pointInside(f, centre(fa + 1.0))) << "ortho " << c.cam.orthographic;
    }
}

TEST(ViewFrustumTest, GameplayPlanesKeepNearAndFarInTheirNamedSlots) {
    std::size_t const near_slot = 4;
    std::size_t const far_slot = 5;
    for (bool ortho : {false, true}) {
        Camera3D cam;
        cam.orthographic = ortho;
        cam.near_mm = 100.0;
        cam.far_mm = 3'000'000.0;
        cam.yaw = -0.4;
        double const w = 1920.0;
        double const h = 1080.0;
        ViewFrustum const f = viewFrustum(projectionMatrix(cam, w / h) * viewMatrix(cam));
        Vec3 const too_near = pointAt(cam, w, h, 0.5 * w, 0.5 * h, cam.near_mm - 1.0);
        Vec3 const too_far = pointAt(cam, w, h, 0.5 * w, 0.5 * h, cam.far_mm + 1.0);
        Vec3 const inside = pointAt(cam, w, h, 0.5 * w, 0.5 * h, 40000.0);
        EXPECT_FALSE(onInnerSide(f.planes[near_slot], too_near)) << "ortho " << ortho;
        EXPECT_TRUE(onInnerSide(f.planes[far_slot], too_near)) << "ortho " << ortho;
        EXPECT_FALSE(onInnerSide(f.planes[far_slot], too_far)) << "ortho " << ortho;
        EXPECT_TRUE(onInnerSide(f.planes[near_slot], too_far)) << "ortho " << ortho;
        EXPECT_TRUE(pointInside(f, inside)) << "ortho " << ortho;
    }
}

TEST(ViewFrustumTest, IdentityGivesTheDocumentedCube) {
    ViewFrustum const f = viewFrustum(Mat4::identity());
    EXPECT_TRUE(pointInside(f, {0.0, 0.0, 0.5}));
    EXPECT_TRUE(pointInside(f, {1.0, -1.0, 0.0}));
    EXPECT_TRUE(pointInside(f, {-1.0, 1.0, 1.0}));
    EXPECT_FALSE(pointInside(f, {-1.5, 0.0, 0.5}));
    EXPECT_FALSE(pointInside(f, {1.5, 0.0, 0.5}));
    EXPECT_FALSE(pointInside(f, {0.0, -1.5, 0.5}));
    EXPECT_FALSE(pointInside(f, {0.0, 1.5, 0.5}));
    EXPECT_FALSE(pointInside(f, {0.0, 0.0, -0.5}));
    EXPECT_FALSE(pointInside(f, {0.0, 0.0, 1.5}));
}

TEST(ViewFrustumTest, AllZeroMatrixAndDefaultFrustumRejectNothing) {
    ViewFrustum const zero = viewFrustum(Mat4{});
    ViewFrustum const def{};
    for (Vec3 const& p : {Vec3{0, 0, 0}, Vec3{1e9, -1e9, 3e8}, Vec3{-5.0, 2.0, -7.0}}) {
        EXPECT_FALSE(sphereOutside(zero, p, 0.0));
        EXPECT_FALSE(sphereOutside(zero, p, 100.0));
        EXPECT_FALSE(sphereOutside(def, p, 0.0));
        EXPECT_FALSE(sphereOutside(def, p, 100.0));
    }
}

// --- sphereOutside with a radius (identity cube: planes x=-1, x=1, y=-1, y=1, z=0, z=1) --------

struct CubePlane {
    Vec3 inward;  // unit inward normal
    Vec3 on;      // a point on the plane at the face centre
};

std::vector<CubePlane> cubePlanes() {
    return {{{1, 0, 0}, {-1, 0, 0.5}}, {{-1, 0, 0}, {1, 0, 0.5}}, {{0, 1, 0}, {0, -1, 0.5}},
            {{0, -1, 0}, {0, 1, 0.5}}, {{0, 0, 1}, {0, 0, 0}},    {{0, 0, -1}, {0, 0, 1}}};
}

TEST(SphereOutsideTest, SphereBeyondEachPlaneByMoreThanItsRadiusIsOutside) {
    ViewFrustum const f = viewFrustum(Mat4::identity());
    double const r = 3.0;
    for (CubePlane const& p : cubePlanes()) {
        EXPECT_TRUE(sphereOutside(f, p.on - p.inward * (r + 1.0), r));
        EXPECT_FALSE(sphereOutside(f, p.on - p.inward * (r - 1.0), r));
    }
}

TEST(SphereOutsideTest, SphereExactlyTouchingAPlaneFromOutsideIsNotOutside) {
    ViewFrustum const f = viewFrustum(Mat4::identity());
    for (CubePlane const& p : cubePlanes()) {
        EXPECT_FALSE(sphereOutside(f, p.on - p.inward * 0.5, 0.5));
    }
}

TEST(SphereOutsideTest, SphereWhollyInsideIsNotOutside) {
    ViewFrustum const f = viewFrustum(Mat4::identity());
    EXPECT_FALSE(sphereOutside(f, {0.0, 0.0, 0.5}, 0.25));
}

TEST(SphereOutsideTest, SphereContainingTheCameraIsNotOutside) {
    Camera3D cam;
    cam.position = {3000.0, 2000.0, 1500.0};
    cam.yaw = 2.0;
    cam.pitch = 0.3;
    ViewFrustum const f = viewFrustum(projectionMatrix(cam, 16.0 / 9.0) * viewMatrix(cam));
    EXPECT_FALSE(sphereOutside(f, cam.position, 4.0 * cam.near_mm));
    EXPECT_FALSE(
        sphereOutside(f, cam.position - cameraBasis(cam).forward * 50.0, 4.0 * cam.near_mm));
}

TEST(SphereOutsideTest, NegativeRadiusActsAsPointTest) {
    ViewFrustum const f = viewFrustum(Mat4::identity());
    EXPECT_FALSE(sphereOutside(f, {0.0, 0.0, 0.5}, -5.0));
    EXPECT_TRUE(sphereOutside(f, {-1.5, 0.0, 0.5}, -5.0));
    EXPECT_FALSE(sphereOutside(f, {-1.0, 0.0, 0.5}, -5.0));
}

TEST(SphereOutsideTest, NanGivesFalse) {
    ViewFrustum const f = viewFrustum(Mat4::identity());
    double const nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(sphereOutside(f, {nan, 0.0, 0.5}, 0.0));
    EXPECT_FALSE(sphereOutside(f, {-50.0, nan, 0.5}, 0.0));
    EXPECT_FALSE(sphereOutside(f, {-50.0, 0.0, nan}, 1.0));
    EXPECT_FALSE(sphereOutside(f, {-50.0, 0.0, 0.5}, nan));
}

TEST(SphereOutsideTest, TrueOnlyWhenNoSampledPointOfTheSphereIsVisible) {
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    for (CamCase const& c : cameras()) {
        ViewFrustum const f = viewFrustum(projectionMatrix(c.cam, c.w / c.h) * viewMatrix(c.cam));
        double const span = c.cam.orthographic ? 100000.0 : 60000.0;
        int outside_count = 0;
        for (int i = 0; i < 2000; ++i) {
            Vec3 const centre =
                c.cam.position + Vec3{unit(rng) * span, unit(rng) * span, unit(rng) * span};
            double const radius = 5000.0 * (unit(rng) + 1.0);
            if (!sphereOutside(f, centre, radius)) {
                continue;
            }
            ++outside_count;
            for (int k = 0; k < 64; ++k) {
                Vec3 const dir = normalized({unit(rng), unit(rng), unit(rng)});
                double const t = radius * std::abs(unit(rng));
                for (Vec3 const& p : {centre + dir * t, centre + dir * radius}) {
                    EXPECT_FALSE(visibleByScreen(c.cam, c.w, c.h, p))
                        << "sphere outside but a point of it is on screen";
                }
            }
        }
        EXPECT_GT(outside_count, 0);
    }
}

// --- placedSphere ------------------------------------------------------------------------------

void expectVecNear(Vec3 const& a, Vec3 const& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

TEST(PlacedSphereTest, UnitBasisKeepsRadiusInEitherHandedness) {
    BoundingSphere const mesh_sphere{{10.0, -20.0, 30.0}, 250.0};
    Vec3 const origin{1000.0, 2000.0, -500.0};
    double const a = 0.6;
    Vec3 const right{std::cos(a), std::sin(a), 0.0};
    Vec3 const up{0.0, 0.0, 1.0};
    Vec3 const forward{-std::sin(a), std::cos(a), 0.0};
    for (Vec3 const& fwd : {forward, forward * -1.0}) {
        BoundingSphere const placed = placedSphere(mesh_sphere, origin, right, up, fwd);
        expectVecNear(placed.center_mm, origin + right * 10.0 + up * -20.0 + fwd * 30.0, 1e-9);
        EXPECT_NEAR(placed.radius_mm, 250.0, 1e-9);
    }
}

TEST(PlacedSphereTest, AxesOfDifferentLengthsScaleByTheLongestAndContainThePlacedSphere) {
    BoundingSphere const mesh_sphere{{5.0, 7.0, -3.0}, 40.0};
    Vec3 const origin{-300.0, 100.0, 900.0};
    Vec3 const right{2.0, 0.0, 0.0};
    Vec3 const up{0.0, 0.0, 0.5};
    Vec3 const forward{0.0, -3.0, 0.0};
    BoundingSphere const placed = placedSphere(mesh_sphere, origin, right, up, forward);
    EXPECT_NEAR(placed.radius_mm, 40.0 * 3.0, 1e-9);
    auto place = [&](Vec3 const& m) { return origin + right * m.x + up * m.y + forward * m.z; };
    expectVecNear(placed.center_mm, place(mesh_sphere.center_mm), 1e-9);
    double const r = mesh_sphere.radius_mm;
    double const d = r / std::sqrt(3.0);
    std::vector<Vec3> const offsets = {{r, 0, 0}, {-r, 0, 0}, {0, r, 0}, {0, -r, 0},
                                       {0, 0, r}, {0, 0, -r}, {d, d, d}, {-d, d, -d}};
    for (Vec3 const& o : offsets) {
        Vec3 const p = place(mesh_sphere.center_mm + o);
        EXPECT_LE(distance(p, placed.center_mm), placed.radius_mm + 1e-9);
    }
}

// --- smoke: the path the entity renderer runs --------------------------------------------------

EntityMeshData smallBox() {
    EntityMeshData mesh;
    for (float x : {-100.0f, 100.0f}) {
        for (float y : {-50.0f, 150.0f}) {
            for (float z : {0.0f, 300.0f}) {
                mesh.vertices.push_back(vertexAt(x, y, z));
            }
        }
    }
    mesh.indices = {0, 1, 2, 1, 3, 2};
    return mesh;
}

/// Front, behind and `beside` (a world point at the front distance, outside the field of view).
void smokeFor(Camera3D const& cam, Vec3 const& front, Vec3 const& beside) {
    BoundingSphere const s = meshBoundingSphere(smallBox());
    ViewFrustum const f = viewFrustum(projectionMatrix(cam, 16.0 / 9.0) * viewMatrix(cam));
    CameraBasis const b = cameraBasis(cam);
    auto outside_at = [&](Vec3 const& origin) {
        BoundingSphere const placed = placedSphere(s, origin, b.right, b.up, b.forward);
        return sphereOutside(f, placed.center_mm, placed.radius_mm);
    };
    EXPECT_FALSE(outside_at(front));
    EXPECT_TRUE(outside_at(cam.position - (front - cam.position)));
    EXPECT_TRUE(outside_at(beside));
}

TEST(ViewCullSmokeTest, PerspectiveCameraKeepsFrontAndDropsBehindAndBeside) {
    Camera3D cam;
    cam.position = {4000.0, -7000.0, 2000.0};
    cam.yaw = 1.2;
    cam.pitch = 0.2;
    CameraBasis const b = cameraBasis(cam);
    double const half_fov_h = std::atan(std::tan(cam.vertical_fov / 2.0) * 16.0 / 9.0);
    double const bearing = half_fov_h + 0.3;
    double const dist = 10000.0;
    smokeFor(cam, cam.position + b.forward * dist,
             cam.position + (b.forward * std::cos(bearing) + b.right * std::sin(bearing)) * dist);
}

TEST(ViewCullSmokeTest, OrthographicCameraKeepsFrontAndDropsBehindAndBeside) {
    Camera3D cam;
    cam.orthographic = true;
    cam.position = {0.0, 0.0, 40000.0};
    cam.pitch = -1.3;
    cam.yaw = 0.4;
    cam.ortho_half_height_mm = 1000.0;
    CameraBasis const b = cameraBasis(cam);
    double const half_w = cam.ortho_half_height_mm * 16.0 / 9.0;
    Vec3 const front = cam.position + b.forward * 10000.0;
    smokeFor(cam, front, front + b.right * (half_w + 2000.0));
}

// Random, also skewed and non-uniformly scaled, model matrices: every point within the local
// radius, its x and y scaled by the radial scale, lands inside modelSphere.
TEST(ModelSphereTest, HoldsEveryPlacedPointOfTheLocalBall) {
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> entry(-3.0, 3.0);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    for (int trial = 0; trial < 200; ++trial) {
        Mat4 model = Mat4::identity();
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 4; ++col)
                model.at(row, col) = entry(rng) * (col == 3 ? 1e3 : 1);
        }
        double const local_radius = 1.0 + trial % 3;
        double const radial = trial % 2 == 0 ? 1.0 : 0.25 + trial % 5;
        BoundingSphere const bound = modelSphere(model, local_radius, radial);
        EXPECT_EQ(bound.center_mm.x, model.at(0, 3));
        EXPECT_EQ(bound.center_mm.y, model.at(1, 3));
        EXPECT_EQ(bound.center_mm.z, model.at(2, 3));
        for (int k = 0; k < 200; ++k) {
            Vec3 v{unit(rng), unit(rng), unit(rng)};
            double const len = std::sqrt(dot(v, v));
            if (len < 1e-9) continue;
            v = v * (local_radius / len);
            Vec4 const placed = model * Vec4{v.x * radial, v.y * radial, v.z, 1.0};
            Vec3 const offset{placed.x - bound.center_mm.x, placed.y - bound.center_mm.y,
                              placed.z - bound.center_mm.z};
            EXPECT_LE(std::sqrt(dot(offset, offset)), bound.radius_mm * (1.0 + 1e-12));
        }
    }
}

TEST(ModelSphereTest, AUniformScaleGivesTheScaledRadius) {
    Mat4 const model = translation(Vec3{10.0, 20.0, 30.0}) * uniformScale(5.0);
    BoundingSphere const bound = modelSphere(model, 2.0);
    EXPECT_DOUBLE_EQ(bound.radius_mm, 10.0);
}

// Orthogonal columns (a rotation with per-axis scales, the radial scale on x and y): the radius
// is the local radius times the longest scaled column, so a sphere is not kept far past its edge.
TEST(ModelSphereTest, OrthogonalColumnsGiveTheLongestColumnTimesTheRadius) {
    double const c = std::cos(0.7), s = std::sin(0.7);
    Mat4 model = Mat4::identity();
    // Columns: x = 2 * (c, s, 0), y = 3 * (-s, c, 0), z = 4 * (0, 0, 1).
    model.at(0, 0) = 2.0 * c;
    model.at(1, 0) = 2.0 * s;
    model.at(0, 1) = -3.0 * s;
    model.at(1, 1) = 3.0 * c;
    model.at(2, 2) = 4.0;
    EXPECT_NEAR(modelSphere(model, 1.5).radius_mm, 1.5 * 4.0, 1e-9);
    EXPECT_NEAR(modelSphere(model, 1.5, 2.0).radius_mm, 1.5 * 6.0, 1e-9);
}

}  // namespace
}  // namespace unbound::render3d
