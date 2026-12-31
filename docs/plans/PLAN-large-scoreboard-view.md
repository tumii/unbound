# PLAN-large-scoreboard-view: the large scoreboard's layout and drawing

Status: ready
Pair: normal
Backlog source: docs/plans/PLAN-RUNWAY-spectating.md "The large scoreboard during the game"
Concept sources: none (no CSV row covers the scoreboard)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of three plans. Needs `PLAN-live-match-counts.md` merged (`ScoreRow::counts`). `PLAN-large-scoreboard-key.md` puts the board into the game.

## Goal

A board that looks like the match-end table but shows the running match: every column of the mode, every player by scrolling, and the spectators group with its clickable line. This plan builds and draws it; the scene viewer shows it, the game does not open it yet.

## Scope

- In: a pure layout from live score rows; the drawing; one open/closed state of the spectators group for both boards; stat columns as wide as their text; a scene-viewer flag.
- Out: the key, the cursor and input gating (third plan); weapon accuracy and awards; the Tab board's look; ISSUE 26-12-22-45 for the Tab board; marking the local player's row.

## Current state

- `src/unbound/ui/match_summary_layout.hpp`: `layoutMatchSummary(MatchSummary, unit)` gives title, verdict, columns, blocks and awards. A duel with kind `k_map` gives one block (team 0), a duel `k_match` gives cards. Its `\pre` says at most 64 rows, but the function has no such limit (`match_summary_layout.cpp`, read for this plan).
- `src/unbound/app/match_summary_screen.cpp`: `drawBlock` draws one framed team table; stat columns stretch with weight 1 against the name's 3. In CTF (eleven columns) that is about 85 px per column at 1200 px, so "Carrier assists" may clip (ISSUE 26-10-29-21 (f)). Panel at most 1200 x 640 logical px.
- `src/unbound/render/hud_common.cpp`: `drawSpectatorGroup(list, open)` (anonymous namespace) draws the framed group and returns whether its line was clicked; `drawScoreboard` keeps open/closed in the "Scoreboard" window's ImGui state storage, so no other window can share it. `ScoreboardSpectators::start_open` is its first value (`FrameScene::spectators_start_open`, scene viewer only).
- ImGui 1.92.8: `NewFrame` begins the implicit window "Debug##Default", and `GetStateStorage()` and `GetID()` use the current window. Called with no window begun by the caller, both therefore mean that implicit window, one per context.
- `tools/scene_viewer`: `--scoreboard` fills `FrameScene::scoreboard` from `sceneScoreRows`; `--scoreboard-spectators <n>[,open]` adds the group; app panels are drawn between `beginFrame()` and `drawFrame()`.

## Design

- **Layout**: new leaf `src/unbound/ui/live_scoreboard.{hpp,cpp}`, target `//src/unbound/ui:live_scoreboard`, deps `:match_summary_layout`, `//src/unbound/render:api`, `//src/unbound/render:speed_unit`, `//unbound/game:game_mode`, `//unbound/game:player_role`, `//unbound/state:match_stats`. It copies each `ScoreRow` into a `SummaryRow`, calls `layoutMatchSummary` with kind `k_map`, and replaces title and verdict. No accuracy and no awards follow because the rows carry none.
- The `\pre` on 64 rows of `layoutMatchSummary` goes: a live table may hold more rows (departed players), and the function handles any number.
- **Shared open/closed state** in `hud_common`: `spectatorGroupOpen` / `setSpectatorGroupOpen` use the implicit window's state storage and are called outside any window. `drawScoreboard` reads the state before its `Begin` and writes it after its `End`. So a group opened on one board is open on the other.
- `drawSpectatorGroup` moves out of the anonymous namespace into `hud_common.hpp`.
- **Drawing**: `drawLiveScoreboard` in `app/match_summary_screen.{hpp,cpp}`, reusing `drawBlock`. New dep `//src/unbound/render:hud_common`, `//unbound/state:spectator_list`.
  - One centred window "##live_scoreboard", the same size rule as the summary (at most 1200 x 640), background alpha 0.85 (`k_live_board_bg_alpha`; the world behind stays visible because the player keeps moving), no dim, no title bar, not movable, no saved settings, `NoNav` on the window and its child: Space and the arrow keys belong to the game and must not press the line.
  - From top to bottom: the title at `k_title_font_scale`; a separator; the scrolling rows area; the hint "Tab / Esc: close" in the hint colour.
  - The rows area holds the blocks in layout order, then, with `spectators.total > 0`, the spectators group. The names open **below** their line, so the line does not move when it opens or closes.
  - The window takes mouse input; the wheel scrolls the rows area.
- **Column widths**: `drawBlock` stops stretching stat columns. Each stat column is `WidthFixed` at the widest text (header and cells) over **all** blocks of the layout, computed once per draw, so both teams' columns line up; the player column stretches. The match-end table uses the same helper and gets the same widths. When the fixed widths leave the player column under 160 logical px, all columns stretch as today.
- **Scene viewer**: `--scoreboard-large` draws this board instead of the Tab board, from the same rows, `match_state.team_scores` and the script's mode, with `--scoreboard-spectators` feeding its group. New dep of `scene_viewer`: `//src/unbound/app:match_summary_screen`, `//src/unbound/ui:live_scoreboard`.

### Public API sketch

```cpp
// src/unbound/ui/live_scoreboard.hpp
/// \brief The running match as the match-end table: layoutMatchSummary's columns, headers, blocks
///   and row order for `mode`, from live rows. Pure.
/// \detail Always k_table, a duel too (one block). Title "SCOREBOARD", empty verdict, no awards,
///   no accuracy lines, no winner on any block or player. A block's team_score is
///   team_scores[team_id] for a numbered team, else 0. Each cell is summaryCell of the row's own
///   numbers; a row without a role reads k_flex. Rows on k_spectator_team are left out. Any number
///   of rows; no rows gives no blocks, except a duel, which gives one block without players.
[[nodiscard]] MatchSummaryLayout layoutLiveScoreboard(
    std::span<ScoreRow const> rows, ModeKind mode,
    std::array<std::int64_t, k_max_teams + 1> const& team_scores);

// src/unbound/render/hud_common.hpp
/// \brief Whether the spectators group is open, on every board alike: as setSpectatorGroupOpen
///   last left it in this ImGui context, `start_open` before the first call of either.
/// \pre An ImGui frame is open and the caller has begun no window.
[[nodiscard]] bool spectatorGroupOpen(bool start_open);

/// \brief Opens or closes the spectators group on every board.
/// \pre As spectatorGroupOpen.
void setSpectatorGroupOpen(bool open);

/// \brief Draws the framed spectators group at the current window's cursor: the label, and under
///   it the names while `open`. Returns whether the label took a left click this frame.
/// \pre A window is open; list.total > 0; list.names.size() <= list.total.
[[nodiscard]] bool drawSpectatorGroup(SpectatorList const& list, bool open);

// src/unbound/app/match_summary_screen.hpp
/// \brief Draws the large scoreboard in the logical UI viewport `window_width` x `window_height`:
///   one centred window at most 1200 x 640 logical px with the title, a scrolling area with one
///   framed table per block and the spectators group under them, and the hint "Tab / Esc: close".
/// \detail Takes the mouse: the wheel scrolls, a left click on the group's label flips it
///   (render::setSpectatorGroupOpen, so the Tab board follows). The names open below the label,
///   which stays where it is. Takes no keyboard input. `spectators.total` 0 draws no group.
///   `spectators_start_open` is the group's first value in a run.
/// \pre An ImGui frame is open, no window is begun, spectators.names.size() <= spectators.total.
void drawLiveScoreboard(ui::MatchSummaryLayout const& layout, SpectatorList const& spectators,
                        bool spectators_start_open, ColorPalette const& palette, int window_width,
                        int window_height);
```

`drawScoreboard`'s Doxygen changes its last sentences to: "Open or closed is one state for every board (spectatorGroupOpen), kept for the run; `start_open` is its first value." Its `\pre` gains "the caller has begun no window".

`tools/scene_viewer/scene_script.hpp`: `bool scoreboard_large = false;` documented as "`--scoreboard-large`: the large scoreboard instead of the Tab board. Needs `--scoreboard`, else `"--scoreboard-large needs --scoreboard"` (checked after every flag is read)."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `match_summary_layout.hpp` (comment only) | `//src/unbound/ui:match_summary_layout` | 49 |
| `hud_common.hpp` | `//src/unbound/render:hud_common` | 30 |
| `match_summary_screen.hpp` | `//src/unbound/app:match_summary_screen` | 14 |

No shared header. About 13 files with BUILD files and the viewer; about 80 coder turns.

### Derived data

None. ISSUE 26-10-29-21: the header half of (f) is fixed by the column widths; the coder removes that half from the issue file and keeps the accuracy-line half.

## Acceptance criteria

- For every mode, the columns and headers of `layoutLiveScoreboard` equal `summaryColumns(mode)` and their `summaryHeader`.
- A click on the group's line on the large board opens the group on the Tab board as well, and the other way round.
- The line's vertical position on the large board is the same closed and open.
- `drawScoreboard` still passes the existing `DrawScoreboardTest` cases unchanged.
- In the scene batch (below) no header is cut in CTF at 1280x720 and 1920x1080, both teams' stat columns line up, and the window lies inside the viewport.
- New scene batch `tools/scene_viewer/scenes/match_e_large_scoreboard.sh`: CTF and TDM, each at 1280x720 and 1920x1080, with `--scoreboard --scoreboard-large` and `--scoreboard-spectators 5`, once closed and once `,open`. The coder follows `match_d_scoreboard_spectators.sh`.

## Test contract

- `layoutLiveScoreboard`: CTF, TDM, FFA, duel (one block, no cards) and shootout; present before departed rows; a team score reaches its block, a teamless block has 0; a spectator-team row is left out; each count of `ScoreRow::counts` reaches its own column (all different values); a row without a role; no rows; more than 64 rows keep every row.
- `spectatorGroupOpen` / `setSpectatorGroupOpen`: first call returns `start_open` (both values); after a set, the set value whatever `start_open` says; a fresh ImGui context starts anew.
- `drawLiveScoreboard` in an ImGui context without a renderer, as `DrawScoreboardTest` does: everything drawn lies inside the viewport at 1280x720 and in a viewport smaller than 1200x640; a watcher list makes it take a click on the label (state flips, seen through `spectatorGroupOpen`); a second click at the same spot flips it back; `total` 0 draws and does not crash.
- Scene script: `--scoreboard-large` with `--scoreboard` in either order; without it the documented error.
- Smoke: score rows of a two-team CTF match through `layoutLiveScoreboard` and `drawLiveScoreboard`, then `drawScoreboard`, in one context.
- Not to test: alpha, colours, exact widths, the 160 px fallback's number.

## Playtest steps

None here; the third plan's step covers the board in the game. The art critic judges the scene batch.

## Sequencing

1. `ui/live_scoreboard.{hpp,cpp}` with its target; the `\pre` of `layoutMatchSummary` removed.
2. `hud_common`: the two state functions, `drawSpectatorGroup` public, `drawScoreboard` on the shared state.
3. `match_summary_screen`: shared column widths in `drawBlock`; ISSUE 26-10-29-21 (f) trimmed.
4. `drawLiveScoreboard`.
5. The viewer flag and the scene batch.

Every step builds.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: 1200 x 640 from the existing screen; 0.85 and 160 px are engineering choices stated above.
- [x] Every "Current state" claim and the ImGui behaviour are cited from code read for this plan (`imgui.cpp` `NewFrame`, `GetStateStorage`, `GetID`).
- [x] No geometric, manoeuvre or search premise; derived data is listed.
- [x] Acceptance names 720p and 1080p.
- [x] No new edge between modules (`app` to `render`, `app` to `ui`, `ui` to `render:api` exist); no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold: no simulation code.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
