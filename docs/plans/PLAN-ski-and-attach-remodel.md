# PLAN-ski-and-attach-remodel: one ski field for floors, slopes and walls

Status: ready
High pair: yes (rewrites the movement core of `step()`, the wire and the input mapper's attach rule; many cross-cutting deletions)
Backlog source: docs/backlog/ski-and-attach-remodel.md
Concept sources:
- csvs/unbound - movement.csv row `general,"everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions"`
- csvs/unbound - movement.csv rows `direction + jet,apply force vector in that direction`, `only jet,apply force that cancels gravity (used to hover)`
- csvs/unbound - numbers - armors.csv rows `mass [kg],100,300,700`, `#thrusters,2,4,8`, `energy,1000,2000,4000`

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Skiing and wall attaching become one mechanic: a ski field that acts on any surface below the skier within 0.5 m, holds the body on a 10 cm layer above it, and steers through friction that is zero along the ski heading and strong across it. The heading is real sim state that turns at a limited rate. On a face steeper than 60° the player can lock into a horizontal wall-run, which the suit's jets fund automatically. This replaces today's separate stacks for terrain ski, structure attach, grip brake, edge hold, jet hold and carve, which ISSUES has tracked as inconsistent since 2026-09-02. Movement is then expressed as forces in one place, per the movement CSV.

## Scope

In:
1. **Ski field.** While ski is engaged, the nearest surface within `k_ski_range` (0.5 m) whose outward normal is in the lower hemisphere of `up` exerts these forces:
   - a capped spring-damper (at most g/2) toward the `k_ski_layer` (10 cm) above it;
   - while the body is at or below the layer and not jetting, the surface bears gravity's into-surface component, so the skier hovers at the layer on floors, slopes and walls alike;
   - no leg drive while the field is on.
2. **`up` is world +z today**, delivered by one function, `skiUp(state)`. Every hemisphere, steepness and horizontal test takes `up` as an argument, so a later dynamic up changes only that function and adds state (developer 2026-10-01).
3. **Ski heading.** `AgentBody::ski_heading` is authoritative state. It chases the commanded direction at `clamp(k_ski_heading_gain·Δ, ±k_ski_heading_max_rate)` within the surface plane, an absolute rate limit that a quick view turn cannot get around.
4. **Friction.**
   - Omni (no direction key, not locked): today's isotropic `skiOmnidirectionalAccel` (near zero), and the heading follows the velocity.
   - Directional (key held or locked): zero friction along the heading. Across it, the sideways velocity is removed at up to `skiEdgeCap(speed)` = g·(0.5 + |v|/20 m/s) per second, never reversed.
   - This gives the three feels: forward on rails, diagonal steering, sideways carving at a cost in speed.
5. **Lock (attach).**
   - It engages on a face with `dot(n, up) < k_ski_lock_max_up_cos` (steeper than 60°), unclamped, ski engaged and `attach_held`.
   - The command becomes the face's horizontal line (`skiLockLine`, the one function a later diagonal line replaces), and S reverses it.
   - The edge friction becomes one-sided (it removes only downward drift and never upward momentum).
   - Jets cover the remaining downward drift automatically, up to `thrustAccel(suit)`, draining energy in proportion. When they cannot, the body slides down.
   - Jump releases the lock and pushes off along the face normal.
6. **Input mapper.**
   - New `AttachMode::k_side`, the default: within range of a steep face while ski is engaged, the press of the side key pointing toward the face latches `attach_held`.
   - The latch clears on the press of the side key pointing away, on ski release, or when a held lock is lost.
   - `hold`/`toggle` stay selectable.
7. **HUD and context.** The attach arrow shows whenever an eligible lock face is within range, the same in every state (skiing, locked or neither), and points at it. The refused cue is removed. The mapper's facing normal, `EgoContext::attached`, the attach sound loop, the tutorial grind phase and the trajectory preview read the new state.
8. **Animation.** The ski crouch drop is halved: light 55, medium 80, heavy 85 mm.
9. **Removal.** The old attach and ski-steer machinery, its constants and its tests are deleted (list under Design). The snapshot format goes up by one.

Out (follow-ups, do not add):
- A dynamic `up` (loops, ceiling skiing).
- Diagonal lock lines (up or down the face).
- Thruster visuals or sound for the automatic lock jets.
- The attached-capsule visual tilt (ISSUES).
- Bots that ski.
- Changing the jump cooldown (1.4 s, PLAN-night10), which limits wall-to-wall jump rhythm.
- Any change to impact damage (developer 2026-10-01: same rule; the field smooths transitions).
- Retuning seeds beyond the table.

## Current state

- `src/unbound/physics/physics_world.cpp` `step()` (~730–1700) dispatches jetting, grounded ski or ground, and airborne:
  - Terrain ski: `skiOmnidirectionalAccel`/`skiDirectionalAccel` plus carve `skiSteerAccel` with `k_ski_carve_*` (`movement.hpp`), gated by `k_ski_min_speed` while a direction is held.
  - Structure and shaft-wall attach (unclamped, `attach_held`): `classifyFaceSupport` (`volume_contact.hpp`), `classifyStructureSupport` and `judgeFreshGrab` (`surface_contact.hpp`), the grab inside the structure sweep (`resolve_against_face`), `wallRideLine`, `filterOffLineAccel`/`edgeHoldFilter` (energy-fed edge hold), `jet_hold`, the gap spring `k_attach_track_spring`, the adhesion budget `requiredAttachPull` + `rotateVelocityOntoFace`, and the grip brake `gripNormalLoad`/`applyGripBrake` (`attach_grip.hpp`).
  - Energy goes through `edge_hold_drain_millis`.
- `src/unbound/physics/state.hpp` `AgentBody`: `grounded`, `structure_supported`, `wall_supported`, `attach_normal`, `edge_hold_drain_millis`, `jet_drain_millis`, `jetting`, `skiing`, `ski_axis` (presentation), `jump_cooldown_remaining`. `PlayerState::attach_refused` (one-shot, not serialised). All are serialised in `src/unbound/sync/serialization.cpp`.
- Constants: `physics/constants.hpp` (`k_support_attach_mm`, `k_support_detach_mm`, `k_attach_*`, `k_wall_steer_*`, `k_ski_carve_*`, `k_ski_offline_accel_fraction`, `k_edge_hold_*`, `k_jet_hold_*`, `k_walk_support_cos` 0.5, `k_impact_bounce_fraction`) and `physics/suit.hpp` (`k_ski_friction_coeff` 0.01/s, `k_ski_min_speed` 8 m/s, `k_run_top_speed` 10 m/s, `thrustAccel` = thrusters × 975 N / mass).
- Input: `src/unbound/input/keymap.hpp` `AttachMode{k_hold,k_toggle}` and `KeymapSettings{attach_with_ski=true, attach_with_direction=false, attach_mode=k_hold}`; `EgoContext{attached, facing_face_normal}`. Config is `src/unbound/config/game_config.hpp` (`attach_mode = "hold"`, `attach_with_ski`, `attach_with_direction`).
- HUD: `render/hud_overlays_3d.{hpp,cpp}` `drawAttachIndicator3d(camera, w, h, state, attach_refused, map)` queries the map itself. `ui/attach_support.hpp` `isFaceGripLoaded`. In `app/main.cpp`, `nearestFacingNormal` feeds the mapper. `app/ego_context.cpp` sets `attached` from the latches.
- Other readers: `render/ski_dish.{hpp,cpp}` (`skiing`, `ski_axis`, `attach_normal`, latches), `animation/body_motion_drive.hpp` (`crouchDrop` 110/160/170 mm; walking predicate excludes `wall_supported`), `app/tutorial_director.cpp` (grind phase reads `structure_supported`), `preview/trajectory.cpp` (infers `attach_held` from the latches), `audio/sound*.cpp` (attach loop).
- STATUS "Movement constraint", "Structure-face attach", "Staying on the face", "The edge hold ...", "Speed-scaled, rate-capped carve" describe today's model. ISSUES entries made obsolete by this plan: "Wall-ride steering — deferred edges", "Directional ski filter differs between terrain and an attached ride", "Adhesion budget is a one-tick measurement", "Attach retune follow-ups", the fresh-grab angle entry (~line 110), "Omni-ski energy phases"; "Skiing down ramps feels slow" needs a re-check after this plan. PLAYTEST §P and the omni-ski/edge-hold steps go stale.
- Must land after **PLAN-unify-force-damage** (in progress; it also edits `physics_world.cpp`, `state.hpp` and `serialization.cpp`). Start from the main that includes its merge.

## Design

### Model per tick (inside `step()`, pure)

Notation: `up = skiUp(prev)`, `n` = ski surface normal, `d` = capsule-to-surface distance, `v_t` = velocity minus its `n` component, `h` = `ski_heading`.

1. **Surface.** If `ski_held`, `s0 = skiSurface(map, solids, prev feet, capsule, up)`.
2. **Engaged.** `effective_skiing = ski_held && s0.found && !(direction key held && |v_t| < k_ski_min_speed && !lock_wanted)`, where `lock_wanted = !clamped && attach_held && isSkiLockFace(s0.normal, up)`. The speed gate keeps "run up to speed first" exactly as today: below it, ski + direction runs on the legs.
3. **Grounded.** At tick start, `grounded` is today's terrain/walk-support test, or `effective_skiing && s0.distance <= k_ski_layer + k_ski_layer_ramp`. The jump gate, the dash and the walking pose read this as today.
4. **Lock.** `lock = lock_wanted && effective_skiing` (start of tick). A jump this tick clears it.
5. **Heading.**
   - Command: if `lock`, `c = skiLockLine(n, up, view_forward, h, reverse = move_back held)`. Otherwise, with a direction key held, `c` = `walk_direction` projected onto the plane ⟂ `n` (clamped: `slice_dir · sign`). Otherwise there is no command.
   - On the first engaged tick after a non-engaged one (`!prev.body.skiing`), or with no command, set `h` to the direction of `v_t` when `|v_t| > k_zero_velocity_threshold`; otherwise keep `h` projected onto the plane.
   - With a command, `h = stepSkiHeading(h, c, n)`.
   - Clamped sessions set `h = ±slice_dir` with no rate limit (the slice is the only line).
6. **Accelerations.** Start from gravity.
   - If `effective_skiing && s0.distance <= k_ski_layer && !jetting`, subtract gravity's `n` component (the layer bears it).
   - Add `n · skiLayerAccel(s0.distance, dot(prev_v, n))`.
   - Omni (no command): add `skiOmnidirectionalAccel(suit, prev_v, n)`.
   - Air drag and jet thrust as today. No `walkDriveAccel` while `effective_skiing`.
7. **Integrate:** `new_v = prev_v + accel·tick`.
8. **Edge.** With a command (key held or `lock`): `new_v = applySkiEdge(new_v, n, h, up, one_sided = lock)`.
9. **Lock assist.** If `lock && !jetting`: `skiLockAssist(new_v, n, h, up, thrustAccel(suit), funded)` with `funded = min(1, energy / full-tick cost)`. Its `applied` speed is billed (step 13).
10. **Jump.** Today's rule. While `effective_skiing` the jump uses `jumpImpulse(suit, v, s0.normal, dir)` and releases the lock.
11. **Contacts.** The terrain clamp, region sweep, structure sweep and pinch run as today. `resolve_against_face` loses the grab branch: it is `resolve_wall` or `resolve_impact` by `|n.z|` only. Impact damage is unchanged (`surfaceImpactSpeed`).
12. **End of tick.**
    - `s1 = skiSurface(end feet)` (if `ski_held`).
    - `out.body.skiing = effective_skiing && s1.found`.
    - `ski_normal = s1.normal` (quantized) or zero.
    - `ski_locked = lock && s1.found && isSkiLockFace(s1.normal, up) && attach_held`.
    - `ski_heading = h`.
    - `ski_axis = h` while a command applied, else zero (the dish's directional versus omni look).
    - `out.body.grounded` = today's terrain/walk support or `out.body.skiing && s1.distance <= k_ski_layer + k_ski_layer_ramp`.
13. **Energy.** The lock assist drains `k_energy_drain_per_second · tick · applied / (thrustAccel · tick)` through the milli accumulator `ski_lock_drain_millis` (renamed `edge_hold_drain_millis`), only on non-jetting ticks. Regen is as today.

This produces the draft's behaviours without special cases:
- Downhill: omni with near-zero friction, the heading following `v`.
- Crests: above the layer the spring pulls toward the surface, so the body stays on.
- Walls: gravity is tangential, the spring holds the layer, and the edge (horizontal heading) and jets cancel the downward drift.
- More-than-half pipe: the one-sided edge and assist never remove upward momentum, and the field switches off on the overhang (`dot(n, up) < -slack`).
- Empty pool: `funded = 0`, so the body slides down.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_ski_range` | 500 mm | backlog "let's start with 0.5 m" | `physics/constants.hpp` |
| `k_ski_layer` | 100 mm | backlog "10cm above the surface" | same |
| `k_ski_layer_max_accel` | g/2 = 4905 mm/s² | backlog "attraction of g/2" | same |
| `k_ski_layer_ramp` | 50 mm (spring k = max/ramp ≈ 98 /s²) | engineering: linear zone so the layer does not chatter (developer 2026-10-01 "capped spring") | same |
| `k_ski_layer_damping` | 20 /s (≈ 2√k, critical) | engineering | same |
| `k_ski_overhang_slack` | 0.035 (renamed `k_attach_overhang_slack`) | existing grab gate, "lower hemisphere" | same |
| `k_ski_lock_max_up_cos` | 0.5 (60°) | backlog "the wall is >60 deg steep" | same |
| `k_ski_heading_gain` | 3 /s | seed (developer-approved law 2026-10-01) | same |
| `k_ski_heading_max_rate` | 2 rad/s | seed, same | same |
| `k_ski_edge_base` | g/2 | seed, same: `skiEdgeCap(v) = k_ski_edge_base·(1 + 2·|v|/k_ski_edge_speed_ref)` = g·(0.5 + |v|/20 m/s) | same |
| `k_ski_edge_speed_ref` | 20 m/s | seed, same | same |
| `k_ski_friction_coeff`, `k_ski_min_speed` | unchanged (0.01/s, 8 m/s) | existing | `physics/suit.hpp` |
| crouch drop | 55 / 80 / 85 mm (halved) | developer 2026-10-01 | `animation/body_motion_drive.hpp` `crouchDrop` |

Consequences to keep in mind (seeds, playtest tunes):
- At ≥ 10 m/s the edge cap reaches 1 g, so a horizontal wall-run costs no energy until air drag slows it (developer 2026-10-01: keep).
- At rest on a plumb wall the jets pay g/2: 25 % of a light's full jet drain rate, 44 % of a heavy's.

### Deletions

- Delete `physics/attach_grip.hpp` and its test.
- In `physics_world.{hpp,cpp}`, delete `filterOffLineAccel`, `edgeHoldFilter`, `rotateVelocityOntoFace`, `requiredAttachPull`, `wallRideLine`, `faceForwardDir`, the `jet_hold` path, the gap spring, the grip brake block and the grab inside `resolve_against_face`.
- In `movement.hpp/.cpp`, delete `skiDirectionalAccel` and `skiSteerAccel`.
- In `surface_contact.hpp/.cpp`, delete `judgeFreshGrab`, `FreshGrabVerdict` and `isFreshGrabbableFace`.
- `classifyStructureSupport` and `classifyFaceSupport` lose the ski path (the `ski_held` argument, the attach/detach band, the fresh-grab velocity argument) and keep walking support only. `FaceAttachState` goes; `structure_supported` keeps its walking-support (roof) meaning.
- Constants: `k_support_attach_mm` and `k_support_detach_mm` (if only the ski path read them), `k_attach_adhesion_max`, `k_attach_track_spring`, `k_wall_steer_cos/sin`, `k_ski_carve_*`, `k_ski_offline_accel_fraction`, `k_edge_hold_*`, `k_jet_hold_*`, `k_attach_grip_*` and `k_attach_grab_max_normal_speed`. Keep `k_attach_normal_scale` (the normal codec).
- State: `AgentBody::wall_supported`, `attach_normal` (renamed `ski_normal`), `PlayerState::attach_refused` and every reader of the refused cue (`events.hpp`, `world_step.cpp`, `client/game_client.*`, `app/session*.{hpp,cpp}`, `app/main.cpp`, `render/renderer_api.hpp`, the HUD flash and its tuning constant in `render/hud_overlay_tuning.hpp`).
- `ui/attach_support.{hpp,_test.cc}`, which `ski_locked` replaces.
- In `app/main.cpp`, `nearestFacingNormal`.
- Tests that pin the deleted behaviour are deleted, not rewritten: grip, edge hold, jet hold, adhesion, carve, fresh grab, ride line, `EdgeHoldEnergyTest` and the attach refusal tests.

### State and wire

`AgentBody` (`physics/state.hpp`):
- `ski_heading` (`Vec3<double>`, unit or zero, quantized by `k_attach_normal_scale` like the normal);
- `ski_normal` (was `attach_normal`; the ski surface normal of this tick, zero when not skiing);
- `ski_locked` (bool);
- `ski_lock_drain_millis` (was `edge_hold_drain_millis`);
- delete `wall_supported`.
`skiing` means "the ski field acted this tick". `ski_axis` keeps its presentation meaning (above).

`serialization.cpp` writes the new fields and drops the removed ones, and `k_snapshot_format_version` goes up by exactly one from main at merge time. Input `PlayerControls` is unchanged (`ski_held` and `attach_held` stay on the wire).

### Modules and dependencies

- New `src/unbound/physics/ski_field.{hpp,cpp}` in `:sim` (beside `surface_contact.cpp`/`volume_contact.cpp`, which it calls). It holds no data types beyond `SkiSurface`, so no leaf split is needed.
- `app` (already depends on `physics:sim`) calls `skiLockFaceNear` for the HUD arrow and the mapper context. `render` no longer queries the map for the arrow: `drawAttachIndicator3d` takes the face normal from the frame scene, which removes one render → map use. `ui:attach_support` is deleted.
- Threads: unchanged; everything new is in the pure sim step or in the main thread's per-frame context build.
- Config: `attach_mode` accepts `hold|toggle|side`, default `side`. `attach_with_ski` and `attach_with_direction` keep their meaning for `hold`/`toggle` and are ignored by `side`. KEYS.md: the "Attach" row and the settings paragraph change; the orchestrator writes it back.

### Public API sketch

`src/unbound/physics/ski_field.hpp`:

```cpp
/// \brief Which kind of surface bears the ski field.
enum class SkiSurfaceKind : std::uint8_t { k_none, k_terrain, k_structure, k_region };

/// \brief The surface the ski field acts against this tick.
struct SkiSurface {
    bool found = false;
    SkiSurfaceKind kind = SkiSurfaceKind::k_none;
    Vec3<double> normal{0.0, 0.0, 1.0};  ///< outward unit normal, toward the body
    Length distance{};                   ///< capsule surface to the surface, >= 0
};

/// \brief The up direction the ski field's hemisphere, steepness and horizontal tests use for
///   `state`: world +z today.
/// \detail The single place a later dynamic up (one that follows the ridden surface) plugs in;
///   every other function here takes `up` as a parameter and never assumes +z. Pure.
[[nodiscard]] Vec3<double> skiUp(PlayerState const& state);

/// \brief The nearest surface within `k_ski_range` of the upright capsule at `feet` whose outward
///   normal is not overhanging relative to `up`.
/// \pre `up` is a unit vector; `volume` is the agent's capsule.
/// \detail Candidates:
///   - terrain: the bearing column's ground (`classifyVolumeContact` at `feet`), with distance
///     `max(0, feet.z − ground height) · ground normal.z`;
///   - structures: `queryStructureContacts` against the capsule inflated by `k_ski_range`, with
///     distance `k_ski_range − penetration` and that contact's normal;
///   - region boundaries: `boundaryPushOuts` of `bodyCylinder(feet, radius + k_ski_range,
///     height)`, with distance `k_ski_range − penetration`.
///   A candidate counts when `distance <= k_ski_range` and `dot(normal, up) >=
///   −k_ski_overhang_slack`, and distance is floored at 0. The least distance wins; ties go to
///   the greater `dot(normal, up)`, then terrain before structure before region, then the lower
///   solid index. `found` is false when nothing counts. Pure: `solids` is the same list `step()`
///   receives (`worldSolids`).
[[nodiscard]] SkiSurface skiSurface(GameMap const& map, std::span<StructurePrimitive const> solids,
                                    Vec3<Length> const& feet, Capsule const& volume,
                                    Vec3<double> const& up);

/// \brief Whether a face with outward unit normal `normal` can take a lock (the wall-run):
///   steeper than 60° relative to `up` and not overhanging, i.e.
///   `−k_ski_overhang_slack <= dot(normal, up) < k_ski_lock_max_up_cos`.
/// \pre `normal` and `up` are unit vectors. Pure.
[[nodiscard]] bool isSkiLockFace(Vec3<double> const& normal, Vec3<double> const& up);

/// \brief The normal acceleration the ski layer exerts, positive away from the surface:
///   `clamp(k_s·(k_ski_layer − distance) − k_ski_layer_damping·normal_speed,
///   −k_ski_layer_max_accel, +k_ski_layer_max_accel)` with
///   `k_s = k_ski_layer_max_accel / k_ski_layer_ramp`.
/// \detail `normal_speed` is the velocity along the outward normal (negative = approaching).
///   - At the layer and at rest it is 0.
///   - Below the layer it pushes away, above it it pulls toward the surface.
///   - It never exceeds the cap in magnitude.
///   - It is non-increasing in `distance` and in `normal_speed`. Pure.
[[nodiscard]] Acceleration skiLayerAccel(Length distance, Speed normal_speed);

/// \brief `heading` turned toward `command` within the plane perpendicular to `normal` by one
///   tick: by `clamp(k_ski_heading_gain·Δ, −k_ski_heading_max_rate, +k_ski_heading_max_rate)·tick`,
///   where Δ is the signed angle from `heading` to `command` about `normal`.
/// \pre `normal` is a unit vector; `heading` has a nonzero component in that plane.
/// \detail Both vectors are first projected onto the plane. A `command` with no in-plane component
///   leaves the projected heading unchanged. The result is a unit vector in the plane. Its angle
///   to the input heading is at most `k_ski_heading_max_rate·tick` for every input, and it never
///   overshoots the command. At exactly opposite directions (Δ = ±π) it turns toward the positive
///   rotation about `normal`. Pure.
[[nodiscard]] Vec3<double> stepSkiHeading(Vec3<double> const& heading,
                                          Vec3<double> const& command, Vec3<double> const& normal);

/// \brief The across-heading friction cap at tangential speed `speed`:
///   `k_ski_edge_base · (1 + 2·speed / k_ski_edge_speed_ref)` (g/2 at rest, 1 g at 10 m/s).
/// \pre `speed >= 0`. Pure.
[[nodiscard]] Acceleration skiEdgeCap(Speed speed);

/// \brief `velocity` after one tick of directional ski friction against the surface `normal`
///   along unit `heading`.
/// \pre `normal`, `heading`, `up` unit; `heading` perpendicular to `normal`.
/// \detail Let `lateral` = the component of the tangential velocity perpendicular to `heading`.
///   - The component along `heading` and the normal component are unchanged (zero friction along
///     the ski).
///   - `lateral` shrinks toward zero by at most `skiEdgeCap(|tangential|)·tick` in magnitude and
///     never reverses.
///   - `one_sided` (the lock): only a `lateral` with `dot(lateral, up) < 0` is reduced; a lateral
///     pointing up the face is left untouched.
///   The speed never increases. Pure.
[[nodiscard]] Vec3<Speed> applySkiEdge(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                       Vec3<double> const& heading, Vec3<double> const& up,
                                       bool one_sided);

/// \brief The unit line a lock rides on the face `normal`: today the face's horizontal tangent
///   `normalized(cross(up, normal))`, signed by the view.
/// \pre `isSkiLockFace(normal, up)`; `view_forward` horizontal unit; `heading` unit.
/// \detail Let `f` be `view_forward` projected onto the face. When `|dot(f, line)| >= 0.25` the
///   sign makes `dot(result, f) > 0`; otherwise the sign keeps `dot(result, heading) >= 0`
///   (continuity while looking at the wall). `reverse` (S held) negates the view-based choice.
///   The result is perpendicular to `normal` and to `up`. This is the one function a later
///   diagonal line (rotated up or down the face by the held keys) replaces. Pure.
[[nodiscard]] Vec3<double> skiLockLine(Vec3<double> const& normal, Vec3<double> const& up,
                                       Vec3<double> const& view_forward,
                                       Vec3<double> const& heading, bool reverse);

/// \brief What the lock's automatic jets did this tick.
struct SkiLockAssist {
    Vec3<Speed> velocity;  ///< after the assist
    Speed applied{};       ///< speed added along the face's up-line, >= 0
};

/// \brief The lock's jet assistance: removes the downward drift across `heading` on the face,
///   up to what the jets can give this tick.
/// \pre `normal`, `heading`, `up` unit, `heading` ⟂ `normal`; `thrust >= 0`; `0 <= funded <= 1`.
/// \detail Let `m` be the in-plane unit perpendicular to `heading` with `dot(m, up) >= 0`.
///   - When `dot(velocity, m) < 0`, it adds `min(−dot(velocity, m), thrust·tick·funded)` along
///     `m`.
///   - Otherwise it changes nothing, so upward momentum is never removed.
///   - `applied` is the added amount. `funded == 0` or `thrust == 0` change nothing. Pure.
[[nodiscard]] SkiLockAssist skiLockAssist(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                                          Vec3<double> const& heading, Vec3<double> const& up,
                                          Acceleration thrust, double funded);

/// \brief The outward normal of the lock face the attach arrow points at for `state`: the
///   `skiSurface` at its feet (the same solids `step()` uses) when that surface `isSkiLockFace`,
///   otherwise empty. Independent of whether ski is held or a lock is active.
/// \pre `state` has a body (`armor > 0`). Pure.
[[nodiscard]] std::optional<Vec3<double>> skiLockFaceNear(PlayerState const& state,
                                                          GameMap const& map,
                                                          std::span<StructurePrimitive const> solids);
```

`src/unbound/physics/physics_world.hpp` `step()` Doxygen: replace every ski, attach, grip, edge-hold, jet-hold, carve and refusal paragraph with the 13-step model above. State it in the Doxygen in full; the tester works from it. Specifically:
- `skiing`, `ski_normal`, `ski_heading`, `ski_axis`, `ski_locked`, `grounded` as defined in steps 3 and 12;
- the drain as in step 13;
- jump while skiing uses the ski normal and clears the lock;
- leg drive only when not `effective_skiing`;
- clamped sessions never lock.

`src/unbound/physics/state.hpp`: the field docs above.

`src/unbound/input/keymap.hpp`:

```cpp
/// \brief How an engaged attach signal turns into `attach_held`.
enum class AttachMode : std::uint8_t {
    k_hold,    ///< the engage level itself
    k_toggle,  ///< toggles on the engage level's rising edge; clears when the ego stops being attached
    k_side,    ///< the side key toward the lock face latches; see KeyMapper::map
};
```
`KeymapSettings::attach_mode` defaults to `k_side`.

`EgoContext` changes:
- `attached` = `ski_locked`;
- `facing_face_normal` = `skiLockFaceNear(...)` (empty when none);
- new `bool skiing` = `body.skiing`.

`KeyMapper::map` Doxygen gains the `k_side` rule. A latch is set on the frame a side key (`k_move_left`/`k_move_right`) rises while all of these hold:
- the ski engage level is held (`k_ski`, or `k_ski_down`);
- `ego.facing_face_normal` is set;
- that key's world direction (view yaw rotated) has `dot(dir, −n_h) >= 0.5`, with `n_h` the normalized horizontal part of the face normal.

The latch clears on any of these:
- the frame the opposite side key rises with `dot(dir, n_h) >= 0.5` (the "down" key);
- the ski engage level drops;
- `ego.attached` falls from true to false between frames;
- `reset()`.

`attach_held` is the latch. `attach_with_ski` and `attach_with_direction` are not read in `k_side`.

`src/unbound/config/game_config.hpp`: `attach_mode` default `"side"`, valid tokens `hold`, `toggle`, `side` (unknown token → default, as today's parser does for the field).

`src/unbound/render/hud_overlays_3d.hpp`:

```cpp
/// \brief Draws the arrowhead swung around the crosshair pointing at the lock face whose outward
///   normal is `face_normal` (the caller's `skiLockFaceNear`), in one style whatever the ski or
///   lock state; draws nothing when `face_normal` is empty.
void drawAttachIndicator3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                           int viewport_h, unbound::PlayerState const& state,
                           std::optional<unbound::Vec3<double>> face_normal);
```
The frame scene that carries `ego_attach_refused` today carries `ego_attach_face` (`std::optional<Vec3<double>>`) instead, filled by the app from `skiLockFaceNear(ego, map, worldSolids(map, deployables))`.

Other readers:
- `animation/body_motion_drive.hpp` `crouchDrop`: light 55 mm, medium 80 mm, heavy 85 mm. The walking predicate drops `wall_supported` (`skiing` covers it). Its Doxygen keeps the "every gun clear" promise (B, D), which a smaller drop cannot break.
- `render/ski_dish.*` reads `ski_normal` where it read `attach_normal` or the latches.
- `app/tutorial_director.cpp`'s grind phase is set by `body.ski_locked` (Doxygen at `m_wall_ridden_this_phase` updated).
- `preview/trajectory.cpp` `attach_held = body.ski_locked`.
- The attach sound loop runs while `ski_locked`.

## Acceptance criteria

Each one holds for every suit (light, medium, heavy) unless it says otherwise.

1. All the Deletions are gone (grep under `src/` and `unbound/` finds none of the listed names). `ui/attach_support` and `attach_grip` no longer exist.
2. **Hover.** Ski held, no key, at rest on flat terrain, a 30° terrain slope (released from rest), a flat structure top and a plumb structure wall while locked with enough energy: within 1 s, `skiSurface(...).distance` settles within 5 mm of `k_ski_layer` and stays there. On the slope and the wall that holds while sliding.
3. **Range and hemisphere.** The field acts only when a surface is within `k_ski_range`, only on faces with `dot(n, up) >= −k_ski_overhang_slack`, and only while `ski_held`. At a distance just above `k_ski_range` nothing changes compared with ski released. An overhang more than the slack past vertical never bears the field.
4. **Heading.**
   - Per tick, `ski_heading` turns by at most `k_ski_heading_max_rate·tick`, including when `view_yaw` jumps 180° in one tick.
   - Without a command it follows the tangential velocity direction.
   - It is serialised and round-trips.
5. **Omni.** No key, ski held on a uniform slope: the velocity turns toward the fall line, and tangential friction equals `skiOmnidirectionalAccel`.
6. **Rails.** Forward held along the velocity on flat ground at 20 m/s: the speed changes only by air drag (zero friction along the ski), and a sideways velocity of up to `skiEdgeCap·tick` is removed within one tick.
7. **Three modes.** Same entry (flat, 20 m/s, view along the velocity), each held for 1 s:
   - the velocity direction turns less with forward than with forward+side, and less with forward+side than with side;
   - the speed lost orders the same way: forward < forward+side < side.
8. **Lock gating.** A lock engages only with `!clamped`, `effective_skiing`, `attach_held` and `isSkiLockFace` (steeper than 60°). A 55° face never locks. Clamped sessions never lock.
9. **Lock holds.** On a plumb wall, locked, energy above zero, starting at rest:
   - the downward along-face speed does not grow beyond rounding;
   - energy drains while the edge cap is below g;
   - at a tangential speed where `skiEdgeCap >= g`, there is no lock drain.
   With `energy == 0` the downward speed grows.
10. **Upward kept.** Locked on a plumb wall moving up the face: neither the edge nor the assist reduces the upward component.
11. **Jump.** While `effective_skiing`, a jump adds `jumpImpulse` along `ski_normal`. On a locked wall that is away from the wall, and the lock ends that tick.
12. **No leg drive while skiing.** Leg drive is applied only when `effective_skiing` is false. Ski + direction below `k_ski_min_speed` still runs on the ground (when not locking).
13. **Mapper `k_side`.** The latch sets, holds and clears exactly per the rule. `hold` and `toggle` behave as before. The default `attach_mode` is `side`.
14. **HUD.** The arrow shows if and only if `skiLockFaceNear` is set, for ski held or not and locked or not, in one style, pointing at the face. No refused flash exists. Pictures at 1280×720 and 1920×1080 for: approaching a wall unskied, skiing beside it, and locked.
15. **Crouch.** The skiing crouch drop is half of today's per suit, and the body-motion promises still pass.
16. **Readers.** Tutorial grind, trajectory preview, ego context and attach sound read `ski_locked`/`skiing`, and the ski dish reads `ski_normal`.
17. **Wire and tests.** The snapshot format is exactly one above main at merge. `tools/run_tests.sh` (including `collision_performance_test` and `replay_test`) and `scripts/unused_deps.py --check` pass.

## Test contract

Tests must not pin seeds: `k_ski_heading_*`, `k_ski_edge_*`, `k_ski_layer_*`, `k_ski_range`, `k_ski_lock_max_up_cos`, the crouch millimetres, or the snapshot version. They use the named constants and orderings. Suit numbers come from `suit::describe`/`thrustAccel`. Map fixtures come from `map_fixtures` (flat, slope, wall; a local wall builder is fine, as `surface_impact_test.cc` does).

- `skiUp`: equals +z for any state, as the documented contract.
- `skiSurface`:
  - flat terrain at heights 0, `k_ski_layer` and just inside and outside `k_ski_range`: found or not found accordingly, normal +z;
  - a plumb structure wall beside the capsule at three gaps: horizontal normal and the distance relation;
  - a floor-wall corner with the floor nearer: terrain wins, and with the wall nearer the wall wins;
  - an overhang face (normal.z < −slack): never found;
  - a region shaft wall: found with kind `k_region`.
  - `up` = −z is not tested (the precondition holds; the function is general but only +z is used).
- `isSkiLockFace`: true for a plumb normal and a 70° face; false for 55° and 60° exactly (strict `<`), for flat, and for an overhang beyond the slack.
- `skiLayerAccel`:
  - 0 at the layer at rest;
  - positive below, negative above;
  - saturates at ±max far from the layer;
  - monotonic in distance and in normal speed;
  - damping sign (approaching gives more push away).
- `stepSkiHeading`:
  - every output is unit and in the plane;
  - the angle step is ≤ max rate·tick for small, 45°, 90° and 179° offsets;
  - no overshoot;
  - a command equal to the heading leaves it unchanged;
  - a zero in-plane command leaves it unchanged;
  - the 180° case turns positive about the normal.
- `skiEdgeCap`: equals `k_ski_edge_base` at 0, is strictly increasing, and is twice the base at `k_ski_edge_speed_ref / 2`.
- `applySkiEdge`:
  - the along-heading and normal parts are unchanged;
  - a small lateral is removed fully, and a large lateral shrinks by exactly cap·tick;
  - the speed never increases;
  - `one_sided` leaves an upward lateral untouched and reduces a downward one.
- `skiLockLine`:
  - perpendicular to the normal and to up;
  - sign follows a view along the wall, and `reverse` negates it;
  - looking straight at the wall keeps the heading's sign.
- `skiLockAssist`:
  - downward drift reduced by `min(drift, thrust·tick·funded)`;
  - upward velocity unchanged;
  - `funded` 0 or thrust 0 changes nothing;
  - `applied` equals the change.
- `skiLockFaceNear`: set beside a plumb wall within range and empty beyond it; empty on flat ground and beside a 55° face; independent of `ski_held` and `ski_locked`.
- `step()` (public state only), per suit:
  - AC2 hover;
  - AC4 rate limit under a 180° view jump;
  - AC5 omni fall-line;
  - AC6 rails;
  - AC7 orderings;
  - AC8 gating;
  - AC9 hold, drain and empty slide (light, medium and heavy: thrust > g/2 for all three, read from `thrustAccel`);
  - AC10 upward kept;
  - AC11 jump direction and lock end;
  - AC12 drive;
  - clamped hover along the slice with no lock.
- `KeyMapper` `k_side`: latch set by the toward key (left wall: left key; right wall: right key); held while ski is held; cleared by the away key, by ski release, and by a true → false `attached` transition; not set without `facing_face_normal`, or by a key with dot < 0.5. Keep the `hold`/`toggle` regression tests.
- Serialisation: the new fields round-trip; removed fields are gone (codec test).
- Body motion: `crouchDrop` is positive and strictly increasing light < medium < heavy; its millimetres are not tested (the reviewer checks the halving against the base commit). The existing promise tests (guns clear of the body while skiing) pass.
- Smoke (through `stepWorld`): a light on a test map with a ramp into a plumb wall, inputs scripted:
  1. ski down the ramp (omni);
  2. press the toward-face side key (via `KeyMapper` with `k_side`) at the wall;
  3. hold for 2 s;
  4. jump.
  Assertions:
  - `ski_locked` rises at the wall;
  - during the hold the height along the wall does not drop by more than the layer ramp while energy remains;
  - the jump leaves the wall with velocity along the wall normal and `ski_locked` false.

## Playtest steps

Settings: `./play`, local, `game_mode = roam`, map `maps/rolling_hills_1600x1600.fpsmap` (NW speed park: ramp, half-pipe, six yaw-stepped walls, pipe run), `render_mode = 3d`, free heading, HUD speed readout, 1280×720 and 1920×1080. Do every step as light and as heavy.

1. **Hover and crouch.** Ski on flat ground and on the big ramp.
   - Correct: the skier rides visibly a hand's width above the ground, crouched less than before, the dish under the feet, with no shimmer.
   - Wrong: jitter, sinking into the ground, or a float higher than ~15 cm.
2. **Downhill and crests.** Omni ski over rolling hills.
   - Correct: you follow the fall line and stay on the ground over small crests instead of popping off; big jumps still fly.
   - Over-corrected: you can never leave the ground at speed.
3. **Three modes.** At ~20 m/s on flat ground:
   - forward: on rails, a slight bump does not deflect you;
   - forward+side: a slow arc, little speed lost;
   - side: a sharp change of direction with a clear loss of speed.
   - Wrong: two of the three feel the same.
4. **Heading rate.** Flick the view 180° while holding forward. Correct: the dish and your path swing round over about 1.5 s, not instantly.
5. **Half-pipe.** Omni or forward ski through the half-pipe and the pipe run.
   - Correct: you go up and around on momentum, never stick horizontally, and take no damage on the curve.
   - Wrong: locking or sticking without pressing the side key.
6. **Wall-run.** Approach each of the six walls, ski held, and press the side key toward the wall.
   - Correct: you lock and run horizontally. Slow, the energy bar drains; fast (above ~10 m/s), it barely drains. Pressing the away key drops you off.
   - With the pool empty: you slide down the wall.
   - The arrow shows when near, and also while locked.
7. **Wall to wall.** Lock on one wall, jump. Correct: you leave perpendicular to the wall toward the opposite one. Judge whether the 1.4 s jump cooldown is too long for rhythm (a known limit, outside this plan).
8. **More than half pipe.** Locked, carry speed up the pipe's curve. Correct: you are not held back from going over the top.
9. **Mapper modes.** Set `attach_mode = hold`, then `toggle`, and confirm both still work with the attach and ski bindings as before.

## Sequencing

Starts after PLAN-unify-force-damage merges (same files). The steps run in order on one branch; each step builds and passes `tools/run_tests.sh`.

1. **Field functions.** Add `ski_field.{hpp,cpp}` to `physics:sim` with every function in the sketch and the new constants in `constants.hpp`, plus their unit tests. They are not yet called.
2. **State and wire.** Add `ski_heading`, `ski_locked` and `ski_lock_drain_millis` (renamed), rename `attach_normal` → `ski_normal` mechanically (all readers), and serialise the new fields with the format bumped by one. `wall_supported` and `attach_refused` stay for now. The build stays green with no behaviour change.
3. **`step()` rewrite.**
   - Replace the ski, attach, grip, edge, jet-hold and carve paths with the 13-step model; strip the grab from `resolve_against_face`; strip the ski path from `classifyFaceSupport`/`classifyStructureSupport`.
   - Delete the dead functions and constants (Deletions) and their tests.
   - Write the `step()` Doxygen.
   - Update `ego_context`, tutorial, preview and sound to `ski_locked`/`skiing`.
4. **Remove `wall_supported` and the refused cue** through every layer (events, client, session, renderer API, HUD flash); delete `ui:attach_support`.
5. **HUD arrow.** `skiLockFaceNear` in the app, frame scene `ego_attach_face`, the new `drawAttachIndicator3d` signature; delete `nearestFacingNormal`.
6. **Mapper.** `AttachMode::k_side`, `EgoContext` fields, config token and default, tests.
7. **Animation.** Halve `crouchDrop`; the ski dish reads `ski_normal`.
8. **Smoke test.** Run `unused_deps --check`.

Steps 6 and 7 touch disjoint files from each other and may run in parallel after step 5.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (backlog draft, developer decisions 2026-10-01, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md: `physics:sim` gains a file; `app` already depends on `physics:sim`; render loses a map query.
- [x] Simulation invariants hold: pure `step()`, no clock or RNG, double maths rounded to mm, mm/s and the quantized normal and heading.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
