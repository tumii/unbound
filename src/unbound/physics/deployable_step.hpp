/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief `deployableSolid(d)` for every `d` in `deployables`, in order. Pure.
[[nodiscard]] std::vector<StructurePrimitive> deployableSolids(
    std::vector<DeployableState> const& deployables);

/// \brief `map.structures` followed by `deployableSolids(deployables)`: a copy, for tests
///   that want one vector; code outside the kernel builds `SolidSet{map,
///   deployableSolids(deployables)}`.
/// \detail Index `i < map.structures.size()` is a map structure; index `map.structures.size() +
///   k` is `deployables[k]`. Pure; allocates one vector per call.
[[nodiscard]] std::vector<StructurePrimitive> worldSolids(
    GameMap const& map, std::vector<DeployableState> const& deployables);

/// \brief Applies `damage` to `deployable`: shield absorbs first, the overflow reaches
///   `hitpoints` (floored at 0); `last_damage` is set to `now` whenever `damage > 0`.
/// \pre None; every input is answered.
/// \detail No reduction: unlike physics_world.hpp's applyDamage, the overflow lands whole.
///   `damage <= 0` is a no-op that returns 0 and leaves `last_damage` alone; a fully-wasted hit
///   (already at 0/0) returns 0 but still touches `last_damage`. Returns the hitpoints actually
///   removed (shield + hitpoints). Pure with respect to everything but its first argument.
[[nodiscard]] std::int32_t applyDeployableDamage(DeployableState& deployable, std::int32_t damage,
                                                 TickPoint now);

/// \brief One tick of shield regeneration: the deployable with `shield` advanced toward
///   `shield_max`.
/// \detail Gate and rate identical to an agent's: no regen while `now - *last_damage <
///   k_shield_regen_delay`; otherwise `shield += shieldRegenRateHpPerSecond(seconds since the
///   gate opened) * k_physics_tick`, integrated in double and clamped to [0, shield_max] BEFORE
///   narrowing to int32_t (same clamp-then-narrow rule as stepShield, vitals_step.hpp). A
///   never-damaged deployable regenerates from tick 0. `shield_max == 0` returns the input
///   unchanged. Pure.
[[nodiscard]] DeployableState stepDeployableShield(DeployableState const& deployable,
                                                   TickPoint now);

/// \brief Where a placement puts a deployable and whether it starts in flight.
struct DeployPlacement {
    Vec3Point<ExactLength> center;  ///< the placed centre (int mm)
    bool falls = false;             ///< true: the deployable starts falling (stepDeployableFall)
};

/// \brief Where the arm puts a placed deployable of `kind`, and whether it falls: along the
///   horizontal aim from the placer's capsule centre (`aim_target`, else `view_yaw` when the aim
///   has no horizontal part), at a reach clamped to [suit radius + half extent +
///   k_deploy_clearance_mm, k_deploy_reach_max_mm]; the centre sits half the kind's height above
///   the height chosen below.
/// \detail A downward clearanceAlong cast from k_deploy_probe_up_mm above the placer's feet (range
///   k_deploy_probe_range_mm, step k_deploy_probe_step_mm) finds the ground at the spot: its first
///   solid sample. Then, with feet_z the placer's feet height:
///   - start sample already solid (the spot is inside a wall or structure): feet_z, no fall;
///   - ground found and the placer `grounded`: the ground, no fall;
///   - ground found, placer airborne, ground at or above feet_z: the ground, no fall;
///   - ground found below feet_z with the placer airborne, or no ground within the cast (any
///     placer): feet_z, and `falls` is true.
///   Deployables are not ground here (map solids only). The kind enters only through
///   `deployableHalfExtents(kind)` (kinematics/deployable.hpp): its `x` is the half extent in the
///   minimum reach and its `z` half the height (the centre sits `z` above the chosen height), so
///   two kinds with different half extents (e.g. the marker and the protector turret) get
///   different centres from the same placer and aim. Pure; int-mm centre.
/// \todo ISSUE 26-10-01-06 No feedback for a refused deployable placement
/// \todo ISSUE 26-10-01-19 Marker/turret test and script nits
[[nodiscard]] DeployPlacement deployPlacement(PlayerState const& placer,
                                              Vec3Point<ExactLength> aim_target,
                                              std::uint16_t view_yaw, GameMap const& map,
                                              DeployableKind kind);

/// \brief The DeployableState a placement of `kind` by `placer` becomes, at `center` with `id`.
/// \pre `kind != k_box`; `id != 0`.
/// \detail `owner` is always the placer; `team_id` is the placer's team for every kind EXCEPT
///   `k_mine`, which is always 0 (team-less: damageable and triggerable by anyone, so a teammate
///   can clear a mine in your own base). `yaw`/`aim_yaw` = `yaw` (the placer's view yaw); mine:
///   hitpoints 1, no shield, payload = `weapon::payload(placer.spawn.arm_weapon)`,
///   `mine_arm_remaining_ns = k_mine_arm_delay_ns`, `mine_armed = false` (a placed mine is inert
///   for `k_mine_arm_delay_ns`, see `stepMine`), `mine_hovers = false` (a placed mine is always a
///   ground mine); protector: Protector::hitpoints / Protector::shield; marker: hitpoints and
///   hitpoints_max = Marker::hitpoints, shield and shield_max = Marker::shield, `aim_pitch` 0,
///   `aim_yaw_rate` 0, `marked_agent` empty. No kind carries a lifetime -- a mine stays alive until
///   destroyed; it is pruned only by damage, a chain-reaction blast, leaving the map's play bounds,
///   or `GameServer::resetAgent`'s own detonate-on-switch. The play-bounds cull is stepWorld's: on
///   the same tick a live deployable's centre x/y fails `boundsContain(effectivePlayBounds(map),
///   ...)` (so a circle play area culls by the circle, not its bounding square), its hitpoints go
///   to 0 without a blast and a `DeployableDestroyedEvent` with killer 0 is emitted. Pure.
[[nodiscard]] DeployableState placedDeployable(DeployableKind kind, PlayerState const& placer,
                                               std::uint16_t yaw, Vec3Point<ExactLength> center,
                                               std::uint64_t id);

/// \brief The mine deployable a settling hover-mine projectile becomes: centre = its position
///   (mid-air allowed), owner/payload copied, `team_id = 0` regardless of the
///   projectile's own `owner_team` (team-less, same rule as
///   `placedDeployable`'s `k_mine` case), yaw 0, mine numbers as placedDeployable (no lifetime,
///   see its own doc; `mine_arm_remaining_ns`/`mine_armed` seeded the same inert-for-
///   `k_mine_arm_delay_ns` way), payload = `projectilePayload(projectile)`, `mine_hovers =
///   contactRule(projectile, projectile.spawn.spawn_timestamp).hovers`
///   -- always `true` under this function's own `\pre` (only a hovering round ever settles into
///   a deployable), derived rather than hardcoded so a future hovering behavior inherits the
///   two-disc render without a second call site to update.
/// \pre `projectileBehavior(projectile) == k_hover` (a thrown mine); `id != 0`.
[[nodiscard]] DeployableState mineFromProjectile(ProjectileState const& projectile,
                                                 std::uint64_t id);

/// \brief Distance in whole mm from `mine_center` to the closest point of `agent`'s capsule
///   surface: the distance from `mine_center` to the capsule's axis segment (the same segment
///   `stepMine` builds from
///   `agent.live.body.position`/`suit::describe(suit).height`/`suit::describe(suit).radius`) minus
///   `suit::describe(agent.spawn.suit_type).radius`, never below 0 (a centre on or inside the
///   capsule gives 0), rounded to the nearest mm.
/// \detail A heavy and a light standing at the same axis distance are NOT equally near by this
///   measure -- a heavy's larger radius makes its surface closer -- which is the point: two suits
///   whose surfaces sit at the same distance from the mine are equally near it regardless of which
///   has the bigger capsule. Pure.
[[nodiscard]] std::int32_t mineSurfaceDistanceMm(Vec3Point<ExactLength> const& mine_center,
                                                 PlayerState const& agent);

/// \brief One mine tick: `next` with the arming timer/alert advanced, `detonate` when it must
///   explode this tick.
/// \pre `mine.spawn.kind == k_mine`; `dt > 0`.
/// \detail No friend-or-foe: every agent with `armor > 0` and `spawn_hold_remaining_ns == 0`
///   counts -- the placer, their teammates and every enemy alike. The placer gets no grace: a
///   placer still inside the capture radius when the mine arms (`k_mine_arm_delay_ns` after it
///   is placed or settles; a falling mine counts down and is stepped in flight) is tracked like
///   anyone else and sets the mine off by walking out, so it has to leave before the mine arms.
///   `ds` = the smallest `mineSurfaceDistanceMm(mine.live.center, agent)` over the qualifying
///   agents, int mm (or none with no such agent at all). Only
///   this single nearest agent is tracked: while agent A stays nearest and does not retreat,
///   another agent B passing farther out than A neither alerts nor detonates the mine, even if B
///   approaches and leaves again (a nearer stationary agent does mask a farther agent's fly-by;
///   there is no per-agent state). Rules in order: 1) Unarmed (`!mine.live.mine_armed`):
///   `next.mine_arm_remaining_ns = max(0, mine.
///      mine_arm_remaining_ns - dt)`; `next.mine_alert = false`, `next.mine_nearest_mm = 0`; once
///      the countdown reaches 0 this tick, `next.mine_armed = true` and `next.mine_armed_at =
///      now`. Never detonates (an unarmed mine is inert even on contact -- a mine explodes on
///      contact only once armed, which it becomes when the timer expires;
///      damage still destroys it through the ordinary damage path regardless of arming).
///   2) Armed, no such agent at all: `next.mine_alert = false`, `next.mine_nearest_mm = 0`, no
///      detonation.
///   3) Armed, contact: detonates if ANY qualifying agent's own `mineSurfaceDistanceMm` is `<=`
///      `k_mine_radius_mm`, evaluated independently per agent -- NOT a function of `ds`/the single
///      nearest agent (a closer agent standing just outside its own, smaller, suit radius must
///      never mask a farther agent who IS touching its own, larger, suit radius; "an armed mine
///      detonates on contact" is a per-agent test). Mathematically identical to comparing the
///      agent's own capsule-axis distance against `suit::describe(agent).radius +
///      k_mine_radius_mm`, since `mineSurfaceDistanceMm` only subtracts that same radius before
///      clamping at 0.
///   4) Armed, `mine.live.mine_alert && ds > mine.live.mine_nearest_mm`: detonates (the tracked
///      agent's surface distance rose -- "retreat after alert"; `mine_nearest_mm` is 0 whenever
///      `!mine_alert`, so this never fires the tick alert first turns on).
///   5) Armed, otherwise: `next.mine_alert = ds <= capture radius` (`grenade blast radius *
///      k_mine_arm_fraction_percent / 100`), `next.mine_nearest_mm = next.mine_alert ? ds : 0`.
///      Never detonates. A mine with nothing ever nearby simply never detonates -- it has no
///      lifetime of its own. Damage from ANY agent, teammate or
///      not, can still destroy the mine through the ordinary damage path regardless of this
///      function's own arming/contact state: `placedDeployable`/`mineFromProjectile` stamp every
///      mine's `team_id = 0`, so `physics_world.hpp`'s `damageLands(source_team, 0, friendly_fire)`
///      always lands (a mine is team-less, not just friend-or-foe-free on contact). Pure.
struct MineTick {
    DeployableState next;
    bool detonate = false;
};
[[nodiscard]] MineTick stepMine(DeployableState const& mine, std::vector<PlayerState> const& agents,
                                TickPoint now, NanosecondI64 dt);

namespace detail {

/// \brief The owner/team hostility rule both `hostileToDeployable` overloads share: with both
///   teams numbered (non-zero), a different team; otherwise (FFA, or either side world-owned) a
///   different owner id.
[[nodiscard]] constexpr bool hostileToDeployableByOwnerTeam(std::uint64_t owner,
                                                            std::uint8_t team_id,
                                                            DeployableState const& d) {
    if (team_id != 0 && d.spawn.team_id != 0) return team_id != d.spawn.team_id;
    return owner != d.spawn.owner;
}

}  // namespace detail

/// \brief Whether projectile `p` is a target for deployable `d`: with both teams numbered, a
///   different team; otherwise (FFA / world-owned) a different owner.
[[nodiscard]] constexpr bool hostileToDeployable(ProjectileState const& p,
                                                 DeployableState const& d) {
    return detail::hostileToDeployableByOwnerTeam(p.spawn.owner, p.spawn.owner_team, d);
}

/// \brief Whether agent `agent` is hostile to deployable `d` -- the same owner/team rule as the
///   projectile overload (`detail::hostileToDeployableByOwnerTeam`), applied to
///   `AgentSpawn::agent_id`/`team_id` instead of a projectile's `owner`/`owner_team`. Not read by
///   `stepMine` (a mine has no friend-or-foe of its own); read by `stepMarker`'s target and mark
///   rules, and kept for any other deployable that wants an owner/team check.
[[nodiscard]] constexpr bool hostileToDeployable(PlayerState const& agent,
                                                 DeployableState const& d) {
    return detail::hostileToDeployableByOwnerTeam(agent.spawn.agent_id, agent.spawn.team_id, d);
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
///   `Protector::turn_rate_max_rad_per_s`/`Protector::turn_accel_max_rad_per_s2`
///   (unbound/common/weapon/protector.hpp) -- toward the
///   closest hostile large projectile within Protector::track_radius, aim pitch snapped straight to
///   it (unlimited), and -- when the cooldown is spent AND the lead solution sits within
///   `Protector::fire_cone_rad` of the turret's current aim yaw -- one round of the
///   `Protector::gun` row from `center + dir * Protector::muzzle`. Once a target disappears
///   (destroyed, left range, or nothing hostile was ever in range), the turret keeps firing at the
///   frozen last hittable point
///   -- its own `aim_yaw`/`aim_pitch` at the moment the target was lost -- for `burst_remaining`
///   more rounds, so it never stops covering a spot a live target could have just vacated; any tick
///   a live target IS found, tracking resumes immediately and `burst_remaining` is topped back up.
/// \pre `turret.spawn.kind == k_protector_turret`; `dt > 0`.
/// \detail Candidates: `!isSmall(kind) && !should_despawn && motion == k_free &&
///   hostileToDeployable`, a body other than `k_shockwave` (a push wave part is never a target)
///   and a behavior other than `k_landing` (a flying flag is never a target); ties by lowest index.
///   Per body kind: every kind but the small ones (bullets and the rail slug) and `k_shockwave` is
///   a target -- the disc, the bolt, the thrown grenade, the launchers' shell
///   (`k_launcher_grenade`) and the mortar shell alike. WITH a live target: the yaw turn is a
///   deterministic trapezoidal profile (`turnYawLimited` toward `yawToQuantum` of the lead
///   bearing): with `Protector::turn_rate_max_rad_per_s` and `Protector::turn_accel_max_rad_per_s2`
///   (accelerate, cruise, brake on the step-ahead error, then land exactly on the bearing at rate 0
///   and hold it while the bearing stands still) -- `aim_yaw_rate` carries the resulting rate
///   forward tick to tick (quantized angle units/second, `common/angle.hpp`'s
///   `angleUnitsPerSecondFromRadians`); `next.burst_remaining` is set to
///   `Protector::burst_shots_after_target_lost` every such tick, whether or not it fires this tick.
///   Reaching the cooldown with the yaw still outside `Protector::fire_cone_rad` withholds the shot
///   WITHOUT spending the cooldown (it stays clamped at 0, so the very next tick the aim is within
///   the cone fires immediately) -- this is what lets a fast-moving or reversing target cost the
///   turret a shot it would otherwise have made. WITHOUT a live target: if
///   `turret.live.burst_remaining > 0`, the aim (yaw, pitch AND `aim_yaw_rate`) is left exactly as
///   it was (no target to turn toward) and, once the cooldown is spent, a round fires straight
///   along that frozen aim, decrementing `next.burst_remaining` by one; if
///   `turret.live.burst_remaining == 0`, the aim and `burst_remaining` are both left exactly as
///   they were and no round fires. The round: kind = the `Protector::gun` row's projectile, weapon
///   = `Protector::gun`, owner = turret.spawn.owner, owner_team = turret.spawn.team_id, id =
///   deployableProjectileId(turret.spawn.id, rounds_fired), velocity = dir * muzzle speed (int
///   mm/s), spawn_timestamp = now; `rounds_fired` increments and the cooldown restarts at
///   `weapon::describe(Protector::gun).cooldown`. Pure.
struct ProtectorTick {
    DeployableState next;
    std::optional<ProjectileState> round;
};
/// \note The round leaves along the lead bearing while the drawn barrel shows `aim_yaw`; the two
///   differ by at most `fire_cone_rad`.
[[nodiscard]] ProtectorTick stepProtector(DeployableState const& turret,
                                          std::vector<ProjectileState> const& projectiles,
                                          TickPoint now, NanosecondI64 dt);

/// \brief One yaw step under a turn-rate and turn-acceleration limit: the yaw reached (quantized,
///   common/angle.hpp) and the turn rate carried into the next tick (quantized angle units/second,
///   `angleUnitsPerSecondFromRadians`, rounded to the nearest unit).
struct YawStep {
    std::uint16_t yaw = 0;
    std::int32_t yaw_rate = 0;
};

/// \brief Whether a new deployable of `kind` centred at `center` would overlap a live one.
/// \pre `kind != k_box`.
/// \detail With `h = deployableHalfExtents(kind)`: true iff some `d` in `deployables` with
///   `d.live.hitpoints > 0` -- skipping a `k_protector_turret` owned by `*replaced_owner` when it
///   is set (any other kind of that owner, and any other owner's protector, still counts) -- has a
///   horizontal centre distance `< hypot(h.x, h.y) + hypot(d.spawn.half_extents.x,
///   d.spawn.half_extents.y)` AND `|center.z - d.live.center.z| < h.z + d.spawn.half_extents.z`
///   (bounding circles in plan, yaw-free; strict, so touching at either sum does not block). Every
///   kind blocks and is blocked, any owner, any team; an empty list never blocks. Pure.
[[nodiscard]] bool placementBlocked(DeployableKind kind, Vec3Point<ExactLength> center,
                                    std::vector<DeployableState> const& deployables,
                                    std::optional<std::uint64_t> replaced_owner);

/// \brief One yaw step toward `target_yaw` under a turn-rate and turn-acceleration limit: the
///   tower rule of the protector and the marker.
/// \pre `rate_max > 0` (rad/s); `accel_max > 0` (rad/s^2); `dt > 0`; `accel_max * dt_s <=
///   rate_max`.
/// \detail Works in radians: `y = yawFromQuantum(yaw)`, `r =
///   radiansFromAngleUnitsPerSecond(yaw_rate)`, `dt_s` = dt in seconds, `e` = the shortest signed
///   angle from `y` to `yawFromQuantum(*target_yaw)` in (-pi, pi] (the shorter way round).
///   With a target, in this order:
///   1. LAND: when `|r| <= accel_max * dt_s` and `|e| <= accel_max * dt_s^2` the result is
///      exactly `{*target_yaw, 0}`.
///   2. Otherwise, with the step-ahead error `e_next = e - r * dt_s`: the desired rate is 0 when
///      `r` turns toward the target (same sign as `e`, non-zero) and `sign(e) * e_next <= r^2 /
///      (2 * accel_max)` -- the step-ahead error is within the braking distance or already past
///      the target -- else `sign(e) * rate_max` (0 for `e == 0`).
///   Without a target the desired rate is 0 (the rate decays). Outside LAND the rate moves toward
///   the desired rate by at most `accel_max * dt_s`, is clamped to `[-rate_max, rate_max]`, and
///   the new yaw is `y + new_rate * dt_s`; the result is `yawToQuantum(new yaw)` and
///   `llround(angleUnitsPerSecondFromRadians(new_rate))`.
///   Promises for every call, LAND included: `|new rate| <= rate_max`; `|new rate - r| <=
///   accel_max * dt_s` (+1 unit of rounding); the yaw moves by at most `rate_max * dt_s` (+1
///   quantum); the turn takes the shorter way round. For a fixed target, from any yaw and any rate
///   within `+/- rate_max`, repeated calls reach `{target, 0}` within `T = 2 * rate_max /
///   accel_max + 2 * sqrt(2 * pi / accel_max) + 0.5` s of ticks and then return `{target, 0}`
///   unchanged on every further call. The step stepProtector and stepMarker take each tick. Pure.
[[nodiscard]] YawStep turnYawLimited(std::uint16_t yaw, std::int32_t yaw_rate,
                                     std::optional<std::uint16_t> target_yaw, double rate_max,
                                     double accel_max, NanosecondI64 dt);

/// \brief One marker tick: target choice, turn, and the mark.
/// \pre `turret.spawn.kind == k_marker_turret`; `turret.live.hitpoints > 0`; `dt > 0`.
/// \detail `emitter = markerEmitterPoint(turret)`; every ray below is `castLaserRay(agents, map,
///   nullopt, emitter, dir, Marker::range, k_marker_laser_solid_step_mm)`
///   (physics/laser_ray.hpp; agents' capsules and map solids, deployables are not solid).
///   1. Candidates: agents with `vitals.armor > 0`, `vitals.spawn_hold_remaining_ns == 0` and
///      `hostileToDeployable(agent, turret)`, whose capsule centre (feet + suit height / 2) is
///      farther than 0 and at most `Marker::range` from the emitter, and in line of sight: the
///      ray along `unit(centre - emitter)` ends on that agent (`agent_id` equals its id).
///   2. Target: the candidate with the smallest emitter-to-centre distance (ties: the lower
///      `agent_id`). `next.tracked_agent` = the target's `agent_id`, or empty without a target.
///   3. Turn: `turnYawLimited(turret.live.aim_yaw, turret.live.aim_yaw_rate, target bearing,
///      Marker::turn_rate_max_rad_per_s, Marker::turn_accel_max_rad_per_s2, dt)`, the target
///      bearing being `yawToQuantum(atan2(dy, dx))` of `centre - emitter`, or nullopt (the rate
///      decays) without a target. `aim_pitch` snaps to `pitchToQuantum(asin(dz / distance))` of the
///      target (so within `+/- k_pitch_quarter_turn_units`), unchanged without a target.
///   4. Mark: the ray along `markerAimDirection(next)` (the turned emitter's aim);
///      `next.marked_agent` is its `agent_id` when that agent is in `agents`, has
///      `vitals.armor > 0` and `vitals.spawn_hold_remaining_ns == 0`, and
///      `hostileToDeployable(agent, turret)`, else
///      nullopt (a dead agent or one in spawn hold is never marked, like step 1's candidates). So a
///      mark needs the beam to actually rest on an enemy: not while still turning onto it, and not
///      through a teammate standing in the way.
///   Every ray tests the capsule of every agent in `agents`, dead (`armor <= 0`) and spawn-held
///   ones included: such an agent first on the ray blocks it, so a live enemy behind it is neither
///   a candidate (step 1) nor marked (step 4).
///   Every other field is copied. Pure.
/// \todo ISSUE 26-12-08-60 Decide: should a dead or spawn-held agent block the marker's beam
[[nodiscard]] DeployableState stepMarker(DeployableState const& turret,
                                         std::vector<PlayerState> const& agents, GameMap const& map,
                                         NanosecondI64 dt);

}  // namespace unbound
