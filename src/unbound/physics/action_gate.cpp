#include "src/unbound/physics/action_gate.hpp"

#include <algorithm>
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

/// \brief The Euclidean norm of an integer vector, exact for an axis-aligned one.
double integerNorm(std::int64_t x, std::int64_t y, std::int64_t z) {
    double const dx = static_cast<double>(x);
    double const dy = static_cast<double>(y);
    double const dz = static_cast<double>(z);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

/// \brief Whether `kind` spawns something the server judges for plausibility.
bool spawns(ActionKind kind) {
    return kind == ActionKind::k_fire || kind == ActionKind::k_arm_throw ||
           kind == ActionKind::k_grapple_cast;
}

/// \brief The server's judgement of the in-time spawning `action` against the stepped `author`
///   (see stepAuthored); nullopt = plausible.
std::optional<ActionRejectReason> judgeSpawn(PlayerState const& author, AgentAction const& action,
                                             std::uint64_t spawned_before, GameMap const& map,
                                             MovementConstraint const& constraint) {
    PlayerState viewer = author;
    viewer.look.view_yaw = action.basis.yaw;
    viewer.look.view_pitch = action.basis.pitch;
    Vec3Point<ExactLength> const aim = action.basis.aim_target;
    LaunchBasis server;
    if (action.kind == ActionKind::k_fire) {
        server = fireLaunchBasis(viewer, aim, constraint);
    } else if (action.kind == ActionKind::k_grapple_cast) {
        server = grappleLaunchBasis(viewer, aim);
    } else if (author.arm.item == ArmItem::k_flag) {
        server = flagThrowLaunchBasis(viewer, aim);
    } else if (armPlaces(author.arm.item, author.arm.weapon)) {
        DeployableKind const kind = author.arm.item == ArmItem::k_protector_turret
                                        ? DeployableKind::k_protector_turret
                                        : DeployableKind::k_mine;
        server = placementLaunchBasis(viewer, aim, action.basis.yaw, map, kind);
    } else {
        server = throwLaunchBasis(viewer, aim, constraint);
    }
    double const origin_offset_mm =
        integerNorm(toMillimeters(action.basis.origin.x) - toMillimeters(server.origin.x),
                    toMillimeters(action.basis.origin.y) - toMillimeters(server.origin.y),
                    toMillimeters(action.basis.origin.z) - toMillimeters(server.origin.z));
    if (origin_offset_mm > static_cast<double>(toMillimeters(k_action_origin_tolerance_mm))) {
        return ActionRejectReason::k_implausible_origin;
    }
    Vec3<ExactSpeed> const velocity_offset = action.basis.shooter_velocity - author.body.velocity;
    double const velocity_offset_mm_s = integerNorm(velocity_offset.x.numerical_value_in(mm / s),
                                                    velocity_offset.y.numerical_value_in(mm / s),
                                                    velocity_offset.z.numerical_value_in(mm / s));
    if (velocity_offset_mm_s >
        static_cast<double>(k_action_shooter_velocity_tolerance.numerical_value_in(mm / s))) {
        return ActionRejectReason::k_implausible_velocity;
    }
    if (roundsSpawnedBy(author, action) > 0) {
        std::uint64_t const low = action.first_projectile_id & 0xFFFF'FFFFULL;
        if ((action.first_projectile_id >> 32) != author.agent_id || low < spawned_before) {
            return ActionRejectReason::k_bad_projectile_id;
        }
    }
    return std::nullopt;
}

}  // namespace

std::size_t roundsSpawnedBy(PlayerState const& author, AgentAction const& action) {
    if (action.kind == ActionKind::k_fire) {
        return weapon::describe(author.loadout.weapons[action.slot]).firing.pellets;
    }
    if (action.kind == ActionKind::k_arm_throw && author.arm.item != ArmItem::k_flag &&
        !armPlaces(author.arm.item, author.arm.weapon)) {
        return 1;
    }
    return 0;
}

AgentStep stepAuthored(PlayerState const& prev, PlayerControls const& controls,
                       std::vector<AgentAction> actions, TickPoint now, GameMap const& map,
                       MovementConstraint const& constraint,
                       std::span<StructurePrimitive const> solids,
                       std::uint8_t live_owned_mines_count) {
    std::vector<RejectedAction> implausible;
    while (true) {
        AgentStep result = step(prev, AgentInput{controls, actions}, now, map, constraint, solids,
                                live_owned_mines_count);
        std::uint64_t running = prev.projectiles_spawned;
        std::optional<RejectedAction> refused;
        for (AgentAction const& action : result.output.actions) {
            if (!spawns(action.kind)) continue;
            if (action.tick == now) {
                std::optional<ActionRejectReason> const reason =
                    judgeSpawn(result.state, action, running, map, constraint);
                if (reason.has_value()) {
                    refused = RejectedAction{prev.agent_id, action.seq, *reason};
                    break;
                }
            }
            std::size_t const rounds = roundsSpawnedBy(result.state, action);
            if (rounds > 0) {
                running = std::max<std::uint64_t>(
                    running, (action.first_projectile_id & 0xFFFF'FFFFULL) + rounds);
            }
        }
        if (!refused.has_value()) {
            result.output.rejected.insert(result.output.rejected.end(), implausible.begin(),
                                          implausible.end());
            return result;
        }
        implausible.push_back(*refused);
        std::erase_if(actions, [&](AgentAction const& action) {
            return spawns(action.kind) && action.seq == refused->seq;
        });
    }
}

std::vector<std::optional<ActionRejectReason>> checkAuthoredActions(
    PlayerState const& before, PlayerControls const& controls, std::span<AgentAction const> actions,
    GameMap const& map, MovementConstraint const& constraint) {
    AgentStep const result =
        stepAuthored(before, controls, std::vector<AgentAction>(actions.begin(), actions.end()),
                     actions.front().tick, map, constraint, map.structures, 0);
    std::vector<std::optional<ActionRejectReason>> verdicts(actions.size());
    for (RejectedAction const& rejected : result.output.rejected) {
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (actions[i].seq == rejected.seq) verdicts[i] = rejected.reason;
        }
    }
    return verdicts;
}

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
