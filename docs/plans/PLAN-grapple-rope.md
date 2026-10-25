# PLAN-grapple-rope: flying hook, pre-tensioned pull, a rope that wraps or snaps

Status: ready
Pair: high
Backlog source: none in `docs/backlog/`; the developer's request in the planning session, quoted verbatim:
> Add a plan to improve the Grappling Hook.
> * The projectile shall be properly simulated (physics apply)
> * Shooting is handled like grenade throwing: hold throw key to bring weapon into position, release to fire, press throw again to instantly release
> * The elastic pull needs to be larger than it is right now - if you can evaluate the Titanfall 2 elasticity / force, that would be an interesting data point to start from
> * The rope itself shall be modelled like a rope, i.e., have collision (snaps when damaged) and wrap around geometry and never simply pass through it. I.e., if we grapple a pole and swing around, the rope gets shorter. Reason how we can achieve this behavior computationally cheaply (geometry has only round/straight shapes we know -> may be we can exploit that) and consider, for instance, to limit wrapping at the second sharp edge (rope snaps?!) to limit the complexity.

Concept sources: `guidance/unbound - weapons - public summary.csv` row `,grappling hook,"as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage",`; `guidance/unbound - loadout.csv` row `,alternatives,... all movement enhancing options ... are bound to this single slot ...`. No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (planning session)

1. Throw key: unchanged grenade-style arm timing (press commits, 0.5 s spin-up, release fires, a tap fires once charged). New: F while the hook is still flying releases the rope instantly, exactly like the cut while attached (rope and hook gone the same tick, same cooldown floor, pouch untouched).
2. Pull model: pre-tensioned band. Rest length = 50 % of the attach length; at the attach length the rope closes its two ends at 3 g whatever the suits (force scales with the reduced mass); linear to 0 at rest; hard stop at the attach length + 20 % (at least 1 m).
3. Wrapping: exact closed-form pivots on straight edges (box, tapered box, wedge) and round surfaces (frustum side, sphere). Pipes (`k_arc`), bends (`k_bend`) and frustum rims bend at a fixed point (today's method). At most 2 pivots, at most 1 of them a sharp edge. The rope snaps on a 2nd sharp edge, a 3rd pivot, terrain, region walls and deployables.
4. Cuts: every damaging round or blast cuts the rope it touches, whoever owns it, the rope's owner included; no friendly-fire exemption. Rubber, shockwave and melee never cut.

Titanfall 2 data point. These figures are from memory; the planning session could not fetch sources. TF2's grapple is a winch, not a band. It accelerates the pilot toward the hook at roughly 2–3 g regardless of distance, reaches about 35–40 m, and typical pulls reach about 20–25 m/s. With decision 2, a 30 m attach pulls the owner to about 21 m/s at the rest point, ignoring gravity (`v^2 = a * (L0 - rest)`), and a 40 m attach to about 24 m/s. That is the same ballpark. Our suit masses differ 1:3:7 where TF2 has one pilot mass, which is why the force is mass-scaled.

## Goal

The grappling hook becomes a movement tool you can read and trust:
- The hook flies a visible ballistic arc and holds on where it lands.
- The rope pulls from the first tick like a bungee, the same for every suit.
- The rope behaves like a rope. It wraps around edges and poles and shortens as you swing around a pole. It never passes through geometry: what it cannot wrap cheaply, it snaps on. Hostile fire, or your own, cuts it.

This serves the movement half of the Tribes lineage (TARGET "The game") and keeps the arm slot the single place for movement options (loadout CSV "alternatives").

## Scope

- In:
  - The hook as a simulated body in the agent's own state: it launches at the arm-slot muzzle with the shooter's velocity plus the row's launch speed and falls under `k_gravity`. It attaches on contact with a structure, deployable, agent or flag; it retracts on terrain or region walls, past the rope range, or when the flight time runs out. The free rope pays out without force.
  - F (`bind_throw`) during flight releases the rope instantly (decision 1); the overcharge cut acts on a flying hook too.
  - Late authored casts catch the hook up to the current tick.
  - The pre-tensioned, mass-scaled band and hard stop (decision 2). The pull reaches both ends through pivots: today the far end gets nothing while the rope is bent.
  - The rope pivot model (decision 3): wrap, unwrap and snap rules; wrapping around the anchor's own structure; multi-turn windings around a pole shortening the free rope.
  - Rope cuts by rounds and blasts (decision 4).
  - The wire and state change (`AgentGrapple` phases and pivots, snapshot version 66 -> 67), plus removal of the now redundant grapple-miss presentation fields and the fly-off look.
  - Drawing: the rope path with its arcs in both renderers, the hook in flight at sub-tick, and the aim help following the arc.
  - Scene viewer `--pole` and one canned pole-wrap scene.
- Out (follow-ups, see the end): snap/cut feedback (sound, frayed end, event), melee or agent bodies cutting ropes, terrain wrapping, exact wrapping on pipes, bends, rims and cones, detaching when a held deployable is destroyed, drawing the predicted arc in the aim help.

## Current state

- Arm timing: `stepArm` (`src/unbound/physics/physics_world.hpp`). F commits a charge on press. `armSpinupNs(k_grapple)` = 0.5 s (`unbound/game/arm.hpp`). Release at or past spin-up launches. The cast cooldown is `weapon::describe(k_grapple).cooldown` (1.5 s). The cut rule lives in `step()` (physics_world.cpp ~1720–1930): `grappleCutGate` (`action_gate.cpp`) requires `arm.item == k_grapple && grapple.target != k_none`. Overcharge cuts too. Authored actions are `k_grapple_cast`/`k_grapple_cut` (`unbound/state/controls.hpp`).
- Cast: `grappleCast` (`src/unbound/physics/grapple.hpp`) is an instant 40 m sphere sweep (hook radius = `k_grapple_hook` row radius 50 mm) against `worldSolids`, agent capsules and free flags, with a `clearanceAlong` ground march. Outcomes are `k_attached`, `k_ground` (retract) and `k_miss` (fly-off). It is called from the cast block in `world_step.cpp` (~417–480), which fills `AgentPresentation::grapple_miss`/`grapple_cast_origin`.
- Tether: `applyGrappleTethers`, `tetherImpulse`, `updateGrappleBends` and `grappleMaxLength` live in `src/unbound/physics/grapple_step.hpp`. The pass runs after `resolveAgentCollisions`. Rest = attach distance, so the rope is slack until you move away. A constant `Grapple::full_stretch_force` 3000 N (3 g light, 1 g medium, 0.43 g heavy) acts at +20 % stretch. Bends are fixed points against `worldSolids`, unwrapped on a clear line, cut at a third bend. Terrain is ignored. The far end gets no impulse while bent.
- State: `AgentGrapple` (`unbound/state/agent.hpp`): `target`, `target_id`, `rest_length_mm`, `anchor`, `remaining_ns`, `bends[2]`, `bend_count`, `k_grapple_max_bends`. Serialized in `src/unbound/sync/serialization.cpp` (~684); snapshot version 66.
- Rows: `weapon::Grapple` (`unbound/common/weapon/grapple.hpp`): range 40 m, retract 400 ms, `flyoff_speed`, ground_step 250 mm, stretch 20 %/1 m, `full_stretch_force`, bias 0.2, flag_hit_radius. The weapon row `k_grapple` in `weapons.hpp` has lifetime 1 s and no launch speed. The projectile row `k_grapple_hook` in `projectiles.hpp` has radius only.
- Readers: `grappleRopeGeometry` (`src/unbound/animation/grapple_pose.hpp`), `grappleReadyWeight` (`animation/arm_pose.hpp`), `grappleCordVisible` (`unbound/kinematics/agent_queries.hpp`), `addGrappleLine` (`render/entity_effects.*`), `renderer.cpp` (~1584, 2D), `previewGrappleAim` (`src/unbound/preview/grapple_aim.hpp`), `GameClient` remote grapple-miss derivation (`client/game_client.cpp` ~243–267), `foldPresentation` (`unbound/kinematics/presentation_fold.hpp`), `AgentPresentation`/`PresentationSample` (`unbound/state/agent_presentation.hpp`). Scenes: `tools/scene_viewer/scenes/{arm_d_grapple_line,arm_ready_b_stow_grapple,rails_g_grapple,readiness_c_grapple,...}.sh`.
- STATUS "Movement" grapple bullet; KEYS.md F row; PLAYTEST P-WPN-18..21, P-ARM-08 (grapple sub-step), P-NET-11 (miss cord).
- Issues touched: `low-26-09-13-01-grapple-cord-look` item (d) (rigid fly-off segment) becomes obsolete with the fly-off. `low-26-09-26-03-grapple-turret-invariants` keeps its links on `grappleCast` and `grappleRopeGeometry`; carry them onto the changed declarations. `low-26-09-28-04-aim-aid-art-taste` keeps its link on `GrappleAimPreview`. None closes.

## Design

### Why this is cheap

Every structure the rope can meet is a known primitive: box (yaw-only, tapered), wedge, frustum, sphere, arc, bend.
- A taut rope over a straight edge or around a cylinder is a geodesic. Unrolled around the axis it becomes a straight line. Its length and contact points are therefore closed-form: two 2D tangent constructions plus one square root (`solvePivot`).
- An edge is the same construction with radius = the rope's own radius. A sphere uses the plane through its centre and both rope neighbours.
- A pivot stores only its feature and its wrapped angle. Five turns around a pole is still one pivot whose angle is 10π. That is what makes "the rope gets shorter" free.
- Per grappling agent per tick the work is:
  - re-solving at most 2 pivots;
  - two leg sweeps (owner leg, moving far leg) plus one for a middle leg, with a sphere of half the rope radius against `solids` (structure broad phase as today);
  - an edge scan of at most 12 edges on a fresh contact only;
  - a terrain march along the straight legs at `Grapple::ground_step` (40 m / 250 mm = at most 160 `pointInSolidColumn` calls).
- Everything else snaps, so the rope never passes through and the budget never grows.

### Modules and files

- `unbound/state/rope.hpp` (new target `//unbound/state:rope`, deps `//unbound/common` only): `GrapplePhase`, `RopePivotKind`, `RopePivot`, `k_rope_max_pivots`. `unbound/state/agent.hpp` includes it; `k_grapple_max_bends` is deleted.
- `unbound/kinematics/rope.hpp` (new target `//unbound/kinematics:rope`, deps `//unbound/state:rope`, `//unbound/structure`, `//unbound/common`; untyped mm doubles so render can call it): `RopeAxis`, `ropePivotAxis`, `PivotSolution`, `solvePivot`, `RopePath`, `ropePath`. Pure geometry shared by sim, both renderers and preview.
- `src/unbound/physics/grapple.hpp`: `grappleCast` (k_world `target_id` now set), new `HookFlightTick`, `stepHookFlight`, `hookLaunchVelocity`.
- `src/unbound/physics/grapple_step.hpp`: `grappleMaxLength` (new meaning), new `RopeEnd`/`RopeImpulse`/`ropeImpulse` replacing `TetherEnd`/`TetherImpulse`/`tetherImpulse`, new `RopeUpdate`/`updateRopePivots` replacing `updateGrappleBends`, new `GrappleFlightOutcome`/`advanceGrappleHook`, `applyGrappleTethers` (new signature), new `cutRopesByDamage`.
- `world_step.cpp`: the cast block creates a flying hook; `applyGrappleTethers(&next, map, solids, k_physics_tick)` stays where it is; `cutRopesByDamage(&next, map)` runs right after the mine-chain explosion loop, before `stepDeployableShield`.
- `physics_world.cpp` `step()`:
  - Cut rule: `grappleCutGate` now opens on `phase == k_flying || phase == k_attached` (with `arm.item == k_grapple`).
  - A cut (F, late or in-time action, overcharge) sets `phase = k_idle` and clears the rope fields; same cooldown floor as today.
  - `remaining_ns` decays in `k_flying` and `k_retracting`; a `k_retracting` that reaches 0 becomes `k_idle`.
- Readers:
  - `grappleCordVisible`: `phase != k_idle`.
  - `grappleReadyWeight`: flying/attached = 1, retracting = `remaining_ns / retract`.
  - `grappleRopeGeometry`: takes the rope path.
  - `addGrappleLine`: gets `GameMap const&`. The edge `render:entity_effects -> world` exists; it calls `ropePath(..., map.structures)`.
  - `renderer.cpp` 2D: same.
  - `previewGrappleAim`: simulates the flight.
  - `shell/frame_scene.cpp`: sub-tick hook.
  - `GameClient`: delete the remote grapple-miss derivation.
  - `foldPresentation`: delete the grapple fields.
- Delete `GrappleMissKind`, `k_grapple_miss_kind_count`, `AgentPresentation::grapple_miss/grapple_cast_origin` and `PresentationSample::grapple_miss/grapple_cast_origin`, and their codec bytes. The look of a hook that did not hold is now state (`phase`).
- Dependency edges: no new package edges. `kinematics -> structure`, `kinematics -> state`, `render:entity_effects -> world`/`kinematics`, `render:backend_2d -> structure`/`kinematics`, `preview -> physics`, `shell -> kinematics` are all allowed in `scripts/dependency_rules.txt`. Do not name `StructurePrimitive` in `animation` or `render:entity_effects` headers (pass `map.structures` through a `GameMap const&`).
- Threads: none new. The sim stays pure. Render reads the state it already gets.
- Config/keys: no new keys. KEYS.md F row text changes (orchestrator): "Grapple arm: fires on release; press again to release the rope, in flight or attached".
- Wire: `k_snapshot_format_version` 66 -> 67 (`AgentGrapple` layout, presentation bytes removed). The kernel identity hash is rewritten at every sim-changing step. Replays recorded before the bump are rejected (the header stores the snapshot version).

### State and wire

`AgentGrapple` becomes:
- `phase`;
- `target` (meaningful in `k_attached`);
- `target_id` (`k_world`: index into `worldSolids(map, deployables)` at attach, `< map.structures.size()` = a map structure; `k_agent`: `agent_id`; `k_flag`: flag index);
- `attach_length_mm`;
- `anchor` (`k_flying`: hook centre; `k_attached`: far end, rewritten each tick for agents and flags as today; `k_retracting`: where the hook turned back);
- `hook_velocity` (`k_flying` only, else zero);
- `remaining_ns` (`k_flying`: flight time left; `k_retracting`: retract time left; else 0);
- `pivots[k_rope_max_pivots]`, `pivot_count` (owner side first: `pivots[0]` nearest the owner).

Codec order: `u8 phase, u8 target, u64 target_id, i32 attach_length_mm, point anchor, speed hook_velocity (i32 x3), nanos remaining_ns, u8 pivot_count`, then per live pivot `u8 kind, u16 structure, u8 feature, i8 winding, i32 wrapped_urad, point far_point, point owner_point`. Entries at or past `pivot_count` are not written and decode as `RopePivot{}`.

Decode rejects:
- `phase >= k_grapple_phase_count`
- `target >= k_grapple_target_kind_count`
- `attach_length_mm < 0`
- `remaining_ns < 0`
- `pivot_count > k_rope_max_pivots`
- `kind >= k_rope_pivot_kind_count`
- `winding` outside {-1, 0, 1}
- `wrapped_urad < 0`

### Numbers

| Constant | Value | Lives in | Source |
|---|---|---|---|
| hook launch speed | 80'000 mm/s | `k_grapple` weapon row `.launch_speed` | engineering choice: 40 m in 0.5 s (the spin-up length); drop over 40 m about 1.2 m |
| hook gravity / drag | `k_gravity` / none | `stepHookFlight` | draft "physics apply"; drag omitted (40 m flight, keeps the arc predictable) |
| shooter velocity inheritance | full (`basis.shooter_velocity`) | `hookLaunchVelocity` | same rule as fired rounds (`spawnFromBasis`) |
| flight time limit | 1 s | `k_grapple` row `.lifetime` (existing value, new meaning) | existing row |
| rope range | 40 m | `Grapple::range` | existing row |
| retract | 400 ms | `Grapple::retract` | existing row |
| rest ratio | 0.5 | new `Grapple::rest_ratio` | decision 2 |
| full-stretch closing acceleration | 29'430 mm/s^2 (3 x 9810) | new `Grapple::full_stretch_accel` (`Acceleration`), replaces `full_stretch_force` | decision 2; TF2 2–3 g (memory) |
| hard stop | `L0 + max(0.2 L0, 1 m)` | `Grapple::stretch_ratio`, `min_stretch` | existing rows |
| hard-stop bias | 0.2 | `Grapple::constraint_bias` | existing row |
| rope radius | 15 mm | new `Grapple::rope_radius` | engineering choice: a 30 mm cord, pivots sit this far off a surface |
| leg sweep radius | `rope_radius / 2` | `updateRopePivots` | engineering choice: keeps a 7.5 mm margin over mm rounding of stored pivot points |
| terrain end skip | 500 mm | new `Grapple::end_skip` | engineering choice: an anchor at a structure's foot and the owner's feet do not read as terrain contact |
| terrain march step | 250 mm | `Grapple::ground_step` | existing row |
| pivots | at most 2, at most 1 `k_edge` | `k_rope_max_pivots` (`state/rope.hpp`) | decision 3 (existing 2-bend budget) |
| arc samples | 16 per full turn, at least 1, at most 64 per pivot | `k_rope_arc_samples_per_turn` (`kinematics/rope.hpp`) | engineering choice (drawing and cut tests) |
| wrapped angle unit | micro-radian, `int32` | `RopePivot::wrapped_urad` | engineering choice (341 turns of headroom) |

Delete `Grapple::flyoff_speed` and `Grapple::full_stretch_force` once nothing reads them. Update the `k_grapple_hook` projectile row comment: the hook flies under gravity in `AgentGrapple`, never as a `ProjectileState`.

### Behaviour, per tick

Cast tick (world_step cast block, for each performed `k_grapple_cast`):
- The basis is `grappleLaunchBasis` as today.
- The grapple becomes `{phase k_flying, target k_none, target_id 0, attach_length 0, anchor = basis.origin, hook_velocity = hookLaunchVelocity(basis), remaining_ns = k_grapple lifetime, pivot_count 0}`.
- A late cast (`lag = now - action.tick > 0`) then calls `advanceGrappleHook` `lag / k_physics_tick` times on the current world (the projectile catch-up idea), stopping early when the phase leaves `k_flying`.

Tether pass (`applyGrappleTethers`, vector order, every agent):
- `k_flying`: `advanceGrappleHook` once.
- `k_attached`: resolve the far end (today's rules and detaches), `updateRopePivots`, a snap clears the rope, else `ropeImpulse` on both ends through the path, then rewrite `anchor` to the far end's live centre.
- `k_idle` and `k_retracting`: nothing.

`advanceGrappleHook` order:
1. If `remaining_ns == 0`: retract (`phase k_retracting`, `remaining_ns = Grapple::retract`, pivots cleared, anchor kept).
2. Else `stepHookFlight`:
   - a `k_attached` hit sets `target`/`target_id`/`anchor` and `phase k_attached`, then runs `updateRopePivots`; a snap clears the rope, otherwise `attach_length_mm = round(ropePath length)`;
   - a `k_ground` hit retracts from the hit point;
   - otherwise `anchor`/`hook_velocity` advance, then `updateRopePivots` with the hook as the far end; a snap clears the rope, otherwise a path length above `Grapple::range` retracts from the hook.

Cut pass (`cutRopesByDamage`): every rope in `k_flying` or `k_attached` whose `ropePath` is touched clears.
- Rounds: every round that moved this tick (`prev_position != position`) with payload `k_explosive`, `k_kinetic`, `k_impulse` or `k_shock`; touched when the round segment comes within body radius + `rope_radius` of any leg.
- Blasts: every explosion spawned this tick with payload `k_explosive`, `k_impulse` or `k_shock`; touched when the centre lies within `explosionRadius` of any leg.

"Clears the rope" (snap, cut, the death and detach rules) everywhere means:
- `phase k_idle`, `target k_none`, `target_id 0`, `attach_length_mm 0`, `hook_velocity 0`, `remaining_ns 0`, `pivot_count 0`, `pivots = {}`, anchor kept;
- `arm.charge_ns = 0`, `arm.cooldown_remaining = max(current, k_grapple cooldown)`.

The agent/flag detaches in `applyGrappleTethers` (target gone, spawn-held, dead, flag index out of range or home/carried) clear the same fields without touching the arm, as today.

### Public API sketch

```cpp
// ---- unbound/state/rope.hpp (//unbound/state:rope) ----

/// \brief The phase of an agent's grappling hook: `k_idle` (no hook out), `k_flying` (the hook is
///   in the air, `AgentGrapple::anchor`/`hook_velocity` its centre and velocity, the rope paying
///   out with no force), `k_attached` (the rope holds `AgentGrapple::target`), `k_retracting` (the
///   hook runs back to the launcher over `Grapple::retract`, no rope physics).
enum class GrapplePhase : std::uint8_t { k_idle, k_flying, k_attached, k_retracting };

/// \brief Number of `GrapplePhase` values; the decoder rejects a byte at or past it.
inline constexpr std::size_t k_grapple_phase_count = 4;

/// \brief What a rope pivot wraps: `k_edge` a straight edge of a box or wedge, `k_round` the side
///   of a frustum or a sphere, `k_point` a fixed bend point (a pipe, a bend, a frustum rim).
enum class RopePivotKind : std::uint8_t { k_edge, k_round, k_point };

/// \brief Number of `RopePivotKind` values; the decoder rejects a byte at or past it.
inline constexpr std::size_t k_rope_pivot_kind_count = 3;

/// \brief Most pivots one rope holds. A wrap that needs one more, or a second `k_edge`, snaps the
///   rope (`updateRopePivots`).
inline constexpr std::uint8_t k_rope_max_pivots = 2;

/// \brief One place the rope bends around a map structure.
/// \detail `structure` indexes `GameMap::structures`. `feature` is `ropePivotAxis`'s feature index
///   (0 for `k_point`). `winding` is +1 or -1 for `k_edge`/`k_round` (always +1 on a sphere) and 0
///   for `k_point`. `wrapped_urad` is the wrapped angle in micro-radians, > 0 while the pivot
///   exists (0 for `k_point`); a pole wound twice holds about 4π. `far_point`/`owner_point`: where
///   the rope meets the pivot coming from the far end and where it leaves toward the owner, a
///   rope radius off the surface; equal for `k_point` (the bend point). Default-constructed for
///   unused entries.
struct RopePivot {
    RopePivotKind kind = RopePivotKind::k_point;
    std::uint16_t structure = 0;
    std::uint8_t feature = 0;
    std::int8_t winding = 0;
    std::int32_t wrapped_urad = 0;
    Vec3Point<ExactLength> far_point;
    Vec3Point<ExactLength> owner_point;
    constexpr bool operator==(RopePivot const&) const = default;
};

// ---- unbound/state/agent.hpp ----

/// \brief The grappling hook and its rope (field meanings per phase in the Design section's
///   "State and wire"; every field rides every snapshot).
struct AgentGrapple {
    GrapplePhase phase = GrapplePhase::k_idle;
    GrappleTargetKind target = GrappleTargetKind::k_none;
    std::uint64_t target_id = 0;
    std::int32_t attach_length_mm = 0;
    Vec3Point<ExactLength> anchor;
    Vec3<ExactSpeed> hook_velocity{};
    NanosecondI64 remaining_ns = 0 * ns;
    std::array<RopePivot, k_rope_max_pivots> pivots{};
    std::uint8_t pivot_count = 0;
};

// ---- unbound/kinematics/rope.hpp (//unbound/kinematics:rope) ----

/// \brief Arc samples `ropePath` emits per full turn of a `k_round` pivot.
inline constexpr int k_rope_arc_samples_per_turn = 16;

/// \brief The line a pivot wraps around, in mm: `origin` + t * `direction` for t in
///   [`extent_min`, `extent_max`], wrapped at `radius` (the surface radius plus the rope radius;
///   the rope radius alone for an edge).
struct RopeAxis {
    Vec3<double> origin_mm;
    Vec3<double> direction;
    double radius_mm = 0.0;
    double extent_min_mm = 0.0;
    double extent_max_mm = 0.0;
};

/// \brief The axis of `feature` of `structure` for a `kind` pivot whose rope neighbours are
///   `far_side_mm` and `owner_side_mm`, or nullopt when `structure` has no such feature or `kind`
///   is `k_point`.
/// \pre `rope_radius_mm > 0`.
/// \detail Box (`k_box`, tapered by its insets), `k_edge`, feature 0..11. Corners in the yaw-local
///   frame: bottom b0..b3 = (-hx,-hy), (+hx,-hy), (+hx,+hy), (-hx,+hy) at z = -hz. Top t0..t3 =
///   the same with the insets applied: (-hx+in_neg_x, -hy+in_neg_y), (hx-in_pos_x, -hy+in_neg_y),
///   (hx-in_pos_x, hy-in_pos_y), (-hx+in_neg_x, hy-in_pos_y) at z = +hz. All are rotated by
///   `yaw_rad` and offset by the centre. Edges: 0..3 b_i->b_(i+1 mod 4), 4..7 t_i->t_(i+1 mod 4),
///   8..11 b_i->t_i.
///   Wedge (`k_wedge`), `k_edge`, feature 0..8: b0..b3 as the box. Ridge r1 = (+hx,-hy,+hz),
///   r2 = (+hx,+hy,+hz). Edges: 0..3 bottom, 4 r1->r2, 5 b1->r1, 6 b2->r2, 7 b0->r1, 8 b3->r2.
///   Every edge axis: origin = start vertex, direction = unit(end - start), extent [0, |end -
///   start|], radius = `rope_radius_mm`.
///   Frustum (`k_frustum`), `k_round`, feature 0 (the side): origin = (cx, cy, cz - hz),
///   direction +z, extent [0, 2 hz], radius = r(zm) + `rope_radius_mm` with r(z) = `radius_mm` +
///   (`top_radius_mm` - `radius_mm`) * z / (2 hz) and zm = the mean of both neighbours' z minus
///   the origin's z, clamped to [0, 2 hz] (exact for a cylinder, an approximation on a cone).
///   Sphere (`k_sphere`), `k_round`, feature 0: origin = centre, direction = unit(cross(far - c,
///   owner - c)); when that cross product is shorter than 1e-6 mm^2, unit(cross(far - c, +z)), and
///   if that also degenerates unit(cross(far - c, +x)). Extent [-inf, +inf], radius = `radius_mm`
///   + `rope_radius_mm`.
///   Every other (kind, structure, feature) combination: nullopt. Pure.
[[nodiscard]] std::optional<RopeAxis> ropePivotAxis(StructurePrimitive const& structure,
                                                    RopePivotKind kind, std::uint8_t feature,
                                                    Vec3<double> const& far_side_mm,
                                                    Vec3<double> const& owner_side_mm,
                                                    double rope_radius_mm);

/// \brief A solved pivot: the two contact points, the wrapped angle, the arc and full lengths,
///   and whether the rope still wraps it.
struct PivotSolution {
    Vec3<double> far_point_mm;
    Vec3<double> owner_point_mm;
    double wrapped_rad = 0.0;
    double arc_length_mm = 0.0;
    double path_length_mm = 0.0;
    bool holds = false;
};

/// \brief The shortest rope from `far_side_mm` (A) around `axis` in `winding` direction to
///   `owner_side_mm` (P), continuing a wrap of `previous_wrapped_rad`.
/// \pre `axis.direction` is a unit vector; `axis.radius_mm >= 0`; `winding` is +1 or -1;
///   `previous_wrapped_rad >= 0`.
/// \detail Frame: e1 = unit of (A - origin) without its `direction` component (when shorter than
///   1e-9 mm: unit(cross(direction, +x)), or unit(cross(direction, +y)) when that degenerates),
///   e2 = cross(direction, e1). Per X in {A, P}:
///   - z_X = dot(X - origin, direction);
///   - q_X = its (e1, e2) coordinates;
///   - d_X = max(|q_X|, r);
///   - phi_X = atan2(q_X);
///   - alpha_X = acos(r / d_X) (pi/2 when r = 0);
///   - t_X = sqrt(d_X^2 - r^2).
///   Tangent angles tau_A = phi_A + winding * alpha_A and tau_P = phi_P - winding * alpha_P.
///   theta_geo = winding * (tau_P - tau_A) reduced into [0, 2 pi). `wrapped_rad` = theta_geo +
///   2 pi k with the integer k minimising |wrapped - previous| (the smaller on a tie), so
///   windings accumulate turn by turn.
///   L_planar = t_A + r * wrapped and dz = z_P - z_A. Contact axial coordinates:
///   z_TA = z_A + dz * t_A / L_planar and z_TP = z_A + dz * (t_A + r * wrapped) / L_planar (both
///   z_A when L_planar is 0).
///   For `clamp_to_extent` (an edge), both are clamped into the extent. Points: T_X = origin +
///   direction * z_TX + r * (cos tau_X e1 + sin tau_X e2). `far_point_mm` = T_A, `owner_point_mm`
///   = T_P.
///   `arc_length_mm` = sqrt((r * wrapped)^2 + (z_TP - z_TA)^2). `path_length_mm` = |A - T_A| +
///   `arc_length_mm` + |T_P - P|. Unclamped, this equals sqrt((t_A + r * wrapped + t_P)^2 +
///   dz^2), the unrolled straight line.
///   `holds` = wrapped > 0 and, without `clamp_to_extent`, both z_TA and z_TP inside the extent
///   (a rope that slides off the end of a pole releases it). A straight rope (A, axis and P in
///   line, rope tangent) gives wrapped = 0 and `holds` false. Pure; no rounding.
[[nodiscard]] PivotSolution solvePivot(RopeAxis const& axis, int winding,
                                       double previous_wrapped_rad,
                                       Vec3<double> const& far_side_mm,
                                       Vec3<double> const& owner_side_mm, bool clamp_to_extent);

/// \brief The rope as drawn and as tested for cuts: points from the owner end to the far end,
///   and its length.
struct RopePath {
    std::vector<Vec3<double>> points_mm;
    double length_mm = 0.0;
};

/// \brief The rope path of `grapple` from `owner_end_mm` to `far_end_mm` over its stored pivots,
///   reading round pivots' axes from `structures`.
/// \pre `grapple.pivot_count <= k_rope_max_pivots`.
/// \detail `points_mm` starts with `owner_end_mm`. Then, for pivot i = 0..pivot_count-1 (owner
///   side first): `pivots[i].owner_point`; for a `k_round` pivot whose
///   `ropePivotAxis(structures[structure], k_round, feature, its far neighbour, its owner
///   neighbour, Grapple::rope_radius)` has a value,
///   n = clamp(ceil(wrapped / (2 pi) * k_rope_arc_samples_per_turn), 1, 64) - 1 interior arc
///   points. These are evenly spaced in angle and in axial coordinate from `owner_point` back to
///   `far_point`, along the helix about that axis at its radius. Then `pivots[i].far_point` when
///   it differs from `owner_point`. The list ends with `far_end_mm`. A pivot's far neighbour is
///   the next pivot's `owner_point` or `far_end_mm`; its owner neighbour is the previous pivot's
///   `far_point` or `owner_end_mm`.
///   `length_mm` = the sum of the straight legs (owner end to the first contact, between pivots,
///   last contact to the far end) plus every pivot's arc length sqrt((r * wrapped)^2 + (axial
///   distance between its two contact points)^2). `wrapped` = `wrapped_urad * 1e-6`. A pivot
///   whose structure index is out of range, or whose axis is nullopt, contributes its two points
///   and no arc. With `pivot_count == 0`: `[owner_end_mm, far_end_mm]`, length = their distance.
///   Pure.
[[nodiscard]] RopePath ropePath(AgentGrapple const& grapple, Vec3<double> const& owner_end_mm,
                                Vec3<double> const& far_end_mm,
                                std::span<StructurePrimitive const> structures);

// ---- unbound/kinematics/agent_queries.hpp ----

/// \brief Whether either renderer draws `s`'s rope this tick: `s.live.grapple.phase != k_idle`.
[[nodiscard]] bool grappleCordVisible(PlayerState const& s);

// ---- src/unbound/physics/grapple.hpp ----

/// \brief (changed) As today, plus: a `k_world` hit sets `target_id` to the hit solid's index in
///   `solids` (`< map.structures.size()` for a map structure when `solids` is `worldSolids`).
/// \todo ISSUE 26-09-26-03 State grapple/turret invariants and tidy constants
[[nodiscard]] GrappleHit grappleCast(/* unchanged parameters */);

/// \brief The hook's launch velocity: `basis.shooter_velocity` + `basisViewAimDirection(basis)` *
///   the `k_grapple` row's launch speed, each component rounded to whole mm/s. Pure.
[[nodiscard]] Vec3<ExactSpeed> hookLaunchVelocity(LaunchBasis const& basis);

/// \brief One tick of hook flight: the next centre and velocity, and the hit that ended the
///   flight this tick, if any.
struct HookFlightTick {
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    std::optional<GrappleHit> hit;
};

/// \brief Advances a hook at `position` with `velocity` by one `k_physics_tick`: gravity, then a
///   swept cast along the tick's segment.
/// \pre `self` is the owner's `agent_id`.
/// \detail velocity' = `velocity` + (0, 0, -`k_gravity`) * tick, rounded to whole mm/s; end =
///   `position` + velocity' * tick, rounded to mm. No drag; no map-edge or play-bounds rule.
///   When |end - position| >= 1 mm: hit = `grappleCast(position, unit(end - position), |end -
///   position|, map, solids, agents, self, flags)`. On `k_attached`/`k_ground` the returned
///   `position` is `hit.anchor`, `velocity` is velocity', and `hit` is set. On `k_miss`, or a
///   segment shorter than 1 mm, `position` = end, `velocity` = velocity', no hit. So a hook falls
///   by exactly g * tick of vertical speed per tick, attaches on structures, deployables, agents
///   (not `self`) and free flags, and stops on terrain and region walls. Pure.
[[nodiscard]] HookFlightTick stepHookFlight(Vec3Point<ExactLength> const& position,
                                            Vec3<ExactSpeed> const& velocity, GameMap const& map,
                                            std::span<StructurePrimitive const> solids,
                                            std::vector<PlayerState> const& agents,
                                            std::uint64_t self, std::span<FlagState const> flags);

// ---- src/unbound/physics/grapple_step.hpp ----

/// \brief The hard stop of a rope attached at `attach_length`: `attach_length + max(attach_length
///   * Grapple::stretch_ratio, Grapple::min_stretch)`. Strictly greater than `attach_length` for
///   every `attach_length >= 0`. Pure.
[[nodiscard]] Length grappleMaxLength(Length attach_length);

/// \brief One rope end for `ropeImpulse`: its velocity, its mass (nullopt = immovable) and the
///   unit direction from it along the rope (toward its first contact or the other end).
struct RopeEnd {
    Vec3<Speed> velocity;
    std::optional<KilogramF64> mass;
    Vec3<double> toward;
};

/// \brief The velocity change of each end for this tick (zero for an immovable end).
struct RopeImpulse {
    Vec3<Speed> delta_owner;
    Vec3<Speed> delta_far;
};

/// \brief One tick of the pre-tensioned band with hard stop for a rope of path length `length`
///   attached at `attach_length`.
/// \pre `dt > 0`; `length >= 0`; `attach_length >= 0`; both `toward` are unit vectors; a present
///   mass is > 0 kg.
/// \detail w_o, w_f = inverse masses (0 for nullopt), w = w_o + w_f; `w == 0` returns zeros.
///   rest = `attach_length * Grapple::rest_ratio`. Spring: for rest < length and rest <
///   attach_length, the closing acceleration a = `Grapple::full_stretch_accel` * clamp((length -
///   rest) / (attach_length - rest), 0, 1) acts through the force F = a / w, impulse P = F * dt.
///   `delta_owner` = owner.toward * P * w_o and `delta_far` = far.toward * P * w_f. Otherwise the
///   spring is zero. So a free owner on an immovable anchor gains exactly a * dt along `toward`
///   whatever its mass, and two free ends close at a * dt (each its inverse-mass share).
///   Hard stop, additionally when length >= max = `grappleMaxLength(attach_length)`:
///   v_sep = -dot(owner.velocity + delta_owner, owner.toward) - dot(far.velocity + delta_far,
///   far.toward) and bias = `Grapple::constraint_bias` * (length - max) / dt. If v_sep + bias > 0,
///   J = (v_sep + bias) / w is added: owner.toward * J * w_o and far.toward * J * w_f. Only
///   components along each `toward` are changed. With no pivots (far.toward = -owner.toward)
///   momentum is conserved. Pure; no rounding.
[[nodiscard]] RopeImpulse ropeImpulse(RopeEnd const& owner, RopeEnd const& far, Length length,
                                      Length attach_length, SecondF64 dt);

/// \brief Whether a rope survived `updateRopePivots`.
enum class RopeUpdate : std::uint8_t { k_intact, k_snapped };

/// \brief One tick of wrap, unwrap and snap rules for `grapple`'s rope from `owner_end` to
///   `far_end`; writes `grapple->pivots`/`pivot_count` (and nothing else).
/// \pre `grapple` non-null; `grapple->phase` is `k_flying` or `k_attached`; `pivot_count <=
///   k_rope_max_pivots`; `solids` is `worldSolids(map, deployables)`.
/// \detail "Sweep X->Y" = a sphere of `Grapple::rope_radius / 2` swept from X to Y against
///   `solids`; "snap" = return `k_snapped` at once, the pivots as they were. The far end moves
///   unless `phase == k_attached && target == k_world`; the anchor's structure is
///   `target_id` when `phase == k_attached && target == k_world && target_id <
///   map.structures.size()`. In order:
///   1. Any pivot whose `structure` is out of range of `map.structures`, or whose (kind, feature)
///      has no `ropePivotAxis` (`k_point` excepted): snap.
///   2. Re-solve, far side first (i = pivot_count-1 .. 0), with A = the next pivot's
///      `owner_point` or `far_end`, P = the previous pivot's stored `far_point` or `owner_end`:
///      - `k_edge`: `solvePivot(axis, winding, wrapped, A, P, true)`;
///      - `k_round`: `clamp_to_extent` false;
///      - `holds` false removes the pivot (unwrap); else contact points are stored rounded to mm
///        and `wrapped_urad = round(wrapped * 1e6)`;
///      - `k_point`: removed when the sweep from A to P (excluding no solid) is clear.
///   3. Owner leg: sweep X->`owner_end` with X = `pivots[0].owner_point`, or `far_end` when there
///      are no pivots. The anchor's structure is excluded when X is the anchor. On the first
///      contact (solid index j, point c, normal n), classify j:
///      - j >= map.structures.size() (a deployable): snap.
///      - box/wedge: `k_edge`; candidates are its edges ordered by the distance between the edge
///        segment and the leg X->`owner_end` (ties by feature index), first one whose insertion
///        solve holds.
///      - frustum: `k_round` feature 0 when c.z lies more than `rope_radius` inside its z-range,
///        else `k_point` at round(c + n * rope_radius).
///      - sphere: `k_round` feature 0.
///      - arc, bend: `k_point` at round(c + n * rope_radius).
///      - Insertion solve: `solvePivot` with previous 0 and A = X, P = `owner_end`, for winding
///        +1 and -1 (sphere +1 only); the one that holds with the smaller wrapped angle wins. No
///        holding candidate: snap.
///      - `pivot_count == k_rope_max_pivots`, or a new `k_edge` while one exists: snap.
///      - Else insert at the front (`pivots[0]`).
///   4. Far leg, when the far end moves and at least one pivot exists: the same as 3 with the
///      sweep `pivots[last].far_point`->`far_end`, A = `far_end`, P = `pivots[last].far_point`;
///      the new pivot is appended at the back.
///   5. Anchor's own structure S (when there is one): Y = `pivots[last].far_point`, or
///      `owner_end`. n_S = outward normal of S at the anchor (nearest point of S). If dot(Y -
///      anchor, n_S) < 0 the rope enters S:
///      - box/wedge/frustum side/sphere: classify as in 3 with A = anchor, P = Y and append;
///      - frustum top or bottom face: `k_point` at the rim point toward Y, a rope radius outside
///        and beyond the face, appended;
///      - arc/bend: snap.
///   6. Every straight leg of `ropePath(*grapple, owner_end, far_end, map.structures)`:
///      - snap when a sample every `Grapple::ground_step` along it, more than `Grapple::end_skip`
///        along the path from both rope ends, is `pointInSolidColumn` (terrain, region walls);
///      - snap when a leg sweep hits a deployable;
///      - snap when a middle leg (between two pivots) sweep hits a structure other than its two
///        pivots' structures.
///   At most one wrap per leg per call. Returns `k_intact` otherwise. Pure apart from the writes.
[[nodiscard]] RopeUpdate updateRopePivots(AgentGrapple* grapple, Vec3<Length> const& owner_end,
                                          Vec3<Length> const& far_end, GameMap const& map,
                                          std::span<StructurePrimitive const> solids);

/// \brief What `advanceGrappleHook` left the hook in.
enum class GrappleFlightOutcome : std::uint8_t { k_flying, k_attached, k_retracting, k_cleared };

/// \brief One flight tick of `world->agents[owner_index]`'s hook with its end conditions.
/// \pre `owner_index < world->agents.size()`; that agent's `grapple.phase == k_flying`; `solids`
///   is `worldSolids(map, world->deployables)`.
/// \detail With g = the owner's grapple and the owner end its capsule centre (`position` + half
///   the suit height):
///   (1) `g.remaining_ns == 0`: retract (`phase k_retracting`, `remaining_ns =
///       Grapple::retract`, pivots cleared, anchor kept) -> `k_retracting`.
///   (2) `stepHookFlight(g.anchor, g.hook_velocity, map, solids, world->agents, owner id,
///       world->flags)`:
///       - hit `k_attached`: `target`/`target_id`/`anchor` from the hit, `hook_velocity` zero,
///         `remaining_ns` 0, `phase k_attached`, then `updateRopePivots` with the anchor as the
///         far end. A snap clears the rope -> `k_cleared`; else `attach_length_mm` = the
///         `ropePath` length rounded to mm -> `k_attached`.
///       - hit `k_ground`: retract from `hit.anchor` -> `k_retracting`.
///       - no hit: `anchor`/`hook_velocity` advance, then `updateRopePivots` with the hook as the
///         far end. A snap clears -> `k_cleared`. A `ropePath` length above `Grapple::range`
///         retracts from the hook -> `k_retracting`. Else -> `k_flying`.
///   "Clears" is the Design section's rope clear including the arm cooldown floor. No force acts
///   on the owner during flight. Writes only the owner's grapple and arm.
GrappleFlightOutcome advanceGrappleHook(WorldState* world, std::size_t owner_index,
                                        GameMap const& map,
                                        std::span<StructurePrimitive const> solids);

/// \brief The per-tick hook and rope pass of `stepWorld`, every agent in vector order.
/// \pre `next` non-null; `dt > 0`; `solids` is `worldSolids(map, next->deployables)`.
/// \detail `k_flying`: `advanceGrappleHook` once. `k_attached`: the far end and its detach rules
///   exactly as today (`k_world` = `anchor`, immovable; `k_agent` = the target's capsule centre,
///   velocity and suit mass, detached when absent, spawn-held or armor <= 0; `k_flag` = pole
///   midpoint of a `k_dropped`/`k_flying` flag with today's projectile lookup, detached
///   otherwise). Then `updateRopePivots`; `k_snapped` clears the rope (with arm floor) and skips
///   the pull. Else path = `ropePath(grapple, owner centre, far end, map.structures)`, owner
///   `toward` = unit(path[1] - path[0]), far `toward` = unit(path[n-2] - path[n-1]),
///   `ropeImpulse(owner end, far end, path length, attach_length_mm, dt)`. Both ends receive
///   their delta, through pivots too; every velocity write is rounded through whole mm/s. A
///   flag's delta follows today's flag rules (a pulled `k_dropped` flag launches via
///   `launchFlagProjectile` keeping its return timer; a `k_flying` flag re-aims its projectile).
///   Then `anchor` = the far end's live centre. `k_idle`/`k_retracting`: nothing. No grappling
///   agent: byte-identical no-op.
void applyGrappleTethers(WorldState* next, GameMap const& map,
                         std::span<StructurePrimitive const> solids, SecondF64 dt);

/// \brief Cuts every rope a damaging round or blast of this tick touches.
/// \pre `next` non-null; `next->tick` is the tick being produced.
/// \detail For every agent in vector order with `grapple.phase` `k_flying` or `k_attached`:
///   path = `ropePath(grapple, owner capsule centre, grapple.anchor, map.structures)`.
///   - A round in `next->projectiles` with `live.prev_position != live.position` and
///     `projectilePayload` in {`k_explosive`, `k_kinetic`, `k_impulse`, `k_shock`} touches the
///     rope when the distance between its segment prev_position->position and any path leg is
///     below its body radius + `Grapple::rope_radius`.
///   - An explosion in `next->explosions` with `spawn_timestamp == next->tick` and
///     `explosionPayload` in {`k_explosive`, `k_impulse`, `k_shock`} touches it when its centre
///     lies within `explosionRadius` of any leg.
///   A touch clears the rope (with arm floor). Owner, team and friendly fire are not consulted:
///   the rope owner's own rounds cut it. Rubber, shockwave and flag rounds never cut.
void cutRopesByDamage(WorldState* next, GameMap const& map);

// ---- src/unbound/physics/action_gate.hpp ----

/// \brief (changed) The cut gate: `prev.live.arm.item == k_grapple` and `prev.live.grapple.phase`
///   is `k_flying` or `k_attached`.
[[nodiscard]] bool grappleCutGate(PlayerState const& prev);

// ---- src/unbound/animation/grapple_pose.hpp ----

/// \brief The polyline both renderers draw for `s`'s rope with the launcher muzzle at `hand_mm`.
/// \detail `k_flying`/`k_attached`: `hand_mm` followed by `rope_path_mm[1..]` (the caller passes
///   `ropePath(...).points_mm`, whose first point is the sim's owner end). `k_retracting`: t =
///   clamp(1 - remaining_ns / Grapple::retract, 0, 1), `[hand_mm, lerp(anchor, hand_mm, t)]`.
///   `k_idle`: empty. `rope_path_mm` with fewer than two points: empty. Pure.
/// \todo ISSUE 26-09-26-03 State grapple/turret invariants and tidy constants
[[nodiscard]] GrappleRope grappleRopeGeometry(PlayerState const& s,
                                              std::span<Vec3<double> const> rope_path_mm,
                                              Vec3<double> const& hand_mm);
// GrappleRope loses `alpha` (the rope is always opaque).

// ---- src/unbound/animation/arm_pose.hpp ----

/// \brief (changed) Charging: clamp(charge / spin-up, 0, 1); else `k_flying`/`k_attached`: 1;
///   `k_retracting`: clamp(remaining_ns / Grapple::retract, 0, 1); `k_idle`: 0. Pure.
[[nodiscard]] double grappleReadyWeight(PlayerState const& state);

// ---- src/unbound/preview/grapple_aim.hpp ----

/// \brief (changed) The flight `ego` would launch if it released the throw key this tick, or
///   nullopt when not charging a grapple (unchanged gate).
/// \detail basis as today; position = basis.origin, velocity = `hookLaunchVelocity(basis)`. Repeat
///   `stepHookFlight` against `worldSolids(map, world.deployables)`, `world.agents` (ego excluded)
///   and `world.flags`, at most `k_grapple lifetime / k_physics_tick` times:
///   - a hit ends it with that hit;
///   - a straight distance from basis.origin above `Grapple::range` ends it as `k_miss` at that
///     position;
///   - running out of steps ends it as `k_miss` at the last position.
///   origin = basis.origin, range = `Grapple::range`. The preview ignores the ego's own motion
///   during flight and rope wrapping. Pure.
[[nodiscard]] std::optional<GrappleAimPreview> previewGrappleAim(/* unchanged parameters */);

// ---- src/unbound/shell/frame_scene.hpp (behaviour of buildFrameScene) ----
// interpolate_agent additionally sets, for `grapple.phase == k_flying`, grapple.anchor =
// round(anchor + hook_velocity * (agent_frac - 1) * k_physics_tick), so the drawn hook moves
// smoothly between ticks. Document it in buildFrameScene's \detail.

// ---- tools/scene_viewer/scene_script.hpp ----
/// `--pole <distance_mm>[,<radius_mm>,<height_mm>]`: scene_viewer.cpp seeds one `k_frustum`
///   cylinder (both radii `radius_mm`, default 300; from the ground to `height_mm`, default 8000)
///   centred `distance_mm` straight ahead of the spawn, as `--box` does. Malformed: exit 2 with
///   `"invalid --pole"`.
```

`sync/serialization.hpp` documents the codec order and rejects above. `physics/physics_world.hpp` step() \detail replaces the `target != k_none` cut wording with the phase gate, says the cut clears the rope fields to `k_idle`, and states the `remaining_ns` decay and `k_retracting -> k_idle` rule. `world_state.hpp` and `world_step.cpp` comments drop every `grapple_miss` mention.

## Acceptance criteria

1. After a grapple release the agent's grapple is `k_flying`, starting at `grappleLaunchBasis(...).origin` with `hookLaunchVelocity(basis)`. Each flying tick lowers `hook_velocity.z` by `k_gravity * k_physics_tick` (rounded) while nothing is hit. This holds for every suit.
2. A flying hook becomes `k_attached` on a structure, deployable, agent or free flag, and `k_retracting` on terrain or a region wall. It also retracts once its rope path exceeds `Grapple::range` or the row lifetime has elapsed. It never attaches to its owner.
3. F (or a performed `k_grapple_cut`, or overcharge at the start of the tick) during `k_flying` or `k_attached` leaves `k_idle` the same tick, with the arm cooldown at least the grapple cooldown and `items_ready` unchanged.
4. `k_retracting` ends in `k_idle` after `Grapple::retract`. No force acts during `k_flying` or `k_retracting`.
5. On an immovable anchor, the owner of every suit (light, medium, heavy) gains `full_stretch_accel * tick` toward its first rope contact on a tick whose path length equals the attach length. At or below `attach_length * rest_ratio` it gains nothing. At the hard stop, its velocity component away along the rope does not grow.
6. Two agents tied by a rope close at `full_stretch_accel * tick` per tick at the attach length whatever their suits, split by inverse mass.
7. With a pivot, both a hooked agent and the owner receive the pull, each toward its own nearest contact.
8. A rope crossing a box or wedge edge gets a `k_edge` pivot. A rope crossing a frustum side or a sphere gets a `k_round` pivot. A rope crossing an arc, a bend or a frustum rim gets a `k_point` pivot.
9. An owner circling a pole: the round pivot's `wrapped_urad` grows by about 2π·1e6 per lap. At unchanged path length, the owner leg shortens by about 2π·(pole radius + rope radius) per lap.
10. A pivot whose rope straightens is removed in the same tick. A point pivot is removed once the line past it is clear.
11. The rope snaps (`k_idle`, arm floor) on:
    - a second `k_edge`;
    - a third pivot;
    - a straight leg through terrain or a region wall (beyond `end_skip` from both ends);
    - a leg touching a deployable;
    - a middle leg through a structure;
    - a rope entering its own anchor's arc or bend.
12. After every tick, no straight leg of an intact rope passes through a structure, a deployable or terrain, apart from the anchor's own structure along its face and the `end_skip` margins.
13. A round with payload explosive/kinetic/impulse/shock whose tick segment passes within body radius + `rope_radius` of the rope cuts it, the rope owner's own included. A blast of those payloads whose radius reaches the rope cuts it. Rubber, shockwave and flag rounds do not.
14. The snapshot version is 67. A world with a flying hook, an attached rope with 2 pivots and a retracting hook round-trips. The decoder rejects every out-of-range byte listed in "State and wire".
15. `GrappleMissKind` and the presentation grapple fields are gone. A joined client draws a remote agent's flying hook, rope pivots and retract from snapshot state alone.
16. The aim help's orb sits where `previewGrappleAim`'s simulated flight hits; a cast released from a standing ego attaches within one tick's motion of that point.
17. The kernel identity hash is rewritten. `replay_test` stays green. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Do not test exact tuning values: 80 m/s, 3 g, 0.5, 15 mm, 500 mm, 16 samples, the kernel hash literal. Do not test the internal order of sweeps or the arc sample spacing. Express expectations as relations to the rows (`Grapple::full_stretch_accel * tick`, `grappleMaxLength(L0)`, `Grapple::range`). Construct maps from `testing::flatFloor()` plus pushed `StructurePrimitive`s.

- `ropePivotAxis`:
  - box: edge 0..11 endpoints equal the corners as specified, including a tapered box and a yawed box; extent = edge length; radius = rope radius.
  - wedge: edges 0..8.
  - frustum side: cylinder radius = radius + rope radius; cone radius between bottom and top by mean neighbour height, clamped.
  - sphere: axis perpendicular to both neighbours; collinear neighbours still give a unit axis.
  - nullopt for `k_point`, arc, bend, an out-of-range feature, and a feature of the wrong kind.
- `solvePivot`:
  - straight rope through a tangent: wrapped about 0, `holds` false.
  - 90° bend over an edge (A above one face, P beside the other): wrapped about π/2; path length = |A-T_A| + arc + |T_P-P|, equal to the unrolled formula when unclamped.
  - cylinder with previous about 2π·k: k turns preserved, length grows by 2πr per turn.
  - helix: dz != 0 gives arc length sqrt((rθ)^2 + dz_arc^2).
  - winding sign: the wrong winding does not hold at insertion.
  - extent: round contact off the pole's top gives `holds` false; edge contact beyond the vertex clamps to the vertex and still holds.
  - A or P inside the radius: d clamped, no NaN.
- `ropePath`:
  - no pivots: two points, length = distance.
  - one `k_edge`: owner, owner_point, far_point (unless equal), far; length = legs + arc.
  - one `k_round` with 2 turns: interior arc points present, all at the axis radius; length includes the analytic arc.
  - out-of-range structure index: no arc, no crash.
- `stepHookFlight`:
  - open air: vertical speed drops by g·tick (rounded); position = end.
  - hits a box: attached, position = hit anchor.
  - hits terrain: `k_ground`.
  - hits an agent other than self: attached `k_agent`; self is ignored.
  - a sub-mm segment: no sweep, no hit.
- `hookLaunchVelocity`: equals shooter velocity + aim direction times the row launch speed (relation), rounded.
- `grappleMaxLength`: strictly greater than its argument; floor and percentage regimes on both sides of the 5 m boundary (as today's tests, new meaning).
- `ropeImpulse`:
  - immovable far end: owner delta = toward * a(L) * dt for each suit mass (light, medium, heavy) at L = attach length;
  - zero at and below rest;
  - linear between rest and attach length;
  - two masses: relative closing equals a * dt, shares by inverse mass;
  - no pivots: momentum conserved;
  - hard stop: radial separating speed removed, tangential untouched, approaching pair spring only, bias pulls in when past max with zero velocity;
  - both immovable: zeros;
  - toward directions not opposite (a pivot): each end changes only along its own toward.
- `updateRopePivots`:
  - clear line: no change, `k_intact`.
  - box between owner and anchor: one `k_edge` with a holding winding.
  - owner circles a frustum pole through several ticks: one `k_round`, `wrapped_urad` increasing monotonically by about 2π per lap.
  - sphere: `k_round`.
  - arc and bend: `k_point`.
  - straightening: pivot removed.
  - second edge (two boxes): `k_snapped`.
  - third pivot: `k_snapped`.
  - terrain crest between the ends (hilly fixture or a raised layer): `k_snapped`; terrain within `end_skip` of an end does not snap.
  - deployable on the leg: `k_snapped`.
  - anchor on a box's top face with the owner below the face plane: an edge of that box is appended.
  - anchor on a pipe with the rope entering it: `k_snapped`.
  - flying hook (moving far end) passing a pole: far-leg pivot appended at the back.
  - invalid stored structure index: `k_snapped`.
  - k_snapped leaves the pivots as they were.
- `advanceGrappleHook`:
  - each outcome: flying, attached (`attach_length_mm` equals `ropePath` length rounded), ground retract, range retract, lifetime retract, cleared on snap.
  - writes only the owner's grapple and arm.
- `applyGrappleTethers`:
  - today's detach classes (target gone, spawn-held, dead, flag index out of range, home or carried) under the new fields.
  - pull through a pivot reaches a hooked agent.
  - flag pulled launches and keeps its timer.
  - two agents hooking each other.
  - no grappler: identical world.
- `cutRopesByDamage`:
  - a disc crossing the rope cuts it.
  - the owner's own round cuts it.
  - a round passing just outside body radius + rope radius does not.
  - an explosive blast within radius cuts it; outside does not.
  - rubber and shockwave never cut.
  - a cut rope sets the arm cooldown floor.
  - a `k_flying` rope is cut too.
- `grappleCutGate` and step(): F during flight clears to idle with cooldown floor and pouch unchanged; overcharge does the same; a late authored cut in flight is admitted; a cut with `k_idle`/`k_retracting` is refused (gate closed).
- `grappleRopeGeometry`, `grappleReadyWeight`, `grappleCordVisible`: one case per phase.
- `previewGrappleAim`: orb on a box ahead at the simulated hit (below the straight aim line by the gravity drop at long range); ground and miss outcomes; nullopt when not charging.
- Serialization: round trip of all phases and both pivot kinds with points; every reject listed.
- `buildFrameScene`: a flying hook's anchor is interpolated backward along `hook_velocity` at `agent_frac` < 1, unchanged at 1.
- `scene_script`: `--pole` parses with defaults, explicit values and the malformed error.
- Smoke (physics, through `stepWorld`): flat floor plus a vertical `k_frustum` pole (radius 300 mm, 6 m tall) 8 m ahead of a light agent with the grapple arm, aim at mid-height.
  1. Hold throw for the spin-up, then release.
  2. The grapple stays `k_flying` for at least 2 ticks with the anchor advancing toward the pole, then becomes `k_attached` on `k_world`.
  3. Over the next second the distance to the pole shrinks (pre-tensioned pull).
  4. Then set a tangential velocity of 10 m/s on the agent: within 2 s a `k_round` pivot on the pole exists and `wrapped_urad` grows.
  5. A throw press clears to `k_idle`.
  6. Repeat with medium and heavy: step 2 holds for all three.

## Playtest steps

Rewrite P-WPN-18..21 and the grapple sub-step of P-ARM-08 as follows (orchestrator).

- Hook flight (`./play --host`, `testbed`, light, arm = grapple, third person):
  - hold F 0.5 s and release at a structure 30 m away: a pink hook flies a slight arc and holds on at the aim orb.
  - Wrong: hook appears instantly at the target, or flies straight through the structure. Over: a drop so steep you must aim a metre high at 20 m.
  - Hook terrain: hook runs back to the launcher in about 0.4 s, no pull. Sky shot: flies about 40 m, then runs back.
- Instant release: release F at the sky and press F again while the hook still flies: hook and rope vanish at once. Wrong: the hook keeps flying or still attaches.
- Pull (each suit, `testbed` wall at 25 m):
  - hook and do nothing: pulled at once toward the wall, about 20 m/s at mid-way (speed HUD), the same feel on light, medium and heavy;
  - hanging under an overhang, you bob and settle about a third of the way down.
  - Wrong: no pull until you move away; heavy barely moves. Over: lethal wall impact from 25 m.
  - Two clients: light hooks heavy and heavy hooks light: the light flies, the heavy moves about 1/7 as far, in both cases.
- Pole wrap (`drop`, light, a frustum tower):
  - hook the tower side and ski or jet tangentially: the rope wraps around the tower, you spiral inward and faster, the rope visibly winds;
  - swing back the other way: it unwinds.
  - Wrong: rope through the tower, or rope length unchanged per lap. Over: rope jitters between wrapped and unwrapped.
- Edges and snaps (`skatepark`):
  - hook a box top from below a corner: the rope bends over the edge;
  - swing so it would cross a second box: it snaps;
  - rope over a pipe: bends at a point;
  - rope across a hill crest (`rolling_hills`): snaps.
  - Wrong: rope through any geometry. Over: snaps on a clear line.
- Cuts (`--host` plus a client, CTF teams, `friendly_fire = 0`):
  - while the host swings, the client shoots a disc through the rope: it snaps;
  - a teammate's chaingun through the rope also snaps it;
  - your own disc fired along the rope snaps it;
  - a rubber grenade does not.
- Joiner view (P-NET-11 rewrite): the host casts into the sky and at a pole while the client watches: the hook flies smoothly (no 20 Hz stepping), wraps and retracts the same as on the host.
- Arm (P-ARM-08 grapple sub-step): the launcher stays up while the hook flies and while attached, and sinks over the last 0.4 s of a retract.

## Sequencing

Each step builds, passes `tools/run_tests.sh` and the three gates on its own. Rewrite the kernel identity hash in every step that changes sim behaviour (the test prints the new value). Steps are serial; this plan cannot run in parallel with another plan touching `physics/world_step.cpp`, `physics_world.cpp` or `sync/serialization.cpp`.

1. Data:
   - Add `unbound/state/rope.hpp` and its target.
   - Add to `weapon::Grapple` `rest_ratio`, `full_stretch_accel`, `rope_radius` and `end_skip` (keep `flyoff_speed`/`full_stretch_force` for now).
   - Add `launch_speed` to the `k_grapple` weapon row.
   - Add `kinematics:rope` (`ropePivotAxis`, `solvePivot`, `ropePath`) with tests.
   - No sim change.
2. State and wire switch, behaviour preserved except the fly-off:
   - `AgentGrapple` new layout; serialization (version 67) and its tests.
   - `grappleCutGate`/step() cut and decay rules on phases.
   - Cast block: instant cast as today writing phases (`k_attached`; `k_ground`/`k_miss` -> `k_retracting` from the cast's anchor).
   - Port `updateGrappleBends` to write `k_point` pivots.
   - `grappleRopeGeometry` takes the path; `grappleReadyWeight`, `grappleCordVisible` and both renderers updated.
   - Delete the presentation grapple fields, `GrappleMissKind`, the GameClient derivation, the fold lines and `flyoff_speed`.
   - Kernel hash.
3. Pull:
   - `ropeImpulse` replaces `tetherImpulse`; `attach_length_mm` and new `grappleMaxLength` meaning.
   - The far end is pulled through pivots.
   - Delete `full_stretch_force`.
   - Kernel hash.
4. Hook flight:
   - `hookLaunchVelocity`, `stepHookFlight`, `advanceGrappleHook`; the cast block creates `k_flying`, with late-cast catch-up.
   - The tether pass gets the new signature (map) and flying handling.
   - `previewGrappleAim` flight; `buildFrameScene` sub-tick hook.
   - Update the timing comments of the grapple scenes in `tools/scene_viewer/scenes/` (the line now flies before it holds).
   - Kernel hash.
5. Rope pivots:
   - `updateRopePivots` replaces `updateGrappleBends` (edge, round, point, own-anchor, snaps).
   - `grappleCast` sets the `k_world` `target_id`.
   - Renderers draw arcs via `ropePath` with `map.structures`.
   - `--pole` grammar plus `tools/scene_viewer/scenes/grapple_e_pole_wrap.sh`: light, `--pole 8000`, hold and release F at the pole, then a sideways move. Shots at release, mid-flight, attach, a quarter lap and a full lap. The header comment states what correct, wrong and over look like (rope tangent to the pole, winding visible, never through it).
   - Kernel hash.
6. Cuts: `cutRopesByDamage` and its call after the mine-chain explosions; kernel hash.
7. Tidy:
   - Carry the `ISSUE 26-09-26-03`/`26-09-28-04` links onto the changed declarations.
   - Make sure no comment mentions fly-off, bends or `rest_length`.
   - The orchestrator rewrites the STATUS grapple bullet, KEYS F row, MAP (`state:rope`, `kinematics:rope`, physics grapple bullets), PLAYTEST, and drops item (d) of issue 26-09-13-01.

## Out of scope / follow-ups

- Snap and cut feedback: a sound cue and a frayed-end look, fed by a `WorldStepEvents` rope event.
- Melee blades and agent bodies crossing a rope (cut or clothesline).
- Terrain wrapping (ridges as edge pivots) instead of snapping.
- Exact wrapping on pipes, bends, frustum rims and cones (geodesics) instead of point pivots and the mean-height cone radius.
- A hook held by a deployable stays in mid-air when the deployable is destroyed (existing behaviour): detach, which needs a deployable target kind.
- Ropes wrapping deployables instead of snapping.
- Drawing the predicted flight arc in the aim help.
- The weapons CSV "numbers" row says the grapple carries 1/2/2 shots; the public summary says "as many shots as grenade slots" (3/4/5, as implemented). A decision for the developer, untouched here.
- Verify the Titanfall 2 figures against a source and retune `rest_ratio`/`full_stretch_accel` after the playtest.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
