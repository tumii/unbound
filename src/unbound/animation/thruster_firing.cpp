/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/thruster_slide.hpp"

namespace unbound {

namespace {

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `o` as `(right, forward, up)` millimetres.
Vec3<double> pointOf(FrameOffsetMm const& o) {
    return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)};
}

/// \brief The centre (mm) `pod` of `suit` fires along `exhaust` (bone axes, non-zero) from: its
///   rest centre plus `thrusterSlideMm(suit, role, side, exhaust)`.
Vec3<double> slidCenter(suit::SuitType suit, ThrusterGeometry const& pod,
                        Vec3<double> const& exhaust) {
    return pointOf(pod.center) + thrusterSlideMm(suit, pod.role, pod.side, exhaust);
}

}  // namespace

bool exhaustClearsBody(suit::SuitType suit, std::size_t index, Vec3<double> const& exhaust,
                       MilliMeterF64 length) {
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    return !flameObstaclePart(suitBody(suit), slidCenter(suit, pod, exhaust), pod.radius, exhaust,
                              length, pod.role)
                .has_value();
}

bool exhaustClearsPack(suit::SuitType suit, std::size_t index, Vec3<double> const& exhaust,
                       MilliMeterF64 length) {
    ThrusterGeometry const& pod = suitThrusters(suit)[index];
    PackBounds const shell = packShellBounds(suit);
    return exhaustClearsSolid(
        slidCenter(suit, pod, exhaust), pod.radius, exhaust, length, shell.low, shell.high,
        [suit](Vec3<double> const& p) { return packBodyOutsideMm(suit, p.x, p.y, p.z); });
}

namespace {

/// \brief The suit table over `parts` and `pods` (the rest or a tucked body): per pod and cell the
///   body test (role overload of `flameObstaclePart`) from the pod's slid centre for the cell's
///   representative.
ThrusterClearance suitClearance(suit::SuitType suit, std::span<BodyPart const> parts,
                                std::span<ThrusterGeometry const> pods, MilliMeterF64 length) {
    ThrusterClearance table;
    table.pods = pods.size();
    for (std::size_t c = 0; c < k_thruster_clearance_cells; ++c) {
        Vec3<double> const representative = thrusterClearanceCellRepresentative(c);
        for (std::size_t i = 0; i < table.pods; ++i) {
            Vec3<double> const center = slidCenter(suit, pods[i], representative);
            if (!flameObstaclePart(parts, center, pods[i].radius, representative, length,
                                   pods[i].role)
                     .has_value()) {
                table.clear[i].set(c);
            }
        }
    }
    return table;
}

}  // namespace

ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length) {
    return suitClearance(suit, suitBody(suit), suitThrusters(suit), length);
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
                .origin = slidCenter(suit, pod, d) + (d * (k_pod_outlet_depth_share * radius)),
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
            if (!flameObstaclePart(parts, center, pods[i].radius, representatives[c], length,
                                   pods[i].role)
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

namespace {

/// \brief Pod `j`'s centre slid for world direction `v`, as `thrusterPodAllows` places it.
Vec3<double> slidPodCenter(suit::SuitType suit, std::span<ThrusterGeometry const> specs,
                           std::span<ThrusterPodInput const> pods, std::size_t j,
                           Vec3<double> const& v) {
    ThrusterPodInput const& p = pods[j];
    Vec3<double> const s =
        thrusterSlideMm(suit, specs[j].role, specs[j].side,
                        Vec3<double>{dot(p.right, v), dot(p.forward, v), dot(p.up, v)});
    return p.center_mm + (p.right * s.x) + (p.forward * s.y) + (p.up * s.z);
}

/// \brief The slid centres of one direction, each computed on first use.
struct SlidCenters {
    std::array<std::optional<Vec3<double>>, k_max_thrusters> at{};
};

/// \brief `thrusterPodAllows` with the slid centres of `v` read from and stored in `slid`.
/// \pre `slid` holds only centres computed for this `v`, `suit` and `pods`.
bool podAllows(suit::SuitType suit, ThrusterClearance const& clearance,
               std::span<ThrusterPodInput const> pods, std::size_t index, Vec3<double> const& v,
               MilliMeterF64 length, SlidCenters& slid) {
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    ThrusterPodInput const& pod = pods[index];
    Vec3<double> const b{dot(pod.right, v), dot(pod.forward, v), dot(pod.up, v)};
    if (thrusterForbidden(suit, specs[index].role, specs[index].side, b)) return false;
    if (!clearance.clear[index].test(thrusterClearanceCell(b))) return false;
    auto const centre = [&](std::size_t j) -> Vec3<double> const& {
        if (!slid.at[j].has_value()) slid.at[j] = slidPodCenter(suit, specs, pods, j, v);
        return *slid.at[j];
    };
    Vec3<double> const center = centre(index);
    for (std::size_t j = 0; j < pods.size(); ++j) {
        if (j == index) continue;
        if (!isThrusterOrbObstacle(specs[index].role, specs[j].role, b)) continue;
        if (!flameClearsOrb(center, specs[index].radius, v, length, centre(j), specs[j].radius)) {
            return false;
        }
    }
    return true;
}

}  // namespace

bool thrusterPodAllows(suit::SuitType suit, ThrusterClearance const& clearance,
                       std::span<ThrusterPodInput const> pods, std::size_t index,
                       Vec3<double> const& v, MilliMeterF64 length) {
    SlidCenters slid;
    return podAllows(suit, clearance, pods, index, v, length, slid);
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
    SlidCenters exhaust_slid;
    std::array<bool, k_max_thrusters> exact{};
    std::size_t exact_count = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        exact[i] = podAllows(suit, clearance, pods, i, exhaust, length, exhaust_slid);
        if (exact[i]) ++exact_count;
        fires[i] = {.axis = exhaust, .firing = exact[i]};
    }
    if (exact_count >= k_thruster_min_firing) return fires;
    struct Member {
        Vec3<double> direction;
        double share;
        std::size_t coverage;
        std::array<bool, k_max_thrusters> allows{};
    };
    std::array<Vec3<double>, 3> const axes{Vec3<double>{heading_forward.y, -heading_forward.x, 0.0},
                                           heading_forward, Vec3<double>{0.0, 0.0, 1.0}};
    std::vector<Member> members;
    for (Vec3<double> const& h : axes) {
        double const c = dot(exhaust, h);
        if (std::fabs(c) < k_thruster_split_min_share) continue;
        Member member{
            .direction = h * (c < 0.0 ? -1.0 : 1.0), .share = std::fabs(c), .coverage = 0};
        SlidCenters member_slid;
        for (std::size_t j = 0; j < pods.size(); ++j) {
            member.allows[j] =
                podAllows(suit, clearance, pods, j, member.direction, length, member_slid);
            if (member.allows[j]) ++member.coverage;
        }
        members.push_back(member);
    }
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (exact[i]) continue;
        std::optional<std::size_t> best;
        for (std::size_t m = 0; m < members.size(); ++m) {
            if (!members[m].allows[i]) continue;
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
        for (std::size_t k = 0; k < k_jet_direction_count; ++k) {
            if ((forbidden & (U32{1} << k)) != 0) continue;
            Vec3<double> const d = thrusterJetDirection(k, pods[i].side);
            Vec3<double> const center =
                pointOf(pods[i].center) + thrusterJetSlideMm(suit, pods[i].role, pods[i].side, k);
            std::optional<std::size_t> const part =
                flameObstaclePart(parts, center, pods[i].radius, d, length, pods[i].role);
            if (part.has_value()) {
                violations.push_back({.pod = i,
                                      .direction = k,
                                      .kind = FieldObstacleKind::k_body_part,
                                      .obstacle = *part});
            }
            for (std::size_t j = 0; j < pods.size(); ++j) {
                if (j == i) continue;
                if (!isThrusterOrbObstacle(pods[i].role, pods[j].role, d)) continue;
                if (!flameClearsOrb(center, pods[i].radius, d, length, slidCenter(suit, pods[j], d),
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
