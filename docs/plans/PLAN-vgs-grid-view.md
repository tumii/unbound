# PLAN-vgs-grid-view: the voice menu as a keyboard grid at the left edge, speed bars shortened to clear it

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/add-full-vgs.md ("our version will be "grid-based""). Part 3 of 4: PLAN-vgs-lines, PLAN-vgs-grid-keys, PLAN-vgs-menu, this plan.
Concept sources: guidance/unbound - gameplay.csv row ",voicecommands (vgs),"especially in order to make public play more enjoyable, use the tribes-typical voice-command system""; guidance/unbound - hud.csv has no row on the voice menu (checked).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Prerequisite: PLAN-vgs-menu has landed. `VoiceMenuRow {letter, key, label}`, `ui::voiceGridIndex`, path-based `voiceMenuView`, and the scene viewer's string `--voice-menu` are all on `main`.

## Goal

Draw the open voice menu the way its keys lie on the keyboard: three rows of five cells, so the player reads a position, not a list. Put it in the bottom-left corner, where the eye already goes for status. The speed bars shrink so the menu fits under the left one; the right bar matches it.

## Scope

- In:
  - `app::drawVoiceMenu` draws the 3×5 grid at a 10 px font, with Y/N or the digit row underneath.
  - The default `voice_menu` element moves to the left edge at the usual 8 px margin, sized to the room left between chat, the keys overlay and the status box.
  - The default speed-bar height and the default event-log height follow from that.
  - `fitHudLines` counts the voice menu's top edge in the speed bars' bottom limit.
  - The scene viewer's `--voice-role` (to stage role pages), and `tools/scene_viewer/scenes/vgs_menu.sh` covering every page kind.
- Out:
  - Menu logic, labels or tree (PLAN-vgs-menu).
  - Migrating players' existing HUD sets: an already fitted personal set keeps its old voice-menu box. `configs/tumi.hud.cfg`, `tester.hud.cfg` and `pov.hud.cfg` stay as they are.
  - The poll panel's own drawing (it draws in the same element and gets the new rect without changes).
  - Issue `low-26-11-11-03`.

## Current state

- The default HUD is written in four places that agree line for line:
  - `render/hud_layout.cpp` `defaultHudLines()` (lines 1165-1335);
  - `render/hud_layout.hpp:489` `k_default_voice_menu_line`;
  - `config/game_config.hpp:612-641` `hud_element_7`, `_8`, `_19`, `_20`;
  - `configs/default.hud.cfg` lines `hud_element_7/8/19/20`.

  Today:
  - `speed_l`: `anchor=left offset=8,0 size=28,256 orientation=v`; `speed_r`: `anchor=right offset=-8,0`.
  - `eventlog`: `anchor=top-right offset=-8,8 size=396,208 font=13`.
  - `voice_menu`: `anchor=bottom-left offset=52,-136 size=240,120`.
  - Neighbours at 1280×720 logical:
    - `chat` `top-left offset=52,204 size=344,240` (y 204..444);
    - `keys` `bottom offset=0,-60 size=414,92` (x 433..847, y 568..660);
    - `status_box` `bottom-left offset=8,-8 size=216,112` (top y 600);
    - `weapons_box` `bottom-right -8,-8 216×176`, which counts at the six-row height 6·32 + 2·8 = 208 in the fit rule, so its top is at y 504;
    - `minimap` 8,8 180×180 (bottom y 188).
- `render/hud_layout.hpp:345-395` `fitHudLines`:
  - Both speed bars get height = 2·min(cy − T, B − cy) − 2g, with g = 16, cy the `speed_l` anchor y, T the minimap's bottom, and B the min top edge of groups `status` and `weapons`.
  - The event log's height becomes the fitted `speed_r` top − g − its own top.
  - Guarantee: the shipped file, fitted or unfitted at any viewport ≥ 1280×720, has no two enabled sized elements (sharing no group) that intersect.
  - `fitHudLines` runs only at first start (`serve/first_start.cpp:151`), so the unfitted file values are what the scene viewer and a fresh config draw.
  - Tests in `render/hud_layout_test.cc:1753-2030` pin the guarantee and these relations at 1280×720, 1600×900, 1920×1080 and 2560×1440:
    - fitted event-log height equals the file's (line 1807);
    - `eventlog` bottom = `speed_r` top − 16 (line 1885);
    - equal bar heights.
- Logical viewports (`render/ui_scale.hpp`): 1280×720 → 1280×720, 1600×900 → 1600×900, 1920×1080 → 1536×864, 2560×1440 → about 1707×960.
- `app/shell_panels.cpp:69-88` `drawVoiceMenu` prints the title and then "[key] label" rows at the default ImGui font, clipped at the rect's bottom. `drawPollPanel` draws text with `draw_list->AddText(font, font_px, ...)` at `render::k_hud_row_caption_font_px` (13) and wraps with `CalcWordWrapPosition` (lines 148-180). That is the pattern for a fixed font size.
- `tools/scene_viewer/scenes/vgs_menu.sh` shoots `--voice-menu VG` over `--hud configs/default.hud.cfg --map flat --match --at 300` at 1280x720 and 1920x1080. After PLAN-vgs-menu, `SceneScript::voice_menu` is a path string checked at parse time with role nullopt.
- `docs/PLAYTEST.md` P-HUD-38 says "Press V. Correct: the voice menu opens above the status box, right of the left speed bar"; that line changes with this plan.

## Design

### Numbers (1280×720 logical unless stated; g = 16 as in `fitHudLines`)

| Item | Value | Source |
|---|---|---|
| Menu font | 10 px (`k_voice_menu_font_px`) | developer |
| Menu element | `anchor=bottom-left offset=8,-136 size=408,124` | below |
| Menu rect at 720p | x 8..416, y 460..584 | |
| Menu left | 8 | the usual edge margin (status box, minimap, speed bars) |
| Menu bottom | 584 (offset −136, unchanged) | status top 600 − g |
| Menu right | 416 | keys left 433 − 17. The widest it can be, as the developer allowed; the keys overlay shares the y-range |
| Menu top | 460 | chat bottom 444 + g |
| Height budget | 8 + 13 + 3·(2·13) + 13 + 8 = 120 ≤ 124 | padding 8, row 10 + 3 px, title, 3 grid rows of 2 lines, the extra row |
| Cell width | (408 − 2·8 − 4·4) / 5 = 75.2 | 5 cells, 4 px gaps |
| Speed bars, file | `size=28,168` (both) | at 720p, centred on cy = 360, the bottom must sit at menu top − g = 444, so 2·(444 − 360) = 168 |
| Event log, file | `size=396,252` | the fitted `speed_r` top (276) − g − 8 = 252. It equals the fit at every 16:9 size, which keeps the test "fitted event-log height equals the file's" |

The bars stay centred and shrink at both ends (developer decision): at 720p they run 276..444, where they ran 232..488.

`fitHudLines` change: B also takes the top edge of the first enabled element of type `voice_menu`, when that element's rect overlaps `speed_l`'s rect horizontally (`speed_r`'s when `speed_l` is absent). The voice menu itself is never fitted, so fitting stays idempotent.

Recomputed fitted values:
- 1280×720: B = min(504, 460) = 460, h = 2·min(172, 100) − 32 = 168, bar 276..444.
- 1600×900: B = min(684, 640), h = 2·190 − 32 = 348, bar 276..624; menu 640..764.
- 1536×864: B = min(648, 604), h = 2·172 − 32 = 312, bar 276..588; menu 604..728.
- 1707×960: B = min(744, 700), h = 2·220 − 32 = 408, bar 276..684; menu 700..824.

So the bar top is 276 at every 16:9 size (2·(H/2) − (H − 260) + 16), and the bar bottom is the menu top − 16.

Unfitted file values, any viewport ≥ 1280×720:
- bar bottom H/2 + 84 < menu top H − 260 for every H > 688;
- menu top ≥ 460 > chat bottom 444;
- menu right 416 < keys left W/2 − 207 ≥ 433;
- event log bottom 260 < bar top H/2 − 84 ≥ 276.

The guarantee holds.

### The grid drawing (`app::drawVoiceMenu`)

- One input-transparent ImGui window over `rect` with the HUD panel background (`k_hud_panel_bg_alpha`), as today. Text is drawn with `draw_list->AddText` at `k_voice_menu_font_px` (the `drawPollPanel` pattern); row height font + 3.
- Title row: `view.title`.
- Grid: 3 rows × 5 cells; the cell at grid index r·5 + c holds the row whose `ui::voiceGridIndex(row.letter)` is that index. A position with no row stays empty, so the keyboard shape holds on every page.
  - Each grid row is two text lines tall on every page.
  - A cell's text is "[" + key + "] " + label, word-wrapped at spaces to the cell width over at most two lines. Text after the second line is dropped. A word wider than the cell is clipped at the cell's right edge.
- Extra row, drawn only when the view has a 'Y', 'N' or digit ('0') row: those rows left to right in view order, one line each, "[key] label", separated by 12 px and clipped at the rect's right edge.
- Within these rules, the art coder chooses the colour and weight of the key part against the label (for example the key in the HUD highlight colour), the cell separators or none, and the empty-cell treatment. The art critic judges them.

### Scene viewer

- `--voice-role flex|capper|offense|defense|on_flag` sets the staged `VoiceMenuAvailability::role`. Any other value is the parse error "unknown --voice-role '<v>'" (exit 2). Without the flag the role is nullopt.
- `--voice-menu PATH` is checked after all flags are parsed, against `voiceMenuAvailability(script.poll)` with the staged role. A failing path keeps the error "invalid --voice-menu '<PATH>'".
- `scene_viewer.cpp` passes the same availability to `voiceMenuView`.
- `scenes/vgs_menu.sh` shoots, at 1280x720 and 1920x1080 (`--map flat --hud configs/default.hud.cfg --match --at 300`), each to `$out/<name>_<size>`:
  - `root_vote` (V `--poll vote`), `root_ready` (V `--poll ready`);
  - `basics` (VB), `flag` (VF), `taunt` (VT);
  - `capper` (VR `--voice-role capper`), `capper_to` (VRW, capper), `capper_route` (VRWS, capper);
  - `defense` (VR `--voice-role defense`).

### Public API sketch

`src/unbound/app/shell_panels.hpp`:

```cpp
/// \brief The voice menu's font size, logical px.
inline constexpr float k_voice_menu_font_px = 10.0f;

/// \brief Draws the open voice menu as one input-transparent ImGui window over `rect` (logical
///   UI px) at k_voice_menu_font_px: the HUD panel background; the title row; three grid rows of
///   five cells, each two text lines tall, the cell at index r * 5 + c holding the view row whose
///   ui::voiceGridIndex(letter) is that index ("[key] label" wrapped at spaces to the cell width
///   over at most two lines, the rest dropped, an over-wide word clipped at the cell edge; no row:
///   an empty cell); then, only when the view has a 'Y', 'N' or '0' row, one line with those rows
///   in view order. Nothing is drawn below rect's bottom. Called by main.cpp after the chat
///   overlay when FrameLabels::voice_menu is set and voiceMenuElement(active layout) is enabled,
///   with resolveHudRect of that element; by the scene viewer the same way.
void drawVoiceMenu(ui::VoiceMenuView const& view, render::HudRect rect);
```

`src/unbound/render/hud_layout.hpp`:
- `k_default_voice_menu_line` = `"type=voice_menu name=voice_menu anchor=bottom-left offset=8,-136 size=408,124"`.
- The `fitHudLines` speed-bar bullet becomes: "... B the min top edge of groups `status` and `weapons` together and of the first enabled `voice_menu` element when its rect overlaps the bar's rect horizontally (`speed_l`'s, else `speed_r`'s), viewport_h if none of these exists. ..."
- The guarantee sentence adds "the voice menu at the left edge" to its layout list.

`tools/scene_viewer/scene_script.hpp`: `std::optional<PlayerRole> voice_role;` with the `--voice-role` doc above; the `--voice-menu` doc says the check runs after all flags against the staged poll and role.

### Blast radius

| Header / file | Target | rdeps |
|---|---|---|
| `src/unbound/config/game_config.hpp` (4 default strings) | `//src/unbound/config:config` | 114 |
| `src/unbound/render/hud_layout.hpp` (constant, doc) | `//src/unbound/render:hud_layout` | 247 |
| `src/unbound/app/shell_panels.hpp` | `//src/unbound/app:shell_panels` | 15 |
| `tools/scene_viewer/scene_script.hpp` | `//tools/scene_viewer:scene_script` | within `//tools/scene_viewer:all` (33) |

- The two shared headers each get one step of their own (steps 1 and 2), with value-only edits.
- Size: 10 files (`game_config.hpp`, `default.hud.cfg`, `hud_layout.hpp`, `hud_layout.cpp`, `shell_panels.hpp`, `shell_panels.cpp`, `scene_script.hpp`, `scene_script.cpp`, `scene_viewer.cpp`, `vgs_menu.sh`). Modules config, render, app, tools; the config and render edits are numbers.
- About 80-120 coder turns including art iterations.

### Derived data

- `configs/default.hud.cfg` and its three mirrors (in scope).
- Players' saved HUD sets (fitted at first start) keep the old menu box until the set is reset (out of scope; noted in the playtest step).
- `configs/tumi.hud.cfg`, `tester.hud.cfg` and `pov.hud.cfg` still carry the old voice-menu and bar lines. Each stays internally free of overlap (the old geometry) and is the developer's to update.
- The relation tests and their margins at 1280×720:
  - bar bottom 444 vs menu top 460 (16);
  - menu top 460 vs chat bottom 444 (16);
  - menu right 416 vs keys left 433 (17);
  - menu bottom 584 vs status top 600 (16);
  - event-log bottom 260 = bar top 276 − 16.
- No snapshot, wire or map change.

## Acceptance criteria

1. In all four default sources, `voice_menu` is `anchor=bottom-left offset=8,-136 size=408,124`, both speed bars are `size=28,168` (anchors and offsets unchanged), and `eventlog` is `size=396,252`. The existing agreement tests stay green.
2. `fitHudLines` counts the voice menu's top as in the sketch.
3. The shipped layout has no overlap and no warnings at the four 16:9 sizes, fitted and unfitted (existing tests).
4. At each 16:9 size, fitted: `speed_l` bottom = `voice_menu` top − 16, and `speed_l` and `speed_r` heights are equal.
5. `drawVoiceMenu` follows its doc: font 10 px, a 3×5 grid by `voiceGridIndex`, cells two lines tall, and the extra row only for Y/N/digits.
6. `--voice-role` parses as specified, and `vgs_menu.sh` produces the 18 shots (9 pages × 2 sizes).
7. In each shot at 1280x720 and 1920x1080, nothing is drawn outside the menu box, the box touches neither the left speed bar, its caption, the chat box, the keys overlay nor the status box, and every cell's key is readable. The art critic judges this on the `vgs_menu.sh` output.

## Test contract

- `fitHudLines`:
  - With the shipped file, the bar bottom = menu top − 16 at the four sizes.
  - With the voice menu disabled, the bars equal today's rule (B from status and weapons only).
  - With the voice menu moved right of the bar column (offset 52), B ignores it.
  - Idempotent at each size.
  - The event log's fitted height equals the file's at the four sizes (existing).
- Default agreement: the existing tests that tie `defaultHudLines()`, the `GameConfig` hud strings and `configs/default.hud.cfg` together; `voiceMenuElement` of an empty layout equals the parse of `k_default_voice_menu_line`.
- Scene script parse:
  - `--voice-role` takes each of the five values; "pilot" is refused.
  - `--voice-menu VR` is refused without a role and with `flex`, and accepted with `capper`, in either flag order.
  - `--voice-menu VRWS` is accepted only with `capper`.
- Do not test: pixel positions inside `drawVoiceMenu`, colours, the 12 px and 4 px gaps, font metrics.

## Playtest steps

- **P-HUD-57 Voice-menu grid** (fresh config dir, so the shipped HUD set is installed; `./play --host`, ctf, one bot per team; 3D; 1280x720 windowed, then borderless 1920x1080):
  1. Pick capper. Press V. Correct: a box in the bottom-left corner, 8 px from the left edge, between the left speed bar's caption and the status box. Its rows sit like the keyboard: W (Ready, warmup only), R, T on the top row; F, G on the middle; C, V, B on the bottom.
  2. Press B. Correct: all 15 basics in three rows, each "[key] label" readable; "I don't know" fits or wraps to two lines.
  3. Press Escape, then V R W S. Correct: the page shows only the digit row under an empty grid, and the title reads "VRWS Back to front".
  4. Check the speed bars on both sides: same length, about two thirds of their previous length, with the left one's caption clear of the box.
  5. Wrong: text outside the box, the box over the chat or the keys overlay, or the bars of different lengths. Over-corrected: a box so small that the 10 px text overlaps itself.
- The orchestrator replaces P-HUD-38's "Press V" line with: "Press V. Correct: the voice menu opens at the left edge above the status box and below the left speed bar's caption, touching neither (see P-HUD-57)."

## Sequencing

1. `config/game_config.hpp`: `hud_element_7`, `_8`, `_19`, `_20` strings (114 rdeps; values only). The agreement tests go red until step 2 lands, so steps 1 and 2 are one commit; that is acceptable because each edit is a number.
2. `render/hud_layout.hpp` (constant, `fitHudLines` doc) and `render/hud_layout.cpp` (`defaultHudLines` values, the B rule) and `configs/default.hud.cfg`. This is in the same commit as step 1.
3. `app/shell_panels.hpp` and `.cpp`: `k_voice_menu_font_px` and the grid drawing.
4. `tools/scene_viewer/scene_script.{hpp,cpp}` and `scene_viewer.cpp`: `--voice-role`, the deferred path check, the shared availability.
5. `tools/scene_viewer/scenes/vgs_menu.sh`: the nine pages at both sizes.

- Steps 3-5 are independent once 1-2 have landed.
- Conflicts: any plan touching the default HUD files or `fitHudLines`.

## Out of scope / follow-ups

- A one-time migration of players' saved HUD sets to the new voice-menu box.
- The developer may want the personal `tumi.hud.cfg` updated by hand.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source and was recomputed at the four 16:9 logical viewports, fitted and unfitted.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The layout premise is recomputed from the fit rule rather than probed: it is arithmetic on the documented rule and the shipped file, and the existing guarantee tests check it in CI. Derived data listed.
- [x] P-HUD-57 is free (PLAYTEST's highest is P-HUD-56); the scene shot time of 300 ms is a 10 ms multiple; no "with tests" in coder steps.
- [x] No new module edge (app already depends on ui; `tools/scene_viewer -> game` is allowed). `//tools/scene_viewer:scene_script` gains the target dep `//unbound/game:player_role` for `--voice-role`.
- [x] Blast radius filled in; shared headers carry value-only edits in the first commit.
- [x] No sim change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
