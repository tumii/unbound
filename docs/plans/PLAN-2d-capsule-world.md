# PLAN-2d-capsule-world: the 2D slice view is a capsule world

Status: ready
High pair: no (deletion in the 2D backend plus one HUD gate)
Backlog source: `docs/backlog/housekeeping.md`, "playtest findings 10-01": "make a clean cut regarding 2d/3d -> 2d is capsule world + utility arm, weapons may float etc.; 2d hud shall disable compass by default". Developer in the planning session 2026-10-01: "document clean cut regarding 2d/3d … superfluous 2d code can go (less to maintain)".
Concept sources: `docs/TARGET.md` "the original **2D slice view** (permanent — the movement/gunplay/netcode test bench, not a scaffold to delete)"; GUIDELINES "working horses are audo/render2d/render3d -> these may change at any time, but are also important for testing".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-10-01, this session):
- D1 The compass is **hidden in slice frames**, by the same gate as the minimap (`!hud_state.slice_view`). There is no new token or setting. This applies to every slice frame, including the 3D backend's side view.
- D2 TARGET.md's "2D slice view" bullet gains, verbatim: "presentation is a capsule world: suits are capsules (no body, mesh, hands or debris), the utility arm is drawn, weapons float at their poses without carrier or human arms". The orchestrator makes this edit when the plan lands (developer's word recorded here).

## Goal

The 2D view stays the permanent movement, gunplay and netcode bench, but stops chasing the 3D suit art. Suits are capsules, the utility arm and the weapons are drawn (weapons float at their poses), and the body, hand, laser-box, debris and body-motion code in the 2D backend goes. That leaves less to keep in step every time the 3D rig changes. The compass, a free-heading tool, no longer clutters slice frames.

## Scope

- In:
  1. The 2D backend always draws a suit as its capsule, whatever `suit_model`.
  2. The 2D backend no longer draws posed body parts, human hands, the wrist laser box or death debris, and no longer resolves body motion. Every pose it still draws (weapon boxes, arm-held box, held placeable, utility arm and gripper, grapple) uses the zero motion.
  3. The functions, members, includes, BUILD deps and tests this frees are deleted.
  4. The compass HUD element is hidden in slice frames (both backends). `hudElementSceneGateOk` becomes public so this is testable.
  5. Doc updates in the touched headers and config comments. TARGET/MAP/STATUS edits go through the orchestrator.
- Out:
  - Any 3D change.
  - Changing what the 2D view shows of projectiles, trails, explosions, flags, deployables, the ski dish, shield/overcharge/spawn shells or status bars (all kept).
  - Removing the 2D backend or its build flag.
  - The 2D ego trail rework (ISSUES "2D ego trail → thruster effect"; the orchestrator re-judges it against the cut).
  - Carrier arms in 2D (never drawn; stays so).

## Current state

- `src/unbound/render/renderer.hpp/.cpp` (`:backend_2d`):
  - `drawPlayer(..., BodyMotion const& motion, ..., render::SuitModel suit_model = k_body)`: `k_capsule` draws `drawCapsule`, `k_body`/`k_mesh` draw `drawSuitBody` (posed body parts via `posedBodyPartPoses`, `humanHandPoses`, `wristLaserBox`)
  - `drawBodyPart` (anonymous)
  - `drawDebris` (public)
  - weapon boxes, arm weapon box, held placeable, `drawArm` (utility arm + `utilityGripperPose`) and grapple line all take `motion`
- `src/unbound/render/renderer2d_impl.cpp`:
  - `resolveBodyMotions`, `m_body_motion_hold`, `heldBodyMotion(...)` per agent (~154-290)
  - the debris block (~294-330, `m_debris`, `updateDebrisField`, `drawDebris`, gated on `s.death_debris` and `s.suit_model != k_capsule`)
  - passes `s.suit_model` to `drawPlayer` (~219-234)
- `src/unbound/render/BUILD.bazel` `:backend_2d` deps (~1207-1252) include `animation:body_motion`, `:body_motion_drive`, `:pose`, `:body`, `:gripper`, `:hand`, `:human_arm`, `:weapon`, `:weapon_parts`, `:debris`, `:suit_model`, `:suit_render`, ….
- HUD: `render/hud.cpp:1982` `hudElementSceneGateOk(HudState const&, HudElement const&)` (file-local) gates every element. The minimap requires `world_hud && !slice_view`, the compass `world_hud && has_player_state && compass_yaw_rad && flags != nullptr` (`render/hud.hpp:53-75`).
- Config: `config/game_config.hpp:54-57` `suit_model` ("2D draws mesh as body"), `death_debris`.
- MAP.md render section: "`:suit_model` … (2D draws mesh as body)", "`debris.hpp` … both backends keep a field, … 2D `drawDebris`". STATUS sections "Death debris", "Suit body model".

## Design

### 2D backend after the cut

- `drawPlayer` loses its `suit_model` and `motion` parameters and always draws `drawCapsule` for the suit. The shells, ski dish, melee swing, weapon boxes, arm-held box, held placeable, utility arm, grapple line and status bars are unchanged, posed with `BodyMotion{}` (the zero motion).
- Deleted: `drawSuitBody`, `drawBodyPart`, `drawDebris` (+ its declaration), and in `renderer2d_impl.cpp` `resolveBodyMotions`, `m_body_motion_hold`, `pruneBodyMotionHold` use, `m_debris` and the debris block. Also every include and every `:backend_2d` dep that becomes unused. Let `python3 scripts/unused_deps.py --check` decide which: expect `animation:body_motion_drive`, `:body`, `:hand`, `:human_arm`, `render:debris` to go, and `:suit_model` if nothing in the 2D backend names `SuitModel` any more. Also tests in `render/renderer_test.cc` that cover deleted functions.
- `FrameScene::suit_model`, `FrameScene::death_debris` and `FrameScene::body_motion` stay: the 3D backend reads them. The 2D backend ignores them, and their Doxygen says "3D only".
- `config/game_config.hpp`: the `suit_model` comment says the 2D view always draws capsules; the `death_debris` and `body_motion` comments say 3D only.
- Nothing else in the 2D backend changes. In particular projectiles, trails, explosions, flags, deployables, structures, the birds-eye/map views and the HUD stay as they are.

### HUD

- `hudElementSceneGateOk` moves from file-local in `hud.cpp` to a public declaration in `render/hud.hpp` (same target `render:hud`), with its Doxygen. Its compass case gains `&& !hud_state.slice_view`. `drawHudLayout`'s Doxygen sentence for the compass is updated to match.

### Dependency direction

Only edges removed. Tighten `scripts/dependency_rules.txt` only if a whole package edge disappears (`render:backend_2d` → `animation` stays because of weapon/arm poses).

### Public API sketch

```cpp
// src/unbound/render/renderer.hpp
/// \brief Draws `state`'s suit on the slice as its collision capsule (the 2D view is a capsule
///   world: no body, mesh, hands or debris -- TARGET.md "2D slice view"), with the shield,
///   overcharge and spawn shells, the ski dish, the melee swing, the weapon boxes floating at their
///   `weaponBoxPoses`, the arm-held box, the held placeable, the utility arm and its gripper, the
///   grapple line and the status bars, every pose taken with the zero body motion.
/// \pre `aim.frame` is a unit vector.
/// \detail (the existing colour, nameplate, ski-dish, shield-flash and overcharge rules, minus
///   every `k_body`/`k_mesh` and hand/laser-box sentence)
void drawPlayer(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                GameMap const& map, PlayerState const& state, WeaponAim const& aim, TickPoint now,
                std::span<FlagState const> flags, render::SkiDishHold& ski_dish_hold,
                SDL_FColor const& color = SDL_FColor{0.3f, 0.8f, 0.5f, 1.0f},
                char const* name = nullptr, SDL_FColor const& effect_color = k_ego_trail_color);
// drawDebris: deleted.

// src/unbound/render/hud.hpp
/// \brief Whether `element` passes this frame's scene gates (beyond its own `enabled`), as
///   `drawHudLayout` applies them: the per-type rules of `drawHudLayout`'s contract. Among them:
///   `minimap` and `compass` require `!hud_state.slice_view` (hidden in every clamped-slice
///   frame, 2D backend and 3D side view alike); `compass` additionally requires
///   `hud_state.world_hud && hud_state.has_player_state && hud_state.compass_yaw_rad &&
///   hud_state.flags != nullptr`. Pure.
[[nodiscard]] bool hudElementSceneGateOk(HudState const& hud_state,
                                         render::HudElement const& element);
```

## Acceptance criteria

1. In the 2D backend every suit (ego, other players, bots) draws as its capsule with `suit_model` = `capsule`, `body` and `mesh` alike.
2. The 2D view draws no posed body, hands, wrist laser box or debris pieces after a death. Weapons still draw at their poses, as does the utility arm with its gripper (throwing, flag pull-in, grapple, held deployable). The ski dish, the shells and the status bars are unchanged.
3. `drawSuitBody`, `drawBodyPart`, `drawDebris`, the 2D body-motion hold and the 2D debris field no longer exist. `:backend_2d` has no dep that `scripts/unused_deps.py --check` reports.
4. The compass is not drawn in any slice frame, in the 2D backend and in the 3D backend's side view. It is drawn as before in 3D first and third person.
5. The minimap gate and every other element's gate are unchanged.
6. The 3D backend's output is unchanged.
7. `bazel build //...` with each of `--//src/unbound/render:backend=2d`, `3d` and `both` succeeds. `tools/run_tests.sh` passes.

## Test contract

- `hudElementSceneGateOk` (`render/hud_test.cc`):
  - compass with `slice_view = true` and every other compass condition met → false
  - the same with `slice_view = false` → true
  - each other compass condition false → false
  - minimap with `slice_view` true → false (unchanged)
  - one element type of each other gate class with `slice_view` toggled → unchanged result (pick panel, bar, crosshair, score)
- `renderer_test`: remove the tests of deleted functions. Keep and update the call sites of the tests that remain (e.g. any `drawPlayer` use) to the new signature.
- Smoke: the build of the 2D-only backend (`--//src/unbound/render:backend=2d`) is the end-to-end check that nothing in the 2D path still names a removed function. `//:smoke` unchanged.
- Do not test: pixels, colours, which deps were removed (the unused-deps script is the gate).

## Playtest steps

1. **Capsules.** `render_mode = 2d`, host with bots, `suit_model = mesh`, then `body`, then `capsule`.
   - Correct: every suit is a capsule in all three, with the weapon boxes and the utility arm drawn; throwing a grenade and grappling still show the arm.
   - Wrong: a stick body or hands in 2D.
2. **Death.** Die in 2D with `death_debris` on.
   - Correct: the capsule disappears, no pieces.
   - Switch to 3D (X) and die: pieces as before.
3. **Compass.** In 2D, no compass bar at the bottom. In 3D first and third person, the compass as before. In the 3D backend's side view (if the session allows it), no compass.
4. **Weapons float.** In 2D, switch weapons and reload.
   - Correct: weapon boxes move through their poses with no arms holding them; nothing looks broken beyond "floating".

## Sequencing

Each step builds and passes the tests on its own.

1. HUD: make `hudElementSceneGateOk` public, add the compass `!slice_view`, update the `drawHudLayout` Doxygen, and add tests.
2. 2D backend: the capsule-only `drawPlayer`, deletions in `renderer.cpp`/`renderer.hpp`/`renderer2d_impl.cpp`, test removals, BUILD dep trim (run `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check`), config comments.

Docs for the orchestrator at write-back:

- TARGET.md D2 wording.
- MAP.md: `:suit_model` "2D draws mesh as body" → "the 2D view always draws capsules"; debris "both backends keep a field" → "the 3D backend keeps a field".
- STATUS "Death debris" / "Suit body model" lines about 2D.
- ISSUES "2D ego trail → thruster effect" re-judged.
- KEYS.md unaffected.

Parallelism: touches `render/hud.cpp`/`hud.hpp` (as does PLAN-respawn-flow, in different functions; merge sequentially) and the 2D backend files (which no other plan here touches; PLAN-weapon-warmup's `chaingunSpinAngle` keeps its signature and PLAN-large-weapon-rail changes `weaponPartPoses` internals only). Can run first.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (no new numbers).
- [x] No new dependency edge; only removals.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
