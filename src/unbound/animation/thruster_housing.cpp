#include "src/unbound/animation/thruster_housing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>

#include "src/unbound/animation/thruster_firing.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
Vec3<double> pointOf(FrameOffsetMm const& o) {
    return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)};
}

/// \brief The body-frame pivot axis of every yoke: body forward.
constexpr Vec3<double> k_yoke_pivot{0.0, 1.0, 0.0};

/// \brief The point of the segment `a`-`b` closest to `p`; `a` when the segment is degenerate.
Vec3<double> closestOnSegment(Vec3<double> const& p, Vec3<double> const& a, Vec3<double> const& b) {
    Vec3<double> const segment = b - a;
    double const length_sq = dot(segment, segment);
    if (length_sq <= 0.0) return a;
    return a + (segment * std::clamp(dot(p - a, segment) / length_sq, 0.0, 1.0));
}

/// \brief Distance from `p` to the capsule of `radius` along `a`-`b`, negative inside.
double capsuleDistance(Vec3<double> const& p, Vec3<double> const& a, Vec3<double> const& b,
                       double radius) {
    return magnitude(p - closestOnSegment(p, a, b)) - radius;
}

/// \brief Exact distance from `p` to the capped cylinder of `radius` about the segment from
///   `base` to `base + axis * length` (`axis` unit, `length > 0`), negative inside.
double cappedCylinderDistance(Vec3<double> const& p, Vec3<double> const& base,
                              Vec3<double> const& axis, double length, double radius) {
    Vec3<double> const offset = p - base;
    double const along = dot(offset, axis);
    double const radial = magnitude(offset - (axis * along));
    double const out_radial = radial - radius;
    double const out_axial = std::fabs(along - (length * 0.5)) - (length * 0.5);
    double const inside = std::min(std::max(out_radial, out_axial), 0.0);
    double const outside = std::hypot(std::max(out_radial, 0.0), std::max(out_axial, 0.0));
    return inside + outside;
}

/// \brief The polynomial smooth minimum of width `k` (`k > 0`).
double smoothMin(double d1, double d2, double k) {
    double const h = std::max(k - std::fabs(d1 - d2), 0.0) / k;
    return std::min(d1, d2) - (h * h * k * 0.25);
}

/// \brief The yoke's bosses and base points of a holder component: `{b+, b-, q+, q-}`.
std::array<Vec3<double>, 4> yokePoints(ThrusterHousingComponent const& component) {
    double const r = component.radius;
    Vec3<double> const reach = k_yoke_pivot * (k_yoke_reach_share * r);
    Vec3<double> const back = component.axis * (k_yoke_base_share * r);
    Vec3<double> const boss_fore = component.center + reach;
    Vec3<double> const boss_aft = component.center - reach;
    return {boss_fore, boss_aft, boss_fore - back, boss_aft - back};
}

/// \brief The distance from `p` to one component, before blending and before the recesses.
double componentDistance(ThrusterHousingComponent const& component, Vec3<double> const& p) {
    double const r = component.radius;
    Vec3<double> const& c = component.center;
    Vec3<double> const& n = component.axis;
    if (component.kind == ThrusterHousingKind::k_embedded) {
        double const depth = k_housing_collar_depth_share * r;
        double const collar =
            cappedCylinderDistance(p, c - (n * depth), n, depth, k_housing_collar_share * r);
        double const bridge =
            component.bridge_end.has_value()
                ? capsuleDistance(p, c, *component.bridge_end, k_housing_bridge_share * r)
                : std::numeric_limits<double>::infinity();
        return std::max(std::min(collar, bridge), dot(p - c, n));
    }
    auto const [boss_fore, boss_aft, base_fore, base_aft] = yokePoints(component);
    double const arm = k_yoke_arm_share * r;
    double const boss = k_yoke_boss_share * r;
    return std::min({magnitude(p - boss_fore) - boss, magnitude(p - boss_aft) - boss,
                     capsuleDistance(p, boss_fore, base_fore, arm),
                     capsuleDistance(p, boss_aft, base_aft, arm),
                     capsuleDistance(p, base_aft, base_fore, arm)});
}

/// \brief The point of `part`'s core closest to `p`: its segment for a capsule, its
///   centre for a sphere, ellipsoid or box.
Vec3<double> coreClosestTo(BodyPart const& part, Vec3<double> const& p) {
    switch (part.shape) {
        case BodyPartShape::k_capsule:
            return closestOnSegment(p, pointOf(part.a), pointOf(part.b));
        case BodyPartShape::k_sphere:
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box:
            return pointOf(part.a);
    }
    return pointOf(part.a);
}

/// \brief The bridge's inner end of an embedded pod at `center` (radius `radius`) on `bone`, or
///   empty when the centre lies inside its mount (or on its core).
std::optional<Vec3<double>> bridgeEnd(suit::SuitType suit, Bone bone, Vec3<double> const& center,
                                      double radius) {
    BodyPart const* mount = nullptr;
    double outside = std::numeric_limits<double>::infinity();
    for (BodyPart const& part : suitBody(suit)) {
        if (bodyPartBones(part.kind, part.side).bone != bone) continue;
        double const o = bodyPartOutsideMm(part, center.x, center.y, center.z);
        if (o < outside) {
            outside = o;
            mount = &part;
        }
    }
    if (mount == nullptr || !(outside > 0.0)) return std::nullopt;
    Vec3<double> const toward = coreClosestTo(*mount, center) - center;
    double const span = magnitude(toward);
    if (!(span > 0.0)) return std::nullopt;
    double const reach = std::min(span, outside + (k_housing_mount_overlap_share * radius));
    return center + (toward * (reach / span));
}

/// \brief `into` grown to cover the box `point +- grow`.
void coverPoint(ThrusterHousingSolid& into, Vec3<double> const& point, double grow) {
    into.low = {std::min(into.low.x, point.x - grow), std::min(into.low.y, point.y - grow),
                std::min(into.low.z, point.z - grow)};
    into.high = {std::max(into.high.x, point.x + grow), std::max(into.high.y, point.y + grow),
                 std::max(into.high.z, point.z + grow)};
}

}  // namespace

ThrusterHousingKind thrusterHousingKind(ThrusterRole role) {
    switch (role) {
        case ThrusterRole::k_main:
        case ThrusterRole::k_main_lower:
        case ThrusterRole::k_main_upper:
        case ThrusterRole::k_main_lower_outer:
        case ThrusterRole::k_main_upper_outer:
        case ThrusterRole::k_hip:
        case ThrusterRole::k_ankle_outer:
        case ThrusterRole::k_ankle_inner:
        case ThrusterRole::k_boot_shin:
        case ThrusterRole::k_boot_ankle:
            return ThrusterHousingKind::k_embedded;
        case ThrusterRole::k_shoulder:
        case ThrusterRole::k_shoulder_top:
        case ThrusterRole::k_shoulder_flank:
            return ThrusterHousingKind::k_holder;
    }
    return ThrusterHousingKind::k_embedded;
}

ThrusterHousingSolid thrusterHousingSolid(suit::SuitType suit, std::optional<Bone> bone) {
    double const huge = std::numeric_limits<double>::infinity();
    ThrusterHousingSolid solid{.components = {},
                               .low = Vec3<double>{huge, huge, huge},
                               .high = Vec3<double>{-huge, -huge, -huge}};
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    for (std::size_t i = 0; i < pods.size(); ++i) {
        ThrusterGeometry const& pod = pods[i];
        Bone const pod_bone = thrusterBone(pod);
        if (bone.has_value() && *bone != pod_bone) continue;
        ThrusterHousingComponent component{
            .pod = i,
            .kind = thrusterHousingKind(pod.role),
            .center = pointOf(pod.center),
            .radius = mmOf(pod.radius),
            .axis = thrusterIdleAxis(pod.role, pod.side),
            .bridge_end = std::nullopt,
        };
        double const r = component.radius;
        double const blend = k_housing_blend_share * r;
        if (component.kind == ThrusterHousingKind::k_embedded) {
            component.bridge_end = bridgeEnd(suit, pod_bone, component.center, r);
            double const collar = (k_housing_collar_share * r) + blend;
            coverPoint(solid, component.center, collar);
            coverPoint(solid,
                       component.center - (component.axis * (k_housing_collar_depth_share * r)),
                       collar);
            if (component.bridge_end.has_value()) {
                double const bridge = (k_housing_bridge_share * r) + blend;
                coverPoint(solid, component.center, bridge);
                coverPoint(solid, *component.bridge_end, bridge);
            }
        } else {
            double const grow = (std::max(k_yoke_boss_share, k_yoke_arm_share) * r) + blend;
            for (Vec3<double> const& point : yokePoints(component)) {
                coverPoint(solid, point, grow);
            }
        }
        solid.components.push_back(component);
    }
    return solid;
}

double thrusterHousingDistance(ThrusterHousingSolid const& solid, Vec3<double> const& p) {
    std::span<ThrusterHousingComponent const> const components = solid.components;
    std::optional<double> blended;
    for (std::size_t i = 0; i < components.size(); ++i) {
        ThrusterHousingComponent const& component = components[i];
        double const k = k_housing_blend_share * component.radius;
        double d = componentDistance(component, p);
        bool const has_twin = component.pod % 2 == 0 && i + 1 < components.size() &&
                              components[i + 1].pod == component.pod + 1;
        if (has_twin) {
            d = smoothMin(d, componentDistance(components[i + 1], p), k);
            ++i;
        }
        blended = blended.has_value() ? smoothMin(*blended, d, k) : d;
    }
    if (!blended.has_value()) return std::numeric_limits<double>::infinity();
    double result = *blended;
    for (ThrusterHousingComponent const& component : components) {
        result = std::max(
            result, (k_housing_recess_share * component.radius) - magnitude(p - component.center));
    }
    return result;
}

double thrusterHousingDistance(suit::SuitType suit, Vec3<double> const& p,
                               std::optional<Bone> bone) {
    return thrusterHousingDistance(thrusterHousingSolid(suit, bone), p);
}

}  // namespace unbound
