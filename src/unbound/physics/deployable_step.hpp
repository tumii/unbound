#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"

namespace unbound {

/// \brief `map.structures` followed by `deployableSolid(d)` for every `d` in `deployables`, in
///   order -- the span every kernel call of one tick shares.
/// \detail Index `i < map.structures.size()` is a map structure; index `map.structures.size() +
///   k` is `deployables[k]`. Pure; allocates one vector per call (counts are tiny).
[[nodiscard]] std::vector<StructurePrimitive> worldSolids(
    GameMap const& map, std::vector<DeployableState> const& deployables);

/// \brief Applies `damage` to `deployable`: shield absorbs first, the overflow reaches
///   `hitpoints` (floored at 0); `last_damage` is set to `now` whenever `damage > 0`.
/// \pre None; every input is answered.
/// \detail Same contract as physics_world.hpp's applyDamage for a PlayerState: `damage <= 0`
///   is a no-op that returns 0 and leaves `last_damage` alone; a fully-wasted hit (already at
///   0/0) returns 0 but still touches `last_damage`. Returns the hitpoints actually removed
///   (shield + hitpoints). Pure with respect to everything but its first argument.
[[nodiscard]] std::int32_t applyDeployableDamage(DeployableState& deployable, std::int32_t damage,
                                                 TickPoint now);

/// \brief One tick of shield regeneration: the deployable with `shield` advanced toward
///   `shield_max`.
/// \detail Gate and rate identical to an agent's: no regen while `now - *last_damage <
///   k_shield_regen_delay`; otherwise `shield += shieldRegenRateHpPerSecond(seconds since the
///   gate opened) * k_physics_tick`, integrated in double and clamped to [0, shield_max] BEFORE
///   narrowing to int32_t (same clamp-then-narrow rule as step()'s own shield line). A
///   never-damaged deployable regenerates from tick 0. `shield_max == 0` returns the input
///   unchanged. Pure.
[[nodiscard]] DeployableState stepDeployableShield(DeployableState const& deployable,
                                                   TickPoint now);

/// \brief Where the arm puts a placed deployable of `kind`: along the horizontal aim from the
///   placer's capsule centre (`input.aim_target`, else `input.view_yaw` when the aim has no
///   horizontal part), at a reach clamped to [suit radius + half extent + k_deploy_clearance_mm,
///   k_deploy_reach_max_mm], on the ground found by a downward clearanceAlong cast from 1 m
///   above the placer's feet (range 4 m, step 50 mm); the returned centre sits half the kind's
///   height above that ground.
/// \detail No ground within range, or a start sample already solid (the spot is inside a wall),
///   places it at the placer's own feet height. Deployables are not ground (map solids only).
///   Pure; int-mm result.
[[nodiscard]] Vec3Point<ExactLength> deployPlacement(PlayerState const& placer,
                                                     PlayerInputState const& input,
                                                     GameMap const& map, DeployableKind kind);

/// \brief The DeployableState a placement of `kind` by `placer` becomes, at `center` with `id`.
/// \pre `kind != k_box`; `id != 0`.
/// \detail owner/team from the placer; `yaw`/`aim_yaw` = `input.view_yaw`; mine: hitpoints 1, no
///   shield, payload = placer.grenade.payload, damage_percent = weaponSpec(k_arm_throw).
///   damage_percent halved for k_kinetic, lifetime = chassisProperties(k_mine).lifetime;
///   protector: k_protector_hitpoints / k_protector_shield, unlimited lifetime. Pure.
[[nodiscard]] DeployableState placedDeployable(DeployableKind kind, PlayerState const& placer,
                                               PlayerInputState const& input,
                                               Vec3Point<ExactLength> center, std::uint64_t id);

/// \brief The mine deployable a settling hover-mine projectile becomes: centre = its position
///   (mid-air allowed), owner/team/payload/damage_percent copied, yaw 0, mine numbers as
///   placedDeployable, lifetime = chassisProperties(k_mine).lifetime.
/// \pre `projectile.kind == k_grenade && projectile.chassis == k_mine`; `id != 0`.
[[nodiscard]] DeployableState mineFromProjectile(ProjectileState const& projectile,
                                                 std::uint64_t id);

/// \brief One mine tick: `next` with lifetime/arming advanced, `detonate` when it must explode.
/// \pre `mine.kind == k_mine`; `dt > 0`.
/// \detail d = nearest agent distance from the centre to any agent's capsule axis segment, int
///   mm; R = grenade blast radius (6000 mm), arm radius = R * k_mine_arm_fraction_percent / 100.
///   Rules in order: lifetime reaching 0 this tick detonates; no agent at all disarms (no other
///   change); contact (`d <= suitRadiusMm + k_mine_radius_mm`) detonates; `mine_armed && d >
///   mine_nearest_mm` detonates; then `mine_armed = (mine_armed || d <= arm radius) && d <= R`,
///   `mine_nearest_mm = d`. The arming tick never detonates. Pure.
struct MineTick {
    DeployableState next;
    bool detonate = false;
};
[[nodiscard]] MineTick stepMine(DeployableState const& mine, std::vector<PlayerState> const& agents,
                                NanosecondI64 dt);

/// \brief Whether projectile `p` is a target for deployable `d`: with both teams numbered, a
///   different team; otherwise (FFA / world-owned) a different owner.
[[nodiscard]] constexpr bool hostileToDeployable(ProjectileState const& p,
                                                 DeployableState const& d) {
    if (p.owner_team != 0 && d.team_id != 0) return p.owner_team != d.team_id;
    return p.owner != d.owner;
}

/// \brief The linear-extrapolation lead: the unit direction from `origin` that meets a target at
///   `target_pos` moving at `target_vel` when the round flies straight at `round_speed`.
/// \pre `round_speed > 0`.
/// \detail Smallest positive root of |r + v t| = s t; no positive root => aim at the current
///   position; a zero vector => (1, 0, 0). Gravity and drag are ignored on both sides. Pure.
[[nodiscard]] Vec3<double> protectorAimDirection(Vec3<double> const& origin,
                                                 Vec3<double> const& target_pos,
                                                 Vec3<double> const& target_vel,
                                                 double round_speed);

/// \brief One protector tick: cooldown decayed, aim turned at the closest hostile large projectile
///   within k_protector_track_radius_mm, and -- when the cooldown is spent and a target exists --
///   one chaingun-S round from `center + dir * k_protector_muzzle_mm`.
/// \pre `turret.kind == k_protector_turret`; `dt > 0`.
/// \detail Candidates: `!isSmall(kind) && !should_despawn && motion == k_free &&
///   hostileToDeployable`; ties by lowest index. Without a target the aim is left as it was.
///   The round: kind k_chaingun_round, weapon k_chaingun_s, owner = turret.owner, owner_team =
///   turret.team_id, id = deployableProjectileId(turret.id, rounds_fired), velocity = dir *
///   muzzle speed (int mm/s), spawn_timestamp = now; `rounds_fired` increments and the cooldown
///   restarts at weaponSpec(k_chaingun_s).fire_cooldown. Pure.
struct ProtectorTick {
    DeployableState next;
    std::optional<ProjectileState> round;
};
[[nodiscard]] ProtectorTick stepProtector(DeployableState const& turret,
                                          std::vector<ProjectileState> const& projectiles,
                                          TickPoint now, NanosecondI64 dt);

}  // namespace unbound
