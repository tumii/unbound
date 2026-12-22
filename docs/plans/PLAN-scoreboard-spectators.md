# PLAN-scoreboard-spectators: a spectators group on the Tab scoreboard

Status: ready
Pair: normal
Backlog source: docs/plans/PLAN-RUNWAY-spectating.md, follow-up "Spectators on the scoreboard" (developer, 2026-12-22)
Concept sources: none (no `guidance/` row covers a spectator list)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The Tab scoreboard shows who watches: a group under the team blocks, folded to its number by default, opened by a click to show the names.
It uses `SessionView::spectators` (`GameHost::spectators`, on `main` since 93a29fa91), so joiners that never spawned are in it by name.

## Scope

- In: the group on the Tab scoreboard (3D and 2D), its click, the room it takes from the team rows, and a scene-viewer flag to photograph it.
- Out: cleaning names and the wording of the stand-in for a missing one (`PLAN-player-names.md`); the compact scoreboard in the spawn screen's column (`drawScoreboardIn`; it takes no input); the match summary; a large scoreboard with a key of its own (next follow-up); freeing the cursor while Tab is held; any mark for a player who picked a team and has not spawned; ISSUE 26-12-10-01 (the own row can fold away).

Decided by the developer, 2026-12-22:

- Joiners that never spawned are listed by name.
- The click works only with a free cursor (spectating, map and spawn screen). The group stays open or closed as it was left, so in play Tab shows that state. Aim and fire are untouched.

## Current state

Read on `main` at e7b2db4e3.

- `render::drawScoreboard` (`src/unbound/render/hud_common.cpp:433`) draws the auto-sized ImGui window "Scoreboard" from 12 % of the height down. `ui::scoreboardRowCapacity` and `ui::fitScoreboardBlocks` (`src/unbound/ui/scoreboard_layout.hpp`) fit the rows above a 12 px bottom margin. Both backends call it when `FrameScene::show_scoreboard` is set (`renderer3d_impl.cpp:718`, `renderer2d_impl.cpp:299`).
- `ui::scoreRowsFrom` drops rows on `k_spectator_team`, so spectators are not on the board today.
- `assembleFrame` (`src/unbound/shell/frame_assembly.cpp:633`) sets `overlays.show_scoreboard` (Tab held with the chat field closed, or a camera track); `buildAssembledScene` copies it into the `FrameScene`.
- `wantsRelativeMouse` (`src/unbound/shell/mouse_mode.hpp`) decides whether the mouse is captured; the shell keeps the result in `m_relative_mouse` (`shell.cpp:593`) before it fills the `AssemblyContext` (`shell.cpp:835`).
- Routing ignores a left press for the map, the spectator camera and the spectator HUD while ImGui wants the mouse (`routing.cpp:675-685`), which it does over a window that takes mouse input.
- ImGui is 1.92.8. A window with `ImGuiWindowFlags_NoMouseInputs` is skipped by its hover test (`imgui.cpp:6229`), and `NavUpdateCreateTabbingRequest` returns early for a window with `NoNavInputs`, so the held Tab key does not step through the board's items.
- `ImGui::GetStateStorage()` belongs to the window and lives as long as the ImGui context, which `main.cpp:1022` creates once per run; a 2D/3D swap keeps it.
- The UI font is 13 px (`render/imgui_ui_scale.cpp`).

## Design

**Layout** is pure and lives in a new leaf `src/unbound/ui/spectator_group.hpp`: the label, the lines of names and how many rows the group takes.

- 3 names per line, at most 6 lines, so at most 18 cells. Engineering choice: three 32-byte names fit 1280 px, and six lines leave the teams most of the board.
- Everyone fits: every name has a cell. Otherwise 17 names and "+N more" in the last cell, with N = `total` - 17.

**Drawing.** With `total` 0 nothing is drawn and the board is as today. Otherwise, under the team table and in the same window:

- `ImGui::Dummy` of `k_scoreboard_block_gap_px`, then a second table of 3 columns (`ImGuiTableFlags_SizingFixedFit`);
- its first row is an `ImGui::Selectable` with `ImGuiSelectableFlags_SpanAllColumns` and the label `<spectatorGroupLabel>###spectators`; while the group is open the lines of names follow;
- a frame around it like the team blocks', in the new neutral grey `k_scoreboard_spectator_frame_color` = `IM_COL32(170, 170, 170, 255)` in `hud_overlay_tuning.hpp`.

**Names** are drawn as the view holds them, each with `ImGui::TextUnformatted`: never as a format string and never as a widget label.
This plan does not clean them. `PLAN-player-names.md` does that for every name in the view, the roster's included, and neither plan waits for the other.
A joiner is on the list before its name arrives, because a client announces its identity only after its Welcome. For that moment the server sends a stand-in, "unnamed" today and "connecting..." with `PLAN-player-names.md`; the group shows it like any name.

**Open or closed** is one bool in the Scoreboard window's state storage: `ImGui::GetStateStorage()->GetBoolRef(ImGui::GetID("spectators_open"), start_open)`. A click on the first row flips it. It survives letting go of Tab, map changes and a 2D/3D swap, and starts closed with every run.

**Click only with a free cursor.** The window always gets `ImGuiWindowFlags_NoNav`, and also `ImGuiWindowFlags_NoMouseInputs` while the mouse is captured. The renderer does not decide that itself: `AssemblyContext::relative_mouse` = `m_relative_mouse`, `SceneOverlays` and `FrameScene::scoreboard_clickable` = `!context.relative_mouse`.

**Room.** The group's height comes off the table height before `scoreboardRowCapacity`: rows x (text line height + 2 x `CellPadding.y`) + `k_scoreboard_block_gap_px` + 2 x `ItemSpacing.y`.
At 1280x720 and UI scale 1 with two teams (17 px rows, 585 px for the tables, 6 fixed rows) the players get 27 rows without a group, 26 with a closed one and 20 with a full open one. At 16v16 each team then shows at least 9 players and "+N more".

**Scene viewer.** `--scoreboard-spectators <n>[,open]`, n from 1 to 128: names `Spectator_With_A_Long_Name_001` and on, the first 32 of them, `total` = n. Not clickable. Without `--scoreboard` it is a parse error.

Threads, config, wire, map format: none. `docs/KEYS.md` gets a row from the orchestrator: "Scoreboard: click the Spectators line to show or hide the names | LMB | Tab held, cursor free (spectating, map and spawn screen)".

### Public API sketch

`src/unbound/ui/spectator_group.hpp` (new, header-only, target `//src/unbound/ui:spectator_group`):

```cpp
/// \brief Names in one line of the open group.
inline constexpr std::size_t k_spectator_names_per_line = 3;
/// \brief The most lines the open group shows under its label.
inline constexpr std::size_t k_spectator_max_lines = 6;

/// \brief The group's first line: "+ Spectators: <total>" closed, "- Spectators: <total>" open.
///   Pure.
[[nodiscard]] std::string spectatorGroupLabel(std::uint8_t total, bool open);

/// \brief The open group's cells, line by line. Pure.
/// \detail With cells = k_spectator_names_per_line * k_spectator_max_lines: when `list.total` is at
///   most `cells` and every one of them is named (names.size() == total), all names in order.
///   Otherwise the first min(names.size(), cells - 1) names, then one cell
///   "+<total - names shown> more". Every line but the last has k_spectator_names_per_line cells;
///   no line is empty. `total` 0: no lines.
/// \pre list.names.size() <= list.total.
[[nodiscard]] std::vector<std::vector<std::string>> spectatorGroupLines(SpectatorList const& list);

/// \brief How many text rows the group takes: 0 when `list.total` is 0, 1 closed,
///   1 + spectatorGroupLines(list).size() open. Pure.
/// \pre as spectatorGroupLines.
[[nodiscard]] std::size_t spectatorGroupRows(SpectatorList const& list, bool open);
```

`render/renderer_api.hpp`, in `FrameScene` after `scoreboard`; `SceneOverlays` gets the first two as well:

```cpp
/// Who watches the match: the group under the scoreboard's teams. Read only while
/// show_scoreboard; total 0 draws no group.
SpectatorList spectators;
/// The scoreboard takes mouse input: false while the window holds the mouse in relative mode.
bool scoreboard_clickable = false;
/// The spectators group starts open the first time a run draws it (scene viewer only).
bool spectators_start_open = false;
```

`render/hud_common.hpp`:

```cpp
/// \brief The spectators group of the Tab scoreboard as this frame wants it.
struct ScoreboardSpectators {
    SpectatorList const& list;
    bool clickable = false;
    bool start_open = false;
};

/// (the existing brief and detail stay; added to the detail)
///   Under the blocks, with `spectators.list.total` above 0, a framed group: ui::spectatorGroupLabel
///   and, while open, ui::spectatorGroupLines. Its height comes off the rows the blocks may take. A
///   left click on the label flips it, only while `spectators.clickable`; without that the window
///   takes no mouse input at all. Open or closed is kept for the run, across hiding the board;
///   `start_open` is its first value.
void drawScoreboard(std::vector<unbound::ScoreRow> const& rows, ScoreboardSpectators spectators,
                    unbound::ModeKind mode, ColorPalette const& palette, int window_width,
                    int window_height);
```

`shell/frame_assembly.hpp`: `AssemblyContext::relative_mouse` ("The window holds the mouse in relative mode this frame."). `assembleFrame`'s Doxygen adds: `spectators` is a copy of `*view.spectators` while `show_scoreboard`, else empty; `scoreboard_clickable` is `!context.relative_mouse`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `render/renderer_api.hpp` (three fields) | `//src/unbound/render:api` | 330 |
| `render/hud_common.hpp` | `//src/unbound/render:hud_common` | 30 |
| `shell/frame_assembly.hpp` | `//src/unbound/shell:frame_assembly` | 22 |

`renderer_api.hpp` is included by most of the tree; its edit is step 1 and is not touched again.
Size: 1 new header, 1 new scene script, about 12 changed files plus BUILD files, in ui, render, shell and `tools/scene_viewer`; the two renderer files and `shell.cpp` change one call or one line each. About 80 coder turns.

New edge: `render:hud_common -> state` in `scripts/dependency_rules.txt` (a pure data leaf; `render:api -> state` is already allowed).

### Derived data

None: no sim, snapshot, wire, replay, map or HUD layout file changes.

## Acceptance criteria

1. With `total` 0 the board draws no group and `fitScoreboardBlocks` gets the same row capacity as before the change.
2. With the mouse captured the Scoreboard window has `NoMouseInputs`; no routing rule changes.
3. The group's height is taken off before `scoreboardRowCapacity`, with the formula under "Room".
4. `drawScoreboardIn` and the match summary are unchanged.
5. `tools/scene_viewer/scenes/match_d_scoreboard_spectators.sh` exists and writes, at 1280x720 and 1920x1080: 3 spectators closed; 3 open; 40 open with 16 players on each of two teams. In every shot the window ends inside the screen and every team name, header and total is whole.
6. `--scoreboard-spectators` is documented in `scene_script.hpp` like its neighbours.

## Test contract

- `spectatorGroupLabel`: closed and open, for one and for several.
- `spectatorGroupLines`, with `cells` computed from the two constants: 0; 1; exactly one full line; one more than a line; exactly `cells` (all named, no "more" cell); `cells` + 1 (`cells` - 1 names and "+2 more"); `total` above the number of names (the "more" cell counts the unnamed too). In every case the names shown plus the N of the "more" cell equal `total`, and the order is kept.
- `spectatorGroupRows`: nobody, closed, open; equal to 1 + the number of lines when open.
- `assembleFrame` / `buildAssembledScene`: with Tab held the view's list reaches the scene; without it the scene's list is empty; `scoreboard_clickable` is the opposite of `relative_mouse`; a camera track's scoreboard carries the list too.
- Scene script: the flag with and without `,open`; 0, 129 and a non-number are errors `invalid --scoreboard-spectators '<v>'`; the flag without `--scoreboard` is the error `--scoreboard-spectators needs --scoreboard`.
- Smoke: a session view with a playing agent and a non-empty `spectators` goes through `assembleFrame` with Tab held and `buildAssembledScene`; the scene shows the board with the list.
- Do not test: pixel positions, colours, the text of ImGui IDs, the values of the two layout constants.

## Playtest steps

- P-HUD-67 Spectators on the Tab scoreboard (`./play --host`, default mode and map, you on a team; a second client `./play --connect 127.0.0.1` that stays on the team step; a third one that spectates (8 on the spawn screen); 3D, 1280x720):
  - As the third client (watching), hold Tab. Correct: "+ Spectators: 2" under the teams; a click on that line opens it, both names show, a second click closes it. Wrong: the click moves the camera or picks a player; the line does not react.
  - Open it, let go of Tab, hold Tab again. Correct: still open.
  - On the host, open it on the map screen (M, then hold Tab), spawn, hold Tab in play and fire while moving the mouse. Correct: the group is open, the view turns and the weapon fires as without Tab. Wrong: a cursor appears, a shot opens or closes the group, the aim stops.

It supersedes no step; P-HUD-66 (the board at 16v16) stays.

## Sequencing

Each step builds on its own.

1. `FrameScene`'s three fields and the `render:api` dep on `//unbound/state:spectator_list`.
2. `ui/spectator_group.hpp` with its target.
3. `AssemblyContext::relative_mouse`, `SceneOverlays`, `assembleFrame`, `buildAssembledScene`, and the line in `shell.cpp`.
4. `drawScoreboard` with both renderer calls, the tuning colour, the BUILD deps and the dependency rule.
5. The scene-viewer flag and `match_d_scoreboard_spectators.sh`.

It cannot run in parallel with a plan that touches `renderer_api.hpp`, `hud_common.*` or `frame_assembly.*`.

## Out of scope / follow-ups

- The large scoreboard during play with a key of its own (runway follow-up): it can free the cursor, so the click works in play there.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on ImGui behaviour is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise. The click itself is not measured; it rests on the cited ImGui code and is a playtest step.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] P-HUD-67 is free in `docs/PLAYTEST.md`; no "with tests" in coder steps.
- [x] One new dependency edge, named above; no include cycle.
- [x] Blast radius filled in; the shared-header edit is step 1.
- [x] Simulation invariants hold (the sim is not touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
