/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// An agent's own drive for one tick, in the order step() runs it: the move keys, the support at
// tick start, the jet, the gravity share, dashes, jumps and the carried flag's load.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/physics/authored_actions.hpp"
#include "src/unbound/physics/ski_step.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief The tick's move keys resolved once.
struct MoveKeys {
    /// Side axis: +1 right only, -1 left only, 0 none or both.
    double x = 0.0;
    /// Forward axis: +1 forward only, -1 back only, 0 none or both.
    double f = 0.0;
    /// `controls.thrust_z`.
    double z = 0.0;
    /// `{x, f, z}` as int8: a decided dash's or jump's `thrust`.
    std::array<std::int8_t, 3> thrust{};
    /// The horizontal unit vector of `controls.view_yaw`: `(cos h, sin h, 0)` with `h =
    /// yawFromQuantum(view_yaw)`, so yaw 0 faces +x and a quarter turn (16384) faces +y.
    Vec3<double> view_forward{1.0, 0.0, 0.0};
    /// `walkDirectionFor(constraint, view_forward, x, f)`.
    Vec3<double> walk{};
    /// `dot(walk, walk) > 1e-9`.
    bool engaged = false;
};

/// \brief The horizontal walk direction of `(move_x, move_f)` under the session's movement mode.
/// \detail Clamped: `slice.direction * move_x`, so "left/right" runs along the slice and
///   `move_f` and the view are ignored (the heading is the slice direction). Unclamped (free
///   heading): `view_forward * move_f + right * move_x` with `right = (view_forward.y,
///   -view_forward.x, 0)`, the heading turned 90 degrees clockwise seen from +z. The view pitch is
///   never consumed (the jet is the vertical channel), and only the accel direction follows the
///   heading: velocity is never rotated. A dash's or a jump's own authored `(move_x, move_f)`
///   goes through the same rule, so an applied impulse points exactly where a decided one would.
///   Not normalized: a diagonal has length sqrt(2). The rule of `steerWalkDirection`
///   (kinematics/steer.hpp). Pure.
[[nodiscard]] Vec3<double> walkDirectionFor(MovementConstraint const& constraint,
                                            Vec3<double> const& view_forward, double move_x,
                                            double move_f);

/// \brief The tick's move keys from `controls`: the axes by the rule of `steerAxes`, the view
///   heading by the rule of `steerViewForward` and the walk direction by the rule of
///   `steerWalkDirection` (kinematics/steer.hpp); `engaged` is `!jetHovers(walk, 0)`. So
///   unclamped, with `h = yawFromQuantum(controls.view_yaw)`, `walk = (cos h, sin h, 0) * f +
///   (sin h, -cos h, 0) * x`; clamped, `walk = slice.direction * x` (right is +`slice.direction`).
///   Pure.
[[nodiscard]] MoveKeys moveKeys(PlayerControls const& controls,
                                MovementConstraint const& constraint);

/// \brief What bears the body at tick start.
struct StartSupport {
    /// `classifyVolumeContact` at the start feet's footprint (the stand surface is the top of the
    /// solid interval bearing the body); its `ground` is "the ground" below.
    VolumeContact contact;
    /// `classifyFaceSupport(start feet, volume, solids)`.
    FaceSupport face;
    /// The bearing normal before the ski field's override: `face.normal` when `face.supported`
    /// and either the ground alone does not walk-ground the feet or `face.height_mm` is at or
    /// above the ground height; else `contact.ground`'s normal when there is a ground; else +z.
    Vec3<double> normal{0.0, 0.0, 1.0};
    /// The ground alone walk-grounds the feet when `contact.ground` exists and the feet's z is at
    /// most its height plus `k_ground_epsilon_mm` (feet below the ground count too). Forced true
    /// whenever `normal` is taken from `face`.
    bool walk_grounded = false;
};

/// \brief The support at `prev`'s feet.
/// \pre `volume` is `prev`'s capsule.
/// \detail Pure.
[[nodiscard]] StartSupport startSupport(PlayerState const& prev, GameMap const& map,
                                        SolidSet solids, Capsule const& volume);

/// \brief Whether the jet burns this tick.
/// \detail Jetting is a hard on/off gate, not a proportional one: a burning jet gets full thrust
///   or none. False whenever `jet_held` is false. The gate is an initiate/continue split, not a
///   bare `energy > 0`: a burn already running (`prev.live.body.jetting`) only needs `energy > 0`
///   to continue, down to exactly 0; a fresh press (`!prev.live.body.jetting`) needs at least
///   `k_energy_drain_per_second * (k_jet_initiate_ms / 1000)` banked, enough for
///   `k_jet_initiate_ms` (kinematics/tuning.hpp) of full-rate drain, so the spin-up feels the
///   same length across armors. Without the split, a held jet at an empty pool would re-fire at
///   full thrust the instant one regen tick nudged the pool above 0, delivering full thrust at a
///   partial duty cycle indefinitely instead of one tank's worth of burn. Pure.
[[nodiscard]] bool jetEngaged(PlayerState const& prev, bool jet_held);

/// \brief A burning jet's acceleration.
struct JetThrust {
    /// The jet's own acceleration (gravity not included).
    Vec3<Acceleration> accel{};
    /// `jetHovers(keys.walk, keys.z)` (kinematics/steer.hpp): no walk direction and `thrust_z ==
    /// 0`.
    bool hovers = false;
    /// The ground-effect cast's hit distance, mm; -1 when it found nothing or the jet hovers.
    double clearance_mm = -1.0;
    /// The share of the full jet drain this tick costs (`stepEnergy`): 1 for a directed jet,
    /// `hoverDrainShare(suit, accel)` (kinematics/jet_hover.hpp) for a hover.
    double drain_share = 1.0;
};

/// \brief The jet's acceleration for a burning jet.
/// \pre The jet burns this tick (`jetEngaged`); `volume` is `prev`'s capsule.
/// \detail A hover (`jetHovers(keys.walk, keys.z)`, kinematics/steer.hpp) is
///   `hoverJetAccel(prev.spawn.suit_type, prev.live.body.velocity)` (kinematics/jet_hover.hpp:
///   gravity cancelled, the rest of the thrust braking the velocity to zero) with `drain_share =
///   hoverDrainShare(suit, accel)`, no ground effect and `clearance_mm = -1`. A directed jet has
///   `drain_share = 1` and accelerates along the unit vector of `(keys.walk, keys.z)` by
///   `thrustAccel(suit) * jetGroundEffectGain(d)` (kinematics/jet_ground_effect.hpp), `d` the
///   clearance cast
///   (`clearanceAlong`, up to `k_jet_ground_effect_range_mm`) from the capsule surface opposite
///   the thrust along the reversed thrust direction; gain 1 with no hit. Pure.
[[nodiscard]] JetThrust jetThrust(PlayerState const& prev, MoveKeys const& keys, GameMap const& map,
                                  Capsule const& volume);

/// \brief The share of gravity's normal component the bearing surface takes: 0 while jetting,
///   `skiBearingShare(ski.surface.distance)` while the ski field is engaged, 1 when walk-grounded,
///   else 0. Pure.
[[nodiscard]] double gravityBearing(bool jetting, SkiStart const& ski, bool walk_grounded);

/// \brief Gravity (`-k_gravity` along z) less `bearing` times its component along `normal`. Pure.
[[nodiscard]] Vec3<Acceleration> bearingGravity(Vec3<double> const& normal, double bearing);

/// \brief This tick's dashes: late authored dashes, then the in-time one, or the decided one.
/// \detail A dash is an instant impulse along a held direction; the double-tap that triggers it
///   is already this tick's `dash_pressed` edge. Late (apply mode, in tick order): admitted when
///   not `held`, its `thrust` has a direction and the energy left (`prev` energy minus
///   `*late_energy_spent`) covers the suit's `dash_energy_cost`, which is then added to
///   `*late_energy_spent`. In time: admitted when not `held` and `dashGate` passes on
///   `withEnergy(prev, energy - *late_energy_spent)` with its own `thrust`. Deciding (a null
///   authored list, `!authored.applying()`): `input.intents.dash_pressed && dashGate(prev,
///   thrust)` gives one dash at `now` with `thrust`. An apply-mode step with an empty list
///   decides no dash, even with `dash_pressed`.
///   Returns the admitted dashes in performed order. Not pure: takes and admits on `authored`.
/// \pre `late_energy_spent` is not null.
[[nodiscard]] std::vector<AgentAction> takeDashes(PlayerState const& prev,
                                                  PlayerInputState const& input, TickPoint now,
                                                  bool held,
                                                  std::array<std::int8_t, 3> const& thrust,
                                                  AuthoredActions& authored,
                                                  std::int32_t* late_energy_spent);

/// \brief This tick's jumps and the jump cooldown after them.
struct JumpTake {
    /// The performed jumps, in order.
    std::vector<AgentAction> jumps;
    /// The jump cooldown after this tick.
    NanosecondI64 cooldown{};
    /// A jump happens this tick (`!jumps.empty()`).
    bool rising_edge = false;
};

/// \brief This tick's jumps and the cooldown they leave.
/// \detail The cooldown first decays by one tick (floored at 0). Deciding (a null authored list,
///   `!authored.applying()`): a jump commits on
///   `grounded && input.intents.jump_pressed && jumpGate(grounded, decayed)` (whether or not the
///   body jets); a press while the cooldown runs is ignored, not queued. A commit resets the
///   cooldown to `k_jump_min_interval`; otherwise it is the decayed value (also airborne or held).
///   An apply-mode step (any non-null list, an empty one included) performs no decided jump,
///   even with `jump_pressed`, yet its cooldown starts at `k_jump_min_interval` when the decided
///   rising edge holds (`grounded`, `jump_pressed`, `jumpGate` open on the decayed cooldown) and
///   at the decayed cooldown otherwise; then each late jump (tick order) is
///   admitted when not `held` and raises the cooldown to `max(current, k_jump_min_interval - lag)`;
///   the in-time jump is admitted when not `held` and `jumpGate(grounded, current)`, and resets it
///   to `k_jump_min_interval`. The cooldown closes the ski + direction + jump-spam speed exploit
///   the directional top-up of `jumpImpulse` alone leaves open: a landing redirects part of a fall
///   into horizontal speed that only drag takes back, so a body re-jumping the instant it
///   regrounds would compound it (see kinematics/suit.hpp's `k_jump_min_interval`). Not pure:
///   takes and admits on `authored`.
/// \todo ISSUE 26-11-05-06 In an applied step, a pressed jump sets the jump cooldown even when no
///   jump is admitted
[[nodiscard]] JumpTake takeJumps(PlayerState const& prev, PlayerInputState const& input,
                                 TickPoint now, bool held, bool grounded,
                                 std::array<std::int8_t, 3> const& thrust,
                                 AuthoredActions& authored);

/// \brief `velocity` after every jump's impulse, in order.
/// \detail Each jump's direction is `walkDirectionFor(constraint, view_forward, thrust[0],
///   thrust[1])`; it and the velocity pass through `skiLockJump(ski, ...)` (ski_step.hpp: on a
///   tick whose lock holds, the part into the face is taken off both), then
///   `jumpImpulse(suit, velocity, normal, direction)` (movement.hpp) is added. `normal` is the
///   ski surface's while the ski field is engaged, else the bearing ground's or walkable
///   structure top's, +z without one. A jump and a jet on the same tick both apply: the jet's
///   acceleration is already in `velocity`. Pure.
[[nodiscard]] Vec3<Speed> applyJumps(std::span<AgentAction const> jumps, SkiStart const& ski,
                                     Vec3<double> const& normal,
                                     MovementConstraint const& constraint,
                                     Vec3<double> const& view_forward, suit::SuitType suit,
                                     Vec3<Speed> const& velocity);

/// \brief `velocity` after every dash's impulse, in order.
/// \detail Each dash adds `dashImpulse(suit, up)` along its `dash_dir`: the unit vector of (the
///   horizontal walk direction `walkDirectionFor(constraint, view_forward, thrust[0], thrust[1])`,
///   `thrust[2]`), projected onto the plane of `normal` and renormalised when `grounded`, with
///   `up` the z component of that final unit vector (after the projection). Pure.
[[nodiscard]] Vec3<Speed> applyDashes(std::span<AgentAction const> dashes, bool grounded,
                                      Vec3<double> const& normal,
                                      MovementConstraint const& constraint,
                                      Vec3<double> const& view_forward, suit::SuitType suit,
                                      Vec3<Speed> const& velocity);

/// \brief `velocity` with the carried flag's load.
/// \detail Unchanged when `prev.live.arm.item` is not `ArmItem::k_flag`. With the flag,
///   `flagCarryVelocityCorrection(suit mass, prev_velocity, dv_non_gravity, one tick)`
///   (kinematics/flag.hpp) is added: the flag's own inertia and drag acting on its carrier, after
///   every other velocity contribution of the tick and before position integration.
///   `dv_non_gravity` is `velocity - prev_velocity` minus `gravity_carried * k_gravity *
///   k_physics_tick` downward, gravity's own share, which accelerates both masses alike and is
///   never shared. step() passes `gravity_carried` 0 under a hover (gravity cancelled outright)
///   and `1 - b` otherwise, `b` the bearing share (`gravityBearing`: 1 on a walking surface, the
///   layer fade while skiing, 0 airborne or jetting), so jetting with a direction held (the first
///   ticks of a jet-off the ground) still has the full `g * k_physics_tick` subtracted although
///   `grounded` reads true. Pure.
[[nodiscard]] Vec3<Speed> flagCarryLoad(PlayerState const& prev, Vec3<Speed> const& prev_velocity,
                                        Vec3<Speed> const& velocity, double gravity_carried);

}  // namespace unbound
