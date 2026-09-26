#include "src/unbound/physics/grapple.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/projectiles.hpp"

namespace unbound {

namespace {

constexpr weapon::Grapple const& k_grapple_spec =
    *extension<weapon::Grapple>(weapon::WeaponType::k_grapple);

constexpr MilliMeterF64 k_hook_radius_mm =
    weapon::describe(weapon::ProjectileType::k_grapple_hook).radius;

using Millimeters = std::int64_t;

Millimeters roundToMm(double v) { return static_cast<Millimeters>(std::llround(v)); }

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {roundToMm(v.x.numerical_value_in(mm)) * mm, roundToMm(v.y.numerical_value_in(mm)) * mm,
            roundToMm(v.z.numerical_value_in(mm)) * mm};
}

// Runtime SuitType -> collision shape, same local per-call-site dispatch every other physics TU
// keeps its own copy of (physics_world.cpp/projectile.cpp/deployable_step.cpp).
Capsule collisionVolumeForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::collisionVolume();
        case SuitType::k_medium:
            return MediumSuit::collisionVolume();
        case SuitType::k_heavy:
            return HeavySuit::collisionVolume();
    }
    return LightSuit::collisionVolume();
}

// The whole cast is one swept-sphere query over up to the grapple's range (40m); the underlying
// primitives (sweptStructureContacts/sweptSphereCapsuleOverlap) pick their own substep count from
// chooseSweepSubstepCount(displacement, combined_radius), which is clamped to 64 substeps for
// cost -- fine for a single tick's own (short) displacement, but over a full 40m sweep that clamp
// makes each substep multiple metres long, so the reported hit position drifts by up to that
// stride past the true surface. Splitting the cast into fixed k_segment_length_mm segments and
// testing each in turn (nearest first, stopping at the first hit) keeps each call's own
// displacement small regardless of range_mm, so chooseSweepSubstepCount never hits its clamp and
// the resolution stays the same short-range value (about half the swept radii's sum) no matter how
// far the cast reaches.
MilliMeterF64 const k_segment_length_mm = 1000.0 * mm;

// One segment's own nearest hit across solids, agents and flags -- `center` is only meaningful for
// k_agent/k_flag (the body's own centre/pole midpoint, not the sweep's contact point).
struct SegmentHit {
    double hit_t = 0.0;
    GrappleTargetKind kind = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
    Vec3<Length> center;
};

// The nearest hit within one short segment, ties broken solids > agents > flags (lower index
// first within each), matching grappleCast's own documented tie order.
std::optional<SegmentHit> searchSegment(Vec3<Length> const& seg_start, Vec3<Length> const& seg_end,
                                        std::span<StructurePrimitive const> solids,
                                        std::vector<PlayerState> const& agents, std::uint64_t self,
                                        std::span<FlagState const> flags) {
    std::optional<SegmentHit> best;

    if (!solids.empty()) {
        double struct_hit_t = 0.0;
        std::vector<SurfaceContact> const contacts = sweptStructureContacts(
            solids, seg_start, seg_start, seg_end, seg_end, k_hook_radius_mm, &struct_hit_t);
        if (!contacts.empty()) {
            best = SegmentHit{struct_hit_t, GrappleTargetKind::k_world, 0, Vec3<Length>{}};
        }
    }

    for (PlayerState const& agent : agents) {
        if (agent.agent_id == self) continue;
        Capsule const volume = collisionVolumeForSuitType(agent.suit_type);
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        Vec3<Length> const center = toLengthVec(agent.position) + center_offset;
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
            best = SegmentHit{hit_t, GrappleTargetKind::k_agent, agent.agent_id, center};
        }
    }

    for (std::size_t i = 0; i < flags.size(); ++i) {
        FlagState const& flag = flags[i];
        if (flag.phase != FlagPhase::k_dropped && flag.phase != FlagPhase::k_flying) continue;
        Vec3<Length> const bottom = toLengthVec(flag.position);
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

// The nearest attach candidate found across every segment (solids/agents/flags), carrying its own
// distance from `origin` along `dir` so grappleCast can compare it against clearanceAlong's own
// ground distance (PLAN-grapple-rope's "d_solid <= d_ground" tie rule).
struct AttachCandidate {
    double distance_mm = 0.0;
    Vec3Point<ExactLength> anchor;
    GrappleTargetKind kind = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
};

}  // namespace

GrappleHit grappleCast(Vec3Point<ExactLength> const& origin, Vec3<double> const& dir,
                       MilliMeterF64 range_mm, GameMap const& map,
                       std::span<StructurePrimitive const> solids,
                       std::vector<PlayerState> const& agents, std::uint64_t self,
                       std::span<FlagState const> flags) {
    Vec3<Length> const p0 = toLengthVec(origin);
    Vec3<Length> const p1 = p0 + dir * range_mm;
    double const range_mm_raw = range_mm.numerical_value_in(mm);

    int const segment_count = std::max(
        1, static_cast<int>(
               std::ceil((range_mm / k_segment_length_mm).numerical_value_in(mp_units::one))));

    std::optional<AttachCandidate> attach;
    for (int segment = 0; segment < segment_count; ++segment) {
        double const t_start = static_cast<double>(segment) / segment_count;
        double const t_end = static_cast<double>(segment + 1) / segment_count;
        Vec3<Length> const seg_start = p0 + (p1 - p0) * t_start;
        Vec3<Length> const seg_end = p0 + (p1 - p0) * t_end;

        std::optional<SegmentHit> const hit =
            searchSegment(seg_start, seg_end, solids, agents, self, flags);
        if (!hit.has_value()) continue;

        double const global_t = t_start + (t_end - t_start) * hit->hit_t;
        double const distance_mm = global_t * range_mm_raw;
        if (hit->kind == GrappleTargetKind::k_world) {
            Vec3<Length> const anchor = p0 + (p1 - p0) * global_t;
            attach = AttachCandidate{distance_mm, toExactLengthPoint(anchor),
                                     GrappleTargetKind::k_world, 0};
        } else {
            attach = AttachCandidate{distance_mm, toExactLengthPoint(hit->center), hit->kind,
                                     hit->target_id};
        }
        break;
    }

    Vec3<double> const origin_raw{static_cast<double>(origin.x.numerical_value_in(mm)),
                                  static_cast<double>(origin.y.numerical_value_in(mm)),
                                  static_cast<double>(origin.z.numerical_value_in(mm))};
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

}  // namespace unbound
