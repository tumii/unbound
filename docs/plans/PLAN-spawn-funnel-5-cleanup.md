# PLAN-spawn-funnel-5-cleanup: delete the join prompt and the old panel's leftovers

Status: ready
Pair: low
Backlog source: none; the developer's request quoted in `docs/plans/PLAN-spawn-funnel-1-model.md` ("Source request"), part 5 of 5 (series table there).
Concept sources: as plan 1.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Needs plan 4 merged (it stops every call to the code deleted here).

## Goal

After plan 4 the spawn screen draws the three-panel column; the join prompt window, its "Spawn Here" button, the stacking rule for it and the prompt wording per stage have no caller left. Deleting them keeps the funnel's text in one place (`ui/funnel_panels.hpp`) and closes the watching-prompt issue, whose prompt no longer exists.

## Scope

- In (deletions, plus the test and comment edits they force):
  - `render/hud_common.{hpp,cpp}`: `SpawnConfirmSpec`, `drawJoinPrompt`, and their now-unused includes and BUILD deps (`//src/unbound/ui:join_prompt` if nothing else in `hud_common` uses it).
  - `render/visuals.hpp`: `k_join_prompt_title_scale`, `k_join_prompt_bg_alpha`, `k_join_prompt_step_color`, `k_join_prompt_resting_color`, `k_join_prompt_hint_color` and the "Join funnel prompt" comment block.
  - `ui/funnel_dialog_layout.hpp`, `ui/funnel_dialog_layout_test.cc` and their two BUILD targets.
  - `ui/join_prompt.hpp`: `JoinPromptTone`, `k_join_prompt_step_count`, `JoinPrompt`, `joinPromptFor`, `spawnPickPromptFor`, `k_team_keys_hint`, `k_play_key_hint`, `k_loadout_keys_hint`, `k_spawn_confirm_key_hint`, and the `// ISSUE 26-09-02-00` link; the matching cases of `join_prompt_test.cc`. Kept: `k_spectate_key_hint`, `k_auto_team_key_hint` (plan 4's labels), `k_loadout_screen_key_hint` (`app/loadout_screen_default_key_test.cc`), the three refusal texts (`ui::spawnPanelText`). The header comment is rewritten to what remains: the funnel's key hints and refusal texts.
  - `ui/spawn_screen_exit.hpp`: `spawnExitRefusedPrompt` and its tests in `spawn_screen_exit_test.cc`; the header comment's "the prompt says what is owed" becomes "the owed panel blinks" (plan 4).
  - `rules/spawn_select_test.cc` ~663-669: compare against the refusal text constants directly instead of `spawnPickPromptFor(...).action`.
  - `shell/frame_inputs.hpp`: `PanelActions::confirm_remembered_spawn`; `shell/funnel.cpp` and `funnel.hpp`: its branch and Doxygen line in `applyFunnelPanelActions`; the tests that set it. The `ConfirmRememberedSpawn` command (a key) stays.
  - Comments that name the deleted prompt or "Spawn Here": `render/view_tuning.hpp` (`k_loadout_panel_margin_px`, `k_funnel_dialog_width_px`), `world/spawn_zone.hpp` ~112, `tools/scene_viewer/scene_script.hpp` ~96-98 (`SceneMenu::k_map_select`).
  - Close issue `docs/issues/low-26-09-02-00-watching-prompt-f5.md` (delete the file; the link goes with `joinPromptFor`).
- Out: anything plan 4 still uses; `join_flow.hpp` (see plan 1's follow-up on `suitAllowedForTeam`).

## Current state

After plan 4: `grep -rn` for each symbol above finds only its own header, its own tests and the files listed. The coder runs that grep first; a symbol with another user stays and is reported to the orchestrator.

## Design

Deletions only; no new code, no new edge. `render:hud_common -> ui:join_prompt` and `render:hud_common -> ui:funnel_dialog_layout` (if declared) go when unused; tighten `scripts/dependency_rules.txt` only if a package-level edge disappears entirely (`render -> ui` stays through other targets, so expect none).

### Public API sketch

No new or changed declarations. Removed: `render::SpawnConfirmSpec`, `render::drawJoinPrompt`, `ui::joinPromptAnchorY`, `ui::JoinPrompt`, `ui::JoinPromptTone`, `ui::joinPromptFor`, `ui::spawnPickPromptFor`, `ui::spawnExitRefusedPrompt`, `shell::PanelActions::confirm_remembered_spawn`, the constants listed under Scope.

### Blast radius

Counted from the BUILD files (the orchestrator re-runs `bazel query` before dispatch):
- `//src/unbound/render:visuals`: 23 direct, 67 transitive (constant deletions only). Step 1 on its own.
- `//src/unbound/ui:join_prompt`: 9 / 36. `//src/unbound/ui:spawn_screen_exit`: 6 / 19. `//src/unbound/render:hud_common`: 6 / 10. `//src/unbound/shell:frame_inputs`: 19 / 23. `//src/unbound/ui:funnel_dialog_layout`: 3 / 6 (deleted).

Expected size: about 16 files, all deletions or one-line comment and test edits, 4 modules (render, ui, shell, rules tests). Larger than the usual limit by file and module count, but every edit is a removal the compiler checks; split by module if a step fails to build on its own.

## Acceptance criteria

- None of the removed symbols exists (`grep -rn` returns nothing outside git history).
- The kept constants are still declared and used.
- `docs/issues/low-26-09-02-00-watching-prompt-f5.md` is gone and no `ISSUE 26-09-02-00` link remains.
- `python3 scripts/check_docs_refs.py --check --orphans` reports no orphan from this change.
- `tools/run_tests.sh` and the merge-gate scripts pass; `unused_deps.py --check` finds no dep left behind.

## Test contract

No new tests. Deleted tests: those of the deleted functions. Edited: `rules/spawn_select_test.cc` (the refusal texts compared to the constants), the shell tests that set `confirm_remembered_spawn` (drop the field; keep any assertion still meaningful through the `ConfirmRememberedSpawn` command). Do not weaken any other test.

## Playtest steps

None (no visible change).

## Sequencing

1. `render/visuals.hpp` constants and `render/hud_common` (`drawJoinPrompt`, `SpawnConfirmSpec`). Green.
2. `ui`: `funnel_dialog_layout` target and files; `join_prompt.hpp` symbols and tests; `spawn_screen_exit.hpp` prompt function and tests; `rules/spawn_select_test.cc`. Green.
3. `shell`: `confirm_remembered_spawn`. Green.
4. Comments and the issue file.

Steps 1-3 touch disjoint files; each builds alone.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no new API).
- [x] Every number has a source (none added).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the size overrun is stated and justified.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
