#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Where each of a suit's thruster pods points and whether it fires for a wanted exhaust, and the
// rest-pose check that a pod's flame axis stays out of the suit: the drawn-only rule over the
// thruster table in //unbound/modelling:suit (`suitThrusters`, PLAN-thruster-pods). Pure; never
// read by the simulation.
namespace unbound {

/// \brief A main's out-and-down limit: its exhaust leans out at most to this angle below the
///   horizontal (engineering: a lower inner main's flame passes under the lower outer main).
inline constexpr DegreeI32 k_main_min_down_tilt = 45 * deg;
/// \brief A shin pod's exhaust leans back from straight down by at least this angle
///   (engineering: the flame clears the heel).
inline constexpr DegreeI32 k_boot_shin_back_tilt = 20 * deg;
/// \brief A pod fires only when its aimed exhaust and the wanted exhaust have at least this
///   cosine (engineering: about 75 degrees).
inline constexpr double k_thruster_min_fire_cos = 0.25;
/// \brief A drawn flame's radius at its pod's outlet as a share of the pod's ball radius: the
///   radius of the pod's glowing outlet disc (render/suit_mesh.hpp `thrusterPodOutlet`, the bell
///   of 0.7 radius times the nozzle floor's 3/4), so the flame leaves the bell no wider than its
///   mouth and stays narrower than the ball (review round 2, PLAN-thruster-pods).
inline constexpr double k_thruster_flame_outlet_radius_share = 0.525;

/// \brief The radius (mm) of the flame of a pod of ball radius `pod_radius`, drawn as a cone of
///   length `length` (mm) from its outlet, at `along` (mm) past the outlet: `0.525 * pod_radius *
///   (1 - along / length)` (`k_thruster_flame_outlet_radius_share`), clamped to `[0, 0.525 *
///   pod_radius]`; `0.525 * pod_radius` for every `along` when `length <= 0`. So the flame is
///   widest at the outlet, exactly as wide as the outlet disc, and narrows linearly to its apex.
///   Pure.
[[nodiscard]] inline double thrusterFlameRadiusMm(MilliMeterI32 pod_radius, double along,
                                                  double length) {
    double const outlet = k_thruster_flame_outlet_radius_share *
                          static_cast<double>(pod_radius.numerical_value_in(mm));
    if (length <= 0.0) return outlet;
    return outlet * std::clamp(1.0 - (along / length), 0.0, 1.0);
}

/// \brief Where a pod points and whether it fires. `exhaust` is unit, in the carrying bone's
///   axes `(x, y, z) = (right, forward, up)` (as `boneDirection`).
struct ThrusterAim {
    Vec3<double> exhaust;
    bool fires;
};

namespace detail {

/// \brief `angle` in radians.
[[nodiscard]] inline double thrusterAngleRad(DegreeI32 angle) {
    return static_cast<double>(angle.numerical_value_in(deg)) * std::numbers::pi / 180.0;
}

/// \brief `+1` for `k_right`, `-1` for `k_left`.
[[nodiscard]] constexpr double thrusterSideSign(ThrusterSide side) {
    return side == ThrusterSide::k_left ? -1.0 : 1.0;
}

/// \brief A 2-vector of a wedge projection.
struct WedgeVector {
    double a;
    double b;
};

/// \brief `p` projected onto the wedge between the unit rays `first` and `second` (less than half
///   a turn apart): `p` itself when it lies in the wedge (on either boundary ray included, and the
///   zero vector), otherwise `max(0, dot(p, r)) * r` for the boundary ray `r` with the larger
///   `dot(p, r)` (`first` on a tie).
[[nodiscard]] inline WedgeVector projectOntoWedge(WedgeVector p, WedgeVector first,
                                                  WedgeVector second) {
    auto const cross = [](WedgeVector u, WedgeVector v) { return (u.a * v.b) - (u.b * v.a); };
    double const turn = cross(first, second) < 0.0 ? -1.0 : 1.0;
    if (turn * cross(first, p) >= 0.0 && turn * cross(p, second) >= 0.0) return p;
    double const along_first = (p.a * first.a) + (p.b * first.b);
    double const along_second = (p.a * second.a) + (p.b * second.b);
    WedgeVector const ray = along_second > along_first ? second : first;
    double const along = std::max(0.0, std::max(along_first, along_second));
    return {ray.a * along, ray.b * along};
}

/// \brief How far (mm) `p` (body frame, `(right, forward, up)`) lies outside `part`'s solid;
///   negative inside. The box is axis-aligned about `a`; with `taper_bottom_half_right > 0` its
///   `right` half width at `p`'s height is the linear taper from `taper_bottom_half_right` at the
///   bottom face to `half_extents.right` at the top face, clamped to that range.
[[nodiscard]] inline double thrusterOutsideOf(BodyPart const& part, Vec3<double> const& p) {
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    auto const point_of = [&](FrameOffsetMm const& o) {
        return Vec3<double>{mm_of(o.right), mm_of(o.forward), mm_of(o.up)};
    };
    Vec3<double> const a = point_of(part.a);
    double const radius = mm_of(part.radius);
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return magnitude(p - a) - radius;
        case BodyPartShape::k_capsule:
        case BodyPartShape::k_cylinder: {
            Vec3<double> const segment = point_of(part.b) - a;
            double const length_sq = dot(segment, segment);
            double const along = length_sq > 0.0 ? dot(p - a, segment) / length_sq : 0.0;
            if (part.shape == BodyPartShape::k_capsule) {
                return magnitude(p - (a + (segment * std::clamp(along, 0.0, 1.0)))) - radius;
            }
            double const length = std::sqrt(length_sq);
            double const radial = magnitude(p - (a + (segment * along)));
            return std::max({radial - radius, -along * length, (along - 1.0) * length});
        }
        case BodyPartShape::k_box: {
            Vec3<double> const half = point_of(part.half_extents);
            Vec3<double> const d = p - a;
            double half_width = half.x;
            double const bottom = mm_of(part.taper_bottom_half_right);
            if (bottom > 0.0) {
                double const above = std::clamp((d.z + half.z) / (2.0 * half.z), 0.0, 1.0);
                half_width = bottom + ((half.x - bottom) * above);
            }
            return std::max(
                {std::fabs(d.x) - half_width, std::fabs(d.y) - half.y, std::fabs(d.z) - half.z});
        }
    }
    return 0.0;
}

/// \brief How deep (mm) a sample point must lie inside a solid to count as crossing it.
inline constexpr double k_exhaust_clearance_tolerance_mm = 1.0;
/// \brief The step (mm) between `exhaustClearsBody`'s sample points.
inline constexpr double k_exhaust_sample_step_mm = 10.0;

}  // namespace detail

/// \brief The direction a pod of `role` on `side` points while it does not fire, in its bone's
///   axes, with `σ = -1` for `k_left` and `+1` for `k_right`: `k_main` and `k_boot_ankle`
///   `(0, 0, -1)`; `k_shoulder` and `k_shoulder_flank` `(σ, 0, 0)`; `k_shoulder_top`
///   `(0, 0, 1)`; `k_boot_shin` `(0, -sin γ, -cos γ)` with `γ = k_boot_shin_back_tilt`. Unit;
///   always inside the role's allowed set (`thrusterAim` of it returns it and fires).
[[nodiscard]] inline Vec3<double> thrusterIdleAxis(ThrusterRole role, ThrusterSide side) {
    double const sigma = detail::thrusterSideSign(side);
    switch (role) {
        case ThrusterRole::k_main:
        case ThrusterRole::k_boot_ankle:
            return {0.0, 0.0, -1.0};
        case ThrusterRole::k_shoulder:
        case ThrusterRole::k_shoulder_flank:
            return {sigma, 0.0, 0.0};
        case ThrusterRole::k_shoulder_top:
            return {0.0, 0.0, 1.0};
        case ThrusterRole::k_boot_shin: {
            double const gamma = detail::thrusterAngleRad(k_boot_shin_back_tilt);
            return {0.0, -std::sin(gamma), -std::cos(gamma)};
        }
    }
    return {0.0, 0.0, -1.0};
}

/// \brief The aim of a pod of `role` on `side` for the wanted exhaust `wanted` (the negated
///   thrust direction), both in the carrying bone's axes.
/// \pre `wanted` unit. A non-unit or zero `wanted` gives an unspecified result.
/// \detail With `σ` as `thrusterIdleAxis`, `o = σ wanted.x`, `f = wanted.y`, `u = wanted.z`:
///   - `k_main`: `f' = min(f, 0)`; `(o, u)` projected onto the wedge between `(0, -1)` and
///     `(cos δ, -sin δ)`, `δ = k_main_min_down_tilt`.
///   - `k_shoulder`: `o' = max(o, 0)`; `u' = 0` when `f > 0 && u < 0`, else `u`; `f' = f`.
///   - `k_shoulder_top`: `o' = max(o, 0)`, `u' = max(u, 0)`, `f' = f`.
///   - `k_shoulder_flank`: `o' = max(o, 0)`, `f' = min(f, 0)`, `u' = u`.
///   - `k_boot_shin`: `o' = max(o, 0)`; `(f, u)` projected onto the wedge between `(-1, 0)` and
///     `(-sin γ, -cos γ)`.
///   - `k_boot_ankle`: `o' = max(o, 0)`, `u' = min(u, 0)`, `f' = f`.
///   A wedge projection leaves a 2-vector inside the wedge (its boundary rays and the zero vector
///   included) unchanged and otherwise maps it to `max(0, dot(p, b)) * b` for the boundary ray
///   `b` with the larger `dot(p, b)`. With `a' = (σ o', f', u')`: if `|a'| < 1e-9` the result is
///   `{thrusterIdleAxis(role, side), false}`; otherwise `e = a' / |a'|` and the result is `{e,
///   true}` when `dot(e, wanted) >= k_thruster_min_fire_cos`, else `{thrusterIdleAxis(role,
///   side), false}`. So a `wanted` inside the role's set returns itself and fires. Mirror
///   symmetry: the result for `k_left` and `wanted` is the result for `k_right` and `wanted` with
///   `x` negated, its `exhaust` with `x` negated. Pure.
[[nodiscard]] inline ThrusterAim thrusterAim(ThrusterRole role, ThrusterSide side,
                                             Vec3<double> const& wanted) {
    double const sigma = detail::thrusterSideSign(side);
    double out = sigma * wanted.x;
    double forward = wanted.y;
    double up = wanted.z;
    switch (role) {
        case ThrusterRole::k_main: {
            double const delta = detail::thrusterAngleRad(k_main_min_down_tilt);
            forward = std::min(forward, 0.0);
            detail::WedgeVector const projected = detail::projectOntoWedge(
                {out, up}, {0.0, -1.0}, {std::cos(delta), -std::sin(delta)});
            out = projected.a;
            up = projected.b;
            break;
        }
        case ThrusterRole::k_shoulder:
            out = std::max(out, 0.0);
            if (forward > 0.0 && up < 0.0) up = 0.0;
            break;
        case ThrusterRole::k_shoulder_top:
            out = std::max(out, 0.0);
            up = std::max(up, 0.0);
            break;
        case ThrusterRole::k_shoulder_flank:
            out = std::max(out, 0.0);
            forward = std::min(forward, 0.0);
            break;
        case ThrusterRole::k_boot_shin: {
            double const gamma = detail::thrusterAngleRad(k_boot_shin_back_tilt);
            out = std::max(out, 0.0);
            detail::WedgeVector const projected = detail::projectOntoWedge(
                {forward, up}, {-1.0, 0.0}, {-std::sin(gamma), -std::cos(gamma)});
            forward = projected.a;
            up = projected.b;
            break;
        }
        case ThrusterRole::k_boot_ankle:
            out = std::max(out, 0.0);
            up = std::min(up, 0.0);
            break;
    }
    Vec3<double> const clamped{sigma * out, forward, up};
    double const length = magnitude(clamped);
    ThrusterAim const idle{.exhaust = thrusterIdleAxis(role, side), .fires = false};
    if (length < 1e-9) return idle;
    Vec3<double> const exhaust = clamped / length;
    if (dot(exhaust, wanted) >= k_thruster_min_fire_cos) return {.exhaust = exhaust, .fires = true};
    return idle;
}

/// \brief Whether pod `index` of `suitThrusters(suit)`, exhausting along `exhaust` (body frame,
///   rest pose), keeps its flame axis out of the suit: false iff a sample point `c + exhaust *
///   (radius + 10 mm * k)`, `k = 0, 1, …` while `10 mm * k <= length` (`c`, `radius` the pod's),
///   lies more than 1 mm inside a part of `suitBody(suit)` or inside another pod's sphere by
///   more than 1 mm.
/// \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit; `length >= 0`.
/// \detail `exhaust`'s `(x, y, z)` are the body frame's `(right, forward, up)`: at rest every
///   bone's axes are the body frame's. A sphere part by its centre `a` and radius; a capsule by
///   the segment `a`–`b` grown by the radius; a cylinder by the segment's slab and the radius; a
///   box by `a` and `half_extents` (axis-aligned in the body frame), its `right` half width at
///   height `up` replaced, when `taper_bottom_half_right > 0`, by the linear taper
///   `backpackHalfRightAt` describes (from `taper_bottom_half_right` at the bottom face to
///   `half_extents.right` at the top face, clamped), evaluated without integer truncation. The
///   pod's own sphere is not tested. Pure.
[[nodiscard]] inline bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                            Vec3<double> const& exhaust, MilliMeterF64 length) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    auto const center_of = [&](ThrusterGeometry const& pod) {
        return Vec3<double>{mm_of(pod.center.right), mm_of(pod.center.forward),
                            mm_of(pod.center.up)};
    };
    ThrusterGeometry const& pod = pods[index];
    Vec3<double> const center = center_of(pod);
    double const reach = length.numerical_value_in(mm);
    for (int k = 0; detail::k_exhaust_sample_step_mm * k <= reach; ++k) {
        Vec3<double> const p =
            center + exhaust * (mm_of(pod.radius) + (detail::k_exhaust_sample_step_mm * k));
        for (BodyPart const& part : suitBody(suit)) {
            if (detail::thrusterOutsideOf(part, p) < -detail::k_exhaust_clearance_tolerance_mm) {
                return false;
            }
        }
        for (std::size_t other = 0; other < pods.size(); ++other) {
            if (other == index) continue;
            if (magnitude(p - center_of(pods[other])) - mm_of(pods[other].radius) <
                -detail::k_exhaust_clearance_tolerance_mm) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace unbound
