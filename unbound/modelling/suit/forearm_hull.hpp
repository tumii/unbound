/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The forearm armour hull's rest geometry, the one source the drawn hull (render/suit_mesh.hpp)
// and the forearm mounts (animation/forearm_mount.hpp) read: its axis, its ridge (the outer edge
// line from the elbow along the pinky side) and its radii, in the rest body frame. Pure.
namespace unbound {
inline namespace modelling {

/// \brief Share of the forearm's wrist radius by which the hull stops short of the wrist: 1/2.
inline constexpr double k_forearm_hull_end_inset_share = 0.5;
/// \brief Share of the circumference the hull wraps: 3/4.
inline constexpr double k_forearm_hull_arc = 0.75;
/// \brief Facets of the hull: 6.
inline constexpr int k_forearm_hull_facets = 6;

/// \brief One forearm's armour hull in the rest body frame (mm; x right, y forward, z up).
///   `elbow`: the axis start (the core forearm's `a`, the forearm bone's rest joint); `axis`: unit,
///   toward the wrist; `side`: unit, orthogonal to `axis`, from the axis to the ridge (the hull's
///   centre line, outward and down: the pinky side of a hand held thumb up); `front_along`: the
///   hull's front (wrist-side) edge, along `axis` from `elbow`; `elbow_outer_radius` /
///   `front_outer_radius`: the outer surface's distance from the axis at `elbow` and at the front
///   edge; `thickness`: the plate; `tip`: how far the hull's V reaches behind `elbow` along
///   `-axis`.
struct ForearmHull {
    Vec3<Length> elbow;
    Vec3<double> axis;
    Vec3<double> side;
    Length front_along;
    Length elbow_outer_radius;
    Length front_outer_radius;
    Length thickness;
    Length tip;
};

/// \brief The forearm armour hull of `suit` on `side`.
/// \pre `suit` valid; `side` is `k_left` or `k_right`.
/// \detail `k_right`, from the right `k_forearm` part of `suitCoreBody(suit)` (`a`, `b`, radius
///   `r`, end radius `R_b`), `L = |b - a|`, `t = armorLayout(suit).plate_thickness`: `elbow = a`;
///   `axis = (b - a) / L`; `side` = `(1, 0, -1)` (outward and down) minus its `axis` component,
///   normalised; `front_along = L - min(R_b * k_forearm_hull_end_inset_share, L / 3)`;
///   `elbow_outer_radius = r + t`; `front_outer_radius = r + (R_b - r) * front_along / L + t`;
///   `thickness = t`; `tip` the core radius of the right `k_elbow_joint` part. `k_left`: the
///   `k_right` hull with `elbow.x`, `axis.x`, `side.x` negated, every length equal. Relations:
///   `elbow == suitSkeleton(suit).joint[k_right_forearm]` (`k_left_forearm` for the left); `0 <
///   front_along < L`; `front_outer_radius < elbow_outer_radius` on every suit; `side.z < 0`.
///   Pure, deterministic.
[[nodiscard]] inline ForearmHull forearmHull(suit::SuitType suit, BodySide side) {
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    BodyPart forearm{};
    double tip = 0.0;
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.side != BodySide::k_right) continue;
        if (part.kind == BodyPartKind::k_forearm) forearm = part;
        if (part.kind == BodyPartKind::k_elbow_joint) tip = mm_of(part.radius);
    }
    Vec3<double> const a{mm_of(forearm.a.right), mm_of(forearm.a.forward), mm_of(forearm.a.up)};
    Vec3<double> const b{mm_of(forearm.b.right), mm_of(forearm.b.forward), mm_of(forearm.b.up)};
    double const length = magnitude(b - a);
    Vec3<double> const axis = (b - a) * (1.0 / length);
    Vec3<double> const raw_side{1.0, 0.0, -1.0};
    Vec3<double> const ridge_side = normalized(raw_side - axis * dot(raw_side, axis));
    double const radius = mm_of(forearm.radius);
    double const end_radius = mm_of(forearm.end_radius);
    double const front_along =
        length - std::min(end_radius * k_forearm_hull_end_inset_share, length / 3.0);
    double const thickness = mm_of(armorLayout(suit).plate_thickness);
    double const mirror = side == BodySide::k_left ? -1.0 : 1.0;
    return ForearmHull{
        .elbow = Vec3<Length>{(a.x * mirror) * mm, a.y * mm, a.z * mm},
        .axis = Vec3<double>{axis.x * mirror, axis.y, axis.z},
        .side = Vec3<double>{ridge_side.x * mirror, ridge_side.y, ridge_side.z},
        .front_along = front_along * mm,
        .elbow_outer_radius = (radius + thickness) * mm,
        .front_outer_radius =
            (radius + ((end_radius - radius) * front_along / length) + thickness) * mm,
        .thickness = thickness * mm,
        .tip = tip * mm,
    };
}

/// \brief The ridge point at `along` (any sign) from `hull.elbow`: `elbow + axis * along + side *
///   (elbow_outer_radius + (front_outer_radius - elbow_outer_radius) * along / front_along)`.
///   Linear in `along`. `forearmRidgePoint(hull, -hull.tip)` and `forearmRidgePoint(hull,
///   hull.front_along)` are outer vertices of that side's `k_forearm` armour mesh
///   (render/suit_mesh.hpp) in the bone's rest frame. Pure.
/// \pre `hull.front_along > 0`.
[[nodiscard]] inline Vec3<Length> forearmRidgePoint(ForearmHull const& hull, Length along) {
    double const share = along.numerical_value_in(mm) / hull.front_along.numerical_value_in(mm);
    Length const radius =
        hull.elbow_outer_radius + (hull.front_outer_radius - hull.elbow_outer_radius) * share;
    return hull.elbow + hull.axis * along + hull.side * radius;
}

/// \brief `unit(forearmRidgePoint(hull, front_along) - forearmRidgePoint(hull, 0))`: unit,
///   `dot(., axis) > 0`. Pure.
/// \pre `hull.front_along > 0`.
[[nodiscard]] inline Vec3<double> forearmRidgeDirection(ForearmHull const& hull) {
    return normalized(forearmRidgePoint(hull, hull.front_along) -
                      forearmRidgePoint(hull, 0.0 * mm));
}

/// \brief The ridge's outward normal: `side` minus its `forearmRidgeDirection` component,
///   normalised. Unit, orthogonal to the ridge direction, `dot(., side) > 0`, in the plane of
///   `axis` and `side`. Pure.
/// \pre `hull.front_along > 0`.
[[nodiscard]] inline Vec3<double> forearmRidgeNormal(ForearmHull const& hull) {
    Vec3<double> const direction = forearmRidgeDirection(hull);
    return normalized(hull.side - direction * dot(hull.side, direction));
}

}  // namespace modelling
}  // namespace unbound
