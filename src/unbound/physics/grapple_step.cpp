/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/grapple_step.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/explosion_cover.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/grapple.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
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

namespace unbound {

namespace {

constexpr weapon::Grapple const& k_grapple_spec =
    *extension<weapon::Grapple>(weapon::WeaponType::k_grapple);

double const k_rope_radius_mm = k_grapple_spec.rope_radius.numerical_value_in(mm);

// The leg sweep's sphere radius: half the rope radius, so a pivot point stored a rope radius off
// a surface (rounded to whole mm) never reads as touching it.
double const k_leg_sweep_radius_mm = k_rope_radius_mm * 0.5;

// How far from the anchor the search for the anchor structure's nearest surface reaches; any
// structure an anchor sits on is far closer.
constexpr double k_anchor_search_mm = 1.0e6;

// Longest piece one sweptStructureContacts call covers: its substep count is capped, so short
// pieces keep the stride below the sweep sphere's diameter.
constexpr double k_leg_sweep_piece_mm = 500.0;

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

Vec3<Length> agentCenter(PlayerState const& agent) {
    return toLengthVec(agent.live.body.position) +
           Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(agent.spawn.suit_type).height * 0.5};
}

// ISSUE 26-11-05-04 the owner end has no public seam, so its plane-aware formula is untested
/// \brief The rope's owner end: the grapple launcher's muzzle, `grappleMuzzlePoint(owner,
///   weaponAimOf(owner, clamp).frame)` with `clamp` the plane of the owner's world -- where the
///   hook launches from and where both renderers draw the rope from. Wrapping, flight and cuts
///   measure the rope from it; the band does not (its length would follow the view), it measures
///   from `agentCenter`.
Vec3<Length> ropeOwnerEnd(PlayerState const& owner, std::optional<Slice> const& clamp) {
    return grappleMuzzlePoint(owner, weaponAimOf(owner, clamp).frame);
}

PlayerState* findAgentById(std::vector<PlayerState>& agents, std::uint64_t agent_id) {
    for (PlayerState& agent : agents) {
        if (agent.spawn.agent_id == agent_id) return &agent;
    }
    return nullptr;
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
///   earliest contact along the leg wins, the lower index on a tie. Each solid is swept only over
///   the stretch of the leg inside its bounding sphere, in pieces of at most
///   `k_leg_sweep_piece_mm`.
/// \detail The solids considered are forEachSolidCandidate(solids, the box of `from_mm` and
///   `to_mm` grown by k_leg_sweep_radius_mm + k_solid_query_pad_mm), ascending; every solid whose
///   bounding sphere lies within k_leg_sweep_radius_mm of the leg is among them, so the result is
///   the same with and without a grid.
// ISSUE 26-10-25-07 Per-tick cost of the rope sweeps is unmeasured
template <typename Keep>
std::optional<LegHit> sweepLeg(SolidSet solids, Vec3<double> const& from_mm,
                               Vec3<double> const& to_mm, Keep const& keep) {
    Vec3<double> const span = to_mm - from_mm;
    double const leg_length = length(span);
    Vec3<double> const dir = leg_length > 0.0 ? span / leg_length : Vec3<double>{1.0, 0.0, 0.0};
    std::optional<LegHit> best;
    double best_along = std::numeric_limits<double>::infinity();
    double const grow = k_leg_sweep_radius_mm + k_solid_query_pad_mm;
    StructureBox const query{
        Vec3<double>{std::min(from_mm.x, to_mm.x) - grow, std::min(from_mm.y, to_mm.y) - grow,
                     std::min(from_mm.z, to_mm.z) - grow},
        Vec3<double>{std::max(from_mm.x, to_mm.x) + grow, std::max(from_mm.y, to_mm.y) + grow,
                     std::max(from_mm.z, to_mm.z) + grow}};
    forEachSolidCandidate(solids, query, [&](std::size_t i) {
        if (!keep(i)) return;
        BoundingSphere const bound = boundingSphere(solids[i]);
        Vec3<double> const centre = toMm(bound.center);
        double const reach = bound.radius.numerical_value_in(mm) + k_leg_sweep_radius_mm;
        double const along_centre = dot(centre - from_mm, dir);
        Vec3<double> const offset = centre - from_mm - dir * along_centre;
        double const off_axis_sq = dot(offset, offset);
        if (off_axis_sq > reach * reach) return;
        double const half_chord = std::sqrt(reach * reach - off_axis_sq);
        double const enter = std::max(0.0, along_centre - half_chord);
        double const leave = std::min(leg_length, along_centre + half_chord);
        if (enter > leave || enter >= best_along) return;
        int const pieces =
            std::max(1, static_cast<int>(std::ceil((leave - enter) / k_leg_sweep_piece_mm)));
        for (int piece = 0; piece < pieces; ++piece) {
            double const a = enter + (leave - enter) * piece / pieces;
            double const b = enter + (leave - enter) * (piece + 1) / pieces;
            if (a >= best_along) break;
            Vec3<Length> const pa = fromMm(from_mm + dir * a);
            Vec3<Length> const pb = fromMm(from_mm + dir * b);
            double hit_t = 0.0;
            std::vector<SurfaceContact> const contacts = sweptStructureContacts(
                solids.single(i), pa, pa, pb, pb, k_leg_sweep_radius_mm * mm, &hit_t);
            if (contacts.empty()) continue;
            double const along = a + (b - a) * hit_t;
            if (along < best_along) {
                best_along = along;
                best = LegHit{i, toMm(contacts.front().point), contacts.front().normal};
            }
            break;
        }
    });
    return best;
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

/// \brief The distance from `point` to the segment a->b.
double pointSegmentDistance(Vec3<double> const& point, Vec3<double> const& a,
                            Vec3<double> const& b) {
    return segmentDistance(point, point, a, b);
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
///   `structures[index]` for a rope from `far_side_mm` to `owner_side_mm`, or nullopt.
/// \detail A `k_edge` solution counts only when both its legs (far side to its far contact, its
///   owner contact to the owner side), swept against `structures[index]` alone, stay clear of it.
std::optional<RopePivot> insertionSolve(std::span<StructurePrimitive const> structures,
                                        std::size_t index, RopePivotKind kind, std::uint8_t feature,
                                        Vec3<double> const& far_side_mm,
                                        Vec3<double> const& owner_side_mm) {
    std::optional<RopeAxis> const axis = ropePivotAxis(
        structures[index], kind, feature, far_side_mm, owner_side_mm, k_rope_radius_mm);
    if (!axis.has_value()) return std::nullopt;
    bool const sphere = structures[index].kind == StructureKind::k_sphere;
    std::optional<PivotSolution> best;
    int best_winding = 0;
    for (int const winding : {1, -1}) {
        if (sphere && winding < 0) continue;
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

/// \brief The pivot a rope from `far_side_mm` to `owner_side_mm` takes on map structure
///   `index`, met at `contact_mm` with outward normal `normal`; nullopt snaps the rope.
std::optional<RopePivot> classifyContact(std::span<StructurePrimitive const> structures,
                                         std::size_t index, Vec3<double> const& contact_mm,
                                         Vec3<double> const& normal,
                                         Vec3<double> const& far_side_mm,
                                         Vec3<double> const& owner_side_mm) {
    if (index >= structures.size()) return std::nullopt;
    StructurePrimitive const& structure = structures[index];
    switch (structure.kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge: {
            std::uint8_t const edge_count = structure.kind == StructureKind::k_box ? 12 : 9;
            std::vector<std::pair<double, std::uint8_t>> edges;
            for (std::uint8_t feature = 0; feature < edge_count; ++feature) {
                std::optional<RopeAxis> const axis =
                    ropePivotAxis(structure, RopePivotKind::k_edge, feature, far_side_mm,
                                  owner_side_mm, k_rope_radius_mm);
                Vec3<double> const end = axis->origin_mm + axis->direction * axis->extent_max_mm;
                edges.emplace_back(
                    segmentDistance(axis->origin_mm, end, far_side_mm, owner_side_mm), feature);
            }
            std::ranges::sort(edges);
            for (auto const& [distance, feature] : edges) {
                std::optional<RopePivot> const pivot = insertionSolve(
                    structures, index, RopePivotKind::k_edge, feature, far_side_mm, owner_side_mm);
                if (pivot.has_value()) return pivot;
            }
            return std::nullopt;
        }
        case StructureKind::k_frustum: {
            double const bottom = structure.center_z_mm - structure.half_z_mm;
            double const top = structure.center_z_mm + structure.half_z_mm;
            if (contact_mm.z > bottom + k_rope_radius_mm && contact_mm.z < top - k_rope_radius_mm) {
                return insertionSolve(structures, index, RopePivotKind::k_round, 0, far_side_mm,
                                      owner_side_mm);
            }
            return pointPivot(index, contact_mm + normal * k_rope_radius_mm);
        }
        case StructureKind::k_sphere:
            return insertionSolve(structures, index, RopePivotKind::k_round, 0, far_side_mm,
                                  owner_side_mm);
        case StructureKind::k_capsule: {
            std::optional<RopeAxis> const axis = ropePivotAxis(
                structure, RopePivotKind::k_round, 0, far_side_mm, owner_side_mm, k_rope_radius_mm);
            double const t = dot(contact_mm - axis->origin_mm, axis->direction);
            if (t > k_rope_radius_mm && t < axis->extent_max_mm - k_rope_radius_mm) {
                return insertionSolve(structures, index, RopePivotKind::k_round, 0, far_side_mm,
                                      owner_side_mm);
            }
            return pointPivot(index, contact_mm + normal * k_rope_radius_mm);
        }
        case StructureKind::k_arc:
        case StructureKind::k_bend:
            return pointPivot(index, contact_mm + normal * k_rope_radius_mm);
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

/// \brief The arc length the rope runs over `pivot` (0 for a pivot without an axis).
double pivotArcLength(RopePivot const& pivot, Vec3<double> const& far_neighbour,
                      Vec3<double> const& owner_neighbour,
                      std::span<StructurePrimitive const> structures) {
    if (pivot.structure >= structures.size()) return 0.0;
    std::optional<RopeAxis> const axis =
        ropePivotAxis(structures[pivot.structure], pivot.kind, pivot.feature, far_neighbour,
                      owner_neighbour, k_rope_radius_mm);
    if (!axis.has_value()) return length(toMm(pivot.far_point) - toMm(pivot.owner_point));
    double const wrapped = static_cast<double>(pivot.wrapped_urad) * 1e-6;
    double const axial = dot(toMm(pivot.far_point) - toMm(pivot.owner_point), axis->direction);
    return std::hypot(axis->radius_mm * wrapped, axial);
}

/// \brief Step 5 of `updateRopePivots`: the rope entering the anchor's own structure.
/// \detail The rope enters it when Y lies behind the face plane at the anchor and the leg from the
///   anchor to Y, swept against that structure alone, touches it. Returns false when the rope
///   snaps.
// ISSUE 26-11-24-15 the capsule case of the wrap entry has no test
bool wrapAnchorStructure(AgentGrapple& grapple, std::size_t anchor_structure,
                         Vec3<double> const& anchor_mm, Vec3<double> const& owner_end_mm,
                         GameMap const& map) {
    std::span<StructurePrimitive const> const structures = map.structures;
    StructurePrimitive const& structure = structures[anchor_structure];
    Vec3<double> const y = grapple.pivot_count > 0
                               ? toMm(grapple.pivots[grapple.pivot_count - 1].far_point)
                               : owner_end_mm;
    NearestSurface const surface = nearestStructureSurface(
        structures.subspan(anchor_structure, 1), fromMm(anchor_mm), k_anchor_search_mm * mm);
    if (!surface.found) return true;
    Vec3<double> const surface_mm = toMm(surface.point);
    if (dot(y - surface_mm, surface.normal) >= 0.0) return true;
    std::optional<LegHit> const entry =
        sweepLeg(structures, anchor_mm, y,
                 [anchor_structure](std::size_t j) { return j == anchor_structure; });
    if (!entry.has_value()) return true;
    std::optional<RopePivot> pivot;
    switch (structure.kind) {
        case StructureKind::k_arc:
        case StructureKind::k_bend:
            return false;
        case StructureKind::k_frustum:
            if (std::abs(surface.normal.z) > 0.999) {
                double const face_sign = surface.normal.z > 0.0 ? 1.0 : -1.0;
                double const face_z = structure.center_z_mm + face_sign * structure.half_z_mm;
                double const rim = face_sign > 0.0 ? structure.top_radius_mm : structure.radius_mm;
                Vec3<double> outward{y.x - structure.center_x_mm, y.y - structure.center_y_mm, 0.0};
                if (length(outward) <= 0.0) {
                    outward = {anchor_mm.x - structure.center_x_mm,
                               anchor_mm.y - structure.center_y_mm, 0.0};
                }
                if (length(outward) <= 0.0) outward = {1.0, 0.0, 0.0};
                Vec3<double> const rim_point =
                    Vec3<double>{structure.center_x_mm, structure.center_y_mm,
                                 face_z + face_sign * k_rope_radius_mm} +
                    unit(outward) * (rim + k_rope_radius_mm);
                pivot = pointPivot(anchor_structure, rim_point);
                break;
            }
            [[fallthrough]];
        case StructureKind::k_box:
        case StructureKind::k_wedge:
        case StructureKind::k_sphere:
        case StructureKind::k_capsule:
            pivot = classifyContact(structures, anchor_structure, entry->point_mm, entry->normal,
                                    anchor_mm, y);
            break;
    }
    if (!pivot.has_value() || !admits(grapple, *pivot)) return false;
    appendBack(grapple, *pivot);
    return true;
}

}  // namespace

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
    bool const far_moves = !anchored;
    std::optional<std::size_t> const anchor_structure =
        anchored && grapple->target_id < structure_count
            ? std::optional<std::size_t>{static_cast<std::size_t>(grapple->target_id)}
            : std::nullopt;

    for (std::size_t i = 0; i < grapple->pivot_count; ++i) {
        RopePivot const& pivot = grapple->pivots[i];
        if (pivot.structure >= structure_count) return RopeUpdate::k_snapped;
        if (pivot.kind == RopePivotKind::k_point) continue;
        if (!ropePivotAxis(structures[pivot.structure], pivot.kind, pivot.feature, far_mm, owner_mm,
                           k_rope_radius_mm)
                 .has_value()) {
            return RopeUpdate::k_snapped;
        }
    }

    AgentGrapple updated = *grapple;
    std::array<RopePivot, k_rope_max_pivots> kept{};
    std::size_t kept_count = 0;
    Vec3<double> far_side = far_mm;
    for (std::size_t n = grapple->pivot_count; n > 0; --n) {
        std::size_t const i = n - 1;
        RopePivot pivot = grapple->pivots[i];
        Vec3<double> const owner_side = i > 0 ? toMm(grapple->pivots[i - 1].far_point) : owner_mm;
        if (pivot.kind == RopePivotKind::k_point) {
            bool const clear = !sweepLeg(solids, far_side, owner_side, [](std::size_t) {
                                    return true;
                                }).has_value();
            if (clear) continue;
        } else {
            std::optional<RopeAxis> const axis =
                ropePivotAxis(structures[pivot.structure], pivot.kind, pivot.feature, far_side,
                              owner_side, k_rope_radius_mm);
            PivotSolution const solution =
                solvePivot(*axis, pivot.winding, static_cast<double>(pivot.wrapped_urad) * 1e-6,
                           far_side, owner_side, pivot.kind == RopePivotKind::k_edge);
            if (!solution.holds) continue;
            pivot.far_point = toExactPoint(solution.far_point_mm);
            pivot.owner_point = toExactPoint(solution.owner_point_mm);
            pivot.wrapped_urad =
                static_cast<std::int32_t>(std::llround(solution.wrapped_rad * 1e6));
        }
        kept[kept_count++] = pivot;
        far_side = toMm(pivot.owner_point);
    }
    updated.pivots = {};
    for (std::size_t k = 0; k < kept_count; ++k) updated.pivots[k] = kept[kept_count - 1 - k];
    updated.pivot_count = static_cast<std::uint8_t>(kept_count);

    {
        bool const from_far_end = updated.pivot_count == 0;
        Vec3<double> const x = from_far_end ? far_mm : toMm(updated.pivots[0].owner_point);
        auto const keep = [&](std::size_t j) {
            return !(from_far_end && anchor_structure.has_value() && j == *anchor_structure);
        };
        // ISSUE 26-10-25-05 An attached rope's far leg is not re-swept when a pivot shifts
        if (std::optional<LegHit> const hit = sweepLeg(solids, x, owner_mm, keep)) {
            std::optional<RopePivot> const pivot = classifyContact(
                structures, hit->solid_index, hit->point_mm, hit->normal, x, owner_mm);
            if (!pivot.has_value() || !admits(updated, *pivot)) return RopeUpdate::k_snapped;
            insertFront(updated, *pivot);
        }
    }

    if (far_moves && updated.pivot_count > 0) {
        Vec3<double> const x = toMm(updated.pivots[updated.pivot_count - 1].far_point);
        if (std::optional<LegHit> const hit =
                sweepLeg(solids, x, far_mm, [](std::size_t) { return true; })) {
            std::optional<RopePivot> const pivot = classifyContact(
                structures, hit->solid_index, hit->point_mm, hit->normal, far_mm, x);
            if (!pivot.has_value() || !admits(updated, *pivot)) return RopeUpdate::k_snapped;
            appendBack(updated, *pivot);
        }
    }

    if (anchor_structure.has_value() &&
        !wrapAnchorStructure(updated, *anchor_structure, far_mm, owner_mm, map)) {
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
    Vec3<Length> const owner_end = ropeOwnerEnd(owner, effectiveConstraint(*world).plane);
    if (flight.hit.has_value() && flight.hit->outcome == GrappleCastOutcome::k_ground) {
        grapple.anchor = flight.hit->anchor;
        retract(grapple);
        return GrappleFlightOutcome::k_retracting;
    }
    if (flight.hit.has_value()) {
        grapple.phase = GrapplePhase::k_attached;
        grapple.target = flight.hit->kind;
        grapple.target_id = flight.hit->target_id;
        grapple.anchor = flight.hit->anchor;
        grapple.hook_velocity = Vec3<ExactSpeed>{};
        grapple.remaining_ns = 0 * ns;
        Vec3<Length> const far_end = toLengthVec(grapple.anchor);
        if (updateRopePivots(&grapple, owner_end, far_end, map, solids) == RopeUpdate::k_snapped) {
            clearRopeWithArmFloor(owner);
            return GrappleFlightOutcome::k_cleared;
        }
        RopePath const band =
            ropePath(grapple, toMm(agentCenter(owner)), toMm(far_end), map.structures);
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
    RopePath const path = ropePath(grapple, toMm(owner_end), toMm(far_end), map.structures);
    if (path.length_mm > k_grapple_spec.range.numerical_value_in(mm)) {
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
    if (grapple.target == GrappleTargetKind::k_agent) {
        PlayerState const* const target = findAgentById(next.agents, grapple.target_id);
        if (target == nullptr || target->live.vitals.spawn_hold_remaining_ns > 0 * ns ||
            target->live.vitals.armor <= 0) {
            return std::nullopt;
        }
        return FarEnd{agentCenter(*target), Vec3<Speed>{target->live.body.velocity},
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
        Vec3<Length> const owner_end = ropeOwnerEnd(owner, effectiveConstraint(*next).plane);
        if (updateRopePivots(&owner.live.grapple, owner_end, far_end->center, map, solids) ==
            RopeUpdate::k_snapped) {
            clearRopeWithArmFloor(owner);
            continue;
        }
        RopePath const path = ropePath(owner.live.grapple, toMm(agentCenter(owner)),
                                       toMm(far_end->center), map.structures);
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

void cutRopesByDamage(WorldState* next, GameMap const& map) {
    double const rope_radius_mm = k_rope_radius_mm;
    for (PlayerState& owner : next->agents) {
        GrapplePhase const phase = owner.live.grapple.phase;
        if (phase != GrapplePhase::k_flying && phase != GrapplePhase::k_attached) continue;
        RopePath const path = ropePath(owner.live.grapple,
                                       toMm(ropeOwnerEnd(owner, effectiveConstraint(*next).plane)),
                                       toMm(owner.live.grapple.anchor), map.structures);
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
            if (touchesPath(path, from, to, body_radius_mm + rope_radius_mm)) {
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
            for (std::size_t i = 0; i + 1 < path.points_mm.size() && !cut; ++i) {
                Vec3<double> const q =
                    nearestSegmentPoint(centre, path.points_mm[i], path.points_mm[i + 1]);
                cut = length(q - centre) < radius_mm && blastLineClear(map, centre, q);
            }
        }
        if (cut) clearRopeWithArmFloor(owner);
    }
}

}  // namespace unbound
