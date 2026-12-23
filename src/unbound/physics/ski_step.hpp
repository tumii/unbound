/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The ski field's per-tick rules, in the order `step()` calls them: the tick-start decision
// (surface, engagement, lock, heading), the bearing share and layer acceleration, the edge and
// lock assist after integration, the lock part of a jump, the lock-line lift after contacts, and
// the end-of-tick surface. `step()` orders the phases; the rules are stated here.

#include <cstdint>
#include <span>

#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief The tick's movement directions as step() resolved them from the controls (its heading
///   and slice rule), which the ski rules read.
struct SkiDirections {
    /// The horizontal unit vector of `controls.view_yaw`.
    Vec3<double> view_forward{1.0, 0.0, 0.0};
    /// The walk direction of the held move keys (step()'s `walkDirectionFor(move_x, move_f)`);
    /// zero with no key, or with only opposed keys.
    Vec3<double> walk{};
    /// The walk direction of the side keys alone (`walkDirectionFor(move_x, 0)`); zero with none
    /// or both.
    Vec3<double> side_walk{};
    /// The side axis: -1 left, +1 right, 0 none or both.
    double side = 0.0;
};

/// \brief The ski field's decision at tick start (step() rules 1, 2, 4, 5).
struct SkiStart {
    /// `skiUp(prev)`; every later ski function reads it from here.
    Vec3<double> up{0.0, 0.0, 1.0};
    /// `s0`; not `found` while `controls.ski_held` is false.
    SkiSurface surface;
    /// `effective_skiing`.
    bool engaged = false;
    /// The lock holds this tick.
    bool lock = false;
    /// `engaged && surface.distance <= k_ski_layer + k_ski_layer_ramp` (the ski term of rule 3).
    bool bears = false;
    /// `h`; `prev.live.body.ski_heading` while not engaged.
    Vec3<double> heading{};
    /// A command applied and `h` is nonzero.
    bool steered = false;
    /// `skiLockSteer`'s value while `lock`, else 0.
    double lock_steer = 0.0;
};

/// \brief The ski field's surface, engagement, lock and heading at tick start.
/// \pre `directions.view_forward` horizontal unit; `walk` and `side_walk` horizontal, unit or zero.
/// \detail With `up = skiUp(prev)`, `feet` = prev position, `v` = prev velocity, `n = s0.normal`,
///   `D` = `directions.walk` nonzero (`dot > 1e-9`) and the capsule `suitCapsule(prev suit)`:
///   1. Surface: while `input.controls.ski_held`, `s0 = skiSurface(map, solids, feet, capsule,
///      up)`; otherwise there is no surface.
///   2. Engaged: `engaged = s0.found && !(D && |v_t| < k_ski_min_speed && !lock_wanted)`, with
///      `v_t` = `v` minus its `n` component and `lock_wanted` as in 4. Below the speed gate, ski
///      plus a direction runs on the legs (step()'s ground mode).
///   4. Lock: `lock = lock_wanted && engaged` with `lock_wanted = !constraint.clamped() && attach
///      && skiSurfaceTakesLock(s0, up) && (prev.live.body.ski_locked ||
///      (skiLockViewOpens(n, up, directions.view_forward) && (s0.kind == k_terrain ||
///      skiLockBoardClearance(map, feet, n, capsule radius) >= 0)))`, where `attach` is
///      `input.controls.attach_held` or, on a tick whose `prev` is `ski_locked`,
///      `input.intents.jump_pressed` (a jump from a lock jumps off the face even when the attach
///      control was already released for it). So a lock opens only while the view looks along the
///      face (and, on a structure or region face, the leaned board fits); a lock that holds is
///      re-tested for neither, whatever the view does (`view_pitch` is never read). An
///      unstructured face never takes a lock (skiSurfaceTakesLock). Ski with
///      attach held and the view down, up, into or away from a lock face is not a lock: the body
///      skis the face. Clamped sessions never lock. The clearance term
///      asks for room for the leaned board when the lock would form: the feet at least
///      `skiLockMinHeight` above the floor under the board's outer, low edge
///      (`skiLockBoardClearance`). A terrain
///      lock face is exempt: it is itself the ground the board rides, so a terrain half pipe is
///      not affected. `skiLiftToLockLine` keeps a held lock above that height. With no side key
///      steering it, a lock holds its height once upward momentum is spent and while the assist of
///      `skiHold` is funded. A climbing lock ends at a half pipe's rim, or in a bore that runs on
///      past its equator before the face itself overhangs (`skiTickEnd`), and the body goes on with
///      its momentum. On the tick a lock ends at either edge of the lock band, this rule takes no
///      more speed than one tick of `skiEdgeCap` at that speed plus one tick of gravity, air drag
///      and contact resolution aside.
///   5. Heading `h` (only while `engaged`; otherwise `h = prev.live.body.ski_heading`):
///      - Clamped: `h` = `slice.direction` signed by `directions.side`, else by the sign of `v_t`
///        along it while `|v_t| > k_zero_velocity_threshold`, else by the sign of
///        `prev.live.body.ski_heading` along it (+ when that is 0), projected onto the plane
///        perpendicular to `n` and normalized; no rate limit. A command applies while `D`.
///      - Unclamped: when `lock`, with `level = skiLockLine(n, up, view_forward, base,
///        controls.move_back)` and `steer = skiLockSteer(n, directions.side_walk)`, the command
///        is `skiLockSteeredLine(level, n, up, steer, v)`, so the key toward the face climbs and
///        the key away descends while the lock holds. Otherwise `directions.walk` projected onto
///        the plane perpendicular to `n` and normalized when that projection is nonzero, else
///        none. `base` is the direction of `v_t` when `|v_t| > k_zero_velocity_threshold` and
///        either `!prev.live.body.skiing` (the first engaged tick) or there is no command;
///        otherwise `prev.live.body.ski_heading` projected onto the plane and normalized (zero
///        when that projection is zero). With a command, `h = stepSkiHeadingAt(base, command, n,
///        k_ski_lock_tilt_gain, k_ski_lock_tilt_max_rate)` while `lock` and `lock_steer != 0` (a
///        side key tilts the lock), `h = stepSkiHeading(base, command, n)` otherwise, or
///        `h = command` when `base` is zero, or when `lock`, `prev.live.body.ski_locked` and
///        `dot(base, level) < 0` (a reversed lock line applies in one tick: the edge and the
///        assist do not read its sign, so the body never swings through the face's vertical).
///        Without a command, `h = base`. With the side key released `h` returns to the level
///        line only to within what the stored heading's grid (`1 / k_attach_normal_scale` per
///        component) can resolve: `stepSkiHeading`'s shrinking last turns round away, not exactly
///        level.
///      A command "applies" (`steered`) only when `h` ends up nonzero.
///   `bears` is `engaged && s0.distance <= k_ski_layer + k_ski_layer_ramp`; `lock_steer` is
///   `steer` while `lock` and unclamped, else 0. Pure.
[[nodiscard]] SkiStart skiTickStart(PlayerState const& prev, PlayerInputState const& input,
                                    SkiDirections const& directions,
                                    MovementConstraint const& constraint, GameMap const& map,
                                    SolidSet solids);

/// \brief The share of gravity's normal component the ski layer bears at `distance`:
///   `clamp((k_ski_layer + k_ski_layer_ramp - distance) / k_ski_layer_ramp, 0, 1)` -- all of it at
///   or below `k_ski_layer`, none at or above `k_ski_layer + k_ski_layer_ramp`, linear between.
///   step() applies it while engaged and not jetting. Pure.
[[nodiscard]] double skiBearingShare(Length distance);

/// \brief The ski field's acceleration while engaged: `n * skiLayerAccel(s0.distance, dot(v, n))`,
///   plus `skiOmnidirectionalAccel(suit, v, n)` when no command applied (`!start.steered`), with
///   `n = start.surface.normal` and `v = velocity` (the tick-start velocity). Leg drive is never
///   applied while engaged.
/// \pre `start.engaged`. Pure.
[[nodiscard]] Vec3<Acceleration> skiMovementAccel(SkiStart const& start, suit::SuitType suit,
                                                  Vec3<Speed> const& velocity);

/// \brief The edge and the lock assist after integration (step() rules 8, 9).
struct SkiHold {
    Vec3<Speed> velocity;
    /// The magnitude of the edge's velocity change, mm/s, as `sqrt(dx^2 + dy^2 + dz^2)` over the
    /// mm/s components; 0 when no command applied.
    double edge_change_mm_s = 0.0;
    /// Speed the assist added (`SkiLockAssist::applied` at the funded share).
    Speed assist_applied{};
    /// What the assist would add fully funded; 0 when the assist does not run.
    Speed assist_wanted{};
};

/// \brief `velocity` after the edge and the lock assist.
/// \pre `energy >= 0`.
/// \detail With `n = start.surface.normal`, `h = start.heading`, `up = start.up`:
///   8. Edge: while `start.steered`, `velocity = applySkiEdge(velocity, n, h, up, start.lock &&
///      start.lock_steer >= 0)`: a level or climbing lock never removes upward speed, a
///      descending one follows its line.
///   9. Assist: while `start.lock && start.steered && !jetting`, with `funded = min(1, energy /
///      (k_energy_drain_per_second * tick))`, `assist_wanted = skiLockAssist(v, n, h, up,
///      thrustAccel(suit), 1).applied` and the velocity and `assist_applied` from the same call at
///      `funded`. The assist is "wanted" on that tick when the call with `funded = 1` would add
///      speed whose cost (stepEnergy's milli-energy rule, vitals_step.hpp) is nonzero -- whether
///      or not the pool funds it. A tick on which the assist is wanted regenerates no energy, like
///      a jetting tick, so an empty pool stays empty and the skier slides down; when the edge alone
///      holds the body (cap at or above the drift) the assist is not wanted and regen runs.
///   Otherwise the velocity is unchanged by that rule and its numbers are 0. Pure.
[[nodiscard]] SkiHold skiHold(SkiStart const& start, Vec3<Speed> const& velocity,
                              suit::SuitType suit, bool jetting, std::int32_t energy);

/// \brief A jump's direction and the velocity it lands on, after the lock's part of rule 10.
struct SkiJumpStart {
    Vec3<double> direction;
    Vec3<Speed> velocity;
};

/// \brief The lock's part of a jump: off the face, never into it.
/// \detail While `start.lock`, with `n = start.surface.normal` and `o` the face's horizontal out
///   direction (`(n.x, n.y, 0)` normalized): a `direction` part into the face (`dot(direction, o)
///   < 0`) is removed, and a velocity component toward the face (`dot(velocity, n) < 0`) is
///   removed; parts along or away from the face are kept. `direction` is not renormalized and may
///   become zero (a direction straight into the face); `jumpImpulse` normalizes it and treats
///   zero as no direction. Without a lock both are returned unchanged. Pure.
[[nodiscard]] SkiJumpStart skiLockJump(SkiStart const& start, Vec3<double> const& direction,
                                       Vec3<Speed> const& velocity);

/// \brief Feet and velocity of the body.
struct SkiMotion {
    Vec3<Length> feet;
    Vec3<Speed> velocity;
};

/// \brief The lock line after contacts (step() rule 11b).
/// \detail While `start.lock` on a face that is not terrain (`s0.kind != k_terrain`), with `c =
///   skiLockBoardClearance(map, motion.feet, n, radius)`, where `n` is the tick-start lock normal
///   (`s0.normal`, not the stored `ski_normal`): when `c < 0` the feet rise by `-c` along world z
///   and a downward velocity z component becomes 0, so where the ground under the face rises the
///   lock line moves up and, measured against that `n`, the body never ends the step below
///   `skiLockMinHeight` over it. Otherwise `motion` is returned unchanged; a terrain lock face is
///   exempt (as in `skiTickStart`'s rule 4). Pure.
[[nodiscard]] SkiMotion skiLiftToLockLine(SkiStart const& start, GameMap const& map, Length radius,
                                          SkiMotion const& motion);

/// \brief The ski field at the end of the tick (step() rule 12's ski fields and rule 14's
///   `ski_preparing`).
struct SkiEnd {
    /// `s1`; not `found` while `controls.ski_held` or `start.engaged` is false.
    SkiSurface surface;
    bool skiing = false;
    bool locked = false;
    /// `skiing && surface.distance <= k_ski_layer + k_ski_layer_ramp`.
    bool bears = false;
    bool preparing = false;
};

/// \brief The end-of-tick ski surface at `feet` and what it means.
/// \detail `s1 = skiSurface(map, solids, feet, suitCapsule(suit), start.up)` while
///   `input.controls.ski_held` and `start.engaged`, else nothing found, also with a surface in
///   range: a body that was not engaged at tick start never ends the tick `skiing`, `locked` or
///   `bears`; `skiing = start.engaged && s1.found`;
///   `locked = start.lock && !jumped && skiSurfaceTakesLock(s1, up) &&
///   input.controls.attach_held`, so a lock riding onto an unstructured face ends on that tick;
///   `bears` as in `SkiEnd`; `preparing` = ski held, not `skiing`, and `skiSurfaceWithin(map,
///   solids, feet, capsule, up, k_ski_prepare_range)` finds a surface whose outward normal
///   `velocity` points against
///   (`dot(velocity, normal) < 0`, strictly). In a structure bore that runs on past its equator,
///   `s1` reads one contact per solid, at the capsule end furthest from the axis: once the
///   capsule's mid-height passes the axis height that is the upper end, its normal fails the
///   overhang rule, and nothing counts, so `locked` ends at a last normal with `dot(n, up)` of
///   about `(height - 2 * radius) / 2 / (bore radius - radius - k_ski_layer)`. A half pipe has no
///   bore above its rim, so its lock ends at the rim. Pure.
[[nodiscard]] SkiEnd skiTickEnd(SkiStart const& start, PlayerInputState const& input, bool jumped,
                                suit::SuitType suit, GameMap const& map, SolidSet solids,
                                Vec3<Length> const& feet, Vec3<Speed> const& velocity);

}  // namespace unbound
