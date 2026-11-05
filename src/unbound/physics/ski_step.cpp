#include "src/unbound/physics/ski_step.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/movement.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

SkiStart skiTickStart(PlayerState const& prev, PlayerInputState const& input,
                      SkiDirections const& directions, MovementConstraint const& constraint,
                      GameMap const& map, std::span<StructurePrimitive const> solids) {
    SkiStart start;
    start.up = skiUp(prev);
    Vec3<double> const& up = start.up;
    Capsule const volume = suitCapsule(prev.spawn.suit_type);
    Vec3<Length> const start_feet{prev.live.body.position.x, prev.live.body.position.y,
                                  prev.live.body.position.z};
    Vec3<Speed> const prev_v{prev.live.body.velocity};
    bool const walk_direction_engaged = dot(directions.walk, directions.walk) > 1e-9;

    SkiSurface const ski0 =
        input.controls.ski_held ? skiSurface(map, solids, start_feet, volume, up) : SkiSurface{};
    start.surface = ski0;
    Vec3<Speed> const ski_tangential0 = prev_v - ski0.normal * dot(prev_v, ski0.normal);
    Speed const ski_tangential_speed0 = magnitude(ski_tangential0);
    bool const attach_held =
        input.controls.attach_held || (prev.live.body.ski_locked && input.intents.jump_pressed);
    bool const lock_wanted =
        !constraint.clamped() && attach_held && ski0.found && isSkiLockFace(ski0.normal, up) &&
        (prev.live.body.ski_locked ||
         (skiLockViewOpens(ski0.normal, up, directions.view_forward) &&
          (ski0.kind == SkiSurfaceKind::k_terrain ||
           skiLockBoardClearance(map, start_feet, ski0.normal, volume.radiusMm()) >= Length{})));
    bool const effective_skiing =
        ski0.found &&
        !(walk_direction_engaged && ski_tangential_speed0 < k_ski_min_speed && !lock_wanted);
    start.engaged = effective_skiing;
    start.bears = effective_skiing && ski0.distance <= k_ski_layer + k_ski_layer_ramp;
    bool const lock = lock_wanted && effective_skiing;
    start.lock = lock;

    Vec3<double> ski_heading = prev.live.body.ski_heading;
    bool ski_steered = false;
    double lock_steer = 0.0;
    if (effective_skiing) {
        Vec3<double> const normal0 = ski0.normal;
        bool const moving = ski_tangential_speed0 > k_zero_velocity_threshold;
        Vec3<double> const velocity_heading = normalized(ski_tangential0);
        Vec3<double> const kept_heading = normalized(
            prev.live.body.ski_heading - normal0 * dot(prev.live.body.ski_heading, normal0));
        if (constraint.clamped()) {
            Slice const& slice = constraint.slice();
            Vec3<double> const slice_dir{slice.direction.x, slice.direction.y, slice.direction.z};
            double along_sign = dot(prev.live.body.ski_heading, slice_dir) < 0.0 ? -1.0 : 1.0;
            Speed const slice_speed = dot(ski_tangential0, slice_dir);
            if (moving && slice_speed != 0.0 * mm / s) {
                along_sign = slice_speed < 0.0 * mm / s ? -1.0 : 1.0;
            }
            if (directions.side != 0.0) along_sign = directions.side;
            Vec3<double> const along = slice_dir * along_sign;
            ski_heading = normalized(along - normal0 * dot(along, normal0));
            ski_steered = walk_direction_engaged;
        } else {
            Vec3<double> const walk_on_surface =
                directions.walk - normal0 * dot(directions.walk, normal0);
            bool const walk_commands = dot(walk_on_surface, walk_on_surface) > 1e-9;
            bool const commanded = lock || walk_commands;
            Vec3<double> const base_heading =
                (!prev.live.body.skiing || !commanded) && moving ? velocity_heading : kept_heading;
            std::optional<Vec3<double>> command;
            bool lock_flip = false;
            if (lock) {
                Vec3<double> const level = skiLockLine(normal0, up, directions.view_forward,
                                                       base_heading, input.controls.move_back);
                lock_steer = skiLockSteer(normal0, directions.side_walk);
                command = skiLockSteeredLine(level, normal0, up, lock_steer, prev_v);
                lock_flip = prev.live.body.ski_locked && dot(base_heading, level) < 0.0;
            } else if (walk_commands) {
                command = normalized(walk_on_surface);
            }
            if (command.has_value()) {
                bool const tilting = lock && lock_steer != 0.0;
                ski_heading = lock_flip || dot(base_heading, base_heading) <= 0.5 ? *command
                              : tilting
                                  ? stepSkiHeadingAt(base_heading, *command, normal0,
                                                     k_ski_lock_tilt_gain, k_ski_lock_tilt_max_rate)
                                  : stepSkiHeading(base_heading, *command, normal0);
            } else {
                ski_heading = base_heading;
            }
            ski_steered = command.has_value();
        }
        ski_steered = ski_steered && dot(ski_heading, ski_heading) > 0.5;
    }
    start.heading = ski_heading;
    start.steered = ski_steered;
    start.lock_steer = lock_steer;
    return start;
}

double skiBearingShare(Length distance) {
    return std::clamp(((k_ski_layer + k_ski_layer_ramp - distance) / k_ski_layer_ramp)
                          .numerical_value_in(mp_units::one),
                      0.0, 1.0);
}

Vec3<Acceleration> skiMovementAccel(SkiStart const& start, suit::SuitType suit,
                                    Vec3<Speed> const& velocity) {
    Vec3<double> const& normal = start.surface.normal;
    Vec3<Acceleration> accel =
        normal * skiLayerAccel(start.surface.distance, dot(velocity, normal));
    if (!start.steered) accel = accel + skiOmnidirectionalAccel(suit, velocity, normal);
    return accel;
}

SkiHold skiHold(SkiStart const& start, Vec3<Speed> const& velocity, suit::SuitType suit,
                bool jetting, std::int32_t energy) {
    SkiHold hold;
    hold.velocity = velocity;
    Vec3<double> const& normal = start.surface.normal;
    if (start.steered) {
        Vec3<Speed> const before_edge = hold.velocity;
        hold.velocity = applySkiEdge(hold.velocity, normal, start.heading, start.up,
                                     start.lock && start.lock_steer >= 0.0);
        Vec3<Speed> const change = hold.velocity - before_edge;
        double const x = change.x.numerical_value_in(mm / s);
        double const y = change.y.numerical_value_in(mm / s);
        double const z = change.z.numerical_value_in(mm / s);
        hold.edge_change_mm_s = std::sqrt(x * x + y * y + z * z);
    }
    Acceleration const lock_thrust = thrustAccel(suit);
    if (start.lock && start.steered && !jetting) {
        double const full_tick_cost =
            k_energy_drain_per_second * k_physics_tick.numerical_value_in(s);
        double const funded = std::min(1.0, static_cast<double>(energy) / full_tick_cost);
        hold.assist_wanted =
            skiLockAssist(hold.velocity, normal, start.heading, start.up, lock_thrust, 1.0).applied;
        SkiLockAssist const assist =
            skiLockAssist(hold.velocity, normal, start.heading, start.up, lock_thrust, funded);
        hold.velocity = assist.velocity;
        hold.assist_applied = assist.applied;
    }
    return hold;
}

SkiJumpStart skiLockJump(SkiStart const& start, Vec3<double> const& direction,
                         Vec3<Speed> const& velocity) {
    SkiJumpStart out{direction, velocity};
    Vec3<double> const& normal = start.surface.normal;
    Vec3<double> const face_h = normalized(Vec3<double>{normal.x, normal.y, 0.0});
    double const into_face = dot(out.direction, face_h);
    if (start.lock && into_face < 0.0) out.direction = out.direction - face_h * into_face;
    Speed const toward_face = dot(out.velocity, normal);
    if (start.lock && toward_face < 0.0 * mm / s)
        out.velocity = out.velocity - normal * toward_face;
    return out;
}

SkiMotion skiLiftToLockLine(SkiStart const& start, GameMap const& map, Length radius,
                            SkiMotion const& motion) {
    SkiMotion out = motion;
    if (start.lock && start.surface.kind != SkiSurfaceKind::k_terrain) {
        Length const board_clearance =
            skiLockBoardClearance(map, out.feet, start.surface.normal, radius);
        if (board_clearance < Length{}) {
            out.feet.z = out.feet.z - board_clearance;
            if (out.velocity.z < Speed{}) out.velocity.z = Speed{};
        }
    }
    return out;
}

SkiEnd skiTickEnd(SkiStart const& start, PlayerInputState const& input, bool jumped,
                  suit::SuitType suit, GameMap const& map,
                  std::span<StructurePrimitive const> solids, Vec3<Length> const& feet,
                  Vec3<Speed> const& velocity) {
    SkiEnd end;
    bool const ski_held = input.controls.ski_held;
    Capsule const volume = suitCapsule(suit);
    end.surface = ski_held ? skiSurface(map, solids, feet, volume, start.up) : SkiSurface{};
    end.skiing = start.engaged && end.surface.found;
    end.locked = start.lock && !jumped && end.surface.found &&
                 isSkiLockFace(end.surface.normal, start.up) && input.controls.attach_held;
    end.bears = end.skiing && end.surface.distance <= k_ski_layer + k_ski_layer_ramp;
    if (ski_held && !end.skiing) {
        SkiSurface const ahead =
            skiSurfaceWithin(map, solids, feet, volume, start.up, k_ski_prepare_range);
        end.preparing = ahead.found && dot(velocity, ahead.normal) < 0.0 * mm / s;
    }
    return end;
}

}  // namespace unbound
