# PLAN-laser-ballistic-aim: the heavy's shoulder weapon lobs its round onto the lasered point

Status: ready
High pair: yes
Backlog source: none; developer request in the planning session 2026-09-30: "feature add: arced weapons on the heavies mount adjust their z-aim to hit the point marked with the laser (as far as possible if out of range) -> always uses the low trajectory if multiple solutions exist; when the laser hits no ground/structure/object/player it fires like today (so players can manually use the high-arc trajectory over a hill)".
Concept sources: csvs/unbound - numbers - weapons.csv row "mortar, l, high-arced non-aerodynamic, 250, slow-, high (huge burst), huge, none, heavy armor only, explodes on impact after min 2[s]"; csvs/unbound - weapons - public summary.csv rows "grenade launcher, grenade projectile (high arc, medium- velocity)" and "impaler, arrow projectile(s) (low arc, medium velocity)"; csvs/unbound - armors - public summary.csv row "targeting laser, wrist mounted on left arm, thus also available at any time".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A heavy's large weapon always shows the wrist laser, but the mortar or grenade launcher still has to be elevated by feel. When the laser rests on something, the sim now solves the elevation so the round lands on that point (the low arc; the nearest it can get when the point is out of reach). When the laser hits nothing, the shot leaves along the aim as today, so a manual high arc over a hill stays possible.

## Scope

- In: a pure ballistic elevation solve with the projectile's own gravity and drag and the shooter's inherited velocity.
- In: `stepWorld`'s decide path rewrites the aim point of a `k_fire` when the rule applies: free-heading session, the fired slot sits on the large carrier, the weapon's projectile is affected by gravity, and the author's laser ray ends on an agent or a solid.
- In: `LaserRayHit::solid`; `k_marker_laser_range_mm` moves to `physics/laser_ray.hpp`.
- Out: tilting the drawn shoulder weapon to the solved elevation (viewers keep posing it toward `look.aim_target`; follow-up), a drawn arc preview, azimuth lead for a moving shooter or target, clamped (side-view) sessions, arm throws, hand and medium carriers, deployables as laser targets (the laser passes them, as the drawn beam does), the wire format.

## Current state

- `src/unbound/physics/world_step.cpp` fire loop: for a deciding agent (`decidingAimTarget`) `fire->basis = fireLaunchBasis(agent, *aim_target, fire->first_projectile_id)`; then `spawnFromBasis`. An authored action keeps its own basis; `stepAuthored` (action_gate.hpp) judges its origin against `fireLaunchBasis` rebuilt from the action's own `basis.aim_target`, so a rewritten aim point passes unchanged.
- `src/unbound/physics/projectile.cpp` `stepProjectile` free flight: `accel = gravity (if the body is affected) + v * (-air_drag * |v|)`, `v += accel * tick`, `p += v * tick`. Bodies: `unbound/common/weapon/projectiles.hpp` (`affected_by_gravity`, `air_drag`, `radius`).
- `src/unbound/physics/laser_ray.hpp` `castLaserRay` (agents' capsules, then terrain/regions/structures by `clearanceAlong`; deployables not solid); `src/unbound/preview/marker_laser.hpp` holds `k_marker_laser_range_mm` (500 m) and `castMarkerLaser`, which the drawn beam uses with `eyePoint` and `aimDirFromViewAngles`.
- `unbound/game/loadout.hpp` `carrierClass`; only the heavy has a large carrier (`unbound/common/suit/suits.hpp`). `pose/human_arm_pose.hpp` `laserShown`: the large carrier's weapon always shows the laser.
- Large-carrier gravity weapons today: chaingun L, impaler L, ex-tip impaler L, grenade launcher L, mortar, and any medium gravity weapon `carrierClass` puts on the large carrier. Disc and shuriken launchers ignore gravity.
- `physics/movement_constraint.hpp`: a clamped session is the side view, where `view_yaw`/`view_pitch` are the slice direction, not the player's look.

## Design

- New `src/unbound/physics/ballistic_aim.hpp/.cpp` in `physics:sim` (deps it already has: `:types`, `//unbound/game:loadout`, `//src/unbound/world`). Test target `ballistic_aim_test`. No new package edge.
- `laser_ray.hpp`: `LaserRayHit` gains `bool solid = false` (true when the ray ended on a solid sample, false for an agent hit or no hit); `k_marker_laser_range_mm` is defined here and removed from `preview/marker_laser.hpp` (which includes this header, so its users compile unchanged).
- `world_step.cpp`, inside the `decidingAimTarget` branch: `fire->basis = fireLaunchBasis(agent, ballisticAimTarget(next.agents, map, constraint, agent, fire->slot, *aim_target, fire->first_projectile_id), fire->first_projectile_id)`. Nothing else changes; authored actions are applied as sent.
- Thread and net: the client's prediction runs the same `stepWorld` decide path, so the authored `k_fire` carries the lifted aim point and the server applies it verbatim. No message or serialization change. The laser cast on the client uses the agents of its predicted world (remote agents at snapshot positions).
- Determinism: doubles and `std::sin`/`std::cos`, as elsewhere in the kernel; pure over its arguments. The solve runs only on a fire of a qualifying slot.
- Solver constants (engineering, `ballistic_aim.hpp`): scan step 2 deg over [-88, +88] deg; 16 bisection steps; at most 1000 ticks (10 s) of flight.
- Target point: the laser's end; when it ended on a solid, raised by the projectile body's radius so the round's surface, not its centre, meets a floor there.
- Kernel hash: `kernel_identity_test` may contain a qualifying shot; re-pin `k_kernel_identity_hash` if it moves and name this plan in the commit message.

### Public API sketch

```cpp
// src/unbound/physics/laser_ray.hpp
/// \brief How far an agent's wrist laser reaches (500 m; the CSV's "certain range" has no number):
///   the V laser's drawn beam (preview/marker_laser.hpp) and the ballistic aim's mark
///   (physics/ballistic_aim.hpp).
inline constexpr double k_marker_laser_range_mm = 500'000.0;

/// \brief Where a laser ray ends and what it ends on.
/// \detail `agent_id` set: the ray's first hit is that agent's capsule (`solid` false). `solid`
///   true: it is a solid sample (terrain, region or map structure; `agent_id` empty). Neither:
///   nothing within range, `end = origin + dir * range_mm`.
struct LaserRayHit {
    Vec3<Length> end;
    std::optional<std::uint64_t> agent_id;
    bool solid = false;
};

// src/unbound/physics/ballistic_aim.hpp
/// \brief Elevation scan of the ballistic solve: candidates every `k_ballistic_scan_step_deg`
///   from `-k_ballistic_scan_limit_deg` to `+k_ballistic_scan_limit_deg`. Engineering choices.
inline constexpr int k_ballistic_scan_step_deg = 2;
inline constexpr int k_ballistic_scan_limit_deg = 88;
/// \brief Bisection steps between two neighbouring candidates. Engineering choice.
inline constexpr int k_ballistic_bisect_steps = 16;
/// \brief Longest simulated flight, in physics ticks (10 s). Engineering choice.
inline constexpr int k_ballistic_max_ticks = 1000;

/// \brief One simulated free flight, judged against a target.
struct BallisticFlight {
    /// The round came level with the target horizontally (see `ballisticFlight`).
    bool reaches = false;
    /// Height of the path above the target where it comes level, mm; 0 when `!reaches`.
    double height_error_mm = 0.0;
    /// Smallest distance to the target in the vertical launch plane over the flight, mm.
    double closest_mm = 0.0;
};

/// \brief Simulates the free flight of a round of `body` launched from `origin` at
///   `elevation_rad` toward `target`'s bearing and reports how it passes the target.
/// \pre The horizontal distance `D` from `origin` to `target` is at least 1 mm; `launch_speed >
///   0`; `|elevation_rad| < pi / 2`; `max_ticks >= 1`.
/// \detail `a` is the horizontal unit vector from `origin` toward `target`; the launch direction
///   is `a * cos(e) + (0, 0, 1) * sin(e)`; the initial velocity is `shooter_velocity` plus that
///   direction times `launch_speed`. Each tick applies `stepProjectile`'s free-flight step in
///   doubles: `accel = (0, 0, -k_gravity)` when `weapon::describe(body).affected_by_gravity`,
///   plus `v * (-air_drag * |v|)`; `v += accel * tick`; `p += v * tick` (`tick` =
///   `k_physics_tick`). Nothing collides. With `s = dot(p.xy - origin.xy, a.xy)` and `z = p.z`
///   after each tick, the flight ends at the first tick with `s >= D` (`reaches = true`,
///   `height_error_mm` = the path's z at `s == D`, linear between this tick and the one before,
///   minus `target.z`), or after `max_ticks` ticks, or at the first tick with `v.z < 0` and `z <
///   target.z - D` (both `reaches = false`). `closest_mm` is the minimum of `sqrt((s - D)^2 + (z
///   - target.z)^2)` over the start point, every simulated tick and, when it reaches, the
///   interpolated point at `s == D`. Sideways drift from `shooter_velocity` is ignored (only the
///   component along `a` and z count). Pure.
[[nodiscard]] BallisticFlight ballisticFlight(Vec3<Length> const& origin,
                                              Vec3<Length> const& target,
                                              Vec3<Speed> const& shooter_velocity,
                                              Speed launch_speed, weapon::ProjectileType body,
                                              double elevation_rad, int max_ticks);

/// \brief The unit launch direction, on `target`'s bearing from `origin`, whose free flight
///   passes through `target` on the lowest arc, or comes nearest to it when none does.
/// \pre as `ballisticFlight` (without the elevation).
/// \detail Candidates `e_i = (-k_ballistic_scan_limit_deg + i * k_ballistic_scan_step_deg)`
///   degrees, `i = 0..N`. A candidate is "above" when its `ballisticFlight` reaches with
///   `height_error_mm >= 0`. Let `j` be the smallest `i` that is above.
///   - No candidate is above (out of reach): the result uses the candidate with the smallest
///     `closest_mm` (the smallest `i` among equals).
///   - `j == 0`: the result uses `e_0`.
///   - Otherwise bisect between `e_{j-1}` (not above) and `e_j` (above)
///     `k_ballistic_bisect_steps` times, keeping one end above and one not; the result uses the
///     above end.
///   The result is `a * cos(e) + (0, 0, 1) * sin(e)` for that `e` (unit, horizontal part along
///   `a`). So with two arcs through the target the lower one is returned; for a body without
///   gravity and a shooter at rest the result points at the target. Pure; equal inputs give
///   equal outputs.
[[nodiscard]] Vec3<double> ballisticLaunchDirection(Vec3<Length> const& origin,
                                                    Vec3<Length> const& target,
                                                    Vec3<Speed> const& shooter_velocity,
                                                    Speed launch_speed,
                                                    weapon::ProjectileType body, int max_ticks);

/// \brief Whether a shot of `author` from `slot` gets the ballistic aim: the session is free
///   heading (`!constraint.clamped()`), `slot` is one of `k_weapon_1..4`, `carrierClass(
///   author.suit_type, author.loadout.weapons, slot)` is `k_large`, and the slot's weapon
///   launches a projectile (`launch_speed > 0`) whose body is `affected_by_gravity`. Pure.
/// \pre `slot < k_inventory_slot_count`; `author.suit_type` valid.
[[nodiscard]] bool ballisticAimApplies(PlayerState const& author, std::uint8_t slot,
                                       MovementConstraint const& constraint);

/// \brief The aim point a deciding agent's `k_fire` from `slot` is launched toward.
/// \pre as `ballisticAimApplies`; `author` is the stepped state of the firing agent (its `look`
///   is this tick's).
/// \detail Returns `aim_target` unchanged unless all of: `ballisticAimApplies(author, slot,
///   constraint)`; the ray `castLaserRay(agents, map, author.agent_id, eyePoint(author),
///   aimDirFromViewAngles(author), k_marker_laser_range_mm, k_marker_laser_solid_step_mm)` ends
///   on an agent or a solid; and the mark `Q` is at least 1 mm away horizontally from the
///   muzzle. `Q` is the ray's `end`, raised by the radius of the weapon's projectile body when
///   the ray ended on a solid (not when on an agent), each component rounded to whole mm (so it
///   can be passed as an aim point). Then, with `v = author.body.velocity`, the
///   weapon's launch speed and body, and `k_ballistic_max_ticks`:
///   `O1 = fireLaunchBasis(author, Q, first_projectile_id).origin`, `d1 =
///   ballisticLaunchDirection(O1, Q, v, ...)`, `T1 = O1 + d1 * |Q - O1|` rounded to mm;
///   `O2 = fireLaunchBasis(author, T1, first_projectile_id).origin`, `d2 =
///   ballisticLaunchDirection(O2, Q, v, ...)`, and the result is `O2 + d2 * |Q - O2|` rounded
///   to mm. (Two passes because the muzzle moves with the aim.) So a shot launched toward the
///   result leaves along `d2` and, in free flight, passes through `Q` on the low arc, or comes
///   nearest to it when `Q` is out of reach. The laser ray is the one the drawn beam uses, so
///   the mark is where the player sees the beam end. Pure.
[[nodiscard]] Vec3Point<ExactLength> ballisticAimTarget(std::span<PlayerState const> agents,
                                                        GameMap const& map,
                                                        MovementConstraint const& constraint,
                                                        PlayerState const& author,
                                                        std::uint8_t slot,
                                                        Vec3Point<ExactLength> aim_target,
                                                        std::uint64_t first_projectile_id);
```

`stepWorld`'s Doxygen (physics_world.hpp) gains one sentence: "A deciding agent's `k_fire` is launched toward `ballisticAimTarget(...)` of its aim point (physics/ballistic_aim.hpp); an authored `k_fire` keeps its own basis."

## Acceptance criteria

1. For each gravity weapon on the heavy's large carrier (chaingun L, impaler L, ex-tip impaler L, grenade launcher L, mortar, and a medium gravity weapon that `carrierClass` puts there), a shot by a standing heavy in a free-heading session whose laser rests on open floor within the weapon's reach makes first floor contact nearer the mark than the documented tolerance (test contract), and no farther than the same shot without the feature.
2. With the mark out of reach the round is launched at a positive elevation and lands short of the mark on its bearing.
3. With the laser ending on nothing (sky within 500 m), the fire's `basis` equals today's (`fireLaunchBasis` of the unchanged aim point).
4. Disc launcher L and shuriken launcher L, every weapon on a hand or medium carrier, the arm slot, every light and medium suit, and every clamped session fire exactly as today (bit-identical basis).
5. When two arcs reach the mark the launch elevation is the lower one.
6. With the laser on an enemy agent the round is launched to pass through the beam's entry point on that agent.
7. An authored `k_fire` produced by a predicting client for such a shot is applied by the server without a verdict (no `k_implausible_origin`), and client and server spawn the same round.
8. `stepWorld` stays pure and deterministic: `replay_test` green; `k_kernel_identity_hash` unchanged or re-pinned with this plan named.
9. `tools/run_tests.sh` and `scripts/dependency-graph.sh --check` state unchanged from main apart from the new test target.

## Test contract

`physics/ballistic_aim_test.cc`:
- `ballisticFlight`: a body without gravity and drag-free (`k_rail_slug`) at elevation equal to the line of sight reaches with `|height_error_mm|` below 1 mm per 100 m; a gravity body at the line-of-sight elevation reaches below the target (negative error); a steep elevation at a far target does not reach; `closest_mm` is 0-near when it passes through the target and never exceeds the start distance. Boundaries: `max_ticks = 1`; target below the origin. Precondition violations are undefined, not tested.
- `ballisticLaunchDirection`: result is unit and its horizontal part is along the bearing; for a low-drag gravity body (`k_bolt`) and a shooter at rest the elevation matches the closed-form low-arc angle `atan((v^2 - sqrt(v^4 - g (g D^2 + 2 h v^2))) / (g D))` within 1 degree at short and medium range; the flight at the returned elevation reaches with `|height_error_mm|` small against the distance (below 0.5 % of `D`); two-solution case gives the lower arc (elevation below 45 degrees); out of reach gives a positive elevation whose `closest_mm` is no larger than that of any scanned candidate; a forward shooter velocity lowers the elevation, a backward one raises it; equal inputs give equal outputs.
- `ballisticAimApplies`: classes clamped session (false), light and medium suit (false), heavy with the weapon on the large carrier (true for each gravity weapon, false for disc and shuriken L), the same weapon family's medium size on the medium carrier (false) and on the large carrier (true), melee and arm slots (false), an empty slot (false).
- `ballisticAimTarget`: laser on sky returns `aim_target` exactly; not applying returns it exactly; laser on the floor returns a point above the mark's line of sight for the mortar; laser on an agent's capsule uses the entry point without the radius lift; the returned point lies on the mark's bearing from the muzzle.
- `castLaserRay` (`physics/laser_ray_test.cc`): `solid` true for a terrain or structure end, false for an agent end and for no hit.
- World smoke (`physics_world_test.cc` or `ballistic_aim_test.cc` with `stepWorld`): flat floor, free heading, a standing heavy with the mortar on its large carrier, view pitched down so the laser ends on the floor several tens of metres ahead, one fire: the round's first floor contact (the first tick its centre is within its body radius plus one tick of travel of the floor) lies within `max(1.5 m, 5 % of the distance)` of the mark; the same scene in a clamped session, and with the view raised to the sky, spawns the round `fireLaunchBasis` of the plain aim point gives.
- `authored_actions_test.cc`: the `k_fire` a deciding `stepWorld` emits for that scene, replayed as an authored action from the same prior state, passes `checkAuthoredActions` and spawns an identical projectile.
- Do not test: the scan step, bisection count or tick cap as values; exact elevations as literals; timing.

## Playtest steps

1. Local play, third or first person, heavy, mortar in the large slot. Aim the beam at open ground 50 m away, fire. Correct: the shell lands on the beam's end (within a couple of metres). Wrong: it lands far short as before. Over-corrected: it overshoots or takes the high arc.
2. Aim at ground beyond reach (200 m+): the shell flies its longest low arc toward the mark.
3. Aim into the sky above a hill: the shell leaves along the crosshair as before (manual lob).
4. Ski at speed toward and away from the mark and fire: still lands near it along the bearing (sideways drift is not compensated).
5. Grenade launcher L and impaler L the same as step 1; chaingun L should feel unchanged at short range.
6. Switch to the side view: shots go to the cursor as before.
7. Watch the shoulder weapon while firing at a near mark: the barrel points along the crosshair while the round leaves steeper; report how much this bothers (the drawn elevation is the follow-up).
8. `--host` plus one joiner as the heavy: the joiner's shells land on its marks, no rubber-banded rounds.

## Sequencing

1. `laser_ray.hpp/.cpp`: `solid` field, the range constant moved; `preview/marker_laser.hpp` drops its definition. Builds alone.
2. `ballistic_aim.hpp/.cpp` with `ballisticFlight`, `ballisticLaunchDirection`, `ballisticAimApplies`, `ballisticAimTarget`; BUILD entries in `physics:sim` and the `ballistic_aim_test` target. Builds alone, nothing calls it yet.
3. `world_step.cpp` call; `physics_world.hpp` Doxygen; re-pin the kernel hash if it moved. Green tree.

Disjoint files from the other 2026-09-30 plans. Shares `k_kernel_identity_hash` with PLAN-marker-compact: merge one at a time and re-pin after the rebase.

## Open questions

None.

## Out of scope / follow-ups

- Draw the shoulder weapon at the solved elevation (needs the lifted aim in the replicated look or a render-side solve).
- An arc preview for the solved shot.
- Deployables as laser and ballistic targets.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
