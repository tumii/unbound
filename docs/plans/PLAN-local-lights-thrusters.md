# PLAN-local-lights-thrusters: firing thrusters light terrain and structures

Status: ready
Pair: low
Backlog source: none (developer request in the planning session; piece VF-32 of docs/plans/PLAN-RUNWAY-visual-fidelity.md)
Concept sources: none (render-only; no guidance row describes lighting)
Requires: `PLAN-local-lights-world` merged (`render/local_lights.hpp`, `Renderer3d::m_local_lights`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A suit that jets lights the ground and the walls near it in its effect colour, so a jetting player reads as a light source, in particular at dusk, in tunnels and when skimming a slope.
Second of four local-light plans; it adds one emitter to the list the world plan built.

## Scope

- In:
  - One light per agent whose thrusters fire this frame, whatever the number of firing pods (developer: "one for all thrusters okay for now").
  - The light exists for every agent with a firing pod: drawn, culled by the view frustum, inside the follow camera, and the ego in first person whose thrusters are not drawn.
  - Brighter while the dash flash is on.
- Out (non-goals and follow-ups):
  - One light per pod or per flame; a light that follows the flame's length or the backfire sphere.
  - The light on the suit itself and on other suits: `PLAN-local-lights-entities`.
  - The graphics key: `PLAN-local-lights-key`.
  - Jet trails as lights; the ski dish; any change to how thrusters are drawn or posed.

## Current state

Read at `c0b00d9`.

- `render/entity_effects.hpp`: `ThrusterPodPoses {torso, pods[k_max_thrusters], count}`; `ThrusterPodPose::center_mm` (world mm, `Vec3<double>`), `axis`, `firing`. `addThrusters` returns the poses it drew from; `drawnThrusterPodPoses` gives the same poses without drawing. A pod's flame is drawn exactly when `pods[i].firing`.
- `suitThrusters` (`unbound/modelling/suit/suit_geometry.hpp`): light 4, medium 8, heavy 16 pods; `k_max_thrusters` is 16 (`unbound/modelling/suit/thruster_placement.hpp`). Pods ride the chest and shin bones, so their centres are above the ground the suit stands on.
- Flame: a cone of `k_thruster_flame_length_mm` (3 m, `render/entity_visual_tuning.hpp`) from the outlet along `axis`, in the agent's effect colour; while `dashFlashActive(presentation, now)` (`unbound/kinematics/jet_ground_effect.hpp`) it is opaque and whitened (`entity_effects.cpp` `addThrusters`).
- `renderer3d_impl.cpp`, inside `drawWorld`'s `if (playing)`, phase `render.agents`: two private members see every agent's firing pods once per frame.
  - `observeJetTrail(agent_id, effect, poses)`: called with the return value of `addThrusters` at the three places thrusters are drawn (remote agent; ego in third person; ego in first person with body effects).
  - `observeUndrawnJetTrail(state, presentation, aim, motion, effect, pose_ns)`: called for an agent inside the follow camera, an agent outside the view frustum and the first-person ego without body effects; it returns early unless `thrusterDemand(...).lit`, else calls `observeJetTrail` with `drawnThrusterPodPoses(...)`.
  - `frame_tick = tickFromNanos(s.pose_ns)` is a local of `drawWorld` and the `now` every `addThrusters` call passes.
- After `PLAN-local-lights-world`: `m_local_lights` is cleared at the start of `drawWorld`, filled by `drawProjectiles` and `drawExplosions` (which run after the agents phase) and packed by `packLocalLights` afterwards; `local_lights.hpp` holds `LocalLight`, `lightHue`, `explosionLight`, `projectileLight`.
- `backend_3d` (`render/BUILD.bazel`) already includes `entity_visual_tuning.hpp`; whether it lists `//unbound/kinematics:jet_ground_effect` is for the coder to check (step 2).

## Design

Render thread only, namespace `unbound::render`. No sim, wire, config or shader change.

### Rule

Per agent and frame, with `F` the pods that fire:

- no light when `F` is empty;
- position: the mean of `center_mm` over `F`. The pod centres, not the flames' middles: a flame's middle is 1.5 m along the exhaust, which for a suit near the ground lies under the surface, and a light under the surface leaves a dark spot straight above it;
- radius `k_thruster_light_radius_mm`;
- colour: `lightHue(effect rgb) * k_thruster_light_intensity * sqrt(min(|F|, k_thruster_light_full_flames) / k_thruster_light_full_flames)`, times `k_thruster_light_dash_gain` while the dash flash is on. So a light suit with all 4 pods firing gives half of a heavy with all 16, a medium 0.71 of it.

### Files

- `render/local_lights.hpp`, `local_lights.cpp`: `thrusterLight` and its four constants. No new dependency (the function takes points, not poses).
- `render/renderer3d_impl.cpp`:
  - rename `observeJetTrail` to `observeThrusters` and add a last parameter `bool dash`; after the jet-trail feed it collects `center_mm` of every firing pod (converted to `Vec3d`) and appends `thrusterLight(centres, {effect.r, effect.g, effect.b}, dash)` to `m_local_lights` when it has a value. Its Doxygen says both.
  - rename `observeUndrawnJetTrail` to `observeUndrawnThrusters` and add a last parameter `TickPoint now`; it passes `dashFlashActive(presentation, now)` on. Its early return stays.
  - the three drawn call sites pass `dashFlashActive(<that agent's presentation>, frame_tick)`; the three undrawn call sites pass `frame_tick`.
- `render/BUILD.bazel`: `backend_3d` gains `//unbound/kinematics:jet_ground_effect` only if it is not listed (render already depends on kinematics; no new package edge).
- New `tools/scene_viewer/scenes/local_lights_b_thrusters.sh`.

### Numbers

In `local_lights.hpp`; engineering choices, tuned in playtest.

| Constant | Value | Source |
|---|---|---|
| `k_thruster_light_radius_mm` | 6000.0 | twice the 3 m flame; a suit more than 6 m up lights no ground |
| `k_thruster_light_intensity` | 1.2 | between a round (0.8) and a fresh blast (2.0) |
| `k_thruster_light_full_flames` | 16 | the heavy's pod count; a constant of this header, not `k_max_thrusters` (the leaf stays free of modelling) |
| `k_thruster_light_dash_gain` | 2.0 | engineering |

### Public API sketch

`local_lights.hpp`:

```cpp
/// \brief The one light of an agent's firing thrusters: `firing_mm` are the centres (world mm) of
///   the pods that fire this frame, `rgb` the agent's effect colour, `dash` whether its dash flash
///   is on.
/// \detail nullopt when `firing_mm` is empty, when any coordinate is not finite and when
///   `lightHue(rgb)` is nullopt. Otherwise position the arithmetic mean of `firing_mm`, radius
///   `k_thruster_light_radius_mm`, colour `lightHue(rgb) * k_thruster_light_intensity * sqrt(n /
///   k_thruster_light_full_flames) * g` with `n = min(firing_mm.size(),
///   k_thruster_light_full_flames)` and `g = k_thruster_light_dash_gain` when `dash`, else 1. So
///   the colour is strictly brighter with each further pod up to `k_thruster_light_full_flames`
///   and the same beyond, `dash` scales it by the gain and changes nothing else, and neither the
///   order of `firing_mm` nor the scale of `rgb` changes the result. Pure.
[[nodiscard]] std::optional<LocalLight> thrusterLight(std::span<Vec3d const> firing_mm,
                                                      std::array<float, 3> const& rgb, bool dash);
```

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:local_lights` | `backend_3d` and its test only (new leaf of the world plan) | one function |
| `//src/unbound/render:backend_3d` | 12 | `renderer3d_impl.cpp` |

Size: 3 source files, perhaps `BUILD.bazel`, one scene script; one module; about 30 coder turns.

### Derived data

- Scene pictures with a jetting suit near ground or a structure change (a pool of light); no test pins their pixels. In scope as the art baseline.
- No shader, `.spv`, hold table, layout, baked map, kernel hash, snapshot version or replay format is touched.

## Acceptance criteria

- `thrusterLight` is declared in `local_lights.hpp` with the Doxygen above and its four constants.
- `renderer3d_impl.cpp` has no `observeJetTrail` or `observeUndrawnJetTrail` left; `observeThrusters` is the only caller of `thrusterLight` and is reached once per agent and frame through the six call sites that fed the jet trails before.
- For each suit (light, medium, heavy), for a drawn agent, a frustum-culled agent, an agent inside the follow camera and the first-person ego without body effects: a frame in which at least one pod fires appends exactly one thruster light, and a frame in which none fires appends none.
- The jet-trail feed is unchanged: `observeJetPods` receives the same samples as before.
- `addThrusters`, `drawnThrusterPodPoses` and every shader are unchanged.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `local_light.hpp` and `local_lights.hpp` only.

- `thrusterLight`:
  - empty span (nullopt); one point (position that point); several points (position their mean); the same points in another order (same light).
  - a NaN or infinite coordinate (nullopt); black `rgb` and a non-finite channel (nullopt).
  - `rgb` scaled by a positive factor: same light.
  - counts 1, 2, `k_thruster_light_full_flames - 1`, `k_thruster_light_full_flames`: strictly brighter each; `k_thruster_light_full_flames + 1`: equal to the full count.
  - the relation between two counts `a < b <= full`: peak ratio `sqrt(a / b)`.
  - `dash` true against false: every channel times `k_thruster_light_dash_gain`, same position and radius.
  - radius equals `k_thruster_light_radius_mm` for every valid input; the colour's channel ratios equal `rgb`'s.
- Smoke: `thrusterLight` of four points 1 m above a floor, packed alone by `packLocalLights`, read with `localLightAt` on the floor under their mean (non-zero, hue of `rgb`) and on a floor point farther than the radius (zero).
- Not to test: the values of the four constants, `renderer3d_impl.cpp`'s private members, pictures.

## Playtest steps

**P-REN-109 Thrusters light the ground.**
Settings: 3D view, `glow_percent` 100, default graphics config, `suit_model = mesh`. Maps: `cave` (or another tunnel) and `rolling_hills`. Each suit once. Third person: jet from standing, hover 1 to 2 m up, climb past 8 m, land; ski a slope with short jet bursts; dash. Then the same in first person. Then watch a jetting bot from 20 m.
- Correct: a soft pool in the suit's effect colour on the ground under and around the jetting suit, widest when low, gone above about 6 m, brighter for the heavy than the light and flashing brighter on a dash; in the tunnel the walls beside the suit light too; in first person the ground ahead takes a faint tint while jetting low.
- Wrong: no pool; a dark spot straight under the suit inside a lit ring; the pool stays after the flames go out; the pool appears for a suit that is not jetting; a bot's pool vanishes when the bot leaves the screen edge while its ground is still in view.
- Over-corrected: in first person the whole view is tinted whenever the jet key is held; the ground under a jetting heavy clips to white.

## Sequencing

Starts after `PLAN-local-lights-world` is merged. Each step builds on its own and leaves `tools/run_tests.sh` green. `renderer3d_impl.cpp` is shared with `PLAN-mesh-lod`; the orchestrator orders merges on that file.

1. `thrusterLight` and its constants in `local_lights.hpp` and `local_lights.cpp`.
2. `renderer3d_impl.cpp`: the two renames with their new parameter, the append, the six call sites; the BUILD dep if missing.
3. `tools/scene_viewer/scenes/local_lights_b_thrusters.sh`, header comment in the style of `jet_trail_a_column.sh` stating correct and wrong as in P-REN-109. Per suit `light`, `medium`, `heavy`:

```sh
bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$suit" --suit "$suit" --map flat \
    --size 1280x720 --camera side --distance 8000 \
    --do "jet:1500@0,thrust_z:u:1500@0" --at 100,300,600
```

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input class has a defined result).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (`sqrt(4/16)` 0.5, `sqrt(8/16)` 0.71).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises: no probe was run. The premise "the mean pod centre is above the ground" rests on the pods riding body bones; the world plan's facing term gives half strength for a light in the surface, so a mean close to a slope still lights it.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared header is edited; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: the look and the four numbers (P-REN-109); whether the first-person tint is pleasant or a nuisance; that at 100, 300 and 600 ms each suit is still within 6 m of the ground in the scene script (the coder may move the shot times, keeping 10 ms multiples).
