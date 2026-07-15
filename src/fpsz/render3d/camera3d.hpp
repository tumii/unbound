#pragma once

#include <array>

// Pure camera math for the 3D render path (docs/PLAN-3d-render.md, item 1b).
//
// This is a self-contained, dependency-free math kernel: no SDL, no ImGui, no
// mp-units, no I/O. It speaks the game's world convention in plain numbers so
// the terrain/pipeline items can build view/projection matrices, cast picking
// rays, and place screen-space overlays without pulling in the GPU backend.
//
// ---------------------------------------------------------------------------
// Conventions (the terrain and pipeline items depend on these EXACTLY):
//
// * Scalar type: double throughout. World distances are millimetres as plain
//   doubles (matching the render-layer "untyped" rule). The GPU upload step in
//   a later item narrows these matrices to float32 at that boundary; the math
//   here stays double so hand-checked tests and ray round-trips are exact.
//
// * World: right-handed, z-up. x/y are horizontal (the game plane), z is
//   height. This matches core/vec3.hpp world coordinates.
//
// * Camera orientation from (yaw, pitch):
//     forward = (cos(pitch)cos(yaw), cos(pitch)sin(yaw), sin(pitch))
//   yaw rotates about world +z (yaw=0 => forward +x, increasing yaw turns
//   toward +y). pitch tilts toward +z (pitch>0 looks up). The frame is the
//   gluLookAt frame with world-up (0,0,1): right = normalize(sin(yaw),
//   -cos(yaw), 0), up = right x forward. (Standing facing +x with head +z,
//   "right" is -y, as expected in a right-handed world.)
//
// * Matrix: `Mat4` is COLUMN-MAJOR storage (element (row,col) at
//   data[col*4 + row]) with the COLUMN-VECTOR convention: a point is
//   transformed as  v' = M * v  (v a Vec4 column). Compose right-to-left in
//   application order:  clip = projection * view * point. Column-major storage
//   is what Vulkan/SPIR-V expects, so a Mat4 uploads directly.
//
// * View space (gluLookAt): +x right, +y up, camera looks down -z. A point in
//   front of the camera has negative view-space z.
//
// * Projection: right-handed perspective with clip-space depth in [0, 1],
//   near plane -> z=0, far plane -> z=1.
//
// * NDC handedness / y-flip: there is NO y-flip anywhere in these matrices.
//   SDL_GPU normalizes NDC across backends to the D3D/Metal convention --
//   bottom-left (-1,-1), top-right (1,1), y UP -- and converts internally for
//   Vulkan ("you don't need to perform any coordinate flipping logic in your
//   shaders", SDL_gpu.h "Coordinate System"). So projectionMatrix emits y-up
//   NDC: a world point above the view centre has POSITIVE ndc y and lands in
//   the upper half of the frame. (A previous revision baked a Vulkan y-flip
//   here; on top of SDL_GPU's internal conversion that mirrored the image.)
//
// * Pixel convention (screenRay / worldToScreen): origin top-left, x to the
//   right, y downward; pixel (0,0) is the top-left corner, (w/2,h/2) the
//   centre. screenRay and worldToScreen are exact inverses of one another.
// ---------------------------------------------------------------------------

namespace fpsz::render3d {

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct Vec4 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double w = 0.0;
};

// Vec3 helpers (free functions; pure).
[[nodiscard]] constexpr Vec3 operator+(Vec3 const& a, Vec3 const& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
[[nodiscard]] constexpr Vec3 operator-(Vec3 const& a, Vec3 const& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
[[nodiscard]] constexpr Vec3 operator*(Vec3 const& v, double s) {
    return {v.x * s, v.y * s, v.z * s};
}
[[nodiscard]] constexpr Vec3 operator*(double s, Vec3 const& v) { return v * s; }
[[nodiscard]] constexpr double dot(Vec3 const& a, Vec3 const& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
[[nodiscard]] constexpr Vec3 cross(Vec3 const& a, Vec3 const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
[[nodiscard]] double length(Vec3 const& v);
// Unit vector along v; returns v unchanged if it is too short to normalize.
[[nodiscard]] Vec3 normalized(Vec3 const& v);

// Column-major (data[col*4 + row]), column-vector convention. See header note.
struct Mat4 {
    std::array<double, 16> data{};

    [[nodiscard]] double& at(int row, int col) { return data[col * 4 + row]; }
    [[nodiscard]] double at(int row, int col) const { return data[col * 4 + row]; }

    [[nodiscard]] static Mat4 identity();
};

// v' = M * v.
[[nodiscard]] Vec4 operator*(Mat4 const& m, Vec4 const& v);
// (a * b) applied to v equals a applied to (b applied to v).
[[nodiscard]] Mat4 operator*(Mat4 const& a, Mat4 const& b);

// Camera state. Pure data (position in world millimetres; angles in radians;
// planes in millimetres). Defaults are reasonable placeholders, not tuning.
struct Camera3D {
    Vec3 position{};              // world millimetres
    double yaw = 0.0;             // radians, about world +z
    double pitch = 0.0;           // radians, tilt toward +z
    double vertical_fov = 1.0;    // radians (~57 deg)
    double near_mm = 100.0;       // 0.1 m
    double far_mm = 1'000'000.0;  // 1 km
};

// Orthonormal camera basis in world space (all unit-length, right-handed:
// right x up = -forward, matching the gluLookAt view frame).
struct CameraBasis {
    Vec3 forward;
    Vec3 right;
    Vec3 up;
};
[[nodiscard]] CameraBasis cameraBasis(Camera3D const& camera);

// World -> view. Maps world points into the gluLookAt view frame (+x right,
// +y up, camera looks down -z).
[[nodiscard]] Mat4 viewMatrix(Camera3D const& camera);

// View -> clip. Right-handed perspective, depth [0,1], Vulkan y-flip baked in.
// `aspect` is viewport width / height.
[[nodiscard]] Mat4 projectionMatrix(Camera3D const& camera, double aspect);

struct Ray {
    Vec3 origin;     // world millimetres (the camera position)
    Vec3 direction;  // unit vector, world space
};

// World-space ray through pixel (px, py) of a viewport_w x viewport_h screen
// (top-left origin, y-down). The ray through the exact centre equals the
// camera forward direction.
[[nodiscard]] Ray screenRay(Camera3D const& camera, double px, double py, double viewport_w,
                            double viewport_h);

struct ScreenPoint {
    double x = 0.0;       // pixel, top-left origin, x right
    double y = 0.0;       // pixel, top-left origin, y down
    double depth = 0.0;   // view-space forward distance (mm); >0 in front
    bool behind = false;  // true if the point is at or behind the camera plane
};

// Project a world point to pixel coordinates (top-left origin, y-down). The
// inverse of screenRay: worldToScreen(camera, w, h, ray.origin + t*ray.dir)
// round-trips to (px, py) for any t > 0. When `behind` is true the pixel
// coordinates are meaningless (item 2c uses the flag to cull overlays).
[[nodiscard]] ScreenPoint worldToScreen(Camera3D const& camera, double viewport_w,
                                        double viewport_h, Vec3 const& world_point);

}  // namespace fpsz::render3d
