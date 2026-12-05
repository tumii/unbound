/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/thruster_housing.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>

#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief The Euclidean length of `v`.
double lengthOf(Vec3<double> const& v) { return std::sqrt(dot(v, v)); }

/// \brief The distance from `p` to the segment from `a` to `b` (to `a` when `a == b`).
double segmentDistance(Vec3<double> const& p, Vec3<double> const& a, Vec3<double> const& b) {
    Vec3<double> const ab = b - a;
    double const span = dot(ab, ab);
    double const s = span > 0.0 ? std::clamp(dot(p - a, ab) / span, 0.0, 1.0) : 0.0;
    return lengthOf(p - (a + (ab * s)));
}

/// \brief The polynomial smooth minimum `min(a, b) - max(k - |a - b|, 0)^2 / (4k)`; `min(a, b)`
///   when either is infinite.
/// \pre `k > 0`.
double smoothMin(double a, double b, double k) {
    if (std::isinf(a) || std::isinf(b)) return std::min(a, b);
    double const h = std::max(k - std::abs(a - b), 0.0);
    return std::min(a, b) - ((h * h) / (4.0 * k));
}

/// \brief The polynomial smooth maximum `max(a, b) + max(k - |a - b|, 0)^2 / (4k)`; `max(a, b)`
///   when either is infinite.
/// \pre `k > 0`.
double smoothMax(double a, double b, double k) { return -smoothMin(-a, -b, k); }

}  // namespace

double exhaustCarveMm(std::span<ExhaustRay const> rays, Vec3<double> const& p) {
    double best = -std::numeric_limits<double>::infinity();
    for (ExhaustRay const& ray : rays) {
        Vec3<double> const rel = p - ray.origin;
        double const along = dot(rel, ray.direction);
        if (along < 0.0 || along > ray.length) continue;
        double const radial = std::sqrt(std::max(dot(rel, rel) - (along * along), 0.0));
        best = std::max(best, ray.radius_mm - radial);
    }
    return best;
}

ThrusterHousing thrusterHousing(suit::SuitType suit, std::size_t pod) {
    ThrusterGeometry const& orb = suitThrusters(suit)[pod];
    ThrusterStalk const stalk = thrusterStalks(suit)[pod];
    U32 const mask = thrusterForbiddenMask(suit, orb.role);
    Vec3<double> sum{};
    for (std::size_t k = 0; k < k_jet_directions.size(); ++k) {
        if (((mask >> k) & 1U) != 0U) sum = sum + thrusterJetDirection(k, orb.side);
    }
    ThrusterHousing housing;
    housing.pod = pod;
    housing.center = {mmOf(orb.center.right), mmOf(orb.center.forward), mmOf(orb.center.up)};
    housing.ball_radius_mm = mmOf(orb.radius);
    housing.cup_axis = sum / lengthOf(sum);
    housing.anchor = {stalk.to[0], stalk.to[1], stalk.to[2]};
    housing.bridge_radius_mm = k_housing_bridge_share * housing.ball_radius_mm;
    return housing;
}

double thrusterHousingOutsideMm(ThrusterHousing const& housing, std::span<ExhaustRay const> rays,
                                Vec3<double> const& p) {
    double const t = k_pack_shell_mm;
    double const g = k_pack_orb_gap_mm;
    double const r = housing.ball_radius_mm;
    Vec3<double> const rel = p - housing.center;
    double const radius = lengthOf(rel);
    double const cup =
        std::max(radius - (r + g + t), -dot(rel, housing.cup_axis) - (k_housing_lip_share * r));
    double const bridge =
        housing.bridge_radius_mm > 0.0
            ? segmentDistance(p, housing.center, housing.anchor) - housing.bridge_radius_mm
            : std::numeric_limits<double>::infinity();
    return smoothMax(std::max(smoothMin(cup, bridge, t), r + g - radius), exhaustCarveMm(rays, p),
                     k_housing_carve_round_mm);
}

}  // namespace unbound
