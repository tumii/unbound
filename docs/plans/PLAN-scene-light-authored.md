# PLAN-scene-light-authored: the scene light reads the authored sun; derived moon and overcast go

Status: ready
Pair: low
Requires: `PLAN-sky-light-keys` merged (`SkySun::color`, `intensity`, `ambient`; `k_default_sun_color`; `Skybox::stars` as a level).
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-30 of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 24)
Concept sources: none (render-only; no guidance row describes lighting)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

How bright and what colour a map's light is comes from the map's authored sun entry and from nothing else: its colour times its intensity for the key light, its ambient level for the fill.
The kinds the renderer derives today (a built-in sun level, a moon for every sunless map with stars, overcast) go, so a map without the entry is lit as it was before any scene light, and a moon is a large pale disc with low levels that an author places.
`skatepark` gets such a moon as the test case.

## Scope

- In:
  - `sceneLight` reads `SkySun::color`, `intensity` and `ambient`; a map without a sun gets the neutral light.
  - `SkyLightKind`, `skyLightKind`, the six sun and moon constants and their two `static_assert`s are removed.
  - `skatepark`'s manifest gets a moon of twice the default disc size.
  - The scene script shoots the moon map instead of the derived night map.
- Out (non-goals and follow-ups):
  - Kept as they are: `SceneLight`, `k_neutral_scene_light`, `k_default_light_direction`, the two weights, `worldLightAt`, `sunDirection`, the eight-`vec4` `FragParams` of terrain and structure, both shaders, both renderers, the `drawWorld` call site.
  - Levels for the three sun maps and every other map: `PLAN-sky-light-maps` (not written). Until then `drydock_ta`, `katabatic_ta` and `rabbit_hole` are lit at intensity 1 and ambient 1 from their sun's direction, and the eleven sunless maps with stars are as bright as a day map again.
  - Entities (`PLAN-scene-light-entities`, which also corrects `entity.frag`'s header comment), the star level drawn (`PLAN-star-level`), sun shadows, fog colour, a tinted ambient (none is authored).
  - No shader, `.spv`, renderer or `renderer3d_impl.cpp` change.

## Current state

Read at `f17195f`; the `SkySun` fields and `sceneLight`'s sun hue are those `PLAN-sky-light-keys` leaves.

- `render/scene_light.hpp`: `SceneLight {direction, key, ambient}`, `k_neutral_scene_light`, `k_default_light_direction`, `k_world_ambient_weight` 0.65, `k_world_diffuse_weight` 0.35, `worldLightAt`; and what this plan removes: `k_sun_key_level` 1.35, `k_sun_ambient_level` 0.8, `k_sun_ambient_tint`, `k_moon_key_level` 0.5, `k_moon_ambient_level` 0.55, `k_moon_tint`, two `static_assert`s, `SkyLightKind`, `skyLightKind`.
- `render/scene_light.cpp`: `sceneLight` switches on `skyLightKind`: sun `{sunDirection(sun), hue * k_sun_key_level, k_sun_ambient_tint * k_sun_ambient_level}`, moon (no sun, `drawsStars(map)`) the default direction with the moon tint and levels, else `k_neutral_scene_light`. It includes `render/sky.hpp` for `sunDirection` and `drawsStars`.
- `render/scene_light_test.cc`: the `SkyLightKindTest` cases and the `SceneLightTest` cases about the sun tables, the moon, overcast and "no kind lifts an unlit surface above one" state the derived rules.
- `renderer3d_impl.cpp` `drawWorld` calls `render::sceneLight(*m_map, map_select)` once and passes it to `m_terrain->render` and `m_structure->render`; the shaders compute `light = k_ambient * light_ambient + k_diffuse * lambert * light_key` outside overview.
- `tools/scene_viewer/scenes/scene_light_a_maps.sh` shoots `rabbit_hole` (top, 60 m), `drop` and `rolling_hills_1600x1600` (side, 12 m); its header describes `drop` as the night map. The viewer loads maps by the baked file's stem.
- `maps/skatepark_source/gen_skatepark.py` writes `skatepark.json` and its PNGs; line 775 sets `manifest["skybox"]` with `equirect`, `face_size`, `yaw_deg`. No test checks the generator's output against the checked-in files.
- The art-critic's read of the pictures on `f17195f`: the tints barely show (the effect is darkening), a sand-coloured structure under the derived moon sits at about 0.43 of its day value, the grid carries the relief at night, and no picture proves that the bright side faces the disc.

## Design

Module `render` (three files), one scene script, one generated manifest. No new target and no new edge: `scripts/dependency_rules.txt` is unchanged. Render thread only.

### The rule

| Order | Condition | direction | key | ambient |
|---|---|---|---|---|
| 1 | `overview` | default | (1, 1, 1) | (1, 1, 1) |
| 2 | `map.sky_color` set | default | (1, 1, 1) | (1, 1, 1) |
| 3 | `map.skybox.sun` set | `sunDirection(*sun)` | `sun.color * sun.intensity` | `(1, 1, 1) * sun.ambient` |
| 4 | otherwise | default | (1, 1, 1) | (1, 1, 1) |

Row 3 asks neither for baked faces nor for a positive diameter nor for the star level.
Peak-channel light on open flat ground is `0.65 * ambient + 0.35 * intensity * sin(elevation)`: without a sun 0.916; a default-level sun at 35 / 40 / 50 degrees 0.851 / 0.875 / 0.918 (on `f17195f`: 0.791 / 0.824 / 0.882); the skatepark moon `0.4225 + 0.21 * 0.643` = 0.558.
A face reaches at most `0.65 * ambient + 0.35 * intensity`; nothing clamps it, so levels above that sum of 1 bloom. The header's file comment says so in place of the removed `static_assert`s.

### The skatepark moon

`gen_skatepark.py` gains, inside `manifest["skybox"]`, from named constants beside `SKY_FACE_SIZE`:

```python
"sun": {"azimuth_deg": 135, "elevation_deg": 40, "diameter_deg": 1.06,
        "color": [0.80, 0.86, 1.0], "intensity": 0.6, "ambient": 0.65}
```

1.06 is twice `k_default_sun_diameter_deg` (developer: twice the moon of Earth's night sky, whose apparent size equals the sun's). 0.6 and 0.65 are the developer's moon levels for every map (raised from 0.5 and 0.55 after the art-critic found the derived moon too dark on structures). Colour and position are the planner's choices.

### Public API sketch

`scene_light.hpp`, file comment: "The light terrain and structures share in a 3D frame: a key direction, a key colour and an ambient colour, read from the map's authored sun. Nothing bounds the authored levels: a surface exceeds 1, the bloom threshold, where `k_world_ambient_weight * ambient + k_world_diffuse_weight * key` does. Pure, no GPU."

```cpp
/// \brief The scene light of `map` for a frame; `overview` is the map-select camera.
/// \pre When `map.skybox.sun` has a value: its azimuth and elevation are finite and its `color`,
///   `intensity` and `ambient` are finite and not negative.
/// \detail `k_neutral_scene_light` when `overview`, when `map.sky_color` is set, and when
///   `map.skybox.sun` is empty. Otherwise `direction = sunDirection(*map.skybox.sun)`
///   (render/sky.hpp), `key = sun.color * sun.intensity` per channel and `ambient = (sun.ambient,
///   sun.ambient, sun.ambient)`, whatever the sun's diameter (0 included), `map.skybox.face_size`
///   and `map.skybox.stars`. So a white sun with intensity 1 and ambient 1 differs from the
///   neutral light in its direction alone; intensity 0 leaves the ambient part only; nothing is
///   clamped. Pure.
[[nodiscard]] SceneLight sceneLight(GameMap const& map, bool overview);
```

`SceneLight`'s `\detail` ends "Channels may exceed 1." Every other declaration of the header that stays keeps its text.

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:scene_light` | 19 | constants, one enum and one function removed; `sceneLight`'s rule |

`grep` over `src` and `tools` at `f17195f`: the removed names are used only in `scene_light.hpp`, `scene_light.cpp` and `scene_light_test.cc`.
Size: 3 source files, the scene script, the generator and its `skatepark.json`; one module; about 40 coder turns.

### Derived data

- `maps/skatepark_source/skatepark.json`: regenerated in step 2; the baked map follows from its genrule.
- Scene pictures on the three sun maps (brighter shadow sides than on `f17195f`), on `skatepark` (darker, lit from the moon) and on the eleven sunless maps with stars (as bright as before the scene light) change. No test pins pixels.
- STATUS.md's scene-light sentence and PLAYTEST.md: the orchestrator rewrites the former; P-REN-111 below replaces the step of the landed plan.
- No shader binary, hold table, layout, kernel hash, snapshot version or replay format is touched.

## Acceptance criteria

- `scene_light.hpp` declares none of `SkyLightKind`, `skyLightKind`, `k_sun_key_level`, `k_sun_ambient_level`, `k_sun_ambient_tint`, `k_moon_key_level`, `k_moon_ambient_level`, `k_moon_tint`, and has no `static_assert`.
- `scene_light.cpp` does not call `drawsStars`; `sceneLight` is the four-row rule.
- `scene_light_test.cc` has no case naming a removed symbol or stating a moon or overcast kind.
- `git diff f17195f --stat -- src/unbound/render/shaders src/unbound/render/terrain_renderer.* src/unbound/render/structure_renderer.* src/unbound/render/renderer3d_impl.cpp` shows only what `PLAN-sky-light-keys` changed there (nothing).
- `gen_skatepark.py` writes the `sun` object of "The skatepark moon" from named constants, and the checked-in `skatepark.json` equals its output.
- `scene_light_a_maps.sh` shoots `rabbit_hole`, `skatepark` and `rolling_hills_1600x1600` and its header states correct and wrong as P-REN-111 does.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `scene_light.hpp`, `sky.hpp` and `map_data.hpp` only.

- `sceneLight`:
  - neutral, field by field: `overview` with a sun; a sky colour with a sun; no sun with `stars` 0 and with `stars` 1; a default `GameMap`.
  - with a sun: direction equals `sunDirection`; key equals colour times intensity per channel; every ambient channel equals the sun's ambient.
  - the same result for a sun of diameter 0 and of positive diameter, with `face_size` 0 and with faces, with `stars` 0 and 1.
  - intensity 0 (key all zero, ambient kept); ambient 0 (ambient all zero, key kept); intensity and ambient above 1 passed through unclamped.
  - two suns of different azimuth: different directions, equal colours.
  - a white sun with intensity 1 and ambient 1: key and ambient equal the neutral light's.
- `worldLightAt`: the existing cases stand.
- Smoke: a map with a default-level sun at 40 degrees elevation, and the same sun with intensity and ambient at half: `worldLightAt(sceneLight(...))` on a flat-ground normal is lower for the second in every channel, and for the first a normal facing the sun is brighter than flat ground.
- Not to test: any shipped map's values, the two weights' values, the shader text, GPU output.

## Playtest steps

**P-REN-111 Terrain and structures lit by the authored sun or moon.**
Settings: 3D view, default graphics config, 1280x720. Maps: `rabbit_hole` and `katabatic_ta` (sun), `skatepark` (moon), `drop` and `rolling_hills` (no sun), then map select.
- Correct: on `skatepark`, looking south-east about 40 degrees up, one pale blue-white disc twice the width of `katabatic_ta`'s sun, with stars around it; the floor and pipes at about 0.6 of their earlier brightness, and of two opposite pipe walls the one facing the disc is the brighter. On the sun maps the brighter side of a hill is the one facing the disc, from any side you walk round it; the suns keep their warm colour. `drop`, `rolling_hills` and map select look as they did before any scene light (`drop` is bright again).
- Wrong: the bright side does not face the disc; no disc or a warm one on `skatepark`; `skatepark` as bright as `rolling_hills`; `drop` still dim.
- Over-corrected: `skatepark`'s lower floor so dark that pipes cannot be told from the floor at 30 m (then raise the moon's `ambient` in the generator).
Suits are not part of this step: they are lit as before on every map.

## Sequencing

Each step builds on its own and leaves `tools/run_tests.sh` green.

1. One commit: `scene_light.hpp` (removals, file comment, `sceneLight`'s Doxygen, `SceneLight`'s last sentence), `scene_light.cpp` (`sceneLight` as the rule; `skyLightKind` gone; keep the `sky.hpp` include for `sunDirection`), and in `scene_light_test.cc` delete every case that names a removed symbol or states the moon or overcast kind (all of `SkyLightKindTest`; in `SceneLightTest` the cases on neutral-and-overcast, the sun tables, the sun's ambient and key peak, the moon's direction and tint, the moon below neutral, and "no kind lifts an unlit surface above one"). Delete, do not rewrite: the new cases are the tester's.
2. Run `python3 maps/skatepark_source/gen_skatepark.py` on the untouched generator first: `git status` must show no change under `maps/skatepark_source/`. If it does, stop and report (generator and checked-in files have drifted). Then add the moon to the generator and commit it with the regenerated `skatepark.json`.
3. `tools/scene_viewer/scenes/scene_light_a_maps.sh`: the shot list becomes `rabbit_hole:top:60000 skatepark:side:12000 rolling_hills_1600x1600:side:12000`, the header rewritten for the authored rule (correct and wrong as in P-REN-111, without the disc lines a side shot cannot show).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed (algebra in `worldLightAt`). No probe was run.
- [x] Playtest and issue IDs are free or exist (P-REN-110 is the landed plan's step, which this one replaces); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no new target, so no rule line.
- [x] Blast radius filled in; no shared header beyond `scene_light.hpp`; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: the look (nothing rendered); that `gen_skatepark.py` reproduces the checked-in `skatepark.json` (step 2 checks first); that the viewer loads the stem `skatepark` and that a side shot at 12 m there shows floor and a pipe; whether the moon at azimuth 135, elevation 40 is in open sky from the upper floor; skatepark's lower floor under the moon (nothing shadows it, so it takes the full light); how the three sun maps read at level 1 after the stronger contrast of `f17195f`.
