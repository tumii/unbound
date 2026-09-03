# PLAN-jetpack-blast: jet ground effect (sim) and modelled thrusters with flames and backfire (3D)

Status: in-progress (Phase A coder live since 2026-09-03 from main `02b1f6b`, alongside PLAN-housekeep-config-files; Phase B after PLAN-weapon-models has merged — it needs the `scene_viewer` and the rotated-instance path)
Backlog source: docs/backlog/improve-jetpack.md
Concept sources: `csvs/unbound - movement.csv` rows "jet — use jet (costs energy!)", "direction + jet — apply force vector in that direction", "direction + 2x jet — dash in that direction (short burst, less energy-efficient but more punch)", "only jet — apply force that cancels gravity (used to hover)", "remark — jets are powerful but not overly economic, meaning you have to use terrain for good speeds/heights"; `csvs/unbound - numbers - armors.csv` row "#thrusters, 2, 4, 8"; `csvs/unbound - armors - public summary.csv` rows "general — build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere", "style — thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail."; ISSUES "Jetpack ground-effect boost" (user 2026-09-03), "Thruster plume v2 + smoke trail" (user 2026-07-19)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

**Phase A (sim):** lift-off is the weakest moment of jetting; a ground effect fixes it: when the exhaust hits ground or a structure within 3 m, the jet acceleration is scaled by `1 + (1 − d/3 m)²` — doubled at contact, unchanged at 3 m — without touching the energy cost. Pure, deterministic, fixed step of `stepWorld`. **Phase B (3D presentation):** the sphere-chain plume is replaced by modelled thrusters (spheres with a glowing cut outlet that turn toward the thrust), cone flames per thruster in the jetpack colour, a brighter flash on dashes, and a translucent backfire sphere where the exhaust hits — the visual counterpart of the same clearance query, so what the player sees is what the sim did.

## Scope

- In (A): `world/structure_contains.hpp` (point-in-primitive); `world/jet_clearance.hpp` (`clearanceAlong`, the marching cast); `physics/jet_ground_effect.hpp` (`jetGroundEffectGain`, constants `k_jet_ground_effect_range_mm = 3000`, `k_jet_clearance_step_mm = 250`, `k_jet_clearance_probe_mm = 20`); the gain applied in `step()`'s thrust-vectoring branch only; `PlayerState::dash_flash_ticks` (set on a dash, decays; on the wire) so Phase B and any client can draw the dash; `PlayerDebugInfo::jet_clearance_mm` for the debug overlay.
- In (B): `render/thruster_layout.hpp` (per-suit thruster positions, flame counts, side axes — data leaf); `EntityRenderer::addOrientedCone` on the rotated-instance path PLAN-weapon-models adds; `render/entity_effects.hpp` `addThrusters` replacing `addThrusterPlume` (thruster spheres + glowing outlets always; flames while jetting; dash brightness; backfire spheres); constants in `entity_visual_tuning.hpp`; `scene_viewer` scripts under `tools/scene_viewer/scenes/` that capture the six reference shots listed in Playtest.
- Out (non-goals and follow-ups):
  - Pushing OTHER players with the exhaust (the draft's note): follow-up for ISSUES — "jet blast knockback on others, double range since it is the thruster directly, reuses `clearanceAlong` + `jetGroundEffectGain`". Developer decision 2026-09-03.
  - The 2D backend (ISSUES "2D ego trail → thruster effect" stays as is).
  - The smoke trail / hovering particles of ISSUES "Thruster plume v2 + smoke trail" (the plume replacement half of that entry closes with Phase B).
  - Gain on hover (only-jet, no direction) and on the attached-face jet branches: hover cancels gravity exactly; doubling it near ground would launch a hovering player. Only the free thrust-vectoring branch gets the gain.
  - Gain on the dash impulse.
  - A real boolean cut on the thruster sphere: the "cut" is faked with an inset glow sphere (Design).

## Current state

- `physics/physics_world.cpp` `step(prev, input, map, ...)` ~624–666: `jetting = input.jet_held && prev.energy > 0`; branches `jet_hold` (attached, velocity-space pull), hover (`!movement_key_held && dir_z == 0`: cancel gravity), attached (`surface_dir * suit.thrustAccel()`), else thrust vectoring `dir = normalized({walk_direction.x, walk_direction.y, dir_z}); thrust_accel = dir * suit.thrustAccel()`. Dash ~586: impulse `suit.dashImpulse()` on `input.dash_pressed`, costs `dashEnergyCost()`. Energy drain ~1135. `out.debug.thrust_accel` ~1317. `grounded` is known before the branch (`resting_on_ground` ~605).
- `physics/suit.hpp`: `SuitEntity<Derived>::collisionVolume()` = `Capsule{radiusMm(), heightMm() − 2·radiusMm()}`; `thrustAccel()` = `thrusterCount · 975 N / mass`; `thrusterCount()` 2/4/8; `dashImpulse()` 4500 mm/s. `physics/volume.hpp` `Capsule{radius_mm, segment_length_mm}`.
- `physics/state.hpp`: `PlayerDebugInfo` (not serialized; `sync/serialization.cpp` ~307 "PlayerState::debug intentionally omitted"); `PlayerState{position (feet), velocity, jetting, grounded, energy, suit_type, ...}`; `PlayerInputState{jet_held, thrust_z, dash_pressed, ...}`.
- `world/volume_sample.hpp` `solidIntervals(map, x_mm, y_mm)` → sorted disjoint `SolidInterval{optional lower, optional upper}` (terrain + solid regions, minus carved); `world/structure_primitive.hpp` `StructurePrimitive` (box / wedge / pipe, `StructureKind`, `ArcEdge`) — no point-containment test today; `physics/surface_contact.cpp` has the capsule-vs-primitive math a point test is the degenerate case of. `GameMap::structures`.
- `render/entity_effects.hpp` (`render:entity_effects`, deps physics, camera3d, entity_renderer, entity_visual_tuning, suit_render): `addSkiingGlow`, `addThrusterPlume(entity_renderer, state, effect_color)` (6 fading spheres opposite `state.debug.thrust_accel`, length 1500 mm, origin at `k_thruster_plume_origin_height_fraction` of feet-to-centre), `addMeleeWedge`. Called from `renderer3d_impl.cpp` ~477/489 for remote agents and the ego. `entity_visual_tuning.hpp` holds the plume constants.
- `render/entity_renderer.hpp`: `addCapsule`, `addTranslucentCapsule`, `addSphere`, `addTranslucentSphere`, `addGhostShell` — uniform-scale instances; PLAN-weapon-models Phase B adds `addOrientedBox` (a rotated-instance path). `render/primitives.hpp` `buildUvSphere`, `buildCapsule` (`MeshData`). `render/suit_render.hpp` `capsuleDimsForSuit`, `capsuleCenterUpMm(suit)`.
- `tools/scene_viewer` (PLAN-weapon-models Phase A): scripted scene → PNGs; actions include `jet:<ms>`, `move:<dir>:<ms>`, `look:`; cameras front/side/back/top/first/third.
- `scripts/dependency_rules.txt`: `physics -> world`, `render:entity_effects -> physics`, `render:backend_3d -> world` exist; `render:entity_effects -> world` does NOT and is added by this plan (Design).

## Design

### Phase A — the ground effect

Dependency direction: `world` (new leaves, world-only deps) ← `physics:types` (`jet_ground_effect.hpp`, pure math + constants) ← `physics:sim` (`step()` calls `clearanceAlong` + the gain). Rules file: no new package edge for A (`physics -> world` exists).

**Clearance query** (`world/jet_clearance.hpp/.cpp`, target `//src/unbound/world:jet_clearance`, deps `:world` data + `volume_sample` + `structure_contains`): marches sample points from a start point along a unit direction and reports the distance of the first solid sample. Solid = the point's z lies inside a `solidIntervals` interval at its (x, y) (inclusive bounds; `lower == nullopt` means solid below, `upper == nullopt` solid above) OR inside any `StructurePrimitive` (`structureContainsPoint`). Doubles in, doubles out — the sim already computes accelerations in doubles; determinism holds because every operation is IEEE multiply/add/compare on the same inputs (no transcendental calls; `normalized` is already used in this branch).

**Cast geometry in `step()`** (thrust-vectoring branch only): `thrust_dir = dir` (unit), `cast_dir = −dir`. Capsule `c = feet + (r + L/2)·ẑ` with `r = radiusMm`, `L = segment_length_mm`. Surface offset along the cast: `off = r + (L/2)·|cast_dir.z|`. Start point `p0 = c + cast_dir·off`. Samples: `p_0 = p0 + cast_dir·k_jet_clearance_probe_mm` (20 mm — inside the ground when the feet rest on it, larger than the contact epsilon in `physics/constants.hpp`; check `k_ground_epsilon_mm` there and pick the larger if it exceeds 20), then `p_k = p0 + cast_dir·(k·k_jet_clearance_step_mm)` for k = 1..12 (12 × 250 mm = 3000 mm). `d = k·step` of the first solid sample (`d = 0` for `p_0`); no solid sample → no effect. `gain = jetGroundEffectGain(d)`; `thrust_accel = dir · suit.thrustAccel() · gain`. Energy drain unchanged. `out.debug.jet_clearance_mm = d` (or −1 when nothing was hit / not in that branch).

**Dash flash state**: `PlayerState::dash_flash_ticks` (`std::uint8_t`), set to `k_dash_flash_ticks = 15` (150 ms at 100 Hz; engineering seed) on the tick a dash impulse is applied, decremented by 1 per tick to 0 otherwise. Serialized in `sync/serialization.cpp` after the existing `jetting`/`grounded` byte(s) (dev format, no version bump, no back-compat). `replay_test` and `serialization` round-trip tests cover it.

**Numbers** (all in `physics/jet_ground_effect.hpp`, "loose seeds, hand-tuned by playtest", developer's numbers from the draft): `k_jet_ground_effect_range_mm = 3000.0` (draft: "configurable height (we start with 3m)"), gain at contact = 2 (draft: "at 0 meter ... the force shall be doubled"), quadratic (draft). `k_jet_clearance_step_mm = 250.0` and `k_jet_clearance_probe_mm = 20.0` are engineering choices (12 column queries per jetting player per tick; region/structure counts are tiny per MAP).

### Phase B — thrusters, flames, backfire

Everything is per-frame instantaneous geometry from `PlayerState` + `effect_color`, like today's effects. New edge `render:entity_effects -> world` (for `clearanceAlong` and `GameMap`) is added to `scripts/dependency_rules.txt`; `addThrusters` receives `GameMap const&` (the backend already holds the map for terrain).

**Frames.** Ego frame: x̂ = right, ŷ = forward (view yaw), ẑ = up; world thrust direction `t = normalized(state.debug.thrust_accel)` when `|thrust_accel| ≥ k_thruster_plume_min_thrust_mm_per_s2`, else `ẑ` (same fallback as today). Exhaust direction `e = −t`. Yaw from the agent's view (what `addThrusterPlume`'s caller has today; the ego uses the local view yaw, remote agents the replicated `view_yaw`).

**Thruster layout** (`render/thruster_layout.hpp`, data leaf, deps `physics:types` for `SuitType`; positions in fractions of the suit's capsule `r` = radius, `h` = half segment length, relative to the capsule centre in the ego frame; `flames` per the draft; "2 flames = 1 CSV thruster": light 1+2·½ = 2, medium 2+2·½+2·½ = 4, heavy 2+2·1+2·2 = 8 — matches "#thrusters 2/4/8"):

| Suit | Thruster | Offset (x, y, z) | Sphere radius | Flames | Side axis (off when `dot(axis, t) > 0`) |
|---|---|---|---|---|---|
| light | back | (0, −0.8r, −0.2h) | 0.40r | 2 | none (always fires) |
| light | shoulder L/R | (∓0.95r, −0.3r, +0.85h) | 0.22r | 1 | ∓x̂ |
| medium | back | (0, −0.8r, −0.2h) | 0.45r | 4 | none |
| medium | shoulder L/R | (∓0.95r, −0.3r, +0.85h) | 0.22r | 1 | ∓x̂ |
| medium | boot L/R | (∓0.5r, 0, −h − 0.6r) | 0.22r | 1 | −ẑ |
| heavy | back | (0, −0.8r, −0.2h) | 0.50r | 4 | none |
| heavy | shoulder L/R | (∓0.95r, −0.3r, +0.85h) | 0.26r | 2 | ∓x̂ |
| heavy | boot L/R | (∓0.5r, 0, −h − 0.6r) | 0.28r | 4 | −ẑ |

The rule encodes the draft: "lhs shoulder thrusters do not fire on a move to the left ... always the thrusters in the direction of travel are off, the others turn and fire. the big backpack one always turns and always fires." Boots are off when thrusting down.

**Thruster body**: opaque sphere in the suit's body colour (`suit_render`'s capsule colour, darkened 30 %) at the offset. **Outlet ("cut")**: a second sphere of radius `0.7 · R_thruster` centred at `offset + e · 0.55 · R_thruster`, in the effect colour — its visible part is the spherical cap that pokes out of the body sphere, i.e. exactly the cut surface; it faces `e` and therefore turns with the thrust. Always drawn: alpha `k_thruster_outlet_idle_alpha = 0.35` when not firing, opaque and lightened 40 % toward white when firing (csv "slightly glowing when inactive, brightly when active").

**Flames**: while `state.jetting` and the thruster fires: `flames` cones per thruster, apex at `outlet_centre + e · k_thruster_flame_length_mm` (3000, draft), base of radius `k_thruster_flame_base_radius_mm = 70` centred at `outlet_centre + e · 0.9·R_thruster`; with n > 1 flames the bases sit on a ring of radius `0.45·R_thruster` in the plane ⟂ e (angles 360°/n·i, first at the ring's +x̂-most point). Translucent effect colour, `k_thruster_flame_alpha = 0.55`. **Dash**: while `state.dash_flash_ticks > 0`, alpha 1.0 and colour lerped 60 % toward white, base radius ×1.5 (draft: "very brightly ... clearly distinguishable").

**Backfire**: per firing thruster, `clearanceAlong(map, outlet_centre, e, 3000, 250, 20)`; on a hit at distance d: translucent sphere at `outlet_centre + e·d`, radius `k_thruster_backfire_max_radius_mm · (1 − d/3000)²` (max 3000 — draft: "3m radius on zero distance, 0 radius on 3m distance, quadratic scaling"), alpha `k_thruster_backfire_alpha = 0.18`, effect colour. Not drawn when no hit or radius < 50 mm.

**`addOrientedCone(apex, base_center, base_radius, color)`** on `EntityRenderer`: a unit cone mesh (`primitives.hpp` `buildCone(1.0, 1.0, segments)`, apex at +z, base at z = 0) drawn through the rotated-instance path `addOrientedBox` uses; normals are re-normalized in the shader if that path scales non-uniformly (check `entity_vert` after PLAN-weapon-models; if it does not, add a non-uniform-safe normal transform there — the known "uniform-scale only" leftover).

`addThrusterPlume` and its six `k_thruster_plume_*` constants are deleted; the backends call `addThrusters(entity_renderer, map, state, view_yaw, effect_color)` in their place.

### Public API sketch

```cpp
// world/structure_contains.hpp  (target //src/unbound/world:structure_contains)
/// \brief Whether `point_mm` lies inside `structure` (surface inclusive).
/// \pre None.
/// \detail Box: inside its oriented extents. Wedge: inside the box AND on the solid side of the
///   slanted face. Pipe: between inner and outer radius, within the axial length, and within the
///   arc span (ArcEdge honoured). Pure.
[[nodiscard]] bool structureContainsPoint(StructurePrimitive const& structure, Vec3<double> const& point_mm);

// world/jet_clearance.hpp  (target //src/unbound/world:jet_clearance)
struct ClearanceHit { bool hit = false; double distance_mm = 0.0; };
/// \brief Distance from `start_mm` along unit `direction` to the first solid map sample.
/// \pre `direction` is a unit vector; `range_mm > 0`; `step_mm > 0`; `probe_mm >= 0`.
/// \detail Samples p_0 = start + direction*probe_mm, then p_k = start + direction*k*step_mm for
///   k = 1..floor(range_mm/step_mm). A sample is solid iff its z lies within (inclusive) a
///   solidIntervals interval at its (x, y) -- a nullopt bound is unbounded -- or
///   structureContainsPoint holds for any map structure. Returns the first solid sample's k*step
///   (0 for p_0); `hit == false` when none is solid. A start point outside the map's bounds
///   samples an empty column (never solid). Pure -- a function of (map, start, direction) only.
[[nodiscard]] ClearanceHit clearanceAlong(GameMap const& map, Vec3<double> const& start_mm,
                                          Vec3<double> const& direction, double range_mm,
                                          double step_mm, double probe_mm);

// physics/jet_ground_effect.hpp  (physics:types)
inline constexpr double k_jet_ground_effect_range_mm = 3000.0;
inline constexpr double k_jet_clearance_step_mm = 250.0;
inline constexpr double k_jet_clearance_probe_mm = 20.0;
inline constexpr std::uint8_t k_dash_flash_ticks = 15;
/// \brief Thrust multiplier for exhaust hitting a surface `distance_mm` away:
///   1 + (1 - d/range)^2 for 0 <= d < range, exactly 1 for d >= range.
/// \pre `distance_mm >= 0`.
/// \detail 2 at d = 0, strictly decreasing on [0, range), continuous at range. Pure, constexpr.
[[nodiscard]] constexpr double jetGroundEffectGain(double distance_mm);

// physics/state.hpp
struct PlayerDebugInfo { /* ... */ double jet_clearance_mm = -1.0; };  // -1 = no cast / no hit
struct PlayerState { /* ... */
    /// Ticks left of the dash flash (k_dash_flash_ticks on the dash tick, then -1 per tick to 0).
    /// Presentation reads it; the sim never branches on it. On the wire.
    std::uint8_t dash_flash_ticks = 0;
};

// render/thruster_layout.hpp  (render:thruster_layout, deps physics:types, core)
enum class ThrusterSide : std::uint8_t { k_none, k_left, k_right, k_down };
struct ThrusterSpec { Vec3<double> offset_fraction; double radius_fraction; int flames; ThrusterSide side; };
/// \brief The thrusters of a suit, in the table order of the plan (back first). Sizes are fractions
///   of the suit's capsule radius (x, y, sphere radius) and half segment length (z).
[[nodiscard]] std::span<ThrusterSpec const> thrusterLayout(SuitType suit);
/// \brief Whether a thruster with `side` fires for world thrust direction `t` in the ego frame
///   (`right`, `forward` unit vectors): k_none always; k_left off iff dot(-right, t) > 0;
///   k_right off iff dot(right, t) > 0; k_down off iff t.z < 0.
[[nodiscard]] bool thrusterFires(ThrusterSide side, Vec3<double> const& t, Vec3<double> const& right);

// render/entity_renderer.hpp
/// \brief A cone with its apex at `apex_mm` and a circular base of `base_radius_mm` centred at
///   `base_center_mm`, drawn opaque (`addOrientedCone`) or in the translucent pass
///   (`addTranslucentOrientedCone`).
/// \pre `apex_mm != base_center_mm`; `base_radius_mm > 0`.
void addOrientedCone(Vec3 const& apex_mm, Vec3 const& base_center_mm, double base_radius_mm, SDL_FColor const& color);
void addTranslucentOrientedCone(Vec3 const& apex_mm, Vec3 const& base_center_mm, double base_radius_mm, SDL_FColor const& color);

// render/entity_effects.hpp
/// \brief Thruster bodies and glowing outlets (always), flames while `state.jetting` for every
///   thruster `thrusterFires` allows, the dash flash while `state.dash_flash_ticks > 0`, and the
///   backfire sphere per firing thruster from `clearanceAlong` along the exhaust.
/// \pre `view_yaw` is the agent's heading in the sim's yaw convention.
void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, GameMap const& map,
                  unbound::PlayerState const& state, double view_yaw_rad, SDL_FColor effect_color);
```

## Acceptance criteria

- A: `jetGroundEffectGain(0) == 2`, `== 1` at and beyond 3000, monotone between; the thrust-vectoring branch multiplies `suit.thrustAccel()` by it; hover, attached and jet-hold branches and the energy drain are byte-identical to before.
- A: `clearanceAlong` hits terrain, solid regions, and all three structure kinds; a carved region reads as air.
- A: standing on flat terrain and jetting straight up gives `debug.jet_clearance_mm == 0` and twice the pre-plan thrust on the first tick; hovering 5 m up gives gain 1.
- A: a full replay (`replay_test`) with a jetting agent is deterministic; terrain skiing without jetting is byte-unchanged (existing skiing fixtures pass untouched).
- A: `dash_flash_ticks` is 15 on the dash tick, decays to 0, round-trips through `serialization`.
- B: `addThrusterPlume` and `k_thruster_plume_*` are gone; every suit draws its table's thruster count; outlets face the exhaust; the off-rule holds for left/right/down thrust; flames are 3 m cones; a dash frame is visibly brighter; a backfire sphere appears within 3 m of a surface and none beyond.
- B: `scripts/dependency-graph.sh --check` passes with the one added rule `render:entity_effects -> world`.
- B: six `scene_viewer` scripts checked in and the PNGs reviewed by the coder (attached to the hand-over).

## Test contract

- `jetGroundEffectGain`: d = 0 → 2.0 exactly; d = 1500 → 1.25; d = 2999.9 → > 1 and < 1.0000001; d = 3000 → 1.0 exactly; d = 10⁶ → 1.0; monotone non-increasing over 0..3000 in 100 mm steps. Precondition (negative d) is undefined — not tested.
- `structureContainsPoint`: per kind — centre inside, a point just outside each face outside, a surface point inside (inclusive); wedge: the cut-away corner outside; pipe: the bore (r < inner) outside, the wall inside, beyond the arc span outside, beyond the axial length outside.
- `clearanceAlong` (`testing/map_fixtures.hpp` maps): flat terrain at z = 0, start 1000 above, direction −ẑ, step 250 → hit at 1000 (k = 4); start 20 mm above the ground → hit at 0 (probe sample); direction +ẑ from 1000 above → no hit; horizontal direction toward a box structure 600 mm away → hit at 750 (first sample past the wall); a solid region and a carved region (the carved column reads no hit); range 3000 with a floor at 3200 → no hit; `probe_mm = 0`, start exactly on the terrain surface → hit at 0 (inclusive bound). Precondition violations (zero direction, non-positive step/range) are undefined — not tested.
- `step()` (`physics_world_test`/a new `jet_ground_effect_test`): grounded on flat terrain, `jet_held` + `thrust_z = +1`, no move keys → `thrust_accel` = 2 × pre-plan magnitude, `debug.jet_clearance_mm == 0`; the same at feet height 1500 → gain 1.25 within 1 %; at 5000 → exactly `suit.thrustAccel()`; hover (jet only, no keys) at 100 mm height → thrust equals gravity cancellation exactly (no gain); `energy` after one tick equals the pre-plan value in both cases; no jet → `jet_clearance_mm == -1`.
- `dash_flash_ticks`: dash tick → 15; 15 ticks later → 0; a second dash resets to 15; serialization round trip preserves it; `replay_test` signature unchanged for the non-jetting fixtures.
- `thrusterLayout`: counts 3/5/5 for light/medium/heavy; sum over thrusters of `flames` == 2 × `thrusterCount()` of the suit (4/8/16 flames for 2/4/8 CSV thrusters); the first entry is the back (`k_none`).
- `thrusterFires`: `k_none` always true; `k_left` false for t = −right, true for t = +right, true for t = ẑ; `k_right` mirrored; `k_down` false for t.z < 0, true for t.z ≥ 0.
- `addThrusters`/`addOrientedCone`: not unit-tested (GPU); covered by the scene_viewer shots and the playtest.
- Smoke: `stepWorld` on a flat map with one agent, `jet_held` + `thrust_z=+1` from rest for 50 ticks, versus the same with the gain forced to 1 by starting 4 m up: the grounded run reaches a higher z at tick 50 (and the same energy).
- Must not test: the constants' values themselves beyond the contract points above, the exact position/radius fractions of the layout table, colours, alphas.

## Playtest steps

1. Flat ground, light suit, stand still, hold jet (Mouse Right) + Up: lift-off is markedly snappier than before for the first ~2 m, then normal. Correct: a clear "kick" that fades by 3 m. Wrong: no difference. Over-corrected: you pop up like a spring or the gain persists above 3 m.
2. Hover (jet only, no direction) 0.5 m above ground: you hover, no upward drift beyond today's feel.
3. Ski down a slope without jetting: identical to before (no gain applies).
4. Heavy suit, 3D third person: three shots via `scene_viewer` scripts A–F (checked in): A idle (dim outlets, no flames); B jet up (back + boots firing, shoulders idle); C jet left (left shoulder off, right shoulder + back firing, outlets turned to blow right); D jet down (boots off, shoulders + back firing); E dash forward (flames brighter and fatter); F jet up at 1 m above ground (backfire sphere ~1.3 m radius at the feet). Correct is what the table says; wrong is any thruster firing on its "travel" side.
5. Energy: a full-pool jet from the ground lasts exactly as long as before (the gain must not cost energy).

## Sequencing

1. A: `world/structure_contains` (+ test), `world/jet_clearance` (+ test), BUILD targets. Green tree.
2. A: `physics/jet_ground_effect.hpp` (+ test); `PlayerDebugInfo::jet_clearance_mm`; `PlayerState::dash_flash_ticks` + serialization + tests.
3. A: `step()` changes + tests; replay fixtures. Hand-over: ISSUES "Jetpack ground-effect boost" closes; add the "blast knockback on others" follow-up.
4. B (after PLAN-weapon-models merges): `render/thruster_layout` (+ test); `primitives.hpp` `buildCone`; `EntityRenderer::addOrientedCone` on the rotated-instance path.
5. B: `addThrusters`, delete `addThrusterPlume` + its constants, backend call sites, dependency rule line, `scene_viewer` scripts + PNG review. Hand-over: ISSUES "Thruster plume v2" trims to the smoke-trail half.

Parallel with: PLAN-housekeep-config-files (disjoint). A is not parallel with anything else editing `physics_world.cpp`; B is not parallel with PLAN-weapon-models (shares `entity_renderer`).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (draft numbers, CSV thruster counts, or a stated engineering seed).
- [x] No new dependency edge violates MAP.md (`render:entity_effects -> world` is a render→world edge, allowed direction; added to the rules file explicitly); no include cycle (`world` gains no upward include).
- [x] Simulation invariants hold: `stepWorld` stays pure (map-only query, no I/O/RNG), state stays fixed point (`dash_flash_ticks` is an integer; the gain is a double multiplier on an acceleration the sim already computes in doubles), affine time untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
