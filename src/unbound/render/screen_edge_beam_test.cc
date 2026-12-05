/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/screen_edge_beam.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/unbound/render/camera3d.hpp"

namespace unbound::render {
namespace {

using render3d::Camera3D;
using render3d::cross;
using render3d::dot;
using render3d::length;
using render3d::Vec3;
using render3d::worldToScreen;

struct Viewport {
    double w;
    double h;
};

constexpr Viewport k_viewports[] = {{1280.0, 720.0}, {1920.0, 1080.0}};

// A perspective camera at the origin looking down +x (screen right is world -y, screen up +z).
Camera3D forwardCamera() { return Camera3D{}; }

void expectUnchanged(Vec3 const& got, Vec3 const& start) {
    EXPECT_EQ(got.x, start.x);
    EXPECT_EQ(got.y, start.y);
    EXPECT_EQ(got.z, start.z);
}

double distanceToLine(Vec3 const& p, Vec3 const& a, Vec3 const& b) {
    Vec3 const d = b - a;
    return length(cross(p - a, d)) / length(d);
}

enum class Edge { k_left, k_right, k_top, k_bottom };

// The documented properties of a moved start: on the line, beyond the start as seen from the end,
// in front of the camera, projecting onto the named border.
void expectOnBorder(Vec3 const& start, Vec3 const& end, Viewport vp, Edge edge) {
    Camera3D const cam = forwardCamera();
    Vec3 const got = screenEdgeBeamStart(start, end, cam, vp.w, vp.h);
    EXPECT_LT(distanceToLine(got, start, end), 1.0);
    EXPECT_GE(dot(got - start, start - end), 0.0);
    auto const sp = worldToScreen(cam, vp.w, vp.h, got);
    ASSERT_FALSE(sp.behind);
    EXPECT_GE(sp.x, -0.5);
    EXPECT_LE(sp.x, vp.w + 0.5);
    EXPECT_GE(sp.y, -0.5);
    EXPECT_LE(sp.y, vp.h + 0.5);
    switch (edge) {
        case Edge::k_left:
            EXPECT_NEAR(sp.x, 0.0, 0.5);
            break;
        case Edge::k_right:
            EXPECT_NEAR(sp.x, vp.w, 0.5);
            break;
        case Edge::k_top:
            EXPECT_NEAR(sp.y, 0.0, 0.5);
            break;
        case Edge::k_bottom:
            EXPECT_NEAR(sp.y, vp.h, 0.5);
            break;
    }
}

TEST(ScreenEdgeBeamStartTest, LowerLeftStartMovesOntoLeftOrBottomBorder) {
    Vec3 const start{5000.0, 1000.0, -1000.0};
    Vec3 const end{100000.0, 0.0, 0.0};
    Camera3D const cam = forwardCamera();
    for (auto const vp : k_viewports) {
        auto const s = worldToScreen(cam, vp.w, vp.h, start);
        ASSERT_LT(s.x, vp.w / 2.0);  // the fixture start is in the lower-left quadrant
        ASSERT_GT(s.y, vp.h / 2.0);
        Vec3 const got = screenEdgeBeamStart(start, end, cam, vp.w, vp.h);
        EXPECT_LT(distanceToLine(got, start, end), 1.0);
        EXPECT_GE(dot(got - start, start - end), 0.0);
        EXPECT_GT(length(got - start), 1.0);
        auto const sp = worldToScreen(cam, vp.w, vp.h, got);
        ASSERT_FALSE(sp.behind);
        bool const on_left = std::abs(sp.x) <= 0.5;
        bool const on_bottom = std::abs(sp.y - vp.h) <= 0.5;
        EXPECT_TRUE(on_left || on_bottom) << "projected at " << sp.x << ", " << sp.y;
    }
}

TEST(ScreenEdgeBeamStartTest, EachBorderIsHitByAStartTowardIt) {
    for (auto const vp : k_viewports) {
        expectOnBorder({5000.0, 500.0, 0.0}, {50000.0, -500.0, 0.0}, vp, Edge::k_left);
        expectOnBorder({5000.0, -500.0, 0.0}, {50000.0, 500.0, 0.0}, vp, Edge::k_right);
        expectOnBorder({5000.0, 0.0, 500.0}, {50000.0, 0.0, -500.0}, vp, Edge::k_top);
        expectOnBorder({5000.0, 0.0, -500.0}, {50000.0, 0.0, 500.0}, vp, Edge::k_bottom);
    }
}

TEST(ScreenEdgeBeamStartTest, StartAlreadyOffScreenIsUnchanged) {
    Camera3D const cam = forwardCamera();
    Vec3 const start{5000.0, 20000.0, 0.0};
    Vec3 const end{50000.0, 0.0, 0.0};
    for (auto const vp : k_viewports) {
        ASSERT_LT(worldToScreen(cam, vp.w, vp.h, start).x, 0.0);
        expectUnchanged(screenEdgeBeamStart(start, end, cam, vp.w, vp.h), start);
    }
}

TEST(ScreenEdgeBeamStartTest, StartBehindCameraIsUnchanged) {
    Camera3D const cam = forwardCamera();
    Vec3 const start{-1000.0, 100.0, -100.0};
    Vec3 const end{50000.0, 0.0, 0.0};
    for (auto const vp : k_viewports) {
        expectUnchanged(screenEdgeBeamStart(start, end, cam, vp.w, vp.h), start);
    }
}

TEST(ScreenEdgeBeamStartTest, EndBehindCameraIsUnchanged) {
    Camera3D const cam = forwardCamera();
    Vec3 const start{5000.0, 300.0, -300.0};
    Vec3 const end{-5000.0, 100.0, 0.0};
    for (auto const vp : k_viewports) {
        expectUnchanged(screenEdgeBeamStart(start, end, cam, vp.w, vp.h), start);
    }
}

TEST(ScreenEdgeBeamStartTest, StartEqualToEndIsUnchanged) {
    Camera3D const cam = forwardCamera();
    Vec3 const start{5000.0, 300.0, -300.0};
    for (auto const vp : k_viewports) {
        expectUnchanged(screenEdgeBeamStart(start, start, cam, vp.w, vp.h), start);
    }
}

TEST(ScreenEdgeBeamStartTest, LinePointingStraightAtCameraIsUnchanged) {
    Camera3D const cam = forwardCamera();
    Vec3 const start{5000.0, 1000.0, -500.0};
    Vec3 const end = start * 4.0;  // on the same ray from the camera: the same pixel
    for (auto const vp : k_viewports) {
        expectUnchanged(screenEdgeBeamStart(start, end, cam, vp.w, vp.h), start);
    }
}

}  // namespace
}  // namespace unbound::render
