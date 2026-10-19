# PLAN-improve-viewer: a lit stage for the scene and model viewers (grey pillar on mossy hills under a grey sky); the model viewer picks suit, weapons, weapon in hand, team and CORE/DEEP flag directly

Status: ready
High pair: no (one procedural presentation map, one render-only sky colour, a model-shot spec rework, one panel tab)
Backlog source: the developer's request in the planning session (2026-10-19), quoted:
> The default scene of the scene viewer (and model viewer) shall change to not primarily show grid lines and a model in the dark.
> * Model stands on bright neutral gray pillar (radius 110% of heavy capsule
> * The pillar stands 1m heigh on some moss-green slightly rolling hills, the area is big enough to NOT render any grid lines from any typical view port.
> * The sky uses the a dark neutral gray.
> * The model viewer is changed to instead of using the existing load outs, allow the user to chose suit, weapons etc. (Like loadout screen), and tick which of the weapons is in hand
> * Flag shall not be team 1 and 2 but CORE and DEEP
> * TEAM is missing from the selection (for the base color)

Concept sources: none (developer tooling). Team names from `src/unbound/world/team_palette.hpp` `k_team_names` ("CORE", "DEEP").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Decisions (planner, from the request)

- V1 **One stage map**, `viewerStageMap()`, built in code like `flatGroundMap()` (no asset, no `.fpsmap`). It is the default map of the scene viewer, `scene_trace` and the model shot. The old floor stays reachable as `--map flat` (scene viewer, scene trace).
- V2 **The pillar.** A `k_frustum` structure with equal radii (a cylinder) on the vertical through the origin:
  - radius 770 mm, 110 % of the heavy's 700 mm capsule radius, read from `suit::describe(k_heavy).radius` (not restated);
  - top at z = 1 000 mm, 1 m above the ground at the origin, which is 0 by construction (V3);
  - bottom at z = −500 mm, sunk into the ground so no seam shows where the hills dip.
  - Style: fill bright neutral grey `{0.82, 0.82, 0.82, 1}`, grid and outline alpha 0 (no lines on the pillar).
  - The model's feet stand on its top: `spawnSurfaceHeight(stage, 0, 0)` is 1 000 mm (frustum tops count there).
- V3 **The hills.** One terrain layer, 1 000 m × 1 000 m centred on the origin, 5 m cells (201 × 201 grid points). Heights (mm), with `x, y` in mm:
  `h(x, y) = 600·(cos(2πx/80 000)·cos(2πy/64 000) − 1) + 200·(cos(2π(x + y)/37 000) − 1)`.
  - So 0 at the origin, between −1 600 and 0 elsewhere: "slightly rolling", with crests and dips 20–40 m apart.
  - Normals are the analytic gradient's unit normal.
  - Style: fill moss green `{0.33, 0.42, 0.20, 1}`, grid alpha 0, height lines alpha 0. The terrain shader's key light still shapes the hills.
- V4 **No grid lines from typical views.**
  - The terrain and the pillar draw no lines (V2, V3 styles).
  - The play-bounds grid fades in only within `k_bounds_fade_start_mm` (20 m) of the camera, and the map's edge is 500 m from the model, so no camera within 400 m of the model sees it. Typical viewer cameras are within 15 m.
  - Nothing else in the stage draws lines.
- V5 **The sky.** `GameMap::sky_color` (`std::optional<LayerRgba>`, render-only, not part of the `.fpsmap` format: `loadMap` leaves it nullopt, so every shipped map draws as today). The stage sets dark neutral grey `{0.16, 0.16, 0.16, 1}`. With a sky colour the 3D renderer clears to it and draws neither stars nor the skybox; without one it clears to today's `{20, 20, 30}/255` and draws both as now. The 2D renderer is unchanged.
- V6 **The model viewer chooses the loadout like the loadout card.** The spec's `loadout` key (a saved loadout index) is replaced by the loadout card's own fields, with the same tokens the `loadouts` config domain uses: `melee`, `weapon_1`..`weapon_4`, `arm_item`, `grenade_chassis`, `grenade_payload`, `arm_weapon`. They are resolved through the same mapping and sanitising as `loadoutFromConfig`, so the result always satisfies `validateLoadout`.
- V7 **"In hand"** is a key `in_hand` = `default | melee | weapon_1..weapon_4 | arm` that becomes `slots.current`. `default` is `defaultSpawnSlot` of the loadout. A named slot that is empty after sanitising, or `arm` while the arm item is not `k_weapon`, or `arm` with a flag, is a bad spec (exit 2, message below).
- V8 **Team and flag by name.**
  - `team = none | core | deep` sets the agent's `team_id` (0, 1, 2). Its armour base colour then comes from the palette's team role as the game draws that team to a spectator. The body and effect colour pickers keep feeding the player and effect roles as today.
  - `flag = none | core | deep` replaces `0 | 1 | 2`.
  - The panel labels read `k_team_names` ("CORE", "DEEP").
- V9 No back-compat: the old `loadout` key and numeric `flag` values are unknown or invalid (no readers of old specs exist; the panel is the only writer).

## Goal

Viewer pictures (art critic shots, the configure page's model tab) show the suit as a person would judge it: lit, standing on a clean plinth on mossy ground under a neutral sky, instead of a dark figure on a blue-black void criss-crossed by grid lines. The model tab becomes a real outfitting tool: any suit, any legal combination of weapons and arm item, the gun in hand, the team's armour colour and a CORE or DEEP flag, without first saving a loadout.

## Scope

- In:
  - `viewerStageMap()` (`src/unbound/world/viewer_stage.hpp/.cpp`); `GameMap::sky_color`; the renderer's sky rule (V5) through a pure helper.
  - Scene viewer and `scene_trace`: the stage as default, `--map flat` for the old floor; tests that rely on the flat floor switched to `--map flat`.
  - Model shot: the stage; feet on the pillar; the new spec keys (V6–V8); `buildModelShotWorld` from them.
  - The configure page's model tab: suit plus the loadout card's rows (filtered like the card), an "in hand" radio per slot row, team and flag selects with CORE/DEEP.
- Out:
  - Shipped maps, the game's own sky, the 2D renderer, lighting changes (issue 26-07-16-00), a pillar mesh or texture.
  - Saving a loadout from the model tab; copying a saved loadout into it.
  - Scene viewer agents' team colours (already a `--agent team=` key).

## Current state

- `src/unbound/world/flat_map.hpp` `flatGroundMap()`: 16 m × 16 m flat floor, 2 m cells, default layer style (grid lines at alpha 0.20, height lines at 0.30). `testing::flatFloor()` wraps it (`src/unbound/testing/map_fixtures.hpp:116`).
- Scene viewer: `resolveMap` (`tools/scene_viewer/scene_viewer.cpp:98`) returns `flatFloor()` for an empty `map_name`. `scene_trace.cpp:34` does the same. `scene_script.cpp:441` maps `--map flat` to the empty name. The `map_name` doc is at `scene_script.hpp:200`. The ego spawns on the surface at its spawn point; `--spawn air` = 10 m up.
- Model shot (`src/unbound/app/model_shot.hpp/.cpp`):
  - `buildModelShotWorld(spec, config)`: one agent, id 1, team 0, feet exactly on z = 0 of `flatGroundMap()` via `makeSpawnStateOnSurface`. The loadout is `defaultLoadout(spec.suit)` or `loadoutFromConfig(config, spec.loadout)`, whose suit wins. `flag_team` 1/2 gives a carried flag.
  - The palette is `buildColorPalette(ColorSettings{}, ColorViewer{nullopt, k_spectator_team})`; `ego_player`/`ego_effect` come from the spec's colours.
- Spec (`src/unbound/serve/model_shot_spec.hpp/.cpp`): the key table (suit, suit_model, mesh_armor, loadout, flag, body_color, effect_color, look_yaw, look_pitch, camera_at, look_at, settle_ms), `parseModelShotText`, `modelShotArgs` (24 tokens), `parseModelShotArgs`. Tests: `model_shot_spec_test.cc`, `model_shot_test.cc`, `config_server_test.cc`.
- Panel (`src/unbound/serve/config_server.cpp`):
  - the model tab's HTML at `:280-314`; `fillModelLoadouts`, `modelLoadoutChanged`, `modelSpecText`, `renderModel` at `:2382-2460`; POST `/model_view`;
  - the loadout card's JS (`loadLoadoutTables`, `loadoutCapacityHolds`, `loadoutWeaponOptionsForPosition`, `loadoutArmWeaponOptions`, `loadoutSelectRow`, `renderLoadoutCard` at `:1495-1810`) reads `GET /loadout_tables`.
- Loadout tokens: `src/unbound/shell/loadout_config.hpp` `loadoutFromConfig(config, i)` (suit, melee, weapon_1..4, grenade_chassis, grenade_payload, arm_item, arm_weapon → `armThrowFromNames`, `armItemFromToken`, `sanitizeLoadout`).
- Renderer: `renderer3d_impl.cpp:1557` clears to `{20, 20, 30}/255`, then draws the skybox (if any) and the stars (`m_star`) every frame. The bounds grid fades within 20 m (`render/bounds_grid_tuning.hpp`).
- Styles: `LayerStyle {fill, grid, height_line}` (`unbound/structure/layer_style.hpp`), `StructureStyle {fill, grid, outline}` (`unbound/structure/structure_style.hpp`); per-structure style overrides exist on `StructurePrimitive`. `spawnSurfaceHeight` (`src/unbound/world/map_data.hpp:209`) counts frustum tops.
- STATUS: "Browser panel ... model (renders one suit via the client child `--model-shot ...`)", "Scene viewer ...". Playtest steps P-CFG-16/17 cover the model tab.

## Design

### 1. Stage map (`src/unbound/world/viewer_stage.hpp/.cpp`, in `//src/unbound/world`)

- `viewerStageMap()` per V2, V3, V5:
  - `width_m = depth_m = 1000`, `cell_size_m = 5`, one layer of 201 × 201 points with V3's heights and normals and V3's style;
  - one structure (the pillar, V2) with its per-structure style;
  - `sky_color` set;
  - no regions, zones, spawn zones or objectives; play bounds absent (the whole extent); region index built.
- Constants beside it: `k_stage_pillar_height_mm = 1000`, `k_stage_pillar_radius_share = 11/10`, `k_stage_pillar_sink_mm = 500`, `k_stage_extent_m = 1000`, `k_stage_cell_m = 5`, the colours.
- `stageGroundHeightMm(x_mm, y_mm)`: V3's `h`, exposed for tests and the normals.
- `flatGroundMap()` is unchanged (tests and physics fixtures keep it).

### 2. Sky (`src/unbound/world/map_data.hpp`, `src/unbound/render`)

- `GameMap::sky_color` (`std::optional<LayerRgba>`), documented as render-only and outside the map file format.
- `render/sky.hpp` (new, pure): `skyClearColor(map)` (the sky colour or `{20, 20, 30, 255}/255`) and `drawsStarsAndSkybox(map)` (true iff no sky colour). `renderer3d_impl.cpp` reads both; the frame's map is the one it already holds.

### 3. Scene viewer and trace (`tools/scene_viewer`)

- `resolveMap`: empty `map_name` → `viewerStageMap()`; `"flat"` → `flatFloor()`; otherwise as today. `scene_script.cpp:441` keeps `"flat"` as its own name instead of mapping it to empty. The same in `scene_trace.cpp`.
- `scene_script.hpp`'s `map_name` doc and the `--map` grammar line state the three cases.
- Every test or smoke whose expectations assume the flat floor (heights at z = 0, the 16 m extent, the old spawn height) sets `map_name = "flat"` / `--map flat`. The coder lists them in the run log. Scene scripts are not edited: they are meant to pick up the stage.

### 4. Model shot spec (`src/unbound/serve/model_shot_spec.hpp/.cpp`)

The key table becomes:

```
key              value                                                     default
suit             light | medium | heavy                                    medium
suit_model       capsule | body | mesh                                     mesh
mesh_armor       on | off                                                  on
melee            a token: [a-z0-9_]+                                       default
weapon_1..4      a token: [a-z0-9_]+                                       default
arm_item         a token: [a-z0-9_]+                                       default
grenade_chassis  a token: [a-z0-9_]+                                       default
grenade_payload  a token: [a-z0-9_]+                                       default
arm_weapon       a token: [a-z0-9_]+                                       default
in_hand          default | melee | weapon_1 | weapon_2 | weapon_3 | weapon_4 | arm   default
team             none | core | deep                                        none
flag             none | core | deep                                        none
body_color       RRGGBB or #RRGGBB                                         FFFFFF
effect_color     RRGGBB or #RRGGBB                                         00FFFF
look_yaw         degrees, finite                                           0
look_pitch       degrees, finite, in [-89, 89]                             0
camera_at        a,b,c mm in the body frame                                0,3500,1600
look_at          a,b,c mm in the body frame                                0,0,1500
settle_ms        integer in [0, 5000], a multiple of 10                    1000
```

- Rules:
  - A loadout token of `default` means "the suit default's value for this field". The loadout tokens are only syntax-checked here; their meaning is the game's (§5), because serve does not depend on the weapon tables.
  - `modelShotArgs` emits every key in table order (38 tokens).
  - The parse error strings are unchanged in form.
  - `loadout` is now an unknown key; `flag 1` is an invalid flag.

### 5. Model shot world (`src/unbound/app/model_shot.hpp/.cpp`, `src/unbound/shell/loadout_config.hpp`)

- `loadout_config.hpp` gains `LoadoutTokens {suit, melee, weapon_1..4, grenade_chassis, grenade_payload, arm_item, arm_weapon}` (strings) and `loadoutFromTokens(tokens)`: exactly `loadoutFromConfig`'s mapping and `sanitizeLoadout`. `loadoutFromConfig` becomes "read the tokens of loadout `i`, then `loadoutFromTokens`" (behaviour unchanged).
- `buildModelShotWorld(spec)`:
  - the map is `viewerStageMap()`;
  - the loadout is `loadoutFromTokens` of the spec's tokens, each `default` replaced by `loadoutToConfig`'s token for `defaultLoadout(spec.suit)`'s field;
  - `slots.current` from `in_hand` (V7);
  - `team_id` from `team`, the flag from `flag` (V8);
  - feet on `spawnSurfaceHeight(stage, 0, 0)` (the pillar top).
  - The `config` parameter goes away; no saved loadout is read.
- `modelShotSpecError(spec)` (new): the V7 conflicts as messages "in_hand names an empty slot" and "in_hand arm needs an arm weapon and no flag". `runModelShot` prints "model-shot: <message>" and exits 2 before opening a window.
- The palette: unchanged call. With `team` set, the agent's `team_id` makes the palette's team role its armour base (V8).

### 6. Panel (`config_server.cpp`, model tab)

- Rows, top to bottom:
  - suit;
  - melee, weapon 1..4, arm item, grenade chassis, grenade payload, arm weapon, each built with the loadout card's own helpers (`loadoutSelectRow`, `loadoutWeaponOptionsForPosition`, `loadoutArmWeaponOptions`, `loadoutCapacityHolds`) so the options are exactly the card's for the chosen suit;
  - next to each of melee, weapon 1..4 and arm weapon, a radio `in hand` (one group). The arm weapon's radio is enabled only while the arm item is `weapon` and no flag is chosen. Choosing a slot that becomes empty moves the tick to the default slot.
  - Then team (`none`, `CORE`, `DEEP`), flag (`none`, `CORE`, `DEEP`), and the existing model, colour, look, camera and settle rows.
- Changing the suit resets every loadout row to that suit's default (from a new `default_loadout` object per suit in `/loadout_tables`' JSON: `loadoutTokens(defaultLoadout(suit))`, keyed by the spec's token names; the endpoint has none today) and the tick to the default slot.
- `fillModelLoadouts`/`modelLoadoutChanged` and the saved-loadout select are removed. `modelSpecText` writes the new keys.
- The team and flag labels come from one JS table mirroring `k_team_names[1..2]`; values `core`/`deep`.

### Public API sketch

```cpp
// src/unbound/world/viewer_stage.hpp
/// \brief The viewers' stage: moss-green rolling hills `width_m = depth_m = 1000` (5 m cells,
///   201 x 201 points, centred on the origin, heights `stageGroundHeightMm`, grid and height
///   lines alpha 0), one grey cylinder (`k_frustum`, both radii `11/10 *
///   suit::describe(k_heavy).radius`, from z = -500 to z = 1000 mm, grid and outline alpha 0) on
///   the vertical through the origin, and a dark grey `sky_color`. No regions, zones or
///   objectives. `spawnSurfaceHeight(map, 0, 0) == 1000 mm`; the ground under the pillar's rim
///   lies within [-500, 0] mm. Deterministic, pure.
[[nodiscard]] GameMap viewerStageMap();
/// \brief The stage ground height (mm) at (`x_mm`, `y_mm`): `600 (cos(2 pi x / 80000) cos(2 pi y
///   / 64000) - 1) + 200 (cos(2 pi (x + y) / 37000) - 1)`; 0 at the origin, in [-1600, 0]
///   everywhere. Pure.
[[nodiscard]] double stageGroundHeightMm(double x_mm, double y_mm);

// src/unbound/world/map_data.hpp
// GameMap: (changed) gains `std::optional<LayerRgba> sky_color;  ///< render-only: the 3D sky as
//   one colour (no stars, no skybox); not in the map file format (loadMap leaves it empty)`.

// src/unbound/render/sky.hpp
/// \brief The 3D frame's clear colour for `map`: its `sky_color`, else {20, 20, 30, 255} / 255.
[[nodiscard]] SDL_FColor skyClearColor(GameMap const& map);
/// \brief Whether the 3D frame draws the stars and the skybox for `map`: iff `sky_color` is
///   empty.
[[nodiscard]] bool drawsStarsAndSkybox(GameMap const& map);

// src/unbound/shell/loadout_config.hpp
/// \brief A loadout's config tokens (the `loadouts` domain's per-loadout fields).
struct LoadoutTokens { std::string suit, melee, weapon_1, weapon_2, weapon_3, weapon_4,
    grenade_chassis, grenade_payload, arm_item, arm_weapon; };
/// \brief `tokens` as the sim's `Loadout`, by exactly `loadoutFromConfig`'s mapping and
///   `sanitizeLoadout` (unknown tokens read as documented there); always satisfies
///   `validateLoadout`. Pure.
[[nodiscard]] Loadout loadoutFromTokens(LoadoutTokens const& tokens);
/// \brief `loadout`'s tokens, as `loadoutToConfig` writes them; `loadoutFromTokens` of the
///   result is `loadout` for every loadout satisfying `validateLoadout`. Pure.
[[nodiscard]] LoadoutTokens loadoutTokens(Loadout const& loadout);
// loadoutFromConfig: (changed implementation only) reads the tokens, then loadoutFromTokens.

// src/unbound/serve/model_shot_spec.hpp
/// \brief A slot named by `in_hand`.
enum class ModelInHand : U8 { k_default, k_melee, k_weapon_1, k_weapon_2, k_weapon_3,
    k_weapon_4, k_arm };
// ModelShotSpec: (changed) `loadout` removed; gains `std::array<std::string, 9> loadout_tokens`
//   (melee, weapon_1..4, arm_item, grenade_chassis, grenade_payload, arm_weapon; each "default"
//   unless given), `ModelInHand in_hand`, `U8 team` (0 none, 1 core, 2 deep); `flag_team` keeps
//   0/1/2 but is parsed from none/core/deep. The key table and parse rules as Design §4.

// src/unbound/app/model_shot.hpp
/// \brief (changed) The world a model shot draws, on `viewerStageMap()`: one agent (id 1, team
///   `spec.team`) standing on the pillar top (`spawnSurfaceHeight(stage, 0, 0)`), its loadout
///   `loadoutFromTokens` of the spec's tokens with every "default" taken from
///   `loadoutTokens(defaultLoadout(spec.suit))` and the suit `spec.suit`, `slots.current` the
///   `in_hand` slot (`defaultSpawnSlot` for `k_default`), spawn hold cleared, the look and aim as
///   before, a carried flag of `spec.flag_team` when non-zero (arm item `k_flag`), free heading.
///   Tick 0. Pure.
/// \pre `modelShotSpecError(spec)` is empty.
[[nodiscard]] WorldState buildModelShotWorld(ModelShotSpec const& spec);
/// \brief The spec's conflicts the parser cannot see: "in_hand names an empty slot" when the
///   `in_hand` slot of the resolved loadout is `k_none`; "in_hand arm needs an arm weapon and no
///   flag" when `in_hand` is `k_arm` and the resolved arm item is not `k_weapon` or `flag_team` is
///   non-zero; empty otherwise. Pure.
[[nodiscard]] std::string modelShotSpecError(ModelShotSpec const& spec);
// runModelShot: (changed) exit 2 with "model-shot: <modelShotSpecError>" before any window.
```

## Acceptance criteria

- A1 With no `--map`, the scene viewer, `scene_trace` and the model shot draw on `viewerStageMap()`: the suit stands on a bright grey cylinder 1 m above mossy, gently rolling ground under a flat dark grey sky. No grid, height or bounds lines and no stars are visible from any camera within 15 m of the model, at 1280×720 and 1920×1080.
- A2 `--map flat` gives today's flat floor picture; named maps are unchanged; every shipped map draws its sky, stars and skybox as before (`sky_color` empty).
- A3 The pillar's radius is 11/10 of the heavy capsule's; its top is 1 000 mm above the ground at the origin; a spawn at the origin stands on it.
- A4 The model shot's spec has the keys of Design §4 and no `loadout` key; the agent wears exactly the resolved loadout with the `in_hand` slot current; V7's conflicts exit 2 with their messages.
- A5 `team = core|deep` gives the agent that team and the armour that team's base colour; `flag = core|deep` gives that team's carried flag; the panel shows "CORE" and "DEEP".
- A6 The model tab offers the loadout card's rows and filters for the chosen suit, an in-hand radio, team and flag; its Render posts the new spec; the saved-loadout select is gone.
- A7 `loadoutFromConfig` behaves exactly as before (its tests pass unedited).
- A8 `tools/run_tests.sh`, `scripts/unused_deps.py --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

- `stageGroundHeightMm`: 0 at the origin; within [−1 600, 0] on a grid of samples; symmetric under `(x, y) → (−x, −y)`.
- `viewerStageMap`:
  - extent 1 000 m, 201 × 201 points, heights equal `stageGroundHeightMm` at the grid points, unit normals;
  - one `k_frustum` structure, equal radii `11/10` of the heavy's capsule radius, top 1 000 mm, bottom −500 mm, on the origin;
  - `spawnSurfaceHeight(map, 0, 0)` = 1 000 mm; at 50 m from the origin it equals the ground;
  - layer and structure line alphas 0; `sky_color` engaged; deterministic (two calls equal).
- `skyClearColor`, `drawsStarsAndSkybox`: with and without a sky colour.
- `loadMap` of a shipped map: `sky_color` empty.
- Scene script: `--map` absent → empty name (stage); `--map flat` → `"flat"`; `resolveMap` per case (by the extent and the structure count).
- `loadoutFromTokens`, `loadoutTokens`: round-trip for every suit's default and for a sample of valid loadouts; unknown tokens repaired as `loadoutFromConfig` documents; `loadoutFromConfig` equals `loadoutFromTokens` of the same fields.
- Spec:
  - every key's valid and invalid values;
  - `loadout` unknown; `flag 1` invalid;
  - `in_hand` and `team` values; `default` tokens;
  - `modelShotArgs` ↔ `parseModelShotArgs` round-trip (38 tokens); duplicate and missing keys as before.
- `buildModelShotWorld`:
  - the stage; feet at the pillar top;
  - the resolved loadout (defaults filled per suit); `slots.current` per `in_hand` (and `defaultSpawnSlot` for `default`);
  - `team_id` per `team`; the flag per `flag`.
- `modelShotSpecError`: each conflict and the clean case.
- `/model_view`: a spec with an unknown key is refused as today; a valid new spec renders (the existing endpoint test, with the new keys). `/loadout_tables`: every suit carries `default_loadout`, equal to `loadoutTokens(defaultLoadout(suit))`.
- Smoke: `runModelShot` with a heavy, a chaingun L in `weapon_4` in hand, team deep, flag core writes a PNG (skipped without a GPU, as the existing smoke is).
- Must not be tested: the colours' exact values, the hill amplitudes beyond the stated range, pixel content.

## Playtest steps

1. `./play --configure`, model tab: render the default (medium, defaults).
   - Correct: the suit stands on a light grey round plinth, green hills behind and below, dark grey sky, no lines anywhere, the suit clearly lit.
   - Wrong: grid lines on the ground or the plinth, stars, a blue-black sky, the suit's feet in or above the plinth.
2. Heavy: put a chaingun L in a slot and tick it as in hand; render. Then tick the railgun in the arm slot.
   - Correct: the ticked gun is the held one; the others are stowed.
3. Team CORE, then DEEP, flag CORE and DEEP.
   - Correct: the armour base changes to the team's colour; the flag shows the named team.
4. The selectable options per slot match the loadouts tab's card for the same suit.
5. Run any scene script without `--map` (e.g. `tools/scene_viewer/scenes/body_a_three_suits.sh`).
   - Correct: the same stage in every shot; no visible map edge or grid from the scripted cameras. Report any script whose camera now looks wrong on the pillar.

## Sequencing

1. **Map and sky (green).** `GameMap::sky_color`; `viewerStageMap`, `stageGroundHeightMm`; `render/sky.hpp` and its use in the 3D renderer; tests.
2. **Scene viewer and trace (green).** `resolveMap` in both tools; the `flat` name; the flat-floor tests switched to `--map flat` (listed in the run log).
3. **Loadout tokens (green).** `LoadoutTokens`, `loadoutFromTokens`, `loadoutTokens`; `loadoutFromConfig` over them; tests.
4. **Model shot (green).** The spec keys, `buildModelShotWorld` on the stage, `modelShotSpecError`, `runModelShot`; tests.
5. **Panel (green).** The model tab rework; `/loadout_tables`' per-suit `default_loadout`; the endpoint tests.
6. **Pictures.** Run `body_a_three_suits.sh` and the model tab's presets for the art critic.

Steps 1–2 and 3 are independent; 4 needs 1 and 3; 5 needs 4. Not parallel with plans touching `src/unbound/serve/config_server.cpp`, `src/unbound/app/model_shot.*`, `src/unbound/shell/loadout_config.*`, `tools/scene_viewer/scene_{viewer,trace,script}.*` or `src/unbound/render/renderer3d_impl.cpp`.

Stop conditions:
- (1) More than 20 existing tests depend on the flat default: report the list before switching them, the developer may prefer the stage only for picture runs.
- (2) A scripted camera that sat at ground level now looks into the pillar or the hills (art critic): report the scripts; they are adjusted in a follow-up, not here.

## Out of scope / follow-ups

- Saving the model tab's loadout as a saved loadout; a "copy from saved loadout" button.
- A textured or meshed plinth; ambient occlusion at the plinth's foot; scene lighting (issue 26-07-16-00).
- Moving scene scripts' cameras that the pillar now blocks.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: 110 % of the heavy capsule, 1 m pillar, moss green, dark neutral grey, bright neutral grey, no visible grid lines, CORE/DEEP, team for the base colour;
  - engineering: extent 1 km, 5 m cells, the hill formula and wavelengths, the 0.5 m sink, the colour values, the `default` tokens;
  - inherited: the 20 m bounds-grid fade, today's clear colour.
- [x] No new dependency edge violates MAP.md: `//src/unbound/world` gains the edge to `//unbound/common:suit` for `viewer_stage` (it already depends on `//unbound/common:types`, `:units`, `:vec3`; common sits below world); `render` reads `GameMap` as today; `app` already depends on `shell` and `serve`.
- [x] Simulation invariants hold: the stage is an ordinary map (pure, deterministic); `sky_color` is render-only.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner:
- how many tests assume the flat default (stop condition 1).
