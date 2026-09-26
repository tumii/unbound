#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/grapple_state.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/sim_constants.hpp"  // k_shield_max_hitpoints only -- NOT the tuning
                                                  // knobs, so retuning never rebuilds state.hpp's
                                                  // many consumers (render/net/sync/app).
#include "src/unbound/physics/weapon_table.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

/// \brief Debug/visualization only, not authoritative physics state: the force-vector breakdown
///   from the most recent step(), in mm/s^2 (ground_normal is a unit vector, not an acceleration).
/// \detail Pulled out of PlayerState itself (rather than flat fields there) so "what does the game
///   actually need" and "what's only ever drawn as an overlay" are visibly two different things,
///   even though the latter still rides along on the former for convenience.
struct PlayerDebugInfo {
    Vec3d gravity_accel;
    Vec3d movement_accel;  // GroundModeAccel or Ski*Accel's contribution, see movement.hpp
    Vec3d air_drag_accel;
    Vec3d thrust_accel;
    Vec3d net_accel;
    Vec3d ground_normal;
    double ground_height_mm = 0.0;  // ground height sampled at this tick's final position
    // Distance (mm) clearanceAlong found along the exhaust of a thrust-vectoring jet this tick,
    // or -1.0 when the thrust-vectoring branch didn't run or nothing was hit within
    // k_jet_ground_effect_range_mm. See physics/jet_ground_effect.hpp.
    double jet_clearance_mm = -1.0;
};

/// \brief Everything the sim tracks for one agent (player or bot) across ticks -- the state
///   WorldState::agents stores and stepWorld() advances for each agent every 100 Hz tick.
/// \detail Position/velocity/energy/shield/armor are the core physics numbers; the remaining fields
///   carry attachment/ski/weapon/arm/melee state needed to keep step() deterministic from the state
///   alone, plus fields recomputed fresh every tick (documented per field below). Which fields ride
///   the network wire is documented per field; see also serialization.cpp.
struct PlayerState {
    TickPoint timestamp = tickFromNanos(0);  // tick_index * 10ms, derived not wall-clock-sampled
    // Stable identity of this agent within the world (ego = 0; bots and,
    // later, networked players get their own). Unlike a position in the
    // agents vector, this survives add/remove -- so ProjectileState::owner
    // references it, not a vector index. Carried through step() unchanged.
    std::uint64_t agent_id = 0;
    // Count of projectiles this agent has ever spawned -- the low half of each
    // fired projectile's deterministic id ((agent_id << 32) |
    // projectiles_spawned), so ids never collide across owners and replay
    // identically from the input stream. stepWorld bumps it on fire; step()
    // carries it through.
    std::uint64_t projectiles_spawned = 0;
    Vec3Point<ExactLength> position;  // mm (typed authoritative affine point)
    // The center before this tick -- the other end of this tick's swept
    // path, set by step() to the pre-step position. Used by
    // resolveProjectileCollisions to sweep this agent's capsule against
    // fast projectiles (same role as ProjectileState::prev_position), which
    // is what lets *every* agent (ego + bots) be a projectile target
    // without threading a separate previous-state through.
    Vec3Point<ExactLength> prev_position;
    Vec3<ExactSpeed> velocity;   // mm/s (typed authoritative state)
    std::int32_t energy = 1000;  // energy pool units, see constants.hpp
    // Armor hitpoints -- never regenerates (per "csvs/unbound - numbers -
    // armors.csv": armor-regen is explicitly 0 for every suit). Damage
    // hits `shield` first; only the overflow reaches this.
    std::int32_t armor = 500;
    // Shield hitpoints -- genuinely suit-independent (the same CSV row
    // gives 500 for all three suits, unlike energy/armor), so this isn't
    // a suit accessor the way those are. Regen is gated by
    // `last_damage`: see shieldRegenRateHpPerSecond (physics_world.hpp).
    std::int32_t shield = k_shield_max_hitpoints;
    // Timestamp of the last tick any damage (shield or armor) was taken,
    // or nullopt if never -- gates shield regen. A fresh spawn's PlayerState is always
    // default-constructed (GameServer::resetAgent, app/session.hpp's makeSpawnState/
    // makeSpawnStateOnSurface never set this field themselves), so every respawned body starts at
    // nullopt regardless of what its previous life last held -- a new life never inherits a stale
    // regen gate from the one before it.
    std::optional<TickPoint> last_damage;
    // World yaw (core/angle.hpp convention: 0 = +x, increasing toward +y) of the horizontal
    // direction from this agent toward the source of the last damage it took -- meaningful only
    // while `last_damage` is set. Written by physics_world.hpp's recordDamageDirection, called
    // right after whichever applyDamage/applyArmorDamage call actually removed hitpoints; a source
    // whose horizontal offset is below 1 mm (directly overhead/underfoot) leaves this at its
    // previous value instead of snapping to an arbitrary bearing. Authoritative, rides the wire.
    std::uint16_t last_damage_yaw = 0;
    // Timestamp of the last tick this agent's SHIELD (not armor) absorbed > 0 hitpoints of
    // damage, or nullopt if never -- what render::shieldFlashAlpha (render/shield_flash.hpp)
    // reads to fade the world-space shield shell in from a block instead of leaving it
    // permanently drawn. Set only by applyDamage (physics_world.hpp) when the shield portion of
    // its removal is > 0; applyArmorDamage (melee) never touches it, since melee bypasses shield
    // entirely. Inert for the sim itself -- stepWorld never reads it, only overwrites it -- so a
    // predicting client can never mispredict physics off it. Authoritative, rides the wire. Same
    // fresh-spawn guarantee as last_damage above: a respawned body's PlayerState is always
    // default-constructed (nullopt), so a new life never flashes from a shield block its previous
    // life took.
    std::optional<TickPoint> last_shield_block;
    // Which suit's tunables/dimensions this state belongs to -- the one
    // piece of "which entity is this" carried in the state itself: step()
    // is templated on the suit, but this state object alone flows on to
    // rendering and collision, which need to know how big this player's
    // capsule is.
    suit::SuitType suit_type = suit::SuitType::k_light;
    // Which team this agent plays for: 0 = no team (FFA, and every mode with
    // team_count == 0), otherwise a numbered team in [1, k_max_teams], or the
    // k_spectator_team sentinel (world/game_mode.hpp). The server owns it and
    // it rides the snapshot, because the damage path consults it -- a client
    // that dropped it would mispredict a friendly shot.
    std::uint8_t team_id = 0;
    bool grounded = false;
    // Skiable-structure attachment latch: true when last tick's step()
    // classified a structure face as support (a roof stood on, a pipe wall
    // carved). Feeds the support hysteresis (surface_contact.hpp) so a face
    // doesn't flicker at the classification boundary. Authoritative movement
    // state -- a predicted client that dropped it on applySnapshot would
    // mispredict the reconcile, so it rides the wire (unlike WorldState::
    // constraint, which is session-constant). See serialization.cpp.
    bool structure_supported = false;
    // Shaft-wall attachment latch: the same thing for a map wall cell (a
    // vertical face lining a shaft, ridden by its baked horizontal normal), kept
    // apart from structure_supported so neither subsystem's hysteresis widens
    // the other's band. At most one of the two is set in a tick. Authoritative
    // movement state, so it rides the wire for the same reason.
    bool wall_supported = false;
    // The outward normal of the structure or shaft-wall face this agent was
    // attached to last tick -- meaningful only when `structure_supported` or
    // `wall_supported`. Names the frame the ride is in, so a continued ride is
    // judged by whether the attachment can
    // hold it (physics_world.hpp's requiredAttachPull) rather than by any angle
    // cap, while a fresh grab still refuses an overhang. Quantized
    // (k_attach_normal_scale) so it is authoritative fixed-point state and rides
    // the wire; a client that dropped it would mispredict the reconcile just as
    // it would for `structure_supported`.
    Vec3<double> attach_normal{};
    // Fixed-point remainder of the energy-fed edge-hold drain, in thousandths of
    // an energy unit ([0,1000)). The per-tick hold cost is fractional; carrying
    // the sub-unit remainder here is what stops it truncating to a free hold.
    // Authoritative movement state -- rides the wire like structure_supported;
    // a predicted client that dropped it would undercharge the hold and
    // mispredict the reconcile. See serialization.cpp.
    std::int32_t edge_hold_drain_millis = 0;
    /// Fixed-point remainder of the flat per-tick jet drain, same thousandths-of-an-energy-unit
    /// scale as `edge_hold_drain_millis` but its own accumulator (the flat jet drain and a
    /// `jet_hold` leveling cost can both land on the same tick, unlike edge-hold vs. jet-hold).
    /// Without it, `energyDrainPerSecond() * dt_seconds` truncating to an integer every tick
    /// loses a fractional remainder whenever that product is not exactly whole, so the pool can
    /// stop short of exactly 0 instead of the real, reachable zero the initiate/continue split in
    /// physics_world.hpp's `step()` relies on. Authoritative, rides the wire like
    /// `edge_hold_drain_millis`.
    std::int32_t jet_drain_millis = 0;
    /// Whether this tick's step() actually applied jet thrust -- doubles as the "was jetting last
    /// tick" bit `step()`'s initiate/continue split reads: a tick that CONTINUES an already-firing
    /// burn only needs `energy > 0`, while a tick that would INITIATE a fresh one needs a full
    /// `k_jet_initiate_ms` worth of energy at the suit's own drain rate (physics_world.hpp) --
    /// this field is what tells step() which of the two tests applies. Authoritative, rides the
    /// wire; a predicted client that dropped it would misjudge which gate the next tick faces and
    /// mispredict the reconcile.
    bool jetting = false;
    /// Ticks left of the dash flash: set to k_dash_flash_ticks (physics/jet_ground_effect.hpp)
    /// on the tick a dash impulse is applied, decremented by 1 per tick down to 0 otherwise.
    /// Presentation reads it (Phase B's brighter dash flame); the sim itself never branches on
    /// it. Authoritative, rides the wire.
    std::uint8_t dash_flash_ticks = 0;
    /// Time left before this agent may trigger another jump, 0 = ready -- set to
    /// `k_jump_min_interval` (physics/suit.hpp) the tick a jump actually fires, decayed by dt
    /// every tick otherwise (including while airborne or held), same shape as
    /// `melee_cooldown_remaining`. `step()`'s jump gate additionally requires this at or below 0,
    /// so a `jump_pressed` press while it is still running is silently ignored, not queued --
    /// PLAN-night10-ski-jump-exploit fix round 2: closes the ski+direction+jump-spam speed exploit
    /// the directional top-up alone left open (repeated landings were minting horizontal speed that
    /// neither ski friction nor leg drive claws back at speed, only air drag over time -- see
    /// `physics_world.cpp`'s own jump-impulse comment and `suit.hpp`'s `k_jump_min_interval` for
    /// the measurement). A fresh spawn's PlayerState is always
    /// default-constructed (see `last_shield_block`'s own comment for the guarantee), so a
    /// respawned body never inherits a stale cooldown from its previous life and its first jump is
    /// always immediate. Authoritative, rides the wire.
    NanosecondI64 jump_cooldown_remaining = 0 * ns;
    // Presentation flag: true when this tick's step() had ski friction actually
    // engaged (grounded, ski held, past the leg-drive gate) -- the "skiing
    // active" signal the renderer glows the capsule's bottom cap for. Set
    // deterministically from values step() already computes; never an input.
    bool skiing = false;
    // This player's inventory: `suit_type` above plus `weapons` together ARE the player's
    // loadout (see loadout.hpp's Loadout) -- k_none marks an empty slot. Set once at spawn
    // (GameHost validates the requested Loadout, see server/game_host.hpp) and never mutated by
    // step() itself.
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
    // Which inventory slot is currently equipped -- genuinely part of the player's state (same
    // footing as energy/armor), not a render-loop local: step() owns switching and cooldown decay
    // every tick, so the game behaves identically regardless of render frame rate. Slot 0 (melee)
    // is the default since every loadout always fills it.
    std::uint8_t current_slot = 0;
    /// The slot equipped before the most recent slot change (equal to `current_slot` until the
    /// first change). Presentation reads it for the swap animation (weapon_pose.hpp's
    /// `weaponBoxPoses`); the sim never branches on it. Authoritative, rides the wire.
    std::uint8_t previous_slot = 0;
    /// Ticks left of the swap animation: set to `weapon_shape.hpp`'s `k_slot_switch_ticks` on the
    /// tick `current_slot` changes, decremented by 1 per tick down to 0 otherwise. Presentation
    /// only, like `dash_flash_ticks`. Authoritative, rides the wire.
    std::uint8_t slot_switch_ticks = 0;
    // Indexed by InventorySlot. The *equipped* slot's entry recovers at full speed each tick, the
    // others at half speed ("passive reload"), regardless of whether that slot is even occupied --
    // harmless to keep decaying an empty slot's entry, simpler than special-casing.
    std::array<NanosecondI64, k_inventory_slot_count> slot_cooldown_remaining{};
    /// PLAN-impaler: rounds left in each slot's magazine, indexed by `InventorySlot` like
    /// `slot_cooldown_remaining` -- 0 for a slot whose weapon isn't a magazine weapon
    /// (`magazineRounds(weapons[i]) == 0`), stamped to `magazineRounds(weapons[i])` at
    /// spawn and on a loadout change. See `physics/physics_world.hpp`'s `stepMagazine` for the
    /// per-tick rule. Authoritative, rides the wire.
    std::array<std::uint8_t, k_inventory_slot_count> magazine_rounds{};
    /// PLAN-impaler: time left until each slot's magazine is fully reloaded, 0 = not currently
    /// reloading (and meaningless while `magazineRounds(weapons[i]) == 0`, which stays 0
    /// forever). Authoritative, rides the wire.
    std::array<NanosecondI64, k_inventory_slot_count> magazine_reload_remaining{};

    // Transient, recomputed fresh every tick (not durable state, same
    // spirit as `debug` below): true exactly when this tick's step()
    // decided a shot should be fired, with which weapon -- read once by
    // runPhysicsThread immediately after calling step() to actually spawn
    // the projectile (see projectile.hpp's spawnFiredProjectile), since
    // step() itself never touches the projectiles vector.
    bool fire_requested_this_tick = false;
    weapon::WeaponType fired_weapon = weapon::WeaponType::k_melee;

    /// Time since a throw was committed, 0 = arm idle -- see physics_world.hpp's stepArm, which
    /// step() applies to advance this every tick independently of current_slot/
    /// slot_cooldown_remaining above (the hand weapon keeps firing while the arm charges).
    NanosecondI64 arm_charge_ns = 0 * ns;
    /// The arm's own reload, independent of slot_cooldown_remaining.
    NanosecondI64 arm_cooldown_remaining = 0 * ns;
    /// What the arm currently holds and would throw; see arm_item.hpp. Set at spawn to
    /// `armItemForWeapon(arm_weapon)`; only a flag grab changes it (to `k_flag`), and a flag
    /// release restores `armItemForWeapon(arm_weapon)` (physics/flag_step.hpp).
    ArmItem arm_item = ArmItem::k_grenade;
    /// The arm's weapon from the loadout (`armWeapon(loadout)`): the throwable, the grapple, the
    /// protector or the weapon the arm fires. Set once at spawn, never changed by `step()`; what
    /// `spawnThrownProjectile` throws, what a placed ground mine carries, and what a flag release
    /// restores `arm_item` from (`armItemForWeapon(arm_weapon)`). Authoritative, rides the wire.
    /// Legal (what the wire decoder accepts): `fitsArmSlot(arm_weapon)` (physics/loadout.hpp) and
    /// `arm_item` is either `k_flag` or `armItemForWeapon(arm_weapon)` -- so an arm that throws
    /// (`k_grenade`) always holds an arm throwable, whose body is never `k_none`.
    weapon::WeaponType arm_weapon = weapon::k_default_arm_throw;
    /// How many of `arm_item` are ready to launch right now, out of `armCapacity(suit_type,
    /// arm_item)` (weapon.hpp) -- spawns at that count, decremented by a launch (stepArm's
    /// commit rule below requires this > 0 to commit a charge at all), refilled sequentially by
    /// `grenade_reload_remaining_ns`. Authoritative, rides the wire.
    std::uint8_t grenades_ready = 3;
    /// Countdown to the next item's refill, 0 = not currently refilling -- see step()'s own
    /// per-tick refill rule (physics_world.cpp): starts at `armReloadNs(arm_item)` (weapon.hpp)
    /// the tick `grenades_ready < armCapacity(suit_type, arm_item)` and this reads 0; decays by
    /// dt otherwise; reaching 0 both grants the item (`grenades_ready += 1`) and leaves this at
    /// 0, so the very next tick starts the next refill if the pouch is still short -- n missing
    /// items take n * armReloadNs(arm_item) in total. Authoritative, rides the wire.
    NanosecondI64 grenade_reload_remaining_ns = 0 * ns;
    /// Transient, recomputed fresh every tick (same spirit as fire_requested_this_tick): true
    /// exactly on the tick the arm's own throw swing finishes (physics/arm_pose.hpp's
    /// `ArmPhase::k_throw` reaching progress 1, hand at `throwOrigin`) -- NOT the earlier tick the
    /// throw was committed (`arm_cooldown_remaining` set to `armFireCooldownNs(arm_item)`); see
    /// physics_world.cpp's `arm_releases_this_tick` (2026-09-07 art-critic fix round 1: the
    /// thrown object's departure must coincide with the hand visibly arriving at its release
    /// pose, not precede it). Read once by stepWorld to spawn the thrown projectile or place the
    /// deployable (see projectile.hpp's spawnThrownProjectile, world_step.cpp's `armPlaces`
    /// branch).
    bool throw_requested_this_tick = false;

    /// What the cord is attached to: `k_none` (no cord; `grapple_remaining_ns` alone may still
    /// draw the 1 s miss line), `k_world` (a structure or deployable: the fixed point
    /// `grapple_anchor`, immovable), `k_agent` (`grapple_target_id` is the hooked agent's
    /// `agent_id`; the anchor is its capsule centre), `k_flag` (`grapple_target_id` is the index
    /// into `WorldState::flags`; the anchor is the pole's midpoint). Set by stepWorld's cast,
    /// cleared by step()'s cut rule or applyGrappleTethers's detach rules
    /// (physics/grapple_step.hpp). Authoritative, rides the wire.
    GrappleTargetKind grapple_target = GrappleTargetKind::k_none;
    /// See `grapple_target`; meaningless (and 0) while `k_none`/`k_world`. Authoritative, rides
    /// the wire.
    std::uint64_t grapple_target_id = 0;
    /// The band's rest length: the centre-to-anchor distance at attach, rounded to mm. Below it
    /// the cord is slack; `grappleMaxLength(rest)` (physics/grapple_step.hpp) is the hard stop.
    /// 0 while `k_none`. Authoritative, rides the wire.
    std::int32_t grapple_rest_length_mm = 0;
    /// The cast's hit point (`k_world`), the target's live centre / pole midpoint (rewritten by
    /// `applyGrappleTethers` every tick while `k_agent`/`k_flag`), or the range end of a miss.
    /// Meaningful while `grapple_target != k_none` or `grapple_remaining_ns > 0`; both renderers
    /// draw the cord to it in either case (`grappleCordVisible`). Authoritative, rides the wire.
    Vec3Point<ExactLength> grapple_anchor;
    /// Time the post-miss cord stays drawn: set by stepWorld's cast to
    /// `weapon::describe(k_grapple).lifetime` (1s, PLAN-grapple-rope: also the k_flying_off
    /// duration) on a `k_miss` cast, to `Grapple::retract` (400ms) on a `k_ground` cast, 0 on a
    /// `k_attached` cast, decayed by dt to 0 every tick in step() otherwise -- reaching 0 clears
    /// `grapple_miss` to `k_none`. Authoritative, rides the wire.
    NanosecondI64 grapple_remaining_ns = 0 * ns;
    /// The rope's own bend points against solids between the owner and the far end, nearest the
    /// owner first (`grapple_bends[0]`) -- see `physics/grapple_step.hpp`'s `updateGrappleBends`.
    /// Entries at/past `grapple_bend_count` are meaningless and kept zeroed for a deterministic
    /// wire encoding. Authoritative, rides the wire.
    std::array<Vec3Point<ExactLength>, 2> grapple_bends{};
    /// Number of live entries in `grapple_bends`, `0..k_grapple_max_bends`. A wrap that would
    /// need a third bend cuts the cord instead (`updateGrappleBends`). Authoritative, rides the
    /// wire.
    std::uint8_t grapple_bend_count = 0;
    /// The post-cast presentation while `grapple_target == k_none` and `grapple_remaining_ns >
    /// 0`: `k_flying_off` for a `k_miss` cast, `k_retracting` for a `k_ground` cast, `k_none`
    /// once attached, cut, or the timer has run out. See `physics/grapple_pose.hpp`'s
    /// `grappleRopeGeometry`. Authoritative, rides the wire.
    GrappleMissKind grapple_miss = GrappleMissKind::k_none;
    /// The cast's own start point (the arm hand at cast time), rounded to mm -- the fixed end the
    /// k_flying_off cord flies away from (`grappleRopeGeometry`). Meaningless while
    /// `grapple_miss != k_flying_off`. Authoritative, rides the wire.
    Vec3Point<ExactLength> grapple_cast_origin;
    /// Transient, recomputed fresh every tick (same spirit as throw_requested_this_tick): true
    /// exactly when this tick's step() launched the grapple (`arm_item == ArmItem::k_grapple`),
    /// read once by stepWorld to cast the hook (see physics/grapple.hpp's grappleCast). Never
    /// serialised.
    bool grapple_requested_this_tick = false;

    // Transient, recomputed fresh every tick (same spirit as
    // fire_requested_this_tick): true when this tick's structure contact
    // refused a ski grab because the rebound was too hard to hold. Cosmetic
    // (HUD feedback) and locally predicted, so it never rides the wire.
    bool attach_refused = false;

    /// Time left in the current melee swing, 0 = no swing out -- see physics_world.hpp's
    /// melee commit rule in step(): decays by dt each tick, reset to meleeOf(...).swing on a
    /// fresh commit. While positive, both the fire rule and the arm's launch are locked (step())
    /// and both renderers draw the melee wedge from this and melee_swing_yaw/melee_swing_pitch
    /// alone, so a joined client sees a remote swing without any event. Authoritative, rides the
    /// wire.
    NanosecondI64 melee_swing_remaining_ns = 0 * ns;
    /// The melee slot's own reload, independent of slot_cooldown_remaining -- decays by dt each
    /// tick, reset to meleeCooldown(...) on a fresh commit. Authoritative, rides the wire.
    NanosecondI64 melee_cooldown_remaining = 0 * ns;
    /// The input's view_yaw at the tick the current (or most recent) swing was committed -- the
    /// wedge's facing, so every client draws the identical arc regardless of the ego's current
    /// look direction. Authoritative, rides the wire.
    std::uint16_t melee_swing_yaw = 0;
    /// The input's view_pitch at the tick the current (or most recent) swing was committed, same
    /// quantum convention as PlayerInputState::view_pitch (core/angle.hpp's pitchFromQuantum,
    /// CLAMPED to +/-pi/2) -- alongside melee_swing_yaw, tilts the swing plane
    /// (physics/weapon_pose.hpp's meleeSwingDirection/meleeSwingNormal) the same way for
    /// resolveMeleeHits and every renderer's meleeBladePose, so a joined client sees the identical
    /// tilted wedge. Authoritative, rides the wire.
    std::int16_t melee_swing_pitch = 0;
    /// Transient, recomputed fresh every tick (same spirit as fire_requested_this_tick): true
    /// exactly when this tick's step() committed a new melee swing, read once by stepWorld's
    /// resolveMeleeHits to resolve this attacker's arc. Never rides the wire.
    bool melee_requested_this_tick = false;
    /// Transient, recomputed fresh every tick (same spirit as melee_requested_this_tick): the armor
    /// hitpoints this tick's step() demands for the surface impacts it resolved,
    /// `impactHitpoints(armorMax, sum of surfaceImpactEnergy over every impact resolution this
    /// tick)` (physics/impact_damage.hpp); 0 when none, and 0 on every step() path that resolves no
    /// impact. Applied (and turned into a DamageEvent) by stepWorld. Never rides the wire.
    std::int32_t impact_hitpoints_this_tick = 0;

    /// The input's view angles at this tick (`PlayerInputState::view_yaw`/`view_pitch`, same
    /// units), copied verbatim by step() -- including for a held body, via heldInput -- so every
    /// client draws a remote agent's weapon, thrusters and arm facing where it looks (the
    /// renderers' `aimDirFromViewAngles`). Authoritative, rides the wire, never read by the sim.
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;

    /// Remaining spawn hold: while > 0 this body is materialising -- frozen in place, invulnerable,
    /// every command but the weapon-slot selection ignored (physics_world.hpp step / applyDamage).
    /// Set by the spawn factory from the session's respawn delay, counted down by step(), 0 for a
    /// live body. Rides the wire (a predicting client must agree on when the hold ends).
    NanosecondI64 spawn_hold_remaining_ns = 0 * ns;

    /// Time this agent stays overcharged, 0 = not
    /// overcharged -- decays by dt each tick in step(), which skips ONLY the not-jetting regen
    /// line while this is positive (jet/edge-hold drain are unaffected) and, while positive at the
    /// START of a tick (see `isOvercharged`), makes the arm inert for that whole tick. Raised to
    /// `k_overcharge_ns` by: a landing shock hit, whether a direct hit
    /// (`resolveProjectileCollisions`) or a splash (`applyExplosionForce`) -- see
    /// `weapon::PayloadType::k_shock` -- taking the max of itself and
    /// `k_overcharge_ns` (never lowered by a hit); or the agent's OWN dash (`step()`), which raises
    /// it to at least the suit's `dashOverchargeNs()` (never lowering it). Authoritative, rides the
    /// wire.
    NanosecondI64 overcharge_remaining_ns = 0 * ns;

    PlayerDebugInfo debug;
};

/// \brief The weapon currently equipped by `s`: `s.weapons[s.current_slot]`.
/// \pre `s.current_slot < k_inventory_slot_count`.
[[nodiscard]] inline weapon::WeaponType currentWeapon(PlayerState const& s) {
    return s.weapons[s.current_slot];
}

/// \brief Whether either renderer draws `s`'s grapple cord this tick: attached
///   (`s.grapple_target != k_none`) or the post-miss line still showing (`s.grapple_remaining_ns
///   > 0`). The cord runs from the arm's hand to `s.grapple_anchor` in both cases. Pure.
[[nodiscard]] inline bool grappleCordVisible(PlayerState const& s) {
    return s.grapple_target != GrappleTargetKind::k_none || s.grapple_remaining_ns > 0 * ns;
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
///   on THIS overcharged tick, has that release itself suppressed too (`throw_requested_this_tick`
///   forced false) -- the pouch/mine-slot cost was already paid at that earlier commit and is
///   never refunded, and the cooldown still counts down to 0 on its own schedule regardless, but
///   no projectile/deployable/flag ever spawns for the missed release. Flag grab/return/capture
///   (physics/flag_step.hpp's `resolveFlagTouches`) and the forced drop of a carried flag
///   (`dropFlagsOfOverchargedCarriers`) are NOT gated through `step()`/`prev` at all: they run
///   later in `stepWorld`, after every agent's own `step()`, and read `isOvercharged` against that
///   POST-step (`next`) state instead -- so a carrier is dropped, and can neither grab nor return,
///   starting the very tick it becomes overcharged, one tick sooner than `step()`'s own prev-based
///   gates. Pure.
[[nodiscard]] constexpr bool isOvercharged(PlayerState const& state) {
    return state.overcharge_remaining_ns > 0 * ns;
}

/// \brief One agent's sampled input for one tick -- what KeyMapper produces and stepWorld() reads
///   to advance PlayerState.
/// \detail Fields already resolved to sim-level commands (jets/jump/ski/attach/dash/fire/melee/
///   throw/slot-select), not raw keys, plus the quantized aim/view angles -- documented per field
///   below (edge vs. level, and which sim mode each is consumed in).
struct PlayerInputState {
    TickPoint timestamp = tickFromNanos(0);
    bool move_left = false;
    bool move_right = false;
    // Second movement axis, consumed only in the unclamped (free-heading) sim
    // mode (see MovementConstraint): accelerate
    // forward/back along the input's view_yaw heading. In clamped (slice) mode
    // the sim ignores both -- the heading is the slice direction, and movement
    // is the 1D left/right pair above -- so sampling them is behavior-neutral
    // today.
    bool move_forward = false;
    bool move_back = false;
    /// Jets on this tick, per the mapper's elemental+composite expansion (input/keymap.hpp); the
    /// sim still requires energy > 0 to actually apply thrust.
    bool jet_held = false;
    /// Vertical thrust component while jetting, in {-1, 0, +1}: the thrust vector the sim resolves
    /// is (move_x, move_f, thrust_z) in the ego frame, exactly where dir_z fed thrust vectoring and
    /// the dash direction before the key mapper existed.
    std::int8_t thrust_z = 0;
    /// A jump request this tick (already an edge, detected by the mapper); the sim jumps only if
    /// grounded.
    bool jump_pressed = false;
    /// Skis engaged: friction minimisation and the leg-drive gate.
    bool ski_held = false;
    /// Wants attachment to a skiable face: a fresh grab and a continued ride both read this.
    bool attach_held = false;
    /// A dash request this tick (already an edge: a jet-key double-tap within the mapper's
    /// dash_double_tap_window); the sim ignores it when the thrust vector is zero or energy is
    /// short.
    bool dash_pressed = false;

    // The world-space point the crosshair is aimed at (the "target"),
    // computed main-thread-side from camera+slice each frame (screenToWorld,
    // render/renderer.hpp). Fixed-point (mm) so it serializes exactly and both
    // client and server use the identical point -- pixel-perfect, with no trig.
    // The fire *direction* is derived at spawn as normalize(aim_target - the
    // ACTUAL spawn position, i.e. the muzzle/throw origin) -- NOT the firer's
    // own capsule center -- so the shot's trajectory passes through aim_target
    // despite leaving from a muzzle/throw origin offset from the eye line
    // (physics/projectile.hpp's spawnFiredProjectile/spawnThrownProjectile).
    // The capsule-center-relative direction is still used to place that muzzle/
    // throw origin itself, and as the fallback when aim_target is degenerate
    // relative to the spawn position. The aim is a {base = ego, target =
    // aim_target} pair either way; the physics thread never touches
    // camera/screen state. (In full 3D the target generalizes to the
    // crosshair ray's geometry hit.)
    Vec3Point<ExactLength> aim_target;
    bool fire_held = false;  // current mouse-down state, level for automatic weapons
    /// A fire request this tick (edge, for semi-auto weapons); the mapper's rising edge of
    /// fire_held.
    bool fire_pressed = false;
    /// A melee (E, "always ready") request this tick -- edge, the mapper's rising edge of the
    /// bound key. step()'s melee commit rule also treats fire_pressed as a melee request when the
    /// melee slot is equipped (LMB with the blade in hand swings too), so this is the ADDITIONAL
    /// direct-use shortcut, not the only way to swing.
    bool melee_pressed = false;
    /// PLAN-impaler: a manual-reload (R) request this tick -- edge, the mapper's rising edge of
    /// the bound key. Only meaningful for the equipped slot, and only while it holds a magazine
    /// weapon with rounds short of a full magazine and no reload already running (see
    /// `physics/physics_world.hpp`'s `stepMagazine`) -- a press at any other time is a no-op, not
    /// queued.
    bool reload_pressed = false;
    /// The throw (arm) key level; no edge -- the sim's arm charge in PlayerState is the edge
    /// detector (see physics_world.hpp's stepArm), so a press mid-cooldown is naturally ignored
    /// rather than queued.
    bool throw_held = false;
    /// Which inventory slot the player wants equipped: whichever slot-select key/cycle was most
    /// recently resolved to; level, not edge. `step()` only switches when this names an occupied
    /// slot (`< k_inventory_slot_count` and `weapons[desired_slot] != k_none`).
    std::uint8_t desired_slot = 0;

    // Quantized look/heading angles, sampled at the tick boundary like the
    // rest of input (plain integers -- no mp-units on the wire). Convention
    // (see core/angle.hpp): a full circle == 65536 units, so a quarter turn
    // (90 deg) is 16384 units.
    //
    // view_yaw: uint16 "turns", 1/65536 of a full circle. Unsigned so
    // wraparound at 0/2*pi is free (modular uint16 overflow) -- no clamping,
    // every bit pattern is a valid heading.
    std::uint16_t view_yaw = 0;
    // view_pitch: int16 "turns", same unit as yaw but signed and CLAMPED to
    // [-16384, +16384] (i.e. +/-90 deg / +/-quarter turn) -- looking straight
    // down/up is the limit; values never wrap.
    std::int16_t view_pitch = 0;
};

}  // namespace unbound
