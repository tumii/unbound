# PLAN-sky-light-keys: the sky's sun carries colour, intensity and ambient; stars carry a level

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-30 of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 24)
Concept sources: none (map format and render-only; no guidance row describes lighting)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A map author describes the map's one light source where the sun disc is already authored: its colour, how much key light it gives and how much ambient light the sky gives, with a disc of any size including none.
A large pale disc with a low intensity is a moon; a disc of size 0 is an overcast sky that still has a direction and a brightness.
Stars get a level instead of on or off, so a dawn can show a sun and faint stars.
This plan delivers the data and the manifest keys and changes no picture; the lighting that reads them is `PLAN-scene-light-authored`.

## Scope

- In:
  - `skybox.sun` gains optional `color`, `intensity` and `ambient`; `diameter_deg` may be 0 (no disc).
  - `skybox.stars` accepts a number in [0, 1] as well as a bool.
  - `skybox.equirect` becomes optional, so a map without a sky image can carry `stars` and `sun`.
  - The values travel through `ManifestSpec`, `bakeMap`, `GameMap`, `saveMap` and `loadMap`.
  - The drawn sun disc takes the authored colour and is not drawn at diameter 0.
- Out (non-goals and follow-ups):
  - The scene light reading intensity and ambient, and the skatepark moon: `PLAN-scene-light-authored` (ready, requires this plan merged). Here `sceneLight` keeps its derived kinds and levels and only takes the sun's key hue from `sun.color`.
  - Entities: `PLAN-scene-light-entities` (not written).
  - The star field drawn at its level: `PLAN-star-level` (not written). In this plan a level above 0 draws the stars as today and 0 draws none.
  - Authoring the maps: `PLAN-sky-light-maps` (not written).
  - A disc drawn on a map without sky faces (the disc is part of the skybox pass); the map editor's `skybox stars` checkbox (`maps/tools/editor/editor.js` writes `false` or deletes the key, both still valid).
  - No manifest changes.

## Current state

Read at `bc3119f`; the `render` claims checked again at `f17195f`.

- `render/scene_light.hpp` / `.cpp` (`sceneLight`): the sun kind's key is `k_sun_color * k_sun_key_level`; the moon kind asks `drawsStars(map)`. `scene_light_test.cc` names `k_sun_color`.
- `render/sky.hpp` has `sunDirection(SkySun const&)`, used by `sunDisc`.

- `world/map_data.hpp`: `SkySun {azimuth_rad, elevation_rad, diameter_rad}` (doubles); `Skybox {face_size, rgba, bool stars = true, std::optional<SkySun> sun}`.
- `world/map_data.cpp`: the file's last fields are `uint32 skybox_face_size`, the faces, `uint8 skybox_stars`, `uint8 skybox_has_sun`, three doubles (format comment lines 90 to 95; `saveMap` line 404, `loadMap` line 775). The format is unversioned; maps are baked at build time by genrules in `maps/BUILD.bazel` (no `.fpsmap` is checked in).
- `world/map_compile_lib.hpp`: `k_default_sun_diameter_deg` 0.53; `SkySunSource {azimuth_deg, elevation_deg, diameter_deg}`; `SkyboxSource {equirect_path, face_size, yaw_deg, bool stars, sun}`.
- `world/map_compile_lib.cpp`: `parseSkySun` (line 651) rejects every key but the three and a diameter outside (0, 10]; `parseSkybox` (line 677) requires `equirect` and reads `stars` with `optBool`; `bakeMap` fails unless `spec.skybox` and `skybox_image` are both present or both absent (line 3122) and copies stars and sun only with a skybox (line 3312); `compileMap` loads the image whenever `spec.skybox` is set (line 3347); `serializeManifest` writes the skybox at line 3503.
- `render/sky.hpp`, `sky.cpp`: `k_sun_color` (1, 0.96, 0.84); `drawsStars` reads `map.skybox.stars` as a bool; `sunDisc` is empty with a sky colour, without a sun or with `face_size == 0`, and takes `k_sun_color`. No other code reads `skybox.stars`, `skybox.sun` or `k_sun_color` (`grep` over `src`, `tools`, `unbound`).
- Layer colours in manifests are arrays of numbers in [0, 1] (`fill_color: [r, g, b, a]`).

## Design

Modules: `world` (data, manifest, bake) and `render` (`sky` only). No sim, wire or config change. No new target, no new edge.

### Manifest

```json
"skybox": {
  "equirect": "sky.png", "face_size": 128, "yaw_deg": 0.0,
  "stars": 0.3,
  "sun": {"azimuth_deg": 135, "elevation_deg": 40, "diameter_deg": 1.06,
          "color": [0.80, 0.86, 1.0], "intensity": 0.5, "ambient": 0.55}
}
```

| Key | Rule | Default |
|---|---|---|
| `skybox.equirect` | optional string; without it `face_size` and `yaw_deg` must be absent | none: no faces |
| `skybox.stars` | bool or number in [0, 1]; `true` is 1, `false` is 0 | 1 |
| `skybox.sun.diameter_deg` | number in [0, 10]; 0 draws no disc | 0.53 |
| `skybox.sun.color` | array of exactly three numbers in [0, 1] | (1, 0.96, 0.84) |
| `skybox.sun.intensity` | number in [0, 4]: the key light's level | 1 |
| `skybox.sun.ambient` | number in [0, 4]: the ambient light's level | 1 |

`intensity` 1 and `ambient` 1 are today's levels. The upper bound 4 is an engineering limit against typos.
`azimuth_deg` and `elevation_deg` keep their rules.

### Bake and file

- `bakeMap`: a skybox image is required exactly when `spec.skybox` has a non-empty `equirect_path`. `stars` and `sun` are copied whenever `spec.skybox` is set, with or without an image. Colour, intensity and ambient are copied unchanged (as float); they do not turn with the map.
- `compileMap` loads the image only for a non-empty path.
- File: `uint8 skybox_stars` becomes `float skybox_stars`; after the sun's three doubles follow `3x float color`, `float intensity`, `float ambient`. The format comment in `map_data.cpp` is updated.

### Render

- `k_sun_color` is removed from `sky.hpp`; `sunDisc` takes `sun.color` and is also empty when `sun.diameter_rad <= 0`.
- `drawsStars` is true iff no sky colour and `map.skybox.stars > 0`.
- `scene_light.cpp`: the sun kind's key becomes `sun.color * k_sun_key_level`; its Doxygen in `scene_light.hpp` says so. With the default colour the light is unchanged. `scene_light_test.cc`: the cases naming `k_sun_color` read `k_default_sun_color` (compile fix only).

### Public API sketch

`world/map_data.hpp`:

```cpp
/// \brief The colour of a sun whose manifest gives none (r, g, b in 0..1).
inline constexpr std::array<float, 3> k_default_sun_color = {1.0f, 0.96f, 0.84f};

/// \brief The light source in a map's sky: where it stands, how large its disc is, its colour and
///   how much light it gives, in the baked map's frame.
/// \detail `azimuth_rad` is counter-clockwise from +x seen from +z, `elevation_rad` up from the
///   horizon, `diameter_rad` the disc's apparent diameter (0: no disc is drawn; the light is
///   unchanged). `color` (r, g, b in 0..1) is the disc's colour and the key light's tint.
///   `intensity` is the key light's level and `ambient` the ambient light's level, both >= 0,
///   where 1 is the level of a map without a sun. Plain data: `saveMap` and `loadMap` keep every
///   field exactly.
struct SkySun {
    double azimuth_rad = 0.0;
    double elevation_rad = 0.0;
    double diameter_rad = 0.0;
    std::array<float, 3> color = k_default_sun_color;
    float intensity = 1.0f;
    float ambient = 1.0f;
};

/// (Skybox, existing text kept) `stars` is the level of the star field the 3D view draws over
///   this sky, in [0, 1]: 0 draws none, 1 the full field. It is 1 for a default `Skybox` and
///   independent of `face_size`. `saveMap` and `loadMap` keep it exactly, with and without faces.
    float stars = 1.0f;
```

`world/map_compile_lib.hpp`:

```cpp
/// \brief The manifest's `skybox.sun` object, in the authored map's frame.
/// \detail `parseManifest` requires `azimuth_deg` (any finite number) and `elevation_deg` in
///   [0, 90]. Optional: `diameter_deg` in [0, 10], default `k_default_sun_diameter_deg`; `color`,
///   an array of exactly three numbers each in [0, 1], default `k_default_sun_color`;
///   `intensity` and `ambient`, each in [0, 4], default 1. A missing required key, a key other
///   than these six, a non-number or a value outside its range throws std::runtime_error whose
///   message names the key: `manifest.skybox.sun.<key>` for a bad number,
///   `manifest.skybox.sun.color: expected [r, g, b] in [0, 1]` for a bad colour,
///   `manifest.skybox.sun: missing required field "<key>"` or
///   `manifest.skybox.sun: unknown field "<key>"`. `serializeManifest` writes `azimuth_deg` and
///   `elevation_deg` always and each optional key only when it differs from its default, so
///   `parseManifest(serializeManifest(spec))` keeps all six.
struct SkySunSource {
    double azimuth_deg = 0.0;
    double elevation_deg = 0.0;
    double diameter_deg = k_default_sun_diameter_deg;
    std::array<double, 3> color = {1.0, 0.96, 0.84};
    double intensity = 1.0;
    double ambient = 1.0;
};

/// \brief The manifest's `skybox` object: the optional equirectangular source image with its bake
///   parameters, the star level and the sun.
/// \detail `equirect_path` is the key `skybox.equirect`; empty means the key is absent and the map
///   bakes no sky faces. `parseManifest` throws `manifest.skybox: "<key>" needs "equirect"` when
///   `face_size` or `yaw_deg` is present without it. `stars` is the key `skybox.stars`: absent
///   means 1; `true` is 1, `false` is 0, a number must lie in [0, 1]; anything else throws
///   `manifest.skybox.stars must be a bool or a number in [0, 1]`. `serializeManifest` writes no
///   `stars` key at 1, `"stars": false` at 0 and the number otherwise; it writes `equirect` and
///   `face_size` only with a non-empty path and `yaw_deg` only when non-zero, so
///   `parseManifest(serializeManifest(spec))` keeps every field. `sun` is the optional key
///   `skybox.sun` (absent = no sun), see `SkySunSource`.
struct SkyboxSource {
    std::string equirect_path;  // resolved relative to the manifest's directory; empty: none
    std::uint32_t face_size = 512;
    double yaw_deg = 0.0;
    double stars = 1.0;
    std::optional<SkySunSource> sun;
};
```

`bakeMap`'s Doxygen, the skybox sentences replaced by:

```cpp
/// `skybox_image` must be set exactly when `spec.skybox` is set with a non-empty `equirect_path`
/// (else "bake: manifest skybox image and skybox equirect must both be present or both absent");
/// it is baked via `bakeSkybox` into `GameMap::skybox`'s faces. Without `spec.skybox` the map's
/// `skybox` stays at its default (`face_size` 0, `stars` 1, no sun). With it, with or without an
/// image, `skybox.stars` is `spec.skybox->stars` and, with `spec.skybox->sun`, `skybox.sun` holds
/// `orientedAzimuthRad(azimuth, spec.flip_x, spec.rotate_quarter_turns)`, the elevation and the
/// diameter in radians, and the sun's colour, intensity and ambient unchanged; `skybox.yaw_deg`
/// does not move the sun.
```

`render/sky.hpp`:

```cpp
/// \brief Whether the 3D frame draws the star field for `map`: true iff `map.sky_color` is empty
///   and `map.skybox.stars > 0`.
[[nodiscard]] bool drawsStars(GameMap const& map);

/// \brief The sun the 3D frame draws for `map`, if any.
/// \detail Empty when `map.sky_color` is set, when `map.skybox.sun` is empty, when
///   `map.skybox.face_size == 0` (the disc is part of the skybox pass) or when the sun's
///   `diameter_rad <= 0`. Otherwise `direction` is (cos(e) cos(a), cos(e) sin(a), sin(e)) for
///   azimuth a and elevation e, a unit vector; `sin_radius` is sin(diameter / 2); `color` is the
///   sun's `color`, whatever its `intensity` and `ambient`. Independent of `map.skybox.stars`.
[[nodiscard]] std::optional<SunDisc> sunDisc(GameMap const& map);
```

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/world:map_data` | 673 | two struct fields' types and three added fields, the file's last fields; steps 1 and 2 |
| `//src/unbound/world:map_compile_lib` | 148 | manifest structs, parse, bake, serialise; step 3 |
| `//src/unbound/render:sky` | 23 | two function bodies, one constant removed; step 2 |
| `//src/unbound/render:scene_light` | 19 | one expression; step 2 |

Size: 8 source files and the existing test files that name the changed fields (`map_data_test.cc`, `map_compile_test.cc`, `sky_test.cc`, `scene_light_test.cc`: compile and pin fixes only); two modules; about 90 coder turns. No new target, so no line in `scripts/dependency_rules.txt`. `map_data.hpp` is included by most of the tree: its edit is one commit that changes only the two structs.

### Derived data

- Every baked map: the file layout changes, and all are rebuilt by their genrules; nothing checked in.
- Replays, kernel hash, snapshot version: untouched (the sky is not simulation state).
- KEYS.md: none. STATUS.md map section: the orchestrator adds the keys.

## Acceptance criteria

- A manifest whose `skybox` has only `"stars": 0.3` and a `sun` with all six keys parses, bakes without an image, saves and loads, and the loaded map's `skybox` has `face_size` 0, `stars` 0.3f, and the sun's colour, intensity and ambient as authored.
- `parseSkybox` accepts `stars` as `true`, `false` and a number in [0, 1] and rejects any other value with the documented message.
- `serializeManifest` writes none of `color`, `intensity`, `ambient`, `diameter_deg` for a sun at its defaults, so the manifests of the three shipped sun maps round-trip unchanged.
- `sky.hpp` no longer declares `k_sun_color`; `sunDisc` returns the map's colour and nothing at diameter 0.
- The format comment in `map_data.cpp` lists `float skybox_stars` and the five floats after the sun's doubles.
- `scene_light.cpp` takes the sun kind's key hue from the sun's `color`; no other line of `sceneLight` changes.
- No file under `maps/` changes.
- `bazel build //...` bakes every shipped map; `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From `map_data.hpp`, `map_compile_lib.hpp` and `sky.hpp` only.

- `parseManifest`, `skybox`:
  - no `equirect`, with `stars` and `sun` (accepted, `equirect_path` empty); no `equirect` with `face_size`, and with `yaw_deg` (the "needs" message naming the key); an empty `skybox` object (accepted, all defaults).
  - `stars`: absent (1), `true` (1), `false` (0), 0, 1, a value between; just below 0, just above 1, a string, null (the message).
- `parseManifest`, `skybox.sun`:
  - all optional keys absent: the documented defaults.
  - `diameter_deg` 0, 10, between (kept); just below 0 and just above 10 (message naming the key).
  - `intensity` and `ambient` each: 0, 4, between; just below 0, just above 4, a string.
  - `color`: three numbers at 0, at 1, between; two numbers, four numbers, a channel just below 0, just above 1, a non-number, a non-array (the colour message).
  - a seventh key (the unknown-field message).
- `serializeManifest`: round trip keeps every field for a sun at defaults, a sun with every optional key set, `stars` 1, 0 and between, with and without `equirect`; the text for defaults contains none of the optional keys; `stars` 0 is written as `false`.
- `bakeMap`: skybox without path and without image (bakes; `face_size` 0; stars and sun copied); with a path and no image, and with an image and no path (the documented failure); no `spec.skybox` (default `Skybox`); the sun's azimuth still follows `flip_x` and `rotate_quarter_turns` while colour, intensity and ambient do not change.
- `saveMap` / `loadMap`: every `SkySun` field and `stars` exact, for a map with faces and one without, with and without a sun, `stars` 0, 1 and between.
- `drawsStars`: `stars` 0 (false), a small positive level and 1 (true), each with and without a sky colour.
- `sunDisc`: diameter 0 (empty); a positive diameter (colour equals the sun's; unchanged by `intensity` and `ambient`); the earlier empty cases still hold.
- `sceneLight` (render/scene_light.hpp): for a map with a sun, the key's channel ratios equal the sun's `color`'s; with the default colour the result equals what it is for a default-constructed `SkySun` at that position.
- Smoke: a manifest text with a sun that sets all six keys (a pale colour, levels below 1, a diameter above the default) and `stars` between 0 and 1, through `parseManifest`, `bakeMap`, `saveMap`, `loadMap`, then `sunDisc` and `drawsStars` on the loaded map.
- Not to test: the default colour's digits, the bound 4 beyond "accepted at, rejected just above", the skatepark manifest's values, byte offsets inside the map file.

## Playtest steps

None. No picture changes: no shipped manifest uses a new key. The authored disc colour and size are confirmed by P-REN-111 of `PLAN-scene-light-authored`.

## Sequencing

Each step builds on its own and leaves `tools/run_tests.sh` green.

1. `map_data.hpp`: `k_default_sun_color`, the three `SkySun` fields, `Skybox::stars` as `float`. One commit with only the compile fixes it forces: `map_data.cpp` writing and reading `stars` as it does today (`> 0` to the byte), `sky.cpp`'s `drawsStars`, and test files that assign or compare `stars`.
2. `map_data.cpp`: the new file fields and the format comment; `sky.hpp`, `sky.cpp`: `sunDisc`'s colour and diameter rule, `k_sun_color` removed; `scene_light.hpp`, `scene_light.cpp`: the sun kind's key from `sun.color`.
3. `map_compile_lib.hpp`, `map_compile_lib.cpp`: `SkySunSource`, `SkyboxSource`, `parseSkySun`, `parseSkybox`, `bakeMap`, `compileMap`, `serializeManifest`, the `parseManifest` and `bakeMap` Doxygen.

Step 1 touches `map_data.hpp`: no other plan edits it at the same time. `PLAN-scene-light-authored` starts after this plan merges.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (data plumbing). No probe was run.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no simulation state touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: which existing test cases pin `stars` as a bool (the coder meets them in step 1); whether `exportMap` or the map editor write a `skybox` object of their own (no reader of `skybox.sun` was found outside the files named).
