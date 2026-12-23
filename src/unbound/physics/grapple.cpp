/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/grapple.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

using weapon::k_grapple_spec;

constexpr MilliMeterF64 k_hook_radius_mm =
    weapon::describe(weapon::ProjectileType::k_grapple_hook).radius;

using Millimeters = std::int64_t;

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm)) * mm, roundToMm(v.y.numerical_value_in(mm)) * mm,
            roundToMm(v.z.numerical_value_in(mm)) * mm};
}

// Agents and flags are tested in segments of this length, nearest first:
// sweptSphereCapsuleOverlap picks its substep count from the displacement and the combined radius,
// clamped to 64, so one call over the grapple's whole range would step metres at a time and report
// a hit that far past the true surface. Short segments keep the count below the clamp at any range.
MilliMeterF64 const k_segment_length_mm = 1000.0 * mm;

// One segment's own nearest hit across agents and flags -- `center` is the body's own centre/pole
// midpoint, not the sweep's contact point.
struct SegmentHit {
    double hit_t = 0.0;
    GrappleTargetKind kind = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
    Vec3<Length> center;
};

// The nearest agent or flag hit within one short segment, ties broken agents > flags (lower index
// first within each), matching grappleCast's own documented tie order.
std::optional<SegmentHit> searchSegment(Vec3<Length> const& seg_start, Vec3<Length> const& seg_end,
                                        std::vector<PlayerState> const& agents, std::uint64_t self,
                                        std::span<FlagState const> flags) {
    std::optional<SegmentHit> best;

    for (PlayerState const& agent : agents) {
        if (agent.spawn.agent_id == self) continue;
        Capsule const volume = suitCapsule(agent.spawn.suit_type);
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        Vec3<Length> const center = toLengthVec(agent.live.body.position) + center_offset;
        Vec3<Length> bottom{};
        Vec3<Length> top{};
        capsuleAxisEndpoints(center, volume, bottom, top);

        double hit_t = 0.0;
        Vec3<double> normal{};
        Length penetration{};
        bool const hit =
            sweptSphereCapsuleOverlap(seg_start, seg_end, k_hook_radius_mm, bottom, bottom, top,
                                      top, volume.radius_mm, &hit_t, &normal, &penetration);
        if (hit && (!best.has_value() || hit_t < best->hit_t)) {
            best = SegmentHit{hit_t, GrappleTargetKind::k_agent, agent.spawn.agent_id, center};
        }
    }

    for (std::size_t i = 0; i < flags.size(); ++i) {
        FlagState const& flag = flags[i];
        if (flag.live.phase != FlagPhase::k_dropped && flag.live.phase != FlagPhase::k_flying)
            continue;
        Vec3<Length> const bottom = toLengthVec(flag.live.position);
        Vec3<Length> const top = bottom + Vec3<Length>{0.0 * mm, 0.0 * mm, k_flag_pole_height_mm};
        Vec3<Length> const center =
            bottom + Vec3<Length>{0.0 * mm, 0.0 * mm, k_flag_pole_height_mm * 0.5};

        double hit_t = 0.0;
        Vec3<double> normal{};
        Length penetration{};
        bool const hit = sweptSphereCapsuleOverlap(seg_start, seg_end, k_hook_radius_mm, bottom,
                                                   bottom, top, top, k_grapple_spec.flag_hit_radius,
                                                   &hit_t, &normal, &penetration);
        if (hit && (!best.has_value() || hit_t < best->hit_t)) {
            best =
                SegmentHit{hit_t, GrappleTargetKind::k_flag, static_cast<std::uint64_t>(i), center};
        }
    }

    return best;
}

// The nearest attach candidate of the solids or of the agents and flags, carrying its own
// distance from `origin` along `dir` so grappleCast can compare it against clearanceAlong's own
// ground distance.
struct AttachCandidate {
    double distance_mm = 0.0;
    Vec3Point<ExactLength> anchor;
    GrappleTargetKind kind = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
};

}  // namespace

GrappleHit grappleCast(Vec3Point<ExactLength> const& origin, Vec3<double> const& dir,
                       MilliMeterF64 range_mm, GameMap const& map, SolidSet solids,
                       std::vector<PlayerState> const& agents, std::uint64_t self,
                       std::span<FlagState const> flags) {
    Vec3<Length> const p0 = toLengthVec(origin);
    Vec3<Length> const p1 = p0 + dir * range_mm;
    double const range_mm_raw = range_mm.numerical_value_in(mm);
    Vec3<double> const origin_raw{static_cast<double>(origin.x.numerical_value_in(mm)),
                                  static_cast<double>(origin.y.numerical_value_in(mm)),
                                  static_cast<double>(origin.z.numerical_value_in(mm))};

    std::optional<AttachCandidate> solid;
    MovingBody const hook{origin_raw, dir * range_mm_raw, k_hook_radius_mm.numerical_value_in(mm),
                          0.0};
    if (std::optional<SolidHit> const contact = firstSolidHit(solids, hook)) {
        solid = AttachCandidate{
            contact->hit.t * range_mm_raw, toExactLengthPoint(p0 + (p1 - p0) * contact->hit.t),
            GrappleTargetKind::k_world, static_cast<std::uint64_t>(contact->solid_index)};
    }

    int const segment_count = std::max(
        1, static_cast<int>(
               std::ceil((range_mm / k_segment_length_mm).numerical_value_in(mp_units::one))));

    std::optional<AttachCandidate> attach;
    for (int segment = 0; segment < segment_count; ++segment) {
        double const t_start = static_cast<double>(segment) / segment_count;
        double const t_end = static_cast<double>(segment + 1) / segment_count;
        if (solid.has_value() && t_start * range_mm_raw >= solid->distance_mm) break;
        Vec3<Length> const seg_start = p0 + (p1 - p0) * t_start;
        Vec3<Length> const seg_end = p0 + (p1 - p0) * t_end;

        std::optional<SegmentHit> const hit =
            searchSegment(seg_start, seg_end, agents, self, flags);
        if (!hit.has_value()) continue;

        double const global_t = t_start + (t_end - t_start) * hit->hit_t;
        attach = AttachCandidate{global_t * range_mm_raw, toExactLengthPoint(hit->center),
                                 hit->kind, hit->target_id};
        break;
    }
    if (solid.has_value() && (!attach.has_value() || solid->distance_mm <= attach->distance_mm)) {
        attach = solid;
    }

    ClearanceHit const ground = clearanceAlong(
        map, origin_raw, dir, range_mm_raw, k_grapple_spec.ground_step.numerical_value_in(mm), 0.0);

    if (attach.has_value() && (!ground.hit || attach->distance_mm <= ground.distance_mm)) {
        return GrappleHit{attach->anchor, attach->kind, attach->target_id,
                          GrappleCastOutcome::k_attached};
    }
    if (ground.hit && ground.distance_mm < range_mm_raw) {
        Vec3<Length> const anchor = p0 + dir * (ground.distance_mm * mm);
        return GrappleHit{toExactLengthPoint(anchor), GrappleTargetKind::k_none, 0,
                          GrappleCastOutcome::k_ground};
    }
    return GrappleHit{toExactLengthPoint(p1), GrappleTargetKind::k_none, 0,
                      GrappleCastOutcome::k_miss};
}

Vec3<ExactSpeed> hookLaunchVelocity(LaunchBasis const& basis) {
    double const speed_mm_s = static_cast<double>(
        weapon::describe(weapon::WeaponType::k_grapple).launch_speed.numerical_value_in(mm / s));
    Vec3<double> const dir = basisViewAimDirection(basis);
    auto const component = [&](ExactSpeed shooter, double aim) {
        double const total =
            static_cast<double>(shooter.numerical_value_in(mm / s)) + aim * speed_mm_s;
        return static_cast<std::int64_t>(std::llround(total)) * (mm / s);
    };
    return {component(basis.shooter_velocity.x, dir.x), component(basis.shooter_velocity.y, dir.y),
            component(basis.shooter_velocity.z, dir.z)};
}

HookFlightTick stepHookFlight(Vec3Point<ExactLength> const& position,
                              Vec3<ExactSpeed> const& velocity, GameMap const& map, SolidSet solids,
                              std::vector<PlayerState> const& agents, std::uint64_t self,
                              std::span<FlagState const> flags) {
    double const tick_s = k_physics_tick.numerical_value_in(s);
    double const gravity_mm_s2 = k_gravity.numerical_value_in(mm / (s * s));
    Vec3<ExactSpeed> next_velocity = velocity;
    next_velocity.z =
        static_cast<std::int64_t>(std::llround(
            static_cast<double>(velocity.z.numerical_value_in(mm / s)) - gravity_mm_s2 * tick_s)) *
        (mm / s);
    auto const advance = [&](ExactLength p, ExactSpeed v) {
        double const moved = static_cast<double>(v.numerical_value_in(mm / s)) * tick_s;
        return p + roundToMm(moved) * mm;
    };
    Vec3Point<ExactLength> const end{advance(position.x, next_velocity.x),
                                     advance(position.y, next_velocity.y),
                                     advance(position.z, next_velocity.z)};
    Vec3<Length> const segment = toLengthVec(end) - toLengthVec(position);
    Length const segment_length = magnitude(segment);
    if (segment_length < 1.0 * mm) return HookFlightTick{end, next_velocity, std::nullopt};
    GrappleHit const hit = grappleCast(position, normalized(segment), segment_length, map, solids,
                                       agents, self, flags);
    if (hit.outcome == GrappleCastOutcome::k_miss) {
        return HookFlightTick{end, next_velocity, std::nullopt};
    }
    return HookFlightTick{hit.anchor, next_velocity, hit};
}

}  // namespace unbound
