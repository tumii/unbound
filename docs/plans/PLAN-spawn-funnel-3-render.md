# PLAN-spawn-funnel-3-render: a compact scoreboard in a fixed rect, and the veil's range

Status: ready
Pair: low
Backlog source: none; the developer's request quoted in `docs/plans/PLAN-spawn-funnel-1-model.md` ("Source request"), part 3 of 5 (series table there).
Concept sources: as plan 1.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

While the player picks a team, the spawn screen shows the current scoreboard over the lower two panels of its right column (developer decision: a compact board with name, K, D and SCORE, so it fits the 320 px column). This plan gives `render` the draw call for that, and widens the documented range of the spawn-zone veil so the inactive map can be dimmed by 80 % (plan 2 sets it).

## Scope

- In: `render::drawScoreboardIn` (the existing scoreboard body with a caller's columns, in a caller's rect); `drawScoreboard` re-expressed through the same body; the `FrameScene::spawn_zone_veil` comment's range.
- Out: any caller (plan 4); the column choice itself (`ui::compactScoreboardColumns`, plan 1); any backend change (both backends already blend the veil at any alpha in [0, 1]: `SpawnZoneRenderer::render` `\pre veil_alpha in [0, 1]`, `drawBirdsEyeView` "at that alpha").

## Current state

- `render/hud_common.hpp` (`//src/unbound/render:hud_common`): `drawScoreboard(rows, mode, palette, window_width, window_height)` places an auto-resizing window at (w/2, 0.12 h), pivot top-centre, and draws one shared table: a "player" column plus `ui::visibleScoreboardColumns(mode)`, one block per team from `ui::layoutScoreboard(rows)`, each framed in the team's effect colour, the team name row tinted.
- `render/renderer_api.hpp` (`//src/unbound/render:api`): `FrameScene::spawn_zone_veil` documented as "its alpha in [0, ui::k_spawn_veil_max_alpha]".

## Design

- `hud_common.cpp`: move the window-independent part of `drawScoreboard` (from `layoutScoreboard` through the block frames) into a file-local function taking the column list; `drawScoreboard` keeps its window and passes `ui::visibleScoreboardColumns(mode)`, so its output is unchanged.
- `drawScoreboardIn` opens its own window `"##funnel_scoreboard"` at the rect: `SetNextWindowPos(x, y)`, `SetNextWindowSize(w, h)`, flags NoTitleBar, NoResize, NoMove, NoCollapse, NoSavedSettings, NoScrollbar, NoScrollWithMouse, NoInputs, NoFocusOnAppearing; background alpha `k_hud_panel_bg_alpha` (the value the voice menu uses; include where it lives). The table uses `ImGuiTableFlags_SizingStretchProp` so it fills the rect's width, the player column stretching and the stat columns fixed-fit; rows past the rect's bottom are clipped by the window (no scrolling, no "more" line). Player names longer than their cell are clipped by the table.
- No new dependency: `hud_common` already depends on `//src/unbound/ui:scoreboard_layout`.

### Public API sketch

```cpp
/// \brief Draws the scoreboard as drawScoreboard does (the same blocks, frames and team rows from
///   ui::layoutScoreboard(rows)), with the given `columns` after the player column, inside a
///   fixed window at (`x`, `y`) of size `w` x `h` in the logical UI viewport.
/// \pre An ImGui frame is open; w > 0 && h > 0; `columns` is a subset of
///   ui::visibleScoreboardColumns of the board's mode, in that order.
/// \detail The window takes no input and never scrolls: rows below `y + h` are clipped. The
///   table stretches to `w`: the player column takes the width the stat columns leave. Empty
///   `rows` draws the empty window. ImGui; not unit-tested.
void drawScoreboardIn(std::vector<unbound::ScoreRow> const& rows,
                      std::span<ui::ScoreboardColumn const> columns, ColorPalette const& palette,
                      float x, float y, float w, float h);
```

`renderer_api.hpp`, `FrameScene::spawn_zone_veil` comment becomes: the veil over the map view, 0 = none, alpha in [0, 1]: the refused-pick veil (at most `ui::k_spawn_veil_max_alpha`) or the inactive-map dim (`ui::k_map_inactive_veil_alpha`); rest of the comment unchanged.

### Blast radius

Counted from the BUILD files (the orchestrator re-runs `bazel query` before dispatch):
- `//src/unbound/render:api` (`renderer_api.hpp`, comment only): 86 direct, 155 transitive of ~1050. Step 1 on its own.
- `//src/unbound/render:hud_common`: 6 direct, 10 transitive.

Expected size: 3 files, 1 module, about 20 coder turns.

## Acceptance criteria

- `drawScoreboardIn` is declared in `hud_common.hpp` with the Doxygen above and defined in `hud_common.cpp`.
- `drawScoreboard`'s signature and drawn output are unchanged (same window position, columns and blocks); `tools/scene_viewer` scenes that show the Tab scoreboard (if any; `scene_fixtures` has scoreboard rows) render as before.
- The `spawn_zone_veil` comment states [0, 1] and names both uses.
- `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

ImGui drawing: no unit test. The reviewer checks that the shared body is one function used by both calls. The art critic sees the compact board in plan 4's screenshots.

## Playtest steps

None here; plan 4 carries them.

## Sequencing

1. `renderer_api.hpp` comment (shared header, own commit).
2. `hud_common.{hpp,cpp}`: extract the body, add `drawScoreboardIn`.

Disjoint from plan 1 (may run in parallel). Plan 2 and plan 4 come after.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
