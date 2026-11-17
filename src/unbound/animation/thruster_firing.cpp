#include "src/unbound/animation/thruster_firing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
Vec3<double> pointOf(FrameOffsetMm const& o) {
    return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)};
}

}  // namespace

bool exhaustClearsBody(suit::SuitType suit, std::size_t index, Vec3<double> const& exhaust,
                       MilliMeterF64 length) {
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    return !flameObstaclePart(suitBody(suit), pointOf(pod.center), pod.radius, exhaust, length)
                .has_value();
}

bool exhaustClearsPack(suit::SuitType suit, std::size_t index, Vec3<double> const& exhaust,
                       MilliMeterF64 length) {
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    PackBounds const shell = packShellBounds(suit);
    return exhaustClearsSolid(
        pointOf(pod.center), pod.radius, exhaust, length, shell.low, shell.high,
        [suit](Vec3<double> const& p) { return packBodyOutsideMm(suit, p.x, p.y, p.z); });
}

namespace {

/// \brief Whether exhaust along `e` of an orb of `role` at `center` climbs inward past the leg:
///   a foot-role orb and `e` up, forward and toward the body's mid plane.
bool climbsPastLeg(ThrusterRole role, Vec3<double> const& center, Vec3<double> const& e) {
    bool const foot = role == ThrusterRole::k_foot_rear || role == ThrusterRole::k_foot_outer;
    return foot && e.z > 0.0 && e.y > 0.0 && (e.x * center.x) < 0.0;
}

}  // namespace

namespace {

/// \brief The suit table over `parts` and `pods` (the rest or a tucked body), the pack test at
///   rest.
ThrusterClearance suitClearance(suit::SuitType suit, std::span<BodyPart const> parts,
                                std::span<ThrusterGeometry const> pods, MilliMeterF64 length) {
    ThrusterClearance table = buildThrusterClearance(parts, pods, length);
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        Vec3<double> const representative = thrusterClearanceCellRepresentative(c);
        for (std::size_t i = 0; i < table.pods; ++i) {
            if (table.clear[i].test(c) && !exhaustClearsPack(suit, i, representative, length)) {
                table.clear[i].reset(c);
            }
            if (climbsPastLeg(pods[i].role, pointOf(pods[i].center), representative)) {
                table.clear[i].reset(c);
            }
        }
    }
    return table;
}

/// \brief `p` turned by `phi` about the right axis through `hip`, a point below it swinging
///   forward for `phi > 0`, unrounded.
Vec3<double> turnedAboutHip(Vec3<double> const& p, Vec3<double> const& hip, double phi) {
    double const f = p.y - hip.y;
    double const u = p.z - hip.z;
    double const c = std::cos(phi);
    double const s = std::sin(phi);
    return {p.x, hip.y + (f * c) - (u * s), hip.z + (f * s) + (u * c)};
}

/// \brief `p` rounded to whole millimetres.
FrameOffsetMm roundedOffset(Vec3<double> const& p) {
    return {.right = static_cast<I32>(std::lround(p.x)) * mm,
            .forward = static_cast<I32>(std::lround(p.y)) * mm,
            .up = static_cast<I32>(std::lround(p.z)) * mm};
}

/// \brief `o` moved by `shift` mm, rounded to whole millimetres.
FrameOffsetMm shiftedOffset(FrameOffsetMm const& o, Vec3<double> const& shift) {
    return roundedOffset(pointOf(o) + shift);
}

}  // namespace

ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length) {
    return suitClearance(suit, suitBody(suit), suitThrusters(suit), length);
}

ThrusterTuckedBody thrusterTuckedBody(suit::SuitType suit, double phi) {
    std::span<BodyPart const> const rest_parts = suitBody(suit);
    std::span<ThrusterGeometry const> const rest_pods = suitThrusters(suit);
    ThrusterTuckedBody tucked{.parts = {rest_parts.begin(), rest_parts.end()},
                              .pods = {rest_pods.begin(), rest_pods.end()}};
    if (phi == 0.0) return tucked;
    for (BodySide const side : {BodySide::k_left, BodySide::k_right}) {
        auto const find = [&](BodyPartKind kind) {
            return std::ranges::find_if(
                rest_parts, [&](BodyPart const& p) { return p.kind == kind && p.side == side; });
        };
        Vec3<double> const hip = pointOf(find(BodyPartKind::k_hip_joint)->a);
        Vec3<double> const knee = pointOf(find(BodyPartKind::k_knee_joint)->a);
        Vec3<double> const shift = turnedAboutHip(knee, hip, phi) - knee;
        for (BodyPart& part : tucked.parts) {
            if (part.side != side) continue;
            switch (part.kind) {
                case BodyPartKind::k_thigh:
                case BodyPartKind::k_knee_joint:
                    part.a = roundedOffset(turnedAboutHip(pointOf(part.a), hip, phi));
                    part.b = roundedOffset(turnedAboutHip(pointOf(part.b), hip, phi));
                    break;
                case BodyPartKind::k_shin:
                case BodyPartKind::k_ankle_joint:
                case BodyPartKind::k_foot:
                    part.a = shiftedOffset(part.a, shift);
                    part.b = shiftedOffset(part.b, shift);
                    break;
                default:
                    break;
            }
        }
        ThrusterSide const pod_side =
            side == BodySide::k_left ? ThrusterSide::k_left : ThrusterSide::k_right;
        for (ThrusterGeometry& pod : tucked.pods) {
            bool const foot =
                pod.role == ThrusterRole::k_foot_rear || pod.role == ThrusterRole::k_foot_outer;
            if (foot && pod.side == pod_side) pod.center = shiftedOffset(pod.center, shift);
        }
    }
    return tucked;
}

ThrusterClearance buildThrusterClearance(suit::SuitType suit, std::size_t tuck_step,
                                         MilliMeterF64 length) {
    ThrusterTuckedBody const tucked =
        thrusterTuckedBody(suit, static_cast<double>(tuck_step) * k_thruster_tuck_step);
    return suitClearance(suit, tucked.parts, tucked.pods, length);
}

std::vector<ExhaustRay> suitExhaustRays(suit::SuitType suit) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    ThrusterClearance const table = buildThrusterClearance(suit, k_thruster_flame_length);
    std::vector<ExhaustRay> rays;
    std::size_t pair_start = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (i % 2 == 1) {
            std::size_t const end = rays.size();
            for (std::size_t r = pair_start; r < end; ++r) {
                ExhaustRay mirrored = rays[r];
                mirrored.origin.x = -mirrored.origin.x;
                mirrored.direction.x = -mirrored.direction.x;
                mirrored.pod = i;
                rays.push_back(mirrored);
            }
            continue;
        }
        pair_start = rays.size();
        ThrusterGeometry const& pod = pods[i];
        Vec3<double> const center = pointOf(pod.center);
        double const radius = mmOf(pod.radius);
        U32 const mask = thrusterForbiddenMask(suit, pod.role);
        std::vector<Vec3<double>> directions;
        for (std::size_t k = 0; k < k_jet_directions.size(); ++k) {
            if (((mask >> k) & 1U) == 0U) directions.push_back(thrusterJetDirection(k, pod.side));
        }
        for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
            if (!table.clear[i].test(c) || !thrusterCellOpen(suit, pod.role, pod.side, c)) continue;
            Vec3<double> const e = thrusterClearanceCellRepresentative(c);
            bool const seen = std::ranges::any_of(directions, [&e](Vec3<double> const& d) {
                return d.x == e.x && d.y == e.y && d.z == e.z;
            });
            if (!seen) directions.push_back(e);
        }
        for (Vec3<double> const& d : directions) {
            rays.push_back(ExhaustRay{
                .origin = center + (d * (k_pod_outlet_depth_share * radius)),
                .direction = d,
                .length = mmOf(k_thruster_flame_length),
                .radius_mm = (k_pod_outlet_radius_share * radius) +
                             mmOf(k_thruster_exhaust_margin) + k_pack_carve_extra_mm,
                .pod = i,
            });
        }
    }
    return rays;
}

ThrusterClearance buildThrusterClearance(std::span<BodyPart const> parts,
                                         std::span<ThrusterGeometry const> pods,
                                         MilliMeterF64 length) {
    ThrusterClearance table;
    std::array<Vec3<double>, k_thruster_clearance_cells> representatives{};
    for (std::size_t c = 0; c < representatives.size(); ++c) {
        representatives[c] = thrusterClearanceCellRepresentative(c);
    }
    table.pods = pods.size();
    for (std::size_t i = 0; i < table.pods; ++i) {
        Vec3<double> const center = pointOf(pods[i].center);
        for (std::size_t c = 0; c < representatives.size(); ++c) {
            if (!flameObstaclePart(parts, center, pods[i].radius, representatives[c], length)
                     .has_value()) {
                table.clear[i].set(c);
            }
        }
    }
    return table;
}

bool flameClearsOrb(Vec3<double> const& center, MilliMeterI32 radius, Vec3<double> const& axis,
                    MilliMeterF64 length, Vec3<double> const& orb_center,
                    MilliMeterI32 orb_radius) {
    double const r = mmOf(radius);
    double const start = k_pod_outlet_depth_share * r;
    double const reach = length.numerical_value_in(mm);
    Vec3<double> const from = center + (axis * start);
    double const along = std::clamp(dot(orb_center - from, axis), 0.0, reach);
    double const distance = magnitude(orb_center - (from + (axis * along)));
    return distance >=
           mmOf(orb_radius) + (k_pod_outlet_radius_share * r) + k_thruster_clearance_margin_mm;
}

bool thrusterPodAllows(suit::SuitType suit, ThrusterClearance const& clearance,
                       std::span<ThrusterPodInput const> pods, std::size_t index,
                       Vec3<double> const& v, MilliMeterF64 length) {
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    ThrusterPodInput const& pod = pods[index];
    Vec3<double> const b{dot(pod.right, v), dot(pod.forward, v), dot(pod.up, v)};
    if (thrusterForbidden(suit, specs[index].role, specs[index].side, b)) return false;
    if (!clearance.clear[index].test(thrusterClearanceCell(b))) return false;
    for (std::size_t j = 0; j < pods.size(); ++j) {
        if (j == index) continue;
        if (!flameClearsOrb(pod.center_mm, specs[index].radius, v, length, pods[j].center_mm,
                            specs[j].radius)) {
            return false;
        }
    }
    return true;
}

std::array<ThrusterFire, k_max_thrusters> thrusterFiring(suit::SuitType suit,
                                                         ThrusterClearance const& clearance,
                                                         std::span<ThrusterPodInput const> pods,
                                                         Vec3<double> const& heading_forward,
                                                         Vec3<double> const& exhaust, bool lit,
                                                         MilliMeterF64 length) {
    std::array<ThrusterFire, k_max_thrusters> fires{};
    if (!lit) {
        for (std::size_t i = 0; i < pods.size(); ++i) {
            Vec3<double> const& a = k_thruster_idle_axis;
            fires[i] = {
                .axis = (pods[i].right * a.x) + (pods[i].forward * a.y) + (pods[i].up * a.z),
                .firing = false};
        }
        return fires;
    }
    auto const ok = [&](std::size_t i, Vec3<double> const& v) {
        return thrusterPodAllows(suit, clearance, pods, i, v, length);
    };
    std::array<bool, k_max_thrusters> exact{};
    std::size_t exact_count = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        exact[i] = ok(i, exhaust);
        if (exact[i]) ++exact_count;
        fires[i] = {.axis = exhaust, .firing = exact[i]};
    }
    if (exact_count >= k_thruster_min_firing) return fires;
    struct Member {
        Vec3<double> direction;
        double share;
        std::size_t coverage;
    };
    std::array<Vec3<double>, 3> const axes{Vec3<double>{heading_forward.y, -heading_forward.x, 0.0},
                                           heading_forward, Vec3<double>{0.0, 0.0, 1.0}};
    std::vector<Member> members;
    for (Vec3<double> const& h : axes) {
        double const c = dot(exhaust, h);
        if (std::fabs(c) < k_thruster_split_min_share) continue;
        Member member{
            .direction = h * (c < 0.0 ? -1.0 : 1.0), .share = std::fabs(c), .coverage = 0};
        for (std::size_t j = 0; j < pods.size(); ++j) {
            if (ok(j, member.direction)) ++member.coverage;
        }
        members.push_back(member);
    }
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (exact[i]) continue;
        std::optional<std::size_t> best;
        for (std::size_t m = 0; m < members.size(); ++m) {
            if (!ok(i, members[m].direction)) continue;
            if (!best.has_value() || members[m].coverage < members[*best].coverage ||
                (members[m].coverage == members[*best].coverage &&
                 members[m].share > members[*best].share)) {
                best = m;
            }
        }
        if (best.has_value()) fires[i] = {.axis = members[*best].direction, .firing = true};
    }
    return fires;
}

std::vector<FieldViolation> thrusterFieldViolations(suit::SuitType suit,
                                                    std::span<BodyPart const> parts,
                                                    std::span<ThrusterGeometry const> pods,
                                                    MilliMeterF64 length) {
    std::vector<FieldViolation> violations;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        U32 const forbidden = thrusterForbiddenMask(suit, pods[i].role);
        Vec3<double> const center = pointOf(pods[i].center);
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if ((forbidden & (U32{1} << k)) != 0) continue;
            Vec3<double> const d = thrusterJetDirection(k, pods[i].side);
            std::optional<std::size_t> const part =
                flameObstaclePart(parts, center, pods[i].radius, d, length);
            if (part.has_value()) {
                violations.push_back({.pod = i,
                                      .direction = k,
                                      .kind = FieldObstacleKind::k_body_part,
                                      .obstacle = *part});
            }
            for (std::size_t j = 0; j < pods.size(); ++j) {
                if (j == i) continue;
                if (!flameClearsOrb(center, pods[i].radius, d, length, pointOf(pods[j].center),
                                    pods[j].radius)) {
                    violations.push_back({.pod = i,
                                          .direction = k,
                                          .kind = FieldObstacleKind::k_orb,
                                          .obstacle = j});
                }
            }
        }
    }
    return violations;
}

std::vector<FieldViolation> suitThrusterFieldViolations(suit::SuitType suit, MilliMeterF64 length) {
    return thrusterFieldViolations(suit, suitBody(suit), suitThrusters(suit), length);
}

}  // namespace unbound
