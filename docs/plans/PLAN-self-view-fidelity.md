# PLAN-self-view-fidelity: how much of your own suit first person shows

Status: ready
Pair: normal
Backlog source: docs/backlog/add-self-view-fidelity-config.md
Concept sources: none. No `guidance/` row covers the own-body viewmodel. The closest is `unbound - core features.csv` ",first person shooter with high skill ceiling with focus on...," (first person is the main view). No `guidance/deviation-*.md` touches this.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, quoted in full:

> add self-view fidelity config field:
> - none (not even weapons/utility arm)
> - low (only weapons and utility arm)
> - med (as low + lower arms and hands)
> - high (as med + complete body as from third person)

## Goal

A `graphics` setting `self_view` = `none | low | med | high` chooses how much of the ego's own suit the first-person view draws. It runs from nothing at all (a clean screen) to the whole third-person body under the camera (look down and see your legs, pack and ski board). The default `med` is today's first person, with one change: it now draws the same arm parts (shoulders, upper arms, elbows, forearms, hands) for every suit model, so `mesh` gains the shoulders and upper arms that `body` already draws. Players get a clutter/immersion choice, and the issues about first-person viewmodel clutter (26-09-28-03, 26-09-12-01) get a player-side escape hatch.

## Scope

- In:
  - Leaf header `src/unbound/render/self_view.hpp` (target `//src/unbound/render:self_view`): enum `SelfView`, its token conversions, and the pure gate `selfViewDraws(SelfView, SuitModel)`.
  - `graphics` config field `self_view` (EnumField `none|low|med|high`, default `med`, applies live), written in `configs/default.graphics.cfg`.
  - `FrameScene::self_view`, filled each frame by `shell/frame_assembly.cpp` from the config.
  - A new mesh scope `SuitMeshScope::k_first_person_body` and a new `render::addFirstPersonBody`: the whole suit minus the head, the jaw and the helmet optics.
  - `SuitMeshScope::k_first_person_arms` widens to the five arm-side kinds (`k_shoulder_joint`, `k_upper_arm`, `k_elbow_joint`, `k_forearm`, plus the hands), matching what the mannequin path already draws (developer decision: `med` draws the same parts for every suit model).
  - The 3D backend's ego block in first person draws per `selfViewDraws` (the per-level draw sets are in Design).
  - Scene viewer flag `--self-view none|low|med|high` (default `med`) and one canned script `tools/scene_viewer/scenes/self_view_a_levels.sh`.
- Out (non-goals and follow-ups):
  - A spectator's first-person follow and the kill-cam's killer view keep drawing nothing of the followed body (`insideFollowCamera`), at every level.
  - The third-person, chase, side and override cameras are unchanged at every level. So are the 2D backend and the model shot (`--model-shot`, `ModelShotSpec`): neither has a first-person ego view, and neither gets a `self_view` key.
  - No change to `med` beyond the mesh arm parts: same held items and wrist box, and the same mannequin path.
  - No new art for any level: no near-plane clipping fix and no hiding of the neck or the chest when looking down. Any of those that playtest finds goes to a new issue.
  - No key binding to cycle the level (KEYS.md unchanged).
  - No fixes from the issues the plan touches (26-09-07-00, 26-09-28-03, 26-09-12-01, 26-10-18-11): they stay open and keep their code links.

## Current state

- Ego draw: `src/unbound/render/renderer3d_impl.cpp`, phase `render.ego` (around lines 1512-1605).
  - `s.view_mode != ViewMode::k_first && s.ego_has_body` draws the whole ego: `addSuitBody`, `addContactShadow`, the shield shell capsule, the overcharge outline, `addSkiDish`, `addThrusters`, `addMeleeSwing`, and the spawn-hold shell with its capsule.
  - Then, in every view mode with `s.ego_has_body`, it draws `addWeaponBoxes`, then `addFirstPersonArms` (only when `view_mode == k_first` and `suit_model != k_capsule`), then `addArmWeaponBox`, `addArm` (utility arm), `addHeldPlaceable`, `addHeldThrowable`, `addCarrierArms` (large carrier arm), `addGrappleLine`, and in first person the spawn-hold shell without its capsule.
  - So today's first person draws the held and stowed items, the robot arms, the first-person arms with hands and wrist laser box, the grapple cord and the spawn shell. `med` reproduces that set, with the wider mesh arm parts.
  - Today the two models disagree on the first-person arms: the mannequin path draws `isArmSidePart` (shoulder joint, upper arm, elbow joint, forearm, hand), while the mesh path draws only `firstPersonMeshPart` (elbow joint, forearm) plus the hand boxes. This plan makes the mesh path match the mannequin.
- `src/unbound/render/entity_effects.hpp`:
  - `SuitMeshScope { k_whole, k_first_person_arms }`.
  - `suitMeshDraws(...)` is pure and tested in `entity_effects_test.cc` ("--- suitMeshDraws ---").
  - `addSuitBody` (`k_capsule` / `k_mesh` / `k_body`; the helmet optics via `eyeOrbPosesOn`; the wrist laser box).
  - `addFirstPersonArms`: mesh draws elbow and forearm plus hands; the mannequin draws `isArmSidePart`; both add the wrist laser box.
  - Internals in `entity_effects.cpp`: `firstPersonMeshPart`, `isArmSidePart`, `addMannequinPart`, `addSuitMeshDraws`, `addWristLaserBox`.
- Body parts: `unbound/modelling/suit/body.hpp` `BodyPartKind` (`k_head`, `k_jaw`, `k_neck`, ... `k_backpack`, then the per-side parts).
- Config pattern to copy, `suit_model`:
  - `src/unbound/config/game_config.hpp` (string field with a comment);
  - `src/unbound/config/game_config_fields.cpp` (`EnumField{&GameConfig::suit_model, {"body", "capsule", "mesh"}}`, graphics section, line ~348);
  - `src/unbound/render/suit_model.hpp` (a data leaf with token functions; config and render may not depend on each other, so `src/unbound/app/config_menu_test.cc` keeps the two spellings in step, around line 197);
  - `src/unbound/app/config_menu.cpp` `fieldAppliesLive`, with its doc list in `config_menu.hpp`;
  - `src/unbound/shell/frame_assembly.{hpp,cpp}` `SceneOverlays::suit_model`, filled from `suitModelFromToken(config.suit_model).value_or(...)` and copied to `scene.suit_model`;
  - `src/unbound/render/renderer_api.hpp` `FrameScene::suit_model`.
- `configs/default.graphics.cfg` must list every graphics descriptor key exactly once (`src/unbound/config/default_config_files_test.cc`).
- Scene viewer: `tools/scene_viewer/scene_script.hpp` `SceneScript` (the `--suit-model`, `--body-motion` and `--death-debris` flags are the pattern; parsing in `scene_script.cpp` around line 540); `scene_viewer.cpp` copies them into the scene around line 739; `--camera first` sets `ViewMode::k_first`.
- Dependency allow-list: `scripts/dependency_rules.txt`, with `render` at target granularity (existing: `render:api -> render:suit_model`, `shell -> render:suit_model`, `tools/scene_viewer -> render:suit_model`).
- STATUS.md "Cameras": "first person (follows the posed head; own body hidden except arms/hands)". The orchestrator updates STATUS; the coder does not.
- Issues touched (left open, links kept): 26-09-07-00 (c) first-person arms, 26-09-28-03 viewmodel clutter, 26-09-12-01 viewmodel vs HUD, 26-10-12-01 (no test seam for which suit meshes the entity renderer draws: the reason the renderer gating is tested through `selfViewDraws` and not through draw calls).

## Design

### Levels (developer decisions)

| Level | Ego draws in first person |
|---|---|
| `none` | No own model and no held item. |
| `low` | Held and stowed items plus robot arms: `addWeaponBoxes`, `addArmWeaponBox`, `addArm`, `addCarrierArms`, `addHeldPlaceable`, `addHeldThrowable`. |
| `med` (default) | `low` plus `addFirstPersonArms` (shoulders, upper arms, elbows, forearms, hands, wrist laser box; the same parts for `mesh` and `body`) unless `suit_model == k_capsule`. Today's first person, with the mesh arm parts widened. |
| `high` | `low` plus `addFirstPersonBody` (whole suit minus `k_head`, `k_jaw` and the helmet optics; with hands and wrist laser box) unless `k_capsule`, plus for every suit model `addContactShadow`, `addSkiDish`, `addThrusters`, `addMeleeSwing`, with the arguments the third-person block passes. |

These draw at every level in first person, as today, because they carry game information: `addGrappleLine`, the spawn-hold shell without its capsule (`addSpawnHoldShell(..., /*draw_capsule=*/false)`), the marker beams, the trajectory tubes, the grapple aim and the projectiles.

These never draw in first person at any level, as today: the shield shell capsule, the overcharge outline capsule (the eye sits inside both), the spawn-hold capsule and the helmet optics.

`high` with `k_capsule` draws no suit body, because the eye sits inside the capsule; the rest of `high` draws.

Only the ego's own first-person view reads `self_view`. The condition stays the existing `s.view_mode == ViewMode::k_first` in the ego block. Every other camera and every non-ego agent ignore it.

### Data and gate (new leaf, `render:self_view`)

- `src/unbound/render/self_view.hpp`: header-only, includes `suit_model.hpp`, constexpr functions. The BUILD target is `//src/unbound/render:self_view` (`hdrs = ["self_view.hpp"]`, `deps = [":suit_model"]`, public visibility), plus `:self_view_test`.
- Config and render may not depend on each other, so the config keeps the tokens as plain strings in its EnumField. An app-side test keeps the two spellings in step, as for `suit_model`.

### Renderer

- `renderer3d_impl.cpp` ego block:
  - Compute `render::SelfViewDraws const fp = render::selfViewDraws(s.self_view, s.suit_model);` once.
  - When `s.view_mode == ViewMode::k_first`:
    - `fp.body`: `addFirstPersonBody` inside `beginSuitLighting`/`endSuitLighting`.
    - `fp.body_effects`: `addContactShadow`, `addSkiDish`, `addThrusters`, `addMeleeSwing`, with the third-person block's arguments.
    - `fp.held_items`: gates the six held-item calls.
    - `fp.arms`: gates `addFirstPersonArms`, replacing its current `suit_model != k_capsule` test.
  - Outside first person, every call is unconditional as today.
  - Keep the call order of today's block: body things before held things, and `addFirstPersonArms` between `addWeaponBoxes` and `addArmWeaponBox`.
- `entity_effects.{hpp,cpp}`:
  - Add the enumerator `SuitMeshScope::k_first_person_body`.
  - In `suitMeshDraws`, skip the parts whose kind is `k_head` or `k_jaw` for this scope; everything else follows the `k_whole` rule, hands included.
  - Widen `k_first_person_arms`: delete `firstPersonMeshPart` and filter that scope with the existing `isArmSidePart` instead (move `isArmSidePart` above `suitMeshDraws` in the anonymous namespace if needed). `isArmSidePart` also lists `k_hand`, but `suitMeshDraws` never draws a `k_hand` base mesh, so the hands still come only from the hand boxes.
  - Update the doc of `firstPersonMeshPart`'s caller and of `addFirstPersonArms` (sketch below), and the test helper `isArmPart` in `entity_effects_test.cc` (around line 725) to the four arm kinds.
  - Add `addFirstPersonBody` as sketched below.
- Remote agents, debris, overlays and the 2D backend are unchanged.

### Config, frame and viewer

- `game_config.hpp`, after `first_person_tilt_percent`, add `std::string self_view = "med";`. Its comment:

  > How much of the ego's own suit its first-person view draws (3D only): "none" (nothing, not even held weapons or the robot arms), "low" (held and stowed weapons and items, utility and carrier arm), "med" (as low plus forearms and hands; the default) or "high" (as med with the whole suit as seen from third person except the head; ski board, thrusters and contact shadow too). Any other value is rejected at parse time (the EnumField path). Applies live: a config-menu edit changes the next frame. The tokens are render/self_view.hpp's selfViewFromToken words.
- `game_config_fields.cpp`, right after the `first_person_tilt_percent` entry: `{"self_view", ConfigSection::k_graphics, EnumField{&GameConfig::self_view, {"none", "low", "med", "high"}}}`.
- `configs/default.graphics.cfg`: the line `self_view = med` after `first_person_tilt_percent = 33`.
- `config_menu.cpp` `fieldAppliesLive`: add `field.key == "self_view"`. Add `self_view` to the live list in `config_menu.hpp`'s `fieldAppliesLive` doc, in both places where it names `first_person_tilt_percent`.
- `frame_assembly.hpp`: `SceneOverlays` gets `render::SelfView self_view = render::SelfView::k_med;`.
- `frame_assembly.cpp`: `overlays.self_view = render::selfViewFromToken(config.self_view).value_or(render::SelfView::k_med);` and `scene.self_view = overlays.self_view;`.
- `renderer_api.hpp`: the `FrameScene` field `render::SelfView self_view = render::SelfView::k_med;`, with the doc in the API sketch.
- Scene viewer:
  - `SceneScript::self_view` (default `k_med`) is set by `--self-view <token>`. Any other value is the parse error `"unknown --self-view '<v>'"`; repeated, the last wins.
  - `scene_viewer.cpp` copies it into `scene.self_view` beside `scene.suit_model`.
  - If `scene_script.cpp` has a usage or help text that lists the flags, add the flag there.

### Dependency edges (new; add to `scripts/dependency_rules.txt` next to the matching `render:suit_model` lines)

- `render:self_view -> render:suit_model`
- `render:api -> render:self_view` (FrameScene field)
- `render:backend_3d -> render:self_view` (calls `selfViewDraws`)
- `shell -> render:self_view` (frame_assembly)
- `tools/scene_viewer -> render:self_view`

`app -> *` already covers the app (config_menu_test). Add the matching BUILD deps: `render:api`, `render:backend_3d`, `shell:frame_assembly`, the scene viewer's script/viewer targets that already name `render:suit_model`, and `app:config_menu_test`. `entity_effects` needs no new edge. There are no cycles: `self_view` depends only on `suit_model`.

### Threads

Render thread only. `FrameScene` is built on the frame pump and read by the 3D backend as today. The simulation, the wire and the map format are untouched: no version bumps, and `stepWorld` is unchanged.

### Numbers

None. Four tokens and the default `med` (developer decision: the default keeps today's first person, apart from the mesh arm parts).

### Public API sketch

`src/unbound/render/self_view.hpp`:

```cpp
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "src/unbound/render/suit_model.hpp"

// How much of the ego's own suit its first-person view draws. A data leaf with its token
// conversions and the pure draw gate; the `graphics` config spells the same tokens as its
// `self_view` EnumField choices (config and render may not depend on each other; an app-side
// test keeps the two spellings in step).
namespace unbound::render {

/// \brief How much of the ego's own suit the 3D first-person view draws, from nothing to the
///   whole body. The `graphics` config's `self_view` tokens are "none" | "low" | "med" | "high",
///   in this order. Read only by the ego's own first-person view; every other camera and every
///   other agent ignore it.
enum class SelfView : std::uint8_t { k_none, k_low, k_med, k_high };

/// \brief "none" -> k_none, "low" -> k_low, "med" -> k_med, "high" -> k_high; anything else
///   (case-sensitive, untrimmed, including "" and "medium") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<SelfView> selfViewFromToken(std::string_view token);

/// \brief The token of `view`; inverse of `selfViewFromToken`. Pure. An out-of-range enum value
///   yields "med".
[[nodiscard]] constexpr std::string_view selfViewToken(SelfView view);

/// \brief Which groups of the ego's own draws its first-person view makes.
struct SelfViewDraws {
    /// Held and stowed weapons and items and the robot arms: weapon boxes, the arm-slot weapon,
    /// the utility arm, the large carrier arm, the held placeable and the held throwable.
    bool held_items = false;
    /// The first-person arms (render/entity_effects.hpp `addFirstPersonArms`: shoulders, upper
    /// arms, elbows, forearms, hands, wrist laser box; the same parts in every suit model).
    bool arms = false;
    /// The headless suit body (`addFirstPersonBody`: every part except head and jaw, the hands
    /// and the wrist laser box; no helmet optics).
    bool body = false;
    /// What third person draws around the body: contact shadow, ski board, thrusters, melee
    /// swing.
    bool body_effects = false;
};

/// \brief The draw groups of `view` for suits drawn as `model`. Pure, total over every
///   enumerator pair.
/// \detail
///   - `k_none`: all four false.
///   - `k_low`: `held_items` only.
///   - `k_med`: `held_items`; `arms` iff `model != SuitModel::k_capsule` (a capsule has no arms).
///   - `k_high`: `held_items` and `body_effects`; `body` iff `model != SuitModel::k_capsule` (the
///     eye sits inside the capsule); `arms` false, because the body already contains the
///     forearms and hands.
///   - `held_items` is true for every level but `k_none`. `arms` and `body` are never both true.
///     An out-of-range `view` is treated as `k_med`.
[[nodiscard]] constexpr SelfViewDraws selfViewDraws(SelfView view, SuitModel model);

}  // namespace unbound::render
```

`src/unbound/render/renderer_api.hpp`, `FrameScene`:

```cpp
    /// How much of the ego's own suit its first-person view draws this frame (`graphics` config
    /// `self_view`, applied live; render/self_view.hpp `selfViewDraws`). Read by the 3D backend
    /// only while the ego's own first-person view is active (view_mode k_first, no follow, no
    /// override); third person, chase, spectator follow, kill-cam and the 2D backend ignore it.
    /// The grapple cord, the spawn-hold shell, marker beams and projectiles draw at every level.
    /// Default k_med.
    render::SelfView self_view = render::SelfView::k_med;
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief Which draws `suitMeshDraws` makes: the whole suit, the first-person arms, or the
///   first-person body (the whole suit without head and jaw).
enum class SuitMeshScope : std::uint8_t { k_whole, k_first_person_arms, k_first_person_body };
```

In the `suitMeshDraws` doc, the `k_first_person_arms` sentence becomes the following, and the `k_first_person_body` sentence follows it:

```cpp
///   `k_first_person_arms`: the same rule restricted to the `k_shoulder_joint`, `k_upper_arm`,
///   `k_elbow_joint` and `k_forearm` parts (both sides, base and armour), then the two hands.
///   `k_first_person_body`: the `k_whole` list without the draws on the `k_head` and `k_jaw`
///   parts (base and armour), in the same order, hands included; every other part, the
///   backpack included, draws as in `k_whole`.
```

The first sentence of the `addFirstPersonArms` doc becomes:

```cpp
/// \brief The first-person arms of `state`, from `posedBodyPartPoses(state, aim, now, motion)`,
///   both sides: shoulder joint, upper arm, elbow joint, forearm and hand in every model.
///   `k_mesh`: one `addRigidMesh` per entry of `suitMeshDraws(..., SuitMeshScope::
///   k_first_person_arms, mesh_armor)`, ... (rest unchanged)
```

The new function, declared after `addFirstPersonArms`:

```cpp
/// \brief The ego's headless first-person body (`self_view` high) of `state`, from
///   `posedBodyPartPoses(state, aim, now, motion)`. `k_mesh`: one `addRigidMesh` per entry of
///   `suitMeshDraws(state, presentation, aim, now, motion, meshes,
///   SuitMeshScope::k_first_person_body, mesh_armor)`, in order, in
///   `suitMeshPalette(armor_color, body_color, effect_color)` with `k_glow_peak_suit_seam` (as
///   `addSuitBody`'s `k_mesh`). Any other model: per part as `addSuitBody`'s `k_body` (mannequin
///   mesh on its bone frame in `mannequinPalette(armor_color, body_color)`, no glow, backpack not
///   drawn) except the `k_head` and `k_jaw` parts. Then the wrist laser box (`wristLaserBox`, one
///   `addOrientedBox` in `effect_color`). Never the helmet optics. The 3D backend does not call it
///   for `k_capsule`.
///   `motion`, `mesh_armor`, `presentation`: as `addFirstPersonArms`'.
/// \pre as `posedBodyPartPoses` (`aim.frame` unit).
void addFirstPersonBody(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::PlayerState const& state,
                        unbound::AgentPresentation const& presentation,
                        unbound::WeaponAim const& aim, unbound::TickPoint now, SuitModel model,
                        SuitMeshTable const& meshes, SDL_FColor body_color, SDL_FColor armor_color,
                        SDL_FColor effect_color, unbound::BodyMotion const& motion,
                        bool mesh_armor);
```

`tools/scene_viewer/scene_script.hpp`, `SceneScript`:

```cpp
    /// `--self-view none|low|med|high`: `FrameScene::self_view`, the
    ///   `render::selfViewFromToken` words; any other value is the parse error `"unknown
    ///   --self-view '<v>'"`; repeated: the last wins. Accepted with every camera; only
    ///   `--camera first` shows a difference. Defaults to `k_med`, the game's default.
    render::SelfView self_view = render::SelfView::k_med;
```

Config (no new function; the observable contract):
- `GameConfig::self_view` defaults to `"med"`.
- The `graphics` descriptor `self_view` is an `EnumField` with choices `{"none", "low", "med", "high"}` in that order.
- A file value outside the choices keeps the default and warns (the EnumField path).
- `fieldAppliesLive` is true for `self_view`.

## Acceptance criteria

1. `self_view = med` (and a config without the key): the first-person frame draws today's set for every suit (light, medium, heavy) and every `suit_model` (body, capsule, mesh). The renderer diff leaves the `med` path's calls and their order unchanged. The only visible change: with `suit_model = mesh` the shoulders and upper arms (base and armour) now draw, so `mesh` and `body` show the same arm parts.
2. `self_view = none`: in first person the ego draws no weapon box (held or stowed), no arm-slot weapon, no utility or carrier arm, no held placeable or throwable, no arms, hands or wrist box, and no body. The grapple cord and the spawn-hold shell still draw. This holds for every suit and every suit model.
3. `self_view = low`: in first person the held and stowed items and both robot arms draw as today, with no forearms, hands, wrist box or body. Every suit and every suit model.
4. `self_view = high`, `suit_model` mesh or body: in first person the suit draws without head, jaw and helmet optics. Looking down at -89 deg shows torso, legs and feet, and the ski board while skiing. Held items and robot arms draw as at `low`. The forearms and hands draw once (from the body, not also from `addFirstPersonArms`). Contact shadow and thrusters draw. No shield shell or overcharge outline capsule. Every suit.
5. `self_view = high`, `suit_model` capsule: no capsule body in first person. Contact shadow, ski board, thrusters and the held items draw. Every suit.
6. Third person (each enabled port), chase, side view, spectator follow (first and third person), kill-cam, model shot and the 2D backend draw identically at all four levels.
7. Changing `self_view` in the Escape config menu while playing changes the next frame, with no restart; the menu marks the field live.
8. `configs/default.graphics.cfg` contains `self_view = med` exactly once, and `default_config_files_test` passes.
9. `selfViewToken(selfViewFromToken(t)) == t` for the four tokens; the config's choices equal the four `selfViewToken` values in enum order (app-side test).
10. `suitMeshDraws(..., k_first_person_arms, armor)` draws on exactly the shoulder-joint, upper-arm, elbow-joint and forearm parts (both sides) plus the hand boxes, for every suit and both `armor` values.
11. `suitMeshDraws(..., k_first_person_body, armor)` equals the `k_whole` list with exactly the head and jaw draws removed, order kept, for every suit and both `armor` values.
12. Scene viewer: `--self-view <each token>` is accepted, any other value fails with `unknown --self-view '<v>'`, the default is `med`, and `tools/scene_viewer/scenes/self_view_a_levels.sh` writes the pictures listed under Playtest step A.
13. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `selfViewFromToken` / `selfViewToken` (new `src/unbound/render/self_view_test.cc`):
  - Each of the four tokens maps to its enumerator and back.
  - These are rejected (nullopt): `""`, `"Med"`, `" med"`, `"med "`, `"medium"`, `"mid"`, `"full"`.
  - An out-of-range enum value (`static_cast<SelfView>(200)`) yields `"med"`.
- `selfViewDraws`, over all 4 x 3 pairs, asserting relations rather than a copied table:
  - `k_none` makes no draws for every model.
  - `held_items` is true for every level but `k_none`, for every model.
  - `arms` is true only at `k_med` and never for `k_capsule`.
  - `body` is true only at `k_high` and never for `k_capsule`.
  - `body_effects` is true only at `k_high`, for every model including `k_capsule`.
  - `arms && body` never holds.
  - Monotonic: every group true at a level, other than `arms`, stays true at every higher level. `arms` is replaced by `body` at `k_high` for non-capsule models.
  - An out-of-range `view` gives the `k_med` result.
- `suitMeshDraws` with `k_first_person_arms`: the existing cases' helper `isArmPart` widens to the four arm kinds. Add, for each suit and both `armor` values: the part draws are exactly the `k_whole` draws on parts of those four kinds, in order, followed by the same hand-box draws as `k_whole`; at least one draw sits on a `k_upper_arm` frame.
- `suitMeshDraws` with `k_first_person_body` (extend `entity_effects_test.cc` beside the existing suitMeshDraws cases; same fixtures):
  - For each suit and `armor` in {true, false}, the list equals the `k_whole` list with the draws whose frame is a `k_head` or `k_jaw` part's frame removed, in order. Identify those parts through `posedBodyPartPoses` (public).
  - The list is non-empty, and every `k_first_person_arms` draw appears in it.
  - Do not count meshes per suit (tuning).
- Config (`src/unbound/config/game_config_test.cc` or the existing graphics-field test file):
  - Default `"med"`.
  - Each token parses with no warning.
  - `self_view = medium` keeps `"med"` and warns.
  - The domain round trip keeps the value.
- `fieldAppliesLive` (`config_menu_test.cc`, beside the `suit_model` case): true for `self_view`. The spelling test is the `suit_model` one at line ~197 copied: the descriptor's choices equal `selfViewToken(k_none..k_high)` in order.
- Frame assembly: where `frame_assembly`'s existing test already builds a scene from a config, assert that `config.self_view = "high"` gives `scene.self_view == SelfView::k_high`, and an unparseable token gives `k_med`. If no test there builds a scene from a config, skip this one; the config and viewer tests cover the path.
- Scene script (`tools/scene_viewer/scene_script_test.cc`):
  - `--self-view` with each token sets the field; the default is `k_med`.
  - `--self-view bogus` fails with exactly `unknown --self-view 'bogus'`.
  - Repeated, the last wins.
  - It is accepted with `--camera third`.
- Smoke scenario: in `scene_viewer_smoke_test.cc` (or the existing smoke's pattern), run the viewer with `--camera first --suit heavy --suit-model mesh --self-view high`, then the same with `--self-view none`. Each writes its screenshot and exits 0. Skip where the existing smoke skips (no GPU).
- Must not be tested:
  - Renderer draw calls or counts (no seam; ISSUE 26-10-12-01).
  - Pixel contents of first-person shots.
  - Mesh counts per suit, the order of the enum values beyond the token order.
  - The default value anywhere except the config default and the viewer default.

## Playtest steps

The orchestrator files these as `P-REN-<NN>`. Settings: `./play --host`, testbed or `katabatic_t2`, 3D, `view_mode = first`, `body_motion = on`, 1280x720 (world view), each suit via the loadout screen (N), with an arm-slot weapon and, for the heavy, the large carrier arm. Change `self_view` live via Escape, then graphics.

- A. Pictures (art critic, after the reviewer): `bazel build //tools/scene_viewer && tools/scene_viewer/scenes/self_view_a_levels.sh`.
  - The script loops `suit` in light, medium, heavy; `self_view` in none, low, med, high; `suit_model` in mesh, body; pitch in -89, 0, 60.
  - Each call has the form `bazel-bin/tools/scene_viewer/scene_viewer --out "$out/${suit}_${model}_${level}/pitch$pitch" --suit "$suit" --suit-model "$model" --self-view "$level" --arm-item weapon --weapons "$(loadout "$suit")" --camera first --do "look:0,$pitch@600" --at 1400 --size 1280x720 "$@"`, with `loadout()` as in `arm_base_b_first_person.sh`.
  - Default out dir: `generated/sv/self-view/self_view_a_levels`.
  - The script's header names the four looks below as Correct and Wrong.
- B. `none`: nothing of your own suit on screen at any pitch. Firing still shows tracers and projectiles; grapple still shows the cord.
  - Wrong: a stray gun, arm or hand; the cord missing.
- C. `low`: guns and arms as today, with no hands, sleeves or forearms. Guns float where the hands would be.
  - Wrong: hands visible; the utility arm or carrier arm missing.
- D. `med`: as before this change, except that with `suit_model = mesh` the shoulders and upper arms now show (at low pitch and on two-handed guns, at the edges of the view), the same parts as `body`. Compare with a build of main, `mesh` and `body` side by side.
  - Wrong: any other difference; `mesh` and `body` showing different arm parts; a shoulder cap or upper-arm plate sitting over the crosshair.
  - Over: shoulder armour filling the bottom corners at level pitch (file an issue; don't narrow the parts again).
- E. `high`: look down while standing, walking and skiing. Torso, legs, feet, the ski board and the thruster flames below you; the hands on the gun as in `med`. Look up and level: no helmet, visor or eye orb in view.
  - Wrong: helmet rim or orbs at the screen edge, doubled hands, chest or neck filling the bottom of the screen at level pitch, flicker at the near plane.
  - Over: the body pushed out of view entirely, as `med`.
  - Neck or chest poking in at -89 is judged here and filed as an issue, not fixed in this plan.
- F. Switch each level live while skiing: the next frame changes, with no hitch and no restart. `suit_model = capsule` with `high`: no capsule interior visible, the ski board and the shadow are there.

## Sequencing

Each step builds and tests green on its own.

1. Add the `render:self_view` leaf: `self_view.hpp`, the BUILD target, `self_view_test.cc`, and the `render:self_view -> render:suit_model` rule.
2. Config: the `GameConfig::self_view` field and comment, the descriptor entry, `configs/default.graphics.cfg`, `fieldAppliesLive` with its doc, and the config and config_menu tests (live, spelling; add the `//src/unbound/render:self_view` dep to `config_menu_test`).
3. Frame plumbing: the `FrameScene::self_view` field (`render:api` dep and rule), `SceneOverlays::self_view` and the frame_assembly fill (`shell` dep and rule), and the frame_assembly test if applicable. Nothing reads the field yet, and the build stays green.
4. Entity effects: widen `k_first_person_arms` (drop `firstPersonMeshPart`, use `isArmSidePart`; update the docs and the test helper `isArmPart`), then add `SuitMeshScope::k_first_person_body`, extend `suitMeshDraws` and add `addFirstPersonBody`, with the `entity_effects_test` cases. Widening the scope is the one visible change to the default view and can land as its own commit.
5. Renderer: the `selfViewDraws` gating in the `renderer3d_impl.cpp` ego block (`render:backend_3d` dep and rule). `med` stays the default, so behaviour is unchanged unless the config says otherwise.
6. Scene viewer: the `--self-view` flag, the copy in `scene_viewer.cpp`, the scene_script tests, the smoke case and `scenes/self_view_a_levels.sh` (dep and rule).
7. Run the merge-gate commands.

Steps 1-2 and step 4 touch disjoint files and may run in either order. Step 5 needs steps 1, 3 and 4.

Parallel with other plans: the plan conflicts with any plan editing the `renderer3d_impl.cpp` ego block, `entity_effects.{hpp,cpp}`'s suit-body functions, `game_config_fields.cpp`'s graphics table or `scene_script.{hpp,cpp}`. Otherwise it is disjoint.

## Open questions

None. The developer decided:

- High hides the head, the jaw and the helmet optics.
- The setting applies to the ego only.
- The level sets are as in Design: `none` hides all held items; the info overlays draw at every level.
- The scene viewer gets `--self-view`.
- `med` draws the same arm parts in every suit model, upper arms included: the mesh path widens to the mannequin's set.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (none besides the token set and the `med` default, both developer decisions).
- [x] No new dependency edge violates MAP.md; no include cycle (five new allow-list lines, all into the `render:self_view` leaf).
- [x] Simulation invariants hold (render-only; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
