/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/view_cull.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace unbound::render3d {

namespace {

FrustumPlane makePlane(double a, double b, double c, double d) {
    double const length = std::sqrt(a * a + b * b + c * c);
    if (!(length > 0.0)) return FrustumPlane{Vec3{}, 1.0};
    return FrustumPlane{Vec3{a / length, b / length, c / length}, d / length};
}

double axisLength(Vec3 const& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

}  // namespace

BoundingSphere meshBoundingSphere(EntityMeshData const& mesh) {
    if (mesh.vertices.empty()) return BoundingSphere{};
    double const inf = std::numeric_limits<double>::infinity();
    Vec3 lo{inf, inf, inf};
    Vec3 hi{-inf, -inf, -inf};
    for (EntityVertex const& v : mesh.vertices) {
        double const x = v.position[0];
        double const y = v.position[1];
        double const z = v.position[2];
        lo = Vec3{std::min(lo.x, x), std::min(lo.y, y), std::min(lo.z, z)};
        hi = Vec3{std::max(hi.x, x), std::max(hi.y, y), std::max(hi.z, z)};
    }
    Vec3 const center{(lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5, (lo.z + hi.z) * 0.5};
    double farthest_sq = 0.0;
    for (EntityVertex const& v : mesh.vertices) {
        double const dx = v.position[0] - center.x;
        double const dy = v.position[1] - center.y;
        double const dz = v.position[2] - center.z;
        farthest_sq = std::max(farthest_sq, dx * dx + dy * dy + dz * dz);
    }
    return BoundingSphere{center, std::sqrt(farthest_sq)};
}

ViewFrustum viewFrustum(Mat4 const& view_proj) {
    auto row = [&](int i) {
        return Vec4{view_proj.at(i, 0), view_proj.at(i, 1), view_proj.at(i, 2), view_proj.at(i, 3)};
    };
    Vec4 const r0 = row(0);
    Vec4 const r1 = row(1);
    Vec4 const r2 = row(2);
    Vec4 const r3 = row(3);
    ViewFrustum frustum;
    frustum.planes = {
        makePlane(r3.x + r0.x, r3.y + r0.y, r3.z + r0.z, r3.w + r0.w),
        makePlane(r3.x - r0.x, r3.y - r0.y, r3.z - r0.z, r3.w - r0.w),
        makePlane(r3.x + r1.x, r3.y + r1.y, r3.z + r1.z, r3.w + r1.w),
        makePlane(r3.x - r1.x, r3.y - r1.y, r3.z - r1.z, r3.w - r1.w),
        makePlane(r3.x - r2.x, r3.y - r2.y, r3.z - r2.z, r3.w - r2.w),
        makePlane(r2.x, r2.y, r2.z, r2.w),
    };
    return frustum;
}

BoundingSphere placedSphere(BoundingSphere const& mesh_sphere, Vec3 const& origin_mm,
                            Vec3 const& right, Vec3 const& up, Vec3 const& forward) {
    Vec3 const& c = mesh_sphere.center_mm;
    Vec3 const center = origin_mm + right * c.x + up * c.y + forward * c.z;
    double const scale = std::max({axisLength(right), axisLength(up), axisLength(forward)});
    return BoundingSphere{center, mesh_sphere.radius_mm * scale};
}

bool sphereOutside(ViewFrustum const& frustum, Vec3 const& center_mm, double radius_mm) {
    double const radius = radius_mm < 0.0 ? 0.0 : radius_mm;
    for (FrustumPlane const& plane : frustum.planes) {
        double const distance = plane.normal.x * center_mm.x + plane.normal.y * center_mm.y +
                                plane.normal.z * center_mm.z + plane.offset;
        if (distance < -radius) return true;
    }
    return false;
}

BoundingSphere modelSphere(Mat4 const& model, double local_radius_mm, double radial_scale) {
    // A = model's upper 3x3 with its x and y columns times radial_scale; G = A^T A.
    std::array<std::array<double, 3>, 3> a{};
    for (int col = 0; col < 3; ++col) {
        double const scale = col < 2 ? radial_scale : 1.0;
        for (int row = 0; row < 3; ++row)
            a[static_cast<std::size_t>(col)][static_cast<std::size_t>(row)] =
                model.at(row, col) * scale;
    }
    auto const column_dot = [&](std::size_t i, std::size_t j) {
        return a[i][0] * a[j][0] + a[i][1] * a[j][1] + a[i][2] * a[j][2];
    };
    // The largest eigenvalue of G (the squared longest stretch of A) is at most its trace (the
    // squared Frobenius norm) and at most its largest absolute row sum (Gershgorin).
    double trace = 0.0;
    double max_row_sum = 0.0;
    for (std::size_t i = 0; i < 3; ++i) {
        double row_sum = 0.0;
        for (std::size_t j = 0; j < 3; ++j) row_sum += std::abs(column_dot(i, j));
        trace += column_dot(i, i);
        max_row_sum = std::max(max_row_sum, row_sum);
    }
    return {.center_mm = Vec3{model.at(0, 3), model.at(1, 3), model.at(2, 3)},
            .radius_mm = local_radius_mm * std::sqrt(std::min(trace, max_row_sum))};
}

}  // namespace unbound::render3d
