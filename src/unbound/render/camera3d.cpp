/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/camera3d.hpp"

#include <cmath>

namespace unbound::render3d {

double length(Vec3 const& v) { return std::sqrt(dot(v, v)); }

Vec3 normalized(Vec3 const& v) {
    double const len = length(v);
    constexpr double k_min_length = 1e-12;
    if (len < k_min_length) {
        return v;
    }
    return v * (1.0 / len);
}

Mat4 Mat4::identity() {
    Mat4 m{};
    m.at(0, 0) = 1.0;
    m.at(1, 1) = 1.0;
    m.at(2, 2) = 1.0;
    m.at(3, 3) = 1.0;
    return m;
}

Vec4 operator*(Mat4 const& m, Vec4 const& v) {
    return {
        m.at(0, 0) * v.x + m.at(0, 1) * v.y + m.at(0, 2) * v.z + m.at(0, 3) * v.w,
        m.at(1, 0) * v.x + m.at(1, 1) * v.y + m.at(1, 2) * v.z + m.at(1, 3) * v.w,
        m.at(2, 0) * v.x + m.at(2, 1) * v.y + m.at(2, 2) * v.z + m.at(2, 3) * v.w,
        m.at(3, 0) * v.x + m.at(3, 1) * v.y + m.at(3, 2) * v.z + m.at(3, 3) * v.w,
    };
}

Mat4 operator*(Mat4 const& a, Mat4 const& b) {
    Mat4 r{};
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                sum += a.at(row, k) * b.at(k, col);
            }
            r.at(row, col) = sum;
        }
    }
    return r;
}

Mat4 translation(Vec3 const& t) {
    Mat4 m = Mat4::identity();
    m.at(0, 3) = t.x;
    m.at(1, 3) = t.y;
    m.at(2, 3) = t.z;
    return m;
}

Mat4 uniformScale(double s) {
    Mat4 m{};  // all zeros
    m.at(0, 0) = s;
    m.at(1, 1) = s;
    m.at(2, 2) = s;
    m.at(3, 3) = 1.0;
    return m;
}

CameraBasis cameraBasis(Camera3D const& camera) {
    double const cp = std::cos(camera.pitch);
    double const sp = std::sin(camera.pitch);
    double const cy = std::cos(camera.yaw);
    double const sy = std::sin(camera.yaw);

    Vec3 const forward = normalized({cp * cy, cp * sy, sp});
    // right = normalize(forward x world_up), which reduces to (sin y, -cos y, 0)
    // -- well defined even when looking straight up/down (cos(pitch) == 0).
    Vec3 const right = normalized({sy, -cy, 0.0});
    Vec3 const up = cross(right, forward);  // gluLookAt u = s x f
    if (camera.roll == 0.0) return {forward, right, up};
    double const cr = std::cos(camera.roll);
    double const sr = std::sin(camera.roll);
    return {forward, right * cr - up * sr, up * cr + right * sr};
}

Mat4 viewMatrix(Camera3D const& camera) {
    CameraBasis const b = cameraBasis(camera);
    Vec3 const eye = camera.position;

    Mat4 m = Mat4::identity();
    // Rows are the view basis; translation column is -basis . eye.
    m.at(0, 0) = b.right.x;
    m.at(0, 1) = b.right.y;
    m.at(0, 2) = b.right.z;
    m.at(0, 3) = -dot(b.right, eye);

    m.at(1, 0) = b.up.x;
    m.at(1, 1) = b.up.y;
    m.at(1, 2) = b.up.z;
    m.at(1, 3) = -dot(b.up, eye);

    m.at(2, 0) = -b.forward.x;
    m.at(2, 1) = -b.forward.y;
    m.at(2, 2) = -b.forward.z;
    m.at(2, 3) = dot(b.forward, eye);

    return m;
}

Mat4 projectionMatrix(Camera3D const& camera, double aspect) {
    double const n = camera.near_mm;
    double const f = camera.far_mm;

    Mat4 m{};  // all zeros
    if (camera.orthographic) {
        // Parallel projection: w stays 1 (row 3 is untouched identity), so
        // there is no perspective divide -- x/y scale by the fixed view-volume
        // half-extents instead of by depth. Depth still maps view z in
        // [-n, -f] to clip z in [1, 0] (reversed), matching the perspective path below.
        double const half_h = camera.ortho_half_height_mm;
        double const half_w = half_h * aspect;
        m.at(0, 0) = 1.0 / half_w;
        m.at(1, 1) = 1.0 / half_h;  // no y-flip; see header note
        m.at(2, 2) = 1.0 / (f - n);
        m.at(2, 3) = f / (f - n);
        m.at(3, 3) = 1.0;
        return m;
    }

    double const tan_half = std::tan(camera.vertical_fov * 0.5);
    m.at(0, 0) = 1.0 / (aspect * tan_half);
    // No y-flip: SDL_GPU NDC is y-up on every backend (it converts for Vulkan
    // internally -- see SDL_gpu.h "Coordinate System" and the header comment).
    m.at(1, 1) = 1.0 / tan_half;
    m.at(2, 2) = n / (f - n);
    m.at(2, 3) = (f * n) / (f - n);
    m.at(3, 2) = -1.0;
    return m;
}

Ray screenRay(Camera3D const& camera, double px, double py, double viewport_w, double viewport_h) {
    CameraBasis const b = cameraBasis(camera);
    double const aspect = viewport_w / viewport_h;

    // Normalized screen coords: sx in [-1,1] (+1 right), sy in [-1,1] (+1 top;
    // py is measured downward, hence the flip).
    double const sx = (2.0 * px / viewport_w) - 1.0;
    double const sy = 1.0 - (2.0 * py / viewport_h);

    if (camera.orthographic) {
        // Parallel rays: every pixel looks straight along forward; only the
        // origin walks across the image plane (right/up scaled by the
        // view-volume half-extents).
        double const half_h = camera.ortho_half_height_mm;
        double const half_w = half_h * aspect;
        Vec3 const origin = camera.position + (b.right * (sx * half_w)) + (b.up * (sy * half_h));
        return {origin, b.forward};
    }

    double const tan_half_v = std::tan(camera.vertical_fov * 0.5);
    double const tan_half_h = tan_half_v * aspect;
    Vec3 const dir =
        normalized((b.right * (sx * tan_half_h)) + (b.up * (sy * tan_half_v)) + b.forward);
    return {camera.position, dir};
}

PlaneHit intersectRayWithVerticalPlane(Ray const& ray, Vec3 const& plane_origin,
                                       Vec3 const& plane_direction) {
    // Plane normal: horizontal, perpendicular to the (horizontal) span
    // direction. cross(dir, +z) = (dir.y, -dir.x, 0) for a horizontal dir.
    constexpr Vec3 k_world_up{0.0, 0.0, 1.0};
    Vec3 const normal = normalized(cross(plane_direction, k_world_up));

    double const denom = dot(normal, ray.direction);
    constexpr double k_parallel_eps = 1e-9;
    if (std::abs(denom) < k_parallel_eps) {
        return {};  // ray parallel to the plane -- no unique intersection
    }
    double const t = dot(normal, plane_origin - ray.origin) / denom;
    if (t <= 0.0) {
        return {};  // intersection at or behind the ray origin
    }
    return {ray.origin + ray.direction * t, true};
}

ScreenPoint worldToScreen(Camera3D const& camera, double viewport_w, double viewport_h,
                          Vec3 const& world_point) {
    CameraBasis const b = cameraBasis(camera);
    double const aspect = viewport_w / viewport_h;

    Vec3 const d = world_point - camera.position;
    double const depth = dot(b.forward, d);  // view-space forward distance
    double const vx = dot(b.right, d);
    double const vy = dot(b.up, d);

    ScreenPoint out{};
    out.depth = depth;
    constexpr double k_min_depth = 1e-9;
    if (depth <= k_min_depth) {
        out.behind = true;
        return out;
    }

    // OpenGL-style NDC (y-up); the pixel mapping applies the y-down flip.
    double ndc_x;
    double ndc_y;
    if (camera.orthographic) {
        // No 1/depth term: parallel projection keeps screen-space scale
        // constant regardless of distance from the camera.
        double const half_h = camera.ortho_half_height_mm;
        double const half_w = half_h * aspect;
        ndc_x = vx / half_w;
        ndc_y = vy / half_h;
    } else {
        double const tan_half_v = std::tan(camera.vertical_fov * 0.5);
        double const tan_half_h = tan_half_v * aspect;
        ndc_x = vx / (tan_half_h * depth);
        ndc_y = vy / (tan_half_v * depth);
    }
    out.x = (ndc_x + 1.0) * 0.5 * viewport_w;
    out.y = (1.0 - ndc_y) * 0.5 * viewport_h;
    return out;
}

}  // namespace unbound::render3d
