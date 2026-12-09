/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/game_mode.hpp"

// One projectile in flight as pure data.
namespace unbound {

/// \brief The motion regime of a projectile: `k_free` is ordinary flight (gravity/drag/bounce);
///   `k_stuck` is a sticky round after it has stuck to a surface (no motion, no gravity, counting
///   down `ProjectileLive::armed_remaining_ns` to detonation); `k_hover` is a mine the tick it
///   settles (no motion, no gravity) -- transient: `stepWorld` converts any such projectile into a
///   `k_mine` deployable before the tick ends (physics/deployable_step.hpp's `mineFromProjectile`),
///   so no `k_hover` projectile ever survives a `stepWorld` call or rides the wire; `k_attached`
///   is a sticky round stuck to an agent (`ProjectileLive::attached_agent`), moved with it by
///   `carryAttachedProjectiles` and counting down `armed_remaining_ns` like `k_stuck`.
enum class ProjectileMotion : std::uint8_t {
    k_free,
    k_stuck,
    k_hover,
    k_attached,
};

/// \brief Number of `ProjectileMotion` values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_projectile_motion_count = 4;

/// \brief What a projectile is from the tick it spawned: identity, owner, spawn tick and firing
///   weapon; never changed by a step.
struct ProjectileSpawn {
    /// Stable, deterministic identity: (owner << 32) | the firer's own
    /// per-agent spawn counter, minted by stepWorld -- unique across owners and
    /// reproducible from the input stream (used e.g. for per-ball trail
    /// rendering and, later, network reference).
    std::uint64_t id = 0;
    /// The stable agent id (AgentSpawn::agent_id, NOT a vector index) of the
    /// agent that fired this projectile (ego = 0; bots and networked players
    /// get their own). Scopes the self-collision grace to *its* firer only -- a
    /// shot passes through the agent that fired it for the first few ticks but
    /// hits any OTHER agent immediately (see resolveProjectileCollisions /
    /// k_owner_collision_grace). Being a stable id (not an index), it stays
    /// correct even as agents are added/removed mid-round.
    std::uint64_t owner = 0;
    /// The firer's AgentSpawn::team_id, stamped once at spawn (world_step.cpp) and carried forward
    /// unchanged by every stepProjectile call after -- unlike `owner` (looked up live against
    /// `agents` by resolveProjectileCollisions to attribute a direct hit), applyExplosionForce
    /// reads this field directly so a splash still resolves the correct friendly-fire team even
    /// once its firer has been pruned from the agent list. 0 (MERC, `k_merc_team`, the FFA side)
    /// for an owner on team 0.
    std::uint8_t owner_team = 0;
    TickPoint spawn_timestamp = tickFromNanos(0);
    /// \brief Where the round entered the world, set once where it is created and never changed:
    ///   for a fired or thrown round the launch position after launch clearance (the `position` of
    ///   its FireEvent), for a protector round the turret muzzle (also its FireEvent's
    ///   `position`), for a thrown flag the flag round's `prev_position` at the tick it first
    ///   appears; for a round a client reconstructs from a `k_fire` event that event's
    ///   `position`. Exception: a flag round GameClient::rebuildMissingFlagProjectiles rebuilds
    ///   mid-flight gets the flag's mid-flight position at the rebuild tick (the rebuilt round's
    ///   `position` then), not the throw point. Carried unchanged by stepProjectile, snapshots and
    ///   replays. Not read by the simulation.
    Vec3Point<ExactLength> origin;
    /// The firing weapon's own catalogue row (weapon_table.hpp's weapon::WeaponType), set once at
    /// spawn by spawnFiredProjectile/spawnThrownProjectile/the protector -- the projectile's
    /// identity: its body, impact behavior and payload are the weapon's (projectileBody,
    /// projectileBehavior, projectilePayload), and resolveProjectileCollisions reads the
    /// direct-hit rule of that weapon (game/direct_hit.hpp: its round mass and `firing.hit_yield`)
    /// for a direct hit's push and damage. Never k_none on a live projectile; defaults to the ball
    /// launcher (a k_ball body). The vector this element lives in can hold a live mix of every
    /// weapon at once (fire a chaingun burst, then throw a grenade -- both coexist).
    weapon::WeaponType weapon = weapon::WeaponType::k_ball_launcher;
};

/// \brief What a shockwave part has done: the agent ids it pushed (first `agent_count`), the
///   flag round ids it pushed (first `flag_count`), each once, and how many times it bounced
///   (saturating at 255). Empty for every other round. On the wire for shockwave parts only.
struct ShockwaveHits {
    std::array<std::uint64_t, weapon::k_shockwave_max_pushes> agents{};
    std::uint8_t agent_count = 0;
    std::array<std::uint64_t, k_max_teams> flags{};
    std::uint8_t flag_count = 0;
    std::uint8_t bounces = 0;
    constexpr bool operator==(ShockwaveHits const&) const = default;
};

/// \brief What the step advances for a projectile in flight every tick.
struct ProjectileLive {
    /// mm, the ball's *center*, after this tick.
    Vec3Point<ExactLength> position;
    /// mm, its center before this tick -- the other end of this tick's swept path, for both
    /// collision (sweptSphere*Overlap) and rendering (a continuous capsule between the two, since a
    /// fast ball's position can visibly "jump" tick to tick otherwise).
    Vec3Point<ExactLength> prev_position;
    /// mm/s (typed authoritative state).
    Vec3<ExactSpeed> velocity;
    /// Set by stepProjectile/resolveProjectileCollisions on a despawn-triggering impact (or a
    /// grenade's hard fuse); read by the tick loop to both erase this entry AND, if
    /// yieldPropertiesForWeapon(weapon).has_explosion, spawn an Explosion at its last position.
    bool should_despawn = false;
    /// The projectile's current motion regime -- k_free for every round but a sticky one that has
    /// stuck to a surface (k_stuck) or to an agent (k_attached), or a mine that has settled
    /// (k_hover); see ProjectileMotion's own comment. Drives stepProjectile's per-motion rules.
    ProjectileMotion motion = ProjectileMotion::k_free;
    /// Countdown to detonation once armed (a sticky round after it has stuck or attached):
    /// decremented by stepProjectile each tick while it is > 0 (stuck, attached, or flying again
    /// after coming loose), 0 meaning "not armed", and reaching 0 detonates it. Stays 0 for every
    /// non-sticky weapon.
    NanosecondI64 armed_remaining_ns = 0 * ns;
    /// The agent a k_attached round rides on (`AgentSpawn::agent_id`); 0 and unread otherwise.
    std::uint64_t attached_agent = 0;
    /// A k_attached round's offset from its agent's `position` in world axes (exact mm); zero
    /// otherwise.
    Vec3<ExactLength> attach_offset{};
    /// The tick of the step that carried this round out of the map rectangle (inside is
    /// `|x| <= width/2`, `|y| <= depth/2`; a stored whole-mm centre exactly on the edge is still
    /// inside), empty while it never has. A step with no contact stamps it when its free motion
    /// leaves the rectangle. A step that hit something stamps it only when the round still
    /// reached the boundary crossing (within `k_ground_epsilon_mm`) with its velocity pointing
    /// outward. Set once by stepProjectile and never cleared by it; cleared only by
    /// resolveProjectileCollisions when the round hits an agent on the tick it was stamped (see
    /// there). Rides the wire.
    std::optional<TickPoint> left_map_at;
    /// A shockwave part's pushed targets and bounce count (`ShockwaveHits`); empty for every other
    /// round. Rides the wire for shockwave parts only.
    ShockwaveHits shockwave_hits;
};

/// \brief Step-local values of a projectile: never serialized, cleared by the step that
///   writes them.
struct ProjectileScratch {
    /// Transient, never serialized, reset to -1 by every stepProjectile call before it decides
    /// this tick's contacts: the index, into the `solids` span that tick's kernel calls shared
    /// (physics/deployable_step.hpp's worldSolids -- map structures first, then one entry per
    /// WorldState::deployables element, in order), of the structure/deployable this round
    /// impacted this tick, or -1 on a tick with no structure/deployable impact at all. An index
    /// `>= map.structures.size()` names deployables[index - map.structures.size()] -- how
    /// stepWorld (world_step.cpp) attributes a round's direct-hit damage to a deployable without
    /// stepProjectile itself needing to know about DeployableState.
    std::int32_t impact_solid = -1;
    /// Transient, never serialized: true iff the stepProjectile call that produced this state
    /// turned a `k_free` round without a running countdown into `k_stuck` (it stuck on this
    /// tick's surface contact, at the end of its `prev_position` -> `position` segment); false
    /// after every other call (a loose round with a running countdown that sticks included) and by
    /// default. A landing round (`k_landing`) coming to rest sets it too.
    /// `resolveProjectileCollisions` still sweeps such a round against the agents, unless its
    /// behavior is `k_landing`.
    bool stuck_this_tick = false;
    /// Transient, never serialized: true iff the stepProjectile call that produced this state
    /// reflected a surface contact (terrain, ceiling, map-edge wall, region boundary, structure or
    /// deployable face) whose velocity component into the face was at least
    /// k_bounce_event_min_speed_mm_s, and the round is still `k_free` and not despawning after
    /// that call (a round that sticks, lands, settles into a hover or despawns at the contact does
    /// not count); false after every other call and by default. Rebounds off agents and other
    /// rounds (resolveProjectileCollisions) never set it.
    bool bounced_this_tick = false;
    /// Transient, never serialized: the agent whose capsule this round's own contact ended it on
    /// this tick -- set by resolveProjectileCollisions only where a direct agent hit despawns a
    /// round that neither bounces nor sticks; empty after every other call, which resets it on
    /// every round first. Empty for a proximity detonation, a surface/structure/deployable contact,
    /// a fuse, lifetime or round-round end, an attach and a bounce -- with one exception: a round
    /// stepProjectile already marked for despawn this tick (a surface contact, fuse or lifetime)
    /// that the direct sweep in the same call then hits on an agent gets that agent's id, like any
    /// other non-bouncing, non-sticking direct hit. Read by stepWorld's blast pass
    /// (HitDelivery::k_own_contact_blast). Optional because the local ego's agent id is 0.
    std::optional<std::uint64_t> struck_agent;
    /// Transient, never serialized: when the stepProjectile call that produced this state brought
    /// a landing round (`k_landing`, the flag) to rest (`stuck_this_tick` set through a floor
    /// contact), the outward unit normal of the floor-facing contact (normal z >=
    /// `k_walk_support_cos`) that landed it -- of several such contacts in the tick, the one with
    /// the greatest z, the first found on a tie; `(0, 0, 1)` when it came to rest through the
    /// containment backstop (no face normal). The zero vector after every other call (a round
    /// that did not come to rest this tick, a non-landing round, a round already at rest) and by
    /// default.
    Vec3<double> rest_normal{};
};

/// \brief One live projectile in flight -- the element type of WorldState::projectiles, which can
///   hold a live mix of every weapon::ProjectileType at once.
/// \detail Field-by-field semantics are documented on ProjectileSpawn, ProjectileLive and
///   ProjectileScratch.
struct ProjectileState {
    ProjectileSpawn spawn;
    ProjectileLive live;
    ProjectileScratch scratch;
};

}  // namespace unbound
