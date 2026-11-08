# PLAN-shootout-4-line-hud: the shootout line in the scoreboard and the intermission strip

Status: ready (blocked by PLAN-shootout-3-line-wire: start only after it has landed on `main`; it reads `MatchViewState::shootout_lines`)
Pair: low. Display-only: one new pure ui leaf, one scoreboard column following the ctf-only precedent, one strip row set following the slice-wars precedent; no sim, wire or threading change.
Backlog source: none. The developer's decisions D10–D12, from the planning session (D1–D9 are in `docs/plans/PLAN-shootout-1-rules.md`):
- D10: "players should know who's up next".
- D11: both teams' lines are shown to everyone.
- D12: they are shown in the scoreboard, and in the HUD match strip during intermissions.

Concept sources: `guidance/unbound - gametypes.csv` row `shootout (team-duel-mode)`: "… the looser is replaced by his next-in-line team-mate". No deviation or under-playtest file touches it.

## Goal

Every shootout player can read the line:
- in the Tab scoreboard, at all times, as a LINE column: each player's place in its team's line;
- during the intermission, as a "next round" block in the top-centre match strip naming each team's next fighters in order.

PLAN-shootout-3-line-wire delivered the data (`MatchViewState::shootout_lines`); this plan only draws it.

## Scope

In:
- New `src/unbound/ui/shootout_line.hpp|.cpp` (`//src/unbound/ui:shootout_line`): `shootoutLinePosition`, `shootoutLineText`, `k_shootout_strip_names`.
- `ScoreRow::line_position`, filled by `ui::scoreRowsFrom` from the announced lines.
- Scoreboard column `k_line`:
  - shown in k_shootout only, first in table order;
  - in both the Tab board and the compact funnel-column board;
  - its cell reads "-" for 0, and the totals row leaves it blank.
- `MatchHudView::shootout_line_rows`, filled by `app/main.cpp` during a shootout intermission, and drawn by `drawMatchStrip` under a "next round" caption.

Out:
- Any wire, rules or server change (plan 3).
- Sorting scoreboard rows by line: rows keep `scoreRowBefore`.
- A live-phase strip.
- "You: #n" texts.
- Spectator view for waiting players (PLAN-shootout-5-waiting-view).

## Current state

Read on `main` before plan 3; plan 3 adds `MatchViewState::shootout_lines` (`render/session_types.hpp`, `std::array<std::vector<std::uint64_t>, k_max_teams + 1>`, per team id, front first, empty outside shootout).

What the lines mean, as announced (plan 3, `shootoutShownLine`):
- live: the current round's remaining line, fighter first;
- intermission (not match over): the next round's line;
- otherwise: empty.

Scoreboard data:
- `src/unbound/render/view_state.hpp:416` `ScoreRow{name, team_id, kills, deaths, damage_dealt, damage_taken, top_speed_mm_s, captures, returns, score, present}` is in `//src/unbound/render:api` (181 rdeps). It has no agent id.
- `src/unbound/ui/session_derivations.cpp:143` `scoreRowsFrom(stats, roster, others, bot_suit_memory)` builds one row per `PlayerScore` (which has `agent_id` and `team_id`), drops spectators and sorts by `scoreRowBefore`. Its only caller is `src/unbound/shell/frame_assembly.cpp:502`, which has `view` (`SessionView`, with `match`, a `MatchViewState`, at `shell/session_datums.hpp:338`).

Scoreboard columns (`src/unbound/ui/scoreboard_layout.hpp`):
- `ScoreboardColumnId` (8 ids, `k_score` last), `ScoreboardTotals`, `ScoreboardColumn{id, field, total_field, aggregate, ctf_only}`, `k_scoreboard_columns` (`std::array<…, 8>`).
- `visibleScoreboardColumns(mode)` drops `ctf_only` columns outside k_ctf.
- `layoutScoreboard` skips `k_none` columns when totalling.
- `ui/funnel_panels.hpp:225` `compactScoreboardColumns(mode)` keeps k_kills, k_deaths and k_score.

Scoreboard drawing (`src/unbound/render/hud_common.cpp`):
- `scoreboardColumnLabel` (line 128) and `scoreboardWideColumnLabel` (line 150) switch on the id.
- `scoreboardStatText` (line 184) formats a cell.
- `drawScoreboardTotalsCells` (line 251) draws `totals.*total_field` for every column, `k_none` ones included.
- `scoreboardCompactWidths` (line 203) measures cells and totals.
- `drawScoreboard` (line 396) is called by both renderers (`renderer2d_impl.cpp:241`, `renderer3d_impl.cpp:689`). `drawScoreboardIn` is called by `app/main.cpp:1691` with `compactScoreboardColumns(view->match.mode)`.

Match strip:
- `src/unbound/render/renderer_api.hpp:170–199` `MatchHudView` has `front_label` (slice wars), `spectating`, `queue_position` and `up_next_name`.
- `hud_common.cpp:434` `drawMatchStrip` is the auto-sized ImGui window at top centre, `k_match_hud_top_px` = 72 px below the top, under the `score` element. It draws `front_label` and the ladder spectator line.
- `matchStripHasContent` (line 470).
- `app/main.cpp:1773–1813` fills `MatchHudView` from `view->match`, with names through `name_for` (`shell::displayName`).
- `world/team_palette.hpp:67` `teamDisplayName(team_id)` gives "CORE"/"DEEP"/…

UI font: 13 logical px, ImGui's default vector font (`render/imgui_ui_scale.cpp:10`). Player names are at most `k_max_player_name_bytes` = 32 bytes (`net/messages.hpp:131`).

## Design

Modules:
- ui: new leaf, `scoreboard_layout`, `funnel_panels`, `session_derivations`;
- render: `:api`'s `ScoreRow` and `MatchHudView`, and `hud_common.cpp`;
- shell: one call in `frame_assembly.cpp`;
- app: `main.cpp`.

About 11 files. Four modules, because display data passes api → ui → shell → render → app; each edit outside the new leaf is a few lines.

New dependency edges: `ui:shootout_line` depends on `//unbound/game:game_mode` (`k_max_teams`) only. `ui:session_derivations` gains `:shootout_line`; ui → ui and ui → game are allowed. No package edge is new.

Numbers:
- `k_shootout_strip_names = 3`, an engineering choice bounding the strip's width. Worst case per row: a team name (at most 4 characters), ": ", 3 names of 32 bytes, 2 × " > " and " +NN", about 112 characters. At the 13 px UI font's ≈ 7–8 px advance that is ≤ 900 logical px, inside the 1280 px of a 720p window and the 1920 of 1080p. Derived from the font size, not measured; the playtest checks it.
- The column label is "LINE" (short and wide).

Behaviour:
1. **`ScoreRow::line_position`** (`std::int64_t`, default 0): `shootoutLinePosition(match.shootout_lines, row's team_id, row's agent_id)`.
   - 1 = the front: the fighter while live, or the next round's opener in the intermission.
   - 0 = not in the shown line: eliminated, joined after the round began, warmup, or not shootout.
2. **Column `k_line`**:
   - inserted first in `ScoreboardColumnId` and in `k_scoreboard_columns` (so the array grows to 9);
   - `field = &ScoreRow::line_position`, `total_field = &ScoreboardTotals::line_position` (a new, never-filled member);
   - aggregate `k_none`;
   - new flag `shootout_only = true`; every other column has `shootout_only = false`.
   - `visibleScoreboardColumns(mode)` keeps a column when `(!ctf_only || mode == k_ctf) && (!shootout_only || mode == k_shootout)`.
   - `compactScoreboardColumns` also keeps `k_line`, in table order, so the compact board reads LINE, K, D, SCORE in shootout.
3. **Drawing:**
   - `scoreboardStatText(k_line, v)` is "-" for v ≤ 0 and the integer otherwise.
   - The totals row draws an empty cell for every `k_none` column, and `scoreboardCompactWidths` does not measure `k_none` totals. No column was `k_none` before, so nothing else changes.
   - Both label switches return "LINE" for `k_line`.
4. **Strip:**
   - `main.cpp` fills `match_view.shootout_line_rows` only when `match.mode == k_shootout` and `match.phase == k_intermission`. In that case, for every team t in [1, team_count] whose `shootout_lines[t]` is non-empty, in ascending t, it adds `ui::shootoutLineText(teamDisplayName(t), names)`, with names = `name_for(id)` for each id in order. Otherwise the field stays empty.
   - `drawMatchStrip` draws, when the rows are non-empty and after `front_label` and the ladder spectator line, "next round" and then one text line per row.
   - `matchStripHasContent` is also true when the rows are non-empty.
   - Text colour: the strip's default text colour (as `front_label`).

### Public API sketch

`src/unbound/ui/shootout_line.hpp`:

```cpp
/// \brief How many names a strip row lists before it summarises the rest as " +n".
inline constexpr std::size_t k_shootout_strip_names = 3;

/// \brief The 1-based place of `agent_id` in `lines[team]` (front = 1); 0 when `team` is above
///   k_max_teams or `agent_id` is not in that line. Pure.
[[nodiscard]] std::int64_t shootoutLinePosition(
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& lines, std::uint8_t team,
    std::uint64_t agent_id);

/// \brief One strip row: `team_name` + ": " + the first k_shootout_strip_names entries of
///   `names` joined with " > ", then " +<n>" when n more names follow. `team_name` + ": -" for
///   an empty `names`. Pure.
/// \detail E.g. ("CORE", {"Ann", "Bob"}) -> "CORE: Ann > Bob";
///   ("DEEP", {"a", "b", "c", "d", "e"}) -> "DEEP: a > b > c +2".
[[nodiscard]] std::string shootoutLineText(std::string_view team_name,
                                           std::span<std::string const> names);
```

`src/unbound/render/view_state.hpp`, `ScoreRow` (appended):

```cpp
    // The 1-based place of this player in its team's shootout line as announced
    // (MatchViewState::shootout_lines; ui/shootout_line.hpp shootoutLinePosition): 1 is the
    // front. 0 = not in the shown line (eliminated, waiting for the next round, warmup, every
    // other mode).
    std::int64_t line_position = 0;
```

`src/unbound/render/renderer_api.hpp`, `MatchHudView`:

```cpp
    // Shootout intermission only: one row per team with a next-round line,
    // ui::shootoutLineText's format, ascending team id; drawn under "next round" in the match
    // strip. Empty in every other mode and phase.
    std::vector<std::string> shootout_line_rows;
```

`src/unbound/ui/session_derivations.hpp`:

```cpp
/// … (existing text) …; `ScoreRow::line_position` is
///   shootoutLinePosition(shootout_lines, the row's team_id, the row's agent_id).
[[nodiscard]] std::vector<ScoreRow> scoreRowsFrom(
    std::vector<PlayerScore> const& stats, std::vector<AgentIdentity> const& roster,
    std::span<PlayerState const> others,
    std::unordered_map<std::uint64_t, suit::SuitType> const& bot_suit_memory,
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& shootout_lines);
```

`frame_assembly.cpp:502` passes `view.match.shootout_lines`.

`src/unbound/ui/scoreboard_layout.hpp`: `ScoreboardColumnId::k_line` first; `ScoreboardTotals::line_position`; `ScoreboardColumn::shootout_only`; `k_scoreboard_columns` with 9 entries. `visibleScoreboardColumns`' doc becomes:

> the columns to draw for `mode`, in table order: a column is kept when it is not ctf_only or mode is k_ctf, and it is not shootout_only or mode is k_shootout (so k_line only in shootout, captures/returns only in ctf, k_score always last).

`compactScoreboardColumns`' doc: "… whose id is k_line, k_kills, k_deaths or k_score, in that table's order".

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/render/view_state.hpp`, `renderer_api.hpp` | `//src/unbound/render:api` | 181 |
| `src/unbound/ui/scoreboard_layout.hpp` | `//src/unbound/ui:scoreboard_layout` | 32 |
| `src/unbound/ui/funnel_panels.hpp` | `//src/unbound/ui:funnel_panels` | 19 |
| `src/unbound/ui/session_derivations.hpp` | `//src/unbound/ui:session_derivations` | 10 |
| `src/unbound/ui/shootout_line.hpp` | new | 0 |

The `render:api` edits are two data members and comments: step 1, alone. Expected size: about 11 files, 4 modules, 40–60 coder turns.

### Derived data

None:
- `configs/*.hud.cfg` HUD layouts are unchanged (the strip is not a layout element);
- no snapshot, replay or wire change; no baked data.

## Acceptance criteria

1. `ui::shootoutLinePosition` and `ui::shootoutLineText` exist with the sketched contracts, and `k_shootout_strip_names` is 3.
2. `visibleScoreboardColumns(k_shootout)` starts with `k_line`; `visibleScoreboardColumns(m)` contains no `k_line` for every other `m` in `k_all_mode_kinds`; the ctf columns appear only for k_ctf, as before; `k_score` is last in every mode.
3. `compactScoreboardColumns(k_shootout)` is LINE, K, D, SCORE; for every other mode it is unchanged (K, D, SCORE).
4. `scoreRowsFrom` sets `line_position` per row from the given lines, and 0 for rows not in their team's line.
5. In a shootout intermission with non-empty lines, the match strip shows "next round" and one row per team in `shootoutLineText` format. In live and warmup it shows no such rows. It never shows them outside shootout.
6. At 720p and 1080p, a strip row with three 32-character names stays inside the window (P-MOD-63).
7. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

Do not pin: pixel positions, colours, the font's widths, ImGui draw calls.

`shootoutLinePosition`:
- the first id → 1;
- the third → 3;
- an absent id → 0;
- an empty line → 0;
- team 0 with an empty index 0 → 0;
- team `k_max_teams` + 1 → 0, with no out-of-range read;
- agent id 0 at the front → 1.

`shootoutLineText`:
- empty names → "<team>: -";
- 1, 2 and 3 names → joined with " > ", no suffix;
- 4 names → first 3 then " +1";
- 7 names → " +4";
- names containing spaces are kept as they are.

`visibleScoreboardColumns` and `compactScoreboardColumns`: one case per `k_all_mode_kinds` entry, for criteria 2 and 3.

`layoutScoreboard` (existing test file): with `k_line` present, a block's total has `line_position` 0 whatever the rows hold (the `k_none` aggregate).

`scoreRowsFrom` (existing test file):
- `PlayerScore`s for agents on teams 1 and 2, with lines {1: [a, b], 2: [c]}: a → 1, b → 2, c → 1;
- an agent on team 1 not in the line → 0;
- a spectator row is dropped as before;
- the sort is unchanged (`scoreRowBefore`).

Smoke: a scene-free shell test is not needed. The end-to-end path is the playtest below, because the strip is ImGui output.

## Playtest steps

`P-MOD-62` and `P-MOD-63`. They are the next free numbers after `P-MOD-61` (plan 2); `P-MOD-60` was plan 1's and is not written to PLAYTEST (series log D2).

**P-MOD-62, the line in the scoreboard and the intermission strip.**

Setup: `./play --host` on `drop`, server config `game_mode = shootout`, `intermission_s = 8`. Three joiners, two per team. All `/ready`.

Steps:
1. Live, hold Tab.
   - Correct: the board's first column is LINE. On each team the fighter reads 1 and the waiting teammate 2.
   - Kill a fighter: its row reads "-" and its teammate's reads 1 within about a tick.
   - In the spawn screen's compact board, LINE shows too.
2. Kill the last fighter of a team.
   - Correct: for the 8 s intermission, the top-centre strip shows "next round" and one row per team, e.g. "CORE: Ann > Bob", each team's next opener first.
   - The next ROUND starts with exactly those players as fighters, and the board's LINE column agrees with the strip.
3. During live and warmup: no "next round" rows. In tdm, duel or ctf there is no LINE column.

Wrong: the strip shows a different opener than the one who spawns; LINE shows 0 instead of "-"; the totals row shows a number under LINE; the column appears in another mode.

**P-MOD-63, strip width at both resolutions.**

Setup as P-MOD-62, with three players named with 32 characters each on one team (`player_name` in each client's config). Run the host at 1280×720, then at 1920×1080.

Correct: in the intermission, that team's row ("CORE: <32 chars> > <32 chars> > <32 chars>") stays inside the window with margin, centred under the score element, overlapping neither the top-left fps/chat nor the top-right panel column.

Wrong: the row clipped at a window edge; the strip covering the score element.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1. **Render data, alone.** `ScoreRow::line_position` (`render/view_state.hpp`) and `MatchHudView::shootout_line_rows` (`render/renderer_api.hpp`), both unread.
2. **Pure ui.** New `src/unbound/ui/shootout_line.hpp|.cpp` and its `BUILD.bazel` target.
3. **Scoreboard model.** `scoreboard_layout.hpp` (`k_line`, `shootout_only`, totals member, filter) and `funnel_panels.hpp` (`compactScoreboardColumns`). In `hud_common.cpp`: labels, "-" text, blank `k_none` totals, width measure. The column shows in shootout, reading "-" everywhere until step 4.
4. **Rows.** `scoreRowsFrom`'s new parameter and `line_position`, plus its one caller in `shell/frame_assembly.cpp`. Existing test call sites of `scoreRowsFrom` must still compile: pass them a default-constructed lines array (`{}`), a mechanical change with no new assertions.
5. **Strip.** `app/main.cpp` fills `shootout_line_rows`; `hud_common.cpp` `drawMatchStrip` and `matchStripHasContent` draw it.

Runs after PLAN-shootout-3-line-wire. Parallel with any plan that touches none of `render/view_state.hpp`, `render/renderer_api.hpp`, `render/hud_common.cpp`, `ui/scoreboard_layout.hpp`, `ui/funnel_panels.hpp`, `ui/session_derivations.*`, `shell/frame_assembly.cpp` or `app/main.cpp`. Note: `main.cpp` is a common conflict file.

## Out of scope / follow-ups

- PLAN-shootout-5-waiting-view (session, shell, ui). Decisions recorded in PLAN-shootout-1-rules "Out of scope / follow-ups":
  - waiting players get the spectator follow view of their team's fighter;
  - M opens the spawn screen to change loadout and spot as a recorded, non-spawning request;
  - `ui::wantsPromotionSpawn` asks in shootout only in warmup;
  - `ui::isLocalDuelist` is ladder-only;
  - one shared body-allowed predicate in `//unbound/game`.
  - Its waiting state can read the viewer's own place from `MatchViewState::shootout_lines`.
- Sorting scoreboard rows by line, and a live-phase strip, if playtests ask for them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; no real preconditions (both are total).
- [x] One new number (`k_shootout_strip_names` = 3, engineering choice with its width derivation); every criterion recomputed from it.
- [x] Current state cited from code read for this plan (file:line).
- [x] No geometry premise. The strip width is derived from font size, not probed; P-MOD-63 checks it at 720p and 1080p.
- [x] P-MOD-62/63 free (PLAYTEST ends at P-MOD-59; 60 unwritten per series log D2, 61 is plan 2's); no scene shots; no "with tests" in steps.
- [x] No new package edge; the new ui leaf depends on game only.
- [x] Blast radius filled in; the `render:api` data edit is step 1 alone.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
