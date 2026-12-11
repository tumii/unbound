/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

/// \file
/// \brief The gates step() judges each action kind by, the LaunchBasis derivations every spawn
///   goes through, and the spawn from a basis -- one set of rules both the deciding path
///   (intents) and the applying path (authored actions) call, so the two cannot drift.
namespace unbound {

/// \brief How far an authored spawn's `basis.origin` may lie from the origin the server derives
///   from its own stepped author state when the author has no blind window (W = 0); a tuning
///   value, independent of the client's render-side correction smoothing. See
///   actionOriginTolerance for the tolerance at a blind window W.
inline constexpr ExactLength k_action_origin_tolerance_mm = 2000 * mm;

/// \brief How far an authored spawn's `basis.shooter_velocity` may differ from the server's
///   stepped author velocity when the author has no blind window (W = 0); a tuning value. See
///   actionShooterVelocityTolerance.
inline constexpr ExactSpeed k_action_shooter_velocity_tolerance = 20'000 * (mm / s);

/// \brief The largest blind window, in ticks, the basis judge credits an author: the late window
///   plus the client's lead cap (which equals the late window). Larger W counts as this.
inline constexpr std::int64_t k_action_blind_window_cap_ticks =
    2 * static_cast<std::int64_t>(k_action_late_window_ticks);

/// \brief How much farther a spawn's origin may lie per tick of the author's blind window: the
///   distance an unpredicted 30 m/s knock moves a body in one 10 ms tick.
inline constexpr ExactLength k_unpredicted_speed_mm_per_tick = 300 * mm;

/// \brief The largest origin tolerance any blind window reaches (8 m).
inline constexpr ExactLength k_action_origin_slack_cap_mm = 8000 * mm;

/// \brief The extra shooter-velocity tolerance an author with a blind window (W > 0) gets: an
///   unpredicted knock of up to this much on top of k_action_shooter_velocity_tolerance.
inline constexpr ExactSpeed k_unpredicted_velocity_slack = 30'000 * (mm / s);

/// \brief The origin tolerance of a spawn whose author had a blind window of
///   `blind_window_ticks`: `min(k_action_origin_tolerance_mm + k_unpredicted_speed_mm_per_tick *
///   W, k_action_origin_slack_cap_mm)` with `W = clamp(blind_window_ticks, 0,
///   k_action_blind_window_cap_ticks)`.
/// \detail Defined for every int64: a negative window counts as 0 (k_action_origin_tolerance_mm),
///   one past the cap as the cap. Non-decreasing in the window; reaches the 8 m cap at W = 20.
///   Pure.
[[nodiscard]] ExactLength actionOriginTolerance(std::int64_t blind_window_ticks);

/// \brief The shooter-velocity tolerance of a spawn whose author had a blind window of
///   `blind_window_ticks`: k_action_shooter_velocity_tolerance when it is <= 0, that plus
///   k_unpredicted_velocity_slack when it is >= 1.
/// \detail Defined for every int64. Pure.
[[nodiscard]] ExactSpeed actionShooterVelocityTolerance(std::int64_t blind_window_ticks);

/// \brief checkAuthoredActions' answer about one action.
struct AuthoredJudgement {
    /// \brief nullopt: the action passes (the server applies it late); otherwise why it is refused.
    std::optional<ActionRejectReason> reason;
    /// \brief The basis the action is applied with: its own, or for a spawn re-based beyond the
    ///   tolerance the server's launch basis (see stepAuthored). The action's own when refused or
    ///   when it spawns nothing.
    LaunchBasis basis;
    /// \brief Whether `basis` is the server's launch basis instead of the action's own.
    bool rebased = false;
};

/// \brief The dash gate: some direction is asked for (any `thrust` component nonzero) and the
///   author's START-of-tick energy covers its suit's `dash_energy_cost`.
[[nodiscard]] bool dashGate(PlayerState const& prev, std::array<std::int8_t, 3> const& thrust);

/// \brief The jump gate: the body is on the ground this tick (`grounded`, jetting or not) and the
///   jump cooldown, already decayed by this tick, is at or below 0.
[[nodiscard]] bool jumpGate(bool grounded, NanosecondI64 decayed_jump_cooldown);

/// \brief The slot-switch gate: `slot` names an inventory slot (`< k_inventory_slot_count`) whose
///   weapon is not `k_none` and that is not `prev.live.slots.current`.
[[nodiscard]] bool slotSwitchGate(PlayerState const& prev, std::uint8_t slot);

/// \brief The buckler's deploy gate: true when the melee slot's weapon is not `k_buckler`, at any
///   `energy`; for the buckler, `energy > 0 && !leftHandReloading(prev, now)`
///   (kinematics/left_hand.hpp), with `energy` the START-of-tick pool less what this tick's late
///   actions already spent.
/// \detail ANDed into `meleeGate` and into `takeMelee`'s late admission, so a buckler is never
///   raised from an empty pool or during a side-arm magazine change or shotgun break of the
///   current slot. A reload timer on a slot other than the current one, or a slot switch in
///   progress, does not refuse it (`leftHandReloading` is false there). Pure.
/// \pre as `leftHandReloading`.
[[nodiscard]] bool bucklerDeployGate(PlayerState const& prev, std::int32_t energy, TickPoint now);

/// \brief The melee gate: the melee cooldown, already decayed by this tick, is at or below 0, the
///   START-of-tick energy covers the melee weapon's `energy_cost` (0 for the blade), and
///   `bucklerDeployGate(prev, prev.live.vitals.energy, now)`.
[[nodiscard]] bool meleeGate(PlayerState const& prev, NanosecondI64 decayed_melee_cooldown,
                             TickPoint now);

/// \brief Everything the fire gate reads besides the request itself, computed by step() before it.
struct FireGateInputs {
    bool melee_locks_weapons = false;          ///< a melee swing is out this tick
    bool arm_slot_overcharge_blocked = false;  ///< overcharged with the arm slot equipped
    NanosecondI64 slot_cooldown = 0 * ns;      ///< the slot's cooldown after this tick's decay
    bool railgun_has_ammo = true;              ///< not the railgun, or its pouch is not empty
    bool magazine_can_fire = true;             ///< `stepMagazine`'s `can_fire` for the slot
    bool spun_up = true;  ///< the slot's weapon has no spin-up, or its spin reached it this tick
    /// The START-of-tick energy (less what this tick's late authored actions already spent) is at
    /// least `weapon::fireEnergyCost` of the slot's weapon (0 for every weapon without a
    /// `weapon::Shockwave` row, so always true there).
    bool energy_covers = true;
    /// The slot's weapon fires rounds (`weapon::projectile(w) != k_none`); false for an empty
    /// slot and every melee weapon.
    bool fires_rounds = true;
};

/// \brief The fire gate (the request itself -- the held level for an automatic weapon, the press
///   edge otherwise, or an authored `k_fire` -- is the caller's): no melee lock, not an
///   overcharge-blocked arm slot, cooldown at or below 0, railgun ammo, magazine can fire, spun
///   up (`spun_up`), the energy covering the shot (`energy_covers`) and the weapon firing rounds
///   (`fires_rounds`).
[[nodiscard]] bool fireGate(FireGateInputs const& inputs);

/// \brief The grapple-cut gate: `prev.live.arm.item == k_grapple` and `prev.live.grapple.phase`
///   is `k_flying` or `k_attached`.
[[nodiscard]] bool grappleCutGate(PlayerState const& prev);

/// \brief The arm-throw gate: the throw swing reaches its release this tick -- `prev`'s arm
///   cooldown is above `armFireCooldownNs(item) - k_arm_throw_swing_ns` and `next_cooldown` (this
///   tick's) is at or below it but still positive -- the item is not the grapple, and the author
///   is not overcharged at the START of the tick.
[[nodiscard]] bool armThrowGate(PlayerState const& prev, NanosecondI64 next_cooldown);

/// \brief The overcharge refund gate: the arm's throw swing reaches its release this tick (the
///   same crossing as armThrowGate: `prev`'s arm cooldown above `armFireCooldownNs(item) -
///   k_arm_throw_swing_ns`, `next_cooldown` at or below it and still positive), the item is
///   neither k_grapple nor k_flag, and isOvercharged(prev). Exactly the ticks on which
///   armThrowGate's crossing holds but its overcharge clause refuses the release, minus the flag.
///   Pure.
[[nodiscard]] bool armThrowRefunded(PlayerState const& prev, NanosecondI64 next_cooldown);

/// \brief The basis a hand-weapon shot of `author` toward `aim_target` leaves from: `origin` =
///   `muzzlePoint(author, aim, first_projectile_id & 0xFFFF'FFFF)` rounded to mm, with `aim =
///   weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp)`; `aim_target`;
///   `shooter_velocity` the author's velocity; `yaw`/`pitch` the author's view.
/// \detail The origin is a point of the box `heldWeaponPose(author, aim)` that every viewer draws
///   (the ego with its own aim point, remote viewers through `weaponAimOf` once the tick's look
///   carries the same aim point), within the 1 mm rounding. For a two-muzzle weapon the low half
///   of `first_projectile_id` (the author's spawn count before the shot) picks the barrel
///   (`muzzleIndexForShot`). The decide path and the server judge launch from
///   `tickStartLaunchBasis(author, fireLaunchBasis(...))`. A round flies from its origin toward
///   `aim_target` (`roundDirection`). So, for a still author and a round no force bends, it crosses
///   the eye's view ray at the aim point. Past the aim point it keeps the angle between the
///   origin-to-aim and eye-to-aim lines, on the side opposite the muzzle: a gun held right of the
///   eye puts its rounds left of the view ray beyond the aim point. In play the aim point is what
///   the crosshair covers, so a round lands where the crosshair is. A producer whose aim point lies
///   nearer than what the round hits sees the round a fixed angle off its view. `clamp` is the
///   plane of the world the author acts in; `stepWorld` and the server judge pass
///   `effectiveConstraint(world).plane`.
/// \pre `currentWeapon(author)` is a projectile weapon.
[[nodiscard]] LaunchBasis fireLaunchBasis(PlayerState const& author,
                                          Vec3Point<ExactLength> aim_target,
                                          std::uint64_t first_projectile_id,
                                          std::optional<Slice> const& clamp = std::nullopt);

/// \brief As `fireLaunchBasis` for a thrown arm projectile: `origin` = `throwOrigin(author,
///   aim.frame)` rounded to mm (aim as in fireLaunchBasis). The decide path and the server judge
///   launch from `tickStartLaunchBasis` of it.
[[nodiscard]] LaunchBasis throwLaunchBasis(PlayerState const& author,
                                           Vec3Point<ExactLength> aim_target,
                                           std::optional<Slice> const& clamp = std::nullopt);

/// \brief The basis a flag throw of `author` leaves from: `origin` = `throwOrigin(author,
///   aim.frame)` rounded to mm (aim as in fireLaunchBasis), `aim_target`, `shooter_velocity` the
///   author's velocity, `yaw`/`pitch` the author's view. The decide path and the server judge
///   launch from `tickStartLaunchBasis` of it.
[[nodiscard]] LaunchBasis flagThrowLaunchBasis(PlayerState const& author,
                                               Vec3Point<ExactLength> aim_target,
                                               std::optional<Slice> const& clamp = std::nullopt);

/// \brief `basis` moved to the start of the tick `author` was just stepped through: `origin`
///   becomes `basis.origin + (author.live.body.prev_position - author.live.body.position)`,
///   exact in whole mm; `aim_target`, `shooter_velocity`, `yaw` and `pitch` are returned as given.
/// \pre `author` is the state step() produced this tick, so `author.live.body.prev_position` is
///   the position it started the tick at (step() sets it; a hand-built state must set it too).
///   The formula is applied to every state; no input is undefined.
/// \detail Reads only `author.live.body.position` and `author.live.body.prev_position`. A still
///   author (`prev_position == position`) gets `basis` back unchanged. The pose points the launch
///   bases start from (`fireLaunchBasis`' muzzle, `throwLaunchBasis`' and `flagThrowLaunchBasis`'
///   throw origin) belong to the post-step pose and translate with the body. Every renderer draws
///   an agent at `lerp(prev_position, position, f)` with the tick's look and its aim point moved
///   by the same offset (shell/frame_scene.hpp `buildFrameScene`). So at `f = 0` the drawn point is
///   the post-step point plus `prev_position - position`, which is this origin within the 1 mm
///   rounding of the pose point. A spawn takes its first `stepProjectile` in the tick it is
///   created, so a round launched from this origin has its `prev_position`, at the tick it first
///   appears, on the point drawn at `f = 0`. The decide path (`stepWorld`), the server judge
///   (`stepAuthored`, `checkAuthoredActions`) and `ballisticLaunch` launch fires, projectile throws
///   and flag throws from this. Grapple casts and placements do not. Pure.
[[nodiscard]] LaunchBasis tickStartLaunchBasis(PlayerState const& author, LaunchBasis basis);

/// \brief The basis a grapple cast of `author` leaves from: `origin` = `grappleMuzzlePoint(author,
///   aim.frame)` rounded to mm (aim as in fireLaunchBasis), `aim_target`, `shooter_velocity` the
///   author's velocity, `yaw`/`pitch` the author's view.
[[nodiscard]] LaunchBasis grappleLaunchBasis(PlayerState const& author,
                                             Vec3Point<ExactLength> aim_target,
                                             std::optional<Slice> const& clamp = std::nullopt);

/// \brief The basis a placement of `kind` by `author` uses: `origin` = `deployPlacement(author,
///   aim_target, view_yaw, map, kind).center` (the placed centre), `aim_target`, `shooter_velocity`
///   the author's velocity, `yaw` = `view_yaw`, `pitch` the author's view pitch.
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
///   (`author.spawn.loadout.weapons[action.slot]` for `k_fire`, `author.spawn.arm_weapon` for
///   `k_arm_throw`) along `roundDirection(toLength(basis.origin), weaponAim(author,
///   toLength(basis.aim_target), aimDirFromYawPitch(basis yaw, basis pitch), clamp))` (yaw/pitch
///   decoded from their quanta), turned by the pellet pattern: with `f` that direction and
///   `(right_mix, up_mix) = pelletMix(weapon, pellet_index)`, `normalize(f + right_mix * right +
///   up_mix * up)`, right = normalize(f x (0, 0, 1)) and up = right x f, or right = (1, 0, 0) and
///   up = (0, 1, 0) when |f.z| > 0.999; `weapon` that weapon; `spawn_timestamp` = `action.tick`;
///   `id` = `action.first_projectile_id + pellet_index`; `owner`/`owner_team` the author's id and
///   team.
/// \detail Degenerate aim -- the aim point within `k_degenerate_aim_from_spawn_mm` of the origin,
///   or not ahead of it along the aim frame -- launches along the aim frame (`roundDirection`).
///   Every pellet of one action shares `basis.origin`. The stored velocity is that sum rounded to
///   the nearest whole mm/s per axis (`ExactSpeed`, via `std::llround`; ties away from zero), so
///   it lies within `sqrt(3) / 2` mm/s of the exact sum; `basis.shooter_velocity` is already whole
///   mm/s, so the direction of `velocity - basis.shooter_velocity` deviates from the (pellet-
///   rotated) launch direction by at most `asin((sqrt(3) / 2 mm/s) / |launch velocity|)`, with
///   `|launch velocity|` the weapon's launch speed.
/// \pre `action.kind` is `k_fire` (with a projectile weapon in `action.slot`) or a projectile
///   `k_arm_throw` (`author.spawn.arm_weapon` flies); `pellet_index` is below that weapon's
///   pellets.
[[nodiscard]] ProjectileState spawnFromBasis(PlayerState const& author, AgentAction const& action,
                                             std::size_t pellet_index,
                                             std::optional<Slice> const& clamp = std::nullopt);

/// \brief How many projectiles `action` spawns for `author` (its state after the step that
///   performs it): the weapon's `pellets` in `action.slot` for a `k_fire`, 1 for a `k_arm_throw`
///   whose arm item neither carries a flag nor places (`armPlaces`), 0 for every other action.
[[nodiscard]] std::size_t roundsSpawnedBy(PlayerState const& author, AgentAction const& action);

/// \brief step() of an author whose input is the action list `actions` (apply mode, see step()),
///   with every performed spawning action (`k_fire`, `k_arm_throw`, `k_grapple_cast`) also judged:
///   the late ones first, in tick order (performed order among equal ticks), then the in-time
///   ones in performed order.
/// \detail An IN-TIME spawn (tick `now`) has its basis judged and its projectile ids judged; a
///   LATE one (tick before `now`, its basis judged when it was queued) only its ids.
///   The server basis of an in-time spawn is the basis the decide path derives from the stepped
///   author with the action's `basis.aim_target`, its view taken from `basis.yaw`/`basis.pitch`,
///   derived with the plane of `constraint`: `tickStartLaunchBasis(stepped author,
///   fireLaunchBasis(...))` (with the action's `first_projectile_id`, so the barrel matches) for a
///   fire; for a throw by the arm item it holds, `tickStartLaunchBasis(stepped author,
///   flagThrowLaunchBasis(...))`, `placementLaunchBasis` (yaw `basis.yaw`, not moved) or
///   `tickStartLaunchBasis(stepped author, throwLaunchBasis(...))`; `grappleLaunchBasis` (not
///   moved) for a cast. Its `aim_target`, `yaw` and `pitch` are the action's own; its
///   `shooter_velocity` is the stepped author's velocity.
///   Basis judgement (when `judge_basis` is true): the action's basis is KEPT when
///   `basis.origin` lies within `actionOriginTolerance(blind_window_ticks)` of the server basis's
///   origin and `basis.shooter_velocity` within
///   `actionShooterVelocityTolerance(blind_window_ticks)` of the stepped velocity (both inclusive).
///   Otherwise it is RE-BASED: the action in the result's `output.actions` carries the server
///   basis, so stepWorld spawns it from there. A re-based action is performed, appears in no
///   `output.rejected` entry, and does not rerun the step. No basis is ever refused. Projectile
///   ids: `k_bad_projectile_id` when a projectile spawn's (`roundsSpawnedBy` > 0), late or in time,
///   `first_projectile_id` has a high half other than the author's `agent_id` or a low half below
///   the running spawn count (the start-of-tick `prev.live.projectiles_spawned`, then `low half +
///   rounds` of each earlier judged spawn of this tick); a late spawn whose ids a later spawn
///   already used is refused. A refused spawn is dropped from the list and the step rerun without
///   it, so it has no effect; its `RejectedAction` joins the result's `output.rejected`. After a
///   rerun the in-time spawns are judged again, re-based ones included. `judge_basis` false: no
///   in-time basis is judged or re-based (every basis is kept, whatever `blind_window_ticks`); the
///   id judgement and the rerun are unchanged. A client's replay of its own logged actions passes
///   false; the server passes true. `blind_window_ticks` (W): how many ticks before `now` the
///   author's newest acked snapshot was (see blindWindowTicks in server/game_server.hpp); any
///   int64, clamped as in actionOriginTolerance. 0 (the default) is the 2 m / 20 m/s tolerance.
///   `rubber_patches` is forwarded to every `step` it runs (physics_world.hpp), so a contact on an
///   active rubber patch resolves there exactly as in `step`; empty (the default) changes nothing.
[[nodiscard]] AgentStep stepAuthored(PlayerState const& prev, PlayerControls const& controls,
                                     std::vector<AgentAction> actions, TickPoint now,
                                     GameMap const& map, MovementConstraint const& constraint,
                                     SolidSet solids, std::uint8_t live_owned_placed_count,
                                     std::span<RubberPatch const> rubber_patches = {},
                                     bool judge_basis = true, std::int64_t blind_window_ticks = 0);

/// \brief Judges one tick's authored actions of one author, in list order, exactly as stepWorld's
///   in-time apply path would at that tick with the author's blind window `blind_window_ticks`:
///   one AuthoredJudgement per action, in list order.
/// \pre `before` is the author's state at `tick - 1 tick` where `tick` is the common tick of every
///   action in `actions`; `controls` are the author's controls for that tick; every `seq != 0` and
///   the seqs are distinct; `actions` is non-empty. `deployables` and `rubber_patches` are the
///   world's at `tick - 1 tick`, the ones stepWorld steps that tick from.
/// \detail `stepAuthored(before, controls, actions, tick, map, constraint, solids, count, patches,
///   true, blind_window_ticks)` with the inputs stepWorld gives the author that tick: `solids` the
///   map structures then `deployableSolids(deployables)`, `count` `livePlacedCountForArm(
///   deployables, ...)` of the author's arm, `patches` the `rubber_patches` still live at `tick`
///   (those with `tick - spawn_tick < k_rubber_patch_lifetime_ns`). It is the author's own step()
///   in apply mode from `before` (other agents and projectiles are not consulted), so a later
///   action sees the effect of an earlier one (a switch then a fire judges the fire against the
///   new slot) and a refused action has no effect on the following ones. `reason`:
///   `k_gate_closed` when the decide path would not perform this kind in the running state
///   (cooldown, melee lock, overcharge, spawn hold, unoccupied slot, not grounded for a jump, no
///   charge ready for a release, rounds/arm items/energy short, a second action of a kind, ...);
///   `k_bad_projectile_id` as stepAuthored judges ids; nullopt otherwise. `basis`/`rebased`: for a
///   passing spawn the basis stepAuthored applied (the server's launch basis and `rebased` true
///   when the claimed basis lay beyond actionOriginTolerance / actionShooterVelocityTolerance of
///   `blind_window_ticks`), else the action's own basis and false.
[[nodiscard]] std::vector<AuthoredJudgement> checkAuthoredActions(
    PlayerState const& before, PlayerControls const& controls, std::span<AgentAction const> actions,
    GameMap const& map, MovementConstraint const& constraint,
    std::vector<DeployableState> const& deployables, std::span<RubberPatch const> rubber_patches,
    std::int64_t blind_window_ticks = 0);

}  // namespace unbound
