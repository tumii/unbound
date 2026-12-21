# PLAN-spectating-hud-scale: bars and weapon rows scale with `font=`, and the scene viewer stages a followed player's HUD

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "health and weapon box in half size (smaller font), stacked below the O/D timer; this overlay switches sides dependent on which team the current followed player is part of"
Concept sources: guidance/unbound - menus.csv row "options: ... same applies for hud (position everything where you want it, ...)"; runway `PLAN-RUNWAY-spectating.md` decisions D9, D10.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

H2 (`PLAN-spectating-hud-layout.md`) places a small status and weapons stack in the spectator HUD. Two things block it:

- `bar` and `weapons` elements draw text and rows at fixed sizes, whatever their line says.
- The scene viewer builds its HUD without the shell, so it draws a layout with `when=`, `mirror=` or `team=follow` unresolved. Nobody could judge H2's pictures.

This plan removes both blocks and changes no shipped picture.

## Scope

- In:
  - `font=` on `bar` and `weapons` scales their text, row pitch and backdrop margin, with a readable minimum text size.
  - The backdrop panel of a scaled `weapons` element follows its scale.
  - The scene viewer resolves the follow keys, stages a followed player's player HUD (`--pov-hud`), and takes per-team voice timers.
- Out:
  - Any shipped layout line (H2).
  - A new grammar key: `font=` is already parsed on every type.
  - `fitHudLines`, which keeps reserving the unscaled six-row backdrop.
  - `hud_layout.hpp` and `hud_row_geometry.hpp` (328 and 330 dependents): not touched.

## Current state (read at 1735a13c6 on `feature/spectating`)

- `src/unbound/render/hud_row_geometry.hpp` holds the row constants: bar height 12, caption font 13, caption gap 2, value font 10, value inset 3, pitch 32, backdrop margin 8.
- `src/unbound/render/hud.cpp` reads them in:
  - `drawBarElement` (line 648);
  - `drawWeaponKeyCap` (line 757; its own cap inset 4, height 20, rounding 4, font 12);
  - `drawWeaponsElement` (line 810; its own key column 30, and an active-row outline 4 px outside horizontally and 3 px vertically);
  - `drawHudLayoutElements` (line 2972), where a panel that `panelBackdropsAWeaponsElement` accepts takes `render::weaponsBackdropRect(rect, weaponsRowCount(hud_state))`: `rows * 32 + 16` high, bottom edge kept.
- `HudElement::font_px` defaults to 16 and is parsed on every type. `bar` and `weapons` ignore it. No shipped or tool line sets `font=` on either (`grep` over `configs/` and `tools/`).
- `tools/scene_viewer/scene_viewer.cpp`:
  - `resolveHudLayout` (line 211) parses the layout; `--spectator-hud` takes the default spectator lines.
  - Lines 951 to 1024 fill `ShellHudInputs` with `followed = nullptr`, `layout = &hud.layout`, and the spectator rows only under `--spectator-hud`. `HudState::offense_timers` and `defense_timers` come from the script.
- `tools/scene_viewer/scene_script.cpp:169` `parseVoiceTimer`: the first field is `offense` or `defense`; at most two rows per side.
- `src/unbound/serve/config_page/config_page.html:258`: dictionary row `hud-key-font`, "text height".

After H1, H1b and H1c merge:
- `render::resolveFollowElement`;
- `shell::resolveFollowLayout(layout, followed_team)` in `//src/unbound/shell:follow_layout`;
- `HudState::team_offense_timers` and `team_defense_timers`, index `t - 1`.

## Design

1. **New leaf `src/unbound/render/hud_row_scale.hpp`**, target `//src/unbound/render:hud_row_scale`, dep `:hud_row_geometry` only. It holds `HudRowMetrics`, `hudRowMetrics` and `weaponsBackdropHeight`.
   - The scale is `font_px / 16`. An absent `font=` is 16, so every existing line has scale 1 and draws exactly as today.
   - Text never goes below 10 px (`k_hud_row_min_text_px`). That is today's value font, the smallest text a row already uses.
   - At `font=10` (scale 0.625): pitch 20, caption 10, gap 1.25, bar 7.5. One row needs 10 + 1.25 + 7.5 = 18.75 px, so it fits its pitch.
2. **`hud.cpp`:**
   - `drawBarElement` takes `hudRowMetrics(e.font_px)` once and uses its caption font, gap, value font and inset. The bar itself keeps the element's `size=`.
   - `drawWeaponsElement` takes the metrics for pitch, caption font, gap and bar height, in both `draw_row` and `draw_arm_row`. The key column (30), the outline's outsets (4 and 3) and the key cap's inset, height and rounding are multiplied by the scale. The key cap's font is `max(10, 12 * scale)`.
   - Outline and pulse thicknesses stay as they are.
   - In `drawHudLayoutElements`, the backdrop panel takes the `font_px` of the first enabled `weapons` element of its group. Its height is `weaponsBackdropHeight(rows, font_px)`, with the bottom edge, x and width kept.
     Change the local helper `panelBackdropsAWeaponsElement` to return that element's `font_px` as `std::optional<float>`.
   - `drawHudLayout`'s Doxygen in `hud.hpp` says that `font=` scales `bar` and `weapons` as above.
3. **Dictionary:** row `hud-key-font` reads "text height; on bar and weapons it scales the whole row (16 is full size, text never below 10 px)".
4. **Scene viewer:**
   - The layout it draws is `shell::resolveFollowLayout(hud.layout, followed_team)`.
     `followed_team` is `agents[0]`'s team under `--spectator-hud` or `--pov-hud`, else nullopt.
   - `--pov-hud` stages the first- or third-person follow of the ego: the `--hud` layout with the ego as the followed player. It supplies the spectator rows exactly as `--spectator-hud` does (the `--spectator-rows` fixture included), and `spectator_layout` stays false.
   - `--voice-timer`'s first field also takes `offense1`..`offense4` and `defense1`..`defense4`. Such a row goes to that team's list, at most two rows per list. `offense` and `defense` keep their meaning.
   - Add `//src/unbound/shell:follow_layout` to the viewer's deps.

### Public API sketch

`src/unbound/render/hud_row_scale.hpp` (new):

```cpp
/// \brief The smallest text a scaled HUD row draws, in px.
inline constexpr float k_hud_row_min_text_px = 10.0f;

/// \brief The row sizes of a `bar` or `weapons` element at its `font=`.
struct HudRowMetrics {
    float scale = 1.0f;       ///< font_px / 16
    float bar_h_px = 0.0f;    ///< a weapon row's bar height
    float caption_font_px = 0.0f;
    float caption_gap_px = 0.0f;
    float value_font_px = 0.0f;
    float value_inset_px = 0.0f;
    float pitch_px = 0.0f;    ///< one weapon row to the next
    float backdrop_margin_px = 0.0f;
};

/// \brief The row sizes at `font_px`.
/// \detail scale = font_px / 16. Bar height, caption gap, value inset, pitch and backdrop margin
///   are hud_row_geometry.hpp's constants times scale. The caption and value fonts are their
///   constants times scale, but at least k_hud_row_min_text_px. At font_px 16 every member equals
///   its constant exactly. Below about 9.2 px the text minimum makes a weapon row's content
///   taller than its pitch, so rows touch. Pure.
/// \pre font_px > 0.
[[nodiscard]] HudRowMetrics hudRowMetrics(float font_px);

/// \brief The height of a weapons backdrop panel for `row_count` rows of a `weapons` element at
///   `font_px`: 0 for no rows, else `row_count * pitch_px + 2 * backdrop_margin_px` of
///   hudRowMetrics(font_px). Pure.
/// \pre font_px > 0.
[[nodiscard]] float weaponsBackdropHeight(std::size_t row_count, float font_px);
```

A `font=` of 0 or less on `bar` or `weapons` parses today. The drawing code treats it as 16.

`tools/scene_viewer/scene_script.hpp`:

```cpp
    /// `--pov-hud`: draws the `--hud` layout as a spectator's first- or third-person follow of the
    ///   ego: the follow keys resolve for the ego's team, and the player-list rows of
    ///   `--spectator-hud` (or its `--spectator-rows` fixture) are supplied. Needs `--hud`, else
    ///   "--pov-hud needs --hud"; with `--spectator-hud`: "--pov-hud and --spectator-hud exclude
    ///   each other". Off by default.
    bool pov_hud = false;
    /// The `--voice-timer offense<t>:...` rows (t 1..4), index t - 1; see offense_timers.
    std::array<std::vector<HudVoiceTimer>, 4> team_offense_timers;
    /// The `--voice-timer defense<t>:...` rows (t 1..4), index t - 1; see offense_timers.
    std::array<std::vector<HudVoiceTimer>, 4> team_defense_timers;
```

`--spectator-rows` is accepted with `--spectator-hud` or `--pov-hud`.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at 1735a13c6:

| Changed header | Target | Dependents |
|---|---|---|
| `render/hud_row_scale.hpp` (new) | `//src/unbound/render:hud_row_scale` | 0 before this plan |
| `render/hud.hpp` (Doxygen) | `//src/unbound/render:hud` | 22 |
| `tools/scene_viewer/scene_script.hpp` | viewer targets only | the `scene_viewer` binary has 2 |

Files: `hud_row_scale.hpp` and `.cpp` (new), `render/BUILD.bazel`, `hud.cpp`, `hud.hpp`, `config_page.html`, `scene_script.hpp`, `scene_script.cpp`, `scene_viewer.cpp` and the viewer's `BUILD.bazel`.
That is 10 files in `render`, `serve` (data) and the viewer, about 60 to 80 coder turns.

### Derived data

None. No shipped line changes, and scale 1 reproduces today's sizes.

## Acceptance criteria

1. `hudRowMetrics(16)` equals the `hud_row_geometry.hpp` constants member by member.
2. `hudRowMetrics(10)` keeps caption and value text at 10 px, and `caption_font_px + caption_gap_px + bar_h_px <= pitch_px`.
3. `weaponsBackdropHeight(n, 16)` equals `weaponsBackdropRect(r, n).h` for every n from 0 to `k_hud_weapons_max_rows`.
4. `hud.cpp` reads no row size constant directly in the bar and weapons drawing; every one comes from `hudRowMetrics` (reviewer reads the diff).
5. The scene viewer draws `--hud default` pixel-identical before and after this plan, at 1280x720 with `--match`, for the light, medium and heavy suits. The coder compares the PNG files with `cmp` and names the result in the commit message.
6. With `--spectator-hud`, a `mirror=follow` element is mirrored for `--ego-team 2` and not for `--ego-team 1`. With `--hud` and without `--pov-hud`, `when=follow` elements do not draw.
7. `bazel test //...` is green.

## Test contract

- **`hudRowMetrics`:** font 16 (the constants), 32 (every size doubled, text included), 10 (text at the minimum, the other sizes at 0.625 of the constants), and one value where only the value font is at the minimum (14).
- **`weaponsBackdropHeight`:** 0, 1 and `k_hud_weapons_max_rows` rows, at 16 (equal to `weaponsBackdropRect`) and at 10.
- **Scene script:**
  - `--pov-hud` with `--hud default` sets the flag; without `--hud`, and with `--spectator-hud`, the documented errors.
  - `--spectator-rows` is accepted with `--pov-hud`.
  - `--voice-timer offense2:A:grab:10` lands in `team_offense_timers[1]`.
  - `offense0`, `offense5` and `offensex` give the existing "invalid --voice-timer" error. So does a third row in one list; two rows each in `offense` and `offense1` are fine.
- **Smoke:** run the viewer binary, as its existing end-to-end smoke test does, with `--spectator-hud --ego-team 2 --spectator-rows 8 --playback 60/300`, and with `--hud default --pov-hud`. Both exit 0 and write a picture.
- **Must not be tested:** pixel positions of text, or colours.

## Playtest steps

None: nothing shipped changes. H2 carries the visual checks.

## Sequencing

1. `hud_row_scale.hpp/.cpp` and its target.
2. `hud.cpp`, `hud.hpp` and the `:hud` dep. Compare the viewer pictures (criterion 5) here.
3. The dictionary row in `config_page.html`.
4. The scene viewer: script flags, then the resolved layout, rows and timers.
5. `bazel test //...`.

Each step builds on its own. It needs H1b and H1c merged. It shares `hud.cpp` and `hud.hpp` with H1c and no file with K2a, K2b or K2c.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function has `\brief`, and `\pre` where real.
- [x] Numbers sourced: the constants from `hud_row_geometry.hpp`; the 10 px minimum is today's value font; the `font=10` row was recomputed (18.75 <= 20).
- [x] Every "Current state" claim is cited from code read at 1735a13c6; H1, H1b and H1c from their plans.
- [x] No probe needed: scale 1 is an identity, checked by criteria 1, 3 and 5.
- [x] No playtest step, no IDs.
- [x] New edges: `render:hud -> render:hud_row_scale -> render:hud_row_geometry`, and the viewer to `shell:follow_layout`.
- [x] Blast radius filled; no widely included header touched.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
