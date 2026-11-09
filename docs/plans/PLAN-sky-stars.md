# PLAN-sky-stars: a map's skybox can switch the star field off

Status: ready
Pair: normal
Backlog source: docs/backlog/MINOR0-housekeeping-pre-playtest.md
Concept sources: none (no guidance row describes the sky; no `guidance/deviation-*.md` or `under-playtest-*.md` touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

White stars are drawn over every map's sky, also over a blue day sky or a rain-grey one, which reads as a rendering bug in a playtest.
A map's `skybox` gets a `stars` switch (on by default), and the eleven shipped maps with a day or overcast sky turn it off.

Draft line covered (first half; the sun is `PLAN-sky-sun`):

> * Stars are drawn over the blue day sky => make stars optional (enabled by default) for map skyboxes; you could also add a SUN mode, one large round point (dimension similar to earth's sun in the sky)

## Scope

- In:
  - Manifest key `skybox.stars` (bool, default true), parsed, serialized, baked into the `.fpsmap`, loaded.
  - The 3D view draws the star field only where the map's sky allows it.
  - The browser editor shows and edits the switch.
  - `"stars": false` on eleven shipped maps (developer's decision, listed under Design); every other map is unchanged.
  - `maps/tools/README.md` documents the key.
- Out (non-goals and follow-ups):
  - The sun (`skybox.sun`): `PLAN-sky-sun`, which builds on this plan's file-format tail and `render/sky.hpp`. Do not add it here.
  - No star switch for maps without a `skybox` key; they keep their stars.
  - No change to star count, size, colour or `StarRenderer`.
  - No `.fpsmap` version field (the format is unversioned by design, see Current state).
  - `ter_to_source.py` does not learn the key; the README's "Hand-edited content" list names it instead.
  - `docs/PLAYTEST.md` (its Rabbit Hole step lists "stars over the day sky" as known), `docs/STATUS.md`, `docs/MAP.md`: the orchestrator's.

## Current state

- `src/unbound/world/map_data.hpp`: `struct Skybox { std::uint32_t face_size = 0; std::vector<std::uint8_t> rgba; }`, member `GameMap::skybox`; `GameMap::sky_color` (render-only, never in the file, set by the viewers' stage maps).
- `src/unbound/world/map_data.cpp`: the `.fpsmap` layout comment ends with `uint32 skybox_face_size` and the face bytes; "Single unversioned DEV format ... no in-file version or backward-compat path is kept". `saveMap` writes the skybox last; `loadMap` reads it last and throws `"LoadMap: read error in <path>"` when the stream ran short. Booleans are stored as `uint8` 0/1 and read as `!= 0` (`start_joined`).
- `src/unbound/world/map_compile_lib.hpp`: `struct SkyboxSource { std::string equirect_path; std::uint32_t face_size = 512; double yaw_deg = 0.0; }`, `ManifestSpec::skybox` (optional). `map_compile_lib.cpp`: `parseSkybox` rejects any key other than `equirect`, `face_size`, `yaw_deg`; `bakeMap` sets `map.skybox = bakeSkybox(*skybox_image, face_size, yaw_deg)` after `transformMapOrientation`; `serializeManifest` writes `equirect`, `face_size`, and `yaw_deg` only when non-zero.
- `src/unbound/render/sky.hpp` (`//src/unbound/render:sky`): `skyClearColor(GameMap const&)`, `drawsStarsAndSkybox(GameMap const&)` (true iff `sky_color` is empty). `sky_test.cc` calls both.
- `src/unbound/render/renderer3d_impl.cpp`, in the frame's render pass: `if (render::drawsStarsAndSkybox(*m_map)) { if (m_skybox) m_skybox->render(...); m_star->render(...); }`. `m_star` is always constructed; `m_skybox` only when `map.skybox.face_size > 0`.
- `maps/tools/editor/model.js` keeps `manifest.skybox` as one object and writes it back unchanged, so an unknown key inside it survives a round trip. `editor.js` (map panel, after the "skybox equirect" field) adds number fields for `face_size` and `yaw_deg` when `state.model.skybox` is set; `addCheckboxField(labelText, value, onCommit)` exists.
- `maps/rabbit_hole_source/gen_rabbit_hole.py` writes the manifest (`"skybox": {"equirect": "skybox/rabbit_hole_sky.png", "face_size": 512}`); `//maps:rabbit_hole_gen_check_test` requires the checked-in files to equal its output byte for byte. No other map of the eleven has a generator that is run in a test; `ter_to_source.py` rewrites a classic map's manifest from scratch (README, "Regeneration overwrites").
- Skies (`maps/tools/gen_sky.py` `SKIES`, and the manifests): Poly Haven day photos on `rolling_hills` and `dangerous_crossing_t2`; blue gradients on `katabatic_ta`, `drydock_ta`, `rabbit_hole`; grey on `dangerous_crossing_t1`, `dangerous_crossing_ta`; rain grey on `raindance_t2`, `raindance_t1`, `raindance_ta`, `riverdance_t2`; night on `katabatic_t2`; dusk on `arx_novena_ta`; smoky grey on `skatepark`.
- No file `maps/*.fpsmap` is checked in; maps are build products (`maps/BUILD.bazel`).

## Design

Modules: `world` (data, file format, compiler), `render` (`sky`, the 3D backend's call site), `maps/` (editor, README, manifests). No new target, no new dependency edge.

**Data.** `Skybox` gains `bool stars = true`. It is meaningful with and without baked faces; a map without a `skybox` key keeps the default.

**File format.** One `uint8 skybox_stars` (1 or 0) is appended after the skybox block, as the last field of the file, always written (also when `skybox_face_size` is 0). `loadMap` reads it as `!= 0`. A file baked before this change is one byte short and fails with the existing `"LoadMap: read error"`; no reader for the old layout. Update the layout comment in `map_data.cpp`.

**Manifest.** `skybox.stars`: optional bool, default true; any other JSON type fails like every `optBool` key. `serializeManifest` emits `"stars": false` only when false (the convention of `yaw_deg` and `ground_relative`). `bakeMap` copies `spec.skybox->stars` to `map.skybox.stars` after `bakeSkybox`; without `spec.skybox` it stays true.

**Render rule.** `render/sky.hpp` replaces `drawsStarsAndSkybox` by two predicates; the call site becomes:

```cpp
if (render::drawsSkybox(*m_map) && m_skybox) m_skybox->render(cmd, pass, skybox_view, proj);
if (render::drawsStars(*m_map)) m_star->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z);
```

The skybox stays first. `sky_test.cc` calls the removed function: replace those two calls so the tree builds (`drawsStarsAndSkybox(x)` by `drawsStars(x)`); new cases are the tester's.

**Editor.** In `editor.js`, inside the existing `if (state.model.skybox) { ... }` block after the `yaw_deg` field: `addCheckboxField("skybox stars", state.model.skybox.stars !== false, ...)`; the commit writes `stars: false` when unchecked and removes the key when checked, so a default sky serializes as before.

**Shipped maps** (developer's decision: every day and overcast sky). Add `"stars": false` to the `skybox` object of these eleven manifests, in the file's own formatting:
`rolling_hills`, `dangerous_crossing_t2`, `dangerous_crossing_t1`, `dangerous_crossing_ta`, `katabatic_ta`, `drydock_ta`, `raindance_t2`, `raindance_t1`, `raindance_ta`, `riverdance_t2` (each `maps/<name>_source/<name>.json`), and `rabbit_hole` through its generator: add `"stars": False` to the `skybox` dict in `gen_rabbit_hole.py`, then run `python3 maps/rabbit_hole_source/gen_rabbit_hole.py` and commit what it writes (never hand-edit `rabbit_hole.json`).
Unchanged: `katabatic_t2` (night), `arx_novena_ta` (dusk), `skatepark` (smoky grey), and every map without a skybox.

**README** (`maps/tools/README.md`): the `skybox` manifest bullet becomes "`skybox` (`equirect` path relative to the source directory, `face_size`, `yaw_deg`, `stars`: false leaves the star field out, default true)"; "Hand-edited content" gets one item: "`\"stars\": false` on the day and overcast skies"; the `gen_sky.py` paragraph's "stars are drawn by `render/star_renderer.hpp`" gets "unless the manifest's `skybox.stars` is false".

No config key, binding or wire change. No numbers.

### Public API sketch

```cpp
// src/unbound/world/map_data.hpp

/// \brief A map's sky: an optional baked cubemap and what the 3D view draws over it.
/// \detail Six square RGBA8 faces in SDL_GPU layer order +X,-X,+Y,-Y,+Z,-Z, z-up world (+Z face is
///   the zenith). `face_size == 0` means the map has no skybox and `rgba` is empty. `stars` says
///   whether the 3D view draws its fixed star field over this sky; it is true for a default
///   `Skybox` and independent of `face_size`. `saveMap` and `loadMap` keep all three: a loaded
///   map's `skybox.stars` equals the saved map's, with and without faces.
struct Skybox {
    std::uint32_t face_size = 0;
    std::vector<std::uint8_t> rgba;
    bool stars = true;
};
```

```cpp
// src/unbound/world/map_compile_lib.hpp

/// \brief The manifest's `skybox` object.
/// \detail `stars` is the key `skybox.stars`: absent means true; a value that is not a JSON bool
///   makes `parseManifest` throw. `serializeManifest` writes `"stars": false` when it is false and
///   no `stars` key when it is true, so `parseManifest(serializeManifest(spec))` keeps it.
///   `bakeMap` copies it to `GameMap::skybox.stars`; a spec without a skybox bakes
///   `skybox.stars == true`.
struct SkyboxSource {
    std::string equirect_path;  // resolved relative to the manifest's directory
    std::uint32_t face_size = 512;
    double yaw_deg = 0.0;
    bool stars = true;
};
```

```cpp
// src/unbound/render/sky.hpp

/// \brief Whether the 3D frame draws `map`'s skybox: true iff `map.sky_color` is empty.
/// \detail Says nothing about whether the map has baked faces; the caller draws only when it
///   holds a skybox renderer.
[[nodiscard]] bool drawsSkybox(GameMap const& map);

/// \brief Whether the 3D frame draws the star field for `map`: true iff `map.sky_color` is empty
///   and `map.skybox.stars` is true.
/// \detail Independent of `map.skybox.face_size`: a map without a skybox and without a sky colour
///   draws stars.
[[nodiscard]] bool drawsStars(GameMap const& map);
```

`drawsStarsAndSkybox` is removed. `skyClearColor` is unchanged.

### Blast radius

- `src/unbound/world/map_data.hpp`, target `//src/unbound/world`: 584 of the tree's 1275 targets depend on it. The edit is one defaulted member appended to `Skybox` (no `Skybox{...}` aggregate initializer exists in `src/` or `tools/`), in sequencing step 1, alone with the file format.
- `src/unbound/world/map_compile_lib.hpp`, target `//src/unbound/world:map_compile_lib`: 114 dependents (every map bake).
- `src/unbound/render/sky.hpp`, target `//src/unbound/render:sky`: 11 dependents.
- Size: 7 code files (`map_data.hpp/.cpp`, `map_compile_lib.hpp/.cpp`, `sky.hpp/.cpp`, `renderer3d_impl.cpp`) plus the two existing call lines in `sky_test.cc`, `editor.js`, the README, `gen_rabbit_hole.py` and eleven one-line manifest edits; modules `world` and `render` plus `maps/`. The file count is over a dozen only through the one-key manifest edits. About 70 coder turns.

### Derived data

- Every baked `.fpsmap` changes (one more byte); all are build products and rebake with the build. A hand-copied `.fpsmap` outside `bazel-bin` (the `cp -f bazel-bin/maps/*.fpsmap maps/` of some playtest steps) must be copied again; an old one fails to load with "read error".
- `maps/rabbit_hole_source/rabbit_hole.json`: regenerated by its script in this plan.
- Replays, snapshots, the kernel hash, hold tables, STATUS's version block: untouched (the map file is not on the wire and the sim does not read `Skybox`).

## Acceptance criteria

- `loadMap(saveMap(map))` keeps `skybox.stars` for true and false, with and without faces (tester's cases in `map_data_test`).
- A manifest with `"skybox": {"equirect": ..., "stars": false}` parses to `spec.skybox->stars == false` and bakes `map.skybox.stars == false`; without the key both are true; `"stars": 1` is rejected.
- `drawsStars` is false for a map with a sky colour, false for `skybox.stars == false`, true otherwise; `drawsSkybox` ignores `skybox.stars`.
- `grep -rn "drawsStarsAndSkybox" src tools` prints nothing.
- `grep -l '"stars": false' maps/*_source/*.json` lists exactly the eleven manifests named under Design.
- `bazel test //maps:rabbit_hole_gen_check_test //src/unbound/world/... //src/unbound/render:sky_test` passes; `bazel build //maps:all` bakes every map.
- The layout comment in `map_data.cpp` names `skybox_stars` as the last field.
- `maps/tools/README.md` documents `stars` in the `skybox` bullet and under "Hand-edited content".
- Opening a map with a skybox in the editor shows a "skybox stars" checkbox; saving with it unchecked writes `"stars": false`, saving with it checked writes no `stars` key (playtest step, the editor has no test harness).

## Test contract

- `saveMap` / `loadMap` (`map_data_test`): classes `stars` true and false, each with `face_size == 0` and with faces; assert the loaded `skybox.stars`, and that faces and `face_size` still round-trip beside it.
- `parseManifest` (`map_compile_test`): `stars` absent (true), `true`, `false`; a non-bool value throws; `stars` without `equirect` still throws for the missing `equirect`.
- `serializeManifest`: a spec with `stars == false` re-parses to false; a spec with `stars == true` serializes without the substring `"stars"`.
- `bakeMap`: the baked map's `skybox.stars` equals the spec's; a spec without a skybox bakes true.
- `drawsStars` / `drawsSkybox` (`sky_test`): the four combinations of sky colour set or empty and `stars` true or false; `drawsStars` does not depend on `face_size`.
- Smoke: parse a manifest with `"stars": false`, bake it with a small sky image, `saveMap`, `loadMap`, and assert `drawsStars` is false and `drawsSkybox` is true on the loaded map.
- Must not be tested: which shipped maps carry the key (a catalogue), the byte offset of the new field, star count or appearance, the editor.

## Playtest steps

- P-REN-66 Stars only at night (`./play --host`, 3D, look at the sky on each map):
  - `/force map rabbit_hole`, then `katabatic_ta`, `dangerous_crossing_t2`, `raindance_t2`: no white points anywhere in the sky. Wrong: stars over the blue or grey sky.
  - `/force map katabatic_t2`, then `arx_novena_ta`, `skatepark`, `testbed` (`/dev_test_map testbed`): stars as before. Over-corrected: no stars on a night map or on a map without a skybox.
- P-MAP-38 Editor star switch (`./run_map_editor`, open `rabbit_hole`): the map panel shows "skybox stars" unchecked; check it, Save: `rabbit_hole.json` has no `stars` key; uncheck, Save: `"stars": false` is back. Revert the file afterwards (`git checkout maps/rabbit_hole_source`).

## Sequencing

1. `map_data.hpp` / `map_data.cpp`: the `Skybox::stars` member, `saveMap`, `loadMap`, the layout comment. Builds and tests green on its own (every map bakes with `stars` true). This is the only step that touches the header most of the tree includes.
2. `map_compile_lib.hpp` / `.cpp`: `SkyboxSource::stars`, `parseSkybox`, `serializeManifest`, `bakeMap`.
3. `render/sky.hpp` / `.cpp`, the call site in `renderer3d_impl.cpp`, the two renamed calls in `sky_test.cc`. One commit (the old function goes with its last caller).
4. `gen_rabbit_hole.py` plus its regenerated manifest; the ten hand-edited manifests. Needs step 2 (the compiler rejects the key before it).
5. `editor.js`; the README.

Run after `PLAN-maps-housekeeping` (both edit `maps/tools/README.md` and `map_compile_lib.cpp`), not beside it. `PLAN-sky-sun` comes after this plan. Independent of `PLAN-py-init-warning`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Eleven maps: counted from the list.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result. (None in this plan.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
