# PLAN-loadout-id-scopes: a loadout row may be named like a suit or a button

Status: ready
Pair: low
Backlog source: docs/backlog/bugreports.md, line 3: "Loadout menu: when two items have the same name, we get an error (and cannot select the homonymous item, see screenshot_20261109_081545.png) (so if the loadout is called Light, and I change it to Medium suit, I cannot change back to Light suit)"
Concept sources: none (an ImGui id defect)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On the loadout screen a row whose name equals the label of a widget in its own editor (a suit radio "Light", "Medium", "Heavy", or the "Select" button) can be clicked, and so can that widget, and Dear ImGui's "2 visible items with conflicting ID" overlay no longer appears. The shipped default rows are named after the suits, so today the first three rows hit this as soon as their suit is changed.

## Scope

- In: the row list and the selected row's editor submit their items in different ImGui id scopes.
- Out: the row name's handling of `##` (ImGui cuts the visible label there) and of an empty name; the suit list in `drawSuitRadio` (ISSUE 26-09-26-05); the browser panel's loadout tab; any layout change.

## Current state

All in `src/unbound/app/loadout_screen.cpp` (target `//src/unbound/app:loadout_screen`):

- `drawLoadoutScreen` (about line 714-719) draws `drawRowList` and then `drawSelectedRowEditor` inside the same child window `"##left"`.
- `drawRowList` (line 307-331): per row `i` in 1..9 `ImGui::PushID(i)`, then `ImGui::Selectable(row.name.c_str(), ...)`, `ImGui::PopID()`.
- `drawSelectedRowEditor` (line 336-455): `ImGui::PushID(i)` with `i = screen->selected_row`, then `InputText("##name")`, `drawSuitRadio` (line 135-149: `ImGui::RadioButton(label)` with `label = suit::displayName(suit)`), the combos (each inside its own `PushID` with a `##` label), `ImGui::Button("Select")`, `ImGui::PopID()`.
- An ImGui item id is the hash of its label seeded with the top of the id stack. For the selected row both functions push the same integer in the same window, so the row's `Selectable(row.name)` and an editor item with the same label get the same id. The screenshot shows row 1 named "Light" and the radio "Light" both outlined in red with ImGui's message "Programmer error: 2 visible items with conflicting ID!".
- `src/unbound/app/loadout_screen_test.cc` tests the pure helpers of the screen (rows, options, arm choices); nothing in it creates an ImGui context.
- No issue file covers this.

## Design

- One file, `src/unbound/app/loadout_screen.cpp`; no header, BUILD, config or key change.
- `drawRowList`: wrap the whole `for` loop in `ImGui::PushID("rows")` / `ImGui::PopID()`. The per-row `PushID(i)` stays inside it.
- `drawSelectedRowEditor`: replace `ImGui::PushID(i)` by `ImGui::PushID("editor")` followed by `ImGui::PushID(i)`, and the closing `ImGui::PopID()` by two. The inner integer keeps per-row state (an open combo, the focused name field) separate per row, as today.
- Result: a row item's id is seeded by ("rows", i), an editor item's by ("editor", i); no label can make them equal.

### Public API sketch

None. No public declaration changes; `loadout_screen.hpp` is not edited.

### Blast radius

- No header changes. `//src/unbound/app:loadout_screen` has 7 dependent targets (`bazel query 'rdeps(//..., //src/unbound/app:loadout_screen)' | wc -l`), all rebuilt by the `.cpp` edit alone.
- Expected size: 1 file, 1 module, about 10 coder turns.

### Derived data

None. Checked: no config key, layout, hold table, map, snapshot or hash depends on ImGui ids; ImGui stores no per-id settings for these items (`Selectable`, `RadioButton`, `Button`, `InputText`), so no saved `imgui.ini` state is orphaned.

## Acceptance criteria

- In `drawRowList` every `ImGui::Selectable` of a row is submitted between `ImGui::PushID("rows")` and its `ImGui::PopID()`.
- In `drawSelectedRowEditor` every item is submitted between `ImGui::PushID("editor")` and its `ImGui::PopID()`, with the row's integer id pushed inside it.
- Every `PushID` in the file has exactly one matching `PopID` on every path (the two functions have no early return between them today; keep it so).
- `//src/unbound/app:loadout_screen_test` passes unchanged.

## Test contract

No public function is added or changed, so the tester writes no new test and must not reach into ImGui's id stack. `//src/unbound/app:loadout_screen_test` and `:loadout_panel_model_test` must stay green. The behaviour is confirmed by the playtest step.

## Playtest steps

P-CFG-41: `./play`, open the loadout screen (N), 1280x720 and 1920x1080.
1. Select row 1 (named "Light" in the default set), click the suit radio "Medium", then click "Light" again. Correct: the suit changes both times, no red outline, no "MESSAGE FROM DEAR IMGUI" box. Wrong: the radio does not react or the red box appears.
2. Rename row 2 to "Select", hover and click the row and then the "Select" button. Correct: the row is selected by its line, the button selects the loadout. Wrong: red outlines or a dead button.
3. Rename row 3 to "Heavy" while its suit is light, click the "Heavy" radio. Correct: suit becomes heavy.

## Sequencing

1. The two edits in `loadout_screen.cpp`; `bazel build //src/unbound/app:loadout_screen` and `bazel test //src/unbound/app:loadout_screen_test`.

Can run in parallel with every other open plan (no shared file).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no API change).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (the id clash from the two `PushID(i)` sites and ImGui's own message in the screenshot).
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (not touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
