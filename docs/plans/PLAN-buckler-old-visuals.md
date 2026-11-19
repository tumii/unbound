# PLAN-buckler-old-visuals: the raised buckler is drawn as a half dome again, with a small dome in the hand

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-18.md ("revert buckler to old visuals (half done rather than part of capsule) and small dome in hand.")
Concept sources: guidance/unbound - numbers - weapons.csv row 50 "buckler, no dmg, but absorbs frontal dmg at cost of energy"; guidance/unbound - weapons - public summary.csv row 19 "buckler, energy-based shield that can absorb some frontal damage at the cost of energy". No deviation file.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer prefers the buckler's earlier look: a translucent half dome in front of the body, and a small tinted half-orb over the left fist. It replaces the guarded half of the inflated capsule and the glowing emitter lens. The half dome is also what PLAN-buckler-dome-hit makes the hit volume, so after both plans what is drawn is what blocks. This plan is presentation only.

## Scope

- In:
  - 3D outside dome: `addBucklerDome` draws `bucklerDomeShell` / `bucklerFullDomeShell` as a translucent hemisphere (the contract before commit 9cd32e3);
  - 3D hand: `addBucklerProjector` draws `bucklerProjectorShell` as a tinted bubble (the contract before commit 62743c2);
  - 2D: `drawBuckler` draws the dome's half disc (`drawBucklerShell`), not the half stadium;
  - removal of `render/buckler_slice.*` (no caller left) with its BUILD targets and dependency rule;
  - the scene script header and the two issues this settles.
- Out:
  - the first-person view dome (`addBucklerViewDome`, unchanged; it already uses the dome's radius);
  - the block and break flash timing (`render/buckler_flash.hpp`, unchanged);
  - the sim block rule (PLAN-buckler-dome-hit);
  - removing the now-unused half-capsule draw path (`EntityRenderer::addTranslucentHalfCapsule`, its `entity.frag` branch and uniforms, `k_buckler_shell_inflate_scale`), `bucklerEmitter` and `k_glow_buckler_emitter`: follow-up below.

## Current state

- `render/entity_effects.cpp:821` `addBucklerDome`: `entity_renderer.addTranslucentHalfCapsule(suitMeshIndex(suit), feet, k_buckler_shell_inflate_scale, D.pole, bucklerDomePalette(...)[0], bucklerDomeGlow(...), k_glow_buckler_rim_exponent)`, and the same for the break flash with `bucklerFullDomeShell(state).pole` (contract entity_effects.hpp:650-670). Introduced by 9cd32e3 (merge 18f53e1, buckler-capsule-shell).
- `render/entity_effects.cpp:806` `addBucklerProjector`: one opaque `addSphere` of `bucklerEmitter(...)` with `glowForAlpha(k_glow_buckler_emitter, 1)` (contract entity_effects.hpp:640-650). Introduced by 62743c2 (merge c62dece, buckler-emitter), which removed `bucklerProjectorPalette` and `k_buckler_projector_alpha` (0.3, entity_visual_tuning.hpp before 62743c2).
- `render/entity_effects.cpp:731` (anonymous namespace) `addBucklerShell(entity_renderer, BucklerShell, palette, glow, rim_exponent)` still exists and draws `addTranslucentHemisphere(center, pole, radius, palette, glow, rim_exponent)`.
- `animation/buckler_pose.hpp` still holds `bucklerProjectorShell` (left wrist, pole hand forward, radius `bucklerProjectorRadius(suit) * open`), `bucklerDomeShell` / `bucklerFullDomeShell` (centre `bucklerCentreMm`, pole `aimDirFromViewAngles`, radius `bucklerDomeRadius(suit)` = capsule height / 2 * 1.1) and `bucklerSliceArc`.
- `render/renderer.cpp` (2D) `drawBuckler` (~line 1745): the dome as `drawBucklerHalfStadium` (render/buckler_slice.hpp `bucklerSliceHalfStadium`) and the projector as `drawBucklerShell` (a half disc via `bucklerSliceArc`, with a `min_z_mm` clip). Only renderer.cpp includes `buckler_slice.hpp`. `//src/unbound/render:backend_2d` depends on `:buckler_slice` (BUILD.bazel:2546); scripts/dependency_rules.txt:115-116 allows the edge.
- `renderer3d_impl.cpp` draws `addBucklerDome` only when the body is shown (`!hide_body`), so a first-person ego sees the view dome, not the outside one. Unchanged.
- Issues: nit-26-11-14-11 (buckler shell leftovers: (a) "half disc" wording that the half stadium made stale, (b) `drawBucklerShell`'s unused `min_z_mm`, (c) a long header line in `buckler_b_dome.sh`, (d) the inflated shell's bottom cap below the feet). nit-26-11-18-01 (the emitter bead early in the setup; link at animation/buckler_pose.hpp:154).

## Design

- `render/entity_effects.hpp/.cpp` (`//src/unbound/render:entity_effects`):
  - `addBucklerDome`: with `D = bucklerDomeShell(state, now)`, `f`, `b` as today: `addBucklerShell(D, bucklerDomePalette(effect_color, D.open, f), bucklerDomeGlow(D.open, f), k_glow_buckler_rim_exponent)`. When `D` is unset and `b > 0`: `addBucklerShell(bucklerFullDomeShell(state), bucklerBreakPalette(effect_color, b), bucklerBreakGlow(b), k_glow_buckler_rim_exponent)`. Otherwise nothing.
  - `addBucklerProjector`: `S = bucklerProjectorShell(state, humanArmPoses(state, aim, now, motion, presentation).left, now)`; nothing when unset; else `addBucklerShell(S, bucklerProjectorPalette(effect_color), 0, 0)` (no glow).
  - restore `bucklerProjectorPalette(SDL_FColor)`: four copies of the effect rgb at `k_buckler_projector_alpha`.
- `render/entity_visual_tuning.hpp`: restore `k_buckler_projector_alpha = 0.3f` (its value before 62743c2, the developer's "old visuals").
- `render/renderer.cpp` `drawBuckler`: the dome is `drawBucklerShell(D)` in place of `drawBucklerHalfStadium`, with the same alpha rule and clipped at the feet (`min_z_mm` = the feet's z, so the half disc does not reach under the ground line). The same for the break flash with `bucklerFullDomeShell`. `drawBucklerHalfStadium` is deleted.
- Delete `render/buckler_slice.hpp/.cpp/_test.cc`, the `buckler_slice` and `buckler_slice_test` BUILD targets, `backend_2d`'s `:buckler_slice` dep, and dependency_rules.txt lines 115-116.
- Docs in code: the Doxygen of `addBucklerDome`, `addBucklerProjector` and `drawBuckler` become the contracts below; the wording in `buckler_flash.hpp` and `entity_visual_tuning.hpp` ("half disc") is right again.
- `tools/scene_viewer/scenes/buckler_b_dome.sh`: header describes the half dome and the projector bubble; the long line wrapped (nit-26-11-14-11 (c)). Shot times unchanged.
- Issues: delete nit-26-11-14-11 and its link (renderer.cpp:1685). (a) is right again, (b) gets a caller, (c) is fixed. For (d): in 2D the half disc is clipped at the feet. In 3D the dome (radius 1.1 x half the capsule height about the capsule centre) still reaches 5 % of the capsule height below the feet with a level look; accepted as before the capsule shell, P-REN-117 judges it. Delete nit-26-11-18-01 and its `\todo` line at animation/buckler_pose.hpp:154 (the emitter is no longer drawn).
- Numbers: `k_buckler_projector_alpha = 0.3f` (restored, source: 62743c2^). Every other number is existing.

### Public API sketch

```cpp
/// \brief The projector shell's palette: four copies of `effect`'s rgb at
///   `k_buckler_projector_alpha`. Pure.
[[nodiscard]] std::array<SDL_FColor, 4> bucklerProjectorPalette(SDL_FColor effect);

/// \brief `state`'s projector shell over its raised left fist: with `S =
///   bucklerProjectorShell(state, humanArmPoses(state, aim, now, motion, presentation).left,
///   now)` (animation/buckler_pose.hpp), nothing when it is `nullopt`, else
///   `addTranslucentHemisphere(S.center, S.pole, S.radius (mm),
///   bucklerProjectorPalette(effect_color))`, without glow: a tinted bubble the fist shows
///   through. Grows over the setup with the shell's radius. From state alone, so a joined client
///   draws a remote buckler identically.
void addBucklerProjector(unbound::render3d::EntityRenderer& entity_renderer,
                         unbound::PlayerState const& state,
                         unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                         unbound::WeaponAim const& aim, SDL_FColor effect_color,
                         unbound::BodyMotion const& motion);

/// \brief `state`'s dome as others see it. With `D = bucklerDomeShell(state, now)`,
///   `f = bucklerFlash(presentation, now)` and `b = bucklerBreakFlash(presentation, now)`
///   (render/buckler_flash.hpp):
///   - when `D` is set: `addTranslucentHemisphere(D.center, D.pole, D.radius (mm),
///     bucklerDomePalette(effect_color, D.open, f), bucklerDomeGlow(D.open, f),
///     k_glow_buckler_rim_exponent)`. That is the half dome the block covers (and the hit volume
///     of PLAN-buckler-dome-hit), fading in over the setup, a thin unbloomed rim at its edge,
///     flaring for `k_buckler_flash_duration_ns` after a block;
///   - when `D` is `nullopt` and `b > 0`: with `F = bucklerFullDomeShell(state)`,
///     `addTranslucentHemisphere(F.center, F.pole, F.radius (mm), bucklerBreakPalette(
///     effect_color, b), bucklerBreakGlow(b), k_glow_buckler_rim_exponent)`. That is the broken
///     dome's bright pop, fading to nothing over `k_buckler_break_flash_duration_ns`;
///   - otherwise nothing.
void addBucklerDome(unbound::render3d::EntityRenderer& entity_renderer,
                    unbound::PlayerState const& state,
                    unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                    SDL_FColor effect_color);
```

`drawBuckler` (renderer.cpp, file-local, Doxygen only): "With the dome up (`D`): its half disc (`drawBucklerShell` with `D`, clipped at the feet) in `effect_color` at `std::lerp(k_buckler_dome_2d_alpha * D.open, k_buckler_flash_dome_2d_alpha, bucklerFlash(presentation, now))`, then the projector's half disc at `k_buckler_projector_2d_alpha`. With the buckler down and `b > 0`: the half disc of `bucklerFullDomeShell` at `k_buckler_break_dome_2d_alpha * b`, clipped the same way."

### Blast radius

- `render/entity_effects.hpp/.cpp`: `//src/unbound/render:entity_effects`, 23 dependents.
- `render/entity_visual_tuning.hpp` (one constant), `render/renderer.cpp` (`backend_2d`), `render/BUILD.bazel`, three deleted `buckler_slice` files, `scripts/dependency_rules.txt`, `tools/scene_viewer/scenes/buckler_b_dome.sh`, `animation/buckler_pose.hpp` (one comment line), two issue files.
- Size: about 12 touched files, of which three are deletions and three are one-line edits. Modules: render, plus one comment line each in animation and tools. About 50 coder turns.

### Derived data

None: presentation only. Kernel hash, snapshot and maps are untouched. `entity.frag` is not changed (the half-capsule branch stays until the follow-up), so no SPIR-V rebuild.

## Acceptance criteria

- `addBucklerDome` draws through `addTranslucentHemisphere` with `bucklerDomeShell`'s centre, pole and radius (and `bucklerFullDomeShell` for the break), not `addTranslucentHalfCapsule` (entity_effects.cpp diff).
- `addBucklerProjector` draws `bucklerProjectorShell` with `bucklerProjectorPalette` and no glow; `bucklerEmitter` has no caller in render.
- 2D `drawBuckler` draws the dome as a half disc through `drawBucklerShell`; `render/buckler_slice.*` and its targets and rule are gone; `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
- nit-26-11-14-11 and nit-26-11-18-01 are deleted with their code links; `python3 scripts/check_docs_refs.py --check` passes.
- Scene `tools/scene_viewer/scenes/buckler_b_dome.sh` renders, for light, medium and heavy at 720p, a half dome in front of the body whose rim passes through the capsule centre, and a small bubble over the left fist. The art critic judges the shots against this plan's Goal.

## Test contract

- `bucklerProjectorPalette(effect)`: four entries, each with `effect`'s rgb and alpha `k_buckler_projector_alpha`.
- `addBucklerDome` (through the entity-renderer test seam the existing `entity_effects_test.cc` uses):
  - buckler up at full setup: one translucent hemisphere whose centre, pole and radius equal `bucklerDomeShell`'s;
  - during the setup: same geometry with alpha scaled by `open`;
  - down with a break flash: `bucklerFullDomeShell`'s geometry;
  - down with no flash: nothing.
  - No half-capsule draw in any case.
- `addBucklerProjector`: buckler up, one hemisphere with `bucklerProjectorShell`'s centre, pole and radius over the arm `humanArmPoses` gives; not up: nothing; no opaque sphere.
- Delete `entity_effects_test` cases that pin the half capsule or the emitter sphere (the tester replaces them).
- Do not test: alphas beyond "equal to the named constant", glow levels, pixels.

## Playtest steps

- P-REN-117 Buckler looks (`./play --host` with a buckler in the melee slot, plus a second client `./play --connect 127.0.0.1` watching you; 1280x720; 3D, then `view_mode` 2D). Raise the buckler. Correct: the watcher sees a translucent half dome in front of you, its flat face through your chest, facing where you look (look up: it tilts up), and a small tinted bubble over your left fist. In 2D both are half discs. First person you see the view dome tint as before. Wrong: the dome wraps your body like a capsule, or the fist shows a solid glowing ball. Over-corrected: no bubble in the hand, or the dome drawn also in your own first-person view as a hard rim.

## Sequencing

1. Restore `k_buckler_projector_alpha` and `bucklerProjectorPalette`; switch `addBucklerProjector` and `addBucklerDome` with their Doxygen (`render: the buckler is a half dome again, with a projector bubble on the fist`). Green.
2. 2D `drawBuckler` to the half disc; delete `drawBucklerHalfStadium`, `buckler_slice.*`, their targets, the `backend_2d` dep and the dependency rule (`render: 2D buckler draws the dome's half disc; buckler_slice removed`).
3. Scene script header, the two issue deletions and their links (`render: buckler look issues settled`).

Parallel with PLAN-buckler-dome-hit (that plan touches kinematics, physics and one animation header; this one render). Both edit `animation/buckler_pose.hpp`: this plan one comment line, the dome-hit plan the moved dome radius. Whichever lands second merges trivially.

## Open questions

None.

## Out of scope / follow-ups

- Remove the half-capsule draw path (`EntityRenderer::addTranslucentHalfCapsule`, its `entity.frag` branch, `entity_shader_uniforms` fields, `k_buckler_shell_inflate_scale`) and `bucklerEmitter` with `k_glow_buckler_emitter` and their tests. All are unused after this plan. The orchestrator files an issue when it lands.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (restored constant from 62743c2^).
- [x] Every "Current state" claim is cited from code and commits read for this plan.
- [x] No geometric premise beyond the existing shells (their relations are already tested in animation/buckler_pose_test).
- [x] Playtest ID free (P-REN-117); no new scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; one edge and its rule removed.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
