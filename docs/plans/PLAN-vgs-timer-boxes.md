# PLAN-vgs-timer-boxes: the O and D voice-timer boxes on the HUD

Status: ready
Pair: normal
Backlog source: docs/backlog/add-full-vgs.md, follow-up "add on-screen timer: for offense or defense: own or spotted times, max two timers at the same time, time from same peson overwrites that ones timer."
Concept sources: none (HUD layout; no guidance CSV row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second timer plan. Needs `PLAN-vgs-timer-data` (rows, `HudState::offense_timers` / `defense_timers`, `shell::voiceTimerRows`) and `PLAN-vgs-box-style` (`render/hud_element_style.hpp`) merged first.

## Goal

The team sees its capper's announced grab time and its defenders' spotted incoming times as countdowns next to the score, in two small boxes, O and D, that exist only while a time runs. This makes the timed role lines a shared clock for the team instead of a chat line that scrolls away.

## Scope

- In:
  - HUD element `type=voice_timers` with a required `timers=offense|defense`; accepts `team_border` / `team_bg`.
  - Its drawer in `render/hud.cpp`: one line per row, the box only as tall as its rows, fading with its rows, nothing when empty.
  - Two shipped lines under the score (O left of centre, D right), in `configs/default.hud.cfg` and `defaultHudLines()`.
  - `main.cpp` fills `HudState::offense_timers` / `defense_timers` from `shell::voiceTimerRows`.
  - Scene viewer `--voice-timer`, and a scene script that shoots the boxes in the shipped place and in the alternative place the developer asked to see (left of the right speed bar under the event log, mirroring the chat box beside the left bar).
  - Config page: the type row, the `timers=` key, an example line.
- Out: timer rules (previous plan), sounds, scoring influence, spectator layout lines (spectators get no timer element), moving the boxes after the developer has seen the shots (a follow-up line edit if he picks the alternative).

## Decisions (with the developer)

- Two boxes, O (grab times) and D (incoming), each up to two rows (rules in `PLAN-vgs-timer-data`).
- A row is one line; rows stack top-down, soonest end first; a box with one row is one line tall; a box fades out with its last row and draws nothing without rows.
- Default place: under the score, O left of centre, D right of centre. A screenshot of the alternative place is part of this plan's scene batch for the developer.

## Current state

- `render/hud_layout.hpp` (`//src/unbound/render:hud_layout`, 247 rdeps): `HudElementType` (last `k_voice_menu`, `:69`), type names and `typeRequiresSize` (`hud_layout.cpp:199-270`), `team_border_allowed` (`:660`, `voice_menu` added by `PLAN-vgs-box-style`), `serializeHudElement` order, `defaultHudLines()` (`:1237-1343`). `HudElement::font_px` default 16.
- Shipped layout at 1280x720 (`configs/default.hud.cfg`): score `anchor=top offset=0,8 size=440,56` (x 420-860, y 8-64); chat fitted to x 52-396, y 204-444; event log `top-right offset=-8,8 size=396,252` (x 876-1272, y 8-260); right speed bar `anchor=right offset=-8,0`, x 1244-1272, 138 tall after `PLAN-vgs-box-style` (y 291-429); weapons backdrop top y 504 (heavy rows); lines 21-29 empty.
- `render/hud.cpp`: `drawHudLayoutElements` (`:2675`) dispatches by type after `hudElementSceneGateOk` (`:2396-2430`, bar/score gate on `gameplay_hud`); team colours through `hudElementBorderColor` / `hudElementBgColor` (after `PLAN-vgs-box-style`).
- `app/main.cpp:2188` `name_for` (roster display name); `:2207` `buildHudState`; `:2236` spot pings filled after it with `frame.epoch_now_ns`.
- `tools/scene_viewer/scene_script.cpp` flags (`--hud <file>` loads a layout); `tools/scene_viewer/scenes/vgs_menu.sh` is the pattern for a two-size batch.
- `src/unbound/serve/hud_dictionary_test.cc`: every type has a table row and an example line that parses.
- `PLAYTEST.md`: P-VGS-07/08 exist; P-VGS-09 is taken by `PLAN-vgs-labels`.

## Design

### Element

- `HudElementType::k_voice_timers` ("voice_timers"), requires `size=`; new `enum class HudTimerSide : std::uint8_t { k_offense, k_defense }` and `HudElement::timers` (default k_offense). Token `timers=offense|defense`: required on `voice_timers` ("missing required key: timers"), any other word "timers must be offense or defense", on any other type "unknown key: timers". Serialized right after `size=`'s type-specific slot like `team=` for player_list: always on `voice_timers`, never elsewhere.
- `team_border` / `team_bg` allowed on `voice_timers`.
- Gate: `gameplay_hud` (like `bar`).
- Never part of `fitHudLines`' rules (it is placed, not fitted).

### Drawing (`drawVoiceTimersElement`)

Rows = `hud_state.offense_timers` or `defense_timers` by `e.timers`. No rows: nothing. Else, with f = `e.font_px`, pitch = f + 3, pad = 4 (engineering choices, the event log's row look):
- Box: x, y, w from the element rect; height = rows · pitch + 2·pad, at most `rect.h` (rows that do not fit are not drawn). Fill `hudElementBgColor`, outline `e.border_px` in `hudElementBorderColor`, both with their alpha multiplied by the largest row alpha.
- Side letter "O" or "D" at the left of the first row, in the outline colour (white when `border_px` is 0); the rows' text starts after the letter's width plus 6 px on every row.
- Row: seconds right-aligned: `ceil(remaining_ns / 1e9)` + "s" while `remaining_ns > 0`, "0s" while fading; `what` left of the seconds with 6 px between; the name from the text start, clipped 6 px before `what`. Text white with the row's alpha.

### Shipped lines (logical px)

- O: `type=voice_timers name=timers_o anchor=top pivot=top-right offset=-8,80 size=220,40 font=13 bg=#00000070 border=1 team_border=1 team_bg=1 timers=offense`
- D: `type=voice_timers name=timers_d anchor=top pivot=top-left offset=8,80 size=220,40 font=13 bg=#00000070 border=1 team_border=1 team_bg=1 timers=defense`
  (the coder writes both in `serializeHudElement`'s canonical order, as `hud_element_21` / `_22` and in `defaultHudLines`).
- At 1280x720: O x 412-632, D x 648-868, y 80-120 (two rows: 2·16 + 8 = 40; one row 24). Clearances: 16 px under the score (64 -> 80); D's right edge 8 px left of the event log (876); chat starts at y 204. At the other `k_fit_sizes` the centre gap only widens (score and boxes stay centred, the event log and chat keep their corners).
- Name room at 220 px and 13 px font, two-direction route ("front to right") and "45s": about 70 px for the name; longer names are clipped.

### Alternative place (scene batch only)

`left of the right speed bar under the event log`, mirroring the chat box's place beside the left bar: O `anchor=top-right pivot=top-right offset=-52,276 size=220,40`, D the same at `offset=-52,332` (other tokens as shipped). At 1280x720: x 1008-1228 (16 px left of the bar at 1244), O y 276-316 (16 px under the event log's 260), D y 332-372, clear of the weapons backdrop (504). The scene script writes a copy of `configs/default.hud.cfg` with lines 21-22 replaced and passes it with `--hud`.

### Scene viewer

`--voice-timer <offense|defense>:<name>:<what>:<seconds>` (repeatable): appends a `HudVoiceTimer` to that side with `remaining_ns = seconds · 1e9`, alpha 1, or for seconds 0 `remaining_ns = 0` and alpha 0.5 (a fading row); seconds an integer 0..45; a third row on one side, an unknown side, a missing field or a bad number is an error naming the flag. New `tools/scene_viewer/scenes/vgs_timers.sh` shoots at 1280x720 and 1920x1080 on `--map flat` with the shipped HUD, team 1 ego: `two_one` (O "tumi" "back to front" 20 and "Larkspur" "exit west" 35; D "Mags" "incoming" 15), `one_one` (one row each: one-line boxes), `fading` (O one row at 0), `long_name` (O "Bartholomew_the_Great" "front to right" 45), `alt_two_one` (as `two_one` in the alternative place), `alt_one_one`.

### Public API sketch

`src/unbound/render/hud_layout.hpp`:

```cpp
    k_voice_timers,  ///< the O or D voice-timer box (drawVoiceTimersElement; HudState::
                     ///< offense_timers / defense_timers)

/// \brief Which voice-timer box a `voice_timers` element draws; `timers=offense|defense`.
enum class HudTimerSide : std::uint8_t { k_offense, k_defense };

// HudElement:
    /// \brief `voice_timers` only: which box (HudState::offense_timers or defense_timers).
    ///   Required on voice_timers ("missing required key: timers"); "timers must be offense or
    ///   defense" for any other word; "unknown key: timers" on every other type. Serialized
    ///   always on voice_timers, never elsewhere.
    HudTimerSide timers = HudTimerSide::k_offense;
```

`parseHudElement` / `serializeHudElement` Doxygen: `voice_timers` in the `size=`-required list, the `timers=` rule, `team_border` / `team_bg` allowed on it, its serialization slot.

`render/hud.hpp` (`drawHudLayout` Doxygen, the per-type list): "`voice_timers`: the side's rows as one-line rows in a box as tall as its rows (font_px + 3 per row, 4 px padding), soonest end first; side letter O or D; seconds right-aligned, ceil while counting, 0s while fading; box fill and outline at the largest row alpha; nothing without rows; gated on gameplay_hud."

`app/main.cpp`: after `buildHudState`, `hud_state.offense_timers = shell::voiceTimerRows(shell.voice_timers, shell::VoiceTimerSide::k_offense, frame.epoch_now_ns, name_for)` and the same for defense.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/hud_layout.hpp` | `//src/unbound/render:hud_layout` | 247 |
| `render/hud.hpp` (Doxygen only) | `//src/unbound/render:hud` | checked by the coder before step 2 |

`hud_layout.hpp` is step 1 alone. Files: `hud_layout.{hpp,cpp}`, `hud.{hpp,cpp}`, `configs/default.hud.cfg`, `app/main.cpp`, `app/BUILD.bazel` (dep `//src/unbound/shell:voice_timers`), `scene_script.{hpp,cpp}`, `scene_viewer.cpp`, `scenes/vgs_timers.sh`, `config_page.html`: 12 files, modules render, app, tools, serve (html). About 80-110 coder turns.

### Derived data

- `configs/default.hud.cfg` and `defaultHudLines()`: two new lines. Installed user `hud.cfg` files do not get them (no migration; a user adds them from the config page example) -- the orchestrator notes this in STATUS.
- The fit's no-overlap guarantee (`fitHudLines` Doxygen) now covers the two boxes at their full size: `hud_layout_test`'s shipped-file intersection tests must stay green (O/D vs score 16 px, D vs event log 8 px).
- `docs/status/presentation.md` HUD bullet, `docs/KEYS.md` unchanged (no key).

## Acceptance criteria

1. `parseHudElement` accepts the two shipped lines, rejects `voice_timers` without `timers=`, with `timers=both`, and `timers=` on `panel`, with the documented messages; `serializeHudElement` round-trips both lines.
2. `configs/default.hud.cfg` lines 21-22 and `defaultHudLines()` carry the same two elements; at every `k_fit_sizes` viewport no two enabled sized elements of the shipped file that share no group intersect.
3. With no rows the element draws nothing; with rows it draws a box rows·(font+3)+8 tall (the reviewer reads the drawer against the `drawHudLayout` Doxygen).
4. `main.cpp` fills both vectors from `voiceTimerRows` each frame with the frame's epoch clock.
5. `vgs_timers.sh` produces 12 shots (6 scenes x 2 sizes) in `generated/sv/vgs-timer-boxes/`; the art critic judges them; the alternative-place shots are in the orchestrator's report for the developer.
6. The config page has a `voice_timers` row and example; `hud_dictionary_test` passes.
7. Build, `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `parseHudElement` / `serializeHudElement`: `timers=offense` and `timers=defense` parse to the two sides; missing, unknown word, on another type: the three errors; round trip for both; `team_border=1 team_bg=1` accepted on `voice_timers`; size required ("missing required key: size").
- Shipped file: two `voice_timers` elements, one per side; intersection relation at all `k_fit_sizes` (existing test covers it once the lines are in); O's rect right edge left of D's left edge; both below the score's rect.
- Scene script parsing (`scene_script` tests): `--voice-timer` valid forms per side, seconds 0 and 45 accepted, 46 and -1 rejected, a third row on one side rejected, unknown side rejected.
- Smoke: a session-level or app-level test is not required; the scene batch is the end-to-end check of the drawing, and `PLAN-vgs-timer-data`'s shell smoke covers the fold.
- Do not test: pixel positions in shots, colours, padding numbers, row pitch.

## Playtest steps

P-VGS-10 Voice timers (listen host `./play --host`, ctf, a second `./play --connect 127.0.0.1` on the same team, a third client on the other team; 3D; 1280x720 windowed, then borderless 1920x1080; fresh config dir so the shipped HUD set installs):
1. Host picks capper, presses V R W S 4. Correct: both teammates see an O box under the score with one line "O <host> back to front 20s" counting down to 0s, then fading out; the other team sees nothing.
2. Host again V R Q 2 within those 20 s: the O row is replaced ("exit west 10s"), still one line.
3. Joiner picks defense, V R 3: a D box right of centre, "D <joiner> incoming 15s"; both boxes at once.
4. Host, then joiner (as capper after switching role), then a third teammate each announce a grab time while the first two run: the box shows the two newest speakers; the first speaker's row is gone.
5. Wrong: boxes overlapping the score or the event log, a box left after its last row faded, a timer on the other team. Over-corrected: an empty box frame, rows that skip seconds or count up.

## Sequencing

1. `hud_layout.hpp` (enum value, `HudTimerSide`, `HudElement::timers`, Doxygen), `hud_layout.cpp` (parse, serialize, names, size, team keys, `defaultHudLines`), `configs/default.hud.cfg` lines 21-22. `hud.cpp`: add `k_voice_timers` to the gate and a dispatch case that draws nothing yet, so every switch compiles. Build `//...`; commit.
2. `hud.cpp` `drawVoiceTimersElement`; `hud.hpp` Doxygen. Commit.
3. `app/main.cpp` and `app/BUILD.bazel`: fill the rows. Commit.
4. `scene_script.{hpp,cpp}`, `scene_viewer.cpp`: `--voice-timer`; `scenes/vgs_timers.sh`. Commit.
5. `config_page.html`: type row, `timers=` in the key list, example line. Commit.

Steps 4-5 are independent of 2-3.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source and was recomputed (rects at 1280x720 above; padding, pitch and widths are stated engineering choices).
- [x] Every "Current state" claim is cited from code read for this plan (the right-bar numbers assume `PLAN-vgs-box-style`).
- [x] No geometric premise beyond rect arithmetic; the scene batch shows both placements.
- [x] P-VGS-10 free (P-VGS-09 reserved by `PLAN-vgs-labels`); no scene shot times (still shots).
- [x] New edge `app` -> `shell:voice_timers` (app -> shell allowed); no cycle.
- [x] Blast radius filled in; the shared header is step 1 alone; 12 files.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
