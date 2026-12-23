/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/late_action.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/kinematics/debug.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief The input a HELD body (spawn_hold_remaining_ns > 0) is stepped with: the intents'
///   `select_slot` and the controls' `tick`, `view_yaw`, `view_pitch`, `aim_target` and
///   `laser_held` copied from `input`, every other command at its default (no movement, jet, jump,
///   dash, ski, attach, fire, melee or throw).
/// \detail Pure; step() calls it so the freeze is one rule and not a condition per branch.
[[nodiscard]] PlayerInputState heldInput(PlayerInputState const& input);

/// \brief The guided latch (`AgentLook::guided`) step() gives the agent `prev` whose current slot
///   after this tick's switch is `current_slot` and whose controls carry `laser_held`.
/// \pre `current_slot < k_inventory_slot_count`; `prev.spawn.suit_type` valid.
/// \detail A press is `laser_held && !prev.live.look.laser_on` (the laser key down this tick, up
///   the tick before). On a press while `guidedCarrierSlot(prev, current_slot)`
///   (kinematics/wrist_laser.hpp) the result is `!prev.live.look.guided`; in every other case (no
///   press, key held on, key released, a press on a hand-held carrier, the melee slot or an arm
///   slot that does not fire a weapon) it is `prev.live.look.guided` unchanged. So the latch
///   survives slot switches and is shared by the large slot and the arm slot: a press on either
///   flips both. A freshly spawned state starts it false. A held body steps with `heldInput`,
///   which keeps `laser_held`, so a press during a spawn hold toggles too. Pure.
[[nodiscard]] bool nextGuided(PlayerState const& prev, std::uint8_t current_slot, bool laser_held);

/// \brief What one agent's step() decided this tick besides its next state; never serialized.
/// \detail `fire_requested`: the equipped slot fires this tick, with `fired_weapon` (the equipped
///   weapon after this tick's slot switch; `k_none` when nothing fires). `throw_released`: the
///   arm's throw swing reaches its release this tick (the tick `stepWorld` spawns the thrown
///   projectile, places the deployable or throws the flag), not the earlier commit tick.
///   `grapple_launched`: the arm launched the grapple this tick (`stepWorld` casts the hook).
///   `melee_committed`: a new melee swing was committed this tick (`resolveMeleeHits` resolves its
///   arc). `impact_hitpoints` is the armor demand of this tick's surface impacts (0 when none).
///   `actions` lists
///   every action performed this tick in step()'s evaluation order (dash, jump, slot switch, melee
///   swing, reload, fire, grapple cut, arm commit, arm release or grapple cast, arm throw), each
///   with `tick` = `now` and `seq` 0: `k_dash`/`k_jump` carry `thrust` = (move_x, move_f, thrust_z)
///   of the controls, each in {-1, 0, 1}; `k_slot_switch` the new slot; `k_reload`/`k_fire` the
///   equipped slot; `k_melee_swing` `basis.origin` = the returned position and `basis.yaw`/`pitch`
///   = the swing's latched view. step() leaves the spawn bases (`k_fire`, `k_arm_throw`,
///   `k_grapple_cast`) and `first_projectile_id` empty; stepWorld fills them before it spawns.
///   `k_reload` is only a manual reload (the reload key started it); `k_grapple_cut` only a cut the
///   throw key made (an overcharge cut is no action); `k_arm_commit` the tick the arm's charge
///   starts; `k_arm_release` a throw item's launch (`k_grapple_cast` the grapple's);
///   `k_arm_throw` the tick `throw_released` is set. In apply mode `actions` holds the performed
///   authored actions themselves (their seqs, ticks, bases and ids unchanged), in the same
///   evaluation order (per kind: the late ones in tick order, then the in-time one), and `rejected`
///   every refused one (`k_gate_closed`); `rejected` is empty in decide mode. `fire_requested` is
///   true when any fire was performed and `fired_weapon` is the last performed fire's weapon.
struct AgentStepOutput {
    bool fire_requested = false;
    weapon::WeaponType fired_weapon = weapon::WeaponType::k_none;
    bool throw_released = false;
    bool grapple_launched = false;
    bool melee_committed = false;
    std::int32_t impact_hitpoints = 0;
    std::vector<AgentAction> actions;
    std::vector<RejectedAction> rejected;
    /// Apply mode only: one entry per performed LATE jump and dash (`tick < now`), jumps first,
    /// each kind in performed order: {the agent's id, the action's tick, the velocity that one
    /// impulse added (its own share of applyJumps/applyDashes), `k_in_step`}. Empty in decide
    /// mode and for in-time actions. stepWorld back-dates them (world_state.hpp).
    std::vector<LateImpulse> late_impulses;
};

/// \brief step()'s result: the agent's next state, this tick's outputs, the step's force
///   breakdown for the debug overlays (`debug`, never part of the state; see `PlayerDebugInfo`)
///   and the presentation values the step produced (`presentation`, never part of the state).
/// \detail `presentation.agent_id` is `prev.spawn.agent_id`. For a live (not spawn-held) body:
///   `ski_axis` = the ski heading quantized like `ski_normal` while the ski field acted this tick
///   with a directional command (a direction key or a lock), zero otherwise; `ski_preparing`,
///   `ski_lock_assisting` and `structure_supported` follow step()'s steps 12 and 14 below;
///   `dashed` = a dash impulse was applied this tick. For a spawn-held body the ski fields are
///   false/zero, `dashed` false and `structure_supported` = a walkable structure top in contact at
///   the (unchanged) start-of-tick feet. For a live body `step_rise` is the step's
///   `BodyContacts::step_lift` (physics/body_contacts.hpp); for a held body it is 0. step() never
///   sets `shield_blocked` or `damage_yaw`; stepWorld fills those from this tick's damage.
struct AgentStep {
    PlayerState state;
    AgentStepOutput output;
    PlayerDebugInfo debug;
    PresentationSample presentation;
};

/// \brief Advances one agent's PlayerState by one physics tick with the tunables of
///   `prev.spawn.suit_type`: its row of the suit table (`suit::describe`), the shared movement
///   constants and the derived free functions of kinematics/suit.hpp (`thrustAccel`,
///   `groundFrictionCoeff`, `dashImpulse`, `dashOverchargeNs`, `suitCapsule`). The returned state
///   keeps `prev.spawn.suit_type`.
/// \pre `prev.spawn.suit_type` is a valid suit (not `k_count`); `now` is the tick this step
///   produces (the previous world tick plus one tick).
/// \detail `input` holding `PlayerIntents` DECIDES this tick's actions from them (everything
///   below). `input` holding an action list APPLIES exactly those actions instead, stepped with
///   its controls and no intents. Kinds are handled in step()'s evaluation order (dash, jump, slot
///   switch, melee swing, reload, fire, grapple cut, arm commit and arm release or grapple cast,
///   arm throw); per kind, every LATE action of that kind (`tick < now`) comes first, in tick order
///   (list order among equal ticks), each admitted on its own resource against the running state
///   and applied on top of the previous ones, then at most one IN-TIME action (`tick == now`,
///   the list's first of that kind) through the decide path's gate on that running state. A
///   second in-time action of a kind, or a release of the kind the arm item does not launch
///   (`k_arm_release` for the grapple, `k_grapple_cast` for any other item), is refused.
///   Commits and releases/casts of the arm form one late sequence, in tick order. A spawn-held
///   body refuses every kind but the slot switch and the arm throw (late or in time); the arm
///   throw keeps its own crossing rule in time. An in-time action passes exactly the gate the
///   decide path uses and then acts as the decided one would, taking its values from the action:
///   the dash/jump direction from `thrust` (move_x and move_f through the same heading/slice rule
///   as the controls, thrust_z as the vertical; the dash's `dash_dir` and `up` as stated below),
///   the switched slot, the melee swing's yaw/pitch from `basis`, a reload or fire only on
///   `action.slot` == the equipped slot, the arm's throw key as held on a commit tick (charge 0)
///   and as held until the release/cast tick (charge running); the late arm sequence applies first,
///   as the arm state stepArm starts the tick from (a late commit makes the incoming charge `lag`,
///   a late release clears the charge and raises the incoming cooldown so it reads `max(current,
///   full - lag)` after this tick's decay), and the in-time commit and release then follow stepArm
///   on that state. A late action skips the situational gate and needs only that the body is not
///   spawn-held (but for the arm throw) and its resource on the running state: energy for a dash
///   (and a direction) or a melee cost (the start-of-tick energy less what earlier late dashes and
///   swings of this tick spent), an occupied slot other than the current one for a switch, a
///   startable magazine in `action.slot` for a reload (a magazine weapon, no reload running, not
///   full), a projectile weapon in `action.slot`, a round in its magazine and railgun ammo for a
///   fire (all on `action.slot`, whatever is equipped), a flying or attached grapple for a cut
///   (`grappleCutGate`; one cut per tick), an idle arm with a pouch item for a commit (not
///   overcharged, not cut, the item on the throw key), a charge at or past spin-up for a release, a
///   non-grapple item and no overcharge for a throw. Late actions apply cumulatively: every
///   cooldown/timer one sets becomes `max(current, full - lag)` with `lag = now - action.tick`
///   (slot fire cooldown, melee swing and cooldown, arm cooldown, jump cooldown, the dash's
///   overcharge, a cut's arm cooldown floor; a magazine reload is `full - lag` and one that
///   back-dates to 0 completes, refilling the magazine), rounds, railgun ammo, pouch items and
///   energy are spent per action, a late commit's charge is `one tick + lag` (what the in-time
///   commit's charge would be at `now`), the stamps
///   (`switched_at`) are the latest performed tick, the melee wedge the latest
///   performed swing's, and every dash and jump impulse is applied at `now`, in performed order
///   (`applyJumps`, `applyDashes` in agent_drive.hpp, one impulse at a time), and each late one is
///   reported in `AgentStepOutput::late_impulses`. Late actions are ordered by tick
///   only within one kind (or the arm's commit/release sequence): across kinds step()'s evaluation
///   order rules, so a late fire at T1 and a late reload at T2 > T1 are judged reload first, a late
///   cast and a later late cut cut first. Every refused action lands in `AgentStepOutput::rejected`
///   with `k_gate_closed` and has no effect. A list of only in-time actions behaves exactly as the
///   decide path that recorded it. Pure function: the same (prev, input, now, map, constraint)
///   always produces the same output state. `now` is the one clock step() reads: the shield regen
///   gate (`stepShield`) measures `now - 1 tick` against `prev.live.vitals.last_damage` (and, for a
///   never-damaged agent, against tick 0). This is what makes the simulation deterministically
///   re-computable from a recorded input stream (the map and constraint are both static for a given
///   session). The suit is a runtime value read from the state, no template and no virtual
///   dispatch. `constraint` selects the movement mode (see MovementConstraint). CLAMPED (the
///   default -- implicitly built from a Slice) is the 2D behavior: `slice.direction` sets which way
///   "left/right" move, and every tick the resulting position and horizontal velocity are
///   *projected back onto the slice line* -- not just given a preferred direction -- because the
///   real 3D terrain's normal generally isn't symmetric about an arbitrarily chosen line, so
///   slope/gravity interactions would otherwise drift the player off it, silently desyncing from
///   the 2D renderer (which only ever draws the ground along the ideal line). This is what lets the
///   playable 2D slice be reoriented to any angle while staying internally consistent. Defaults to
///   the original line: through the origin, along x; a positive `move_x` (right) moves along
///   +`slice.direction`. UNCLAMPED (free heading) instead drives movement from the input's
///   quantized view_yaw and skips the slice projection: with `h = yawFromQuantum(view_yaw)`,
///   forward (`move_f > 0`) is `(cos h, sin h, 0)` and right (`move_x > 0`) is `(sin h, -cos h, 0)`
///   (`walkDirectionFor`, agent_drive.hpp) -- see step()'s body. Jet: `jetEngaged` and
///   `jetThrust` (agent_drive.hpp); every jetting tick drains
///   `k_energy_drain_per_second` per second times `JetThrust::drain_share` (a hover pays for the
///   thrust it uses; a milli-energy remainder carries sub-unit drain
///   across ticks). Jump: `takeJumps`, `applyJumps` (`grounded` as in the ski field's step 3
///   below, whether or not the body is jetting this tick). Dash: `takeDashes`, `applyDashes`. Hand
///   weapons: `takeSlotSwitch`, `decaySlotCooldowns`, `takeMagazines`, `takeFire`
///   (hand_weapons.hpp), in that order: the cooldowns decay (the current slot's by the whole
///   tick) before the fire check reads them, so a current weapon whose remaining cooldown is at
///   most one tick may fire on this tick; melee: `takeMelee` (melee_step.hpp). Buckler: after
///   the melee phase,
///   while the melee slot's `k_buckler` is deployed with `deployed_at` set, the passive drain
///   `bucklerDrainSince(e) - bucklerDrainSince(e - k_physics_tick)` (game/buckler.hpp,
///   `e = now - deployed_at`) leaves the pool, floored at 0 (0 on the commit tick). A late,
///   back-dated commit (`deployed_at = now - lag`, `takeMelee`) is charged from the applying tick
///   on, that tick paying `bucklerDrainSince(lag) - bucklerDrainSince(lag - k_physics_tick)`, and
///   never for the lag ticks before it. After
///   `takeFire` and `takeArm`, `bucklerAfterShot` (melee_step.hpp) retracts a deployed buckler on a
///   tick a round is fired or an arm item released or the grapple cast, and restarts the melee
///   cooldown at `meleeCooldown(k_buckler)`; the drain of that tick is still paid. After the step,
///   a buckler that is up (`bucklerUp`, kinematics/buckler.hpp) retracts (`deployed` false,
///   `deployed_at` kept) when the pool is 0 or `leftHandReloading(out, now)`. Energy and
///   shield: `stepEnergy`, `stepShield`, `overchargeAfter` (vitals_step.hpp). Arm and grapple:
///   `refillPouch`, `takeArm`, `carriedGrapple` (arm_step.hpp). A body with
///   `prev. spawn_hold_remaining_ns > 0` is stepped with `heldInput(input)`: position unchanged,
///   velocity zeroed before integration (so an explosion impulse written between ticks never moves
///   it), jetting/skiing/ski_locked false, attach_work_mm_s 0,
///   `grounded`/`ski_normal`/`ski_heading` held at `prev`'s values (the presentation sample as
///   `AgentStep` says), while timers (cooldowns, arm, grenade refill, melee) advance and shield
///   regen runs as usual, the slot switch runs as usual, and the hold is decremented by one tick,
///   floored at 0 -- or, while `prev.spawn.hold_until_release` is set, floored at one tick
///   (`k_physics_tick_ns`), so such a body stays held for as long as the flag is set; the flag
///   itself is carried to the output unchanged (a body with hold 0 is unaffected by the flag and
///   stays live). The tick that brings it to 0 is still a held tick; the next one is live, so a
///   flag cleared between ticks (hold at one tick) makes the body live on the second following
///   step. Carried flag: `flagCarryLoad` (agent_drive.hpp), after the dash impulse and before
///   position integration. Every overcharge gate reads `isOvercharged(prev)`, so a tick is wholly
///   overcharged or not.
///   Flag grab/return/capture (physics/flag_step.hpp's `resolveFlagTouches`) and the forced drop
///   of a carried flag (`dropFlagsOfOverchargedCarriers`) are not gated here: stepWorld runs them
///   after every agent's step() and reads `isOvercharged` on that post-step state, so they act
///   from the very tick an agent becomes overcharged, one tick sooner than these prev-based gates.
///   Contacts: `resolveBodyContacts` (body_contacts.hpp) integrates the position and
///   resolves the play area, region boundaries, structures and deployables, the pinch, ceiling
///   and ground and the slice; `AgentStepOutput::impact_hitpoints =
///   contactArmorHitpoints(contacts.impact_demand)` (physics/impact_damage.hpp; 0 on a held
///   tick), the suit's mass being the body's. While ski-locked, the contacts' share of
///   `attach_work_mm_s` is their `removed_normal_speed` in mm/s. step() never touches
///   armor itself: stepWorld applies the demand. Wrist laser: after `look.laser_on` and
///   `look.guided` are set, `out.look.laser_warmup_ns = nextLaserWarmup(out, now,
///   k_physics_tick_ns)` with `out`'s warm-up still `prev.live.look.laser_warmup_ns`
///   (kinematics/wrist_laser.hpp): it grows by the tick, capped at `k_laser_warmup_ns`, on every
///   tick `laserWanted(out, now)` holds and is 0 on any other, so `laserShown` is first true on the
///   10th consecutive wanted tick. Held levels: `out.live.look.held = heldOf(input.controls)` for
///   the input the step used (heldInput's while spawn-held, so all false and thrust 0). Ski field
///   and movement, in this order; the ski rules are stated in ski_step.hpp, with `n` the tick-start
///   ski surface's normal and `tick` = k_physics_tick:
///   1. Surface: `skiTickStart` (ski_step.hpp): surface `s0`, engagement, lock and heading.
///   2. Engaged: `skiTickStart` (`effective_skiing` is its `engaged`).
///   3. Grounded (tick start): the terrain/walk-support test (feet within k_ground_epsilon_mm of
///      the bearing ground, or a walkable structure top in contact, `classifyFaceSupport`) or
///      `skiTickStart`'s `bears`. The jump gate and the dash's ground-plane projection read it;
///      while `effective_skiing` their normal is `n`.
///   4. Lock: `skiTickStart` (`lock`).
///   5. Heading `h`: `skiTickStart` (`heading`, `steered`).
///   6. Accelerations: gravity, minus `b` times its `n` component, with the bearing share `b =
///      skiBearingShare(s0.distance)` while `effective_skiing && !jetting`, `b = 0` while jetting;
///      plus `skiMovementAccel` while `effective_skiing`; plus `airDragAccel(suit::airDrag(row),
///      prev velocity)` and the jet thrust above. Not jetting, grounded and not
///      `effective_skiing` (walking, or ski + direction below the speed gate): `b = 1` (gravity
///      minus its normal component on the bearing surface), `groundModeAccel(suit, v, normal,
///      walk direction, ski_held)` and `walkDriveAccel(...)`. Leg drive is never applied while
///      `effective_skiing`.
///   7. Integration: `new_v = prev velocity + accel * tick`.
///   8. Edge: `skiHold`.
///   9. Lock assist: `skiHold`.
///   9b. Ski approach field: while `input.controls.ski_held` and not jetting, the velocity becomes
///      `skiApproachVelocity(map, solids, prev feet, capsule, velocity, feet_up, ski heading, view
///      forward)` (ski_approach.hpp) with `feet_up` = the locked face's normal while locked, else
///      `skiUp(prev)`; the call is left out while `skiApproachIsIdle(s0)`, when it changes nothing;
///      jumps and dashes of the tick come after it.
///   10. Jump and dash as stated above (a jump while skiing pushes along `n`); the lock's part of
///      a jump is `skiLockJump`.
///   11. Contacts: `resolveBodyContacts`.
///   11b. Lock line: `skiLiftToLockLine`, after step 11's contacts; then a velocity of
///      magnitude below `k_zero_velocity_threshold` (constants.hpp) becomes exactly zero.
///   12. End of tick: `skiTickEnd` at the end feet gives `out.body.skiing` and `ski_locked`;
///      `ski_normal` = `skiTickEnd`'s `s1.normal` quantized (k_attach_normal_scale) while
///      `skiing`, else zero; `ski_heading` = `h` quantized; the sample's `ski_axis` = `h`
///      quantized while `skiing` and a command applied, else zero; the sample's
///      `structure_supported` = a walkable structure top in contact at the end feet
///      (`classifyFaceSupport`); `grounded` = feet within k_ground_epsilon_mm of the end-of-tick
///      bearing ground, or that structure contact, or `skiTickEnd`'s `bears`.
///      `attach_work_mm_s` = on a tick that ends `ski_locked`, round(`skiHold`'s
///      `edge_change_mm_s` + |layer acceleration| x tick while effectively skiing + the
///      contacts' `removed_normal_speed`) in mm/s, saturated at 65535 (the lock assist excluded); 0
///      otherwise, and 0 on a held step. Never read by step().
///   13. Energy: `stepEnergy`, after step 12, with `skiHold`'s `assist_applied` and
///      `assist_wanted` of step 9.
///   14. Presentation flags (of the sample, `AgentStep::presentation`): `ski_preparing` =
///      `skiTickEnd`'s `preparing`.
///      `ski_lock_assisting` = the lock assist of step 9 added speed (`a > 0`); false whenever the
///      assist did not run (not locked at tick start, no command applied, or jetting) and when it
///      ran with nothing to add (no downward drift, or a funded share of 0). It follows the
///      tick-start lock (step 4), so it can be true on the tick a jump or the end of the face
///      clears `ski_locked` (step 12). Neither is read by the sim.
///   Play area: the stored position is rounded to whole mm; on a circle the rounding never carries
///   the body out: when the rounded point fails boundsContain while the unrounded one lies within
///   k_play_area_rounding_band_mm (1 mm) of the circle, the stored x/y become clampToBoundsWholeMm
///   of the unrounded point instead, so a body the play-area clamp confined ends the tick inside
///   the circle exactly, at whole mm. A rectangle ends inside up to rounding of its own bounds
///   (exactly inside for whole-mm bounds).
///   Velocity: the stored velocity is the tick's end velocity, computed in double (a dash adds its
///   `dashImpulse` unrounded), with each component rounded to the nearest whole mm/s, halves away
///   from zero (`std::llround`): a stored component is within 0.5 mm/s of the computed one.
///   Turning the heading against the run on a locked plumb wall flips the lock line without
///   changing the velocity, so it adds no `attach_work_mm_s`: a reversed carve is silent by design.
AgentStep step(PlayerState const& prev, AgentInput const& input, TickPoint now, GameMap const& map,
               MovementConstraint const& constraint = MovementConstraint{});

/// \brief Same as the four-argument step, but resolves every structure push-out/support query
///   against `solids` (`SolidSet{map, deployableSolids(...)}`: the map structures first, then the
///   deployables) instead of `map.structures` directly, so a deployable past
///   `map.structures.size()` in `solids` blocks/supports the agent exactly like a map structure.
///   The four-argument form forwards to this one with `map.structures`, so a solids-empty session
///   is byte-identical to before deployables existed. `solids` is not defaulted: `stepWorld` always
///   builds and forwards it.
/// \detail `live_owned_placed_count` is the count of `prev`'s own placed items still live on the
///   field that its arm pouch is tied to (`arm_pouch.hpp`'s `livePlacedCountForArm(deployables,
///   prev.spawn.agent_id, prev.live.arm.item, prev.spawn.arm_weapon)`: live mines for a mine arm,
///   live marker turrets for a marker arm, else 0), passed to `refillPouch` (arm_step.hpp). Default
///   0 (no effect) for a caller with no world deployables of its own (every existing call site but
///   stepWorld's).
///   `rubber_patches` is forwarded to `resolveBodyContacts`.
/// \pre `prev.spawn.suit_type` is a valid suit (not `k_count`); `now` as for the five-argument
///   form.
AgentStep step(PlayerState const& prev, AgentInput const& input, TickPoint now, GameMap const& map,
               MovementConstraint const& constraint, SolidSet solids,
               std::uint8_t live_owned_placed_count = 0,
               std::span<RubberPatch const> rubber_patches = {});

/// \brief The contact rule's velocity response of a body meeting a fixed surface (infinite mass)
///   with unit outward normal `normal` and restitution `restitution`: with
///   `w = -dot(velocity, normal)`, `velocity` unchanged when `w <= 0`, else
///   `velocity + normal * (1 + restitution) * w`.
/// \pre `normal` is a unit vector; `0 <= restitution <= 1`. Violated: undefined.
/// \detail The tangential part (velocity minus its normal part) is unchanged; the result's normal
///   part is `restitution * w` away from the surface. `|result| <= |velocity|`. A horizontal
///   normal leaves `velocity.z` unchanged. Equals the velocity `resolveBodyCollision` gives a body
///   against an infinitely heavy one. Agents use it for every surface contact
///   (resolveBodyContacts, restitution `k_impact_bounce_fraction`), rounds for every terrain and
///   structure bounce (restitution = their body's). Pure.
[[nodiscard]] Vec3<Speed> resolveContactVelocity(Vec3<Speed> const& velocity,
                                                 Vec3<double> const& normal, double restitution);

/// \brief Projects `*pos` and the horizontal part of `*vel` onto `slice`'s line, in place.
/// \detail Real 3D slope/normal effects (and the wall/ground impact resolution, whose
///   "tangential" redistribution isn't generally aligned with the slice either) can inject a small
///   sideways component every tick; left uncorrected, that accumulates into visible drift off the
///   chosen line, desyncing the 2D renderer (which only ever draws things along the ideal line)
///   from a body's actual position. step() applies this to the player every tick; any other
///   slice-confined body (e.g. a projectile in the 2D test view) needs the same treatment.
void projectOntoSlice(Slice const& slice, Vec3<Length>* pos, Vec3<Speed>* vel);

/// \brief Shield regen rate (hitpoints/second) `seconds_since_gate_opened` after the no-damage gate
///   (k_shield_regen_delay, constants.hpp) has already elapsed -- an exponential ramp.
/// \detail An exponential e^(1 + 1.5 t); integrated exactly an empty shield would refill in about
///   3.75 s; `stepShield` and `stepDeployableShield` cut each tick's gain to whole hitpoints, which
///   makes it about 3.9 s. Not `constexpr`: std::exp isn't. Exposed as its own function (not
///   inlined into step()) so the curve shape is independently testable. Grows
///   steeply enough that callers must clamp the integrated result in `double` *before* narrowing to
///   PlayerState's `int32_t shield` -- see step()'s own use of it.
double shieldRegenRateHpPerSecond(double seconds_since_gate_opened);

/// \brief Applies one damage instance of `damage` hitpoints to `state`: the shield absorbs first
///   and unreduced; what overflows loses the suit's `armor_damage_reduction`, at least 0, and
///   comes off armor (`splitArmorHit`), floored at 0. Armor never regenerates.
/// \detail Updates `last_damage` to `now` whenever `damage > 0`, also when the reduction leaves
///   nothing, which is what gates shieldRegenRateHpPerSecond's no-damage window. A no-op for
///   `damage <= 0`, with no timer reset. A no-op returning 0 -- shield, armor and `last_damage`
///   untouched -- while `state.live.vitals.spawn_hold_remaining_ns > 0` (the spawn orb is
///   invulnerable). Suicide bypasses this by writing armor directly (GameServer::killAgent). Each
///   pellet's hit, each blast and each shockwave part is one instance and pays the reduction once.
///   Shared by resolveProjectileCollisions's direct-hit damage, applyExplosionForce's splash damage
///   and the shockwave, so the shield/armor/regen-gate bookkeeping lives in exactly one place.
///   Returns the hitpoints ACTUALLY removed (shield absorbed + armor lost, after reduction and
///   clamping) -- the caller that knows the source records the DamageEvent for attribution stats.
///   0 for a non-positive, fully reduced or fully wasted hit.
std::int32_t applyDamage(PlayerState& state, std::int32_t damage, TickPoint now);

/// \brief Removes `damage` hitpoints from armor only, unreduced, for landings, crashes, and melee
///   after `reducedArmorDamage`, floored at 0; updates `last_damage` to `now` whenever
///   `damage > 0` (the same no-op-below-zero, always-touch-the-gate-above-zero rule as
///   `applyDamage`). Never touches the shield, so it can never be what blocked the hit. A no-op
///   returning 0 -- armor and `last_damage` untouched -- while
///   `state.live.vitals.spawn_hold_remaining_ns > 0`, for the same reason as `applyDamage`. Returns
///   the hitpoints actually removed. 0 for a non-positive `damage` or an already-empty armor.
std::int32_t applyArmorDamage(PlayerState& state, std::int32_t damage, TickPoint now);

/// \brief The world yaw quantum (common/angle.hpp convention: 0 = +x, increasing toward +y) of
///   `toward_origin_mm`'s horizontal (x/y) direction, or empty when its horizontal length is below
///   1 mm (a source directly overhead/underfoot); z is otherwise ignored. Pure.
[[nodiscard]] std::optional<std::uint16_t> damageYawToward(Vec3<double> const& toward_origin_mm);

/// \brief The friendly-fire rule, consulted by every damage site so a predicting client and the
///   server agree on whether a shot hurts.
/// \detail Damage between two agents on the same NUMBERED team is suppressed unless the session
///   enables friendly fire; team 0 is FFA and a hit on oneself is never friendly fire (rocket/disc
///   jumps depend on it), so both always land.
[[nodiscard]] constexpr bool damageLands(std::uint64_t source_agent, std::uint8_t source_team,
                                         PlayerState const& target, bool friendly_fire) {
    if (friendly_fire) return true;
    if (source_agent == target.spawn.agent_id) return true;
    if (source_team == 0 || target.spawn.team_id == 0) return true;
    return source_team != target.spawn.team_id;
}

/// \brief The friendly-fire rule for a target that is not an agent (a deployable): team-only, with
///   NO self-exemption -- a deployable has no "attacker == target" identity the way an agent's own
///   id gives the four-argument overload above, so the owner that placed a deployable takes full
///   damage from its own team-1 shot exactly like anyone else on that team.
/// \detail Damage between two matching NUMBERED teams is suppressed unless the session enables
///   friendly fire; team 0 on either side (MERC, `k_merc_team`, or world-owned) always lands.
[[nodiscard]] constexpr bool damageLands(std::uint8_t source_team, std::uint8_t target_team,
                                         bool friendly_fire) {
    if (friendly_fire) return true;
    if (source_team == 0 || target_team == 0) return true;
    return source_team != target_team;
}

/// \brief Resolves contact between the agents on the field, pairwise, and damages both sides of
///   every crash.
/// \pre `agents` and `damage_out` non-null; `solids` are the tick's structures and deployables.
/// \detail Pairs (i < j) in `*agents` order; no self-pairing. O(n^2) pairs; a pair whose
///   swept capsule boxes miss (aabbsMeet) is skipped before any narrow test, which changes no
///   result. Each agent's upright capsule is `suitCapsule(spawn.suit_type)` and its mass
///   `suit::describe(spawn.suit_type).mass`; `position` is the feet, the capsule centre half a body
///   up. Each agent's tick-start pose is the `position` of
///   the first element of `tick_start` with the same `agent_id`. When BOTH agents of a pair have
///   one, the pair is swept first (`sweptCapsuleCapsuleOverlap` from the tick-start to the end
///   poses): if the first contact lies strictly inside or at the end of the tick (`hit_t > 0`) and
///   the pair is closing along that contact's normal (`dot(v_a - v_b, n) < 0`), that contact
///   decides the normal and penetration and both agents are moved to their poses at `hit_t` (feet
///   interpolated linearly between the tick-start and end positions), whether or not the end
///   poses overlap -- so a fast pair whose centres cross within the tick is still resolved on the
///   side it approached from, and two agents that were apart at tick start never pass through each
///   other. Otherwise (no
///   tick-start pose for one of them, no swept contact, a contact already present at tick start,
///   or a pair that is separating) the pair falls back to the end-pose check: overlapping end
///   poses are handled normally, anything else is skipped -- so a pair that touched at tick start
///   and is separating is never snapped back.
///   Normal: the contact normal, from b's axis toward a's. When the two axes meet (the penetration
///   is the sum of the radii: the feet share x and y and the axes overlap in z), it is horizontal:
///   the horizontal direction of the slice in a clamped session, else (1, 0, 0). a goes along it, b
///   against it.
///   Push: a contacted pair is pushed apart by the penetration in up to three moves, and every move
///   stops at the world's surfaces: it is resolveBodyContacts from the agent's feet over one tick,
///   with the distance as the velocity, against `map`, `constraint` and `solids`, without rubber
///   patches; only its feet are kept, so it changes no velocity and does no damage. What a move
///   gained is how far the whole-millimetre feet got along the push, and 0 when a surface shoved
///   the agent back against it, so no move asks for more than the pair's penetration. First a moves
///   by its inverse-mass share of the penetration (the lighter body yields more), then b by all
///   that is left, when that is more than 0.5 mm, then a again by what is still left, when that is
///   more than 1 mm. So the partner of a blocked agent yields for both, neither is pushed into a
///   solid, a region wall, the ground or the ceiling, and an agent standing on another's head goes
///   up by the whole penetration. When both are blocked the overlap that is left stays for this
///   tick. The pairs are resolved once, one after the other: in a crowd a later pair can push an
///   agent back into one it was parted from by an earlier pair, and that overlap stays for this
///   tick too. For a contacted pair, w = −dot(v_a − v_b, n) from the pre-exchange velocities; then
///   the velocities are exchanged by `resolveBodyCollision` (restitution
///   `k_impact_bounce_fraction`; momentum along the normal conserved). Each side X hit by O, when
///   `damageLands(O.agent_id, O.team_id, X, friendly_fire)`, takes `applyArmorDamage(X,
///   contactArmorHitpoints(contactHitpoints(reducedMass(m_a, m_b), k_impact_bounce_fraction, w)),
///   now)` (a before b). Both bodies demand the same hitpoints, so the lighter loses the larger
///   share of its armor. Nothing below `k_contact_safe_speed`. When that removed
///   > 0 hitpoints, `DamageEvent{O.agent_id, X.agent_id, removed, X.position, X.velocity (after
///   the exchange), DamageSource::k_collision}` with `source_yaw = damageYawToward(` the vector
///   from X's capsule centre toward O's`)` is appended to `*damage_out`. The
///   physical exchange happens whether or not damage lands (friendly fire off between teammates:
///   they bounce, unhurt). Shield is never touched; a spawn-held agent takes nothing
///   (`applyArmorDamage`'s rule). A pair separating or at relative rest demands nothing.
///   Pure over its arguments.
///   Limits: a pair already touching at tick start (`hit_t == 0`) takes the end-pose path, so two
///   touching agents that gain a large closing speed in one tick (a blast) can end the tick on
///   swapped sides with non-overlapping end poses, so with no contact and unhurt. A swept contact
///   pose lies on the straight line between the tick-start and end feet, so on a convex crest it
///   can sit below terrain; a move of the push lifts the agent out, one that is not moved stays
///   until the next step(). Every element of `*agents` collides, including one at 0 armor (e.g.
///   killed by a fall this tick, before stepWorld prunes the dead): it still exchanges velocity,
///   can damage a live agent and be credited as a `DamageEvent` source. step() counts the spawn
///   hold down before this pass, so crash damage already lands on the tick the hold runs out, as
///   for melee and projectiles.
void resolveAgentCollisions(std::vector<PlayerState>* agents,
                            std::vector<PlayerState> const& tick_start, TickPoint now,
                            GameMap const& map, MovementConstraint const& constraint,
                            SolidSet solids, std::vector<DamageEvent>* damage_out,
                            bool friendly_fire);

/// \brief Resolves this tick's melee swings against every other agent, in the 3D plane the swing
///   was latched into.
/// \pre `agents` non-null; `outputs.size() == agents->size()`; every attacker's
///   `melee.swing_yaw`/`melee.swing_pitch` were already set by this tick's step().
/// \detail For each agent `a` in `*agents` (vector order) whose `outputs` entry (same index) has
///   `melee_committed`, reads `meleeOf` of the weapon in `a`'s own melee inventory slot, decodes
///   `yaw = yawFromQuantum(a.live.melee.swing_yaw)` and `pitch =
///   pitchFromQuantum(a.live.melee.swing_pitch)` (`common/angle.hpp`), and builds the swing frame
///   `kinematics/weapon_pose.hpp` also draws from: `f = aimDirFromYawPitch(yaw, pitch)` (the
///   latched aim direction) and `n = meleeSwingNormal(yaw, pitch)` (the swing plane's unit normal).
///   For every OTHER agent `t` in `*agents` (vector order, `t != a`), with `v` the displacement
///   from `a`'s capsule centre to `t`'s (a capsule's centre is its body position, the feet, raised
///   by `suitCapsule(suit_type).heightMm() / 2`), tests in order. The reach and thickness bounds
///   are compared in double-precision metres, so a target within rounding of a bound may fall on
///   either side of it (deterministic for a given build):
///   1. Reach: `|v| <= spec.range_mm + t`'s capsule radius (a full 3D distance, not merely
///      horizontal).
///   2. Arc: with `v_p = v - dot(n, v) * n` (`v` projected into the swing plane), `v_p` shorter
///      than 1 mm counts as inside the arc (directly along the swing's own normal, where the
///      in-plane direction is meaningless); otherwise `dot(f, v_p) >= spec.half_angle_cos *
///      |v_p|`.
///   3. Thickness: `|dot(n, v)| <= t`'s capsule half height + `a`'s capsule radius, where a
///      capsule's "half height" is `suitCapsule(suit_type).heightMm() / 2` -- the
///      blade is a plane sweep, `t`'s capsule a tall cylinder, so this is the only test the tilt
///      changes relative to an always-horizontal fan's vertical band.
///   At `pitch == 0`, `f` and `n` reduce to the horizontal-fan heading and world up, so every
///   pitch-0 case is a horizontal fan.
///   4. Team: `damageLands(a.agent_id, a.team_id, t, friendly_fire)` holds.
///   5. Line: `meleeLineClear(map, a, t)` (physics/melee_line.hpp); a target that fails it takes
///      nothing, as a target outside the arc.
///   Every `t` that passes all five AND still has `armor > 0` at the moment
///   it's tested (an earlier attacker's swing this same call may have already zeroed it) takes
///   `applyArmorDamage(t, reducedArmorDamage(damage, r), now)`, with `r` the
///   `armor_damage_reduction` of `t`'s suit (a demand the reduction leaves at 0 removes nothing,
///   touches no `last_damage` and appends no event, while knockback and overcharge still apply),
///   where `damage`, one instance whole, is
///   `meleeHitArmorDamage(melee weapon)` (unbound/game/damage.hpp) for an ordinary melee weapon
///   (the blade) or, when `meleeIsShock` (the shock baton, `melee_table.hpp`),
///   `shockHitpoints(t.vitals.energy, 1.0) + meleeHitArmorDamage(melee weapon)`
///   (`shock.hpp`'s direct/fraction-1.0 term on top of its own push damage) -- ignores `t`'s shield
///   either way, the melee slot's own defining rule; going through `applyArmorDamage` rather than
///   `applyDamage` also means neither an ordinary melee hit nor a shock-baton hit ever reports
///   `DamageEvent::shield_blocked`, so melee damage never triggers the world-space shield flash. A
///   `spec.shock` hit also raises `t.vitals.overcharge_remaining_ns` to at least `k_overcharge_ns`
///   (never lowers it), EVEN WHEN `damage` computes to 0 (a zero-energy target is still grounded)
///   -- the same rule the shock grenade payload follows; `t`'s own energy pool is never reduced
///   (the grenade doesn't reduce it either -- the overcharge IS the denial). Every hit -- shock or
///   not -- also takes a velocity change of `spec.hit_impulse / suit::describe(t.suit_type).mass`
///   along `f` (3D, so a downward-pitched swing knocks the target down as well as back; a heavier
///   suit moves less), and the `DamageEvent`'s velocity field carries that change. Whenever the
///   armor removal is positive (`removed > 0`), a `DamageEvent{a.agent_id, t.agent_id, removed}`
///   whose `source_yaw` is `damageYawToward(` the horizontal vector from `t` toward `a`'s
///   position`)` -- the attacker's position, not the swing's heading, so the target's ring/HUD
///   bearing points at whoever is swinging -- is appended to `*damage_out` only when `removed > 0`
///   (skipped entirely when `damage_out` is null), mirroring `resolveProjectileCollisions`'s own
///   gate -- an already-dead target gets neither the knockback, the event, nor the `last_damage`
///   touch, so a second attacker finishing off a target another attacker already zeroed this tick
///   never steals the kill's attribution. No branch ever appends a `FlagDropKind`
///   -- unlike the two grenades, neither melee weapon ever forces a carried flag out of a target's
///   arm. An agent is never tested against itself. Pure over its arguments; deterministic order
///   (attackers, then targets, both in vector order). Several attackers hitting the same `t` in
///   one call resolve one after another in attacker order: their armor removals and knockback
///   velocity changes add up, each appends its own `DamageEvent`, so the last event for `t` (the
///   one the death sweep attributes the kill to) is the last attacker's in vector order whose hit
///   removed armor. An attacker whose melee-slot weapon
///   `holdsToDeploy` is skipped (the speed lance's hits are `resolveSpeedLanceHits`'; the buckler
///   deals none).
/// \todo ISSUE 26-09-20-10 A downward melee hit pushes a grounded target into the floor
void resolveMeleeHits(GameMap const& map, std::vector<PlayerState>* agents,
                      std::span<AgentStepOutput const> outputs, TickPoint now,
                      std::vector<DamageEvent>* damage_out, bool friendly_fire);

/// \brief The arm's next (charge, cooldown, launch) triple, returned by stepArm.
struct ArmTick {
    NanosecondI64 charge;
    NanosecondI64 cooldown;
    bool launch;
};

/// \brief The next (charge, cooldown, launch) triple for the arm's spin-up / release timing, pure.
/// \pre `dt > 0`; `charge >= 0`; `cooldown >= 0`.
/// \detail `cooldown` decays by `dt`, floored at 0. Commit: `charge == 0 && held &&
///   !release_locked && ` the decayed cooldown `== 0 && arm.items_ready > 0` commits the charge to
///   `dt` -- a press during cooldown, with an empty pouch, or while `release_locked` is true is
///   ignored, not queued, and leaves the charge at 0. Advance: if `charge` is already positive
///   (a charge was committed on an earlier tick), it advances by `dt` regardless of `held` -- a
///   committed charge keeps counting whether or not the key is still down. Launch: whichever of
///   those produced the new charge, if it is POSITIVE (a charge was genuinely committed by a held
///   tick at some point -- never true for an item that is never held at all, e.g.
///   `ArmItem::k_weapon`, whose caller-supplied `held` is permanently false) and has reached
///   `spinup` and `held` is now false AND `!release_locked`, the arm launches: `launch` is true,
///   the returned charge is reset to 0, and the returned cooldown is `reload` (overriding the
///   decayed value from step one). The positive-charge
///   requirement is what makes a ZERO `spinup` (e.g. `armSpinupNs(k_weapon)`) still
///   need a genuine held-then-released edge to launch -- `0 >= 0` alone would otherwise launch
///   every tick `held` is false, with no press at all. Holding past `spinup` delays the launch
///   until release; a `release_locked` release (e.g. a melee swing still out) also withholds the
///   launch, same as holding; a tap shorter than `spinup` still launches, on whichever tick the
///   charge reaches `spinup`; for `spinup == 0` that tick is the very next one after release.
[[nodiscard]] ArmTick stepArm(NanosecondI64 charge, NanosecondI64 cooldown, bool held,
                              bool release_locked, std::uint8_t items_ready, NanosecondI64 spinup,
                              NanosecondI64 reload, NanosecondI64 dt);

/// \brief One slot's next (rounds, reload_remaining, can_fire) triple, returned by stepMagazine.
struct MagazineTick {
    std::uint8_t rounds;
    NanosecondI64 reload_remaining;
    bool can_fire;
};

/// \brief One slot's magazine tick: the decayed reload timer (rate 1.0 when
///   `equipped`, 0.5 otherwise), the refilled rounds when it reaches 0, and a fresh
///   `magazineReload(spec.type)` when a reload starts: `rounds == 0`, or `!equipped && rounds <
///   magazineRounds(spec.type)`, or `equipped && reload_pressed && rounds <
///   magazineRounds(spec.type)` -- only while no reload is running. `can_fire` is `rounds > 0 &&
///   reload_remaining == 0` AFTER those updates. A row with `magazineRounds(spec.type) == 0`
///   returns `{0, 0 * ns, true}` regardless of the other inputs.
/// \detail `swapped_in` (the slot became the equipped one this tick): a reload still running
///   after this tick's decay is CANCELLED when rounds are left (`rounds > 0`): the timer drops
///   to 0, the rounds stay as they are, and `can_fire` is true unless the start rules above then
///   start a fresh reload (`reload_pressed` on this same tick with a partial magazine does). An
///   empty magazine (`rounds == 0`) keeps reloading, now at the equipped rate. A reload that
///   reaches 0 on the swap-in tick itself completes and refills as usual. `swapped_in` with no
///   reload running changes nothing.
/// \pre `dt > 0`; `reload_remaining >= 0`; `rounds <= magazineRounds(spec.type)`;
///   `swapped_in` implies `equipped`.
[[nodiscard]] MagazineTick stepMagazine(weapon::WeaponDescription const& spec, std::uint8_t rounds,
                                        NanosecondI64 reload_remaining, bool equipped,
                                        bool swapped_in, bool reload_pressed, NanosecondI64 dt);

}  // namespace unbound
