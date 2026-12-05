# PLAN-vgs-box-style: the voice-menu box in team style, speed-bar captions inside the fit

Status: ready
Pair: normal
Backlog source: docs/backlog/add-full-vgs.md (the landed VGS series' leftovers); ISSUES 26-12-04-05 (a-d), 26-11-10-20
Concept sources: none (HUD layout; no guidance CSV row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of three plans after the VGS series: `PLAN-vgs-labels` first (it touches one comment line of `app/shell_panels.cpp`), this one, then the on-screen timer.

## Goal

The voice-menu box sits directly beside the status box but looks foreign: a grey ImGui border, no team tint, colours fixed in code. It takes the status box's team border and tint, and its colours become `hud.cfg` attributes like every other element. The speed bars' "Speed" and "km/h" captions get the 16 px fit gap the bars themselves have (the left "km/h" is 2 px from the voice box today). Three small layout leftovers (element choice, config-page examples, a Doxygen claim) close with it.

## Scope

- In:
  - `voice_menu` accepts `team_border=` and `team_bg=`; its `bg`, `border`, `team_border`, `team_bg`, `color` and `fill` style the box, the grid keys and the cells (rules below). The poll panel, which draws in the same element while the menu is closed, takes the same box fill and outline.
  - The shipped voice-menu line gets `bg=#00000070 border=1 team_border=1 team_bg=1` (the status box's style).
  - `fitHudLines`: the speed bars' caption band counts against the 16 px gap, top and bottom; the event log's height rule counts the top band.
  - Shipped speed-bar input height 168 -> 138 (`configs/default.hud.cfg`, `defaultHudLines()`), so the shipped file is its own fit at 1280x720.
  - `voiceMenuElement` and `fitHudLines` pick the same element (26-12-04-05 a); config page examples and the `voice_menu` row (b); `drawVoiceMenu` Doxygen (c); the style (d).
- Out:
  - The grid geometry (76 px cells, gutters, font size), labels (`PLAN-vgs-labels`), the poll panel's own contents (ISSUE 26-11-11-03).
  - Horizontal caption overhang ("Speed" is wider than the 28 px bar and centred over it; the chat keeps its 16 px from the bar rect): not asked by the issue.
  - Spectator layout lines (no speed bars or voice menu there).

## Current state

- `src/unbound/render/hud_layout.hpp` (target `//src/unbound/render:hud_layout`, 247 rdeps): `HudElement` with `color` (default opaque white = "the drawer's natural colour"), `bg`, `fill` (generic, any type), `border_px`, `team_border`, `team_bg` (accepted only on panel, minimap, score, compass, player_list; `hud_layout.cpp:660-669`). `k_default_voice_menu_line` (`hud_layout.hpp:493`) = "type=voice_menu name=voice_menu anchor=bottom-left offset=8,-136 size=408,124". `voiceMenuElement` (`hud_layout.cpp:1347`): first `voice_menu` element enabled or not, else the parse of the default line. `fitHudLines`' speed-bar rule (`hud_layout.cpp:889-922`) bounds the bars by the first voice_menu among its input (only enabled elements are input), link ISSUE 26-12-04-05 at line 901 and ISSUE 26-11-10-20 at line 911. `defaultHudLines()` places `speed_l` at 28x168 (`hud_layout.cpp:1237`) and the voice menu without style (`:1340-1343`).
- `configs/default.hud.cfg`: line 3 status box `bg=#00000070 border=1 team_border=1 team_bg=1`; lines 7-8 speed bars `size=28,168`; line 21 the voice menu without style. Tests read the file (`hud_layout_test.cc:1676`, `:2867`).
- `src/unbound/render/hud.cpp:349-370`: anonymous `borderColorU32` / `bgColorU32` turn `team_border` / `team_bg` into `paletteTeam(palette, team).effect` / `.team` RGB at the element's `color` / `bg` alpha. `drawBarElement` (`hud.cpp:647-735`) draws the name caption at `rect.y - caption_h - k_hud_row_caption_gap_px` and the speed bar's unit caption at `rect.y + rect.h + k_hud_row_caption_gap_px`, both at `k_hud_row_caption_font_px` (13) with `e.label`; `k_hud_row_caption_gap_px` = 2 (`render/hud_row_geometry.hpp:23-27`). So each caption band is 15 px.
- `src/unbound/app/shell_panels.{hpp,cpp}` (target `//src/unbound/app:shell_panels`, 15 rdeps): `drawVoiceMenu(view, rect)` and `drawPollPanel(view, rect)` open ImGui windows with `SetNextWindowBgAlpha(k_hud_panel_bg_alpha)` (0.35, `render/visuals.hpp:570`) and ImGui's default border; key colour `k_voice_key_color` (255,191,64,255), cell `k_voice_cell_color` (0,0,0,120), empty cell `k_voice_empty_cell_color` (0,0,0,40) (`shell_panels.cpp:76-81`). `drawVoiceMenu`'s `\detail` claims "76 px cells ... hold 14 characters a line" and wrapping "at spaces only" (ISSUE 26-12-04-05 c); the code breaks where `ImFont::CalcWordWrapPosition` breaks.
- Callers: `app/main.cpp:2022-2034` (palette `shell.palette`; the local team is `view->local.server_team`, the value `hudStateInputFrom` gives `HudState::local_team`), `tools/scene_viewer/scene_viewer.cpp:1017-1036` (`palette`, its `hud_state`).
- `src/unbound/serve/config_page/config_page.html`: row 301 says voice_menu takes "position and size only"; examples at 345 (`eventlog ... size=396,208`) and 350 (`voice_menu ... offset=52,-136 size=240,120`) are stale (shipped: 252 and 8,-136 408x124).
- UI scale (`render/ui_scale.hpp`): 1280x720 -> scale 1, logical 1280x720; 1920x1080 -> scale 1.25, logical 1536x864.
- Fit tests: `hud_layout_test.cc:1753` `k_fit_sizes` {1280x720, 1600x900, 1920x1080, 2560x1440}; relation tests (equal bar heights, no-warning, idempotence) do not pin 168.

## Design

### Box style (developer's choice: reuse the generic keys)

New leaf `src/unbound/render/hud_element_style.{hpp,cpp}`, target `//src/unbound/render:hud_element_style` (deps `:hud_layout`, `//src/unbound/world:color_palette`, `//unbound/common:color`; ImGui-free, pure). It holds the one team-colour rule; `hud.cpp`'s `borderColorU32` / `bgColorU32` call it (shared predicate, no second copy).

Voice box rules (`voiceBoxStyle`):
- Box fill: `hudElementBgColor` when `bg` has alpha > 0 or `team_bg`; else none (the drawer keeps today's plate, ImGui window bg at `k_hud_panel_bg_alpha`).
- Outline: when `border_px > 0`, `border_px` thick in `hudElementBorderColor`; else none (today's ImGui default border).
- Key accent: `color` when it differs from opaque white, else (255,191,64,255).
- Cell with a row: `fill` when its alpha > 0, else (0,0,0,120). Empty cell: the same RGB at a third of that alpha, integer division (120 -> 40, today's value).

`drawVoiceMenu` and `drawPollPanel` take the style: a set fill replaces `SetNextWindowBgAlpha` (push `ImGuiCol_WindowBg`), a set outline pushes `ImGuiStyleVar_WindowBorderSize` and `ImGuiCol_Border`; `drawVoiceMenu` draws keys and cells in the style's colours. The poll panel uses box fill and outline only. Constants `k_voice_key_color`, `k_voice_cell_color`, `k_voice_empty_cell_color` move into the style function as its defaults.

Parse: `team_border_allowed` in `hud_layout.cpp` adds `k_voice_menu`. Shipped line (file line 21, `defaultHudLines`, `k_default_voice_menu_line`): `type=voice_menu name=voice_menu anchor=bottom-left offset=8,-136 size=408,124 bg=#00000070 border=1 team_border=1 team_bg=1` (in `serializeHudElement`'s order).

### Captions in the fit

`hud_layout.cpp` local constant `k_bar_caption_band_px = k_hud_row_caption_font_px + k_hud_row_caption_gap_px` (15). With c = 15 when the lead bar's `label` is true, else 0:
- speed bars: height = 2·min(cy − T, B − cy) − 2g − 2c.
- event log: height = fitted `speed_r` top − c_r − g − log top, c_r from `speed_r`'s `label`.

Shipped numbers (g 16, minimap bottom 188, voice box top = viewport_h − 260, cy = viewport_h / 2):
| Viewport (logical) | B − cy | bars now | bars after | caption–box gap after | event log |
|---|---|---|---|---|---|
| 1280x720 | 100 | 168 | 138 | 16 | 252 -> 252 |
| 1536x864 (1920x1080) | 172 | 312 | 282 | 16 | 252 -> 252 |
The top side never binds (cy − T = 172 / 244). The event log keeps its height because the bar's top moves down by the band it then reserves.
The shipped input height becomes 138 (file lines 7-8, `defaultHudLines` `:1237`), the 1280x720 fit.

### voiceMenuElement (26-12-04-05 a)

`voiceMenuElement`: the first *enabled* `voice_menu` element; else the first `voice_menu` element (disabled: the caller draws nothing); else the default line's parse. `fitHudLines` keeps "first enabled", so both pick the same element whenever one is enabled, and neither bounds nor draws when none is.

### Public API sketch

`src/unbound/render/hud_element_style.hpp` (new):

```cpp
/// \brief An element's border colour: paletteTeam(palette, team).effect's RGB at e.color's alpha
///   when e.team_border, else e.color. Pure.
[[nodiscard]] HudColor hudElementBorderColor(HudElement const& e, ColorPalette const& palette,
                                             std::uint8_t team);

/// \brief An element's background colour: paletteTeam(palette, team).team's RGB at e.bg's alpha
///   when e.team_bg, else e.bg. Pure.
[[nodiscard]] HudColor hudElementBgColor(HudElement const& e, ColorPalette const& palette,
                                         std::uint8_t team);

/// \brief How the voice-menu box (and the poll panel in it) draws.
struct VoiceBoxStyle {
    std::optional<HudColor> fill;  ///< box background; nullopt: the HUD panel plate
    float border_px = 0.0f;        ///< outline width; 0: the default window border
    HudColor border;               ///< outline colour when border_px > 0
    HudColor key;                  ///< the "[K]" accent
    HudColor cell;                 ///< backdrop of a cell holding a row
    HudColor empty_cell;           ///< backdrop of an empty cell
    bool operator==(VoiceBoxStyle const&) const = default;
};

/// \brief The style of a voice_menu element `e` for the viewer's `team`. Pure.
/// \detail fill = hudElementBgColor when e.bg.a > 0 or e.team_bg, else nullopt. border_px =
///   e.border_px; border = hudElementBorderColor. key = e.color unless it is {255,255,255,255}
///   (the absent token), then {255,191,64,255}. cell = e.fill when e.fill.a > 0, else
///   {0,0,0,120}. empty_cell = cell's RGB with alpha cell.a / 3 (integer division). Team 0 and
///   any team paletteTeam accepts resolve as paletteTeam does.
[[nodiscard]] VoiceBoxStyle voiceBoxStyle(HudElement const& e, ColorPalette const& palette,
                                          std::uint8_t team);
```

`src/unbound/app/shell_panels.hpp` (changed signatures; Doxygen adds one sentence each):

```cpp
/// \brief ... (as today) ... The window's background is style.fill when set, else the HUD panel
///   plate; with style.border_px > 0 it has a style.border_px outline in style.border, else the
///   default window border. Keys draw in style.key, cells in style.cell, empty positions in
///   style.empty_cell.
/// \detail ... A cell's text wraps over at most two lines where ImGui's word wrap
///   (ImFont::CalcWordWrapPosition) breaks the "[key] label" text, never inside "[key]"; the
///   cut rule as today. (The "14 characters a line" and "at spaces only" claims are removed.)
void drawVoiceMenu(ui::VoiceMenuView const& view, render::HudRect rect,
                   render::VoiceBoxStyle const& style);

/// \brief ... (as today) ... Background and outline as drawVoiceMenu's from `style`; the
///   panel's own colours are unchanged.
void drawPollPanel(ui::PollPanelView const& view, render::HudRect rect,
                   render::VoiceBoxStyle const& style);
```

`src/unbound/render/hud_layout.hpp` (Doxygen and one constant; no signature change):
- `parseHudElement` `\detail`: `team_border` / `team_bg` accepted on `panel`, `minimap`, `score`, `compass`, `player_list` and `voice_menu`. `HudElement::team_border` / `team_bg` member comments list `voice_menu`.
- `voiceMenuElement`: "the first enabled k_voice_menu element of `layout`; else its first k_voice_menu element (disabled); else the parse of k_default_voice_menu_line."
- `fitHudLines` speed-bar bullet: "... height = 2*min(cy - T, B - cy) - 2g - 2c, c = k_hud_row_caption_font_px + k_hud_row_caption_gap_px when the lead bar's `label` is true, else 0 (its name caption above and unit caption below)"; event-log bullet: "... the fitted `speed_r` rect's top edge - c_r - g - its own rect's top edge, c_r the same band for `speed_r`".
- `k_default_voice_menu_line`: the shipped line above.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/hud_layout.hpp` | `//src/unbound/render:hud_layout` | 247 |
| `render/hud_element_style.hpp` | new | 0 today |
| `app/shell_panels.hpp` | `//src/unbound/app:shell_panels` | 15 |

`hud_layout.hpp` is widely included: its edits (Doxygen, one constant) are step 1 alone, API-stable. Changed files: `hud_layout.{hpp,cpp}`, `hud_element_style.{hpp,cpp}` (new), `render/BUILD.bazel`, `hud.cpp`, `shell_panels.{hpp,cpp}`, `app/BUILD.bazel`, `main.cpp`, `scene_viewer.cpp` (+ its BUILD dep), `configs/default.hud.cfg`, `config_page.html`: 14 files, modules render, app, serve (html only), tools. Slightly over the dozen; the extra files are BUILD deps and two call sites of one changed signature, so no split. About 60-90 coder turns.

### Derived data

- `configs/default.hud.cfg` and `defaultHudLines()`: voice-menu style, bar input height 138. Installed user `hud.cfg` copies are not migrated: an old line stays valid (no new required key) and the fit shortens its bars at load.
- `docs/status/presentation.md` HUD bullet (orchestrator): "speed bars 168" -> fitted with captions, 138 at 720p.
- Scene shots of HUD scripts (`vgs_menu.sh`, any shot with speed bars) change; no baked data, wire, snapshot or kernel hash.
- `P-HUD-57`'s "speed bars shortened" wording, if it names 168 (orchestrator).

## Acceptance criteria

1. `parseHudElement` accepts `team_border=1 team_bg=1` on `voice_menu`; still "unknown key: team_border" on e.g. `chat`.
2. `configs/default.hud.cfg` line 21, `defaultHudLines()` and `k_default_voice_menu_line` carry the same voice-menu line with `bg=#00000070 border=1 team_border=1 team_bg=1`; the existing file-vs-default tests pass.
3. `voiceBoxStyle` follows its Doxygen; `hud.cpp`'s team colours come from `hudElementBorderColor` / `hudElementBgColor` (no second copy of the rule).
4. `drawVoiceMenu` and `drawPollPanel` take `VoiceBoxStyle`; `main.cpp` and `scene_viewer.cpp` pass `voiceBoxStyle(voice_element, palette, team)` with `view->local.server_team` / the viewer's `hud_state.local_team`. No `k_voice_key_color`, `k_voice_cell_color`, `k_voice_empty_cell_color` remain in `shell_panels.cpp`.
5. With the shipped file at every `k_fit_sizes` viewport: the speed bars' rect top − 15 and bottom + 15 keep at least 16 px from the minimap, the status and weapons groups and the voice box; the event log keeps 16 px above the right bar's top − 15; bars equal; no warnings; the fit is idempotent. At 1280x720 the bars are 138, at 1536x864 282 (documented numbers of this plan for the shipped file; tests relate, see Test contract).
6. `voiceMenuElement` returns the first enabled voice menu when a disabled one precedes it.
7. `config_page.html` row 301 lists the style keys; examples at 345/350 equal the shipped eventlog and voice-menu lines.
8. `grep -rn 'ISSUE 26-12-04-05\|ISSUE 26-11-10-20' src configs tools` finds nothing; both issue files deleted.
9. Build, `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `hudElementBorderColor` / `hudElementBgColor`: team flag off returns the element's colour unchanged; on, the palette team's effect / team RGB with the element's alpha, for team 0 and a numbered team (relate to `paletteTeam`, no RGB literals).
- `voiceBoxStyle`: classes — absent tokens (default `HudElement` of type voice_menu): fill nullopt, border_px 0, key/cell/empty_cell the documented defaults (documented values may be pinned); `bg` set without team: fill == bg; `team_bg`: fill from the palette; `border=2` with `team_border`: border_px 2, border from the palette at `color`'s alpha; `color` non-white: key == color; `color` exactly opaque white: default key; `fill` alpha 0 vs 1 (boundary): default cell vs fill; empty_cell alpha == cell alpha / 3 for alpha 120, 2 (-> 0) and 255 (-> 85).
- `parseHudElement`: team keys on voice_menu round-trip through `serializeHudElement`; still rejected on a type outside the list.
- `voiceMenuElement`: [disabled, enabled] -> the enabled one; [disabled] -> the disabled one; none -> the default line's parse (with its style).
- `fitHudLines`: with the shipped file at each `k_fit_sizes` size, the caption-band relations of criterion 5 (compute the band from `k_hud_row_caption_font_px + k_hud_row_caption_gap_px`, do not literal 15); a bar line with `label=0` gets the band-free height (2c taller than with labels); the event log's height with a labelled `speed_r` leaves g + band to the bar's top. Do not pin 138 or 282 in tests: relate to the rule.
- Smoke: the scene viewer's `vgs_menu.sh` batch at 1280x720 and 1920x1080 (art critic): teal team border and tint on the voice box, keys amber, cells as before; the closed poll panel in the same style; "km/h" clear of the box.
- Do not test: ImGui draw calls, pixel colours in shots, exact bar lengths.

## Playtest steps

P-HUD-58 Voice box in team style (fresh config dir so the shipped HUD set installs; `./play --host`, ctf, one bot per team; 3D; 1280x720 windowed, then borderless 1920x1080):
1. Warmup, menu closed: the poll panel box has the same team border and tint as the status box under it. Press V: the grid box keeps that border and tint; keys amber.
2. Switch team: border and tint follow the new team in both boxes.
3. Left bar: "km/h" has clear space (about the gap between the bar and the chat) above the voice box; right bar: "Speed" clear of the event log's bottom.
4. In the config page's HUD editor set `color=#40C0FF fill=#30303090` on the voice_menu line: keys light blue, cells grey; remove them: back to amber and dark cells.
5. Wrong: grey border left on either box, tint missing on one, caption touching a box. Over-corrected: bars much shorter than the minimap is tall at 1920x1080, the status box's style changed.

## Sequencing

1. `hud_layout.hpp`: Doxygen edits and `k_default_voice_menu_line` (shared header, own commit). `hud_layout.cpp`: voice_menu in `team_border_allowed`, `voiceMenuElement` rule, caption band in the fit, `defaultHudLines` (bar 138, voice style); `configs/default.hud.cfg` lines 7, 8, 21; delete the two ISSUE links in `hud_layout.cpp`. Build and test `//src/unbound/render/...`; commit.
2. `render/hud_element_style.{hpp,cpp}` + BUILD target; `hud.cpp` helpers call it (`:hud` gains the dep). Commit.
3. `app/shell_panels.{hpp,cpp}` take `VoiceBoxStyle` (+ `app/BUILD.bazel` dep); `main.cpp` and `scene_viewer.cpp` pass it (+ scene viewer BUILD dep); Doxygen (c). Commit.
4. `config_page.html` row and examples; delete `docs/issues/nit-26-12-04-05-voice-menu-element-leftovers.md` and `docs/issues/low-26-11-10-20-speed-bar-captions-outside-fit-gap.md`. Commit.

Each step builds alone. Run after `PLAN-vgs-labels` (one shared file, `app/shell_panels.cpp`, different hunks). Disjoint from other open plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (table above, both logical viewports).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] No probe: the fit is arithmetic over the shipped file's rects, recomputed for both viewports; the caption band is the drawing code's own constants.
- [x] Playtest ID P-HUD-58 is free; issue IDs exist; no scene shot times; no "with tests" in coder steps.
- [x] New edges `render:hud_element_style` -> `world:color_palette` (render -> world, already used by `render:hud`), `app:shell_panels` -> `render:hud_element_style`, scene viewer -> the same; no cycle.
- [x] Blast radius filled in; the shared header is step 1 alone; size noted.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
