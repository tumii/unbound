/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"

// Everything one world step reports beside the next state, as pure data.
namespace unbound {

// Game events emitted by one stepWorld() call -- a deterministic side-channel (never part of
// WorldState and never affecting the next step) surfacing WHO did WHAT to WHOM (damage/deaths) and
// WHAT HAPPENED WHERE (fires/explosions), plus the performed and refused actions. The server turns
// damage/deaths into player stats; sounds and remote shot reconstruction consume
// fires/explosions. Pure data: depends on core, unbound/common/weapon, unbound/game/flag.hpp and
// the action datums of unbound/state/controls.hpp only.

/// \brief What kind of contact delivered a hit -- named separately from the weapon so a melee
///   swing or an environmental death (no projectile at all) can still say what happened.
/// \detail `k_projectile`/`k_explosion` are the two cases where `DamageEvent::weapon` (below)
///   names the weapon that fired the round; `k_melee` names the swinging weapon, or the held
///   `k_speed_lance` for a hit of `resolveSpeedLanceHits`;
///   `k_environment`/`k_collision` carry `k_none`. `k_environment`: a surface impact (fall, wall,
///   ceiling, structure, map edge); the DamageEvent has `source_owner == target_agent`, `position`
///   the agent's post-step position, `velocity` its post-impact velocity.
///   `k_collision`: a crash with another agent; `source_owner` is the other agent, `position` the
///   damaged agent's position, `velocity` its velocity after the exchange.
enum class DamageSource : std::uint8_t {
    k_projectile,
    k_explosion,
    k_melee,
    k_environment,
    k_collision
};

/// \brief Whether a direct hit forces a carried flag out of its holder's arm (restricted to a
///   THROWN grenade): `k_conc` (a
///   THROWN `weapon::PayloadType::k_impulse` direct hit -- the flag flies off along the hit,
///   "conced" away), `k_in_place` (a THROWN `weapon::PayloadType::k_shock` direct hit -- dropped at
///   the carrier's feet, no extra impulse), `k_none` otherwise (every non-grenade kind, an
///   explosive-payload grenade, a splash hit, a self-hit, or a FIRED kinetic round -- the thumper,
///   any grenade launcher -- even though it carries the same `k_impulse` payload). "Thrown" means
///   `weapon::isArmThrowable(ProjectileSpawn::weapon)`; every `k_shock` grenade is
///   thrown (no fired weapon spawns one), so only the kinetic branch is actually gated by this. Set
///   only by `resolveProjectileCollisions` on `DamageEvent`; consumed by `physics/flag_step.hpp`'s
///   `applyForcedFlagDrops`.
enum class FlagDropKind : std::uint8_t { k_none, k_conc, k_in_place };

/// \brief One hit landed: `source_owner` (the projectile/explosion owner, i.e. the attacker's
///   stable agent id) removed `amount` hitpoints (shield + armor) from `target_agent`, at world
///   point `position` with the impactor's own `velocity` at the moment of the hit.
/// \detail `source_owner == target_agent` for self-damage (a disc jump catching its own blast).
///   `position` is the projectile's impact point for a direct hit
///   (`resolveProjectileCollisions`), the target's own position for a splash hit
///   (`applyExplosionForce`, where no single impactor position exists), and the attacker's own
///   position offset toward the target for a melee hit (`resolveMeleeHits`, which has no
///   projectile at all). `velocity` is the impacting projectile's own velocity for a direct hit
///   (the direction of a `k_conc` forced flag drop), the zero vector for a splash hit (the outward
///   push is reported by the matching `ExplosionEvent`, not here), and the swing's knockback vector
///   for a melee hit.
struct DamageEvent {
    std::uint64_t source_owner = 0;
    std::uint64_t target_agent = 0;
    std::int32_t amount = 0;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    /// \brief What delivered this hit. Every emitter sets it: resolveProjectileCollisions sets
    ///   `k_projectile`, applyExplosionForce sets `k_explosion`
    ///   (with `weapon` the explosion's `Explosion::source_weapon`), resolveMeleeHits sets
    ///   `k_melee`, resolveSpeedLanceHits sets `k_melee` (with `weapon` = `k_speed_lance`),
    ///   stepWorld's surface-impact damage sets `k_environment` and resolveAgentCollisions sets
    ///   `k_collision`.
    DamageSource source = DamageSource::k_projectile;
    /// \brief The weapon that fired the impacting projectile (`ProjectileSpawn::weapon`, whose
    ///   body is `weapon::projectile(weapon)`), whose blast this is, that swung the melee hit, or
    ///   the held speed lance (`k_speed_lance`, from resolveSpeedLanceHits) -- what a kill line
    ///   names; `k_none` for environment and collision damage.
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// \brief Whether this hit forces a carried flag off `target_agent` -- see `FlagDropKind`.
    ///   `k_none` for every event but a landing, non-self, direct hit by an arm throwable whose
    ///   payload is `k_impulse`/`k_shock` (`resolveProjectileCollisions`) -- a fired kinetic round
    ///   never sets this.
    FlagDropKind flag_drop = FlagDropKind::k_none;
    /// \brief Whether this hit is (part of) a midair. Set by resolveProjectileCollisions on a
    ///   direct hit to `amount > 0 && isMidairHit(k_direct, weapon, source_owner, the round's
    ///   stored ProjectileSpawn::owner_team, the target as stepped this tick)`, and by stepWorld's
    ///   blast pass on a round's k_explosion event whose target is the round's `struck_agent` to
    ///   `amount > 0 && isMidairHit(k_own_contact_blast, weapon, source_owner, the round's
    ///   owner_team, that target)` (physics/midair.hpp); that contact blast lands in the same
    ///   stepWorld tick as the direct hit. False on every other event:
    ///   any other blast's (a surface, fuse, proximity, round-round or mine blast, a bystander of a
    ///   contact blast), melee, environment, collision, a self-hit, a zero-amount event.
    bool midair = false;
    /// \brief Whether the target's shield absorbed > 0 hitpoints of this hit (set by the emitters
    ///   of shield-reaching hits, resolveProjectileCollisions and applyExplosionForce; false for
    ///   melee, environment and collision damage, which bypass the shield).
    /// \detail A hit that lands entirely on armor, including any hit on a target whose shield was
    ///   already 0, is not a block (false). A spawn-held target (`spawn_hold_remaining_ns > 0`)
    ///   takes no damage, so its hit is never a block and has no `source_yaw` either; every
    ///   emitter appends an event only when hitpoints were removed, except a direct hit that only
    ///   forces a flag drop, which then reports `shield_blocked` false and no `source_yaw`.
    bool shield_blocked = false;
    /// \brief The world yaw quantum (common/angle.hpp) from the target toward where this hit came
    ///   from, when the emitter's source direction had a horizontal length of at least 1 mm
    ///   (`damageYawToward`, physics/physics_world.hpp); empty otherwise. Presentation only: the
    ///   step folds it into the target's `PresentationSample::damage_yaw`.
    std::optional<std::uint16_t> source_yaw;
    /// \brief The round that delivered this hit: `ProjectileSpawn::id` of the impacting round for a
    ///   k_projectile hit, of the exploding round for a k_explosion hit from a round's blast, of
    ///   the shockwave part for a shockwave push; 0 for melee, environment, collision and a mine's
    ///   blast.
    std::uint64_t projectile_id = 0;
};

/// \brief A raised buckler absorbed hitpoints of one weapon damage instance this tick.
/// \detail Emitted once per damage instance whose `applyFrontalDamage` (physics/buckler_block.hpp)
///   result has `absorbed > 0`. The emitters are `resolveProjectileCollisions` (a direct hit),
///   `applyExplosionForce` (a blast's splash, of a round or a mine) and `applyShockwavePushes`
///   (a shockwave part's push). Melee never reaches the buckler and never raises one.
///   `source_owner` is credited as the same hit's `DamageEvent` would be: the round's owner, the
///   blast's `source_owner`, the part's owner. It equals `target_agent` for one's own splash.
///   `target_agent` is the wielder. `absorbed > 0` is the hitpoints the buckler took; the wielder
///   paid `absorbed * k_buckler_energy_per_hitpoint` energy for them (game/buckler.hpp).
///   `position` is the wielder's `bucklerCentreMm` (kinematics/buckler.hpp) rounded to whole mm,
///   at the hit. `weapon` is what the same hit's `DamageEvent::weapon` names: the round's weapon,
///   `Explosion::source_weapon`, or the part's weapon. `dropped` is true when this hit made the
///   buckler fall (the rest reached the body, or the pool reached 0).
///   A hit the buckler takes in part raises this event AND a `DamageEvent` for the hitpoints that
///   reached the body. A hit it takes whole raises this event alone, unless the hit also forces
///   a flag drop, which keeps its own zero-amount `DamageEvent`. A blocking buckler that absorbs
///   0 (pool below `k_buckler_energy_per_hitpoint`) raises none.
struct BucklerBlockEvent {
    std::uint64_t source_owner = 0;
    std::uint64_t target_agent = 0;
    std::int32_t absorbed = 0;
    Vec3Point<ExactLength> position;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    bool dropped = false;
};

/// \brief An agent's armor reached 0 this tick and it was pruned.
/// \detail `killer` is the source of the fatal damage; it equals `victim` for a self-kill (only own
///   or environmental damage that tick). `cause`/`weapon` are copied from the DamageEvent that
///   `killer` is attributed from: the last DamageEvent this tick
///   on the victim with `amount > 0` (a zero-amount event never wins attribution); a death with no
///   matching DamageEvent this tick (should not happen -- every armor-zeroing hit goes through
///   applyDamage's events) defaults to `k_environment`. A surface-impact death is `{victim, victim,
///   k_environment}`; a crash death is `{other agent, victim, k_collision}`.
/// \todo ISSUE 26-09-23-03 Death by being knocked into a wall/ground credits nobody ("k-ed out")
struct DeathEvent {
    std::uint64_t killer = 0;
    std::uint64_t victim = 0;
    DamageSource cause = DamageSource::k_environment;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;  ///< copied like `cause`
    /// \brief Whether the victim was killed with a midair: the `midair` of the DamageEvent the
    ///   death is attributed from (the last one this tick on the victim with amount > 0, the same
    ///   event `killer`/`cause`/`weapon` come from); false when there is none. So a midair direct
    ///   hit finished by its own contact blast is a midair kill, and a midair direct hit followed
    ///   by another blast (or a crash) that kills is not.
    bool midair = false;
};

/// \brief A projectile was spawned this tick.
/// \detail Carries everything needed to deterministically reconstruct the shot on a remote client
///   and to sound/render it: its stable id + owner, weapon, and spawn (muzzle) position and launch
///   velocity, all at `tick` (== the producing stepWorld's tick).
///   `position` and `velocity` are exactly the spawned round's live position and velocity as it
///   enters the world, before its own first projectile step: the launch point and launch velocity
///   (shooter velocity plus the weapon's launch speed) each rounded per axis to the nearest whole
///   mm and mm/s (`std::llround`, ties away from zero). A launch point found blocked is replaced
///   by the launch-safe point on the author's capsule axis (`clearLaunchStart`), so `position` is
///   then that point, not the muzzle. A consumer comparing a round with its aim allows for that
///   rounding: up to `sqrt(3) / 2` mm in position and `sqrt(3) / 2` mm/s in velocity.
struct FireEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    /// \brief The weapon that fired the round (`ProjectileSpawn::weapon`; its body is
    ///   `weapon::projectile(weapon)`) -- what tells a disc from a shuriken or a bolt from an
    ///   imploder bolt (color, lifetime, explosion).
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// Muzzle, mm.
    Vec3Point<ExactLength> position;
    /// Launch velocity, mm/s.
    Vec3<ExactSpeed> velocity;
};

/// \brief A projectile or a mine detonated this tick: `weapon` is the weapon whose blast it is (so
///   the effect can vary by weapon), `position` the blast center.
/// \detail `projectile_id` is the detonating projectile's stable id -- the key the look-ahead sound
///   lead dedups on, so a pre-scheduled explosion sound isn't played again when the authoritative
///   detonation lands.
struct ExplosionEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    /// \brief The weapon whose table row the blast reads (`Explosion::source_weapon`): for a
    ///   round, the weapon that fired it -- what tells a disc from a shuriken or a bolt from an
    ///   imploder bolt; for a mine, the hover mine of the mine's payload (see
    ///   `DeployableSpawn::payload`), for a placed ground mine too. Its radius, push and payload
    ///   are that weapon's (`weapon::Explosion`, `weapon::payload`).
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// Blast center, mm.
    Vec3Point<ExactLength> position;
};

/// \brief Authoritative round-end signal for remote reconstruction: emitted for EVERY despawn
///   (impact/proximity/fuse) regardless of whether the weapon's round also explodes.
/// \detail NOT emitted for lifetime-expired rounds (expiry is deterministic and client-reproducible
///   without an event).
struct DespawnEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    /// \brief The weapon that fired the round (`ProjectileSpawn::weapon`) -- what tells a disc
    ///   from a shuriken or a bolt from an imploder bolt (color, lifetime, explosion).
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// Impact/despawn point, mm.
    Vec3Point<ExactLength> position;
};

/// \brief A free round reflected off a surface this tick hard enough to be heard
///   (`ProjectileScratch::bounced_this_tick`): `velocity` is its velocity after the reflection,
///   `position` where the tick left it.
/// \detail One per round per tick at most; never for a round that despawns, sticks, lands or
///   settles at that contact. `owner`, `projectile_id` and `weapon` name the round as in
///   `FireEvent`; `tick` is the producing step's tick.
struct BounceEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
};

/// \brief A sticky round attached to an agent this tick (see `resolveProjectileCollisions`):
///   `offset` is its position minus the agent's, in world axes, at the attach tick.
/// \detail `owner`/`projectile_id` name the round as in `FireEvent`; `agent_id` is the agent it
///   rides on (`AgentSpawn::agent_id`).
struct AttachEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    std::uint64_t agent_id = 0;
    Vec3<ExactLength> offset{};
};

/// \brief A melee swing was committed this tick.
/// \detail `owner` is the attacker's stable agent id, `position` its own position at the commit
///   tick (the sound origin), and `yaw`/`pitch` the same quantized view angles step() wrote to
///   AgentLive::melee.swing_yaw/swing_pitch (pitch clamped to +/-pi/2, same quantum as
///   PlayerInputState::view_pitch). One per commit. Consumers that need the wedge's direction
///   decode it with meleeSwingDirection/meleeSwingNormal (kinematics/weapon_pose.hpp).
struct MeleeSwingEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    Vec3Point<ExactLength> position;
    std::uint16_t yaw = 0;
    std::int16_t pitch = 0;
};

/// \brief `source_owner` (attacker agent id) removed `amount` hitpoints (shield + hitpoints)
///   from deployable `deployable_id`.
struct DeployableDamageEvent {
    std::uint64_t source_owner = 0;
    std::uint64_t deployable_id = 0;
    std::int32_t amount = 0;
};

/// \brief Deployable `deployable_id` reached 0 hitpoints this tick and was pruned; `killer` is the
///   owner of the last damage it took this tick (0 when unknown).
struct DeployableDestroyedEvent {
    std::uint64_t killer = 0;
    std::uint64_t deployable_id = 0;
};

/// \brief What happened to a flag this tick, emitted by physics/flag_step.hpp.
enum class FlagEventKind : std::uint8_t { k_grabbed, k_dropped, k_thrown, k_returned, k_captured };

/// \brief Where a flag event's flag came from, for the kinds whose kind alone does not say.
/// \detail k_stand: a k_grabbed of a flag that was k_home. k_ground: a k_grabbed or an agent's
///   k_returned of a flag that was k_dropped (lying in the field). k_air: a k_grabbed (caught) or
///   an agent's k_returned (intercepted) of a flag that was k_flying. k_timer: a k_returned by the
///   unheld-return timer, with no agent (`agent` is then meaningless; it is 0). k_none: every
///   other event (k_dropped, k_thrown, k_captured).
enum class FlagEventOrigin : std::uint8_t { k_none, k_stand, k_ground, k_air, k_timer };

/// \brief One flag event: `agent` is the agent responsible (the grabber, the dropped-from carrier,
///   the thrower, the returner, or the capturer) and may be any agent id, 0 (the host's own ego)
///   included; only `origin == k_timer` means no agent. `flag_team` is the flag's
///   `FlagSpawn::team_id` (the stand's team), so 0 for every zone flag, owned or not; `agent_team`
///   is the acting agent's team, meaningful only for `k_captured` (the capturer's own team, the
///   one credited); `origin` as FlagEventOrigin; `zone_index` is the flag's
///   `FlagSpawn::zone_index`.
struct FlagEvent {
    FlagEventKind kind = FlagEventKind::k_grabbed;
    std::uint64_t agent = 0;
    std::uint8_t flag_team = 0;
    std::uint8_t agent_team = 0;
    FlagEventOrigin origin = FlagEventOrigin::k_none;
    std::int32_t zone_index = k_flag_no_zone;
};

/// \brief Every event stepWorld() produced this tick, one vector per kind.
struct WorldStepEvents {
    std::vector<DamageEvent> damage;
    std::vector<DeathEvent> deaths;
    std::vector<FireEvent> fires;
    std::vector<AttachEvent> attaches;
    std::vector<ExplosionEvent> explosions;
    std::vector<DespawnEvent> despawns;
    std::vector<MeleeSwingEvent> melee_swings;
    std::vector<DeployableDamageEvent> deployable_damage;
    std::vector<DeployableDestroyedEvent> deployable_destroyed;
    std::vector<FlagEvent> flags;
    /// \brief One BounceEvent per round whose stepProjectile call in stepWorld's main projectile
    ///   pass set `bounced_this_tick` (never from the late-round catch-up), in projectile order.
    std::vector<BounceEvent> bounces;
    /// \brief Every action an agent performed this tick, per agent in agent order and per agent in
    ///   step()'s evaluation order (`AgentStepOutput::actions`); filled by stepWorld. A spawning
    ///   action carries the `LaunchBasis` and first projectile id it spawned from; a decided action
    ///   has `seq` 0.
    std::vector<AgentActionRecord> actions;
    /// \brief Every authored action stepWorld refused this tick (the gate, a late resource, the
    ///   projectile-id check), per agent in agent order.
    std::vector<RejectedAction> rejected_actions;
    /// \brief One sample per agent of the stepped world, in `WorldState::agents` order (agents
    ///   that died this step have none): the presentation values this step produced for it (see
    ///   `PresentationSample`). Never read by stepWorld.
    std::vector<PresentationSample> presentation;
    /// \brief One sample per flag grabbed this step, in grab order (see `FlagPresentationSample`).
    std::vector<FlagPresentationSample> flag_presentation;
    /// \brief One BucklerBlockEvent per damage instance a raised buckler absorbed > 0 hitpoints
    ///   of, in stepWorld's damage order: direct hits (`resolveProjectileCollisions`), then
    ///   shockwave pushes (`applyShockwavePushes`), then round blasts, then mine blasts
    ///   (`applyExplosionForce`). Never read by stepWorld.
    std::vector<BucklerBlockEvent> buckler_blocks;
};

}  // namespace unbound
