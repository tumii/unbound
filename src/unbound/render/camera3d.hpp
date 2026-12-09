/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

// Pure camera math for the 3D render path.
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
//   height. This matches common/vec3.hpp world coordinates.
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
// * Projection: right-handed perspective with reversed clip-space depth in
//   [0, 1]: near plane -> z=1, far plane -> z=0 (depth_convention.hpp compares
//   GREATER and clears to 0).
//
// * NDC handedness / y-flip: there is NO y-flip anywhere in these matrices.
//   SDL_GPU normalizes NDC across backends to the D3D/Metal convention --
//   bottom-left (-1,-1), top-right (1,1), y UP -- and converts internally for
//   Vulkan ("you don't need to perform any coordinate flipping logic in your
//   shaders", SDL_gpu.h "Coordinate System"). So projectionMatrix emits y-up
//   NDC: a world point above the view centre has POSITIVE ndc y and lands in
//   the upper half of the frame. Baking a Vulkan y-flip in here would double
//   up with SDL_GPU's internal per-backend conversion and mirror the image.
//
// * Pixel convention (screenRay / worldToScreen): origin top-left, x to the
//   right, y downward; pixel (0,0) is the top-left corner, (w/2,h/2) the
//   centre. screenRay and worldToScreen are exact inverses of one another.
//
// * Orthographic mode (Camera3D::orthographic, map-select only): the SAME
//   depth range, NDC handedness and no-y-flip rule apply -- only the x/y
//   mapping loses its 1/depth term (parallel rays, constant screen-space
//   scale regardless of distance from the camera).
// ---------------------------------------------------------------------------

namespace unbound::render3d {

/// \brief A world-space 3D point or displacement in millimetres (untyped, see header note).
/// \todo ISSUE 26-09-03-08 Render include and BUILD dep hygiene after the header extraction
struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

/// \brief A homogeneous 4-vector, the operand/result type of `Mat4` multiplication.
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
/// \brief Euclidean length of `v`.
[[nodiscard]] double length(Vec3 const& v);
/// \brief Unit vector along `v`; returns `v` unchanged if it is too short to normalize.
[[nodiscard]] Vec3 normalized(Vec3 const& v);

/// \brief A 4x4 matrix, column-major (`data[col*4 + row]`), column-vector convention. See header
///   note.
struct Mat4 {
    std::array<double, 16> data{};

    [[nodiscard]] double& at(int row, int col) { return data[col * 4 + row]; }
    [[nodiscard]] double at(int row, int col) const { return data[col * 4 + row]; }

    /// \brief The 4x4 identity matrix.
    [[nodiscard]] static Mat4 identity();
};

/// \brief Transforms `v` by `m`: `v' = M * v`.
[[nodiscard]] Vec4 operator*(Mat4 const& m, Vec4 const& v);
/// \brief Composes two matrices such that `a * b` applied to a vector equals `a` applied to the
///   result of `b` applied to that vector.
[[nodiscard]] Mat4 operator*(Mat4 const& a, Mat4 const& b);

// Model-matrix builders for the entity draw pass (EntityRenderer). Column-vector
// convention like everything above: translation(t) maps p to p + t (the
// offset lives in the fourth column); uniformScale(s) maps p to s * p.
// Compose right-to-left: translation(t) * uniformScale(s) scales about the
// origin first, then translates. Deliberately uniform-scale only -- the
// entity shaders rotate normals with the model's upper 3x3, which is valid
// for rigid + uniform-scale transforms but NOT for non-uniform scale (that
// would need the inverse-transpose; see shaders/entity.vert).

/// \brief The matrix mapping a point `p` to `p + t`.
[[nodiscard]] Mat4 translation(Vec3 const& t);
/// \brief The matrix mapping a point `p` to `s * p`.
[[nodiscard]] Mat4 uniformScale(double s);

/// \brief Camera state: pure data (position in world millimetres; angles in radians; planes in
///   millimetres). Defaults are reasonable placeholders, not tuning.
/// \detail `orthographic` switches projectionMatrix/screenRay/worldToScreen from the perspective
///   path to a parallel-projection one (used by the map-select camera only -- every gameplay
///   camera stays perspective). `vertical_fov` is ignored when orthographic; `ortho_half_height_mm`
///   takes its place as the half-height of the view volume in world mm (half-width = that *
///   aspect, mirroring how tan(fov/2) doubles as the horizontal half-angle below).
struct Camera3D {
    Vec3 position{};     // world millimetres
    double yaw = 0.0;    // radians, about world +z
    double pitch = 0.0;  // radians, tilt toward +z
    /// Radians about the view forward, positive tilts the view's up toward its right.
    double roll = 0.0;
    double vertical_fov = 1.0;             // radians (~57 deg); perspective only
    double near_mm = 100.0;                // 0.1 m
    double far_mm = 1'000'000.0;           // 1 km
    bool orthographic = false;             // true => parallel projection (map-select)
    double ortho_half_height_mm = 1000.0;  // view-volume half-height; orthographic only
};

/// \brief Orthonormal camera basis in world space (all unit-length, right-handed: right x up =
///   -forward, matching the gluLookAt view frame).
struct CameraBasis {
    Vec3 forward;
    Vec3 right;
    Vec3 up;
};
/// \brief `camera`'s forward/right/up basis vectors, derived from its yaw, pitch and roll.
/// \detail `forward` from yaw and pitch, as before. With `r0`, `u0` the roll-free right and up,
///   `right = r0 cos(roll) - u0 sin(roll)` and `up = u0 cos(roll) + r0 sin(roll)`. Still
///   orthonormal and right-handed (`right x up = -forward`). `roll == 0` gives exactly the
///   roll-free basis. `viewMatrix`, `screenRay` and `worldToScreen` follow through it; the centre
///   ray (`screenRay` at the viewport centre) does not depend on `roll`.
[[nodiscard]] CameraBasis cameraBasis(Camera3D const& camera);

/// \brief World -> view matrix. Maps world points into the gluLookAt view frame (+x right, +y up,
///   camera looks down -z).
[[nodiscard]] Mat4 viewMatrix(Camera3D const& camera);

/// \brief View -> clip matrix. Right-handed, y-up NDC (no flip -- SDL_GPU converts per backend;
///   see the header note), REVERSED depth: a view point on the near plane (`z_v = -near_mm`) maps
///   to depth 1, one on the far plane (`z_v = -far_mm`) to depth 0, monotonically decreasing in
///   between (perspective: `n·(f + z_v)/((f - n)·(-z_v))` after the divide; orthographic:
///   linear). Points nearer than near get depth above 1, points beyond far below 0.
/// \pre `0 < near_mm < far_mm`; `aspect > 0`; perspective: `0 < vertical_fov < pi`.
/// \detail `aspect` is viewport width / height. When `camera.orthographic` is set, emits a
///   parallel (non-perspective, w stays 1) projection instead -- same depth range and NDC
///   handedness, sized by `ortho_half_height_mm` rather than the FOV.
[[nodiscard]] Mat4 projectionMatrix(Camera3D const& camera, double aspect);

/// \brief A world-space ray: `origin` plus a unit `direction`.
struct Ray {
    Vec3 origin;     // world millimetres (the camera position)
    Vec3 direction;  // unit vector, world space
};

/// \brief Result of intersecting a ray with the (vertical) slice plane.
/// \detail When `hit` is false the intersection is undefined -- either the ray runs parallel to
///   the plane (no unique point) or the only intersection lies at/behind the ray origin. Callers
///   keep their previous aim point in that case.
struct PlaneHit {
    Vec3 point;        // world millimetres, meaningful only when hit == true
    bool hit = false;  // false => parallel to the plane, or hit behind origin
};

/// \brief Intersects `ray` with the vertical plane through `plane_origin` spanned by
///   `plane_direction` (a horizontal unit vector) and world +z -- i.e. the slice plane the ego is
///   constrained to.
/// \detail This is the 3D aiming counterpart to the 2D renderer's screenToWorld: a picking ray
///   from the chase camera resolves to the same world point on the slice plane the mouse cursor
///   sits over. Rejects parallel rays and intersections at/behind the origin (returns
///   `hit == false`).
[[nodiscard]] PlaneHit intersectRayWithVerticalPlane(Ray const& ray, Vec3 const& plane_origin,
                                                     Vec3 const& plane_direction);

/// \brief World-space ray through pixel `(px, py)` of a `viewport_w` x `viewport_h` screen
///   (top-left origin, y-down). The ray through the exact centre equals the camera forward
///   direction.
/// \detail When `camera.orthographic` is set, every pixel's ray shares that same direction
///   (parallel projection) and only the origin varies across the image plane, offset from
///   `camera.position` by the pixel's (right, up) offset scaled by `ortho_half_height_mm`.
[[nodiscard]] Ray screenRay(Camera3D const& camera, double px, double py, double viewport_w,
                            double viewport_h);

/// \brief A projected pixel coordinate plus depth/behind-camera classification, the result type
///   of `worldToScreen`.
struct ScreenPoint {
    double x = 0.0;       // pixel, top-left origin, x right
    double y = 0.0;       // pixel, top-left origin, y down
    double depth = 0.0;   // view-space forward distance (mm); >0 in front
    bool behind = false;  // true if the point is at or behind the camera plane
};

/// \brief Projects a world point to pixel coordinates (top-left origin, y-down). The inverse of
///   screenRay: `worldToScreen(camera, w, h, ray.origin + t*ray.dir)` round-trips to `(px, py)`
///   for any `t > 0` (perspective) or any world point on the ray (orthographic -- screenRay's rays
///   are parallel, so every point along one shares its `(px, py)`).
/// \detail When `behind` is true the pixel coordinates are meaningless (callers use the flag to
///   cull overlays).
[[nodiscard]] ScreenPoint worldToScreen(Camera3D const& camera, double viewport_w,
                                        double viewport_h, Vec3 const& world_point);

}  // namespace unbound::render3d
