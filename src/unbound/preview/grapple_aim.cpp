/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/preview/grapple_aim.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound {

std::optional<GrappleAimPreview> previewGrappleAim(
    WorldState const& world, GameMap const& map, PlayerState const& ego,
    std::optional<Vec3Point<ExactLength>> const& held_aim_target) {
    if (ego.live.arm.item != ArmItem::k_grapple || ego.live.arm.charge_ns <= 0 * ns)
        return std::nullopt;
    MilliMeterF64 const range = extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->range;
    LaunchBasis const basis = grappleLaunchBasis(ego, effectiveAimTarget(ego, held_aim_target),
                                                 effectiveConstraint(world).plane);
    std::vector<StructurePrimitive> const deployable_solids = deployableSolids(world.deployables);
    SolidSet const solids{map, deployable_solids};
    std::int64_t const max_steps =
        toNanos(weapon::describe(weapon::WeaponType::k_grapple).lifetime) / k_physics_tick_ns;
    Vec3Point<ExactLength> position = basis.origin;
    Vec3<ExactSpeed> velocity = hookLaunchVelocity(basis);
    std::vector<Vec3<Length>> path{toLength(basis.origin)};
    auto const finish = [&](GrappleHit const& hit) {
        Vec3<Length> const end = toLength(hit.anchor);
        Vec3<Length> const& last = path.back();
        bool const repeats = last.x == end.x && last.y == end.y && last.z == end.z;
        if (path.size() < 2 || !repeats) path.push_back(end);
        return GrappleAimPreview{toLength(basis.origin), range, hit, std::move(path)};
    };
    for (std::int64_t step = 0; step < max_steps; ++step) {
        HookFlightTick const flight = stepHookFlight(position, velocity, map, solids, world.agents,
                                                     ego.spawn.agent_id, world.flags);
        if (flight.hit.has_value()) {
            return finish(*flight.hit);
        }
        position = flight.position;
        velocity = flight.velocity;
        if ((step + 1) % k_grapple_aim_path_sample_ticks == 0) path.push_back(toLength(position));
        if (magnitude(toLength(position) - toLength(basis.origin)) > range) break;
    }
    return finish(GrappleHit{position, GrappleTargetKind::k_none, 0, GrappleCastOutcome::k_miss});
}

double grappleAimOrbRadiusMm(double distance_mm) {
    return std::max(k_grapple_aim_orb_min_radius_mm,
                    distance_mm * k_grapple_aim_orb_angular_radius);
}

}  // namespace unbound
