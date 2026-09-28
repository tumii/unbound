#include "src/unbound/preview/grapple_aim.hpp"

#include <algorithm>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/game/arm_item.hpp"

namespace unbound {

std::optional<GrappleAimPreview> previewGrappleAim(
    WorldState const& world, GameMap const& map, PlayerState const& ego,
    std::optional<Vec3Point<ExactLength>> const& held_aim_target) {
    if (ego.arm.item != ArmItem::k_grapple || ego.arm.charge_ns <= 0 * ns) return std::nullopt;
    MilliMeterF64 const range = extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->range;
    LaunchBasis const basis = grappleLaunchBasis(ego, effectiveAimTarget(ego, held_aim_target));
    std::vector<StructurePrimitive> const solids = worldSolids(map, world.deployables);
    GrappleHit const hit = grappleCast(basis.origin, basisViewAimDirection(basis), range, map,
                                       solids, world.agents, ego.agent_id, world.flags);
    return GrappleAimPreview{toLength(basis.origin), range, hit};
}

double grappleAimOrbRadiusMm(double distance_mm) {
    return std::max(k_grapple_aim_orb_min_radius_mm,
                    distance_mm * k_grapple_aim_orb_angular_radius);
}

}  // namespace unbound
