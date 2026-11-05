#include "src/unbound/physics/agent_drive.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/movement.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/jet_ground_effect.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief The stored affine position `p` as a typed length vector.
Vec3<Length> toLengthVec(Vec3Point<ExactLength> const& p) { return {p.x, p.y, p.z}; }

}  // namespace

Vec3<double> walkDirectionFor(MovementConstraint const& constraint,
                              Vec3<double> const& view_forward, double move_x, double move_f) {
    if (constraint.clamped()) {
        Slice const& slice = constraint.slice();
        Vec3<double> const slice_dir{slice.direction.x, slice.direction.y, slice.direction.z};
        return slice_dir * move_x;
    }
    Vec3<double> const right_dir{view_forward.y, -view_forward.x, 0.0};
    return view_forward * move_f + right_dir * move_x;
}

MoveKeys moveKeys(PlayerControls const& controls, MovementConstraint const& constraint) {
    double dir_x = 0.0;
    if (controls.move_left && !controls.move_right) dir_x = -1.0;
    if (controls.move_right && !controls.move_left) dir_x = 1.0;
    double const dir_z = static_cast<double>(controls.thrust_z);
    double dir_f = 0.0;
    if (controls.move_forward && !controls.move_back) dir_f = 1.0;
    if (controls.move_back && !controls.move_forward) dir_f = -1.0;

    double const view_heading = yawFromQuantum(controls.view_yaw);
    Vec3<double> const view_forward{std::cos(view_heading), std::sin(view_heading), 0.0};
    Vec3<double> const walk_direction = walkDirectionFor(constraint, view_forward, dir_x, dir_f);
    bool const walk_direction_engaged = dot(walk_direction, walk_direction) > 1e-9;
    std::array<std::int8_t, 3> const thrust{static_cast<std::int8_t>(dir_x),
                                            static_cast<std::int8_t>(dir_f),
                                            static_cast<std::int8_t>(dir_z)};
    return MoveKeys{
        dir_x, dir_f, dir_z, thrust, view_forward, walk_direction, walk_direction_engaged};
}

StartSupport startSupport(PlayerState const& prev, GameMap const& map,
                          std::span<StructurePrimitive const> solids, Capsule const& volume) {
    Length const cap_radius = volume.radiusMm();
    Vec3<Length> const start_feet = toLengthVec(prev.live.body.position);
    VolumeContact const contact0 = classifyVolumeContact(
        map, FootprintDisc{prev.live.body.position.x, prev.live.body.position.y, cap_radius},
        prev.live.body.position.z);
    Vec3<double> normal0 = contact0.ground ? contact0.ground->normal : Vec3<double>{0.0, 0.0, 1.0};
    double const ground0_height_mm =
        contact0.ground ? contact0.ground->height_mm.numerical_value_in(mm) : 0.0;
    bool walk_grounded = contact0.ground.has_value() &&
                         static_cast<double>(prev.live.body.position.z.numerical_value_in(mm)) <=
                             ground0_height_mm + k_ground_epsilon_mm;

    FaceSupport const face0 = classifyFaceSupport(start_feet, volume, solids);
    if (face0.supported && (!walk_grounded || face0.height_mm >= ground0_height_mm)) {
        normal0 = face0.normal;
        walk_grounded = true;
    }
    return StartSupport{contact0, face0, normal0, walk_grounded};
}

bool jetEngaged(PlayerState const& prev, bool jet_held) {
    double const jet_initiate_threshold = k_energy_drain_per_second * (k_jet_initiate_ms / 1000.0);
    return jet_held && (prev.live.body.jetting ? prev.live.vitals.energy > 0
                                               : static_cast<double>(prev.live.vitals.energy) >=
                                                     jet_initiate_threshold);
}

JetThrust jetThrust(PlayerState const& prev, MoveKeys const& keys, GameMap const& map,
                    Capsule const& volume) {
    JetThrust jet;
    jet.hovers = !keys.engaged && keys.z == 0.0;
    // ISSUE 26-09-03-03 Jet blast knockback
    if (jet.hovers) {
        jet.accel = Vec3<Acceleration>{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)), k_gravity};
        return jet;
    }
    Length const cap_radius = volume.radiusMm();
    Vec3<Length> const center_offset{0.0 * mm, 0.0 * mm, volume.heightMm() * 0.5};
    Vec3<double> const dir = normalized(Vec3<double>{keys.walk.x, keys.walk.y, keys.z});
    Vec3<double> const cast_dir = -dir;
    Vec3<Length> const capsule_center = toLengthVec(prev.live.body.position) + center_offset;
    double const capsule_radius_mm = cap_radius.numerical_value_in(mm);
    double const segment_length_mm = volume.segmentLengthMm().numerical_value_in(mm);
    double const cast_surface_offset_mm =
        capsule_radius_mm + segment_length_mm * 0.5 * std::abs(cast_dir.z);
    Vec3<double> const capsule_center_mm{capsule_center.x.numerical_value_in(mm),
                                         capsule_center.y.numerical_value_in(mm),
                                         capsule_center.z.numerical_value_in(mm)};
    Vec3<double> const cast_start_mm = capsule_center_mm + cast_dir * cast_surface_offset_mm;
    ClearanceHit const clearance =
        clearanceAlong(map, cast_start_mm, cast_dir, k_jet_ground_effect_range_mm,
                       k_jet_clearance_step_mm, k_jet_clearance_probe_mm);
    double const ground_effect_gain =
        clearance.hit ? jetGroundEffectGain(clearance.distance_mm) : 1.0;
    jet.clearance_mm = clearance.hit ? clearance.distance_mm : -1.0;
    jet.accel = dir * thrustAccel(prev.spawn.suit_type) * ground_effect_gain;
    return jet;
}

double gravityBearing(bool jetting, SkiStart const& ski, bool walk_grounded) {
    return jetting ? 0.0
                   : (ski.engaged ? skiBearingShare(ski.surface.distance)
                                  : (walk_grounded ? 1.0 : 0.0));
}

Vec3<Acceleration> bearingGravity(Vec3<double> const& normal, double bearing) {
    Vec3<Acceleration> const gravity_accel{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)), -k_gravity};
    return gravity_accel - normal * (dot(gravity_accel, normal) * bearing);
}

std::vector<AgentAction> takeDashes(PlayerState const& prev, PlayerInputState const& input,
                                    TickPoint now, bool held,
                                    std::array<std::int8_t, 3> const& thrust,
                                    AuthoredActions& authored, std::int32_t* late_energy_spent) {
    suit::SuitDescription const& suit_row = suit::describe(prev.spawn.suit_type);
    std::vector<AgentAction> dashes;
    if (authored.applying()) {
        for (AgentAction const* late_dash : authored.takeLate(ActionKind::k_dash)) {
            bool const direction =
                late_dash->thrust[0] != 0 || late_dash->thrust[1] != 0 || late_dash->thrust[2] != 0;
            if (authored.admit(late_dash, !held && direction &&
                                              prev.live.vitals.energy - *late_energy_spent >=
                                                  suit_row.dash_energy_cost)) {
                *late_energy_spent += suit_row.dash_energy_cost;
                dashes.push_back(*late_dash);
            }
        }
        AgentAction const* const in_time_dash = authored.takeInTime(ActionKind::k_dash);
        if (authored.admit(in_time_dash, in_time_dash != nullptr && !held &&
                                             dashGate(withEnergy(prev, prev.live.vitals.energy -
                                                                           *late_energy_spent),
                                                      in_time_dash->thrust))) {
            dashes.push_back(*in_time_dash);
        }
    } else if (input.intents.dash_pressed && dashGate(prev, thrust)) {
        AgentAction decided_dash;
        decided_dash.kind = ActionKind::k_dash;
        decided_dash.tick = now;
        decided_dash.thrust = thrust;
        dashes.push_back(decided_dash);
    }
    return dashes;
}

JumpTake takeJumps(PlayerState const& prev, PlayerInputState const& input, TickPoint now, bool held,
                   bool grounded, std::array<std::int8_t, 3> const& thrust,
                   AuthoredActions& authored) {
    NanosecondI64 const decayed_jump_cooldown = std::max<NanosecondI64>(
        0 * ns, prev.live.body.jump_cooldown_remaining - k_physics_tick_ns * ns);
    bool jump_rising_edge =
        grounded && input.intents.jump_pressed && jumpGate(grounded, decayed_jump_cooldown);
    std::vector<AgentAction> jumps;
    NanosecondI64 new_jump_cooldown =
        jump_rising_edge ? k_jump_min_interval : decayed_jump_cooldown;
    if (authored.applying()) {
        for (AgentAction const* late_jump : authored.takeLate(ActionKind::k_jump)) {
            if (authored.admit(late_jump, !held)) {
                new_jump_cooldown = std::max<NanosecondI64>(
                    new_jump_cooldown, k_jump_min_interval - authored.lagOf(late_jump));
                jumps.push_back(*late_jump);
            }
        }
        AgentAction const* const in_time_jump = authored.takeInTime(ActionKind::k_jump);
        if (authored.admit(in_time_jump, in_time_jump != nullptr && !held &&
                                             jumpGate(grounded, new_jump_cooldown))) {
            new_jump_cooldown = k_jump_min_interval;
            jumps.push_back(*in_time_jump);
        }
        jump_rising_edge = !jumps.empty();
    } else if (jump_rising_edge) {
        AgentAction decided_jump;
        decided_jump.kind = ActionKind::k_jump;
        decided_jump.tick = now;
        decided_jump.thrust = thrust;
        jumps.push_back(decided_jump);
    }
    return JumpTake{std::move(jumps), new_jump_cooldown, jump_rising_edge};
}

Vec3<Speed> applyJumps(std::span<AgentAction const> jumps, SkiStart const& ski,
                       Vec3<double> const& normal, MovementConstraint const& constraint,
                       Vec3<double> const& view_forward, suit::SuitType suit,
                       Vec3<Speed> const& velocity) {
    Vec3<Speed> new_v = velocity;
    for (AgentAction const& jump : jumps) {
        SkiJumpStart const jump_start = skiLockJump(
            ski, walkDirectionFor(constraint, view_forward, jump.thrust[0], jump.thrust[1]), new_v);
        new_v = jump_start.velocity;
        new_v = new_v + jumpImpulse(suit, new_v, normal, jump_start.direction);
    }
    return new_v;
}

Vec3<Speed> applyDashes(std::span<AgentAction const> dashes, bool grounded,
                        Vec3<double> const& normal, MovementConstraint const& constraint,
                        Vec3<double> const& view_forward, suit::SuitType suit,
                        Vec3<Speed> const& velocity) {
    Vec3<Speed> new_v = velocity;
    for (AgentAction const& dash : dashes) {
        Vec3<double> const dash_walk =
            walkDirectionFor(constraint, view_forward, dash.thrust[0], dash.thrust[1]);
        Vec3<double> const world_dir =
            normalized(Vec3<double>{dash_walk.x, dash_walk.y, static_cast<double>(dash.thrust[2])});
        Vec3<double> const dash_dir =
            grounded ? normalized(world_dir - normal * dot(world_dir, normal)) : world_dir;
        new_v = new_v + dash_dir * dashImpulse(suit, dash_dir.z);
    }
    return new_v;
}

Vec3<Speed> flagCarryLoad(PlayerState const& prev, Vec3<Speed> const& prev_velocity,
                          Vec3<Speed> const& velocity, double gravity_carried) {
    if (prev.live.arm.item != ArmItem::k_flag) return velocity;
    suit::SuitDescription const& suit_row = suit::describe(prev.spawn.suit_type);
    Vec3<Acceleration> const gravity_accel{0.0 * (mm / (s * s)), 0.0 * (mm / (s * s)), -k_gravity};
    Vec3<Speed> const dv = velocity - prev_velocity;
    Vec3<Speed> const gravity_dv = gravity_accel * k_physics_tick;
    // ISSUE 26-09-02-02 Jet gravity gating: record it once, document it, test it
    Vec3<Speed> const dv_non_gravity = dv - gravity_dv * gravity_carried;
    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
    return velocity +
           flagCarryVelocityCorrection(suit_row.mass, prev_velocity, dv_non_gravity, tick_dt);
}

}  // namespace unbound
