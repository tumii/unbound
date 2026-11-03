#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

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

/// \brief The large-carrier laser latch (`AgentLook::large_laser_off`) step() gives the agent
///   `prev` whose current slot after this tick's switch is `current_slot` and whose controls carry
///   `laser_held`.
/// \pre `current_slot < k_inventory_slot_count`; `prev.spawn.suit_type` valid.
/// \detail A press is `laser_held && !prev.live.look.laser_on` (the laser key down this tick, up
///   the tick before). On a press while `carrierClass(prev.spawn.suit_type,
///   prev.spawn.loadout.weapons, current_slot)` is `k_large` the result is
///   `!prev.live.look.large_laser_off`; in every other case (no press, key held on, key released,
///   or a press on any other carrier, the arm or the melee slot) it is
///   `prev.live.look.large_laser_off` unchanged. So the latch survives slot switches; a freshly
///   spawned state starts it false. A held body steps with `heldInput`, which keeps `laser_held`,
///   so a press during a spawn hold toggles too. Pure.
[[nodiscard]] bool nextLargeLaserOff(PlayerState const& prev, std::uint8_t current_slot,
                                     bool laser_held);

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
///   the (unchanged) start-of-tick feet. step() never sets `shield_blocked` or `damage_yaw`;
///   stepWorld fills those from this tick's damage.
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
/// \todo ISSUE 26-10-29-20 step() contract: ego-frame axes, slice left/right sign, stored-normal
/// rounding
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
///   performed swing's, and every dash and jump impulse is applied at `now`, in performed order;
///   each dash adds `dashImpulse(suit, up)` along its `dash_dir`: the unit vector of (the
///   horizontal walk direction its move_x/move_f give through the heading/slice rule, its
///   thrust_z), projected onto the ground plane and renormalised when grounded, with `up` the z
///   component of that final unit vector (after the projection). Late actions are ordered by tick
///   only within one kind (or the arm's commit/release sequence): across kinds step()'s evaluation
///   order rules, so a late fire at T1 and a late reload at T2 > T1 are judged reload first, a late
///   cast and a later late cut cut first. Every refused action lands in `AgentStepOutput::rejected`
///   with `k_gate_closed` and has no effect. A list of only in-time actions behaves exactly as the
///   decide path that recorded it. Pure function: the same (prev, input, now, map, constraint)
///   always produces the same output state. `now` is the one clock step() reads: the shield regen
///   gate below measures `now - 1 tick` against `prev.live.vitals.last_damage` (and, for a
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
///   the original line: through the origin, along x. UNCLAMPED (free heading) instead drives
///   movement from the input's quantized view_yaw and skips the slice projection -- see step()'s
///   body. Jetting is a hard on/off gate, not a proportional one: every jetting branch gets full
///   thrust or none. A directed jet (a walk direction or a `thrust_z` held) accelerates by the unit
///   vector of (walk direction, `thrust_z`) times `thrustAccel(prev.spawn.suit_type)`
///   (kinematics/suit.hpp) times the ground-effect gain (kinematics/jet_ground_effect.hpp); a hover
///   (no walk direction, `thrust_z` 0) instead cancels gravity exactly. Every jetting tick drains
///   `k_energy_drain_per_second` per second (a milli-energy remainder carries sub-unit drain across
///   ticks). The gate itself is an INITIATE/CONTINUE split, not a bare `energy > 0`: a burn already
///   running (`prev.live.body.jetting`, state.hpp) only needs `energy > 0` to continue, down to
///   exactly 0; a fresh press (`!prev.live.body.jetting`) instead needs at least
///   `k_energy_drain_per_second * (k_jet_initiate_ms / 1000)` banked -- enough for
///   `k_jet_initiate_ms` (kinematics/tuning.hpp) of full-rate drain, so the spin-up feels the same
///   length across armors. Without the split, a held jet at an empty pool would re-fire at full
///   thrust the instant one regen tick nudged the pool back above 0, delivering full thrust at a
///   partial duty cycle indefinitely instead of the intended one tank's worth of burn. Jump
///   (`grounded`, `grounded` as in the ski field's step 3 below, whether or not the body is jetting
///   this tick) commits on
///   `input.jump_pressed` AND `prev.live.body.jump_cooldown_remaining` (decayed by this tick's `dt`
///   first) at or below 0 -- a press while the cooldown is still running is silently ignored, not
///   queued, the same shape as the melee gate below. A jump and a jet on the same tick both apply:
///   the jet's thrust acceleration, then the jump impulse. A commit adds
///   `jumpImpulse(prev.spawn.suit_type, new_v, normal0, walk_direction)` (movement.hpp; `normal0`
///   the ski surface's `s0.normal` while `effective_skiing`, else the bearing ground's or walkable
///   structure top's normal, +z without one; on a tick whose `lock` (step 4 below) holds,
///   `walk_direction` loses any component into the face's horizontal normal, so it stays
///   horizontal and a jump off a lock with the key toward the face held pushes off
///   perpendicular only; on such a tick the velocity's component into the face, along `-normal0`,
///   is dropped before the impulse is added, so the jump always leaves the face) to this tick's
///   velocity and resets the cooldown to
///   `k_jump_min_interval` (kinematics/suit.hpp); every other tick it only decays toward 0
///   (including airborne or held). The cooldown closes the ski+direction+jump-spam speed exploit
///   the directional top-up alone leaves open -- see physics_world.cpp's own jump-impulse comment
///   and suit.hpp's `k_jump_min_interval`. Melee commits on `input.melee_pressed` OR
///   (`input.fire_pressed` AND the melee slot is equipped, i.e. this tick's resolved `current_slot
///   == InventorySlot::k_melee`) while the previous swing's own cooldown
///   (`prev.live.melee.cooldown_remaining`, decayed by this tick's `dt` first) is at or below 0 AND
///   `prev.live.vitals.energy >= meleeOf(...).energy_cost` (0 for the blade, always true there; the
///   shock lance carries a real cost) -- a press while still on cooldown, or without enough energy
///   banked, is silently ignored, not queued. The gate itself reads `prev.live.vitals.energy`, the
///   START-of-tick pool, never this same tick's own regenerated/drained value; a commit that clears
///   it instead pays `energy_cost` out of `new_energy` AFTER this tick's own regen/drain and its
///   own `std::clamp(..., 0, suit::describe(prev.spawn.suit_type).energy)` have already run
///   (re-clamped the same way), whether or not the swing goes on to hit anything (0 for the blade,
///   a no-op either way). Unlike the arm (`isOvercharged(prev)` below), an overcharged agent can
///   still commit a melee swing and pay its cost -- overcharge suspends energy regen and freezes
///   the arm only, never the melee gate. A fire of a weapon with `weapon::fireEnergyCost > 0` (the
///   boom blaster) follows the same energy rule: the in-time fire needs the START-of-tick energy
///   (less what late authored actions of this tick already spent) `>=` the cost
///   (`FireGateInputs::energy_covers`), a late authored fire needs the same of its own, and each
///   fire that goes out pays the cost once (not per pellet) out of `new_energy` after this tick's
///   regen/drain, re-clamped to `[0, pool]`; overcharge does not block it. Every call decays
///   `melee.cooldown_remaining` by `k_physics_tick_ns` (floored at 0). A commit resets
///   `melee.swing_remaining_ns` to `meleeOf(...).swing` and `melee.cooldown_remaining` to
///   `meleeCooldown(...)` (melee_table.hpp) and
///   LATCHES `melee.swing_yaw`/`melee.swing_pitch` from this same tick's
///   `input.view_yaw`/`input.view_pitch`; on every other tick both fields carry `prev`'s own values
///   forward unchanged, so the swing (and the tilted plane `resolveMeleeHits` tests it against)
///   holds at whatever facing/pitch was looked at the instant it was committed until the next
///   commit, however far the ego's live view moves in between.
///   A melee weapon with `holdsToDeploy` (game/speed_lance.hpp: the speed lance) is held out
///   instead of swung. Its commit follows every rule above (gate, presses, authored actions,
///   cooldown reset, latched angles, energy, `melee_committed`, the `k_melee_swing` action) but
///   starts no swing: `melee.swing_remaining_ns` stays 0. `melee.deployed` is true on a commit
///   tick, and on every later tick on which `prev.live.melee.deployed` holds and so does the
///   deploy level `input.controls.melee_held || (input.controls.fire_held &&` this tick's resolved
///   `current_slot == InventorySlot::k_melee)`; it is false otherwise and always false for a
///   swung melee weapon. A spawn-held body (stepped with `heldInput`) never commits and is never
///   deployed. While `melee.deployed` is true, including the commit tick, the hand weapon's fire
///   rule and the arm's launch are locked exactly as during a swing. A landing hit retracts it
///   (`resolveSpeedLanceHits`). A held key never re-deploys by itself: the next deploy needs a new
///   press after the cooldown. Shield regen
///   (shieldRegenRateHpPerSecond) gates on `prev.live.vitals.last_damage`: a never-damaged agent
///   below max shield has its regen gate open since tick 0 and regenerates from tick 0, exactly
///   like a never-damaged DeployableState (stepDeployableShield, deployable_step.hpp) -- it is not
///   treated as "damaged exactly k_shield_regen_delay ago, forever", which would freeze the ramp's
///   elapsed-time input at 0 and stall the shield at whatever value it started at. A body with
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
///   step. With `prev.live.arm.item == k_grapple` and `prev.live.grapple.phase` `k_flying` or
///   `k_attached` (`grappleCutGate`), a tick with `input.throw_held` CUTS the rope instead of
///   charging the arm, in flight as well as attached: the grapple clears to `phase k_idle`,
///   `target k_none`, `target_id`, `attach_length_mm`, `hook_velocity`, `remaining_ns` and
///   `pivot_count` zero and `pivots = {}` (`anchor` kept), the arm's charge is 0 and its cooldown
///   is `max(c, weapon::describe(k_grapple).cooldown - cut_lag)`, where c is the arm cooldown
///   after this tick's own `stepArm` decay (the decay comes first, the floor after it) and
///   `cut_lag` is 0 for a held-key or in-time cut and `now - action.tick` for a late authored
///   cut; `arm.items_ready` is untouched. Otherwise the
///   grapple carries over from `prev`, with `remaining_ns` decayed by the tick (floored at 0) in
///   `k_flying` and `k_retracting`; a `k_retracting` grapple whose `remaining_ns` reaches 0 becomes
///   `k_idle` (its fields cleared as for a cut, `anchor` kept). Every inventory slot's
///   magazine
///   (`AgentLive::slots.magazine_rounds`/`magazine_reload_remaining`) advances via `stepMagazine`
///   from `prev`'s own values BEFORE the fire decision, which additionally requires the equipped
///   slot's `can_fire`; a fire that spends the last round starts that slot's reload only on the
///   FOLLOWING tick, never the one that just fired. The magazine tick receives `swapped_in = (slot
///   == new_current_slot && slot != prev.live.slots.current)`. While `prev.live.arm.item ==
///   ArmItem::k_flag`, `flagCarryVelocityCorrection` (kinematics/flag.hpp) is added to the new
///   velocity right after the dash impulse, before position integration -- passed `prev`'s own
///   velocity and this tick's own `dv_non_gravity`, which is the full `new_v - prev_v` minus `(1 -
///   b) * k_gravity * k_physics_tick` of gravity's own contribution, where `b` is the bearing share
///   of step 6 below (1 on a walking surface, the layer fade while skiing, 0 airborne or jetting)
///   and `b` counts as 1 under a hover (gravity cancelled outright). So jetting with a direction
///   held (the first ticks of a jet-off the ground) still gets the full `g * k_physics_tick`
///   subtracted although `grounded` reads true. Every overcharge gate below reads
///   `isOvercharged(prev)`, so a tick is wholly overcharged or not -- an agent overcharged at the
///   START of this tick regenerates no energy this tick (the regen line is skipped, jet/ski-lock
///   drain unaffected) and its arm is inert for the whole tick: `arm_held` is forced false (no
///   fresh charge commits), any charge already in progress is fed a charge of 0 into stepArm
///   instead of `prev.live.arm.charge_ns` (cancelled outright, not paused -- it never resumes once
///   overcharge ends, a genuinely fresh charge must be committed), a flying or attached grapple is
///   cut unconditionally (as `grapple_cut` already does for an explicit `throw_held` press), an
///   arm-slot (`InventorySlot::k_arm`) weapon fire is refused like an empty-cooldown press
///   (cooldown untouched, no `FireEvent`), and `AgentStepOutput::throw_released` is forced false
///   even on the one tick a PRE-overcharge commit would otherwise have released its throw; on that
///   tick (armThrowRefunded(prev, this tick's arm cooldown)) the cancelled throw is refunded:
///   `arm.items_ready` = min(this tick's count + 1, armCapacity(suit, item)) and
///   `arm.cooldown_remaining` = 0, so no projectile, deployable or flag throw spawns, the item is
///   back in the pouch and the arm can commit a fresh charge as soon as overcharge ends. A
///   cancelled grapple cast or flag throw is never refunded. Flag
///   grab/return/capture (physics/flag_step.hpp's `resolveFlagTouches`) and the forced drop of a
///   carried flag (`dropFlagsOfOverchargedCarriers`) are not gated here: stepWorld runs them after
///   every agent's step() and reads `isOvercharged` on that post-step state, so they act from the
///   very tick an agent becomes overcharged, one tick sooner than these prev-based gates. A
///   triggered dash (`dash_triggered`, from `input.dash_pressed`, a held direction and
///   `prev.live.vitals.energy >= suit::describe(prev.spawn.suit_type).dash_energy_cost`) deducts
///   exactly that `dash_energy_cost` from this tick's energy. The dash tick itself still
///   regenerates exactly as any tick whose `prev` is not overcharged would, because the regen gate
///   reads `prev`; the regen pause starts on the next tick. It sets this tick's own
///   `out.vitals.overcharge_remaining_ns` to the larger of the decayed remaining time and
///   `dashOverchargeNs(prev.spawn.suit_type)` -- a dash never shortens a longer overcharge already
///   running. Landings: every agent surface contact this tick (the map-edge walls, a structure,
///   deployable or region-boundary face, the pinch clip, the ceiling and the ground) resolves with
///   `resolveLandingWallVelocity` (a wall: `|normal.z| < k_structure_wall_max_normal_z`, and the
///   map edge and the pinch clip) or `resolveLandingVelocity` (everything else). It adds
///   `|before|^2 - |after|^2` (the wall variant: horizontal parts) to a tick sum `E`, and
///   `AgentStepOutput::impact_hitpoints =
///   landingHitpoints(suit::describe(prev.spawn.suit_type).armor, E)` (physics/impact_damage.hpp).
///   The result is 0 on a tick with no contact and on every held (spawn-hold) tick. Nothing else
///   (the ski field's layer spring, edge or lock assist, friction, drag) contributes. Surface
///   landings thereby do not use the blunt constant; crashes between agents keep `crashImpulse`/
///   `impactHitpoints`. step() never touches armor itself: stepWorld applies the demand. Weapon
///   switch gate: any slot switch performed on this tick (local `select_slot`, in-time or late
///   authored `k_slot_switch`, also a switch away and back within the tick that leaves the slot
///   unchanged) raises the resulting slot's cooldown as documented on
///   `AgentSlots::cooldown_remaining`. With the equipped slot recovering one tick per tick, a
///   switch stamped at tick T admits no local or in-time authored fire of that slot before the
///   first tick at or after `T + slotSwitchDuration(suit, weapons, new slot)` (the short side-arm
///   duration for the side-arm carrier's slot, `k_robot_arm_draw_duration` for the occupied arm
///   slot and the large carrier's slot, the suit's `slot_switch_duration` otherwise), and does not
///   block from that tick on. A melee swing (E, or fire with the melee slot equipped) and arm
///   throws are not delayed by a switch. No switch (e.g. right after spawn) means no delay. Late
///   authored `k_fire` actions are admitted without the cooldown check, so they are not
///   switch-gated either. Spin-up: with `S = weaponSpinup(w)` of the weapon `w` in the slot current
///   after this tick's switch, `out.slots.spin_ns` follows the rule on
///   `AgentSlots::spin_ns` (0 when `S == 0`; from 0 on a tick whose `current` changed, else
///   from `prev.live.slots.spin_ns`; `+tick` capped at `S` while `input.controls.fire_held` and the
///   body is not spawn-held, `-tick` floored at 0 otherwise). The fire gate's `spun_up` is
///   `out.slots.spin_ns >= S`, so a local fire and an in-time authored `k_fire` of a spin-up weapon
///   are refused until the tick its spin reaches `S`; from rest with fire held the first round
///   leaves on the `S / k_physics_tick_ns`-th held tick. Late authored `k_fire` actions are not
///   spin-gated (as they are not cooldown-gated). Wrist laser: after `look.laser_on` and
///   `look.large_laser_off` are set, `out.look.laser_warmup_ns = nextLaserWarmup(out, now,
///   k_physics_tick_ns)` with `out`'s warm-up still `prev.live.look.laser_warmup_ns`
///   (kinematics/wrist_laser.hpp): it grows by the tick, capped at `k_laser_warmup_ns`, on every
///   tick `laserWanted(out, now)` holds and is 0 on any other, so `laserShown` is first true on the
///   10th consecutive wanted tick. Ski field and movement, with `up = skiUp(prev)`, `n =
///   s0.normal`, `D` = "a direction key held" (this tick's walk direction from move_x/move_f
///   through the heading/slice rule is nonzero) and `tick` = k_physics_tick:
///   1. Surface: while `controls.ski_held`, `s0 = skiSurface(map, solids, prev feet,
///      suitCapsule(prev.spawn.suit_type), up)`; without ski held there is no surface.
///   2. Engaged: `effective_skiing = s0.found && !(D && |v_t| < k_ski_min_speed && !lock_wanted)`
///      with `v_t` = prev velocity minus its `n` component and `lock_wanted = !clamped &&
///      attach && s0.found && isSkiLockFace(n, up)`, where `attach` is `controls.attach_held`
///      or, on a tick whose `prev` is `ski_locked`, `intents.jump_pressed` (a jump from a lock
///      jumps off the face even when the attach control was already released for it). Below the
///      speed gate, ski plus a direction runs on the legs (the ground mode below).
///   3. Grounded (tick start): the terrain/walk-support test (feet within k_ground_epsilon_mm of
///      the bearing ground, or a walkable structure top in contact, `classifyFaceSupport`) or
///      `effective_skiing && s0.distance <= k_ski_layer + k_ski_layer_ramp`. The jump gate and
///      the dash's ground-plane projection read it; while `effective_skiing` their normal is `n`.
///   4. Lock: `lock = lock_wanted && effective_skiing`. Clamped sessions never lock.
///      `lock_wanted` additionally needs room for the leaned board when the lock would form:
///      `prev.live.body.ski_locked`, or `s0.kind == k_terrain`, or `skiLockBoardClearance(map, prev
///      feet, n, capsule radius) >= 0` (the feet at least `skiLockMinHeight` above the layer-0
///      terrain under the board's outer, low edge). A terrain lock
///      face is exempt: it is itself the ground the board rides, so a terrain half pipe is not
///      affected. A lock that already holds is not re-tested; step 11b keeps it above that
///      height instead. With no side key steering it, a lock holds its height once upward
///      momentum is spent and while the assist of step 9 is funded. A climbing lock ends at a
///      half pipe's rim, or in a bore that runs on past its equator before the face itself
///      overhangs (step 12), and the body goes on with its momentum.
///      On the tick a lock ends at either
///      edge of the lock band, this step takes no more speed than one tick of `skiEdgeCap` at
///      that speed plus one tick of gravity, air drag and contact resolution (step 11) aside.
///   5. Heading `h` (only while `effective_skiing`; otherwise `h = prev.live.body.ski_heading`):
///      - Clamped: `h` = `slice.direction` signed by the held left/right key, else by the sign of
///        `v_t` along it while `|v_t| > k_zero_velocity_threshold`, else by the sign of
///        `prev.live.body.ski_heading` along it (+ when that is 0), projected onto the plane
///        perpendicular to `n` and normalized; no rate limit. A command applies while `D`.
///      - Unclamped: when `lock`, with `level = skiLockLine(n, up, view_forward, base,
///        controls.move_back)`, `steer = skiLockSteer(n, side)` and `side` the world direction of
///        the held side keys (zero with none or both), the command is `skiLockSteeredLine(level,
///        n, up, steer, prev velocity)`, so the key toward the face climbs and the key away
///        descends while the lock holds. Otherwise the walk direction projected onto the plane
///        perpendicular to `n` and normalized when that projection is nonzero, else none. `base`
///        is the direction of `v_t` when `|v_t| > k_zero_velocity_threshold` and either
///        `!prev.live.body.skiing` (the first engaged tick) or there is no command; otherwise
///        `prev.live.body.ski_heading` projected onto the plane and normalized (zero when that
///        projection is zero). With a command, `h = stepSkiHeading(base, command, n)`, or `h =
///        command` when `base` is zero, or when `lock`, `prev.live.body.ski_locked` and
///        `dot(base, level) < 0` (a reversed lock line applies in one tick: the edge and the
///        assist do not read its sign, so the body never swings through the face's vertical).
///        Without a command, `h = base`. `view_forward` is the horizontal unit vector of
///        `controls.view_yaw`. With the side key released `h` returns to the level line only to
///        within what the stored heading's grid (`1 / k_attach_normal_scale` per component, step
///        12) can resolve: `stepSkiHeading`'s shrinking last turns round away, not exactly level.
///      A command "applies" only when `h` ends up nonzero.
///   6. Accelerations: gravity, minus `b` times its `n` component, with the bearing share `b =
///      clamp((k_ski_layer + k_ski_layer_ramp - s0.distance) / k_ski_layer_ramp, 0, 1)` while
///      `effective_skiing && !jetting` (the layer bears all of it at or below `k_ski_layer`,
///      fading linearly to none at `k_ski_layer + k_ski_layer_ramp`), `b = 0` while jetting; plus
///      `n *
///      skiLayerAccel(s0.distance, dot(prev velocity, n))` while `effective_skiing`; plus
///      `skiOmnidirectionalAccel(suit, prev velocity, n)` while `effective_skiing` with no applied
///      command; plus `airDragAccel(suit::airDrag(row), prev velocity)` and the jet thrust
///      above. Not jetting, grounded and not `effective_skiing` (walking, or ski + direction
///      below the speed gate): `b = 1` (gravity minus its normal component on the bearing
///      surface), `groundModeAccel(suit, v, normal, walk direction, ski_held)` and
///      `walkDriveAccel(...)`. Leg drive is never applied while `effective_skiing`.
///   7. Integration: `new_v = prev velocity + accel * tick`.
///   8. Edge: with an applied command, `new_v = applySkiEdge(new_v, n, h, up, one_sided)` with
///      `one_sided = lock && steer >= 0` (`steer` from step 5, 0 when not locked): a level or
///      climbing lock never removes upward speed, a descending one follows its line.
///   9. Lock assist: when `lock`, a command applied and not jetting, `new_v =
///      skiLockAssist(new_v, n, h, up, thrustAccel(suit), funded).velocity` with `funded =
///      min(1, prev.live.vitals.energy / (k_energy_drain_per_second * tick))`. The assist is
///      "wanted" on that tick when the same call with `funded = 1` would add speed whose cost
///      (step 13's milli-energy rule) is nonzero -- whether or not the pool funds it. A tick on
///      which the assist is wanted regenerates no energy, like a jetting tick, so an empty pool
///      stays empty and the skier slides down; when the edge alone holds the body (cap at or above
///      the drift) the assist is not wanted and regen runs.
///   10. Jump and dash as stated above (a jump while skiing pushes along `n`).
///   11. Contacts: the map edges, region boundaries, structures, the pinch and the interval clamps
///      as stated elsewhere here; a structure or region contact whose normal has `|n.z| <
///      k_structure_wall_max_normal_z` resolves with resolveLandingWallVelocity, any other with
///      resolveLandingVelocity. A body whose footprint already touches a region boundary at tick
///      start (the boundary sweep's `travel == 0`) moves its lateral displacement in equal pieces
///      no longer than half its capsule radius, each followed by the push-outs of every region
///      boundary the footprint then touches (positions only), so it slides along a curved boundary
///      instead of ending the tick embedded in it.
///   11b. Lock line (while `lock` on a face that is not terrain, `s0.kind != k_terrain`): with `c
///      = skiLockBoardClearance(map, new feet, n, capsule radius)`, where `n` is this tick's
///      tick-start lock normal (`s0.normal`, not the stored `ski_normal`), when `c < 0` the feet
///      are raised by `-c` along world z and a downward velocity z component is zeroed, so where
///      the ground under the face rises the lock line moves up and, measured against that `n`,
///      the body never ends the step below `skiLockMinHeight` over it. Runs after step 11's
///      contacts. A terrain lock face is exempt (as in step 4).
///   12. End of tick, with `s1 = skiSurface(...)` at the end feet while `ski_held`:
///      `out.body.skiing = effective_skiing && s1.found`; `ski_normal` = `s1.normal` quantized
///      (k_attach_normal_scale) while `skiing`, else zero; `ski_locked = lock && no jump this
///      tick && s1.found && isSkiLockFace(s1.normal, up) && controls.attach_held`; `ski_heading`
///      = `h` quantized; the sample's `ski_axis` = `h` quantized while `skiing` and a command
///      applied, else zero; the sample's `structure_supported` = a walkable structure top in
///      contact at the end feet (`classifyFaceSupport`); `grounded` = feet within
///      k_ground_epsilon_mm of the end-of-tick bearing ground, or that structure contact, or
///      `skiing && s1.distance <= k_ski_layer + k_ski_layer_ramp`. In a structure bore that runs on
///      past its equator, `s1` reads one contact per solid, at the capsule end furthest from the
///      axis: once the capsule's mid-height passes the axis height that is the upper end, its
///      normal fails the overhang rule, and nothing counts, so `ski_locked` ends at a last normal
///      with `dot(n, up)` of about `(height - 2 * radius) / 2 / (bore radius - radius -
///      k_ski_layer)`. A half pipe has no bore above its rim, so its lock ends at the rim.
///      `attach_work_mm_s` = on a tick that ends `ski_locked`, round(|edge hold's velocity change|
///      + |layer acceleration| x tick while effectively skiing + sqrt(max(0, speed squared removed
///      by this tick's wall and impact resolution))) in mm/s, saturated at 65535 (the lock assist
///      excluded); 0 otherwise, and 0 on a held step. Never read by step().
///   13. Energy: on a tick that is not jetting, the lock assist's added speed `a` drains
///      `k_energy_drain_per_second * tick * a / (thrustAccel(suit) * tick)` through the milli
///      accumulator `ski_lock_drain_millis` (the tick's cost in milli-energy is that amount times
///      1000, rounded to the nearest integer; whole units leave the pool, the remainder carries).
///      Regen (`energy_regen_per_second * tick`) applies only on a tick that is not jetting, not
///      overcharged and on which the lock assist is not wanted (step 9): the unfunded speed the
///      assist would add costs 0 milli-energy by that rule.
///   14. Presentation flags (of the sample, `AgentStep::presentation`): `ski_preparing` =
///   `ski_held` this tick, `skiing` false at the end of
///      it, and `skiSurfaceWithin(map, solids, end feet, capsule, skiUp(state),
///      k_ski_prepare_range)` found a surface whose outward normal the end-of-tick velocity points
///      against (`dot(velocity, normal) < 0`, strictly); false on every other tick (ski not held,
///      skiing, nothing within range, moving along or away from the surface).
///      `ski_lock_assisting` = the lock assist of step 9 added speed (`a > 0`); false whenever the
///      assist did not run (not locked at tick start, no command applied, or jetting) and when it
///      ran with nothing to add (no downward drift, or a funded share of 0). It follows the
///      tick-start lock (step 4), so it can be true on the tick a jump or the end of the face
///      clears `ski_locked` (step 12). Neither is read by the sim.
///   Play area: the body centre is confined to effectivePlayBounds(map) after integration. A
///   rectangle clamps each axis and gives a crossed face the resolveLandingWallVelocity response
///   along that face's inward axis normal. A circle confines the body centre to the disc: a body
///   crossing it is placed on the circle along its ray from the centre (clampToBounds) and its
///   velocity gets the same wall response, once, along the inward radial normal at the clamped
///   point. A clamped (slice) session whose line crosses the play area (boundsLineCrossings returns
///   both ends) instead clamps the body's along-line coordinate into [s_enter, s_exit], places it
///   on the line at the chord end it crossed, and gives the wall response once along the line's own
///   horizontal direction pointing inward (+direction at s_enter, -direction at s_exit), for
///   rectangles and circles alike. That chord-end response takes the body's full along-line speed
///   as head-on wall impact (impact energy and damage included), even where the line meets the
///   wall obliquely. Vertical velocity is never touched. The stored position is rounded to whole
///   mm; on a circle the rounding never carries the body out: when the rounded point fails
///   boundsContain while the unrounded one lies within k_play_area_rounding_band_mm (1 mm) of
///   the circle, the stored x/y become clampToBoundsWholeMm of the unrounded point instead, so a
///   body the play-area clamp confined ends the tick inside the circle exactly, at whole mm. A
///   rectangle ends inside up to rounding of its own bounds (exactly inside for whole-mm
///   bounds). A structure push-out resolved after the clamp in the same tick is not re-clamped:
///   the body can end that tick outside the play area by that push-out's horizontal correction
///   (on a circle, the whole-mm settle above still pulls in any overshoot within 1 mm). No bound
///   on that correction is part of this contract: a single contact pushes along its normal by
///   its penetration (the capsule radius minus the gap, or the capsule radius plus the depth when
///   the capsule axis is already inside the solid), and several contacts in one tick add up.
///   A slice through a point inside the play area always crosses it, with that point on the
///   chord. A caller-supplied clamped line that misses the play area entirely first gets the
///   free-heading clamp above, but the end-of-tick slice projection then wins: the body ends on
///   the line, outside the play area (a slice at y = 30 m over a 20 m circle leaves it at
///   y = 30000 mm), so containment is NOT guaranteed for such a line.
/// \todo ISSUE 26-08-03-02 Capsule and projectile map-collision backstop and ordering
/// \todo ISSUE 26-10-25-03 Attach hum stays silent when the heading turns against the run
AgentStep step(PlayerState const& prev, AgentInput const& input, TickPoint now, GameMap const& map,
               MovementConstraint const& constraint = MovementConstraint{});

/// \brief Same as the four-argument step, but resolves every structure push-out/support query
///   against `solids` (physics/deployable_step.hpp's worldSolids) instead of `map.structures`
///   directly, so a deployable past `map.structures.size()` in `solids` blocks/supports the agent
///   exactly like a map structure. The four-argument form forwards to this one with
///   `map.structures`, so a solids-empty session is byte-identical to before deployables existed.
///   `solids` is not defaulted: `stepWorld` always builds and forwards it.
/// \detail `live_owned_placed_count` is the count of `prev`'s own placed items
///   still live on the field that its arm pouch is tied to (`deployable.hpp`'s
///   `livePlacedCountForArm(deployables, prev.spawn.agent_id, prev.live.arm.item,
///   prev.spawn.arm_weapon)`: live mines for a mine arm, live marker turrets for a marker arm, else
///   0). While the pouch is tied to placed items (`armCarriesMines(prev.live.arm.item,
///   prev.spawn.arm_weapon)` or `prev.live.arm.item == k_marker_turret`), the arm-pouch refill
///   treats the carry capacity `armCapacity(prev.spawn.suit_type, prev.live.arm.item)` as reduced
///   by this many slots (floored at 0), so a placed item still on the field counts against the
///   pouch exactly like an unspent slot -- ignored for every other arm item. Default 0 (no effect)
///   for a caller with no world deployables of its own (every existing call site but stepWorld's).
///   `rubber_patches`: every surface contact of this tick (map edge, region wall, structure or
///   deployable face, floor, ceiling) for which `touchesRubberPatch(rubber_patches, now, capsule
///   axis at the resolved pose, capsule radius, n)` (physics/rubber_patch.hpp) holds and
///   `rubberBounce(velocity, n)` has a value takes that reflection instead of the ordinary
///   resolution and removes no speed, so it adds nothing to `AgentStepOutput::impact_hitpoints`.
///   The capsule axis runs from `capsule radius` to `capsule height - capsule radius` above the
///   feet position the contact resolved the body to. Every other contact resolves as before. An
///   empty span (the default) gives exactly the result without patches.
/// \pre `prev.spawn.suit_type` is a valid suit (not `k_count`); `now` as for the five-argument
///   form.
/// \todo ISSUE 26-09-02-02 Jet gravity gating: record it once, document it, test it
AgentStep step(PlayerState const& prev, AgentInput const& input, TickPoint now, GameMap const& map,
               MovementConstraint const& constraint, std::span<StructurePrimitive const> solids,
               std::uint8_t live_owned_placed_count = 0,
               std::span<RubberPatch const> rubber_patches = {});

/// \brief Resolves a collision with a surface of the given unit normal: splits the velocity
///   component pointing into the surface into a small reflected bounce, a redirection into the
///   existing tangential motion, and dissipation, weighted by impact angle.
/// \detail Projectiles use it; agents in step() use resolveLandingVelocity instead
///. The two-arg overload applies the near-flat "barely bounces,
///   mostly redirects/dissipates" restitution `k_impact_bounce_fraction` (a physics-private tuning
///   value in constants.hpp); the three-arg form takes an explicit `bounce_fraction` so bodies
///   with their own restitution (e.g. a bouncy projectile) reuse the exact same formula -- see
///   resolveBodyCollision (collision.hpp) for the different, *mass-aware* formula used when the
///   other side of the impact is a second moving body instead of static terrain. No-op if velocity
///   isn't actually moving into the surface.
///   Two overloads, not a default argument: the two-arg form's default bounce_fraction
///   (k_impact_bounce_fraction) is a physics-private tuning value that lives in constants.hpp, and
///   this header must not include constants.hpp (every tuning knob edit would otherwise rebuild
///   every :types consumer) -- see physics_world.cpp for where the two-arg form sources it.
Vec3<Speed> resolveImpactVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal);
Vec3<Speed> resolveImpactVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                  double bounce_fraction);

/// \brief Resolves a collision with a vertical wall (a purely horizontal unit normal).
/// \detail Unlike a sloped ground contact, a wall must never affect vertical (falling) motion --
///   resolveImpactVelocity's "tangential plane" for a horizontal normal spans the other horizontal
///   axis *and* the full vertical axis, so feeding it the raw 3D velocity would redistribute
///   horizontal impact energy into fall speed (the bug behind "sticks to the wall instead of
///   falling"). This excludes z from the redistribution entirely and restores it untouched.
///   Restitution overloads mirror resolveImpactVelocity's, including the reason it's two overloads
///   rather than a default argument. Projectiles use it; agents in step() use
///   resolveLandingWallVelocity instead.
Vec3<Speed> resolveWallImpact(Vec3<Speed> const& velocity, Vec3<double> const& wall_normal);
Vec3<Speed> resolveWallImpact(Vec3<Speed> const& velocity, Vec3<double> const& wall_normal,
                              double bounce_fraction);

/// \brief Resolves an agent's contact with a surface of unit outward normal `normal`
///: with `w = -dot(velocity, normal)`, `velocity` unchanged
///   when `w <= 0`; otherwise, with `s = clamp(w / |velocity|, 0, 1)` (1 for a speed at or below
///   1e-9 m/s), the bounce `b = k_impact_bounce_fraction * s * w` along `normal` plus the
///   tangential direction (`velocity` minus its normal part, normalized; zero when that part is
///   at or below 1e-9 m/s) times `sqrt(max(0, |velocity|^2 * landingKeptEnergyFraction(s) -
///   b^2))`.
/// \pre `normal` is a unit vector.
/// \detail The speed never increases. Whenever `|velocity|^2 * landingKeptEnergyFraction(s) >=
///   b^2`, `|result|^2 == |velocity|^2 * landingKeptEnergyFraction(s)` (relative 1e-9). The
///   normal component of the result is `b` (>= 0, away from the surface). A grazing approach
///   keeps the tangential direction and nearly all of the speed; a head-on approach (`s == 1`)
///   keeps only the bounce, along `normal`; a zero velocity stays zero. Unlike
///   resolveImpactVelocity there is no energy split between redirection and dissipation: the
///   whole velocity keeps the share `landingKeptEnergyFraction(s)` of its energy. `step()` uses
///   it for every agent contact; projectiles keep resolveImpactVelocity. Pure.
Vec3<Speed> resolveLandingVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal);

/// \brief resolveLandingVelocity on the horizontal part `(velocity.x, velocity.y, 0)` against
///   the horizontal unit `wall_normal`, with `velocity.z` restored untouched (a wall never changes
///   the fall).
/// \pre `wall_normal` is a unit vector with `z == 0`.
/// \detail The approach sine, the kept energy share and the bounce are those of the horizontal
///   part alone, so the vertical speed neither feeds nor takes from them. Pure.
Vec3<Speed> resolveLandingWallVelocity(Vec3<Speed> const& velocity,
                                       Vec3<double> const& wall_normal);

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
/// \detail An exponential e^(1 + 1.5 t); an empty shield refills in ~3.5s. Not `constexpr`:
///   std::exp isn't. Exposed as its own function (not inlined into step()) so the curve shape is
///   independently testable. Grows
///   steeply enough that callers must clamp the integrated result in `double` *before* narrowing to
///   PlayerState's `int32_t shield` -- see step()'s own use of it.
double shieldRegenRateHpPerSecond(double seconds_since_gate_opened);

/// \brief Applies one damage instance of `damage` hitpoints to `state`: the shield absorbs first
/// and
///   unreduced; what overflows loses the suit's `armor_damage_reduction`, at least 0, and comes off
///   armor (`splitArmorHit`), floored at 0. Armor never regenerates.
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

/// \todo ISSUE 26-10-17-01 Doxygen orphan lines from clang-format reflow
/// \brief Removes `damage` hitpoints from armor only, unreduced, for landings, crashes, and melee
///   after `reducedArmorDamage`, floored at 0;
/// updates
///   `last_damage` to `now` whenever `damage > 0` (the same no-op-below-zero, always-touch-the-
///   gate-above-zero rule as `applyDamage`). Never touches the shield, so it can never be what
///   blocked the hit. A no-op returning 0 -- armor and
///   `last_damage` untouched -- while `state.live.vitals.spawn_hold_remaining_ns > 0`, for the same
///   reason as `applyDamage`. Returns the hitpoints actually removed. 0 for a non-positive `damage`
///   or an already-empty armor.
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
///   friendly fire; team 0 on either side (no team / world-owned) always lands.
[[nodiscard]] constexpr bool damageLands(std::uint8_t source_team, std::uint8_t target_team,
                                         bool friendly_fire) {
    if (friendly_fire) return true;
    if (source_team == 0 || target_team == 0) return true;
    return source_team != target_team;
}

/// \brief The team of `agent_id` among `agents`, or 0 (no team) when no such agent is on the
///   field -- a departed firer's shot still in flight hurts everyone.
[[nodiscard]] inline std::uint8_t teamOfAgent(std::vector<PlayerState> const& agents,
                                              std::uint64_t agent_id) {
    for (PlayerState const& agent : agents) {
        if (agent.spawn.agent_id == agent_id) return agent.spawn.team_id;
    }
    return 0;
}

/// \brief Resolves contact between the agents on the field, pairwise, and damages both sides of
///   every crash.
/// \pre `agents` and `damage_out` non-null.
/// \detail Pairs (i < j) in `*agents` order; no self-pairing. Purely O(n^2), no broad-phase. Each
///   agent's upright capsule is sized/massed at runtime from its `suit_type`; `position` is the
///   feet, the capsule centre half a body up. Each agent's tick-start pose is the `position` of
///   the first element of `tick_start` with the same `agent_id`. When BOTH agents of a pair have
///   one, the pair is swept first (`sweptCapsuleCapsuleOverlap` from the tick-start to the end
///   poses): if the first contact lies strictly inside or at the end of the tick (`hit_t > 0`) and
///   the pair is closing along that contact's normal (`dot(v_a - v_b, n) < 0`), that contact
///   decides the normal and penetration and both agents are moved to their poses at `hit_t` (feet
///   interpolated linearly between the tick-start and end positions), whether or not the end
///   poses overlap -- so a fast pair whose centres cross within the tick is still resolved on the
///   side it approached from, and two agents never pass through each other. Otherwise (no
///   tick-start pose for one of them, no swept contact, a contact already present at tick start,
///   or a pair that is separating) the pair falls back to the end-pose check: overlapping end
///   poses are handled normally, anything else is skipped -- so a pair that touched at tick start
///   and is separating is never snapped back. A contacted pair is then pushed apart along the
///   contact normal by inverse mass (the lighter body yields more). For a contacted pair,
///   `J = crashImpulse(v_a, m_a, v_b, m_b, n, k_impact_bounce_fraction)` is taken from the
///   pre-exchange velocities (the same J for both bodies), then the velocities are exchanged by
///   `resolveBodyCollision` (restitution `k_impact_bounce_fraction`; momentum
///   along the normal conserved). Each side X hit by the other side O then, only when
///   `damageLands(O.agent_id, O.team_id, X, friendly_fire)`, takes `applyArmorDamage(X,
///   impactHitpoints(suit::describe(X.suit_type).mass, J), now)` (a before b); when that removed
///   > 0 hitpoints, `DamageEvent{O.agent_id, X.agent_id, removed, X.position, X.velocity (after
///   the exchange), DamageSource::k_collision}` with `source_yaw = damageYawToward(` the vector
///   from X's capsule centre toward O's`)` is appended to `*damage_out`. The
///   physical exchange happens whether or not damage lands (friendly fire off between teammates:
///   they bounce, unhurt). Shield is never touched; a spawn-held agent takes nothing
///   (`applyArmorDamage`'s rule). A body X demands nothing while `J <= m_X ·
///   k_impact_safe_speed`, so the lighter body of a pair never demands fewer hitpoints than the
///   heavier, and a pair separating or at relative rest demands nothing. Positions are nudged
///   directly here; step()'s projectOntoSlice re-snaps any tiny off-slice drift on the following
///   tick. Pure over its arguments.
/// \todo ISSUE 26-09-23-00 resolveAgentCollisions: touching swap and dead-body window
void resolveAgentCollisions(std::vector<PlayerState>* agents,
                            std::vector<PlayerState> const& tick_start, TickPoint now,
                            std::vector<DamageEvent>* damage_out, bool friendly_fire);

/// \brief Resolves this tick's melee swings against every other agent, in the 3D plane the swing
///   was latched into.
/// \pre `agents` non-null; `outputs.size() == agents->size()`; every attacker's
///   `melee.swing_yaw`/`melee.swing_pitch` were already set by this tick's step().
/// \detail For each agent `a` in `*agents` (vector order) whose `outputs` entry (same index) has
///   `melee_committed`, reads
///   `meleeOf` of the weapon in `a`'s own melee inventory slot, decodes `yaw =
///   yawFromQuantum(a.live.melee.swing_yaw)` and `pitch =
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
///   ... and `damageLands(a.agent_id, a.team_id, t, friendly_fire)` holds. At `pitch == 0`, `f`
///   and `n` reduce to the horizontal-fan heading and world up, so every pitch-0 case is a
///   horizontal fan. Every `t` that passes all four AND still has `armor > 0` at the moment
///   it's tested (an earlier attacker's swing this same call may have already zeroed it) takes
///   `applyArmorDamage(t, reducedArmorDamage(damage, r), now)`, with `r` the
///   `armor_damage_reduction` of `t`'s suit (a demand the reduction leaves at 0 removes nothing,
///   touches no `last_damage` and appends no event, while knockback and overcharge still apply),
///   where `damage`, one instance whole, is
///   `llround(penetratingHitpoints(spec.hit_impulse))` (unbound/game/damage.hpp) for an ordinary
///   melee weapon (the blade) or, when `meleeIsShock` (the lance, `melee_table.hpp`),
///   `shockHitpoints(t.vitals.energy, 1.0) + llround(penetratingHitpoints(spec.hit_impulse))`
///   (`shock.hpp`'s direct/fraction-1.0 term on top of its own push damage) -- ignores `t`'s shield
///   either way, the melee slot's own defining rule; going through `applyArmorDamage` rather than
///   `applyDamage` also means neither an ordinary melee hit nor a shock-lance hit ever reports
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
///   (attackers, then targets, both in vector order). An attacker whose melee-slot weapon
///   `holdsToDeploy` is skipped (its hits are `resolveSpeedLanceHits`').
/// \todo ISSUE 26-09-20-16 Hurt ring, minimap and scene_viewer feed test nits
/// \todo ISSUE 26-09-20-10 A downward melee hit pushes a grounded target into the floor
void resolveMeleeHits(std::vector<PlayerState>* agents, std::span<AgentStepOutput const> outputs,
                      TickPoint now, std::vector<DamageEvent>* damage_out, bool friendly_fire);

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
/// \pre `dt > 0`; `reload_remaining >= 0`; `rounds <= magazineRounds(spec.type)`; `swapped_in`
/// implies
///   `equipped`.
[[nodiscard]] MagazineTick stepMagazine(weapon::WeaponDescription const& spec, std::uint8_t rounds,
                                        NanosecondI64 reload_remaining, bool equipped,
                                        bool swapped_in, bool reload_pressed, NanosecondI64 dt);

}  // namespace unbound
