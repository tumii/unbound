#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/grenade.hpp"
#include "unbound/common/weapon/projectiles.hpp"

namespace unbound {

// Game events emitted by one stepWorld() call -- a deterministic side-channel
// (like WorldStepTiming, never part of WorldState and never affecting the next
// step) surfacing WHO did WHAT to WHOM (damage/deaths) and WHAT HAPPENED WHERE
// (fires/explosions). The server turns damage/deaths into player stats; sounds
// and remote shot reconstruction consume fires/explosions. Depends only on
// neutral DATA headers (core + unbound/common/weapon, never the physics *algorithm*
// headers), so the deep physics functions that know the events can emit into it
// without an include cycle -- projectile.hpp includes this, not the reverse.

/// \brief What kind of contact delivered a hit -- named separately from `weapon::ProjectileType` so
/// a
///   melee swing or an environmental death (no projectile at all) can still say what happened.
/// \detail `k_projectile`/`k_explosion` are the two cases where `DamageEvent::kind` (below) also
///   names a real `weapon::ProjectileType`; `k_melee`/`k_environment`/`k_collision` carry no
///   meaningful kind. `k_environment`: a surface impact (fall, wall, ceiling, structure, map edge);
///   the DamageEvent has `source_owner == target_agent`, `position` the agent's post-step position,
///   `velocity` its post-impact velocity, `impactor_mass` 0. `k_collision`: a crash with another
///   agent; `source_owner` is the other agent, `position` the damaged agent's position, `velocity`
///   its velocity after the exchange, `impactor_mass` 0.
enum class DamageSource : std::uint8_t {
    k_projectile,
    k_explosion,
    k_melee,
    k_environment,
    k_collision
};

/// \brief Whether a direct hit forces a carried flag out of its holder's arm (PLAN-shock-payload-
///   flag-drop, restricted to a THROWN grenade by PLAN-night1-launcher-kinetic): `k_conc` (a
///   THROWN `weapon::PayloadType::k_impulse` direct hit -- the flag flies off along the hit,
///   "conced" away), `k_in_place` (a THROWN `weapon::PayloadType::k_shock` direct hit -- dropped at
///   the carrier's feet, no extra impulse), `k_none` otherwise (every non-grenade kind, an
///   explosive-payload grenade, a splash hit, a self-hit, or a FIRED kinetic round -- the thumper,
///   any grenade launcher -- even though it carries the same `k_impulse` payload). "Thrown" means
///   `weapon::isArmThrowable(ProjectileState::weapon)`; today every `k_shock` grenade is
///   thrown (no fired weapon spawns one), so only the kinetic branch is actually gated by this. Set
///   only by `resolveProjectileCollisions` on `DamageEvent`; consumed by `physics/flag_step.hpp`'s
///   `applyForcedFlagDrops`.
enum class FlagDropKind : std::uint8_t { k_none, k_conc, k_in_place };

/// \brief One hit landed: `source_owner` (the projectile/explosion owner, i.e. the attacker's
///   stable agent id) removed `amount` hitpoints (shield + armor) from `target_agent`, at world
///   point `position` with the impactor's own `velocity` at the moment of the hit (extended
///   2026-09-13 for `physics/flag_step.hpp`'s `applyFlagHits`: a nearby dropped/flying flag reads
///   these fields to decide whether the hit also kicks it).
/// \detail `source_owner == target_agent` for self-damage (a disc jump catching its own blast) AND
///   for a direct hit on a flag (`physics/flag_step.hpp`'s `resolveProjectileFlagHits`, added
///   alongside the field doc above): no agent is actually hit, `amount` is 0, and naming the
///   shooter as its own "target" is a deliberate sentinel -- every consumer keyed on
///   `target_agent` either compares it against `source_owner` (never true here, so it changes no
///   stat and confirms no hit) or only matters when the named agent is the one dying this tick, in
///   which case it resolves to that agent's own default self-attribution regardless. `position` is
///   the projectile's impact point for a direct hit (`resolveProjectileCollisions`,
///   `resolveProjectileFlagHits`), the target's own position for a splash hit
///   (`applyExplosionForce`, where no single impactor position exists), and the attacker's own
///   position offset toward the target for a melee hit (`resolveMeleeHits`, which has no
///   projectile at all). `velocity` is the impacting projectile's own velocity for a direct hit
///   (including on a flag), the zero vector for a splash hit (the outward push is reported by the
///   matching `ExplosionEvent`, not here), and the swing's knockback vector for a melee hit.
struct DamageEvent {
    std::uint64_t source_owner = 0;
    std::uint64_t target_agent = 0;
    std::int32_t amount = 0;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    /// \brief The impacting projectile's own mass (`weapon::describe(kind).mass`)
    ///   for a direct projectile hit (on an agent or a flag); 0 for a splash hit (the
    ///   `ExplosionEvent` carries the push) and for a melee hit. Read by
    ///   `physics/flag_step.hpp`'s `applyFlagHits` for the momentum a hit hands a free flag.
    KilogramF64 impactor_mass = 0.0 * kg;
    /// \brief What delivered this hit. Every emitter sets it: resolveProjectileCollisions and
    ///   resolveProjectileFlagHits set `k_projectile` (with `kind` the firing projectile's own),
    ///   applyExplosionForce sets `k_explosion` (with `kind` the exploding projectile's own,
    ///   `Explosion::source_projectile_kind`), resolveMeleeHits sets `k_melee` (`kind`
    ///   meaningless), stepWorld's surface-impact damage sets `k_environment` and
    ///   resolveAgentCollisions sets `k_collision` (`kind` meaningless for both).
    DamageSource source = DamageSource::k_projectile;
    /// \brief The impacting projectile's own kind, meaningful only when `source` is
    ///   `k_projectile` or `k_explosion`.
    weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
    /// \brief The weapon that fired the impacting projectile (`firingWeapon`) or swung the melee
    ///   hit -- what a kill line names; `k_none` for environment and collision damage.
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// \brief Whether this hit forces a carried flag off `target_agent` -- see `FlagDropKind`.
    ///   `k_none` for every event but a landing, non-self, THROWN, direct `k_grenade` hit whose
    ///   payload is `k_impulse`/`k_shock` (`resolveProjectileCollisions`) -- a fired kinetic round
    ///   never sets this (PLAN-night1-launcher-kinetic).
    FlagDropKind flag_drop = FlagDropKind::k_none;
};

/// \brief An agent's armor reached 0 this tick and it was pruned.
/// \detail `killer` is the source of the fatal damage; it equals `victim` for a self-kill (only own
///   or environmental damage that tick). `cause`/`kind` are copied from the DamageEvent that
///   `killer` is attributed from (world_step.cpp); a death with no matching DamageEvent this tick
///   (should not happen -- every armor-zeroing hit goes through applyDamage's events) defaults to
///   `k_environment`. A surface-impact death is `{victim, victim, k_environment}`; a crash death
///   is `{other agent, victim, k_collision}`.
struct DeathEvent {
    std::uint64_t killer = 0;
    std::uint64_t victim = 0;
    DamageSource cause = DamageSource::k_environment;
    weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;  ///< copied like `kind`
};

/// \brief A projectile was spawned this tick.
/// \detail Carries everything needed to deterministically reconstruct the shot on a remote client
///   and to sound/render it: its stable id + owner, kind, and spawn (muzzle) position and launch
///   velocity, all at `tick` (== the producing stepWorld's tick).
struct FireEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
    /// \brief The weapon that fired the round (`firingWeapon`) -- what tells a disc from a
    ///   shuriken or a bolt from an ex-tip bolt (color, lifetime, explosion).
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> position;  // muzzle, mm
    Vec3<ExactSpeed> velocity;        // launch velocity, mm/s
};

/// \brief A projectile detonated this tick: `kind` is the source projectile's kind (so the effect
///   can vary by weapon), `position` the blast center.
/// \detail `projectile_id` is the detonating projectile's stable id -- the key the look-ahead sound
///   lead dedups on, so a pre-scheduled explosion sound isn't played again when the authoritative
///   detonation lands.
struct ExplosionEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
    /// \brief The weapon whose table row the blast read: for a round, the weapon that fired it
    ///   (`firingWeapon`) -- what tells a disc from a shuriken or a bolt from an ex-tip bolt; for a
    ///   mine (`kind == k_mine`), the hover mine of the mine's payload (see
    ///   `DeployableState::payload`), for a placed ground mine too.
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> position;  // blast center, mm
    /// \brief Copied from the exploding `Explosion::impulse_percent` (100 = unscaled; the source
    ///   weapon's `weapon::Explosion::push`) -- read by `physics/flag_step.hpp`'s `applyFlagHits`
    ///   so a flag's own blast push gets the SAME payload-scaled discount every agent/deployable
    ///   already gets from `applyExplosionForce`, instead of always assuming a full-strength
    ///   explosive blast.
    std::uint8_t impulse_percent = 100;
    /// \brief The blast's payload, copied from `Explosion::payload`: `weapon::payload(weapon)`,
    ///   i.e. the firing weapon's payload for a round and the mine's own payload (explosive,
    ///   impulse or shock) for a mine. Presentation and remote reconstruction read
    ///   it; nothing in the sim does.
    weapon::PayloadType payload = weapon::PayloadType::k_explosive;
};

/// \brief Authoritative round-end signal for remote reconstruction: emitted for EVERY despawn
///   (impact/proximity/fuse) regardless of whether the kind also explodes.
/// \detail NOT emitted for lifetime-expired rounds (expiry is deterministic and client-reproducible
///   without an event).
struct DespawnEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    std::uint64_t projectile_id = 0;
    weapon::ProjectileType kind = weapon::ProjectileType::k_ball;
    /// \brief The weapon that fired the round (`firingWeapon`) -- what tells a disc from a
    ///   shuriken or a bolt from an ex-tip bolt (color, lifetime, explosion).
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> position;  // impact/despawn point, mm
};

/// \brief A melee swing was committed this tick.
/// \detail `owner` is the attacker's stable agent id, `position` its own position at the commit
///   tick (the sound origin), and `yaw` the same quantized heading step() wrote to
///   PlayerState::melee_swing_yaw (see resolveMeleeHits's own doc, physics_world.hpp, for the
///   yaw-to-direction decode). One per commit, the local/host sound path's trigger; the wedge
///   visual itself is drawn from PlayerState::melee_swing_remaining_ns/melee_swing_yaw directly,
///   not from this event, so a joined client sees it without ever seeing this.
struct MeleeSwingEvent {
    TickPoint tick = tickFromNanos(0);
    std::uint64_t owner = 0;
    Vec3Point<ExactLength> position;
    std::uint16_t yaw = 0;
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

/// \brief One flag event: `agent` is the agent responsible (the grabber, the dropped-from carrier,
///   the thrower, the returner, or the capturer), 0 for a timed return with no agent involved.
///   `flag_team` is the flag's own team (the stand's team); `agent_team` is the acting agent's
///   team, meaningful only for `k_captured` (the capturer's own team, the one credited).
struct FlagEvent {
    FlagEventKind kind = FlagEventKind::k_grabbed;
    std::uint64_t agent = 0;
    std::uint8_t flag_team = 0;
    std::uint8_t agent_team = 0;
};

/// \brief Every event stepWorld() produced this tick, one vector per kind.
struct WorldStepEvents {
    std::vector<DamageEvent> damage;
    std::vector<DeathEvent> deaths;
    std::vector<FireEvent> fires;
    std::vector<ExplosionEvent> explosions;
    std::vector<DespawnEvent> despawns;
    std::vector<MeleeSwingEvent> melee_swings;
    std::vector<DeployableDamageEvent> deployable_damage;
    std::vector<DeployableDestroyedEvent> deployable_destroyed;
    std::vector<FlagEvent> flags;
};

}  // namespace unbound
