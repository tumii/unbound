#include "src/unbound/physics/action_gate.hpp"

#include <cmath>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {

namespace {

Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

Vec3Point<ExactLength> toExactLengthPoint(Vec3<Length> const& v) {
    return {static_cast<std::int64_t>(std::llround(v.x.numerical_value_in(mm))) * mm,
            static_cast<std::int64_t>(std::llround(v.y.numerical_value_in(mm))) * mm,
            static_cast<std::int64_t>(std::llround(v.z.numerical_value_in(mm))) * mm};
}

/// \brief The basis `author` leaves from `origin` (rounded to mm) toward `aim_target`, with the
///   author's velocity and view.
LaunchBasis viewBasis(PlayerState const& author, Vec3<Length> const& origin,
                      Vec3Point<ExactLength> aim_target) {
    LaunchBasis basis;
    basis.origin = toExactLengthPoint(origin);
    basis.aim_target = aim_target;
    basis.shooter_velocity = author.body.velocity;
    basis.yaw = author.look.view_yaw;
    basis.pitch = author.look.view_pitch;
    return basis;
}

}  // namespace

bool dashGate(PlayerState const& prev, std::array<std::int8_t, 3> const& thrust) {
    bool const direction = thrust[0] != 0 || thrust[1] != 0 || thrust[2] != 0;
    return direction && prev.vitals.energy >= suit::describe(prev.suit_type).dash_energy_cost;
}

bool jumpGate(bool grounded_not_jetting, NanosecondI64 decayed_jump_cooldown) {
    return grounded_not_jetting && decayed_jump_cooldown <= 0 * ns;
}

bool slotSwitchGate(PlayerState const& prev, std::uint8_t slot) {
    return slot < k_inventory_slot_count && slot != prev.slots.current &&
           prev.loadout.weapons[slot] != weapon::WeaponType::k_none;
}

bool meleeGate(PlayerState const& prev, NanosecondI64 decayed_melee_cooldown) {
    weapon::WeaponType const melee_weapon =
        prev.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    return decayed_melee_cooldown <= 0 * ns &&
           prev.vitals.energy >= meleeOf(melee_weapon).energy_cost;
}

bool fireGate(FireGateInputs const& inputs) {
    return !inputs.melee_locks_weapons && !inputs.arm_slot_overcharge_blocked &&
           inputs.slot_cooldown <= 0 * ns && inputs.railgun_has_ammo && inputs.magazine_can_fire;
}

bool grappleCutGate(PlayerState const& prev) {
    return prev.arm.item == ArmItem::k_grapple && prev.grapple.target != GrappleTargetKind::k_none;
}

bool armThrowGate(PlayerState const& prev, NanosecondI64 next_cooldown) {
    NanosecondI64 const threshold = armFireCooldownNs(prev.arm.item) - k_arm_throw_swing_ns;
    return prev.arm.item != ArmItem::k_grapple && prev.arm.cooldown_remaining > threshold &&
           next_cooldown <= threshold && next_cooldown > 0 * ns && !isOvercharged(prev);
}

LaunchBasis flagThrowLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target) {
    return viewBasis(author, throwOrigin(author, aimDirFromViewAngles(author)), aim_target);
}

LaunchBasis grappleLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target) {
    return viewBasis(author, grappleMuzzlePoint(author, aimDirFromViewAngles(author)), aim_target);
}

LaunchBasis placementLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                                 std::uint16_t view_yaw, GameMap const& map, DeployableKind kind) {
    LaunchBasis basis;
    basis.origin = deployPlacement(author, aim_target, view_yaw, map, kind);
    basis.aim_target = aim_target;
    basis.shooter_velocity = author.body.velocity;
    basis.yaw = view_yaw;
    basis.pitch = author.look.view_pitch;
    return basis;
}

Vec3<double> basisViewAimDirection(LaunchBasis const& basis) {
    Vec3<Length> const to_aim = toLengthVec(basis.aim_target) - toLengthVec(basis.origin);
    if (magnitude(to_aim) < 1.0 * mm) {
        return aimDirFromYawPitch(yawFromQuantum(basis.yaw), pitchFromQuantum(basis.pitch));
    }
    return normalized(to_aim);
}

}  // namespace unbound
