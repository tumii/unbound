#include "src/unbound/physics/grapple.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/surface_contact.hpp"

namespace unbound {

namespace {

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

}  // namespace

Vec3Point<ExactLength> grappleCast(Vec3Point<ExactLength> const& origin, Vec3<double> const& dir,
                                   MilliMeterF64 range_mm,
                                   std::span<StructurePrimitive const> solids,
                                   std::vector<PlayerState> const& agents, std::uint64_t self) {
    Vec3<Length> const p0 = toLengthVec(origin);
    Vec3<Length> const p1 = p0 + dir * range_mm;

    std::optional<double> best_hit_t;

    if (!solids.empty()) {
        double struct_hit_t = 0.0;
        std::vector<SurfaceContact> const contacts =
            sweptStructureContacts(solids, p0, p0, p1, p1, k_grapple_hook_radius_mm, &struct_hit_t);
        if (!contacts.empty()) best_hit_t = struct_hit_t;
    }

    for (PlayerState const& agent : agents) {
        if (agent.agent_id == self) continue;
        Capsule const volume = collisionVolumeForSuitType(agent.suit_type);
        Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
        Vec3<Length> bottom{};
        Vec3<Length> top{};
        capsuleAxisEndpoints(toLengthVec(agent.position) + center_offset, volume, bottom, top);

        double hit_t = 0.0;
        Vec3<double> normal{};
        Length penetration{};
        bool const hit =
            sweptSphereCapsuleOverlap(p0, p1, k_grapple_hook_radius_mm, bottom, bottom, top, top,
                                      volume.radius_mm, &hit_t, &normal, &penetration);
        if (hit && (!best_hit_t.has_value() || hit_t < *best_hit_t)) best_hit_t = hit_t;
    }

    double const t = best_hit_t.value_or(1.0);
    Vec3<Length> const anchor = p0 + (p1 - p0) * t;
    return toExactLengthPoint(anchor);
}

}  // namespace unbound
