#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_input.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/sim_constants.hpp"  // k_shield_max_hitpoints only -- NOT the tuning
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
// knobs, so retuning never rebuilds state.hpp's
// many consumers (render/net/sync/app).
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/shield.hpp"

namespace unbound {

/// \brief Where an agent looks: the input's view angles and aim point at this tick
///   (`PlayerControls::view_yaw`/`view_pitch`/`aim_target`, same units), copied verbatim by
///   step() -- including for a held body, via heldInput -- so every client draws a remote agent's
///   weapon, thrusters and arm facing where it looks (`weaponAimOf`). The sim's own rules read
///   only the view angles (firing bases, the ballistic aim's laser ray) and `large_laser_off`
///   (`ballisticAimApplies`).
struct AgentLook {
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;
    /// This tick's `PlayerControls::aim_target`, replicated so every viewer poses this agent's
    /// weapons toward the point its rounds converge on (`weaponAimOf`).
    std::optional<Vec3Point<ExactLength>> aim_target;
    /// This tick's `PlayerControls::laser_held`, replicated so every viewer draws this agent's
    /// laser and its pointing arm once it is warm (`laserShown`, physics/wrist_laser.hpp).
    bool laser_on = false;
    /// The large carrier's dumb-fire latch: while set, the large weapon's always-on laser is off
    ///   (`laserShown`) and its shots get no ballistic aim (`ballisticAimApplies`). step() flips
    ///   it on a press of the laser key (`laser_held` rising against the previous tick's
    ///   `laser_on`) made while the current slot is carried by the large carrier
    ///   (`nextLargeLaserOff` in physics_world.hpp); it survives slot switches and is false in a
    ///   freshly spawned state, so a respawn resets it.
    bool large_laser_off = false;
    /// How long the wrist laser has been wanted without a break (`laserWanted` in
    ///   physics/wrist_laser.hpp), capped at `k_laser_warmup_ns`; 0 while not wanted and in a
    ///   freshly spawned state. Written by step() via `nextLaserWarmup`; `laserShown` and
    ///   `ballisticAimApplies` require it at the cap.
    NanosecondI64 laser_warmup_ns = 0 * ns;
};

/// \brief An agent's body in motion: where it is, how it moves, how it touches faces and skis,
///   the jet/ski-lock drain accumulators and the jump/dash bookkeeping step() carries across ticks.
struct AgentBody {
    /// The feet, mm (typed authoritative affine point).
    Vec3Point<ExactLength> position;
    /// The feet before this tick -- the other end of this tick's swept path, set by step() to the
    /// pre-step position. resolveProjectileCollisions sweeps this agent's capsule against fast
    /// projectiles with it (same role as ProjectileState::prev_position).
    Vec3Point<ExactLength> prev_position;
    /// mm/s (typed authoritative state).
    /// \todo ISSUE 26-10-11-06 step(): how the authoritative velocity is quantised is unstated
    Vec3<ExactSpeed> velocity;
    bool grounded = false;
    /// Walking support on a structure: true when this tick's step() ended with the capsule in
    /// contact with a walkable structure top (a roof, platform, crate or deployable stood on;
    /// volume_contact.hpp's `classifyFaceSupport`).
    bool structure_supported = false;
    /// The outward unit normal of the surface the ski field acted against at the end of this
    /// tick (physics/ski_field.hpp's `skiSurface`), zero when `skiing` is false. Quantized
    /// (k_attach_normal_scale) so it is authoritative fixed-point state.
    Vec3<double> ski_normal{};
    /// Fixed-point remainder of the lock assist's energy drain (the automatic jets of a ski
    /// lock), in thousandths of an energy unit ([0,1000)); carrying the sub-unit remainder is what
    /// stops the fractional per-tick cost truncating to a free hold.
    std::int32_t ski_lock_drain_millis = 0;
    /// Fixed-point remainder of the flat per-tick jet drain, same scale as
    /// `ski_lock_drain_millis` but its own accumulator, so the pool reaches exactly 0 -- the zero
    /// the initiate/continue split in physics_world.hpp's `step()` relies on.
    std::int32_t jet_drain_millis = 0;
    /// Whether this tick's step() actually applied jet thrust -- doubles as the "was jetting last
    /// tick" bit `step()`'s initiate/continue split reads: a tick that CONTINUES an already-firing
    /// burn only needs `energy > 0`, while a tick that would INITIATE a fresh one needs a full
    /// `k_jet_initiate_ms` worth of energy at the suit's own drain rate (physics_world.hpp).
    bool jetting = false;
    /// Whether the ski field acted this tick and still has a surface at the end of it
    /// (physics_world.hpp's step(), ski field step 12); the renderer draws a ski dish under the
    /// feet for it. Its value at tick start tells step() whether the field was already engaged.
    /// \todo ISSUE 26-09-28-09 Ski dish follows start-of-tick body.skiing, not end-of-tick grounded
    bool skiing = false;
    /// Presentation: `ski_heading` while `skiing` with a directional command (a direction key or
    /// a lock), the zero vector otherwise (not skiing, or skiing omnidirectionally). Quantized like
    /// `ski_normal`. Never read by the sim.
    Vec3<double> ski_axis{};
    /// The ski heading: the unit direction the skis point along within the ridden surface's
    ///   plane, or zero before the first ski of a life. Authoritative, quantized like
    ///   `ski_normal` (k_attach_normal_scale); step() turns it toward its command at a limited
    ///   rate (physics_world.hpp's step()).
    Vec3<double> ski_heading{};
    /// Whether this tick's step() ended with the ski field locked onto a face steeper than 60 deg
    ///   (the wall-run; physics_world.hpp's step()).
    bool ski_locked = false;
    /// Presentation: whether this tick's step() ended preparing to land on skis -- `ski_held` this
    ///   tick, `skiing` false at the end of it, and `skiSurfaceWithin(map, solids, end feet,
    ///   capsule, skiUp(state), k_ski_prepare_range)` found a surface whose outward normal the
    ///   end-of-tick velocity points against (`dot(velocity, normal) < 0`, strictly). False on
    ///   every other tick (ski not held, skiing, nothing within range, moving along or away from
    ///   the surface). Replicated so every viewer poses the body. Never read by the sim.
    bool ski_preparing = false;
    /// Presentation: whether this tick's lock assist (the automatic jets of a ski lock,
    ///   `skiLockAssist` with the funded share; physics_world.hpp step() rule 9) added speed,
    ///   `applied > 0`. False whenever the assist did not run (not locked at tick start, no command
    ///   applied, or jetting) and when it ran with nothing to add (no downward drift, or a funded
    ///   share of 0). It follows the tick-start lock, so it can be true on the tick a jump or the
    ///   end of the face clears `ski_locked`. Replicated so every viewer draws the steadying jets.
    ///   Never read by the sim.
    bool ski_lock_assisting = false;
    /// Time left before this agent may trigger another jump, 0 = ready -- set to
    /// `k_jump_min_interval` (physics/suit.hpp) the tick a jump actually fires, decayed by dt
    /// every tick otherwise (including while airborne or held). `step()`'s jump gate additionally
    /// requires this at or below 0, so a `jump_pressed` press while it is still running is
    /// silently ignored, not queued.
    NanosecondI64 jump_cooldown_remaining = 0 * ns;
    /// The tick the last dash impulse was applied (the dash flame's start, see
    /// physics/jet_ground_effect.hpp's `dashFlashActive`); empty until the first dash of a life.
    /// Presentation only: the sim never branches on it.
    std::optional<TickPoint> last_dash_at;
};

/// \brief What keeps an agent alive and what hurts it: the energy/armor/shield pools, the damage
///   stamps the regen gate and the HUD read, and the overcharge/spawn-hold timers.
struct AgentVitals {
    /// Energy pool units, see constants.hpp. Value-initialised to 0: the spawn factories
    /// (app/session.hpp's makeSpawnState/makeSpawnStateOnSurface) set the suit's own maximum.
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
    /// app/session.hpp's makeSpawnState/makeSpawnStateOnSurface never set this field themselves),
    /// so every respawned body starts at nullopt -- a new life never inherits a stale regen gate.
    std::optional<TickPoint> last_damage;
    /// World yaw (core/angle.hpp convention: 0 = +x, increasing toward +y) of the horizontal
    /// direction from this agent toward the source of the last damage it took -- meaningful only
    /// while `last_damage` is set. Written by physics_world.hpp's recordDamageDirection, called
    /// right after whichever applyDamage/applyArmorDamage call actually removed hitpoints; a source
    /// whose horizontal offset is below 1 mm (directly overhead/underfoot) leaves this at its
    /// previous value instead of snapping to an arbitrary bearing.
    std::uint16_t last_damage_yaw = 0;
    /// The last tick this agent's SHIELD (not armor) absorbed > 0 hitpoints of damage, or nullopt
    /// if never -- what render::shieldFlashAlpha (render/shield_flash.hpp) reads to fade the
    /// world-space shield shell in from a block. Set only by applyDamage (physics_world.hpp) when
    /// the shield portion of its removal is > 0; applyArmorDamage (melee) never touches it. Inert
    /// for the sim itself -- stepWorld never reads it, only overwrites it. Same fresh-spawn
    /// guarantee as `last_damage`.
    std::optional<TickPoint> last_shield_block;
    /// Time this agent stays overcharged, 0 = not overcharged -- decays by dt each tick in step(),
    /// which skips ONLY the not-jetting regen line while this is positive (jet/ski-lock drain are
    /// unaffected) and, while positive at the START of a tick (see `isOvercharged`), makes the arm
    /// inert for that whole tick. Raised to `k_overcharge_ns` by: a landing shock hit, whether a
    /// direct hit (`resolveProjectileCollisions`) or a splash (`applyExplosionForce`) -- see
    /// `weapon::PayloadType::k_shock` -- taking the max of itself and `k_overcharge_ns` (never
    /// lowered by a hit); or the agent's OWN dash (`step()`), which raises it to at least the
    /// suit's `dashOverchargeNs()` (never lowering it).
    NanosecondI64 overcharge_remaining_ns = 0 * ns;
    /// Remaining spawn hold: while > 0 this body is materialising -- frozen in place,
    /// invulnerable, every command but the weapon-slot selection ignored (physics_world.hpp step /
    /// applyDamage). Set by the spawn factory from the session's respawn delay, counted down by
    /// step(), 0 for a live body.
    NanosecondI64 spawn_hold_remaining_ns = 0 * ns;
    /// While true, the spawn hold never counts below one tick: a body whose hold is > 0 stays held
    /// until `GameServer::releaseSpawnHold` clears this (see physics_world.hpp step's held-body
    /// rule). Carried unchanged by step(); inert on a body whose hold is already 0.
    /// Stamped by the server's player-requested respawn paths, never by first spawns or bots.
    bool hold_until_release = false;
};

/// \brief The inventory slots: which one is equipped, the swap animation's stamp, and each slot's
///   fire cooldown and magazine (indexed by `InventorySlot`).
struct AgentSlots {
    /// Which inventory slot is currently equipped. step() owns switching and cooldown decay every
    /// tick, so the game behaves identically regardless of render frame rate. Slot 0 (melee) is
    /// the default since every loadout always fills it.
    std::uint8_t current = 0;
    /// The slot equipped before the most recent slot change (equal to `current` until the first
    /// change). Presentation reads it for the swap animation (animation/weapon_motion.hpp's
    /// `weaponBoxPoses`); the sim never branches on it.
    std::uint8_t previous = 0;
    /// The tick `current` last changed; empty until the first change of a life. Starts both the
    /// switch gate (see `cooldown_remaining`) and the swap animation (animation/weapon_motion.hpp
    /// `slotSwitchProgress`).
    /// \todo ISSUE 26-09-29-15 Fix slot-switch progress and suit-table comments
    std::optional<TickPoint> switched_at;
    /// Each slot's fire cooldown. The *equipped* slot's entry recovers at full speed each tick,
    /// the others at half speed ("passive reload"), regardless of whether that slot is even
    /// occupied. On a tick whose `step` performs at least one slot switch -- including a late
    /// switch away and an in-time switch back that leave `current` where it was -- with s the slot
    /// `current` holds after that tick and `switched_at` the last switch's stamp, after that tick's
    /// recovery s's entry is raised to at least
    /// `max(0, slotSwitchDuration(suit_type, loadout.weapons, s) - (now - switched_at))`, so s
    /// cannot fire before `switched_at + slotSwitchDuration(...)` (a larger remaining fire cooldown
    /// keeps governing). That duration is the destination's: a tenth of the suit's
    /// `slot_switch_duration` (rounded up to a tick) when s holds the side-arm carrier,
    /// `k_robot_arm_draw_duration` when s is the occupied arm slot or the large carrier's slot, the
    /// suit's duration otherwise (game/loadout.hpp).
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
    /// Whether this tick's step grew or held the spin (fire level set, body not spawn-held,
    /// spin-up weapon current): true while spinning up or at full spin, false while spinning
    /// down or idle, and false whenever the current weapon has no spin-up. Presentation reads it
    /// to turn the barrels the right way; the sim never branches on it.
    bool spin_rising = false;
};

/// \brief The utility arm: its item, the loadout weapon behind it, the charge/cooldown the throw
///   timing runs on and the pouch (physics_world.hpp's stepArm and step()'s refill rule).
struct AgentArm {
    /// What the arm currently holds and would throw; see arm_item.hpp. Set at spawn to
    /// `armItemForWeapon(weapon)`; only a flag grab changes it (to `k_flag`), and a flag release
    /// restores `armItemForWeapon(weapon)` (physics/flag_step.hpp).
    ArmItem item = ArmItem::k_grenade;
    /// The arm's weapon from the loadout (`armWeapon(loadout)`): the throwable, the grapple, the
    /// protector or the weapon the arm fires. Set once at spawn, never changed by `step()`; what
    /// `spawnThrownProjectile` throws, what a placed ground mine carries, and what a flag release
    /// restores `item` from (`armItemForWeapon(weapon)`). Legal (what the wire decoder accepts):
    /// `fitsArmSlot(weapon)` (unbound/game/loadout.hpp) and `item` is either `k_flag` or
    /// `armItemForWeapon(weapon)` -- so an arm that throws (`k_grenade`) always holds an arm
    /// throwable, whose body is never `k_none`.
    weapon::WeaponType weapon = weapon::k_default_arm_throw;
    /// Time since a throw was committed, 0 = arm idle -- see physics_world.hpp's stepArm, which
    /// step() applies to advance this every tick independently of the slots (the hand weapon
    /// keeps firing while the arm charges).
    NanosecondI64 charge_ns = 0 * ns;
    /// The arm's own reload, independent of the slots' cooldowns.
    NanosecondI64 cooldown_remaining = 0 * ns;
    /// How many of `item` are ready to launch right now, out of `armCapacity(suit_type, item)`
    /// (weapon.hpp) -- the spawn factories set that count (value-initialised to 0 otherwise),
    /// decremented by a launch (stepArm's commit rule requires this > 0 to commit a charge at
    /// all), refilled sequentially by `refill_remaining_ns`.
    std::uint8_t items_ready{};
    /// Countdown to the next item's refill, 0 = not currently refilling -- see step()'s own
    /// per-tick refill rule (physics_world.cpp): starts at `armReloadNs(item)` (weapon.hpp) the
    /// tick `items_ready < armCapacity(suit_type, item)` and this reads 0; decays by dt otherwise;
    /// reaching 0 both grants the item (`items_ready += 1`) and leaves this at 0, so the very next
    /// tick starts the next refill if the pouch is still short -- n missing items take
    /// n * armReloadNs(item) in total.
    NanosecondI64 refill_remaining_ns = 0 * ns;
};

/// \brief The grappling hook's cord.
struct AgentGrapple {
    /// What the cord is attached to: `k_none` (no cord; `remaining_ns` alone may still draw the
    /// 1 s miss line), `k_world` (a structure or deployable: the fixed point `anchor`, immovable),
    /// `k_agent` (`target_id` is the hooked agent's `agent_id`; the anchor is its capsule
    /// centre), `k_flag` (`target_id` is the index into `WorldState::flags`; the anchor is the
    /// pole's midpoint). Set by stepWorld's cast, cleared by step()'s cut rule or
    /// applyGrappleTethers's detach rules (physics/grapple_step.hpp).
    GrappleTargetKind target = GrappleTargetKind::k_none;
    /// See `target`; meaningless (and 0) while `k_none`/`k_world`.
    std::uint64_t target_id = 0;
    /// The band's rest length: the centre-to-anchor distance at attach, rounded to mm. Below it
    /// the cord is slack; `grappleMaxLength(rest)` (physics/grapple_step.hpp) is the hard stop.
    /// 0 while `k_none`.
    std::int32_t rest_length_mm = 0;
    /// The cast's hit point (`k_world`), the target's live centre / pole midpoint (rewritten by
    /// `applyGrappleTethers` every tick while `k_agent`/`k_flag`), or the range end of a miss.
    /// Meaningful while `target != k_none` or `remaining_ns > 0`; both renderers draw the cord to
    /// it in either case (`grappleCordVisible`).
    Vec3Point<ExactLength> anchor;
    /// Time the post-miss cord stays drawn: set by stepWorld's cast to
    /// `weapon::describe(k_grapple).lifetime` (1s, also the k_flying_off
    /// duration) on a `k_miss` cast, to `Grapple::retract` (400ms) on a `k_ground` cast, 0 on a
    /// `k_attached` cast, decayed by dt to 0 every tick in step() otherwise -- reaching 0 clears
    /// `miss` to `k_none`.
    NanosecondI64 remaining_ns = 0 * ns;
    /// The rope's own bend points against solids between the owner and the far end, nearest the
    /// owner first (`bends[0]`) -- see `physics/grapple_step.hpp`'s `updateGrappleBends`. Entries
    /// at/past `bend_count` are meaningless and kept zeroed for a deterministic wire encoding.
    std::array<Vec3Point<ExactLength>, 2> bends{};
    /// Number of live entries in `bends`, `0..k_grapple_max_bends`. A wrap that would need a
    /// third bend cuts the cord instead (`updateGrappleBends`).
    std::uint8_t bend_count = 0;
    /// The post-cast presentation while `target == k_none` and `remaining_ns > 0`:
    /// `k_flying_off` for a `k_miss` cast, `k_retracting` for a `k_ground` cast, `k_none` once
    /// attached, cut, or the timer has run out. See `physics/grapple_pose.hpp`'s
    /// `grappleRopeGeometry`.
    GrappleMissKind miss = GrappleMissKind::k_none;
    /// The cast's own start point (the arm hand at cast time), rounded to mm -- the fixed end the
    /// k_flying_off cord flies away from (`grappleRopeGeometry`). Meaningless while
    /// `miss != k_flying_off`.
    Vec3Point<ExactLength> cast_origin;
};

/// \brief The melee slot's swing state (see physics_world.hpp's melee commit rule in step()).
/// \detail `swing_remaining_ns`: time left in the current swing, 0 = no swing out; decays by dt
///   each tick, reset to `meleeOf(...).swing` on a fresh commit. While positive, both the fire
///   rule and the arm's launch are locked, and both renderers draw the melee wedge from it and
///   `swing_yaw`/`swing_pitch` alone, so a joined client sees a remote swing without any event.
///   `cooldown_remaining`: the melee slot's own reload, independent of the slots' cooldowns;
///   decays by dt each tick, reset to `meleeCooldown(...)` on a fresh commit. `swing_yaw`/
///   `swing_pitch`: the input's view angles at the tick the current (or most recent) swing was
///   committed (same quantum convention as `PlayerInputState::view_yaw`/`view_pitch`, the pitch
///   CLAMPED to +/-pi/2) -- the wedge's facing and the tilt of its swing plane
///   (physics/weapon_pose.hpp's meleeSwingDirection/meleeSwingNormal), the same for
///   resolveMeleeHits and every renderer's meleeBladePose.
struct AgentMelee {
    NanosecondI64 swing_remaining_ns = 0 * ns;
    NanosecondI64 cooldown_remaining = 0 * ns;
    std::uint16_t swing_yaw = 0;
    std::int16_t swing_pitch = 0;
};

/// \brief The per-life inventory the loadout screen chose: the weapon in each inventory slot.
/// \detail `suit_type` plus `weapons` together ARE the player's loadout (see loadout.hpp's
///   Loadout); `k_none` marks an empty slot. Fixed for a life except for a server grant
///   (`GameServer::setAgentWeapons`); never mutated by step(). The arm's own weapon lives in
///   `AgentArm::weapon` (it rides every snapshot, addendum G4).
struct AgentLoadout {
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
};

/// \brief Everything the sim tracks for one agent (player or bot) across ticks, grouped by role --
///   the state WorldState::agents stores and stepWorld() advances for each agent every 100 Hz
///   tick.
/// \detail Every member rides the wire (serialization.cpp): the per-tick outputs of step() are not
///   state (`AgentStepOutput`), and neither is its debug breakdown (`PlayerDebugInfo`).
///   `agent_id` is the stable identity of this agent within the world (ego = 0); unlike a
///   position in the agents vector it survives add/remove, so ProjectileState::owner references
///   it. `projectiles_spawned` counts every projectile this agent ever spawned -- the low half of
///   each spawned round's deterministic id `(agent_id << 32) | projectiles_spawned`, bumped by
///   stepWorld on a spawn. `suit_type` picks the suit's tunables (suit::describe) and capsule
///   (suitCapsule). `team_id`: 0 = no team (FFA, and every mode with team_count == 0), a
///   numbered team in [1, k_max_teams], or the k_spectator_team sentinel (world/game_mode.hpp);
///   server-owned, and the damage path consults it.
struct PlayerState {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    suit::SuitType suit_type = suit::SuitType::k_light;
    std::uint64_t projectiles_spawned = 0;

    AgentLoadout loadout;
    AgentBody body;
    AgentVitals vitals;
    AgentSlots slots;
    AgentArm arm;
    AgentGrapple grapple;
    AgentMelee melee;
    AgentLook look;
};

/// \brief The weapon currently equipped by `s`: `s.weapons[s.slots.current]`.
/// \pre `s.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline weapon::WeaponType currentWeapon(PlayerState const& s) {
    return s.loadout.weapons[s.slots.current];
}

/// \brief Whether either renderer draws `s`'s grapple cord this tick: attached
///   (`s.grapple.target != k_none`) or the post-miss line still showing (`s.grapple.remaining_ns
///   > 0`). The cord runs from the arm's hand to `s.grapple.anchor` in both cases. Pure.
[[nodiscard]] inline bool grappleCordVisible(PlayerState const& s) {
    return s.grapple.target != GrappleTargetKind::k_none || s.grapple.remaining_ns > 0 * ns;
}

/// \brief Whether `state` is overcharged: `overcharge_remaining_ns > 0`. `step()`'s own arm gates
///   (physics_world.hpp) read `isOvercharged(prev)` -- the state at the START of a tick, so a tick
///   is wholly overcharged or not from `step()`'s point of view, and an agent that becomes
///   overcharged mid-tick (a dash, or a shock hit landed this same tick) only has its arm gated
///   from the NEXT tick on -- and while true the agent regenerates no energy and its arm is inert
///   for that tick: no grapple cast (an attached cord is cut unconditionally), no arm-slot weapon
///   fire (refused like an empty-cooldown press, cooldown untouched, no `FireEvent`), and no
///   grenade/mine/deployable/flag throw, split into the two ways a throw is denied: (a) a charge
///   NOT yet committed, or committed but still charging/waiting on release, is cancelled outright
///   (fed a charge of 0 into `stepArm`, never resumed once overcharge ends -- a genuinely fresh
///   charge must be committed); (b) a charge already committed and released on an EARLIER,
///   not-yet-overcharged tick, now mid-swing and due to spawn its projectile/deployable/flag-throw
///   on THIS overcharged tick, has that release itself suppressed too
///   (`AgentStepOutput::throw_released` forced false) -- the pouch/mine-slot cost was already paid
///   at that earlier commit and is never refunded, and the cooldown still counts down to 0 on its
///   own schedule regardless, but no projectile/deployable/flag ever spawns for the missed release.
///   Flag grab/return/capture (physics/flag_step.hpp's `resolveFlagTouches`) and the forced drop of
///   a carried flag
///   (`dropFlagsOfOverchargedCarriers`) are NOT gated through `step()`/`prev` at all: they run
///   later in `stepWorld`, after every agent's own `step()`, and read `isOvercharged` against that
///   POST-step (`next`) state instead -- so a carrier is dropped, and can neither grab nor return,
///   starting the very tick it becomes overcharged, one tick sooner than `step()`'s own prev-based
///   gates. Pure.
/// \todo ISSUE 26-09-07-18 Developer decisions: sidearm slots, grenade refill, own mines, throw
[[nodiscard]] constexpr bool isOvercharged(PlayerState const& state) {
    return state.vitals.overcharge_remaining_ns > 0 * ns;
}

}  // namespace unbound
