/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/grapple_step.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/explosion_cover.hpp"
#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/golden_section.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/rope.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/deployable.hpp"

namespace unbound {

namespace {

using weapon::k_grapple_spec;

double const k_rope_radius_mm = k_grapple_spec.rope_radius.numerical_value_in(mm);

// The leg sweep's sphere radius: half the rope radius, so a pivot point stored a rope radius off
// a surface (rounded to whole mm) never reads as touching it.
double const k_leg_sweep_radius_mm = k_rope_radius_mm * 0.5;

// How far from a pipe's rim, in mm beyond the radius the rope wraps it at, a leg through its wall
// still counts as gone over that rim.
constexpr double k_rim_reach_mm = 1000.0;

// How far inside a pipe's outer shell, in mm, a rope lying round it may touch: the cylinder that
// stands in for a bend's shell leaves it by that much a little way along the bend.
constexpr double k_shell_slack_mm = 100.0;

// How far inside a pipe's outer shell, in mm, a contact still counts as on it.
constexpr double k_shell_contact_mm = 1.0;

// How much an attached rope may lengthen in one tick, in mm, beyond what its two ends moved.
constexpr double k_rope_jump_slack_mm = 200.0;

// How far past an end of a pipe's sweep, in rad, a contact still counts as on the shell where it
// was put there by a solve: a contact at that end, rounded to whole mm, lies a little past it.
constexpr double k_sweep_end_rad = 1e-3;

// How far, in rad, a contact turned back to an end of a sloped arc's sweep may still lie from it.
// The section of such an arc and its stand-in cylinder differ by up to sqrt(1 + slope^2) - 1:
// 0.004 at a slope of 0.09, 0.068 at 0.375.
constexpr double k_arc_turned_rad = 0.1;

// How far from the anchor the search for the anchor structure's nearest surface reaches; any
// structure an anchor sits on is far closer.
constexpr double k_anchor_search_mm = 1.0e6;

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3<double> toMm(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

Vec3<double> toMm(Vec3Point<ExactLength> const& p) {
    return {static_cast<double>(p.x.numerical_value_in(mm)),
            static_cast<double>(p.y.numerical_value_in(mm)),
            static_cast<double>(p.z.numerical_value_in(mm))};
}

Vec3<Length> fromMm(Vec3<double> const& v) { return {v.x * mm, v.y * mm, v.z * mm}; }

Vec3Point<ExactLength> toExactPoint(Vec3<double> const& v_mm) {
    return {static_cast<std::int64_t>(std::llround(v_mm.x)) * mm,
            static_cast<std::int64_t>(std::llround(v_mm.y)) * mm,
            static_cast<std::int64_t>(std::llround(v_mm.z)) * mm};
}

Vec3<ExactSpeed> toExactSpeedVec(Vec3<Speed> const& v) {
    auto const round_component = [](Speed component) {
        return static_cast<std::int64_t>(std::llround(component.numerical_value_in(mm / s))) *
               (mm / s);
    };
    return {round_component(v.x), round_component(v.y), round_component(v.z)};
}

double length(Vec3<double> const& v) { return std::sqrt(dot(v, v)); }

Vec3<double> unit(Vec3<double> const& v) {
    double const l = length(v);
    return l > 0.0 ? v / l : Vec3<double>{};
}

PlayerState* findAgentById(std::vector<PlayerState>& agents, std::uint64_t agent_id) {
    for (PlayerState& agent : agents) {
        if (agent.spawn.agent_id == agent_id) return &agent;
    }
    return nullptr;
}

/// \brief The deployable of `deployables` with `spawn.id == id`, or null.
DeployableState const* findDeployableById(std::span<DeployableState const> deployables,
                                          std::uint64_t id) {
    auto const it = std::ranges::find_if(
        deployables, [id](DeployableState const& d) { return d.spawn.id == id; });
    return it != deployables.end() ? &*it : nullptr;
}

void clearRope(AgentGrapple& grapple) {
    grapple.phase = GrapplePhase::k_idle;
    grapple.target = GrappleTargetKind::k_none;
    grapple.target_id = 0;
    grapple.attach_length_mm = 0;
    grapple.hook_velocity = Vec3<ExactSpeed>{};
    grapple.remaining_ns = 0 * ns;
    grapple.pivots = {};
    grapple.pivot_count = 0;
}

void clearRopeWithArmFloor(PlayerState& owner) {
    clearRope(owner.live.grapple);
    owner.live.arm.charge_ns = 0 * ns;
    owner.live.arm.cooldown_remaining =
        std::max<NanosecondI64>(owner.live.arm.cooldown_remaining,
                                weapon::describe(weapon::WeaponType::k_grapple).cooldown);
}

void retract(AgentGrapple& grapple) {
    grapple.phase = GrapplePhase::k_retracting;
    grapple.target = GrappleTargetKind::k_none;
    grapple.target_id = 0;
    grapple.attach_length_mm = 0;
    grapple.hook_velocity = Vec3<ExactSpeed>{};
    grapple.remaining_ns = k_grapple_spec.retract;
    grapple.pivots = {};
    grapple.pivot_count = 0;
}

/// \brief The first solid a sphere of `k_leg_sweep_radius_mm` swept from `from_mm` to `to_mm`
///   touches: its index in the swept span, the contact point and the outward normal.
struct LegHit {
    std::size_t solid_index = 0;
    Vec3<double> point_mm;
    Vec3<double> normal;
};

/// \brief Sweeps the leg `from_mm`->`to_mm` against every solid `solids[i]` with `keep(i)`; the
///   earliest contact along the leg (firstHit) wins, the lower index on a tie.
/// \detail The solids considered are forEachSolidCandidate(solids, the box of `from_mm` and
///   `to_mm` grown by k_leg_sweep_radius_mm + k_solid_query_pad_mm), ascending; with a grid, a
///   static solid is left out when the leg, up to the earliest contact so far, misses its grid box
///   grown by the same margin. A solid within k_leg_sweep_radius_mm of the leg has a point in the
///   query box, and its grid box contains the solid, so every solid the leg touches is among them
///   and the result is the same with and without a grid.
template <typename Keep>
std::optional<LegHit> sweepLeg(SolidSet solids, Vec3<double> const& from_mm,
                               Vec3<double> const& to_mm, Keep const& keep) {
    double const grow = k_leg_sweep_radius_mm + k_solid_query_pad_mm;
    Vec3<double> const margin{grow, grow, grow};
    StructureBox const query{
        Vec3<double>{std::min(from_mm.x, to_mm.x), std::min(from_mm.y, to_mm.y),
                     std::min(from_mm.z, to_mm.z)} -
            margin,
        Vec3<double>{std::max(from_mm.x, to_mm.x), std::max(from_mm.y, to_mm.y),
                     std::max(from_mm.z, to_mm.z)} +
            margin};
    MovingBody const body{from_mm, to_mm - from_mm, k_leg_sweep_radius_mm, 0.0};
    StructureGrid const* const grid = solids.grid();
    std::optional<LegHit> best;
    double best_t = 1.0;
    forEachSolidCandidate(solids, query, [&](std::size_t i) {
        if (!keep(i)) return;
        if (grid != nullptr && i < solids.staticCount()) {
            StructureBox const& box = grid->boxes[i];
            StructureBox const grown{box.min_mm - margin, box.max_mm + margin};
            if (!segmentMeetsBox(grown, from_mm, body.motion_mm, best_t)) return;
        }
        std::optional<FirstHit> const hit = firstHit(solids[i], body, best_t);
        if (!hit.has_value() || (best.has_value() && hit->t >= best_t)) return;
        best = LegHit{i, hit->point_mm, hit->normal};
        best_t = hit->t;
    });
    return best;
}

/// \brief Whether the leg `from_mm`->`to_mm` meets no solid at all.
bool legClear(SolidSet solids, Vec3<double> const& from_mm, Vec3<double> const& to_mm) {
    return !sweepLeg(solids, from_mm, to_mm, [](std::size_t) { return true; }).has_value();
}

/// \brief The distance between the segments p0->p1 and q0->q1 (closest points clamped to both).
double segmentDistance(Vec3<double> const& p0, Vec3<double> const& p1, Vec3<double> const& q0,
                       Vec3<double> const& q1) {
    Vec3<double> const d1 = p1 - p0;
    Vec3<double> const d2 = q1 - q0;
    Vec3<double> const r = p0 - q0;
    double const a = dot(d1, d1);
    double const e = dot(d2, d2);
    double const f = dot(d2, r);
    double sc = 0.0;
    double tc = 0.0;
    if (a <= 1e-12 && e <= 1e-12) return length(r);
    if (a <= 1e-12) {
        tc = std::clamp(f / e, 0.0, 1.0);
    } else {
        double const c = dot(d1, r);
        if (e <= 1e-12) {
            sc = std::clamp(-c / a, 0.0, 1.0);
        } else {
            double const b = dot(d1, d2);
            double const denom = a * e - b * b;
            sc = denom > 1e-12 ? std::clamp((b * f - c * e) / denom, 0.0, 1.0) : 0.0;
            tc = (b * sc + f) / e;
            if (tc < 0.0) {
                tc = 0.0;
                sc = std::clamp(-c / a, 0.0, 1.0);
            } else if (tc > 1.0) {
                tc = 1.0;
                sc = std::clamp((b - c) / a, 0.0, 1.0);
            }
        }
    }
    return length((p0 + d1 * sc) - (q0 + d2 * tc));
}

/// \brief The point of the segment a->b nearest to `point` (a when a == b).
Vec3<double> nearestSegmentPoint(Vec3<double> const& point, Vec3<double> const& a,
                                 Vec3<double> const& b) {
    Vec3<double> const d = b - a;
    double const len2 = dot(d, d);
    if (len2 <= 1e-12) return a;
    return a + d * std::clamp(dot(point - a, d) / len2, 0.0, 1.0);
}

/// \brief The best-holding insertion solve of a `kind` pivot on feature `feature` of
///   `structures[index]` for a rope from `far_side_mm` to `owner_side_mm` that bends near
///   `near_mm`, or nullopt.
/// \detail A `k_edge` solution counts only when both its legs (far side to its far contact, its
///   owner contact to the owner side), swept against `structures[index]` alone, stay clear of it.
///   With `only_winding` the other winding does not count.
std::optional<RopePivot> insertionSolve(std::span<StructurePrimitive const> structures,
                                        std::size_t index, RopePivotKind kind, std::uint8_t feature,
                                        Vec3<double> const& far_side_mm,
                                        Vec3<double> const& owner_side_mm,
                                        Vec3<double> const& near_mm,
                                        std::optional<int> only_winding = std::nullopt) {
    std::optional<RopeAxis> const axis = ropePivotAxis(
        structures[index], kind, feature, far_side_mm, owner_side_mm, near_mm, k_rope_radius_mm);
    if (!axis.has_value()) return std::nullopt;
    bool const sphere = structures[index].kind == StructureKind::k_sphere;
    std::optional<PivotSolution> best;
    int best_winding = 0;
    for (int const winding : {1, -1}) {
        if (sphere && winding < 0) continue;
        if (only_winding.has_value() && winding != *only_winding) continue;
        PivotSolution const solution = solvePivot(*axis, winding, 0.0, far_side_mm, owner_side_mm,
                                                  kind == RopePivotKind::k_edge);
        if (!solution.holds) continue;
        if (kind == RopePivotKind::k_edge) {
            auto const own = [index](std::size_t j) { return j == index; };
            if (sweepLeg(structures, far_side_mm, solution.far_point_mm, own).has_value() ||
                sweepLeg(structures, solution.owner_point_mm, owner_side_mm, own).has_value()) {
                continue;
            }
        }
        if (!best.has_value() || solution.wrapped_rad < best->wrapped_rad) {
            best = solution;
            best_winding = winding;
        }
    }
    if (!best.has_value()) return std::nullopt;
    RopePivot pivot;
    pivot.kind = kind;
    pivot.structure = static_cast<std::uint16_t>(index);
    pivot.feature = feature;
    pivot.winding = static_cast<std::int8_t>(best_winding);
    pivot.wrapped_urad = static_cast<std::int32_t>(std::llround(best->wrapped_rad * 1e6));
    pivot.far_point = toExactPoint(best->far_point_mm);
    pivot.owner_point = toExactPoint(best->owner_point_mm);
    return pivot;
}

RopePivot pointPivot(std::size_t index, Vec3<double> const& point_mm) {
    RopePivot pivot;
    pivot.kind = RopePivotKind::k_point;
    pivot.structure = static_cast<std::uint16_t>(index);
    pivot.far_point = toExactPoint(point_mm);
    pivot.owner_point = pivot.far_point;
    return pivot;
}

/// \brief Whether `structure` is a pipe (arc or bend), the only shapes that are not convex.
bool isPipe(StructurePrimitive const& structure) {
    return structure.kind == StructureKind::k_arc || structure.kind == StructureKind::k_bend;
}

/// \brief A point in the cross-section of a pipe: its distance from the section's centre and its
///   angle from the middle of the sweep, in (-pi, pi], positive toward the sweep's end.
struct SectionPoint {
    double radius_mm = 0.0;
    double from_middle_rad = 0.0;
};

/// \pre `isPipe(pipe)`.
SectionPoint sectionPoint(StructurePrimitive const& pipe, Vec3<double> const& point_mm) {
    Vec3<double> const local = structureLocalPoint(pipe, point_mm);
    bool const bend = pipe.kind == StructureKind::k_bend;
    double const across = bend ? bendMeridianAt(pipe, point_mm.x, point_mm.y).s_mm : local.x;
    double const up = bend ? local.z : local.z - pipe.slope * local.y;
    double const middle_rad = pipe.sweep_start_rad + 0.5 * pipe.sweep_rad;
    return {std::hypot(across, up),
            std::remainder(std::atan2(across, -up) - middle_rad, 2.0 * std::numbers::pi)};
}

/// \brief Whether `point_mm` lies over the outer shell of `pipe`: at an angle of its sweep, or past
///   an end of it by at most `beyond_rad`, no deeper than `slack_mm` inside the shell.
/// \pre `isPipe(pipe)`.
bool onOuterShell(StructurePrimitive const& pipe, Vec3<double> const& point_mm, double slack_mm,
                  double beyond_rad = 0.0) {
    SectionPoint const point = sectionPoint(pipe, point_mm);
    return point.radius_mm >= pipeOuterRadius(pipe) - slack_mm &&
           std::abs(point.from_middle_rad) <= 0.5 * pipe.sweep_rad + beyond_rad;
}

/// \brief Where a rope round the outer shell of the arc `pipe` crosses an end of its sweep: its
///   end when `at_end`, else its start; the point there nearest to `point_mm`.
/// \detail The line of these points runs along the tilted axis, so the point keeps its coordinate
///   along that axis. Keeping the horizontal one instead would shift it a little the same way every
///   tick: the stand-in cylinder pushes contacts out at right angles to the axis, not level.
/// \pre `pipe.kind == StructureKind::k_arc`.
Vec3<double> shellPointAtSweepEnd(StructurePrimitive const& pipe, Vec3<double> const& point_mm,
                                  bool at_end) {
    double const angle = pipe.sweep_start_rad + (at_end ? pipe.sweep_rad : 0.0);
    double const radius_mm = pipeOuterRadius(pipe) + k_rope_radius_mm;
    double const across = radius_mm * std::sin(angle);
    double const up = -radius_mm * std::cos(angle);
    Vec3<double> const local = structureLocalPoint(pipe, point_mm);
    double const along = (local.y + pipe.slope * (local.z - up)) / (1.0 + pipe.slope * pipe.slope);
    return structureWorldPoint(pipe, {across, along, pipe.slope * along + up});
}

/// \brief Whether a rope with these two contacts lies on the outer shell of `pipe`, not on the
///   part of its stand-in cylinder that has left the shell; either contact may lie past an end of
///   the sweep by `beyond_rad`.
bool liesOnShell(StructurePrimitive const& pipe, Vec3<double> const& far_point_mm,
                 Vec3<double> const& owner_point_mm, double beyond_rad = 0.0) {
    return onOuterShell(pipe, far_point_mm, k_shell_slack_mm, beyond_rad) &&
           onOuterShell(pipe, owner_point_mm, k_shell_slack_mm, beyond_rad);
}

/// \brief The part of `edge` whose distance from a leg counts: its extent, an unlimited end cut off
///   k_tangent_mm from the place it was taken at.
std::pair<Vec3<double>, Vec3<double>> edgeSegment(RopeAxis const& edge) {
    constexpr double k_tangent_mm = 500.0;
    double const from = std::isinf(edge.extent_min_mm) ? -k_tangent_mm : edge.extent_min_mm;
    double const to = std::isinf(edge.extent_max_mm) ? k_tangent_mm : edge.extent_max_mm;
    return {edge.origin_mm + edge.direction * from, edge.origin_mm + edge.direction * to};
}

/// \brief The insertion solve of the nearest edge of `structures[hit.solid_index]` that holds, of
///   those within `reach_mm` (plus the edge's own radius) of the leg `far_side_mm`->
///   `owner_side_mm`; ties by feature. Nullopt when none holds. With `only_winding` the other
///   winding does not count.
std::optional<RopePivot> nearestEdgeSolve(std::span<StructurePrimitive const> structures,
                                          LegHit const& hit, Vec3<double> const& far_side_mm,
                                          Vec3<double> const& owner_side_mm, double reach_mm,
                                          std::optional<int> only_winding = std::nullopt) {
    constexpr std::uint8_t k_most_edges = 12;
    std::vector<std::pair<double, std::uint8_t>> edges;
    for (std::uint8_t feature = 0; feature < k_most_edges; ++feature) {
        std::optional<RopeAxis> const axis =
            ropePivotAxis(structures[hit.solid_index], RopePivotKind::k_edge, feature, far_side_mm,
                          owner_side_mm, hit.point_mm, k_rope_radius_mm);
        if (!axis.has_value()) continue;
        auto const [start, end] = edgeSegment(*axis);
        double const distance = segmentDistance(start, end, far_side_mm, owner_side_mm);
        if (distance <= reach_mm + axis->radius_mm) edges.emplace_back(distance, feature);
    }
    std::ranges::sort(edges);
    for (auto const& [distance, feature] : edges) {
        std::optional<RopePivot> const pivot =
            insertionSolve(structures, hit.solid_index, RopePivotKind::k_edge, feature, far_side_mm,
                           owner_side_mm, hit.point_mm, only_winding);
        if (pivot.has_value()) return pivot;
    }
    return std::nullopt;
}

/// \brief `classifyContact` for a pipe: the nearest rim that holds, else the outer shell, else on a
///   bend the contact as a point; nullopt for a leg that meets the pipe's wall from inside.
/// \detail Beside a rim of this pipe only the shell can follow, beside its shell only a rim wound
///   as the shell is: the rope runs over the lip one way round.
/// \todo ISSUE 26-12-22-59 A rope across a curved pipe snaps in up to two of five runs
std::optional<RopePivot> classifyPipe(std::span<StructurePrimitive const> structures,
                                      LegHit const& hit, Vec3<double> const& far_side_mm,
                                      Vec3<double> const& owner_side_mm, RopePivot const* beside) {
    StructurePrimitive const& pipe = structures[hit.solid_index];
    bool const same_pipe = beside != nullptr && beside->structure == hit.solid_index;
    bool const beside_rim = same_pipe && beside->kind == RopePivotKind::k_edge;
    bool const beside_shell = same_pipe && beside->kind == RopePivotKind::k_round;
    if (!beside_rim) {
        std::optional<int> const winding =
            beside_shell ? std::optional<int>{beside->winding} : std::nullopt;
        std::optional<RopePivot> const rim =
            nearestEdgeSolve(structures, hit, far_side_mm, owner_side_mm, k_rim_reach_mm, winding);
        if (rim.has_value()) return rim;
    }
    if (!onOuterShell(pipe, hit.point_mm, k_shell_contact_mm)) return std::nullopt;
    std::optional<RopePivot> const shell =
        insertionSolve(structures, hit.solid_index, RopePivotKind::k_round, 0, far_side_mm,
                       owner_side_mm, hit.point_mm);
    if (shell.has_value() &&
        liesOnShell(pipe, toMm(shell->far_point), toMm(shell->owner_point), k_sweep_end_rad)) {
        return shell;
    }
    if (pipe.kind == StructureKind::k_arc) return std::nullopt;
    return pointPivot(hit.solid_index, hit.point_mm + hit.normal * k_rope_radius_mm);
}

/// \brief The pivot a rope from `far_side_mm` to `owner_side_mm` takes on the solid it met at
///   `hit`; nullopt (always for a solid that is no map structure) snaps the rope. `beside` is the
///   pivot at an end of that leg, null when both ends are the rope's own.
/// \todo ISSUE 26-12-22-58 A rope over a tower's rim or a capsule's cap still bends at points
std::optional<RopePivot> classifyContact(std::span<StructurePrimitive const> structures,
                                         LegHit const& hit, Vec3<double> const& far_side_mm,
                                         Vec3<double> const& owner_side_mm,
                                         RopePivot const* beside) {
    std::size_t const index = hit.solid_index;
    if (index >= structures.size()) return std::nullopt;
    StructurePrimitive const& structure = structures[index];
    auto const round = [&] {
        return insertionSolve(structures, index, RopePivotKind::k_round, 0, far_side_mm,
                              owner_side_mm, hit.point_mm);
    };
    auto const point = [&] {
        return pointPivot(index, hit.point_mm + hit.normal * k_rope_radius_mm);
    };
    switch (structure.kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge:
            return nearestEdgeSolve(structures, hit, far_side_mm, owner_side_mm,
                                    std::numeric_limits<double>::infinity());
        case StructureKind::k_frustum: {
            double const bottom = structure.center_z_mm - structure.half_z_mm;
            double const top = structure.center_z_mm + structure.half_z_mm;
            bool const on_side = hit.point_mm.z > bottom + k_rope_radius_mm &&
                                 hit.point_mm.z < top - k_rope_radius_mm;
            return on_side ? round() : point();
        }
        case StructureKind::k_sphere:
            return round();
        case StructureKind::k_capsule: {
            std::optional<RopeAxis> const axis =
                ropePivotAxis(structure, RopePivotKind::k_round, 0, far_side_mm, owner_side_mm,
                              hit.point_mm, k_rope_radius_mm);
            double const t = dot(hit.point_mm - axis->origin_mm, axis->direction);
            bool const on_side = t > k_rope_radius_mm && t < axis->extent_max_mm - k_rope_radius_mm;
            return on_side ? round() : point();
        }
        case StructureKind::k_arc:
        case StructureKind::k_bend:
            return classifyPipe(structures, hit, far_side_mm, owner_side_mm, beside);
    }
    return std::nullopt;
}

/// \brief Whether `pivot` may join `grapple`'s pivots: room left and no second `k_edge`.
bool admits(AgentGrapple const& grapple, RopePivot const& pivot) {
    if (grapple.pivot_count >= k_rope_max_pivots) return false;
    if (pivot.kind != RopePivotKind::k_edge) return true;
    return std::none_of(grapple.pivots.begin(), grapple.pivots.begin() + grapple.pivot_count,
                        [](RopePivot const& p) { return p.kind == RopePivotKind::k_edge; });
}

void insertFront(AgentGrapple& grapple, RopePivot const& pivot) {
    for (std::size_t i = grapple.pivot_count; i > 0; --i) grapple.pivots[i] = grapple.pivots[i - 1];
    grapple.pivots[0] = pivot;
    ++grapple.pivot_count;
}

void appendBack(AgentGrapple& grapple, RopePivot const& pivot) {
    grapple.pivots[grapple.pivot_count] = pivot;
    ++grapple.pivot_count;
}

/// \brief The axis the stored `pivot` wraps between its two rope neighbours, or nullopt.
/// \pre `pivot.structure < structures.size()`.
std::optional<RopeAxis> pivotAxis(std::span<StructurePrimitive const> structures,
                                  RopePivot const& pivot, Vec3<double> const& far_side_mm,
                                  Vec3<double> const& owner_side_mm) {
    return ropePivotAxis(structures[pivot.structure], pivot.kind, pivot.feature, far_side_mm,
                         owner_side_mm, toMm(pivot.owner_point), k_rope_radius_mm);
}

/// \brief The arc length the rope runs over `pivot` (0 for a pivot without an axis).
double pivotArcLength(RopePivot const& pivot, Vec3<double> const& far_neighbour,
                      Vec3<double> const& owner_neighbour,
                      std::span<StructurePrimitive const> structures) {
    if (pivot.structure >= structures.size()) return 0.0;
    std::optional<RopeAxis> const axis =
        pivotAxis(structures, pivot, far_neighbour, owner_neighbour);
    if (!axis.has_value()) return length(toMm(pivot.far_point) - toMm(pivot.owner_point));
    double const wrapped = static_cast<double>(pivot.wrapped_urad) * 1e-6;
    double const far_axial = dot(toMm(pivot.far_point) - axis->origin_mm, axis->direction);
    double const owner_axial = dot(toMm(pivot.owner_point) - axis->origin_mm, axis->direction);
    return wrappedLength(*axis, wrapped, far_axial, owner_axial);
}

/// \brief What the rules of `updateRopePivots` read beside the pivots: the solids, both rope ends
///   and the map structure the hook sits on (none for any other far end).
struct RopeSetting {
    std::span<StructurePrimitive const> structures;
    SolidSet solids;
    Vec3<double> far_mm;
    Vec3<double> owner_mm;
    std::optional<std::size_t> anchor_structure;
};

/// \brief What a stored pivot becomes for this tick's rope ends, far side first: nothing when the
///   rope has left it, itself, or a pipe's shell with the rims beside it.
struct SolvedPivots {
    std::array<RopePivot, 3> pivots{};
    std::size_t count = 0;
    bool clamped = false;  ///< An edge the rope has passed one end of.
};

void add(SolvedPivots& solved, std::optional<RopePivot> const& pivot) {
    if (pivot.has_value()) solved.pivots[solved.count++] = *pivot;
}

/// \brief `pivot` with the contacts `far_point_mm` and `owner_point_mm` and the wrap `wrapped_rad`,
///   rounded as it is stored.
RopePivot storedPivot(RopePivot pivot, Vec3<double> const& far_point_mm,
                      Vec3<double> const& owner_point_mm, double wrapped_rad) {
    pivot.far_point = toExactPoint(far_point_mm);
    pivot.owner_point = toExactPoint(owner_point_mm);
    pivot.wrapped_urad = static_cast<std::int32_t>(std::llround(wrapped_rad * 1e6));
    return pivot;
}

/// \brief `point_mm` turned by `angle_rad` about `axis` and moved by `along_mm` along it.
Vec3<double> turnedAbout(RopeAxis const& axis, Vec3<double> const& point_mm, double angle_rad,
                         double along_mm) {
    Vec3<double> const rel = point_mm - axis.origin_mm;
    double const z = dot(rel, axis.direction);
    Vec3<double> const out = rel - axis.direction * z;
    return axis.origin_mm + axis.direction * (z + along_mm) + out * std::cos(angle_rad) +
           cross(axis.direction, out) * std::sin(angle_rad);
}

/// \brief The pivots around one that is being solved: `toward_owner` those still to be solved,
///   the nearest last; `toward_far` those solved, the nearest last.
struct PivotNeighbours {
    std::span<RopePivot const> toward_owner;
    std::span<RopePivot const> toward_far;
};

/// \brief Whether `solved` fits between `neighbours` by the rule of `admits`: at most
///   k_rope_max_pivots pivots, one of them a `k_edge`.
bool fitsBetween(SolvedPivots const& solved, PivotNeighbours const& neighbours) {
    auto const edges = [](std::span<RopePivot const> pivots) {
        return std::ranges::count(pivots, RopePivotKind::k_edge, &RopePivot::kind);
    };
    std::span<RopePivot const> const own{solved.pivots.data(), solved.count};
    return own.size() + neighbours.toward_owner.size() + neighbours.toward_far.size() <=
               k_rope_max_pivots &&
           edges(own) + edges(neighbours.toward_owner) + edges(neighbours.toward_far) <= 1;
}

/// \brief An end of a pipe's sweep a shell contact lies at: its end when `at_end`, else its start,
///   and how far past it the contact lies, by its angle in the cross-section (negative: before it).
struct SweepEnd {
    bool at_end = false;
    double past_rad = 0.0;
};

/// \brief Whether and how far the shell contact `point_mm` has passed the end of `pipe`'s sweep the
///   rope leaves the shell by there: its end when `at_end`, else its start. Nullopt while the rope
///   lies on the shell there.
/// \detail Anywhere in the opening the contact is measured from that end, from 0 up to the whole
///   opening. With `beside_rim` the rope already goes on over that end, and a contact up to
///   k_sweep_end_rad before it lies at it too: rounding to whole mm shifts the contact by a little
///   either way, and the rim would come and go.
/// \pre `isPipe(pipe)`.
std::optional<SweepEnd> passedSweepEnd(StructurePrimitive const& pipe, Vec3<double> const& point_mm,
                                       bool at_end, bool beside_rim) {
    double const from_middle = sectionPoint(pipe, point_mm).from_middle_rad;
    double const half_sweep = 0.5 * pipe.sweep_rad;
    double const past = (at_end ? from_middle : -from_middle) - half_sweep;
    if (std::abs(from_middle) <= half_sweep) {
        if (beside_rim && past > -k_sweep_end_rad) return SweepEnd{at_end, past};
        return std::nullopt;
    }
    return SweepEnd{at_end, past > 0.0 ? past : past + 2.0 * std::numbers::pi};
}

/// \brief The nearest of the pivots `beside` when it is a rim of the pipe `structure`, else null.
RopePivot const* rimBeside(std::span<RopePivot const> beside, std::size_t structure) {
    if (beside.empty()) return nullptr;
    RopePivot const& pivot = beside.back();
    bool const rim = pivot.kind == RopePivotKind::k_edge && pivot.structure == structure;
    return rim ? &pivot : nullptr;
}

/// \brief Step 2 of `updateRopePivots` for the shell pivot `pivot` when a contact of its
///   `solution` about `axis` has passed an end of the sweep: the rope lies on the shell up to that
///   end and goes on over the rim there. Nullopt when no contact has.
/// \detail The winding names the end: the wrap runs from the far contact to the owner's by it about
///   the axis (local +y), so with -1 the owner's contact leaves the shell at the sweep's end and
///   the far one at its start, with +1 the other way round. Each contact past its end is turned
///   back by the angle it has passed it by, its axial coordinate in proportion, and on a sloped arc
///   put on the rope's line at that end. The rim of that end joins beside it, wound as the shell
///   is, unless a rim of the pipe is there already or that winding does not hold yet. With no wrap
///   left the rim stands alone between the two neighbours, wound the same way: that of the contact
///   less far past its end when both are past. No pivots at all when a contact lies off the shell
///   (the axis only stands in for the shell of a slope or bend), or the pivots do not fit the
///   budget.
/// \pre `solution.holds`; `isPipe` of `pivot`'s structure.
std::optional<SolvedPivots> shellWithRims(RopeSetting const& rope, RopePivot const& pivot,
                                          RopeAxis const& axis, PivotSolution const& solution,
                                          Vec3<double> const& far_side_mm,
                                          Vec3<double> const& owner_side_mm,
                                          PivotNeighbours const& neighbours) {
    constexpr double k_any_angle_rad = std::numbers::pi;
    StructurePrimitive const& pipe = rope.structures[pivot.structure];
    bool const sloped_arc = pipe.kind == StructureKind::k_arc && pipe.slope != 0.0;
    RopePivot const* const owner_rim = rimBeside(neighbours.toward_owner, pivot.structure);
    RopePivot const* const far_rim = rimBeside(neighbours.toward_far, pivot.structure);
    bool const owner_at_end = pivot.winding < 0;
    bool const far_at_end = pivot.winding > 0;
    auto const beside_rim_of = [&](RopePivot const* beside, bool at_end) {
        return sloped_arc && beside != nullptr && beside->feature / 2 == (at_end ? 1 : 0);
    };
    std::optional<SweepEnd> const owner_end = passedSweepEnd(
        pipe, solution.owner_point_mm, owner_at_end, beside_rim_of(owner_rim, owner_at_end));
    std::optional<SweepEnd> const far_end =
        passedSweepEnd(pipe, solution.far_point_mm, far_at_end, beside_rim_of(far_rim, far_at_end));
    if (!owner_end.has_value() && !far_end.has_value()) return std::nullopt;
    if (!liesOnShell(pipe, solution.far_point_mm, solution.owner_point_mm, k_any_angle_rad)) {
        return SolvedPivots{};
    }

    auto const rim = [&](bool at_end, Vec3<double> const& from_mm, Vec3<double> const& to_mm,
                         Vec3<double> const& near_mm) {
        int const outer = pipe.arc_edge == ArcEdge::k_rounded ? 0 : 1;
        auto const feature = static_cast<std::uint8_t>((at_end ? 2 : 0) + outer);
        return insertionSolve(rope.structures, pivot.structure, RopePivotKind::k_edge, feature,
                              from_mm, to_mm, near_mm, pivot.winding);
    };
    double const owner_cut = owner_end.has_value() ? owner_end->past_rad : 0.0;
    double const far_cut = far_end.has_value() ? far_end->past_rad : 0.0;
    double const left_rad = solution.wrapped_rad - owner_cut - far_cut;

    SolvedPivots solved;
    if (left_rad <= 0.0) {
        bool const at_owner = owner_end.has_value() &&
                              (!far_end.has_value() || owner_end->past_rad <= far_end->past_rad);
        add(solved, rim((at_owner ? owner_end : far_end)->at_end, far_side_mm, owner_side_mm,
                        at_owner ? solution.owner_point_mm : solution.far_point_mm));
        return fitsBetween(solved, neighbours) ? solved : SolvedPivots{};
    }
    double const along_per_rad =
        dot(solution.owner_point_mm - solution.far_point_mm, axis.direction) / solution.wrapped_rad;
    double const winding = pivot.winding;
    Vec3<double> owner_point = turnedAbout(axis, solution.owner_point_mm, -winding * owner_cut,
                                           -along_per_rad * owner_cut);
    Vec3<double> far_point =
        turnedAbout(axis, solution.far_point_mm, winding * far_cut, along_per_rad * far_cut);
    double const beyond_rad = sloped_arc ? k_arc_turned_rad : k_sweep_end_rad;
    if (!liesOnShell(pipe, far_point, owner_point, beyond_rad)) {
        return SolvedPivots{};
    }
    if (sloped_arc && owner_end.has_value()) {
        owner_point = shellPointAtSweepEnd(pipe, owner_point, owner_end->at_end);
    }
    if (sloped_arc && far_end.has_value()) {
        far_point = shellPointAtSweepEnd(pipe, far_point, far_end->at_end);
    }
    if (far_end.has_value() && far_rim == nullptr) {
        add(solved, rim(far_end->at_end, far_side_mm, far_point, far_point));
    }
    add(solved, storedPivot(pivot, far_point, owner_point, left_rad));
    if (owner_end.has_value() && owner_rim == nullptr) {
        add(solved, rim(owner_end->at_end, owner_point, owner_side_mm, owner_point));
    }
    return fitsBetween(solved, neighbours) ? solved : SolvedPivots{};
}

/// \brief Step 2 of `updateRopePivots` for one stored `pivot` between its `neighbours` (the rope's
///   ends where there is none).
/// \pre `pivot` is a `k_point` or has a `pivotAxis`.
/// \todo ISSUE 26-12-22-61 A rope over the corner of a tilted box can hang there or snap
SolvedPivots solveStoredPivot(RopeSetting const& rope, RopePivot const& pivot,
                              PivotNeighbours const& neighbours) {
    Vec3<double> const far_side_mm = neighbours.toward_far.empty()
                                         ? rope.far_mm
                                         : toMm(neighbours.toward_far.back().owner_point);
    Vec3<double> const owner_side_mm = neighbours.toward_owner.empty()
                                           ? rope.owner_mm
                                           : toMm(neighbours.toward_owner.back().far_point);
    if (pivot.kind == RopePivotKind::k_point) {
        if (legClear(rope.solids, far_side_mm, owner_side_mm)) return {};
        return {{pivot}, 1};
    }
    std::optional<RopeAxis> const axis =
        pivotAxis(rope.structures, pivot, far_side_mm, owner_side_mm);
    PivotSolution const solution =
        solvePivot(*axis, pivot.winding, static_cast<double>(pivot.wrapped_urad) * 1e-6,
                   far_side_mm, owner_side_mm, pivot.kind == RopePivotKind::k_edge);
    if (!solution.holds) return {};
    if (solution.clamped && legClear(rope.solids, far_side_mm, owner_side_mm)) return {};
    StructurePrimitive const& structure = rope.structures[pivot.structure];
    if (pivot.kind == RopePivotKind::k_round && isPipe(structure)) {
        std::optional<SolvedPivots> const over_rim =
            shellWithRims(rope, pivot, *axis, solution, far_side_mm, owner_side_mm, neighbours);
        if (over_rim.has_value()) return *over_rim;
        if (!liesOnShell(structure, solution.far_point_mm, solution.owner_point_mm)) return {};
    }
    return {
        {storedPivot(pivot, solution.far_point_mm, solution.owner_point_mm, solution.wrapped_rad)},
        1,
        solution.clamped};
}

/// \brief Where the rope runs on toward the owner from: a pivot's owner contact or the far end.
struct LegStart {
    Vec3<double> point_mm;
    RopePivot const* pivot = nullptr;  ///< Null at the far end.
};

/// \brief The start of the leg toward the owner behind the first `skipped` pivots of `grapple`.
/// \detail The result points into `grapple`.
/// \pre `skipped <= grapple.pivot_count`.
LegStart ownerLegStart(RopeSetting const& rope, AgentGrapple const& grapple, std::size_t skipped) {
    if (skipped == grapple.pivot_count) return {rope.far_mm, nullptr};
    RopePivot const& pivot = grapple.pivots[skipped];
    return {toMm(pivot.owner_point), &pivot};
}

/// \brief The first solid the leg from `start` to `to_mm` meets, the anchor's structure left out
///   when it starts at the far end.
std::optional<LegHit> sweepOwnerLeg(RopeSetting const& rope, LegStart const& start,
                                    Vec3<double> const& to_mm) {
    return sweepLeg(rope.solids, start.point_mm, to_mm, [&](std::size_t j) {
        return !(start.pivot == nullptr && j == rope.anchor_structure);
    });
}

/// \brief The edge that takes the place of `grapple`'s first pivot when the rope has passed the end
///   of its edge and meets `hit`: the one the rope bends over from the neighbour behind that pivot,
///   with both its legs clear. Nullopt when there is none.
/// \pre `grapple.pivot_count > 0`.
std::optional<RopePivot> nextEdgeAlong(RopeSetting const& rope, AgentGrapple const& grapple,
                                       LegHit const& hit) {
    LegStart const start = ownerLegStart(rope, grapple, 1);
    std::optional<RopePivot> const next =
        classifyContact(rope.structures, hit, start.point_mm, rope.owner_mm, start.pivot);
    if (!next.has_value() || next->kind != RopePivotKind::k_edge) return std::nullopt;
    if (sweepOwnerLeg(rope, start, toMm(next->far_point)).has_value()) return std::nullopt;
    if (!legClear(rope.solids, toMm(next->owner_point), rope.owner_mm)) return std::nullopt;
    return next;
}

/// \brief Step 3 of `updateRopePivots`: the pivot the leg to the owner takes joins `grapple`'s at
///   the front, or replaces the first one when `front_clamped` (the rope has passed the end of its
///   edge). Returns false when the rope snaps.
bool wrapOwnerLeg(RopeSetting const& rope, AgentGrapple& grapple, bool front_clamped) {
    LegStart const start = ownerLegStart(rope, grapple, 0);
    std::optional<LegHit> const hit = sweepOwnerLeg(rope, start, rope.owner_mm);
    if (!hit.has_value()) return true;
    std::optional<RopePivot> const pivot =
        classifyContact(rope.structures, *hit, start.point_mm, rope.owner_mm, start.pivot);
    if (pivot.has_value() && admits(grapple, *pivot)) {
        insertFront(grapple, *pivot);
        return true;
    }
    if (!front_clamped) return false;
    std::optional<RopePivot> const next = nextEdgeAlong(rope, grapple, *hit);
    if (!next.has_value()) return false;
    grapple.pivots[0] = *next;
    return true;
}

/// \brief Where a rope hooked at `anchor_mm` on the flat top (`top`) or bottom of `frustum` bends
///   over the rim toward `y_mm`: the point where it is shortest, of those `y_mm` can see.
/// \detail The rim circle lies a rope radius outside the rim and beyond the face. With a_y the
///   angle of `y_mm` about the frustum's axis, rho its distance from the axis and R_y the radius at
///   its height of the cone through that circle, it sees the circle within acos(R_y / rho) of a_y,
///   for rho <= R_y only at a_y. Searched from a_y the short way round toward the anchor's angle:
///   the length can have two minima there, so the best of k_rim_steps equal steps is refined by
///   golden section between its two neighbours. For `y_mm` on the axis a_y is the anchor's angle.
/// \pre `frustum.kind == StructureKind::k_frustum`.
Vec3<double> rimPointInSight(StructurePrimitive const& frustum, bool top,
                             Vec3<double> const& anchor_mm, Vec3<double> const& y_mm) {
    constexpr int k_rim_steps = 16;
    double const outward = top ? 1.0 : -1.0;
    double const rim_mm = (top ? frustum.top_radius_mm : frustum.radius_mm) + k_rope_radius_mm;
    Vec3<double> const centre{
        frustum.center_x_mm, frustum.center_y_mm,
        frustum.center_z_mm + outward * (frustum.half_z_mm + k_rope_radius_mm)};
    auto const rim_point = [&](double angle_rad) {
        return centre + Vec3<double>{std::cos(angle_rad), std::sin(angle_rad), 0.0} * rim_mm;
    };
    auto const rope_length = [&](double angle_rad) {
        Vec3<double> const point = rim_point(angle_rad);
        return length(point - anchor_mm) + length(point - y_mm);
    };
    Vec3<double> const to_anchor = anchor_mm - centre;
    Vec3<double> const to_y = y_mm - centre;
    double const anchor_rad = std::atan2(to_anchor.y, to_anchor.x);
    double const distance_mm = std::hypot(to_y.x, to_y.y);
    double const y_rad = distance_mm > 0.0 ? std::atan2(to_y.y, to_y.x) : anchor_rad;
    double const taper =
        ropePivotAxis(frustum, RopePivotKind::k_round, 0, anchor_mm, y_mm, y_mm, k_rope_radius_mm)
            ->taper;
    double const radius_at_y_mm = rim_mm + taper * to_y.z;
    if (distance_mm <= radius_at_y_mm) return rim_point(y_rad);

    double const sight_rad = std::acos(std::clamp(radius_at_y_mm / distance_mm, -1.0, 1.0));
    double const way_rad = std::clamp(std::remainder(anchor_rad - y_rad, 2.0 * std::numbers::pi),
                                      -sight_rad, sight_rad);
    auto const step_angle = [&](int step) { return y_rad + way_rad * step / k_rim_steps; };
    int best_step = 0;
    for (int step = 1; step <= k_rim_steps; ++step) {
        if (rope_length(step_angle(step)) < rope_length(step_angle(best_step))) best_step = step;
    }
    auto const [low, high] = std::minmax(
        {step_angle(std::max(best_step - 1, 0)), step_angle(std::min(best_step + 1, k_rim_steps))});
    double const refined = goldenSectionMinimum(low, high, rope_length);
    double const best = step_angle(best_step);
    return rim_point(rope_length(refined) <= rope_length(best) ? refined : best);
}

/// \brief Step 5 of `updateRopePivots`: the rope entering the anchor's own structure.
/// \detail Y is the last pivot's far contact, or the owner end. The rope enters a convex structure
///   when Y lies behind the face plane at the anchor and the leg from the anchor to Y, swept
///   against that structure alone, touches it. A pipe is no convex shape: its leg is always swept,
///   from the surface point under the anchor raised by one rope radius. Returns false when the rope
///   snaps.
/// \pre `rope.anchor_structure` has a value.
bool wrapAnchorStructure(RopeSetting const& rope, AgentGrapple& grapple) {
    std::size_t const anchor_structure = *rope.anchor_structure;
    StructurePrimitive const& structure = rope.structures[anchor_structure];
    Vec3<double> const anchor_mm = rope.far_mm;
    RopePivot const* const last =
        grapple.pivot_count > 0 ? &grapple.pivots[grapple.pivot_count - 1] : nullptr;
    Vec3<double> const y = last != nullptr ? toMm(last->far_point) : rope.owner_mm;
    NearestSurface const surface = nearestStructureSurface(
        rope.structures.subspan(anchor_structure, 1), fromMm(anchor_mm), k_anchor_search_mm * mm);
    if (!surface.found) return true;
    Vec3<double> const surface_mm = toMm(surface.point);
    bool const pipe = isPipe(structure);
    if (!pipe && dot(y - surface_mm, surface.normal) >= 0.0) return true;
    Vec3<double> const leg_start =
        pipe ? surface_mm + surface.normal * k_rope_radius_mm : anchor_mm;
    std::optional<LegHit> const entry =
        sweepLeg(rope.structures, leg_start, y,
                 [anchor_structure](std::size_t j) { return j == anchor_structure; });
    if (!entry.has_value()) return true;
    std::optional<RopePivot> pivot;
    switch (structure.kind) {
        case StructureKind::k_frustum:
            if (std::abs(surface.normal.z) > 0.999) {
                pivot =
                    pointPivot(anchor_structure,
                               rimPointInSight(structure, surface.normal.z > 0.0, anchor_mm, y));
                break;
            }
            [[fallthrough]];
        case StructureKind::k_box:
        case StructureKind::k_wedge:
        case StructureKind::k_sphere:
        case StructureKind::k_capsule:
        case StructureKind::k_arc:
        case StructureKind::k_bend:
            pivot = classifyContact(rope.structures, *entry, leg_start, y, last);
            break;
    }
    if (!pivot.has_value() || !admits(grapple, *pivot)) return false;
    appendBack(grapple, *pivot);
    return true;
}

}  // namespace

Vec3<Length> grappleOwnerEnd(PlayerState const& owner, std::optional<Slice> const& clamp) {
    return grappleMuzzlePoint(owner, weaponAimOf(owner, clamp).frame);
}

Length grappleMaxLength(Length attach_length) {
    Length const stretch =
        std::max<Length>(attach_length * k_grapple_spec.stretch_ratio, k_grapple_spec.min_stretch);
    return attach_length + stretch;
}

RopeImpulse ropeImpulse(RopeEnd const& owner, RopeEnd const& far, Length length,
                        Length attach_length, SecondF64 dt) {
    double const w_o = owner.mass.has_value() ? 1.0 / owner.mass->numerical_value_in(kg) : 0.0;
    double const w_f = far.mass.has_value() ? 1.0 / far.mass->numerical_value_in(kg) : 0.0;
    double const w = w_o + w_f;
    if (w <= 0.0) return {};

    double const length_m = length.numerical_value_in(m);
    double const attach_m = attach_length.numerical_value_in(m);
    double const rest_m = attach_m * k_grapple_spec.rest_ratio;
    double const dt_s = dt.numerical_value_in(s);
    Vec3d const owner_toward{owner.toward.x, owner.toward.y, owner.toward.z};
    Vec3d const far_toward{far.toward.x, far.toward.y, far.toward.z};

    double spring_impulse = 0.0;
    if (rest_m < length_m && rest_m < attach_m) {
        double const fraction = std::clamp((length_m - rest_m) / (attach_m - rest_m), 0.0, 1.0);
        double const accel =
            k_grapple_spec.full_stretch_accel.numerical_value_in(m / (s * s)) * fraction;
        spring_impulse = accel / w * dt_s;
    }
    Vec3d delta_owner = owner_toward * (spring_impulse * w_o);
    Vec3d delta_far = far_toward * (spring_impulse * w_f);

    double const max_m = grappleMaxLength(attach_length).numerical_value_in(m);
    if (length_m >= max_m) {
        Vec3d const owner_velocity{owner.velocity.x.numerical_value_in(m / s),
                                   owner.velocity.y.numerical_value_in(m / s),
                                   owner.velocity.z.numerical_value_in(m / s)};
        Vec3d const far_velocity{far.velocity.x.numerical_value_in(m / s),
                                 far.velocity.y.numerical_value_in(m / s),
                                 far.velocity.z.numerical_value_in(m / s)};
        double const v_sep = -dot(owner_velocity + delta_owner, owner_toward) -
                             dot(far_velocity + delta_far, far_toward);
        double const bias = k_grapple_spec.constraint_bias * (length_m - max_m) / dt_s;
        double const total = v_sep + bias;
        if (total > 0.0) {
            double const j = total / w;
            delta_owner = delta_owner + owner_toward * (j * w_o);
            delta_far = delta_far + far_toward * (j * w_f);
        }
    }
    return {Vec3<Speed>{delta_owner.x * (m / s), delta_owner.y * (m / s), delta_owner.z * (m / s)},
            Vec3<Speed>{delta_far.x * (m / s), delta_far.y * (m / s), delta_far.z * (m / s)}};
}

RopeUpdate updateRopePivots(AgentGrapple* grapple, Vec3<Length> const& owner_end,
                            Vec3<Length> const& far_end, GameMap const& map, SolidSet solids) {
    std::span<StructurePrimitive const> const structures = map.structures;
    std::size_t const structure_count = structures.size();
    Vec3<double> const owner_mm = toMm(owner_end);
    Vec3<double> const far_mm = toMm(far_end);
    bool const anchored =
        grapple->phase == GrapplePhase::k_attached && grapple->target == GrappleTargetKind::k_world;
    std::optional<std::size_t> const anchor_structure =
        anchored && grapple->target_id < structure_count
            ? std::optional<std::size_t>{static_cast<std::size_t>(grapple->target_id)}
            : std::nullopt;

    for (std::size_t i = 0; i < grapple->pivot_count; ++i) {
        RopePivot const& pivot = grapple->pivots[i];
        if (pivot.structure >= structure_count) return RopeUpdate::k_snapped;
        if (pivot.kind == RopePivotKind::k_point) continue;
        if (!pivotAxis(structures, pivot, far_mm, owner_mm).has_value()) {
            return RopeUpdate::k_snapped;
        }
    }

    RopeSetting const rope{structures, solids, far_mm, owner_mm, anchor_structure};
    AgentGrapple updated = *grapple;
    std::array<RopePivot, k_rope_max_pivots> kept{};
    std::size_t kept_count = 0;
    bool front_clamped = false;
    std::span<RopePivot const> const stored{grapple->pivots.data(), grapple->pivot_count};
    for (std::size_t n = stored.size(); n > 0; --n) {
        SolvedPivots const solved = solveStoredPivot(
            rope, stored[n - 1], {stored.first(n - 1), std::span{kept}.first(kept_count)});
        if (solved.count == 0) continue;
        front_clamped = solved.clamped;
        for (std::size_t k = 0; k < solved.count; ++k) kept[kept_count++] = solved.pivots[k];
    }
    updated.pivots = {};
    for (std::size_t k = 0; k < kept_count; ++k) updated.pivots[k] = kept[kept_count - 1 - k];
    updated.pivot_count = static_cast<std::uint8_t>(kept_count);

    if (!wrapOwnerLeg(rope, updated, front_clamped)) return RopeUpdate::k_snapped;

    if (updated.pivot_count > 0) {
        RopePivot const& last = updated.pivots[updated.pivot_count - 1];
        Vec3<double> const x = toMm(last.far_point);
        auto const keep = [&](std::size_t j) {
            bool const leaves_tangent = last.kind == RopePivotKind::k_round &&
                                        j == last.structure && !isPipe(structures[j]);
            return !leaves_tangent && j != anchor_structure;
        };
        if (std::optional<LegHit> const hit = sweepLeg(solids, x, far_mm, keep)) {
            std::optional<RopePivot> const pivot =
                classifyContact(structures, *hit, far_mm, x, &last);
            if (!pivot.has_value() || !admits(updated, *pivot)) return RopeUpdate::k_snapped;
            appendBack(updated, *pivot);
        }
    }

    if (anchor_structure.has_value() && !wrapAnchorStructure(rope, updated)) {
        return RopeUpdate::k_snapped;
    }

    std::vector<std::pair<Vec3<double>, Vec3<double>>> legs;
    std::vector<double> leg_offsets;
    double travelled = 0.0;
    Vec3<double> leg_start = owner_mm;
    for (std::size_t i = 0; i < updated.pivot_count; ++i) {
        RopePivot const& pivot = updated.pivots[i];
        Vec3<double> const owner_point = toMm(pivot.owner_point);
        legs.emplace_back(leg_start, owner_point);
        leg_offsets.push_back(travelled);
        travelled += length(owner_point - leg_start);
        Vec3<double> const far_neighbour =
            i + 1 < updated.pivot_count ? toMm(updated.pivots[i + 1].owner_point) : far_mm;
        Vec3<double> const owner_neighbour =
            i > 0 ? toMm(updated.pivots[i - 1].far_point) : owner_mm;
        travelled += pivotArcLength(pivot, far_neighbour, owner_neighbour, structures);
        leg_start = toMm(pivot.far_point);
    }
    legs.emplace_back(leg_start, far_mm);
    leg_offsets.push_back(travelled);
    double const total = travelled + length(far_mm - leg_start);

    double const step_mm = k_grapple_spec.ground_step.numerical_value_in(mm);
    double const skip_mm = k_grapple_spec.end_skip.numerical_value_in(mm);
    for (std::size_t k = 0; k < legs.size(); ++k) {
        auto const& [from, to] = legs[k];
        double const leg_length = length(to - from);
        int const samples = static_cast<int>(std::floor(leg_length / step_mm));
        for (int sample = 0; sample <= samples + 1; ++sample) {
            double const along = std::min(sample * step_mm, leg_length);
            double const on_path = leg_offsets[k] + along;
            if (on_path <= skip_mm || total - on_path <= skip_mm) continue;
            Vec3<double> const point =
                leg_length > 0.0 ? from + (to - from) * (along / leg_length) : from;
            if (pointInSolidColumn(map, point.x * mm, point.y * mm, point.z * mm)) {
                return RopeUpdate::k_snapped;
            }
        }
        bool const hits_deployable = sweepLeg(solids, from, to, [&](std::size_t j) {
                                         return j >= structure_count;
                                     }).has_value();
        if (hits_deployable) return RopeUpdate::k_snapped;
        bool const middle = k > 0 && k + 1 < legs.size();
        if (middle) {
            std::size_t const near_structure = updated.pivots[k - 1].structure;
            std::size_t const far_structure = updated.pivots[k].structure;
            bool const crossed =
                sweepLeg(solids, from, to, [&](std::size_t j) {
                    return j < structure_count && j != near_structure && j != far_structure;
                }).has_value();
            if (crossed) return RopeUpdate::k_snapped;
        }
    }

    grapple->pivots = updated.pivots;
    grapple->pivot_count = updated.pivot_count;
    return RopeUpdate::k_intact;
}

namespace {

/// \brief The length of `owner`'s rope to `far_mm` over its stored pivots, its first stretch
///   measured from the launcher muzzle `grappleOwnerEnd(owner, clamp)`, not from `ropeOwnerEnd`.
double lengthFromMuzzle(PlayerState const& owner, std::optional<Slice> const& clamp,
                        Vec3<double> const& far_mm,
                        std::span<StructurePrimitive const> structures) {
    RopePath const path =
        ropePath(owner.live.grapple, toMm(ropeOwnerEnd(owner)), far_mm, structures);
    Vec3<double> const muzzle_mm = toMm(grappleOwnerEnd(owner, clamp));
    return path.length_mm - length(path.points_mm[1] - path.points_mm[0]) +
           length(path.points_mm[1] - muzzle_mm);
}

/// \brief The longest `owner`'s attached rope can be in this tick, its far end now at `far_mm`: a
///   taut rope never lengthens by more than its two ends move.
/// \pre `owner`'s pivots, `anchor` and `hook_velocity` are still those the last tick left.
/// \detail The path over the stored pivots between the ends they were solved for (the owner end
///   moved back by `position - prev_position`; the stored `anchor`, moved back by what
///   `carryRopeAnchors` added to it), plus how far either end moved since, plus
///   k_rope_jump_slack_mm.
double longestRopeAfterMove(PlayerState const& owner, Vec3<double> const& far_mm,
                            std::span<StructurePrimitive const> structures) {
    AgentBody const& body = owner.live.body;
    Vec3<double> const owner_moved = toMm(body.position) - toMm(body.prev_position);
    Vec3<double> const last_owner_mm = toMm(ropeOwnerEnd(owner)) - owner_moved;
    Vec3<Length> const carried = Vec3<Speed>{owner.live.grapple.hook_velocity} * k_physics_tick;
    Vec3<double> const last_far_mm = toMm(owner.live.grapple.anchor) - toMm(carried);
    RopePath const last = ropePath(owner.live.grapple, last_owner_mm, last_far_mm, structures);
    return last.length_mm + length(owner_moved) + length(far_mm - last_far_mm) +
           k_rope_jump_slack_mm;
}

}  // namespace

GrappleFlightOutcome advanceGrappleHook(WorldState* world, std::size_t owner_index,
                                        GameMap const& map, SolidSet solids) {
    PlayerState& owner = world->agents[owner_index];
    AgentGrapple& grapple = owner.live.grapple;
    if (grapple.remaining_ns == 0 * ns) {
        retract(grapple);
        return GrappleFlightOutcome::k_retracting;
    }
    HookFlightTick const flight = stepHookFlight(grapple.anchor, grapple.hook_velocity, map, solids,
                                                 world->agents, owner.spawn.agent_id, world->flags);
    Vec3<Length> const owner_end = ropeOwnerEnd(owner);
    if (flight.hit.has_value() && flight.hit->outcome == GrappleCastOutcome::k_ground) {
        grapple.anchor = flight.hit->anchor;
        retract(grapple);
        return GrappleFlightOutcome::k_retracting;
    }
    if (flight.hit.has_value()) {
        grapple.phase = GrapplePhase::k_attached;
        grapple.target = flight.hit->kind;
        grapple.target_id = flight.hit->target_id;
        std::size_t const structure_count = map.structures.size();
        if (grapple.target == GrappleTargetKind::k_world && grapple.target_id >= structure_count) {
            grapple.target = GrappleTargetKind::k_deployable;
            grapple.target_id = world->deployables[grapple.target_id - structure_count].spawn.id;
        }
        grapple.anchor = flight.hit->anchor;
        grapple.hook_velocity = Vec3<ExactSpeed>{};
        grapple.remaining_ns = 0 * ns;
        Vec3<Length> const far_end = toLengthVec(grapple.anchor);
        if (updateRopePivots(&grapple, owner_end, far_end, map, solids) == RopeUpdate::k_snapped) {
            clearRopeWithArmFloor(owner);
            return GrappleFlightOutcome::k_cleared;
        }
        RopePath const band = ropePath(grapple, toMm(owner_end), toMm(far_end), map.structures);
        grapple.attach_length_mm = static_cast<std::int32_t>(std::llround(band.length_mm));
        return GrappleFlightOutcome::k_attached;
    }
    grapple.anchor = flight.position;
    grapple.hook_velocity = flight.velocity;
    Vec3<Length> const far_end = toLengthVec(grapple.anchor);
    if (updateRopePivots(&grapple, owner_end, far_end, map, solids) == RopeUpdate::k_snapped) {
        clearRopeWithArmFloor(owner);
        return GrappleFlightOutcome::k_cleared;
    }
    double const flown_mm =
        lengthFromMuzzle(owner, effectiveConstraint(*world).plane, toMm(far_end), map.structures);
    if (flown_mm > k_grapple_spec.range.numerical_value_in(mm)) {
        retract(grapple);
        return GrappleFlightOutcome::k_retracting;
    }
    return GrappleFlightOutcome::k_flying;
}

namespace {

/// \brief The flag projectile of `k_flying` flag `flag_index` of `world`
///   (`flagProjectileId(flag_index, launches)`), or null when the flag is not flying or its
///   projectile is missing.
ProjectileState* flagProjectileOf(WorldState& world, std::size_t flag_index) {
    FlagState const& flag = world.flags[flag_index];
    if (flag.live.phase != FlagPhase::k_flying) return nullptr;
    std::uint64_t const id = flagProjectileId(flag_index, flag.live.launches);
    auto const it = std::ranges::find_if(
        world.projectiles, [id](ProjectileState const& p) { return p.spawn.id == id; });
    return it != world.projectiles.end() ? &*it : nullptr;
}

/// \brief The far end of an attached rope: centre, velocity and mass (nullopt = immovable).
struct FarEnd {
    Vec3<Length> center;
    Vec3<Speed> velocity;
    std::optional<KilogramF64> mass;
};

/// \brief The far end of `owner`'s attached rope in `next`, or nullopt when the rope detaches.
std::optional<FarEnd> resolveFarEnd(WorldState& next, PlayerState const& owner) {
    AgentGrapple const& grapple = owner.live.grapple;
    if (grapple.target == GrappleTargetKind::k_world) {
        return FarEnd{toLengthVec(grapple.anchor), Vec3<Speed>{}, std::nullopt};
    }
    if (grapple.target == GrappleTargetKind::k_deployable) {
        DeployableState const* const target =
            findDeployableById(next.deployables, grapple.target_id);
        if (target == nullptr || target->live.hitpoints <= 0) return std::nullopt;
        return FarEnd{toLengthVec(grapple.anchor), Vec3<Speed>{target->live.fall_velocity},
                      std::nullopt};
    }
    if (grapple.target == GrappleTargetKind::k_agent) {
        PlayerState const* const target = findAgentById(next.agents, grapple.target_id);
        if (target == nullptr || target->live.vitals.spawn_hold_remaining_ns > 0 * ns ||
            target->live.vitals.armor <= 0) {
            return std::nullopt;
        }
        return FarEnd{ropeOwnerEnd(*target), Vec3<Speed>{target->live.body.velocity},
                      suit::describe(target->spawn.suit_type).mass};
    }
    if (grapple.target != GrappleTargetKind::k_flag) return std::nullopt;
    std::size_t const flag_index = static_cast<std::size_t>(grapple.target_id);
    if (flag_index >= next.flags.size()) return std::nullopt;
    FlagState const& flag = next.flags[flag_index];
    if (flag.live.phase != FlagPhase::k_dropped && flag.live.phase != FlagPhase::k_flying) {
        return std::nullopt;
    }
    Vec3<Length> pole_base = toLengthVec(flag.live.position);
    Vec3<Speed> velocity{flag.live.velocity};
    if (ProjectileState const* const flying = flagProjectileOf(next, flag_index)) {
        pole_base = toLengthVec(flying->live.position) -
                    Vec3<Length>{0.0 * mm, 0.0 * mm,
                                 weapon::describe(weapon::ProjectileType::k_flag).radius};
        velocity = Vec3<Speed>{flying->live.velocity};
    }
    return FarEnd{pole_base + Vec3<Length>{0.0 * mm, 0.0 * mm, k_flag_pole_height_mm * 0.5},
                  velocity, weapon::describe(weapon::ProjectileType::k_flag).mass};
}

/// \brief Applies the far end's pull `delta` to the hooked agent or flag of `owner`'s rope.
void pullFarEnd(WorldState& next, PlayerState const& owner, FarEnd const& far_end,
                Vec3<Speed> const& delta) {
    AgentGrapple const& grapple = owner.live.grapple;
    if (grapple.target == GrappleTargetKind::k_agent) {
        PlayerState* const target = findAgentById(next.agents, grapple.target_id);
        target->live.body.velocity =
            toExactSpeedVec(Vec3<Speed>{target->live.body.velocity} + delta);
        return;
    }
    if (grapple.target != GrappleTargetKind::k_flag) return;
    std::size_t const flag_index = static_cast<std::size_t>(grapple.target_id);
    FlagState& flag = next.flags[flag_index];
    Vec3<ExactSpeed> const new_velocity = toExactSpeedVec(far_end.velocity + delta);
    if (flag.live.phase == FlagPhase::k_dropped) {
        if (magnitude(delta) > 0.0 * (m / s)) {
            launchFlagProjectile(&next, flag_index, flag.live.position, new_velocity,
                                 owner.spawn.agent_id, true);
        }
        return;
    }
    flag.live.velocity = new_velocity;
    if (ProjectileState* const flying = flagProjectileOf(next, flag_index)) {
        flying->live.velocity = new_velocity;
    }
}

/// \brief Whether the segment a->b passes within `reach_mm` of any leg of `path`.
bool touchesPath(RopePath const& path, Vec3<double> const& a, Vec3<double> const& b,
                 double reach_mm) {
    for (std::size_t i = 0; i + 1 < path.points_mm.size(); ++i) {
        if (segmentDistance(a, b, path.points_mm[i], path.points_mm[i + 1]) < reach_mm) {
            return true;
        }
    }
    return false;
}

}  // namespace

void applyGrappleTethers(WorldState* next, GameMap const& map, SolidSet solids, SecondF64 dt) {
    for (std::size_t index = 0; index < next->agents.size(); ++index) {
        GrapplePhase const phase = next->agents[index].live.grapple.phase;
        if (phase == GrapplePhase::k_flying) {
            advanceGrappleHook(next, index, map, solids);
            continue;
        }
        if (phase != GrapplePhase::k_attached) continue;

        PlayerState& owner = next->agents[index];
        std::optional<FarEnd> const far_end = resolveFarEnd(*next, owner);
        if (!far_end.has_value()) {
            clearRope(owner.live.grapple);
            continue;
        }
        Vec3<Length> const owner_end = ropeOwnerEnd(owner);
        double const longest_mm =
            longestRopeAfterMove(owner, toMm(far_end->center), map.structures);
        if (updateRopePivots(&owner.live.grapple, owner_end, far_end->center, map, solids) ==
            RopeUpdate::k_snapped) {
            clearRopeWithArmFloor(owner);
            continue;
        }
        RopePath const path =
            ropePath(owner.live.grapple, toMm(owner_end), toMm(far_end->center), map.structures);
        if (path.length_mm > longest_mm) {
            clearRopeWithArmFloor(owner);
            continue;
        }
        std::size_t const n = path.points_mm.size();
        RopeEnd const owner_rope_end{Vec3<Speed>{owner.live.body.velocity},
                                     suit::describe(owner.spawn.suit_type).mass,
                                     unit(path.points_mm[1] - path.points_mm[0])};
        RopeEnd const far_rope_end{far_end->velocity, far_end->mass,
                                   unit(path.points_mm[n - 2] - path.points_mm[n - 1])};
        RopeImpulse const impulse =
            ropeImpulse(owner_rope_end, far_rope_end, path.length_mm * mm,
                        static_cast<double>(owner.live.grapple.attach_length_mm) * mm, dt);
        owner.live.body.velocity =
            toExactSpeedVec(Vec3<Speed>{owner.live.body.velocity} + impulse.delta_owner);
        pullFarEnd(*next, owner, *far_end, impulse.delta_far);
        owner.live.grapple.anchor = toExactPoint(toMm(far_end->center));
    }
}

void carryRopeAnchors(WorldState* next, std::span<DeployableState const> before) {
    for (PlayerState& agent : next->agents) {
        AgentGrapple& grapple = agent.live.grapple;
        if (grapple.phase != GrapplePhase::k_attached ||
            grapple.target != GrappleTargetKind::k_deployable) {
            continue;
        }
        DeployableState const* const from = findDeployableById(before, grapple.target_id);
        DeployableState const* const to = findDeployableById(next->deployables, grapple.target_id);
        if (from == nullptr || to == nullptr) continue;
        Vec3<ExactLength> const way = to->live.center - from->live.center;
        grapple.anchor = grapple.anchor + way;
        grapple.hook_velocity = toExactSpeedVec(Vec3<Length>{way} / k_physics_tick);
    }
}

AgentGrapple launcherGrapple(PlayerState const& owner, std::optional<Slice> const& clamp,
                             GameMap const& map) {
    AgentGrapple const& stored = owner.live.grapple;
    if (stored.phase != GrapplePhase::k_flying && stored.phase != GrapplePhase::k_attached) {
        return stored;
    }
    Vec3<Length> const launcher = grappleOwnerEnd(owner, clamp);
    SolidSet const structures{map};
    MovingBody const muzzle{toMm(launcher), Vec3<double>{}, k_rope_radius_mm, 0.0};
    if (firstSolidHit(structures, muzzle).has_value()) return stored;
    AgentGrapple solved = stored;
    RopeUpdate const update =
        updateRopePivots(&solved, launcher, toLengthVec(stored.anchor), map, structures);
    return update == RopeUpdate::k_snapped ? stored : solved;
}

void cutRopesByDamage(WorldState* next, GameMap const& map) {
    double const rope_radius_mm = k_rope_radius_mm;
    for (PlayerState& owner : next->agents) {
        GrapplePhase const phase = owner.live.grapple.phase;
        if (phase != GrapplePhase::k_flying && phase != GrapplePhase::k_attached) continue;
        std::optional<RopePath> drawn;
        auto const drawn_path = [&]() -> RopePath const& {
            if (!drawn.has_value()) {
                std::optional<Slice> const clamp = effectiveConstraint(*next).plane;
                drawn = ropePath(launcherGrapple(owner, clamp, map),
                                 toMm(grappleOwnerEnd(owner, clamp)),
                                 toMm(owner.live.grapple.anchor), map.structures);
            }
            return *drawn;
        };
        bool cut = false;
        for (ProjectileState const& round : next->projectiles) {
            Vec3<double> const from = toMm(round.live.prev_position);
            Vec3<double> const to = toMm(round.live.position);
            if (from.x == to.x && from.y == to.y && from.z == to.z) continue;
            weapon::PayloadType const payload = projectilePayload(round);
            if (payload != weapon::PayloadType::k_explosive &&
                payload != weapon::PayloadType::k_kinetic &&
                payload != weapon::PayloadType::k_impulse &&
                payload != weapon::PayloadType::k_shock) {
                continue;
            }
            double const body_radius_mm =
                weapon::describe(projectileBody(round)).radius.numerical_value_in(mm);
            if (touchesPath(drawn_path(), from, to, body_radius_mm + rope_radius_mm)) {
                cut = true;
                break;
            }
        }
        for (Explosion const& explosion : next->explosions) {
            if (cut) break;
            if (explosion.spawn_timestamp != next->tick) continue;
            weapon::PayloadType const payload = explosionPayload(explosion);
            if (payload != weapon::PayloadType::k_explosive &&
                payload != weapon::PayloadType::k_impulse &&
                payload != weapon::PayloadType::k_shock) {
                continue;
            }
            Vec3<double> const centre = toMm(explosion.position);
            double const radius_mm = explosionRadius(explosion).numerical_value_in(mm);
            std::vector<Vec3<double>> const& points = drawn_path().points_mm;
            for (std::size_t i = 0; i + 1 < points.size() && !cut; ++i) {
                Vec3<double> const q = nearestSegmentPoint(centre, points[i], points[i + 1]);
                cut = length(q - centre) < radius_mm && blastLineClear(map, centre, q);
            }
        }
        if (cut) clearRopeWithArmFloor(owner);
    }
}

}  // namespace unbound
