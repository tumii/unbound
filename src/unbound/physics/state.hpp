#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/sim_constants.hpp"  // k_shield_max_hitpoints only -- NOT the tuning
                                                  // knobs, so retuning never rebuilds state.hpp's
                                                  // many consumers (render/net/sync/app).
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"

namespace unbound {

// Debug/visualization only, not authoritative physics state: the
// force-vector breakdown from the most recent step(), in mm/s^2
// (ground_normal is a unit vector, not an acceleration). Pulled out of
// PlayerState itself (rather than flat fields there) so "what does the
// game actually need" and "what's only ever drawn as an overlay" are
// visibly two different things, even though the latter still rides along
// on the former for convenience.
struct PlayerDebugInfo {
    Vec3d gravity_accel;
    Vec3d movement_accel;  // GroundModeAccel or Ski*Accel's contribution, see movement.hpp
    Vec3d air_drag_accel;
    Vec3d thrust_accel;
    Vec3d net_accel;
    Vec3d ground_normal;
    double ground_height_mm = 0.0;  // ground height sampled at this tick's final position
};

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
    // or nullopt if never -- gates shield regen.
    std::optional<TickPoint> last_damage;
    // Which suit's tunables/dimensions this state belongs to -- the one
    // piece of "which entity is this" carried in the state itself: step()
    // is templated on the suit, but this state object alone flows on to
    // rendering and collision, which need to know how big this player's
    // capsule is.
    SuitType suit_type = SuitType::k_light;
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
    bool jetting = false;
    // Presentation flag: true when this tick's step() had ski friction actually
    // engaged (grounded, ski held, past the leg-drive gate) -- the "skiing
    // active" signal the renderer glows the capsule's bottom cap for. Set
    // deterministically from values step() already computes; never an input.
    bool skiing = false;
    // Which weapon is equipped and how charged each weapon's cooldown is
    // -- genuinely part of the player's state (same footing as
    // energy/armor), not a render-loop local: step() owns switching
    // (validated against the equipped suit's slots, see weapon.hpp's
    // weaponAvailableForSuit) and cooldown decay every tick, so the game
    // behaves identically regardless of render frame rate. melee is the
    // default since every suit always has that slot.
    WeaponType current_weapon = WeaponType::k_melee;
    // Indexed by static_cast<size_t>(WeaponType). The *active* weapon's
    // entry recovers at full speed each tick, the others at half speed
    // ("passive reload"), regardless of whether that weapon is even
    // available on the currently-equipped suit -- harmless to keep
    // decaying an unreachable slot's entry, simpler than special-casing.
    std::array<NanosecondI64, k_weapon_type_count> weapon_cooldown_remaining{};

    // Transient, recomputed fresh every tick (not durable state, same
    // spirit as `debug` below): true exactly when this tick's step()
    // decided a shot should be fired, with which weapon -- read once by
    // runPhysicsThread immediately after calling step() to actually spawn
    // the projectile (see projectile.hpp's spawnFiredProjectile), since
    // step() itself never touches the projectiles vector.
    bool fire_requested_this_tick = false;
    WeaponType fired_weapon = WeaponType::k_melee;

    /// Time since a throw was committed, 0 = arm idle -- see physics_world.hpp's stepArm, which
    /// step() applies to advance this every tick independently of current_weapon/
    /// weapon_cooldown_remaining above (the hand weapon keeps firing while the arm charges).
    NanosecondI64 arm_charge_ns = 0 * ns;
    /// The arm's own reload, independent of weapon_cooldown_remaining.
    NanosecondI64 arm_cooldown_remaining = 0 * ns;
    /// What the arm currently holds and would throw; see arm_item.hpp.
    ArmItem arm_item = ArmItem::k_grenade;
    /// Transient, recomputed fresh every tick (same spirit as fire_requested_this_tick): true
    /// exactly when this tick's step() decided a throw should launch, read once by stepWorld to
    /// spawn the thrown projectile (see projectile.hpp's spawnThrownProjectile).
    bool throw_requested_this_tick = false;

    // Transient, recomputed fresh every tick (same spirit as
    // fire_requested_this_tick): true when this tick's structure contact
    // refused a ski grab because the rebound was too hard to hold. Cosmetic
    // (HUD feedback) and locally predicted, so it never rides the wire.
    bool attach_refused = false;

    PlayerDebugInfo debug;
};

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
    // firer's own capsule center), i.e. the aim is a {base = ego, target =
    // aim_target} pair; the physics thread never touches camera/screen state.
    // (In full 3D the target generalizes to the crosshair ray's geometry hit.)
    Vec3Point<ExactLength> aim_target;
    bool fire_held = false;  // current mouse-down state, level for automatic weapons
    /// A fire request this tick (edge, for semi-auto weapons); the mapper's rising edge of
    /// fire_held.
    bool fire_pressed = false;
    /// The throw (arm) key level; no edge -- the sim's arm charge in PlayerState is the edge
    /// detector (see physics_world.hpp's stepArm), so a press mid-cooldown is naturally ignored
    /// rather than queued.
    bool throw_held = false;
    WeaponType desired_weapon = WeaponType::k_melee;  // whichever weapon-select key was most
                                                      // recently pressed; level, not edge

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
