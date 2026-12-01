/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/agent_cull.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/view_cull.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/weapon/speed_lance.hpp"

namespace unbound::render3d {
namespace {

constexpr double k_w = 1600.0;
constexpr double k_h = 900.0;
constexpr double k_aspect = k_w / k_h;
constexpr double k_probe_depth_mm = 30'000.0;

Camera3D perspectiveCamera() {
    Camera3D cam;
    cam.position = {1200.0, -3400.0, 2500.0};
    cam.yaw = 0.7;
    cam.pitch = -0.2;
    return cam;
}

Camera3D orthographicCamera() {
    Camera3D cam = perspectiveCamera();
    cam.orthographic = true;
    cam.ortho_half_height_mm = 20'000.0;
    return cam;
}

ViewFrustum frustumOf(Camera3D const& cam) {
    return viewFrustum(projectionMatrix(cam, k_aspect) * viewMatrix(cam));
}

/// A point on one bounding plane of `cam`'s view volume and that plane's outward unit normal.
struct PlanePoint {
    Vec3 on_plane;
    Vec3 outward;
};

/// A side plane through the viewport edge pixel (`px`, `py`), spanned by the edge ray and `axis`.
PlanePoint sidePlane(Camera3D const& cam, double px, double py, Vec3 const& axis) {
    Ray const edge = screenRay(cam, px, py, k_w, k_h);
    Vec3 const on_plane = edge.origin + edge.direction * k_probe_depth_mm;
    Vec3 n = normalized(cross(edge.direction, axis));
    Vec3 const interior = cam.position + cameraBasis(cam).forward * k_probe_depth_mm;
    if (dot(n, on_plane - interior) < 0.0) {
        n = n * -1.0;
    }
    return {on_plane, n};
}

/// Left, right, bottom, top, near, far planes, built from the camera alone.
std::vector<PlanePoint> planesOf(Camera3D const& cam) {
    CameraBasis const b = cameraBasis(cam);
    return {
        sidePlane(cam, 0.0, k_h / 2.0, b.up),
        sidePlane(cam, k_w, k_h / 2.0, b.up),
        sidePlane(cam, k_w / 2.0, k_h, b.right),
        sidePlane(cam, k_w / 2.0, 0.0, b.right),
        {cam.position + b.forward * cam.near_mm, b.forward * -1.0},
        {cam.position + b.forward * cam.far_mm, b.forward},
    };
}

/// Five probe centres: inside, beside, behind, beyond the far plane, near a corner.
std::vector<Vec3> probeCentres(Camera3D const& cam) {
    CameraBasis const b = cameraBasis(cam);
    Ray const corner = screenRay(cam, 0.0, 0.0, k_w, k_h);
    Vec3 const corner_point = corner.origin + corner.direction * k_probe_depth_mm;
    return {
        cam.position + b.forward * k_probe_depth_mm,
        cam.position + b.forward * 10'000.0 + b.right * 80'000.0,
        cam.position - b.forward * k_probe_depth_mm,
        cam.position + b.forward * (cam.far_mm + 20'000.0),
        corner_point - b.right * 5'000.0 + b.up * 5'000.0,
    };
}

void expectEqualsSphereOutside(Camera3D const& cam) {
    ViewFrustum const f = frustumOf(cam);
    for (Vec3 const& c : probeCentres(cam)) {
        EXPECT_EQ(agentOutsideView(f, c), sphereOutside(f, c, k_agent_draw_reach_mm))
            << c.x << ", " << c.y << ", " << c.z;
    }
}

TEST(AgentOutsideViewTest, EqualsSphereOutsideAtReachForPerspectiveCamera) {
    expectEqualsSphereOutside(perspectiveCamera());
}

TEST(AgentOutsideViewTest, EqualsSphereOutsideAtReachForOrthographicCamera) {
    expectEqualsSphereOutside(orthographicCamera());
}

TEST(AgentOutsideViewTest, ProbeCentresClassifyAsExpected) {
    for (Camera3D const& cam : {perspectiveCamera(), orthographicCamera()}) {
        ViewFrustum const f = frustumOf(cam);
        std::vector<Vec3> const c = probeCentres(cam);
        EXPECT_FALSE(agentOutsideView(f, c[0]));  // inside
        EXPECT_TRUE(agentOutsideView(f, c[1]));   // far beside
        EXPECT_TRUE(agentOutsideView(f, c[2]));   // behind
        EXPECT_TRUE(agentOutsideView(f, c[3]));   // beyond far
    }
}

void expectPerPlaneBoundary(Camera3D const& cam) {
    ViewFrustum const f = frustumOf(cam);
    std::vector<PlanePoint> const planes = planesOf(cam);
    char const* const names[] = {"left", "right", "bottom", "top", "near", "far"};
    for (std::size_t i = 0; i < planes.size(); ++i) {
        PlanePoint const& p = planes[i];
        EXPECT_TRUE(agentOutsideView(f, p.on_plane + p.outward * (k_agent_draw_reach_mm + 1.0)))
            << names[i];
        EXPECT_FALSE(agentOutsideView(f, p.on_plane + p.outward * (k_agent_draw_reach_mm - 1.0)))
            << names[i];
    }
}

TEST(AgentOutsideViewTest, PerPlaneBoundaryAtReachForPerspectiveCamera) {
    expectPerPlaneBoundary(perspectiveCamera());
}

TEST(AgentOutsideViewTest, PerPlaneBoundaryAtReachForOrthographicCamera) {
    expectPerPlaneBoundary(orthographicCamera());
}

TEST(AgentOutsideViewTest, CentreInsideTheViewIsNeverOutside) {
    for (Camera3D const& cam : {perspectiveCamera(), orthographicCamera()}) {
        ViewFrustum const f = frustumOf(cam);
        for (double px : {1.0, k_w / 4.0, k_w / 2.0, k_w - 1.0}) {
            for (double py : {1.0, k_h / 3.0, k_h - 1.0}) {
                Ray const r = screenRay(cam, px, py, k_w, k_h);
                for (double t : {cam.near_mm + 1.0, 5'000.0, 200'000.0, cam.far_mm - 1.0}) {
                    EXPECT_FALSE(agentOutsideView(f, r.origin + r.direction * t))
                        << px << ", " << py << ", " << t;
                }
            }
        }
    }
}

TEST(AgentOutsideViewTest, DefaultFrustumIsNeverOutside) {
    ViewFrustum const f{};
    EXPECT_FALSE(agentOutsideView(f, Vec3{}));
    EXPECT_FALSE(agentOutsideView(f, Vec3{1e9, -1e9, 1e9}));
}

TEST(AgentOutsideViewTest, NanCentreIsNotOutside) {
    ViewFrustum const f = frustumOf(perspectiveCamera());
    double const nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(agentOutsideView(f, Vec3{nan, 0.0, 0.0}));
    EXPECT_FALSE(agentOutsideView(f, Vec3{0.0, nan, 0.0}));
    EXPECT_FALSE(agentOutsideView(f, Vec3{0.0, 0.0, nan}));
}

TEST(AgentDrawReachTest, ExceedsTheLongestAttachments) {
    EXPECT_GT(k_agent_draw_reach_mm, static_cast<double>(toMillimeters(k_speed_lance_length)));
    EXPECT_GT(k_agent_draw_reach_mm, static_cast<double>(toMillimeters(k_thruster_flame_length)));
}

// Smoke: a 16:9 perspective camera and agents 30 m around it, as the 3D backend's agent loop sees
// them.
TEST(AgentCullSmokeTest, AgentsAroundA16By9Camera) {
    Camera3D cam;
    cam.position = {5'000.0, 5'000.0, 1'500.0};
    cam.yaw = 0.3;
    ViewFrustum const f = frustumOf(cam);
    CameraBasis const b = cameraBasis(cam);
    Vec3 const ahead = cam.position + b.forward * k_probe_depth_mm;
    Vec3 const behind = cam.position - b.forward * k_probe_depth_mm;
    EXPECT_FALSE(agentOutsideView(f, ahead));
    EXPECT_TRUE(agentOutsideView(f, behind));

    // Horizontal half field of view from the camera's own edge ray (pitch 0, so it is level).
    Ray const edge = screenRay(cam, k_w, k_h / 2.0, k_w, k_h);
    double const half_fov = std::acos(dot(edge.direction, b.forward));
    // Past the edge by an angle whose perpendicular offset at 30 m is half the reach.
    double const past = std::asin(0.5 * k_agent_draw_reach_mm / k_probe_depth_mm);
    auto at_bearing = [&](double angle) {
        return cam.position +
               (b.forward * std::cos(angle) + b.right * std::sin(angle)) * k_probe_depth_mm;
    };
    EXPECT_FALSE(agentOutsideView(f, at_bearing(half_fov + past)));
    EXPECT_TRUE(agentOutsideView(f, at_bearing(std::numbers::pi / 2.0)));
}

}  // namespace
}  // namespace unbound::render3d
