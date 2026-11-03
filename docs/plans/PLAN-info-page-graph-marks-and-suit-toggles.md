# PLAN-info-page-graph-marks-and-suit-toggles: tell pistol and shotgun apart; show or hide each suit's lines

Status: ready
Pair: low (two production files in one tool package, no sim, wire, C++ or threading change; every decision, name and CSS rule written below)
Backlog source: docs/backlog/open-decisions-review.md, line 25: "[26-10-31-00](../issues/low-26-10-31-00-pistol-shotgun-same-graph-line.md): Decide: pistol and shotgun draw the same graph line". Developer verdict (planning session): "Page only: draw with o markers; while you edit the page, add toggles to show the LMH armor horizontals and their respective down lines". Recorded in docs/plans/PLAN-runway.md, plan D.
Concept sources: none. The damage viewer is a page tool; no `guidance/` row covers it, and no deviation file applies. The game's colour table (`weapon::color` in `unbound/common/weapon/weapons.hpp`) stays as it is ("page only").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

In the info page's "Damage over time" viewer (Equipment tab):
- Pistol and shotgun now draw identical lines: both are sidearms (dotted SA style) in `#ffe633`. After this plan, one of the two lines carries small `o` marks at its steps, and its matrix swatch shows an `o` as well. With both boxes checked, the two curves can be told apart.
- Three new checkboxes (Light, Medium, Heavy) show or hide each suit's dashed shield-plus-armour line together with every weapon's vertical time-to-kill line for that suit.

## Scope

- In:
  - `make_info_page.py`:
    - `graph_marked`, the rule that decides which weapon gets marks;
    - `marked` in `graph_json`;
    - the swatch class in `render_graph_matrix`;
    - `render_graph_suit_toggles`;
    - the `WEAPON_GRAPH_SUITS` value in `render_stats`.
  - `info_page.html`:
    - the template marker;
    - CSS;
    - the viewer script (marks, suit filter, listeners);
    - the caption sentence.
  - Closing issue 26-10-31-00.
- Out:
  - The game's weapon colours and line styles (`STYLES`).
  - The weapon table.
  - The TTK walk (26-11-03-00).
  - Script parsing (26-10-28-03).
  - Any other viewer control.
  - Marks on the vertical TTK lines.

## Current state

All in `src/unbound/serve/info_page/` (`//src/unbound/serve:make_info_page`, used by the `:info_page` genrule).

`make_info_page.py`:
- `# ISSUE 26-10-31-00 Pistol and shotgun draw the same graph line` sits on line 437, above `SIDEARM_ROWS = {'thumper': 'grenade_launcher', 'pistol': 'chaingun'}`.
- `graph_rows(weapons)` returns `[(title, {column: weapon})]`, with columns among `GRAPH_COLUMNS = ('SA', 'S', 'M', 'L')` and the rows in their documented order. It raises `ValueError` on a bad `SIDEARM_ROWS` or `LEAD_FAMILIES` entry. The pistol joins the chaingun row; the shotgun has a row of its own, later in the order.
- `graph_column(w)`: 'SA' for a sidearm, else the size label.
- `render_graph_matrix(weapons)`: one checkbox per weapon (`data-weapon`, `data-col`), labelled by `<span class="swatch line-{column}" style="color:{color}">`.
- `graph_json(stats)`: its docstring lists the exact weapon keys `name, display_name, column, color, shot_ticks, pellets, impact_hp, blast_hp, impact_delay_ticks, blast_delay_ticks, blast_radius_m`. Suits are `{name, display_name, kill_hp, armor, armor_damage_reduction}`, in the stats order (light, medium, heavy).
- `render_stats(stats)` maps template marker names to values (`WEAPON_GRAPH_MATRIX`, `WEAPON_GRAPH_DATA`, …). `fill()` exits when a template marker has no value; a value without a marker is unused.
- `build()` calls `check_graph_data(stats)`, then `render_stats`. `main()` turns a `ValueError` from `build` into exit 1.

`info_page.html`:
- CSS lines 113-155:
  - `.swatch` is an 18 px wide, 0 high span with a 2 px `border-top`; `.swatch.line-sa` is dotted.
  - `.graph-controls label` turns into a 3-column grid below 700 px (`@media (max-width:700px)`).
  - `.graph-svg .pool` is the suits' dashed line.
- Lines 495-520: the caption paragraph, then `.graph-viewer`, which holds `<!--__WEAPON_GRAPH_MATRIX__-->` and `.graph-main`. `.graph-main` holds `.graph-plot`, `.graph-controls` (the accuracy and distance sliders) and the `p.dim` accuracy note.
  - The caption says: "The dashed lines are the light, medium and heavy suits' shield plus armor; a weapon's vertical line marks its time to kill, which a suit's damage reduction can put slightly right of where the curve crosses that suit's line."
- The viewer script (lines 826-1257):
  - `draw()` loops `data.suits.forEach` once for the dashed `pool` lines and their initial letter (lines 1049-1054).
  - Per checked weapon, it builds the step path `d` from `s.ticks`/`s.sums`, starting at index `start`, and calls `strokes(d, w.color, w.column, inside)`.
  - It then loops `data.suits.forEach` again for each suit's kill marker, the vertical line from `py(suit.kill_hp)` to the bottom (lines 1070-1079).
  - `boxes = viewer.querySelectorAll('input[data-weapon]')`; the change listeners are at lines 1249-1251.
  - No JavaScript runs in the build or the tests (issue 26-10-28-03).

Data, from the generated `bazel-bin/src/unbound/serve/info_stats.json`:
- Graphed weapons that share colour and column: pistol and shotgun only (`#ffe633`, SA).
- The chaingun S/M/L share that yellow, but in other columns.
- The thumper and the grenade launchers share `#ff8c1a`, also in different columns.

Tests:
- `make_info_page_test.py` patches `SIDEARM_ROWS` and `LEAD_FAMILIES` through `patched()`.
- `GraphJsonTest.test_holds_exactly_the_documented_keys_and_values` pins the key set.
- `config_server_test.cc:743` checks that `id="weapon-graph-data"` and `class="graph-matrix"` are in the served page.

## Design

- Rule, decided: marks go to the weapon whose colour and column repeat an earlier graphed weapon's, in `graph_rows` order. This is not a catalogue name, so a later collision is caught too. Today that marks the shotgun (its row comes after the chaingun row, which holds the pistol).
  - Marks separate only two lines. A third weapon repeating the same pair is a build error (`ValueError`, exit 1), so a future collision cannot pass silently.
- Suit toggles: one checkbox per suit, generated from the stats (not hard-coded), in a line of their own under the sliders.
  - They sit outside `.graph-controls`, so the narrow-screen grid rule does not reach them.
  - All start checked, so the page opens as it does today.
  - A suit whose box is unchecked draws neither its dashed line and letter nor any weapon's vertical line to it.
- Numbers (engineering, page-only):
  - mark radius 3 px;
  - marks thinned so that consecutive drawn marks are at least 8 px apart on screen; a pistol-like schedule zoomed out would otherwise paint a solid band;
  - mark stroke 1.5 px, matching the M and SA line width.

### Public API sketch

`make_info_page.py` (docstrings are the contract; the tester tests from them):

```python
def graph_marked(weapons):
    """Names of the graphed weapons drawn with o marks, as a set. Walking `graph_rows(weapons)` in
    row order (columns SA, S, M, L within a row), a weapon whose (color, column) pair an earlier
    weapon of the walk already has is marked; the first weapon with a pair is not. Raises
    ValueError naming the three weapons when a third weapon repeats a pair, since marks separate
    only two lines. Raises what graph_rows raises."""


def render_graph_suit_toggles(suits):
    """The viewer's suit line toggles: `<p class="graph-suits">suit lines` followed by one
    `<label><input type="checkbox" data-suit="{name}" checked> {display_name}</label>` per suit,
    in the order of `suits`, each name and display name escaped, then `</p>`. Every box starts
    checked."""
```

Changed docstrings:
- `graph_json`: the weapon key list gains `marked` (last). It is `True` exactly for the names in `graph_marked(stats['weapons'])`, else `False`. "Raises what graph_marked raises."
- `render_graph_matrix`: "… labelled by a swatch in the weapon's colour and its column's line style, with class `marked` added for a weapon in `graph_marked(weapons)` …". The swatch's class attribute becomes `swatch line-{column}` or `swatch line-{column} marked`.
- `render_stats`: gains `'WEAPON_GRAPH_SUITS': render_graph_suit_toggles(suits)`.

`info_page.html`:

1. Template: insert `<!--__WEAPON_GRAPH_SUITS__-->` inside `.graph-main`, right after the closing `</div>` of `.graph-controls` and before the `p.dim` accuracy note.
2. CSS, after the `.swatch.line-l` rule:
   ```css
   .swatch.marked { position:relative; }
   .swatch.marked::after { content:''; position:absolute; left:5px; top:-5px; width:5px; height:5px;
     border:1.5px solid currentColor; border-radius:50%; background:var(--bg); }
   .graph-svg .mark { fill:var(--bg); stroke-width:1.5; }
   .graph-suits { display:flex; flex-wrap:wrap; align-items:center; gap:0.4em 1.2em; margin:0.6em 0 0;
     font:0.85em var(--mono); color:var(--dim); }
   .graph-suits label { display:inline-flex; align-items:center; gap:0.3em; color:var(--text);
     cursor:pointer; }
   ```
3. Caption: replace the sentence quoted in Current state with: "The dashed lines are the light, medium and heavy suits' shield plus armor, each with its initial; a weapon's vertical line marks its time to kill, which a suit's damage reduction can put slightly right of where the curve crosses that suit's line. The suit boxes under the plot show or hide a suit's dashed line and every vertical line for it. Where two weapons share colour and line style, the later one's line carries o marks." Keep the rest of the paragraph.
4. Script:
   - Beside `boxes`: `var suitBoxes = viewer.querySelectorAll('input[data-suit]');`. Beside `STYLES`: `var MARK_RADIUS = 3;` and `var MARK_SPACING = 8;`.
   - `function shownSuits()` returns `data.suits` filtered to the suits whose `input[data-suit="<name>"]` box is checked. A suit without a box is shown.
   - `function drawMarks(s, start, horizon, color, parent)` walks `i` from `start` while `i < s.ticks.length && s.ticks[i] <= horizon`. With `x = px(s.ticks[i] * data.tick_s)`, it skips the step when `x - last < MARK_SPACING`, where `last` starts at `-Infinity` and is the x of the last drawn mark. Otherwise it draws `node('circle', { cx: fixed(x), cy: fixed(py(s.sums[i])), r: MARK_RADIUS, stroke: color, 'class': 'mark' }, parent)` and sets `last = x`.
   - In `draw()`:
     - `var suits = shownSuits();` before the pool lines;
     - both `data.suits.forEach` loops become `suits.forEach`;
     - after `strokes(d, w.color, w.column, inside)`, `if (w.marked) drawMarks(s, start, horizon, w.color, inside);`.
   - Listeners: `suitBoxes.forEach(function (box) { box.addEventListener('change', redraw); });` beside the weapon boxes' listener.
   - The matrix row and column buttons select `input[data-weapon]` / `input[data-col=…]` and must not reach the suit boxes. They don't, because the suit boxes carry neither attribute.

### Blast radius

| Changed | Target | rdeps |
|---|---|---|
| `make_info_page.py`, `info_page.html` | `//src/unbound/serve:make_info_page`, `//src/unbound/serve:info_page` | 12 (`serve:serve`, `info_page_table_test`, `config_server_test`, `app:launch`, `app:main`, `app:launch_test`, `app:panel_quit_smoke_test`, the Windows dist) |

No C++ header changes. The rebuilt `info_page_html.hpp` relinks `serve` and the binaries only.

Size: 2 production files, 1 module, about 30 coder turns.

### Derived data

None. No kernel hash, wire, replay, map or layout change. The generated page changes; nothing pins its bytes.

## Acceptance criteria

1. With pistol and shotgun both checked, the shotgun's dotted yellow line carries `o` marks at its steps and the pistol's does not. The shotgun's matrix swatch shows an `o`; the pistol's does not. No other weapon is marked with today's catalogue.
2. A build whose graphed weapons put three on one colour and column fails `:info_page` with a message naming the three.
3. Under the sliders, one checkbox per suit (Light, Medium, Heavy), all checked on load. Unchecking one removes that suit's dashed line, its letter and every checked weapon's vertical line for that suit; re-checking restores them. The other suits' lines are untouched.
4. The page reads correctly in a 1280x720 and a 1920x1080 browser window, and below 700 px width: the suit line wraps and keeps its boxes beside their names, and the sliders keep their grid.
5. `rg -n 'ISSUE 26-10-31-00'` is empty and the issue file is deleted.
6. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`make_info_page_test.py`, from the docstrings, with fixtures under `patched()`:
- `graph_marked`:
  - No pair shared: empty set.
  - Two weapons share colour and column: only the later one in `graph_rows` order is marked. Build a case where input order and row order differ, e.g. the later-input weapon is in a lead family's row.
  - Same colour in different columns: empty set.
  - Same column with different colours: empty set.
  - Three weapons on one pair: `ValueError` whose message names all three.
  - A bad `SIDEARM_ROWS` entry: the `graph_rows` `ValueError` propagates.
- `graph_json`:
  - The exact weapon key set gains `marked`. Update `test_holds_exactly_the_documented_keys_and_values`; that test changes by design.
  - `marked` is true exactly for the `graph_marked` names.
- `render_graph_matrix`: the marked weapon's swatch has class `marked`; every other swatch has none. The existing checkbox, title and checked tests keep passing.
- `render_graph_suit_toggles`: one `input` per suit, in input order. Each has `data-suit` = name, is `checked`, and its label text is the display name. An escaped display name (`<b>`) stays escaped. No input carries `data-weapon` or `data-col`.
- `render_stats` has a `WEAPON_GRAPH_SUITS` key, and the real `info_page.html` template carries `<!--__WEAPON_GRAPH_SUITS__-->` once.
- `info_page_table_test.py`, on the real generated page:
  - In the `weapon-graph-data` JSON, no two weapons share all three of colour, column and `marked`. That is the issue's "told apart", stated as a relation.
  - The page holds one `data-suit` box per suit of `info_stats.json`.
- The script: not testable here (no JavaScript engine, 26-10-28-03). It is covered by the playtest steps.

Do not test: the mark radius or spacing, CSS values, which catalogue weapon is marked (the relation above covers it), the caption wording.

## Playtest steps

- `./play --configure`, open the info page (Equipment tab, "Damage over time"), in a 1280x720 browser window, then 1920x1080, then a window under 700 px wide.
  - Check pistol (chaingun row, SA) and shotgun (own row, SA); uncheck the rest.
    - The shotgun line shows small hollow `o` marks on its steps, and the pistol line none. The matrix swatch of the shotgun shows an `o`.
    - Zoom out to about 60 s: the marks thin out and never merge into a band.
  - Uncheck Light: its dashed line, its "L" letter and the light kill verticals of the checked weapons go; Medium and Heavy stay. Uncheck all three: only the damage curves remain. Re-check: everything comes back.
  - Wrong: a mark on the pistol, a swatch without the `o`, a vertical line left behind for an unchecked suit, suit boxes stacked into the slider grid on the narrow window.

## Sequencing

1. `make_info_page.py`:
   - `graph_marked`;
   - `marked` in `graph_json`;
   - the swatch class in `render_graph_matrix`;
   - `render_graph_suit_toggles`;
   - `WEAPON_GRAPH_SUITS` in `render_stats`.

   The template does not get the marker yet. The new value stays unused, because `fill()` checks only the markers, so the page is unchanged. Update the `GraphJsonTest` key-set expectation. Builds and tests green. Commit.
2. `info_page.html`: the `<!--__WEAPON_GRAPH_SUITS__-->` marker, CSS, caption, script (marks, `shownSuits`, listeners), together, so the boxes never appear without the script that reads them. Remove the `# ISSUE 26-10-31-00 …` line in `make_info_page.py` and delete `docs/issues/low-26-10-31-00-pistol-shotgun-same-graph-line.md`. Commit.

Disjoint from every other ready plan (no file of `serve/info_page` is in another plan).

## Out of scope / follow-ups

- Different game colours for pistol and shotgun, visible in play too. The developer chose page only.
- A JavaScript parse step for the page scripts (issue 26-10-28-03, already filed).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every new or changed function has its docstring contract, with the error cases.
- [x] Numbers sourced: mark radius, spacing and stroke are page engineering, stated in Design; no game number.
- [x] Every "Current state" claim cited from code (`graph_rows`, `render_graph_matrix`, `graph_json`, `render_stats`, `fill`, the CSS lines, `draw()`'s two suit loops, the listeners) and from the generated stats (the colour pairs).
- [x] No new dependency edge, no C++ change.
- [x] Blast radius counted (12).
- [x] Simulation invariants untouched.
- [x] Acceptance criteria hold at 1280x720, 1920x1080 and narrow width; the test contract covers every "In" line.
- [x] Open questions empty.
