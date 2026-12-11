/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/action_gate.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/physics/deployable_step.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/arm_pouch.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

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
    basis.shooter_velocity = author.live.body.velocity;
    basis.yaw = author.live.look.view_yaw;
    basis.pitch = author.live.look.view_pitch;
    return basis;
}

/// \brief The Euclidean norm of `a - b` for integer vectors, each difference taken in double so a
///   forged far-off component cannot overflow; exact for an axis-aligned difference within 2^53.
double differenceNorm(std::int64_t ax, std::int64_t ay, std::int64_t az, std::int64_t bx,
                      std::int64_t by, std::int64_t bz) {
    double const dx = static_cast<double>(ax) - static_cast<double>(bx);
    double const dy = static_cast<double>(ay) - static_cast<double>(by);
    double const dz = static_cast<double>(az) - static_cast<double>(bz);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

/// \brief Whether `kind` spawns something the server judges for plausibility.
bool spawns(ActionKind kind) {
    return kind == ActionKind::k_fire || kind == ActionKind::k_arm_throw ||
           kind == ActionKind::k_grapple_cast;
}

/// \brief The server's plausibility judgement of the in-time spawning `action` against the
///   stepped `author` (see stepAuthored): its origin and shooter velocity; nullopt = plausible.
std::optional<ActionRejectReason> judgeBasis(PlayerState const& author, AgentAction const& action,
                                             GameMap const& map,
                                             std::optional<Slice> const& clamp) {
    PlayerState viewer = author;
    viewer.live.look.view_yaw = action.basis.yaw;
    viewer.live.look.view_pitch = action.basis.pitch;
    Vec3Point<ExactLength> const aim = action.basis.aim_target;
    LaunchBasis server;
    if (action.kind == ActionKind::k_fire) {
        server = tickStartLaunchBasis(
            viewer, fireLaunchBasis(viewer, aim, action.first_projectile_id, clamp));
    } else if (action.kind == ActionKind::k_grapple_cast) {
        server = grappleLaunchBasis(viewer, aim, clamp);
    } else if (author.live.arm.item == ArmItem::k_flag) {
        server = tickStartLaunchBasis(viewer, flagThrowLaunchBasis(viewer, aim, clamp));
    } else if (armPlaces(author.live.arm.item, author.spawn.arm_weapon)) {
        DeployableKind const kind =
            author.live.arm.item == ArmItem::k_protector_turret ? DeployableKind::k_protector_turret
            : author.live.arm.item == ArmItem::k_marker_turret  ? DeployableKind::k_marker_turret
                                                                : DeployableKind::k_mine;
        server = placementLaunchBasis(viewer, aim, action.basis.yaw, map, kind);
    } else {
        server = tickStartLaunchBasis(viewer, throwLaunchBasis(viewer, aim, clamp));
    }
    double const origin_offset_mm =
        differenceNorm(toMillimeters(action.basis.origin.x), toMillimeters(action.basis.origin.y),
                       toMillimeters(action.basis.origin.z), toMillimeters(server.origin.x),
                       toMillimeters(server.origin.y), toMillimeters(server.origin.z));
    if (origin_offset_mm > static_cast<double>(toMillimeters(k_action_origin_tolerance_mm))) {
        return ActionRejectReason::k_implausible_origin;
    }
    Vec3<ExactSpeed> const& claimed = action.basis.shooter_velocity;
    Vec3<ExactSpeed> const& actual = author.live.body.velocity;
    double const velocity_offset_mm_s =
        differenceNorm(claimed.x.numerical_value_in(mm / s), claimed.y.numerical_value_in(mm / s),
                       claimed.z.numerical_value_in(mm / s), actual.x.numerical_value_in(mm / s),
                       actual.y.numerical_value_in(mm / s), actual.z.numerical_value_in(mm / s));
    if (velocity_offset_mm_s >
        static_cast<double>(k_action_shooter_velocity_tolerance.numerical_value_in(mm / s))) {
        return ActionRejectReason::k_implausible_velocity;
    }
    return std::nullopt;
}

/// \brief Whether a projectile spawn's `first_projectile_id` belongs to `agent_id` and is not
///   below `spawned_before` (the running spawn count).
bool ownsFreshIds(AgentAction const& action, std::uint64_t agent_id, std::uint64_t spawned_before) {
    return (action.first_projectile_id >> 32) == agent_id &&
           (action.first_projectile_id & 0xFFFF'FFFFULL) >= spawned_before;
}

}  // namespace

std::size_t roundsSpawnedBy(PlayerState const& author, AgentAction const& action) {
    if (action.kind == ActionKind::k_fire) {
        return weapon::describe(author.spawn.loadout.weapons[action.slot]).firing.pellets;
    }
    if (action.kind == ActionKind::k_arm_throw && author.live.arm.item != ArmItem::k_flag &&
        !armPlaces(author.live.arm.item, author.spawn.arm_weapon)) {
        return 1;
    }
    return 0;
}

AgentStep stepAuthored(PlayerState const& prev, PlayerControls const& controls,
                       std::vector<AgentAction> actions, TickPoint now, GameMap const& map,
                       MovementConstraint const& constraint, SolidSet solids,
                       std::uint8_t live_owned_placed_count,
                       std::span<RubberPatch const> rubber_patches, bool judge_basis) {
    std::vector<RejectedAction> implausible;
    while (true) {
        AgentStep result = step(prev, AgentInput{controls, actions}, now, map, constraint, solids,
                                live_owned_placed_count, rubber_patches);
        std::vector<AgentAction const*> spawning;
        for (AgentAction const& action : result.output.actions) {
            if (spawns(action.kind) && action.tick < now) spawning.push_back(&action);
        }
        std::ranges::stable_sort(
            spawning, [](AgentAction const* a, AgentAction const* b) { return a->tick < b->tick; });
        for (AgentAction const& action : result.output.actions) {
            if (spawns(action.kind) && action.tick == now) spawning.push_back(&action);
        }
        std::uint64_t running = prev.live.projectiles_spawned;
        std::optional<RejectedAction> refused;
        for (AgentAction const* action : spawning) {
            std::optional<ActionRejectReason> reason;
            if (judge_basis && action->tick == now)
                reason = judgeBasis(result.state, *action, map, constraint.plane);
            std::size_t const rounds = roundsSpawnedBy(result.state, *action);
            if (!reason.has_value() && rounds > 0 &&
                !ownsFreshIds(*action, prev.spawn.agent_id, running)) {
                reason = ActionRejectReason::k_bad_projectile_id;
            }
            if (reason.has_value()) {
                refused = RejectedAction{prev.spawn.agent_id, action->seq, *reason};
                break;
            }
            if (rounds > 0) running = (action->first_projectile_id & 0xFFFF'FFFFULL) + rounds;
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
    GameMap const& map, MovementConstraint const& constraint,
    std::vector<DeployableState> const& deployables, std::span<RubberPatch const> rubber_patches) {
    TickPoint const tick = actions.front().tick;
    std::vector<StructurePrimitive> const deployable_solids = deployableSolids(deployables);
    std::vector<RubberPatch> live_patches(rubber_patches.begin(), rubber_patches.end());
    std::erase_if(live_patches, [&](RubberPatch const& patch) {
        return tick - patch.spawn_tick >= k_rubber_patch_lifetime_ns;
    });
    std::uint8_t const live_owned_placed_count = livePlacedCountForArm(
        deployables, before.spawn.agent_id, before.live.arm.item, before.spawn.arm_weapon);
    AgentStep const result = stepAuthored(
        before, controls, std::vector<AgentAction>(actions.begin(), actions.end()), tick, map,
        constraint, SolidSet{map, deployable_solids}, live_owned_placed_count, live_patches);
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
    return direction &&
           prev.live.vitals.energy >= suit::describe(prev.spawn.suit_type).dash_energy_cost;
}

bool jumpGate(bool grounded, NanosecondI64 decayed_jump_cooldown) {
    return grounded && decayed_jump_cooldown <= 0 * ns;
}

bool slotSwitchGate(PlayerState const& prev, std::uint8_t slot) {
    return slot < k_inventory_slot_count && slot != prev.live.slots.current &&
           prev.spawn.loadout.weapons[slot] != weapon::WeaponType::k_none;
}

bool bucklerDeployGate(PlayerState const& prev, std::int32_t energy, TickPoint now) {
    if (prev.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] !=
        weapon::WeaponType::k_buckler) {
        return true;
    }
    return energy > 0 && !leftHandReloading(prev, now);
}

bool meleeGate(PlayerState const& prev, NanosecondI64 decayed_melee_cooldown, TickPoint now) {
    weapon::WeaponType const melee_weapon =
        prev.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    return decayed_melee_cooldown <= 0 * ns &&
           prev.live.vitals.energy >= meleeOf(melee_weapon).energy_cost &&
           bucklerDeployGate(prev, prev.live.vitals.energy, now);
}

bool fireGate(FireGateInputs const& inputs) {
    return !inputs.melee_locks_weapons && !inputs.arm_slot_overcharge_blocked &&
           inputs.slot_cooldown <= 0 * ns && inputs.railgun_has_ammo && inputs.magazine_can_fire &&
           inputs.spun_up && inputs.energy_covers && inputs.fires_rounds;
}

bool grappleCutGate(PlayerState const& prev) {
    return prev.live.arm.item == ArmItem::k_grapple &&
           (prev.live.grapple.phase == GrapplePhase::k_flying ||
            prev.live.grapple.phase == GrapplePhase::k_attached);
}

bool armThrowGate(PlayerState const& prev, NanosecondI64 next_cooldown) {
    NanosecondI64 const threshold = armFireCooldownNs(prev.live.arm.item) - k_arm_throw_swing_ns;
    return prev.live.arm.item != ArmItem::k_grapple &&
           prev.live.arm.cooldown_remaining > threshold && next_cooldown <= threshold &&
           next_cooldown > 0 * ns && !isOvercharged(prev);
}

bool armThrowRefunded(PlayerState const& prev, NanosecondI64 next_cooldown) {
    NanosecondI64 const threshold = armFireCooldownNs(prev.live.arm.item) - k_arm_throw_swing_ns;
    return prev.live.arm.item != ArmItem::k_grapple && prev.live.arm.item != ArmItem::k_flag &&
           prev.live.arm.cooldown_remaining > threshold && next_cooldown <= threshold &&
           next_cooldown > 0 * ns && isOvercharged(prev);
}

LaunchBasis flagThrowLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                                 std::optional<Slice> const& clamp) {
    WeaponAim const aim =
        weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp);
    return viewBasis(author, throwOrigin(author, aim.frame), aim_target);
}

LaunchBasis tickStartLaunchBasis(PlayerState const& author, LaunchBasis basis) {
    basis.origin = basis.origin + (author.live.body.prev_position - author.live.body.position);
    return basis;
}

LaunchBasis grappleLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                               std::optional<Slice> const& clamp) {
    WeaponAim const aim =
        weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp);
    return viewBasis(author, grappleMuzzlePoint(author, aim.frame), aim_target);
}

LaunchBasis placementLaunchBasis(PlayerState const& author, Vec3Point<ExactLength> aim_target,
                                 std::uint16_t view_yaw, GameMap const& map, DeployableKind kind) {
    LaunchBasis basis;
    basis.origin = deployPlacement(author, aim_target, view_yaw, map, kind).center;
    basis.aim_target = aim_target;
    basis.shooter_velocity = author.live.body.velocity;
    basis.yaw = view_yaw;
    basis.pitch = author.live.look.view_pitch;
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
