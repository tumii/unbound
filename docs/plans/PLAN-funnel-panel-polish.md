# PLAN-funnel-panel-polish: the funnel's dim levels and a key column for loadouts

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-02.md, bullets "M menu SELECT TEAM must be 60% not 20% dimmed (it is clickable, I think the numbers where switched and I did not remark on it during planning: clickable but locked: dimmed to 60, not clickable: 20 percent)" and "numbers before loadouts shall be in a column of their own, may be styled like keys (with the border)"
Concept sources: none; `guidance/unbound - menus.csv` has no row on the funnel. `docs/PLAYTEST.md` P-FUNNEL-02 states the old levels and is rewritten by the orchestrator.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A panel that takes a click must look more alive than one that does not: the collapsed SELECT TEAM, the only way back to the team, draws at 60 %, and a panel you cannot reach yet at 20 %. The loadout number becomes a key cap in its own column, so it reads as the keypad key it is and the names line up.

## Scope

- In: `k_locked_panel_alpha` and `k_done_panel_alpha` swap values. The number leaves the loadout label on the spawn screen and on the loadout screen's row list and draws as a key cap in a column of its own.
- Out: any change to which panel is in which state; the cap showing the bound key instead of the row number (a rebound `bind_loadout_N` still shows N, as today); making the cap clickable; ISSUE 26-11-01-02 (press-through on locked panels); ISSUE 26-11-01-05.

## Current state

- `src/unbound/ui/funnel_panels.hpp`: `PanelState` (`k_active`, `k_locked` takes no clicks, `k_done` a click reopens), `k_locked_panel_alpha = 0.6F`, `k_done_panel_alpha = 0.2F`, `panelAlpha`. The doc comments name the constants, not the numbers.
- `src/unbound/ui/funnel_panels_test.cc:29-30` pins `k_locked_panel_alpha > k_done_panel_alpha`.
- `src/unbound/app/shell_panels.cpp` `drawLoadoutPanelBody`: label `std::to_string(i) + "  " + loadoutName(...)`, then a glow button, then the suit letter and readout drawn beside it from `k_suit_letter_column_px` (16) and `k_suit_count_column_px` (56), both private there.
- `src/unbound/app/loadout_screen.cpp` `drawRowList`: `ImGui::Selectable(std::to_string(i) + ": " + row.name)`, nine rows.
- `src/unbound/render/keycaps.hpp` `drawKeycaps`: fill `IM_COL32(40, 40, 40, 200)`, border `IM_COL32(200, 200, 200, 255)`, label 12 px centred, fixed colours that ignore ImGui's style alpha. `render/hud.cpp:2355` already draws a single cap through `std::span(&cap, 1)`.

## Design

- Modules: `ui`, `render` (one default argument), `app`. New edge `app:shell_panels -> render:keycaps` and `app:loadout_screen -> render:keycaps`; app may depend on render.
- `drawKeycaps` gains `float alpha = 1.0f`, because a disabled row (`ImGui::BeginDisabled`, suit full or no team) must grey its cap with the row. Callers pass `ImGui::GetStyle().Alpha`; inside `BeginDisabled` that already carries the disabled factor.
- The row columns become a pure function in `funnel_panels.hpp`, so the geometry is testable and the two column constants move out of `shell_panels.cpp`.
- Spawn screen row, left to right: key cap, button (name only), suit letter, readout. The cap is `k_funnel_loadout_row_height_px` square at the row's left, `lit` when the row glows (`loadout_confirmed && selected_loadout == i`), `lit_color` the row's `k_glow_fill`. It is a drawn item, not a button.
- Loadout screen row: `drawKeycaps` at the cursor with `cap_px = ImGui::GetTextLineHeight()`, `lit` when `selected_row == i`, lit colour the style's `ImGuiCol_Header`, then `ImGui::Dummy` of the cap's size, `ImGui::SameLine()`, then `ImGui::Selectable(row.name)`. The INVALID tag stays behind it. An empty row name still needs a unique id: the existing `ImGui::PushID(i)` gives it.
- No config key, binding, wire or map change. KEYS.md unchanged.
- Numbers: 0.6 and 0.2 from the draft; the cap's size is the row height (engineering: square, as every other key cap).

### Public API sketch

```cpp
// src/unbound/ui/funnel_panels.hpp
inline constexpr float k_locked_panel_alpha = 0.2F;
inline constexpr float k_done_panel_alpha = 0.6F;

/// \brief A loadout row's suit letter column width, px.
inline constexpr float k_funnel_suit_letter_column_px = 16.0F;
/// \brief A loadout row's readout column width, px.
inline constexpr float k_funnel_suit_count_column_px = 56.0F;

/// \brief One loadout row's columns, x from the panel's inner left, px.
struct LoadoutRowColumns {
    float key_x = 0.0F;     ///< the key cap's left edge
    float key_w = 0.0F;     ///< the cap's width, k_funnel_loadout_row_height_px
    float button_x = 0.0F;  ///< the loadout button's left edge
    float button_w = 0.0F;  ///< the button's width, at least 0
    float letter_x = 0.0F;  ///< the suit letter column's left edge
    float count_x = 0.0F;   ///< the readout column's left edge
};

/// \brief The columns of a loadout row in a panel `inner_w` wide with `spacing` between columns.
/// \pre `inner_w >= 0`, `spacing >= 0`.
/// \detail `key_x = 0`, `key_w = k_funnel_loadout_row_height_px`, `button_x = key_w + spacing`,
///   `letter_x = button_x + button_w + spacing`, `count_x = letter_x +
///   k_funnel_suit_letter_column_px + spacing`, and `button_w` takes what is left so that `count_x
///   + k_funnel_suit_count_column_px == inner_w`, floored at 0. So the columns keep their order
///   and do not overlap; below the width the fixed columns need, `button_w` is 0 and the row
///   overruns `inner_w`. Pure.
[[nodiscard]] constexpr LoadoutRowColumns loadoutRowColumns(float inner_w, float spacing);

// src/unbound/render/keycaps.hpp
/// \brief As today, every colour's alpha times `alpha`: fill, lit fill, border, label and key name.
/// \pre as today, and `0 <= alpha <= 1`. `alpha == 1` draws exactly what today's call draws.
void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px,
                 std::span<Keycap const> caps, bool show_key_names, ImU32 lit_color,
                 float alpha = 1.0f);
```

`src/unbound/app/shell_panels.hpp` `drawFunnelColumn` \detail changes "nine rows (button, suit letter, ui::suitCountText readout)" to "nine rows (key cap with the row number, button with the loadout's name, suit letter, ui::suitCountText readout), by ui::loadoutRowColumns".

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `ui/funnel_panels.hpp` | `//src/unbound/ui:funnel_panels` | 19 |
| `render/keycaps.hpp` | `//src/unbound/render:keycaps` | 16 |
| `app/shell_panels.hpp` | `//src/unbound/app:shell_panels` | 10 |

No header most of the tree includes. Expected size: 7 files (`funnel_panels.hpp`, `funnel_panels_test.cc`, `keycaps.hpp`, `keycaps.cpp`, `shell_panels.hpp`, `shell_panels.cpp`, `loadout_screen.cpp`) plus `app/BUILD.bazel`; three modules, all thin; about 35 coder turns.

## Acceptance criteria

- `panelAlpha(k_done) == 0.6F`, `panelAlpha(k_locked) == 0.2F`, `panelAlpha(k_active) == 1.0F`.
- Every loadout row on the spawn screen shows the number only in a bordered key cap, and the button's label holds the name only.
- A row disabled by a full suit or no team greys its cap with the row.
- The confirmed loadout's cap is lit like its row.
- The loadout screen's nine rows show the same cap, the name beside it, and the INVALID tag still after the name.
- The column fits at 1280x720 and 1920x1080, teamless and with four teams, with the longest default loadout name (`funnelColumnLayout` unchanged).
- `scripts/dependency-graph.sh --check` passes with the new edges.

## Test contract

- `panelAlpha`: each `PanelState` gives its constant; `k_active_panel_alpha > k_done_panel_alpha > k_locked_panel_alpha > 0`. The clickable state outranks the unreachable one: that is the behaviour, the two numbers are the documented contract of this plan and may be asserted once.
- `loadoutRowColumns`: for `inner_w` well above the fixed columns: columns in order `key_x <= button_x < letter_x < count_x`, no two overlap, `count_x + k_funnel_suit_count_column_px == inner_w`, `key_w == k_funnel_loadout_row_height_px`. Boundary: `inner_w` exactly the fixed columns' sum: `button_w == 0`. Below it: `button_w == 0`, never negative. `spacing == 0`: columns abut.
- `drawKeycaps` is ImGui drawing code, as `keycaps_test.cc` says; it stays unpinned there. Do not add an ImGui context for it.
- Smoke: `bazel-bin/tools/scene_viewer/scene_viewer --menu map-select --funnel-stage loadout --size 1280x720 --out generated/sv/funnel-panel-polish/loadout`, then the same with `--funnel-stage reopen`.
- Do not test: the pixel widths' values, the cap's colours.

## Playtest steps

The orchestrator replaces the brightness wording of P-FUNNEL-02 and adds:

- P-FUNNEL-13 `./play --host`, pick CORE, then a loadout. Correct: SELECT TEAM collapsed and clearly readable at 60 %, SELECT SPAWN before a loadout pick clearly fainter at 20 %, and clicking SELECT TEAM reopens it. Wrong: the collapsed team title fainter than the unreachable panel. Over-corrected: SELECT TEAM competing with the active panel.
- P-FUNNEL-14 Same screen, then L. Correct: numbers 1 to 9 in a straight column of bordered caps left of the names on both screens; a full suit greys its row with the cap; the picked row's cap lit. Keypad 4 still picks row 4. Repeat at 1920x1080. Wrong: a number left in the label, caps off the row's centre. Over-corrected: caps louder than the names.

## Sequencing

1. `funnel_panels.hpp`: swap the two values, add `LoadoutRowColumns`; flip `funnel_panels_test.cc`. Builds alone.
2. `keycaps`: the `alpha` argument, default 1. Builds alone, every caller unchanged.
3. `shell_panels.cpp`, `shell_panels.hpp`, BUILD dep: the spawn-screen column.
4. `loadout_screen.cpp`, BUILD dep: the row list.

Disjoint from every other plan of this set; may run in parallel with any of them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
