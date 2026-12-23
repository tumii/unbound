/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/rope.hpp"

// One agent as pure data: its body, vitals, slots, arm, grapple, melee and look.
namespace unbound {

/// \brief What a grapple rope is attached to -- see `AgentLive::grapple.target`. `k_none`: no
///   rope holds anything. `k_world`: a fixed point on a map structure (immovable, infinite mass).
///   `k_agent`: another agent's capsule centre (`grapple.target_id` = its `agent_id`). `k_flag`: a
///   `k_dropped`/`k_flying` flag's pole midpoint (`grapple.target_id` = index into
///   `WorldState::flags`). `k_deployable`: a point on a deployable (`grapple.target_id` = its
///   `spawn.id`); it moves with the deployable and is immovable for the rope.
enum class GrappleTargetKind : std::uint8_t { k_none, k_world, k_agent, k_flag, k_deployable };

/// \brief Number of `GrappleTargetKind` values -- the wire-decode range check rejects any raw
///   byte at/past this.
inline constexpr std::size_t k_grapple_target_kind_count = 5;

/// \brief Where an agent looks: the input's view angles and aim point at this tick
///   (`PlayerControls::view_yaw`/`view_pitch`/`aim_target`, same units), copied verbatim by
///   step() -- including for a held body, via heldInput -- so every client draws a remote agent's
///   weapon, thrusters and arm facing where it looks (`weaponAimOf`). The sim's own rules read
///   only the view angles (firing bases, the ballistic aim's laser ray) and `guided`
///   (`ballisticAimApplies`).
struct AgentLook {
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;
    /// This tick's `PlayerControls::aim_target`, replicated so every viewer poses this agent's
    /// weapons toward the point its rounds converge on (`weaponAimOf`).
    std::optional<Vec3Point<ExactLength>> aim_target;
    /// This tick's `PlayerControls::laser_held`, replicated so every viewer draws this agent's
    /// laser and its pointing arm once it is warm (`laserShown`, kinematics/wrist_laser.hpp).
    bool laser_on = false;
    /// The shoulder weapons' guided latch, shared by the large carrier's slot and the arm slot
    ///   (`guidedCarrierSlot`, kinematics/wrist_laser.hpp): while set, a guided carrier's laser
    ///   is on once warm (`laserShown`) and its gravity rounds get the ballistic aim
    ///   (`ballisticAimApplies`); while clear (unguided) its laser is off and shots go along the
    ///   crosshair. step() flips it on a press of the laser key (`laser_held` rising against the
    ///   previous tick's `laser_on`) made while the current slot after this tick's switch is a
    ///   guided carrier (`nextGuided`, physics_world.hpp); it survives slot switches and is false
    ///   in a freshly spawned state, so every spawn starts unguided.
    bool guided = false;
    /// How long the wrist laser has been wanted without a break (`laserWanted` in
    ///   kinematics/wrist_laser.hpp), capped at `k_laser_warmup_ns`; 0 while not wanted and in a
    ///   freshly spawned state. Written by step() via `nextLaserWarmup`; `laserShown` and
    ///   `ballisticAimApplies` require it at the cap.
    NanosecondI64 laser_warmup_ns = 0 * ns;
    /// The agent this agent's wrist laser rests on this tick: the first agent hit by its laser
    ///   ray (any team; never itself), empty while the laser is not shown (`laserShown`), the
    ///   agent is dead, or the ray ends on a solid or nothing. Written by stepWorld's marker pass
    ///   from this tick's post-step agents, before projectiles, damage and the death prune, so it
    ///   may name an agent killed and pruned later in the same tick; replicated, so every viewer
    ///   and the server read the same mark. Releasing the laser key off a guided carrier
    ///   (`laser_on` false) makes `laserShown` false on the step that applies the release, so the
    ///   mark is empty from that step on.
    std::optional<std::uint64_t> laser_mark;
    /// This tick's held control levels (heldOf of the controls step() applied: all false and
    ///   thrust 0 while the body is spawn-held), replicated so every viewer can step this agent
    ///   with what it was holding. Nothing in the sim reads it.
    HeldControls held;
};

/// \brief An agent's body in motion: where it is, how it moves, how it touches faces and skis,
///   the jet/ski-lock drain accumulators and the jump/dash bookkeeping step() carries across ticks.
struct AgentBody {
    /// The feet, mm (typed authoritative affine point): the bottom of the upright capsule, whose
    ///   centre is half a body height above. A body standing on the ground has `position.z` at the
    ///   ground surface's z, never at its capsule centre.
    Vec3Point<ExactLength> position;
    /// The feet before this tick -- the other end of this tick's swept path, set by step() to the
    /// pre-step position. resolveProjectileCollisions sweeps this agent's capsule against fast
    /// projectiles with it (same role as ProjectileLive::prev_position).
    Vec3Point<ExactLength> prev_position;
    /// mm/s (typed authoritative state): step() stores each component rounded to the nearest whole
    ///   mm/s, halves away from zero.
    Vec3<ExactSpeed> velocity;
    bool grounded = false;
    /// The outward unit normal of the surface the ski field acted against at the end of this
    /// tick (physics/ski_field.hpp's `skiSurface`), zero when `skiing` is false. Quantized
    /// (k_attach_normal_scale) so it is authoritative fixed-point state.
    Vec3<double> ski_normal{};
    /// Fixed-point remainder of the lock assist's energy drain (the automatic jets of a ski
    /// lock), in thousandths of an energy unit ([0,1000)); carrying the sub-unit remainder is what
    /// stops the fractional per-tick cost truncating to a free hold.
    std::int32_t ski_lock_drain_millis = 0;
    /// Energy the pool still owes, in thousandths of a unit ([0,1000)): the remainder of the jet
    /// drain and of a fractional per-tick regen (`stepEnergy`, physics/vitals_step.hpp). Its own
    /// accumulator beside `ski_lock_drain_millis`, so the pool reaches exactly 0 -- the zero the
    /// initiate/continue split of `jetEngaged` (physics/agent_drive.hpp) relies on.
    std::int32_t jet_drain_millis = 0;
    /// Whether this tick's step() actually applied jet thrust -- doubles as the "was jetting last
    /// tick" bit `jetEngaged`'s initiate/continue split reads: a tick that CONTINUES an
    /// already-firing burn only needs `energy > 0`, while a tick that would INITIATE a fresh one
    /// needs a full `k_jet_initiate_ms` worth of energy at the suit's own drain rate
    /// (physics/agent_drive.hpp).
    bool jetting = false;
    /// The unit direction of this tick's jet thrust (the way it pushes the body), on the
    ///   k_attach_normal_scale grid, or zero when `jetting` is false. step() writes
    ///   `normalized(a)` with each component rounded to the nearest `1 / k_attach_normal_scale`
    ///   (1/10000), `a` the jet acceleration it applied this tick:
    ///   for a hover (jet held with no walk direction and no `thrust_z`)
    ///   `normalized(hoverJetAccel)` (kinematics/jet_hover.hpp): `(0, 0, 1)` at rest, tilted
    ///   against the horizontal velocity while moving, possibly downward in a fast climb, and zero
    ///   where that acceleration is zero (normalized() of zero is zero); else the vectoring
    ///   direction `normalized(walk.x, walk.y, thrust_z)` (walk from the move keys and the view
    ///   yaw, or along the slice when clamped). A held (materialising) body writes zero. step()
    ///   never reads it: it rides the snapshot so every viewer (host, joined client, replay,
    ///   kill-cam) can point the exhaust opposite it.
    Vec3<double> jet_thrust_dir{};
    /// Whether the ski field acted this tick and still has a surface at the end of it
    /// (physics_world.hpp's step(), ski field step 12); the renderer draws a ski dish under the
    /// feet for it. Its value at tick start tells step() whether the field was already engaged.
    /// \todo ISSUE 26-09-28-09 Ski dish follows start-of-tick body.skiing, not end-of-tick grounded
    bool skiing = false;
    /// The ski heading: the unit direction the skis point along within the ridden surface's
    ///   plane, or zero before the first ski of a life. Authoritative, quantized like
    ///   `ski_normal` (k_attach_normal_scale); step() turns it toward its command at a limited
    ///   rate (physics_world.hpp's step()).
    Vec3<double> ski_heading{};
    /// Whether this tick's step() ended with the ski field locked onto a face steeper than 60 deg
    ///   (the wall-run; physics_world.hpp's step()).
    bool ski_locked = false;
    /// The attachment's work this tick, mm/s: on a tick that ends `ski_locked`, the speed the ski
    ///   field's edge hold, its layer acceleration and this tick's wall/impact resolution changed
    ///   (the lock assist excluded), rounded and saturated at 65535; 0 on every other tick. Written
    ///   by step(), never read by it; drives the attach hum on every machine (snapshot-carried).
    std::uint16_t attach_work_mm_s = 0;
    /// Time left before this agent may trigger another jump, 0 = ready -- set to
    /// `k_jump_min_interval` (kinematics/suit.hpp) the tick a jump actually fires, decayed by dt
    /// every tick otherwise (including while airborne or held). `step()`'s jump gate additionally
    /// requires this at or below 0, so a `jump_pressed` press while it is still running is
    /// silently ignored, not queued.
    NanosecondI64 jump_cooldown_remaining = 0 * ns;
};

/// \brief What keeps an agent alive and what hurts it: the energy/armor/shield pools, the damage
///   stamps the regen gate and the HUD read, and the overcharge/spawn-hold timers.
struct AgentVitals {
    /// Energy pool units, see constants.hpp. Value-initialised to 0: the spawn factories
    /// (rules/spawn_state.hpp's makeSpawnState/makeSpawnStateOnSurface) set the suit's own maximum.
    std::int32_t energy{};
    /// Armor hitpoints -- never regenerates (armor-regen is 0 for every suit). Damage hits `shield`
    /// first; only the overflow reaches this. Value-initialised to 0 like `energy`; the spawn
    /// factories set the suit's own maximum.
    std::int32_t armor{};
    /// Shield hitpoints -- genuinely suit-independent (500 for all three suits, unlike
    /// energy/armor). Regen is gated by `last_damage`: see
    /// shieldRegenRateHpPerSecond (physics_world.hpp).
    std::int32_t shield = k_shield_max_hitpoints;
    /// The last tick any damage (shield or armor) was taken, or nullopt if never -- gates shield
    /// regen. A fresh spawn's state is always default-constructed (GameServer::resetAgent,
    /// rules/spawn_state.hpp's makeSpawnState/makeSpawnStateOnSurface never set this field
    /// themselves), so every respawned body starts at nullopt -- a new life never inherits a stale
    /// regen gate.
    std::optional<TickPoint> last_damage;
    /// Time this agent stays overcharged, 0 = not overcharged -- decays by dt each tick
    /// (physics/vitals_step.hpp's overchargeAfter); stepEnergy skips ONLY the not-jetting regen
    /// line while this is positive (jet/ski-lock drain are unaffected) and, while positive at the
    /// START of a tick (see `isOvercharged`), makes the arm inert for that whole tick. Raised to
    /// `k_overcharge_ns` by: a landing shock hit, whether a direct hit
    /// (`resolveProjectileCollisions`) or a splash (`applyExplosionForce`) -- see
    /// `weapon::PayloadType::k_shock` -- taking the max of itself and `k_overcharge_ns` (never
    /// lowered by a hit); or the agent's OWN dash (`step()`), which raises it to at least the
    /// suit's `dashOverchargeNs()` (never lowering it). Sources on one tick never stack: `step()`
    /// decays the timer and applies the dashes first, every hit pass of `stepWorld` runs after it,
    /// and each source only raises the timer to its own duration, so the timer after the tick is
    /// the largest of the decayed value and every source's duration (the longest wins).
    NanosecondI64 overcharge_remaining_ns = 0 * ns;
    /// Remaining spawn hold: while > 0 this body is materialising -- frozen in place,
    /// invulnerable, every command but the weapon-slot selection ignored (physics_world.hpp step /
    /// applyDamage). Set by the spawn factory from the session's respawn delay, counted down by
    /// step(), 0 for a live body.
    NanosecondI64 spawn_hold_remaining_ns = 0 * ns;
};

/// \brief The inventory slots: which one is equipped, the swap animation's stamp, and each slot's
///   fire cooldown and magazine (indexed by `InventorySlot`).
struct AgentSlots {
    /// Which inventory slot is currently equipped. step() owns switching and cooldown decay every
    /// tick, so the game behaves identically regardless of render frame rate. Slot 0 (melee) is
    /// the default since every loadout always fills it.
    std::uint8_t current = 0;
    /// The tick `current` last changed; empty until the first change of a life. Starts both the
    /// switch gate (see `cooldown_remaining`) and the swap animation (animation/weapon_motion.hpp
    /// `slotSwitchProgress`).
    std::optional<TickPoint> switched_at;
    /// Each slot's fire cooldown. The *equipped* slot's entry recovers at full speed each tick,
    /// the others at half speed ("passive reload"), regardless of whether that slot is even
    /// occupied. On a tick whose `step` performs at least one slot switch -- including a late
    /// switch away and an in-time switch back that leave `current` where it was -- with s the slot
    /// `current` holds after that tick and `switched_at` the last switch's stamp, after that tick's
    /// recovery s's entry is raised to at least
    /// `max(0, slotSwitchDuration(suit_type, loadout.weapons, s) - (now - switched_at))`, so s
    /// cannot fire before `switched_at + slotSwitchDuration(...)` (a larger remaining fire cooldown
    /// keeps governing). That duration is the destination's: the suit's
    /// `slot_switch_duration / k_sidearm_switch_divisor` (rounded up to a tick) when s is carried
    /// by the side-arm carrier, `k_robot_arm_draw_duration` when s is the occupied arm slot or the
    /// large carrier's slot, the suit's duration otherwise (game/loadout.hpp).
    std::array<NanosecondI64, k_inventory_slot_count> cooldown_remaining{};
    /// Rounds left in each slot's magazine -- 0 for a slot whose weapon isn't a
    /// magazine weapon (`magazineRounds(weapons[i]) == 0`), stamped to `magazineRounds(weapons[i])`
    /// at spawn and on a loadout change. See `physics/physics_world.hpp`'s `stepMagazine` for the
    /// per-tick rule.
    std::array<std::uint8_t, k_inventory_slot_count> magazine_rounds{};
    /// Time left until each slot's magazine is fully reloaded, 0 = not currently
    /// reloading (and meaningless while `magazineRounds(weapons[i]) == 0`, which stays 0
    /// forever).
    std::array<NanosecondI64, k_inventory_slot_count> magazine_reload_remaining{};
    /// The current slot's spin: how long its spin-up weapon has effectively been held, in
    /// [0, weaponSpinup(weapons[current])]; always 0 when that spin-up is 0. step(): a tick on
    /// which `current` changed starts from 0; otherwise from `prev`'s value. While
    /// `controls.fire_held` is set and the body is not spawn-held (`spawn_hold_remaining_ns > 0`,
    /// which includes a `hold_until_release` hold) it grows by the tick (capped at
    /// the spin-up), otherwise it shrinks by the tick (floored at 0). A melee lock, overcharge or
    /// an empty magazine do not stop it. The weapon fires only on a tick that ends with this
    /// equal to its spin-up (`FireGateInputs::spun_up`).
    NanosecondI64 spin_ns = 0 * ns;
};

/// \brief The utility arm: its item, the loadout weapon behind it, the charge/cooldown the throw
///   timing runs on and the pouch (physics_world.hpp's stepArm, arm_step.hpp's takeArm and
///   refillPouch).
struct AgentArm {
    /// What the arm currently holds and would throw; see arm_item.hpp. Set at spawn to
    /// `armItemForWeapon(AgentSpawn::arm_weapon)`; only a flag grab changes it (to `k_flag`), and
    /// a flag release restores `armItemForWeapon(AgentSpawn::arm_weapon)` (physics/flag_step.hpp).
    ArmItem item = ArmItem::k_grenade;
    /// Time since a throw was committed, 0 = arm idle -- see physics_world.hpp's stepArm, which
    /// takeArm (arm_step.hpp) applies to advance this every tick independently of the slots (the
    /// hand weapon keeps firing while the arm charges).
    NanosecondI64 charge_ns = 0 * ns;
    /// The arm's own reload, independent of the slots' cooldowns.
    NanosecondI64 cooldown_remaining = 0 * ns;
    /// How many of `item` are ready to launch right now, out of `armCapacity(suit_type, item)`
    /// (weapon.hpp) -- the spawn factories set that count (value-initialised to 0 otherwise),
    /// decremented by a launch (stepArm's commit rule requires this > 0 to commit a charge at
    /// all), refilled sequentially by `refill_remaining_ns`.
    std::uint8_t items_ready{};
    /// Countdown to the next item's refill, 0 = not currently refilling -- see refillPouch's
    /// per-tick refill rule (physics/arm_step.hpp): starts at `armReloadNs(item)` (weapon.hpp) the
    /// tick `items_ready < armCapacity(suit_type, item)` and this reads 0; decays by dt otherwise;
    /// reaching 0 both grants the item (`items_ready += 1`) and leaves this at 0, so the very next
    /// tick starts the next refill if the pouch is still short -- n missing items take
    /// n * armReloadNs(item) in total.
    NanosecondI64 refill_remaining_ns = 0 * ns;
};

/// \brief The grappling hook and its rope. Every field rides every snapshot.
/// \detail Field meanings per `phase`:
///   - `target`: what the rope holds (`k_world`, `k_agent`, `k_flag`, `k_deployable`) while
///     `k_attached`; `k_none` in every other phase.
///   - `target_id`: `k_world`: the index into `map.structures`; `k_agent`: the hooked agent's
///     `agent_id`; `k_flag`: the index into `WorldState::flags`; `k_deployable`: the hooked
///     deployable's `spawn.id`; 0 otherwise.
///   - `attach_length_mm`: the band's rope path length at attach (measured from the owner's
///     capsule centre, physics/grapple_step.hpp), rounded to mm; the band's rest length
///     is a fixed share of it and `grappleMaxLength(attach_length)` its hard stop
///     (physics/grapple_step.hpp); 0 outside `k_attached`.
///   - `anchor`: `k_flying`: the hook's centre; `k_attached`: the far end (the hit point for
///     `k_world`; the hit point for `k_deployable`, moved along with the deployable by
///     `carryRopeAnchors`; rewritten every tick to the hooked agent's capsule centre or flag's pole
///     midpoint by `applyGrappleTethers`); `k_retracting`: where the hook turned back; kept as it
///     was when the rope clears to `k_idle`.
///   - `hook_velocity`: `k_flying`: the hook's velocity; `k_attached` to a `k_deployable`: the
///     velocity at which `anchor` moved with the deployable over the last tick
///     (`carryRopeAnchors`), zero at rest; zero otherwise.
///   - `remaining_ns`: `k_flying`: the hook's flight time left; `k_retracting`: the retract time
///     left; 0 otherwise. step() decays it by the tick in both phases, and a `k_retracting` hook
///     that reaches 0 becomes `k_idle`.
///   - `pivots`/`pivot_count`: where the rope bends around map structures, owner side first
///     (`pivots[0]` nearest the owner); entries at or past `pivot_count` are `RopePivot{}`.
struct AgentGrapple {
    GrapplePhase phase = GrapplePhase::k_idle;
    GrappleTargetKind target = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
    std::int32_t attach_length_mm = 0;
    Vec3Point<ExactLength> anchor;
    Vec3<ExactSpeed> hook_velocity{};
    NanosecondI64 remaining_ns = 0 * ns;
    std::array<RopePivot, k_rope_max_pivots> pivots{};
    std::uint8_t pivot_count = 0;
};

/// \brief The melee slot's swing state (see `takeMelee`'s commit rule in physics/melee_step.hpp).
/// \detail `swing_remaining_ns`: time left in the current swing, 0 = no swing out; decays by dt
///   each tick, reset to `meleeOf(...).swing` on a fresh commit. While positive, both the fire
///   rule and the arm's launch are locked, and both renderers draw the melee wedge from it and
///   `swing_yaw`/`swing_pitch` alone, so a joined client sees a remote swing without any event.
///   `cooldown_remaining`: the melee slot's own reload, independent of the slots' cooldowns;
///   decays by dt each tick, reset to `meleeCooldown(...)` on a fresh commit. `swing_yaw`/
///   `swing_pitch`: the input's view angles at the tick the current (or most recent) swing was
///   committed (same quantum convention as `PlayerInputState::view_yaw`/`view_pitch`, the pitch
///   CLAMPED to +/-pi/2) -- the wedge's facing and the tilt of its swing plane
///   (kinematics/weapon_pose.hpp's meleeSwingDirection/meleeSwingNormal), the same for
///   resolveMeleeHits and every renderer's meleeBladePose.
///   `deployed`: whether the melee slot's weapon is held out this tick (a weapon that is held out
///   while its key is held, instead of being swung); false in a freshly spawned state and for
///   every swung melee weapon. Replicated in every snapshot.
struct AgentMelee {
    NanosecondI64 swing_remaining_ns = 0 * ns;
    NanosecondI64 cooldown_remaining = 0 * ns;
    std::uint16_t swing_yaw = 0;
    std::int16_t swing_pitch = 0;
    bool deployed = false;
    /// The tick of the latest committed deploy of a hold-to-deploy melee weapon (`holdsToDeploy`,
    ///   game/speed_lance.hpp), back-dated to a late action's own tick; nullopt in a freshly
    ///   spawned state. Kept after the weapon retracts, so it says when the current deploy began
    ///   only while `deployed` holds. Written by step() (`takeMelee`); rides every snapshot, in the
    ///   owner and the public form.
    std::optional<TickPoint> deployed_at;
};

/// \brief The per-life inventory the loadout screen chose: the weapon in each inventory slot.
/// \detail `suit_type` plus `weapons` together ARE the player's loadout (see loadout.hpp's
///   Loadout); `k_none` marks an empty slot. Fixed for a life except for a server grant
///   (`GameServer::setAgentWeapons`); never mutated by step(). The arm's own weapon is
///   `AgentSpawn::arm_weapon` (it rides every snapshot).
struct AgentLoadout {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
};

/// \brief What an agent is for one life: fixed at spawn; only a server action between steps (a
///   team change, a loadout grant, a spawn release) changes it, never stepWorld.
/// \detail `agent_id` is the stable identity of this agent within the world (ego = 0); unlike a
///   position in the agents vector it survives add/remove, so ProjectileSpawn::owner references
///   it. `team_id`: 0 = MERC (`k_merc_team`: FFA, and every mode with team_count == 0), a
///   numbered team in [1, k_max_teams], or the k_spectator_team sentinel (game/game_mode.hpp);
///   server-owned, and the damage path consults it. `suit_type` picks the suit's tunables
///   (suit::describe) and capsule (suitCapsule). `loadout` holds the weapon in each inventory slot.
///   `arm_weapon` is the arm's weapon from the loadout (`armWeapon(loadout)`): the throwable, the
///   grapple, the protector or the weapon the arm fires; what `spawnThrownProjectile` throws, what
///   a placed ground mine carries, and what a flag release restores `AgentArm::item` from
///   (`armItemForWeapon(arm_weapon)`). Legal (what the wire decoder accepts):
///   `fitsArmSlot(arm_weapon)` (unbound/game/loadout.hpp) and `AgentArm::item` is either `k_flag`
///   or `armItemForWeapon(arm_weapon)` -- so an arm that throws (`k_grenade`) always holds an arm
///   throwable, whose body is never `k_none`. `hold_until_release`: while true, the spawn hold
///   never counts below one tick: a body whose hold is > 0 stays held until
///   `GameServer::releaseSpawnHold` clears this (see physics_world.hpp step's held-body rule);
///   inert on a body whose hold is already 0. Stamped by the server's player-requested respawn
///   paths, never by first spawns or bots.
struct AgentSpawn {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    suit::SuitType suit_type = suit::SuitType::k_light;
    AgentLoadout loadout;
    weapon::WeaponType arm_weapon = weapon::k_default_arm_throw;
    bool hold_until_release = false;
};

/// \brief What stepWorld advances every tick for an agent: body, vitals, slots, arm, grapple,
///   melee and look.
/// \detail `projectiles_spawned` counts every projectile this agent ever spawned -- the low half
///   of each spawned round's deterministic id `(agent_id << 32) | projectiles_spawned`, bumped by
///   stepWorld on a spawn.
struct AgentLive {
    std::uint64_t projectiles_spawned = 0;
    AgentBody body;
    AgentVitals vitals;
    AgentSlots slots;
    AgentArm arm;
    AgentGrapple grapple;
    AgentMelee melee;
    AgentLook look;
};

/// \brief One agent (player or bot): its spawn part and its live part -- the element
///   WorldState::agents stores and stepWorld() advances every 100 Hz tick.
/// \detail Every member rides the wire (serialization.cpp): the per-tick outputs of step() are not
///   state (`AgentStepOutput`), and neither are its debug breakdown (`PlayerDebugInfo`) and its
///   presentation (`AgentPresentation`, folded from `WorldStepEvents::presentation`).
struct PlayerState {
    AgentSpawn spawn;
    AgentLive live;
};

/// \brief Quantization step for the stored ski normal and ski heading: fixed-point units per unit
///   length before it enters authoritative state / the wire (int16 per axis), so a
///   locally-simulated agent and one reconstructed from a snapshot agree.
inline constexpr double k_attach_normal_scale = 10000.0;

}  // namespace unbound
