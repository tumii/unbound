/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/shockwave.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"

// The flag's own per-tick algorithm: holding, launching,
// planting, timed return, unearthing and the grab/return/capture touches. A free flag flies as a
// projectile of `weapon::WeaponType::k_flag_throw` through the projectile kernel
// (physics/projectile.hpp); this pass only launches it, mirrors it into `FlagState` and plants it
// once it has come to rest. Called from world_step.cpp's stepWorld.
// Every FlagEvent emitted here carries its flag's `FlagSpawn::zone_index` as `zone_index`, also
// where a comment below spells out only the event's other members.

namespace unbound {

/// \brief Releases `agent`'s arm from a flag (a grab's inverse): `arm.item =
///   armItemForWeapon(agent.spawn.arm_weapon)` (unbound/game/arm_item.hpp), `arm.items_ready = 0`
///   and `arm.refill_remaining_ns = 0`; nothing else changes. Shared by a capture, a throw, every
///   drop and the server's flag reset. Pure over `agent`.
void releaseFlagArm(PlayerState& agent);

/// \brief Makes flag `flag_index` of `*next` free as a flag projectile: `phase = k_flying`,
///   `holder = 0`, `launches + 1`, `position = pole_base`, `velocity = velocity`, and appends one
///   `ProjectileState` to `next->projectiles`: `weapon = k_flag_throw`, `id =
///   flagProjectileId(flag_index, launches)` (the incremented count), centre `pole_base + (0, 0,
///   r)` with `r` the `k_flag` body radius (`weapon::describe(ProjectileType::k_flag).radius`,
///   rounded to mm), `prev_position` the same point, `velocity`, `owner`, `owner_team = 0`,
///   `spawn_timestamp = next->tick`, `motion = k_free`, no countdown.
///   `return_remaining_ns` becomes `next->flag_return_ns` unless `keep_return_timer` (an
///   unearthing or a grapple pull keeps the running timer).
/// \pre `flag_index < next->flags.size() < 2^30`; the flag is not `k_flying` (its current
///   projectile would be left unclaimed; `advanceFlags` erases unclaimed flag projectiles).
/// \detail Emits no event and no `FireEvent` (callers emit their own `FlagEvent`). A launch before
///   `stepWorld`'s projectile step (the throw) takes its first step that tick; every later one on
///   the next tick. How the flag projectile meets the rest of the tick: the agent and proximity
///   passes skip it (in these projectile passes a flying flag passes through agents and never
///   hits, attaches or detonates; the touch pass `resolveFlagTouches` may catch it);
///   the projectile-pair pass and `applyExplosionForce` treat it as a `k_free` round without a
///   countdown, with the `k_flag` body: in the pair pass (velocity change scaled by
///   `k_flag_impulse_scale`, no cap) other rounds meet its hit volume (`sweptSphereFlagHit`, pole
///   base = centre - (0, 0, r)), it never triggers (it continues through every contact, its
///   velocity changed by the partner) while a triggering partner such as a disc despawns at the
///   contact; `applyExplosionForce` gives it the blast push `flagBlastVelocityDelta`
///   (physics/flag_hit_volume.hpp) at pole base `flagPoleBaseOf(centre)`; once it has come to rest
///   (`k_stuck`) neither moves it. A planted flag is an obstacle (see
///   `resolveProjectileCollisions`). Pure over its inputs.
void launchFlagProjectile(WorldState* next, std::size_t flag_index,
                          Vec3Point<ExactLength> pole_base, Vec3<ExactSpeed> velocity,
                          std::uint64_t owner, bool keep_return_timer = false);

/// \brief The flag projectile of flag `flag_index` of `world` as launchFlagProjectile builds it,
///   from the flag's current state: weapon k_flag_throw, id flagProjectileId(flag_index,
///   launches), centre `position + (0, 0, r)` (r the k_flag body radius,
///   weapon::describe(ProjectileType::k_flag).radius rounded to mm) and prev_position the same
///   point, the flag's velocity, `owner`, owner_team 0, spawn_timestamp `world.tick`, motion
///   k_free, no countdown. Pure.
/// \pre flag_index < world.flags.size().
[[nodiscard]] ProjectileState flagProjectileFromState(WorldState const& world,
                                                      std::size_t flag_index, std::uint64_t owner);

/// \brief Advances every flag of `*next` by one tick, index `i` in vector order.
///   `k_carried`: follows its holder (looked up by id in `next->agents`) while the holder is
///   present, has `armor > 0` and holds the flag (`arm.item == ArmItem::k_flag`), so the flag ends
///   the step at `position = holder.live.body.position` (the feet). Otherwise it drops through
///   `launchFlagProjectile` with zero velocity. The pole base is `holder.live.body.position` for a
///   present holder with `armor <= 0`, else the flag's own `position`: a missing holder, or a
///   present live holder whose arm no longer holds the flag (its body was replaced, e.g. a respawn
///   that kept the id), so the flag drops where the old body was last. Owner the old holder, return
///   timer reset. The holder's arm is restored (`arm_item = armItemForWeapon(arm_weapon)`, pouch
///   cleared) only when the holder is present and its arm item is `k_flag`; a replaced body's arm
///   is untouched. A `FlagEvent{k_dropped, old holder, flag team, 0}` is emitted; the return timer
///   does not decay on that tick. `k_flying`: looks up its projectile `flagProjectileId(i,
///   launches)` in `next->projectiles`. Found and `k_free`: the projectile's centre x/y is clamped
///   into `effectivePlayBounds(map)` (a rectangle clamps per axis and zeroes a clamped axis's
///   projectile velocity; a circle moves a centre outside it to clampToBoundsWholeMm -- whole mm,
///   inside the circle exactly -- and removes the outward radial velocity component (radial at
///   the clampToBounds point) when it is positive, velocity rounded to whole mm/s), then
///   `position` = its centre minus `(0, 0, r)` (`r` the `k_flag` body radius, rounded to mm) and
///   `velocity` = its velocity. Found and not `k_free` (it has come to rest): `phase = k_dropped`,
///   `position` = its centre minus `(0, 0, r)`, velocity zero, `plant_normal` = its
///   `scratch.rest_normal` with each component rounded to the `k_attach_normal_scale` grid, or
///   `(0, 0, 1)` when `rest_normal` is the zero vector; the projectile is erased. Not found
///   (a world replayed without its projectiles, e.g. from a snapshot on a joined client):
///   position and velocity are held, still `k_flying`. `k_flying` and `k_dropped` then decay
///   `return_remaining_ns` by `dt` (floored at 0); reaching 0 erases a flying flag's projectile
///   (if present) and returns the flag home (`position = stand`, velocity zero, `k_home`, a
///   `FlagEvent{k_returned, 0, flag team, 0}`, `agent` 0, `origin` k_timer); `owner_team` is
///   kept. `k_home`: untouched. Finally every projectile with
///   `weapon == k_flag_throw` whose id is not `flagProjectileId(i, launches)` of a `k_flying` flag
///   `i` is erased, so while flag `i` is `k_flying` at most its own flag projectile exists and in
///   every other phase none does.
/// \pre `dt > 0`; `next->flag_return_ns >= 0`; `next->flags.size() < 2^30`.
/// \detail `events_out` may be null. Pure over its inputs; called by stepWorld after the explosion
///   passes and the forced/overcharge drops, before the death prune. A planted flag a taut grapple
///   rope drags along the ground is replanted here on every tick its relaunched projectile has come
///   to rest, so it moves every other tick, alternating `k_flying` and `k_dropped` (see
///   `applyGrappleTethers`, physics/grapple_step.hpp).
void advanceFlags(WorldState* next, GameMap const& map, NanosecondI64 dt,
                  WorldStepEvents* events_out);

/// \brief How long after a flag's launch its launcher (the flying flag projectile's `spawn.owner`)
///   cannot catch or intercept it: 1.1 s, longer than the flight of a flag conc'd from a resting
///   carrier on level ground (about 1.03 s measured). Every launch starts at the launcher's own
///   position, so a grace shorter than that flight hands the flag straight back. A planted flag is
///   not covered.
inline constexpr NanosecondI64 k_flag_owner_catch_grace_ns = 1'100'000'000 * ns;

/// \brief Resolves this tick's flag touches, agents then flags in vector order, at most one action
///   per agent per tick, first match wins; only agents with `armor > 0`,
///   `spawn_hold_remaining_ns == 0` AND `!isOvercharged(agent)` (an
///   overcharged agent's arm is inert, so it can neither grab nor return -- and it never has a
///   flag to capture with, since `dropFlagsOfOverchargedCarriers` already took it away the tick
///   it became overcharged) act -- `agent` here is `*next`'s own POST-`step()` state (this
///   function runs after `stepWorld`'s agent loop, not before it), so an agent whose `step()` just
///   raised `overcharge_remaining_ns` above 0 THIS tick (a dash, or a shock hit landed earlier
///   this same tick) is already excluded here, one tick sooner than `step()`'s own arm gates
///   (which read `prev` and so only bite from the NEXT tick):
///   (1) CAPTURE -- an agent on a numbered team with `arm_item == k_flag` touching (`flagTouches`)
///   with a clear line (`flagLineClear(map, agent, flag.live.position)`) its team's flag, the first
///   flag with `spawn.team_id` == the agent's team, while that flag is `k_home`, returns the flag
///   it carries to that flag's own stand and releases the arm (`k_captured`). When the carried flag
///   is a zone flag (`isZoneFlag`), its `owner_team` becomes the agent's team; the `owner_team` of
///   every other flag never changes. A zone flag the agent's team owns is not its team's flag: its
///   stand captures nothing. A team 0 agent never captures, also on a map with two team 0 flags;
///   (2) GRAB -- an agent with
///   `armCanHandleFlag(arm_item)` touching (`flagTouches`) with a clear line
///   (`flagLineClear(map, agent, flag.live.position)`) a flag that is not its own
///   (`!flagIsOwn`: any flag for a team 0 agent) that is `k_home`, `k_dropped`, or `k_flying` and
///   catchable by it carries it: `k_carried`, `holder`, the arm becomes `k_flag`
///   (`arm_weapon` is untouched and still names the loadout's arm), `arm.items_ready = 1`,
///   charge/cooldown/refill zeroed (`k_grabbed`, `origin` k_stand for a k_home flag, k_ground for
///   a k_dropped one, k_air for a k_flying one); (3) RETURN -- an agent with
///   `armCanHandleFlag(arm_item)` touching (`flagTouches`) with a clear line (`flagLineClear(map,
///   agent, flag.live.position)`) its own flag (`flagIsOwn`) that is `k_dropped`, or `k_flying` and
///   catchable by it, returns it home (`k_returned` with `agent` set, `origin` k_ground for a
///   k_dropped flag, k_air for a k_flying one); a team 0 agent never returns a flag. So
///   a zone flag nobody owns is grabbed by every team and returned by none; an owned one is
///   returned by its owner while `k_dropped` or catchable, is never grabbed by its owner, and is
///   grabbed by every other team, at its stand too. GRAB and RETURN keep `owner_team`. A `k_flying`
///   flag is catchable by an agent unless that agent is its flying projectile's `spawn.owner` and
///   `next->tick - spawn_timestamp` is under `k_flag_owner_catch_grace_ns`. Taking a `k_flying`
///   flag (catch or intercept) first erases its projectile (`flagProjectileId(flag index,
///   flag.live.launches)`) from `next->projectiles`, sets its velocity and `return_remaining_ns` to
///   0 (as every GRAB and RETURN does), and is
///   otherwise the GRAB or RETURN above; a GRAB of it also appends the FlagPresentationSample. A
///   flying flag with no projectile (inconsistent state) is taken the same way, with nothing
///   erased. A carried flag only changes hands through its holder's throw or death.
///   Other agents, deployables and rounds never block a touch.
/// \detail Arm release = `arm_item = armItemForWeapon(arm_weapon); arm.items_ready = 0;
///   arm.refill_remaining_ns = 0` (grenades are lost on flag pickup). Each GRAB also appends a
///   `FlagPresentationSample{flag index, the flag's position before the grab}` to
///   `events_out->flag_presentation`. `events_out` may be null. Pure over its inputs.
void resolveFlagTouches(GameMap const& map, WorldState* next, WorldStepEvents* events_out);

/// \brief The throw of a carried flag by `agent` from `basis` (called by stepWorld from the throw
///   loop when `agent.live.arm.item == k_flag` and a `k_arm_throw` happens; the decide path's basis
///   is `flagThrowLaunchBasis`, physics/action_gate.hpp): with `dir = basisViewAimDirection(basis)`
///   (toward `basis.aim_target`, the basis view direction when the target is within 1 mm of
///   `basis.origin`), the flag `agent` holds is launched through `launchFlagProjectile` at pole
///   base `basis.origin` with velocity `basis.shooter_velocity + dir
///   * flagThrowSpeed()` (rounded to mm/s), owner `agent.spawn.agent_id`, the return timer reset;
///   the arm is released and a `FlagEvent{k_thrown, agent id, flag team, agent team}` is emitted.
/// \pre `agent` is an element of `next->agents`.
/// \detail When `agent` holds no flag (inconsistent state) only the arm is released and no event
///   is emitted. `events_out` may be null.
void launchFlag(WorldState* next, PlayerState& agent, LaunchBasis const& basis,
                WorldStepEvents* events_out);

/// \brief The velocity a planted flag leaves the ground with under the summed push `push_mm_s`
///   (mm/s) of one tick, or nullopt when that push leaves it planted.
/// \pre `plant_normal` is not the zero vector (any length: it is normalized); every component of
///   both arguments finite.
/// \detail `v` = `push_mm_s` rounded per component to the nearest whole mm/s (`std::llround`,
///   halves away from zero), `n = plant_normal / |plant_normal|`. Returns `v` iff `dot(v, n) > |v|
///   * sin(k_flag_unearth_min_elevation)`, i.e. `v` points strictly more than that angle above the
///   plane through the base with normal `n`; otherwise nullopt. So:
///   - a zero `v` (no push, or one that rounds to zero) never launches;
///   - a push into the plane, along it, or at most the angle above it never launches, whatever
///     its magnitude;
///   - a push that launches keeps its whole rounded magnitude and direction (no threshold, no
///     share of an excess).
///   The test is against the plant plane, not the horizontal: on ground tilted toward the push a
///   rising push can still be cancelled, and on ground tilted away a level push can launch.
///   Pure.
[[nodiscard]] std::optional<Vec3<ExactSpeed>> plantedFlagLaunchVelocity(
    Vec3d const& push_mm_s, Vec3<double> const& plant_normal);

/// \brief Unearths planted (`k_dropped`) flags pushed by this tick's blasts and shockwave parts.
///   Per `k_dropped` flag, with `base` its `position` (the pole base), the push is summed over
///   every event of `explosions` whose `weapon` has a `weapon::Explosion` with `radius > 0` and
///   whose centre lies strictly within that radius of `nearestFlagPoint(base, centre)`
///   (physics/flag_hit_volume.hpp): each such event adds c ·
///   `plantedFlagBlastVelocityDelta(explosion, peak_impulse, base)`, `explosion` at the event's
///   position with the event's weapon as source, `peak_impulse` that weapon's
///   `weapon::Explosion::peak_impulse`, and c = blastCoverage(*cover_map, the event's position,
///   flagCoverColumn(base)) (physics/explosion_cover.hpp, physics/flag_hit_volume.hpp), c = 1 when
///   `cover_map` is nullptr. An event with c == 0 contributes nothing: no push, and it does not
///   name the owner. Every `shockwave_pushes` element (physics/shockwave.hpp, this tick's shockwave
///   parts' pushes) whose `flag_index` names a `k_dropped` flag then adds its `velocity_delta` to
///   that flag's sum. When `plantedFlagLaunchVelocity(sum, flag.live.plant_normal)` returns a
///   value, the flag is launched through `launchFlagProjectile` at its `position` with that
///   velocity, owner the first contributing event's (c > 0) `owner` (a shockwave push's `owner`
///   when no blast contributed), keeping the return timer. Every other flag, a planted flag without
///   a contributing event, and one the rule leaves planted are untouched. No event is emitted.
/// \pre `next->flags.size() < 2^30`.
/// \detail A planted flag is pushed toward its centre of mass (`k_flag_com_height_mm` above the
///   base) with `k_planted_flag_impulse_scale` of a free body's push. Therefore:
///   - A blast beside the pole below the centre-of-mass height pushes up and away and launches the
///     flag with its whole push.
///   - A blast level with the centre of mass or above it never launches it on level ground.
///   - Two pushes in one tick add before the angle test.
///   - An event whose weapon has no `weapon::Explosion` (a chaingun, a bullet) never contributes.
///   - A blast behind map cover that blocks every line to the pole contributes nothing; partly
///     covered, its push keeps its direction at c times its size.
///   Pure over its inputs; no flags, or neither explosions nor pushes, is a no-op. Direct hits
///   never move a planted flag: a planted flag has no projectile, so neither the agent nor the
///   pair pass moves it (it is a static obstacle for flying rounds, see
///   `resolveProjectileCollisions`).
void unearthPlantedFlags(WorldState* next, std::vector<ExplosionEvent> const& explosions,
                         std::span<PlantedFlagPush const> shockwave_pushes = {},
                         GameMap const* cover_map = nullptr);

/// \brief Forces the flag out of every carrier named by a `damage_events` entry with `flag_drop
///   != k_none` (see `FlagDropKind`, state/events.hpp): the carrier's arm is released (as a
///   capture/throw/death does) and its flag is launched through `launchFlagProjectile` at pole
///   base `carrier.live.body.position`, owner the carrier, the return timer reset; a
///   `FlagEvent{k_dropped, carrier_id, flag_team, 0}` is emitted.
///   - `k_in_place`: velocity zero.
///   - `k_conc`: velocity `v0 + k_flag_conc_speed_mm_s * (cos e * h.x, cos e * h.y, sin e)`,
///     rounded to whole mm/s, with `e = k_flag_conc_elevation_deg` (radians), `v0` the carrier's
///     `live.body.velocity` in `prev_agents` (the agent with the same `agent_id`; the carrier's own
///     velocity in `*next` when `prev_agents` has none), and `h` the unit horizontal direction of
///     `event.velocity`'s x and y; when that horizontal part is shorter than 1 mm/s, `h = (cos y,
///     sin y)` with `y = yawFromQuantum(carrier.live.look.view_yaw)` of the carrier in `*next`.
///   The carrier's `armor` does not matter (a carrier the hit or a blast killed this tick still
///   drops the flag this way). An event naming an agent that is missing, does not have `arm_item ==
///   k_flag`, or is not the CURRENT holder of a `k_carried` flag (e.g. a second event on the same
///   carrier this tick) does nothing.
/// \pre `next->flags.size() < 2^30`.
/// \detail `events_out` may be null. Pure over its inputs. `stepWorld` passes `prev.agents`, the
///   agents at the start of the tick, and calls this after the explosion passes and before
///   `dropFlagsOfOverchargedCarriers`: no blast of the tick pushes the dropped flag, and the
///   blasts that move the carrier do not move the flag's launch either. The vertical part of the
///   event's velocity never matters. The flag projectile takes its first step on the next tick.
void applyForcedFlagDrops(WorldState* next, std::span<PlayerState const> prev_agents,
                          std::vector<DamageEvent> const& damage_events,
                          WorldStepEvents* events_out);

/// \brief Every living (`armor > 0`), NOT currently spawn-held (`spawn_hold_remaining_ns == 0`)
///   agent of `*next` with `arm_item == k_flag` and `isOvercharged(agent)` (overcharge, whether
///   from a dash or a shock blast, drops a carried flag the very tick it starts) lets its flag go:
///   the arm is released (as a throw does), and, when it is the CURRENT holder of a `k_carried`
///   flag, that flag is launched through `launchFlagProjectile` at pole base
///   `agent.live.body.position` with velocity `agent.live.body.velocity` (let go, not pushed --
///   unlike `applyForcedFlagDrops`'s `k_conc`, no extra speed is added), owner the agent, the
///   return timer reset, and a `FlagEvent{k_dropped, agent.spawn.agent_id, flag_team, 0}` is
///   appended to `events_out`. A spawn-held agent is skipped entirely, arm included -- the same
///   invulnerability every other flag rule
///   (`resolveFlagTouches`) already grants a materialising body, needed here because a direct shock
///   hit still raises `overcharge_remaining_ns` on a spawn-held target
///   (`resolveProjectileCollisions`'s own `damageLands`-only gate) even though its OWN flag_drop is
///   suppressed. An overcharged agent with `arm_item == k_flag` but holding no flag (inconsistent
///   state) only has its arm released -- no event. An overcharged agent NOT holding `arm_item ==
///   k_flag` is untouched. A dead (`armor <= 0`) agent is left to `advanceFlags`' own drop-on-death
///   path.
/// \pre `next->flags.size() < 2^30`.
/// \detail `events_out` may be null. Pure over its inputs. Called by stepWorld immediately before
///   `advanceFlags`, after `applyForcedFlagDrops` -- so a shock hit's
///   own forced drop (a direct hit, `k_in_place`) and this overcharge drop can never both fire for
///   the same carrier on the same tick (the direct hit already took the flag and cleared
///   `arm_item` before this runs), and a splash-only overcharge (no direct hit,
///   `applyForcedFlagDrops` never named this carrier) is caught here instead.
void dropFlagsOfOverchargedCarriers(WorldState* next, WorldStepEvents* events_out);

}  // namespace unbound
