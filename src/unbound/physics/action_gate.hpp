#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/agent_action.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/world/map_data.hpp"

// The gates step() judges each action kind by, the LaunchBasis derivations every spawn goes
// through, and the spawn from a basis -- one set of rules both the deciding path (intents) and
// the applying path (authored actions) call, so the two cannot drift.
namespace unbound {

/// \brief The dash gate: some direction is asked for (any `thrust` component nonzero) and the
///   author's START-of-tick energy covers its suit's `dash_energy_cost`.
[[nodiscard]] bool dashGate(PlayerState const& prev, std::array<std::int8_t, 3> const& thrust);

/// \brief The jump gate: the body is on the ground and not jetting this tick
///   (`grounded_not_jetting`) and the jump cooldown, already decayed by this tick, is at or below
///   0.
[[nodiscard]] bool jumpGate(bool grounded_not_jetting, NanosecondI64 decayed_jump_cooldown);

/// \brief The slot-switch gate: `slot` names an inventory slot (`< k_inventory_slot_count`) whose
///   weapon is not `k_none` and that is not `prev.slots.current`.
[[nodiscard]] bool slotSwitchGate(PlayerState const& prev, std::uint8_t slot);

/// \brief The melee gate: the melee cooldown, already decayed by this tick, is at or below 0 and
///   the START-of-tick energy covers the melee weapon's `energy_cost` (0 for the blade).
[[nodiscard]] bool meleeGate(PlayerState const& prev, NanosecondI64 decayed_melee_cooldown);

/// \brief Everything the fire gate reads besides the request itself, computed by step() before it.
struct FireGateInputs {
    bool melee_locks_weapons = false;          ///< a melee swing is out this tick
    bool arm_slot_overcharge_blocked = false;  ///< overcharged with the arm slot equipped
    NanosecondI64 slot_cooldown = 0 * ns;      ///< the slot's cooldown after this tick's decay
    bool railgun_has_ammo = true;              ///< not the railgun, or its pouch is not empty
    bool magazine_can_fire = true;             ///< `stepMagazine`'s `can_fire` for the slot
};

/// \brief The fire gate (the request itself -- the held level for an automatic weapon, the press
///   edge otherwise, or an authored `k_fire` -- is the caller's): no melee lock, not an
///   overcharge-blocked arm slot, cooldown at or below 0, railgun ammo, magazine can fire.
[[nodiscard]] bool fireGate(FireGateInputs const& inputs);

/// \brief The grapple-cut gate: the arm holds the grapple and its cord is attached.
[[nodiscard]] bool grappleCutGate(PlayerState const& prev);

/// \brief The arm-throw gate: the throw swing reaches its release this tick -- `prev`'s arm
///   cooldown is above `armFireCooldownNs(item) - k_arm_throw_swing_ns` and `next_cooldown` (this
///   tick's) is at or below it but still positive -- the item is not the grapple, and the author
///   is not overcharged at the START of the tick.
[[nodiscard]] bool armThrowGate(PlayerState const& prev, NanosecondI64 next_cooldown);

/// \brief The basis a hand-weapon shot of `author` toward `aim_target` leaves from: `origin` the
///   held weapon's muzzle (`muzzlePoint(author, spawnAimDirection(author, aim_target,
///   author.look.view_yaw, constraint))`, rounded to mm), `aim_target`, `shooter_velocity` the
///   author's velocity, `yaw`/`pitch` the author's view.
/// \pre `currentWeapon(author)` is a projectile weapon.
[[nodiscard]] LaunchBasis fireLaunchBasis(PlayerState const& author,
                                          Vec3Point<ExactLength> aim_target,
                                          MovementConstraint const& constraint);

/// \brief As `fireLaunchBasis`, for a thrown arm projectile: `origin` is `throwOrigin` along the
///   same capsule-relative aim direction.
[[nodiscard]] LaunchBasis throwLaunchBasis(PlayerState const& author,
                                           Vec3Point<ExactLength> aim_target,
                                           MovementConstraint const& constraint);

/// \brief The basis a flag throw of `author` leaves from: `origin` =
///   `throwOrigin(author, aimDirFromViewAngles(author))` rounded to mm, `aim_target`,
///   `shooter_velocity` the author's velocity, `yaw`/`pitch` the author's view.
[[nodiscard]] LaunchBasis flagThrowLaunchBasis(PlayerState const& author,
                                               Vec3Point<ExactLength> aim_target);

/// \brief The basis a grapple cast of `author` leaves from: `origin` =
///   `grappleMuzzlePoint(author, aimDirFromViewAngles(author))` rounded to mm, `aim_target`,
///   `shooter_velocity` the author's velocity, `yaw`/`pitch` the author's view.
[[nodiscard]] LaunchBasis grappleLaunchBasis(PlayerState const& author,
                                             Vec3Point<ExactLength> aim_target);

/// \brief The basis a placement of `kind` by `author` uses: `origin` = `deployPlacement(author,
///   aim_target, view_yaw, map, kind)` (the placed centre), `aim_target`, `shooter_velocity` the
///   author's velocity, `yaw` = `view_yaw`, `pitch` the author's view pitch.
[[nodiscard]] LaunchBasis placementLaunchBasis(PlayerState const& author,
                                               Vec3Point<ExactLength> aim_target,
                                               std::uint16_t view_yaw, GameMap const& map,
                                               DeployableKind kind);

/// \brief The direction a basis launches along from its own origin: toward `basis.aim_target`,
///   or `aimDirFromYawPitch(basis.yaw, basis.pitch)` (the author's view) when the aim point lies
///   within 1 mm of the origin. The flag throw's and the grapple cast's direction.
[[nodiscard]] Vec3<double> basisViewAimDirection(LaunchBasis const& basis);

/// \brief The projectile a spawning action produces for pellet `pellet_index`: position =
///   `basis.origin`; velocity = `basis.shooter_velocity` plus the launch speed of the weapon
///   (`author.loadout.weapons[action.slot]` for `k_fire`, `author.arm.weapon` for `k_arm_throw`)
///   along normalize(basis.aim_target - basis.origin), rotated by the pellet pattern
///   (`k_shotgun_pattern[pellet_index]`); `weapon` that weapon; `damage_percent` its table value;
///   `spawn_timestamp` = `action.tick`; `id` = `action.first_projectile_id + pellet_index`;
///   `owner`/`owner_team` the author's id and team.
/// \detail Degenerate aim -- the aim point within `k_degenerate_aim_from_spawn_mm` of the origin,
///   or behind it along the fallback -- launches along the fallback direction instead: the
///   capsule-centre-relative `spawnAimDirection(author, basis.aim_target, basis.yaw, constraint)`,
///   exactly as the deciding path's own spawn.
/// \pre `action.kind` is `k_fire` (with a projectile weapon in `action.slot`) or a projectile
///   `k_arm_throw` (`author.arm.weapon` flies); `pellet_index` is below that weapon's pellets.
[[nodiscard]] ProjectileState spawnFromBasis(PlayerState const& author, AgentAction const& action,
                                             std::size_t pellet_index,
                                             MovementConstraint const& constraint);

}  // namespace unbound
