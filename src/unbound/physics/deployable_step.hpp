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

/// \brief Count of live (`hitpoints > 0`) `DeployableKind::k_mine` deployables in `deployables`
///   owned by `owner`.
/// \detail Feeds two consumers off the one count: `step()`'s grenade-pouch refill cap (2026-09-07
///   developer finding "do not regenerate mines that are placed but cross out those fields") and
///   the HUD arm row's own crossed-out pips (`app::HudStateInput::live_owned_mines`). Saturates at
///   255 rather than wrapping, though no loadout's own carry capacity comes close. Pure.
[[nodiscard]] std::uint8_t liveMineCountForOwner(std::vector<DeployableState> const& deployables,
                                                 std::uint64_t owner);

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
///   damage_percent halved for k_kinetic; protector: k_protector_hitpoints / k_protector_shield.
///   Neither kind carries a lifetime any more (2026-09-07 developer finding: a mine "should stay
///   alive until destroyed") -- a mine is pruned only by damage, a chain-reaction blast, leaving
///   the map's play bounds, or `GameServer::resetAgent`'s own detonate-on-switch. Pure.
[[nodiscard]] DeployableState placedDeployable(DeployableKind kind, PlayerState const& placer,
                                               PlayerInputState const& input,
                                               Vec3Point<ExactLength> center, std::uint64_t id);

/// \brief The mine deployable a settling hover-mine projectile becomes: centre = its position
///   (mid-air allowed), owner/team/payload/damage_percent copied, yaw 0, mine numbers as
///   placedDeployable (no lifetime, see its own doc).
/// \pre `projectile.kind == k_grenade && projectile.chassis == k_mine`; `id != 0`.
[[nodiscard]] DeployableState mineFromProjectile(ProjectileState const& projectile,
                                                 std::uint64_t id);

/// \brief One mine tick: `next` with arming advanced, `detonate` when it must explode.
/// \pre `mine.kind == k_mine`.
/// \detail Only agents `hostileToDeployable(agent, mine)` (a different team when both are
///   numbered, otherwise a different owner -- so the placer and their own teammates never arm,
///   approach/retreat-detonate or contact-detonate the mine; 2026-09-07 developer playtest:
///   "mines go into the placer's team, not triggering on any teammate") count toward `d` = nearest
///   hostile-agent distance from the centre to that agent's capsule axis segment, int mm; R =
///   grenade blast radius (6000 mm), arm radius = R * k_mine_arm_fraction_percent / 100. Rules in
///   order: no hostile agent at all disarms (no other change, even with friendly agents present);
///   contact (`d <= suitRadiusMm + k_mine_radius_mm`) detonates; `mine_armed && d >
///   mine_nearest_mm` detonates; then `mine_armed = (mine_armed || d <= arm radius) && d <= R`,
///   `mine_nearest_mm = d`. The arming tick never detonates. A mine with nothing nearby simply
///   never detonates -- it has no lifetime of its own (2026-09-07 developer finding). Damage from
///   a teammate still cannot destroy the mine (`applyDeployableDamage`/`damageLands`'s own rule,
///   unchanged). Pure.
struct MineTick {
    DeployableState next;
    bool detonate = false;
};
[[nodiscard]] MineTick stepMine(DeployableState const& mine,
                                std::vector<PlayerState> const& agents);

namespace detail {

/// \brief The owner/team hostility rule both `hostileToDeployable` overloads share: with both
///   teams numbered (non-zero), a different team; otherwise (FFA, or either side world-owned) a
///   different owner id.
[[nodiscard]] constexpr bool hostileToDeployableByOwnerTeam(std::uint64_t owner,
                                                            std::uint8_t team_id,
                                                            DeployableState const& d) {
    if (team_id != 0 && d.team_id != 0) return team_id != d.team_id;
    return owner != d.owner;
}

}  // namespace detail

/// \brief Whether projectile `p` is a target for deployable `d`: with both teams numbered, a
///   different team; otherwise (FFA / world-owned) a different owner.
[[nodiscard]] constexpr bool hostileToDeployable(ProjectileState const& p,
                                                 DeployableState const& d) {
    return detail::hostileToDeployableByOwnerTeam(p.owner, p.owner_team, d);
}

/// \brief Whether agent `agent` is hostile to deployable `d` -- the same owner/team rule as the
///   projectile overload (`detail::hostileToDeployableByOwnerTeam`), applied to
///   `PlayerState::agent_id`/`team_id` instead of a projectile's `owner`/`owner_team`. `stepMine`
///   uses this so a mine never arms, approaches/retreats or contact-detonates on its own placer or
///   their teammates.
[[nodiscard]] constexpr bool hostileToDeployable(PlayerState const& agent,
                                                 DeployableState const& d) {
    return detail::hostileToDeployableByOwnerTeam(agent.agent_id, agent.team_id, d);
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

/// \brief One protector tick: cooldown decayed, aim yaw turned -- under
/// `k_protector_turn_rate_max`/
///   `k_protector_turn_accel_max` (deployable.hpp) -- toward the closest hostile large projectile
///   within k_protector_track_radius_mm, aim pitch snapped straight to it (unlimited), and --
///   when the cooldown is spent AND the lead solution sits within `k_protector_fire_cone_rad` of
///   the turret's current aim yaw -- one chaingun-S round from `center + dir *
///   k_protector_muzzle_mm`. Once a target disappears (destroyed, left range, or nothing hostile
///   was ever in range), the turret keeps firing at the frozen last hittable point -- its own
///   `aim_yaw`/`aim_pitch` at the moment the target was lost -- for `burst_remaining` more rounds,
///   so it never stops covering a spot a live target could have just vacated; any tick a live
///   target IS found, tracking resumes immediately and `burst_remaining` is topped back up.
/// \pre `turret.kind == k_protector_turret`; `dt > 0`.
/// \detail Candidates: `!isSmall(kind) && !should_despawn && motion == k_free &&
///   hostileToDeployable`; ties by lowest index. WITH a live target: the yaw turn is a
///   deterministic trapezoidal profile (`stepYawTowardTarget`, deployable_step.cpp): accelerates
///   at up to `k_protector_turn_accel_max` toward `+/- k_protector_turn_rate_max` while the
///   shortest signed angular error to the lead solution exceeds the current braking distance
///   (`rate^2 / (2*accel_max)`), else decelerates toward zero so the yaw settles on target instead
///   of overshooting -- `aim_yaw_rate` carries the resulting rate forward tick to tick (quantized
///   angle units/second, `core/angle.hpp`'s `angleUnitsPerSecondFromRadians`);
///   `next.burst_remaining` is set to `k_protector_burst_shots_after_target_lost` every such tick,
///   whether or not it fires this tick. Reaching the cooldown with the yaw still outside
///   `k_protector_fire_cone_rad` withholds the shot WITHOUT spending the cooldown (it stays clamped
///   at 0, so the very next tick the aim is within the cone fires immediately) -- this is what lets
///   a fast-moving or reversing target cost the turret a shot it would otherwise have made. WITHOUT
///   a live target: if `turret.burst_remaining > 0`, the aim (yaw, pitch AND `aim_yaw_rate`) is
///   left exactly as it was (no target to turn toward) and, once the cooldown is spent, a round
///   fires straight along that frozen aim, decrementing `next.burst_remaining` by one; if
///   `turret.burst_remaining == 0`, the aim and `burst_remaining` are both left exactly as they
///   were and no round fires. The round: kind k_chaingun_round, weapon k_chaingun_s, owner =
///   turret.owner, owner_team = turret.team_id, id = deployableProjectileId(turret.id,
///   rounds_fired), velocity = dir * muzzle speed (int mm/s), spawn_timestamp = now;
///   `rounds_fired` increments and the cooldown restarts at weaponSpec(k_chaingun_s).fire_cooldown.
///   Pure.
struct ProtectorTick {
    DeployableState next;
    std::optional<ProjectileState> round;
};
[[nodiscard]] ProtectorTick stepProtector(DeployableState const& turret,
                                          std::vector<ProjectileState> const& projectiles,
                                          TickPoint now, NanosecondI64 dt);

}  // namespace unbound
