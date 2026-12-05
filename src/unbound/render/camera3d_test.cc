/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/camera3d.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "gtest/gtest.h"

namespace unbound::render3d {
namespace {

constexpr double k_eps = 1e-9;

Vec4 toHomogeneous(Vec3 const& v) { return {v.x, v.y, v.z, 1.0}; }

// --- Mat4 basics -----------------------------------------------------------

TEST(Mat4Test, IdentityMapsVectorToItself) {
    Vec4 const v{3.0, -4.0, 5.0, 1.0};
    Vec4 const r = Mat4::identity() * v;
    EXPECT_NEAR(r.x, 3.0, k_eps);
    EXPECT_NEAR(r.y, -4.0, k_eps);
    EXPECT_NEAR(r.z, 5.0, k_eps);
    EXPECT_NEAR(r.w, 1.0, k_eps);
}

TEST(Mat4Test, MultiplyComposesTransforms) {
    // (A * B) * v == A * (B * v) for arbitrary A, B, v.
    Mat4 a{};
    Mat4 b{};
    for (int i = 0; i < 16; ++i) {
        a.data[i] = static_cast<double>(i + 1);
        b.data[i] = static_cast<double>((i * 7) % 13) - 6.0;
    }
    Vec4 const v{1.5, -2.0, 0.25, 1.0};
    Vec4 const lhs = (a * b) * v;
    Vec4 const rhs = a * (b * v);
    EXPECT_NEAR(lhs.x, rhs.x, 1e-9);
    EXPECT_NEAR(lhs.y, rhs.y, 1e-9);
    EXPECT_NEAR(lhs.z, rhs.z, 1e-9);
    EXPECT_NEAR(lhs.w, rhs.w, 1e-9);
}

TEST(Mat4Test, TranslationMovesPoint) {
    Mat4 const m = translation({10.0, -20.0, 30.0});
    Vec4 const r = m * Vec4{1.0, 2.0, 3.0, 1.0};
    EXPECT_NEAR(r.x, 11.0, k_eps);
    EXPECT_NEAR(r.y, -18.0, k_eps);
    EXPECT_NEAR(r.z, 33.0, k_eps);
    EXPECT_NEAR(r.w, 1.0, k_eps);
    // Directions (w = 0) are unaffected by translation.
    Vec4 const d = m * Vec4{1.0, 2.0, 3.0, 0.0};
    EXPECT_NEAR(d.x, 1.0, k_eps);
    EXPECT_NEAR(d.y, 2.0, k_eps);
    EXPECT_NEAR(d.z, 3.0, k_eps);
    EXPECT_NEAR(d.w, 0.0, k_eps);
}

TEST(Mat4Test, UniformScaleScalesAboutOrigin) {
    Vec4 const r = uniformScale(2.5) * Vec4{1.0, -2.0, 4.0, 1.0};
    EXPECT_NEAR(r.x, 2.5, k_eps);
    EXPECT_NEAR(r.y, -5.0, k_eps);
    EXPECT_NEAR(r.z, 10.0, k_eps);
    EXPECT_NEAR(r.w, 1.0, k_eps);
}

TEST(Mat4Test, TranslationTimesScaleScalesThenTranslates) {
    // Right-to-left composition: p -> s*p + t (the model-matrix shape the
    // entity pass builds per draw).
    Mat4 const m = translation({100.0, 200.0, 300.0}) * uniformScale(3.0);
    Vec4 const r = m * Vec4{1.0, 2.0, 3.0, 1.0};
    EXPECT_NEAR(r.x, 103.0, k_eps);
    EXPECT_NEAR(r.y, 206.0, k_eps);
    EXPECT_NEAR(r.z, 309.0, k_eps);
    EXPECT_NEAR(r.w, 1.0, k_eps);
}

// --- View matrix -----------------------------------------------------------

// Camera at (1000,2000,500), yaw=pitch=0 => forward=+x, right=-y, up=+z.
// For P = eye + (dx,dy,dz), view = (right.d, up.d, -forward.d) = (-dy, dz, -dx).
TEST(ViewMatrixTest, ZeroYawPitchMapsHandPickedPoints) {
    Camera3D cam;
    cam.position = {1000.0, 2000.0, 500.0};
    cam.yaw = 0.0;
    cam.pitch = 0.0;
    Mat4 const view = viewMatrix(cam);

    // Point 10mm ahead(+x), 20mm to +y, 30mm up(+z) from the eye.
    Vec3 const p{1010.0, 2020.0, 530.0};
    Vec4 const vv = view * toHomogeneous(p);
    EXPECT_NEAR(vv.x, -20.0, 1e-6);  // right = -y  => -(+20)
    EXPECT_NEAR(vv.y, 30.0, 1e-6);   // up = +z
    EXPECT_NEAR(vv.z, -10.0, 1e-6);  // forward = +x, view z = -forward.d
    EXPECT_NEAR(vv.w, 1.0, k_eps);

    // The eye itself maps to the view-space origin.
    Vec4 const at_eye = view * toHomogeneous(cam.position);
    EXPECT_NEAR(at_eye.x, 0.0, 1e-6);
    EXPECT_NEAR(at_eye.y, 0.0, 1e-6);
    EXPECT_NEAR(at_eye.z, 0.0, 1e-6);
}

TEST(ViewMatrixTest, PointDirectlyAheadHasNegativeViewZ) {
    Camera3D cam;
    cam.position = {0.0, 0.0, 0.0};
    Mat4 const view = viewMatrix(cam);
    Vec4 const vv = view * toHomogeneous({100.0, 0.0, 0.0});  // straight ahead
    EXPECT_NEAR(vv.x, 0.0, 1e-6);
    EXPECT_NEAR(vv.y, 0.0, 1e-6);
    EXPECT_NEAR(vv.z, -100.0, 1e-6);  // in front => negative view z
}

// --- Projection matrix -----------------------------------------------------

TEST(ProjectionMatrixTest, NearCenterMapsToDepthOneFarToZero) {
    Camera3D cam;
    cam.vertical_fov = 1.2;
    cam.near_mm = 250.0;
    cam.far_mm = 500000.0;
    Mat4 const proj = projectionMatrix(cam, 16.0 / 9.0);

    // View-space centre points on the near and far planes (camera looks -z).
    Vec4 const near_clip = proj * Vec4{0.0, 0.0, -cam.near_mm, 1.0};
    ASSERT_GT(std::abs(near_clip.w), k_eps);
    EXPECT_NEAR(near_clip.z / near_clip.w, 1.0, 1e-9);

    Vec4 const far_clip = proj * Vec4{0.0, 0.0, -cam.far_mm, 1.0};
    ASSERT_GT(std::abs(far_clip.w), k_eps);
    EXPECT_NEAR(far_clip.z / far_clip.w, 0.0, 1e-9);
}

TEST(ProjectionMatrixTest, NdcIsYUpPerSdlGpuConvention) {
    Camera3D cam;
    Mat4 const proj = projectionMatrix(cam, 1.0);
    // A point above the centre (view +y) must land at POSITIVE ndc y: SDL_GPU
    // NDC is y-up on all backends (it flips internally for Vulkan), so no
    // y-flip may be baked into the projection.
    Vec4 const clip = proj * Vec4{0.0, 10.0, -1000.0, 1.0};
    EXPECT_GT(clip.y / clip.w, 0.0);
}

// --- Orthographic projection matrix -----------------------------------------

TEST(ProjectionMatrixTest, OrthoNearCenterMapsToDepthOneFarToZero) {
    Camera3D cam;
    cam.orthographic = true;
    cam.near_mm = 250.0;
    cam.far_mm = 500000.0;
    cam.ortho_half_height_mm = 10000.0;
    Mat4 const proj = projectionMatrix(cam, 16.0 / 9.0);

    // Ortho has no perspective divide: w is always 1.
    Vec4 const near_clip = proj * Vec4{0.0, 0.0, -cam.near_mm, 1.0};
    EXPECT_NEAR(near_clip.w, 1.0, k_eps);
    EXPECT_NEAR(near_clip.z, 1.0, 1e-9);

    Vec4 const far_clip = proj * Vec4{0.0, 0.0, -cam.far_mm, 1.0};
    EXPECT_NEAR(far_clip.w, 1.0, k_eps);
    EXPECT_NEAR(far_clip.z, 0.0, 1e-9);
}

TEST(ProjectionMatrixTest, OrthoNdcIsYUpAndLinearInViewExtent) {
    Camera3D cam;
    cam.orthographic = true;
    cam.ortho_half_height_mm = 5000.0;
    double const aspect = 1.5;
    Mat4 const proj = projectionMatrix(cam, aspect);

    // At the view-volume's vertical edge, ndc y is exactly +/-1 (no
    // foreshortening with distance -- unlike perspective, scale is constant).
    Vec4 const top_near = proj * Vec4{0.0, 5000.0, -100.0, 1.0};
    Vec4 const top_far = proj * Vec4{0.0, 5000.0, -100000.0, 1.0};
    EXPECT_NEAR(top_near.y, 1.0, 1e-9);
    EXPECT_NEAR(top_far.y, 1.0, 1e-9);
    EXPECT_GT(top_near.y, 0.0);  // y-up, matching the perspective convention

    Vec4 const right_edge = proj * Vec4{5000.0 * aspect, 0.0, -100.0, 1.0};
    EXPECT_NEAR(right_edge.x, 1.0, 1e-9);
}

// --- screenRay -------------------------------------------------------------

TEST(ScreenRayTest, CenterRayEqualsCameraForward) {
    Camera3D cam;
    cam.position = {500.0, -300.0, 1200.0};
    cam.yaw = 0.7;
    cam.pitch = 0.3;
    double const w = 1920.0;
    double const h = 1080.0;

    Ray const r = screenRay(cam, w / 2.0, h / 2.0, w, h);
    CameraBasis const b = cameraBasis(cam);

    EXPECT_NEAR(r.origin.x, cam.position.x, k_eps);
    EXPECT_NEAR(r.origin.y, cam.position.y, k_eps);
    EXPECT_NEAR(r.origin.z, cam.position.z, k_eps);

    EXPECT_NEAR(r.direction.x, b.forward.x, 1e-9);
    EXPECT_NEAR(r.direction.y, b.forward.y, 1e-9);
    EXPECT_NEAR(r.direction.z, b.forward.z, 1e-9);
    EXPECT_NEAR(length(r.direction), 1.0, 1e-12);
}

TEST(ScreenRayTest, HorizontalEdgeRaysAreSymmetric) {
    Camera3D cam;
    cam.yaw = 0.4;
    cam.pitch = -0.2;
    double const w = 800.0;
    double const h = 600.0;
    CameraBasis const b = cameraBasis(cam);

    Ray const left = screenRay(cam, 0.0, h / 2.0, w, h);
    Ray const right = screenRay(cam, w, h / 2.0, w, h);

    // Equal forward and up components, opposite (mirrored) right component.
    EXPECT_NEAR(dot(left.direction, b.forward), dot(right.direction, b.forward), 1e-12);
    EXPECT_NEAR(dot(left.direction, b.up), 0.0, 1e-12);
    EXPECT_NEAR(dot(right.direction, b.up), 0.0, 1e-12);
    EXPECT_NEAR(dot(left.direction, b.right), -dot(right.direction, b.right), 1e-12);
}

TEST(ScreenRayTest, VerticalEdgeRaysAreSymmetric) {
    Camera3D cam;
    cam.yaw = -0.9;
    cam.pitch = 0.15;
    double const w = 1024.0;
    double const h = 768.0;
    CameraBasis const b = cameraBasis(cam);

    Ray const top = screenRay(cam, w / 2.0, 0.0, w, h);
    Ray const bottom = screenRay(cam, w / 2.0, h, w, h);

    EXPECT_NEAR(dot(top.direction, b.forward), dot(bottom.direction, b.forward), 1e-12);
    EXPECT_NEAR(dot(top.direction, b.right), 0.0, 1e-12);
    EXPECT_NEAR(dot(bottom.direction, b.right), 0.0, 1e-12);
    // Top pixel (py=0) is above centre => +up; bottom is -up.
    EXPECT_GT(dot(top.direction, b.up), 0.0);
    EXPECT_NEAR(dot(top.direction, b.up), -dot(bottom.direction, b.up), 1e-12);
}

// --- screenRay, orthographic ------------------------------------------------

TEST(ScreenRayTest, OrthoCenterRayEqualsForwardAndOriginAtCamera) {
    Camera3D cam;
    cam.orthographic = true;
    cam.position = {100.0, 200.0, 300.0};
    cam.yaw = 0.4;
    cam.pitch = -1.0;
    cam.ortho_half_height_mm = 8000.0;
    double const w = 1000.0;
    double const h = 500.0;

    Ray const r = screenRay(cam, w / 2.0, h / 2.0, w, h);
    CameraBasis const b = cameraBasis(cam);

    EXPECT_NEAR(r.origin.x, cam.position.x, k_eps);
    EXPECT_NEAR(r.origin.y, cam.position.y, k_eps);
    EXPECT_NEAR(r.origin.z, cam.position.z, k_eps);
    EXPECT_NEAR(r.direction.x, b.forward.x, 1e-9);
    EXPECT_NEAR(r.direction.y, b.forward.y, 1e-9);
    EXPECT_NEAR(r.direction.z, b.forward.z, 1e-9);
}

TEST(ScreenRayTest, OrthoRaysAreParallelWithOffsetOrigins) {
    // The defining property of an orthographic pick: every pixel's ray shares
    // the same direction (parallel projection); only the origin varies across
    // the image plane, by (sx*half_w, sy*half_h) along (right, up).
    Camera3D cam;
    cam.orthographic = true;
    cam.position = {0.0, 0.0, 50000.0};
    cam.yaw = 1.5707963267948966;     // +pi/2
    cam.pitch = -1.5707963267948966;  // straight down
    cam.ortho_half_height_mm = 4000.0;
    double const w = 800.0;
    double const h = 400.0;
    double const aspect = w / h;
    CameraBasis const b = cameraBasis(cam);

    Ray const center = screenRay(cam, w / 2.0, h / 2.0, w, h);
    Ray const corner = screenRay(cam, w, 0.0, w, h);  // top-right pixel

    EXPECT_NEAR(corner.direction.x, center.direction.x, 1e-12);
    EXPECT_NEAR(corner.direction.y, center.direction.y, 1e-12);
    EXPECT_NEAR(corner.direction.z, center.direction.z, 1e-12);

    Vec3 const expected_origin = cam.position + b.right * (4000.0 * aspect) + b.up * 4000.0;
    EXPECT_NEAR(corner.origin.x, expected_origin.x, 1e-6);
    EXPECT_NEAR(corner.origin.y, expected_origin.y, 1e-6);
    EXPECT_NEAR(corner.origin.z, expected_origin.z, 1e-6);
}

// --- worldToScreen round-trip ---------------------------------------------

TEST(WorldToScreenTest, RoundTripsWithScreenRay) {
    Camera3D cam;
    cam.position = {-1234.0, 5678.0, 900.0};
    cam.yaw = 1.1;
    cam.pitch = -0.35;
    cam.vertical_fov = 1.0;
    double const w = 1280.0;
    double const h = 720.0;

    double const pixels[][2] = {
        {w / 2.0, h / 2.0}, {10.0, 10.0}, {w - 5.0, 30.0}, {200.0, h - 40.0}, {900.0, 400.0}};
    double const distances[] = {500.0, 5000.0, 100000.0};

    CameraBasis const b = cameraBasis(cam);
    for (auto const& px : pixels) {
        Ray const r = screenRay(cam, px[0], px[1], w, h);
        // Reported depth is the view-space forward distance: t projected onto
        // the camera forward axis (< t for off-centre rays).
        double const fwd_component = dot(b.forward, r.direction);
        for (double t : distances) {
            Vec3 const world = r.origin + r.direction * t;
            ScreenPoint const sp = worldToScreen(cam, w, h, world);
            EXPECT_FALSE(sp.behind);
            EXPECT_NEAR(sp.x, px[0], 1e-6) << "px=" << px[0] << " t=" << t;
            EXPECT_NEAR(sp.y, px[1], 1e-6) << "py=" << px[1] << " t=" << t;
            EXPECT_NEAR(sp.depth, t * fwd_component, 1e-6);
        }
    }
}

TEST(WorldToScreenTest, OrthoRoundTripsWithScreenRay) {
    Camera3D cam;
    cam.orthographic = true;
    cam.position = {-500.0, 1500.0, 20000.0};
    cam.yaw = 0.9;
    cam.pitch = -0.7;
    cam.ortho_half_height_mm = 6000.0;
    double const w = 1280.0;
    double const h = 720.0;

    double const pixels[][2] = {{w / 2.0, h / 2.0}, {5.0, 5.0}, {w - 5.0, h - 5.0}, {300.0, 600.0}};
    double const distances[] = {100.0, 5000.0, 50000.0};

    for (auto const& px : pixels) {
        Ray const r = screenRay(cam, px[0], px[1], w, h);
        for (double t : distances) {
            Vec3 const world = r.origin + r.direction * t;
            ScreenPoint const sp = worldToScreen(cam, w, h, world);
            EXPECT_FALSE(sp.behind);
            EXPECT_NEAR(sp.x, px[0], 1e-6) << "px=" << px[0] << " t=" << t;
            EXPECT_NEAR(sp.y, px[1], 1e-6) << "py=" << px[1] << " t=" << t;
        }
    }
}

TEST(WorldToScreenTest, FlagsPointsBehindCamera) {
    Camera3D cam;
    cam.position = {0.0, 0.0, 0.0};
    cam.yaw = 0.5;
    cam.pitch = 0.2;
    CameraBasis const b = cameraBasis(cam);
    double const w = 640.0;
    double const h = 480.0;

    Vec3 const behind = cam.position - b.forward * 1000.0;
    ScreenPoint const sp = worldToScreen(cam, w, h, behind);
    EXPECT_TRUE(sp.behind);

    Vec3 const front = cam.position + b.forward * 1000.0;
    ScreenPoint const sp_front = worldToScreen(cam, w, h, front);
    EXPECT_FALSE(sp_front.behind);
    EXPECT_NEAR(sp_front.x, w / 2.0, 1e-6);
    EXPECT_NEAR(sp_front.y, h / 2.0, 1e-6);
}

// --- Slice-plane ray intersection ------------------------------------------

TEST(IntersectRayWithVerticalPlaneTest, StraightOnHit) {
    // Vertical x-z plane through the world origin (span +x); ray flies at it
    // head-on from -y.
    Ray const ray{{0.0, -10.0, 0.0}, {0.0, 1.0, 0.0}};
    PlaneHit const h = intersectRayWithVerticalPlane(ray, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0});
    ASSERT_TRUE(h.hit);
    EXPECT_NEAR(h.point.x, 0.0, k_eps);
    EXPECT_NEAR(h.point.y, 0.0, k_eps);
    EXPECT_NEAR(h.point.z, 0.0, k_eps);
}

TEST(IntersectRayWithVerticalPlaneTest, ObliqueHitHandComputed) {
    // Same x-z plane (y = 0). Ray origin (7,-8,2), direction normalize(0,4,3) =
    // (0, 0.8, 0.6). y reaches 0 at t = 10, so the hit is (7, 0, 8).
    Ray const ray{{7.0, -8.0, 2.0}, {0.0, 0.8, 0.6}};
    PlaneHit const h = intersectRayWithVerticalPlane(ray, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0});
    ASSERT_TRUE(h.hit);
    EXPECT_NEAR(h.point.x, 7.0, 1e-6);
    EXPECT_NEAR(h.point.y, 0.0, 1e-6);
    EXPECT_NEAR(h.point.z, 8.0, 1e-6);
}

TEST(IntersectRayWithVerticalPlaneTest, OffsetPlaneHandComputed) {
    // Plane at y = 20 (origin lifted off world zero); span +x. Ray drops from
    // (13,30,40) straight along -y, hitting y = 20 at t = 10 -> (13, 20, 40).
    Ray const ray{{13.0, 30.0, 40.0}, {0.0, -1.0, 0.0}};
    PlaneHit const h = intersectRayWithVerticalPlane(ray, {10.0, 20.0, 5.0}, {1.0, 0.0, 0.0});
    ASSERT_TRUE(h.hit);
    EXPECT_NEAR(h.point.x, 13.0, 1e-6);
    EXPECT_NEAR(h.point.y, 20.0, 1e-6);
    EXPECT_NEAR(h.point.z, 40.0, 1e-6);
}

TEST(IntersectRayWithVerticalPlaneTest, DiagonalSliceHit) {
    // Non-axis-aligned slice: span normalize(1,1,0), so the plane through the
    // origin is x = y. A ray from (5,-5,3) along +y reaches x = y when
    // -5 + t = 5, i.e. t = 10 -> hit (5, 5, 3).
    double const inv_sqrt2 = 1.0 / std::sqrt(2.0);
    Ray const ray{{5.0, -5.0, 3.0}, {0.0, 1.0, 0.0}};
    PlaneHit const h =
        intersectRayWithVerticalPlane(ray, {0.0, 0.0, 0.0}, {inv_sqrt2, inv_sqrt2, 0.0});
    ASSERT_TRUE(h.hit);
    EXPECT_NEAR(h.point.x, 5.0, 1e-6);
    EXPECT_NEAR(h.point.y, 5.0, 1e-6);
    EXPECT_NEAR(h.point.z, 3.0, 1e-6);
}

TEST(IntersectRayWithVerticalPlaneTest, ParallelRayMisses) {
    // Ray direction lies in the x-z plane (along +x): never crosses it.
    Ray const ray{{0.0, -4.0, 0.0}, {1.0, 0.0, 0.0}};
    PlaneHit const h = intersectRayWithVerticalPlane(ray, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0});
    EXPECT_FALSE(h.hit);
}

TEST(IntersectRayWithVerticalPlaneTest, HitBehindOriginFlagged) {
    // Ray points away from the plane (+y, plane at y=0 with origin already at
    // +y): the only intersection is behind the origin -> rejected.
    Ray const ray{{0.0, 5.0, 0.0}, {0.0, 1.0, 0.0}};
    PlaneHit const h = intersectRayWithVerticalPlane(ray, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0});
    EXPECT_FALSE(h.hit);
}

// --- roll ------------------------------------------

void expectVecNear(Vec3 const& a, Vec3 const& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

Camera3D rolledCamera(double roll) {
    Camera3D cam;
    cam.position = {300.0, -700.0, 1500.0};
    cam.yaw = 0.8;
    cam.pitch = -0.35;
    cam.roll = roll;
    return cam;
}

TEST(CameraRollTest, ZeroRollIsExactlyTheRollFreeBasis) {
    Camera3D plain = rolledCamera(0.0);
    CameraBasis const a = cameraBasis(plain);
    Camera3D defaulted;
    defaulted.position = plain.position;
    defaulted.yaw = plain.yaw;
    defaulted.pitch = plain.pitch;
    CameraBasis const b = cameraBasis(defaulted);
    expectVecNear(a.forward, b.forward, 0.0);
    expectVecNear(a.right, b.right, 0.0);
    expectVecNear(a.up, b.up, 0.0);
}

TEST(CameraRollTest, RollTurnsRightAndUpAboutAnUnchangedForward) {
    CameraBasis const free = cameraBasis(rolledCamera(0.0));
    for (double const r : {0.3, -0.7, 1.2}) {
        CameraBasis const b = cameraBasis(rolledCamera(r));
        expectVecNear(b.forward, free.forward, 1e-12);
        expectVecNear(b.right, free.right * std::cos(r) - free.up * std::sin(r), 1e-12);
        expectVecNear(b.up, free.up * std::cos(r) + free.right * std::sin(r), 1e-12);
        EXPECT_NEAR(length(b.right), 1.0, 1e-12);
        EXPECT_NEAR(length(b.up), 1.0, 1e-12);
        EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-12);
        EXPECT_NEAR(dot(b.right, b.forward), 0.0, 1e-12);
        EXPECT_NEAR(dot(b.up, b.forward), 0.0, 1e-12);
        expectVecNear(cross(b.right, b.up), b.forward * -1.0, 1e-12);
    }
}

TEST(CameraRollTest, TheCentreRayDoesNotDependOnRoll) {
    double const w = 1280.0;
    double const h = 720.0;
    Ray const a = screenRay(rolledCamera(0.0), w / 2.0, h / 2.0, w, h);
    for (double const r : {0.4, -1.1}) {
        Ray const b = screenRay(rolledCamera(r), w / 2.0, h / 2.0, w, h);
        expectVecNear(b.origin, a.origin, 1e-9);
        expectVecNear(b.direction, a.direction, 1e-12);
    }
}

TEST(CameraRollTest, AQuarterTurnPutsTheRollFreeRightAboveTheCentre) {
    double const w = 1280.0;
    double const h = 720.0;
    Camera3D const cam = rolledCamera(std::numbers::pi / 2.0);
    CameraBasis const free = cameraBasis(rolledCamera(0.0));
    Vec3 const point = cam.position + free.forward * 5000.0 + free.right * 500.0;
    ScreenPoint const p = worldToScreen(cam, w, h, point);
    ASSERT_FALSE(p.behind);
    EXPECT_LT(p.y, h / 2.0 - 1.0);
    EXPECT_NEAR(p.x, w / 2.0, 1e-6);
}

// --- Reversed depth across (near, far) pairs ---------------------------------

struct DepthCase {
    bool orthographic;
    double near_mm;
    double far_mm;
};

std::vector<DepthCase> depthCases() {
    std::vector<DepthCase> out;
    for (bool ortho : {false, true}) {
        out.push_back({ortho, 100.0, 3'000'000.0});  // the gameplay planes
        out.push_back({ortho, 250.0, 9000.0});
        out.push_back({ortho, 10.0, 50.0});
        out.push_back({ortho, 500.0, 150'000.0});
    }
    return out;
}

Camera3D depthCamera(DepthCase const& c) {
    Camera3D cam;
    cam.orthographic = c.orthographic;
    cam.near_mm = c.near_mm;
    cam.far_mm = c.far_mm;
    cam.vertical_fov = 1.1;
    cam.ortho_half_height_mm = 4000.0;
    return cam;
}

/// Depth after the divide of the view point `(x, y, z_view)`.
double depthAt(Camera3D const& cam, double z_view, double x = 0.0, double y = 0.0) {
    Vec4 const clip = projectionMatrix(cam, 16.0 / 9.0) * Vec4{x, y, z_view, 1.0};
    return clip.z / clip.w;
}

TEST(ReversedDepthTest, NearIsOneAndFarIsZeroForEveryPlanePair) {
    for (DepthCase const& c : depthCases()) {
        Camera3D const cam = depthCamera(c);
        EXPECT_NEAR(depthAt(cam, -c.near_mm), 1.0, 1e-9)
            << "ortho " << c.orthographic << " near " << c.near_mm << " far " << c.far_mm;
        EXPECT_NEAR(depthAt(cam, -c.far_mm), 0.0, 1e-9)
            << "ortho " << c.orthographic << " near " << c.near_mm << " far " << c.far_mm;
    }
}

TEST(ReversedDepthTest, OffAxisPointsOnTheNearAndFarPlanesKeepTheSameDepth) {
    for (DepthCase const& c : depthCases()) {
        Camera3D const cam = depthCamera(c);
        EXPECT_NEAR(depthAt(cam, -c.near_mm, 0.3 * c.near_mm, -0.2 * c.near_mm), 1.0, 1e-9);
        EXPECT_NEAR(depthAt(cam, -c.far_mm, -0.4 * c.far_mm, 0.1 * c.far_mm), 0.0, 1e-9);
    }
}

TEST(ReversedDepthTest, DepthStrictlyDecreasesFromNearToFar) {
    for (DepthCase const& c : depthCases()) {
        Camera3D const cam = depthCamera(c);
        double const mid = 0.5 * (c.near_mm + c.far_mm);
        std::vector<double> distances = {c.near_mm, c.near_mm + 1.0, mid, c.far_mm - 1.0, c.far_mm};
        for (std::size_t i = 1; i < distances.size(); ++i) {
            double const nearer = depthAt(cam, -distances[i - 1]);
            double const farther = depthAt(cam, -distances[i]);
            EXPECT_LT(farther, nearer) << "ortho " << c.orthographic << " distance " << distances[i]
                                       << " near " << c.near_mm << " far " << c.far_mm;
        }
        double const mid_depth = depthAt(cam, -mid);
        EXPECT_GT(mid_depth, 0.0);
        EXPECT_LT(mid_depth, 1.0);
    }
}

TEST(ReversedDepthTest, NearerThanNearIsAboveOneAndBeyondFarIsBelowZero) {
    for (DepthCase const& c : depthCases()) {
        Camera3D const cam = depthCamera(c);
        EXPECT_GT(depthAt(cam, -(c.near_mm - 1.0)), 1.0)
            << "ortho " << c.orthographic << " near " << c.near_mm;
        EXPECT_LT(depthAt(cam, -(c.near_mm + 1.0)), 1.0)
            << "ortho " << c.orthographic << " near " << c.near_mm;
        EXPECT_LT(depthAt(cam, -(c.far_mm + 1.0)), 0.0)
            << "ortho " << c.orthographic << " far " << c.far_mm;
        EXPECT_GT(depthAt(cam, -(c.far_mm - 1.0)), 0.0)
            << "ortho " << c.orthographic << " far " << c.far_mm;
    }
}

TEST(ReversedDepthTest, PerspectiveDepthFollowsTheDocumentedFormula) {
    for (DepthCase const& c : depthCases()) {
        if (c.orthographic) continue;
        Camera3D const cam = depthCamera(c);
        double const n = c.near_mm;
        double const f = c.far_mm;
        for (double z_v : {-n, -1.5 * n, -0.5 * (n + f), -f, -(f + 1.0), -(n - 1.0)}) {
            double const expected = n * (f + z_v) / ((f - n) * (-z_v));
            EXPECT_NEAR(depthAt(cam, z_v), expected, 1e-9) << "z_v " << z_v;
        }
    }
}

TEST(ReversedDepthTest, OrthographicDepthIsLinearInViewDistance) {
    for (DepthCase const& c : depthCases()) {
        if (!c.orthographic) continue;
        Camera3D const cam = depthCamera(c);
        double const n = c.near_mm;
        double const f = c.far_mm;
        for (double t : {0.0, 0.25, 0.5, 0.9, 1.0}) {
            double const dist = n + t * (f - n);
            EXPECT_NEAR(depthAt(cam, -dist), 1.0 - t, 1e-9) << "t " << t;
        }
    }
}

// The x/y rows place the pixel: y-up NDC mapped to top-left pixels must agree with
// worldToScreen, so the reversed depth row leaves x/y as they were.
TEST(ReversedDepthTest, ClipXYOfAnOffAxisPointAgreesWithWorldToScreen) {
    double const w = 1280.0;
    double const h = 720.0;
    for (DepthCase const& c : depthCases()) {
        Camera3D cam = depthCamera(c);
        cam.position = {1500.0, -800.0, 400.0};
        cam.yaw = 0.6;
        cam.pitch = -0.2;
        CameraBasis const b = cameraBasis(cam);
        double const dist = 0.5 * (c.near_mm + c.far_mm);
        Vec3 const p =
            cam.position + b.forward * dist + b.right * (0.1 * dist) + b.up * (0.05 * dist);
        Vec4 const clip = projectionMatrix(cam, w / h) * viewMatrix(cam) * toHomogeneous(p);
        double const px = (clip.x / clip.w + 1.0) * 0.5 * w;
        double const py = (1.0 - clip.y / clip.w) * 0.5 * h;
        ScreenPoint const s = worldToScreen(cam, w, h, p);
        ASSERT_FALSE(s.behind);
        EXPECT_NEAR(px, s.x, 1e-6) << "ortho " << c.orthographic;
        EXPECT_NEAR(py, s.y, 1e-6) << "ortho " << c.orthographic;
    }
}

}  // namespace
}  // namespace unbound::render3d
