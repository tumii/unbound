# PLAN-map-editor-dom-check: a browser script that exercises the map editor

Status: ready
Branch: feature/map-editor
Pair: normal
Backlog source: docs/backlog/improve-map-editor.md (line 2, "absorb FIX-verify-map-editor-js.md") and docs/backlog/FIX-verify-map-editor-js.md
Concept sources: none (an authoring tool; no guidance row covers it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runway piece 4 (docs/plans/PLAN-RUNWAY-map-editor.md, decision 7). Runs beside piece 3; no shared files.

## Goal

One command drives the map editor in a real browser: every tool, the property panel, the synced views, save, reopen and bake, from disk and through the configure panel. It replaces fifteen playtest steps that a human worked through by hand and closes ISSUE 26-09-13-12.

## Scope

- In:
  - `maps/tools/editor_check/`: a Python script on Playwright that drives Chromium, run by hand, outside the Bazel graph and CI.
  - Its section in `maps/tools/README.md`, and one `.gitignore` line for its map copy.
  - Closing ISSUE 26-09-13-12.
  - Fixing an editor defect the script finds, when the fix stays inside one function of `maps/tools/editor/*.js`.
- Out:
  - Firefox: the installed one exits at launch under Playwright (`probes/map-editor-dom-2/`). It stays in P-MAP-134, P-MAP-135 and P-MAP-140.
  - A Bazel target, a CI job, a browser download, a new third-party dependency.
  - The other configure pages (rest of PA-5c). They can reuse `session.py` later.
  - Open issues 26-12-22-03, 26-12-22-04, 26-12-21-21, 26-12-21-22: neither fixed nor asserted.
  - Test hooks in the editor's own files. The script wraps public functions from outside.
  - Judging looks: colours, dashes and outlines are not compared.

## Current state

- `maps/tools/editor/`: `index.html` loads ten classic scripts that attach `Editor.*`; `editor.js` owns the DOM and keeps its state private. `Editor.views.drawPlan(ctx, view, model, ui)` runs on every render with the live model and the plan view; `Editor.views.drawSection(ctx, view, model, axis, selection)` runs per cut once an observer is placed. `Editor.views.worldToScreen`, `sectionWorldToScreen`, `selectionHandles` and `Editor.geometry.*Aabb` are public. That is enough to read the model and to aim the mouse.
- From `file://` (`Editor.server.available()` false) Save downloads `<stem>.unbmap`, a zip of the source folder's files; the map dropdown and Bake are hidden. New asks three `window.prompt`s.
- Property panel: every row is a `.field` div with a `label` and its inputs; an `h3` heads the panel: `map`, or `<kind> <index>` with kind `structure`, `region`, `spawnZone`, `zone`, `objective` or `feature`. Fields commit on `change` and most commits rebuild the panel, so an input found before a commit is gone after it. JSON fields are textareas with a `.field-error` div after the row.
- Opening a map keeps the zoom at 8 px per cell or whatever it was and centres the plan on the world origin, so on big maps objects lie outside the view.
- `./run_map_editor` execs `bazel-bin/src/unbound/app/main --map-editor`, which prints `[config] launcher at http://127.0.0.1:<port>/#editor`, opens the browser through `xdg-open` from `PATH`, and reads `UNBOUND_CONFIG_DIR`. The editor's files are embedded in the client. In the page the editor is the iframe `#editor-frame` (`/editor/`).
- `bazel-bin/src/unbound/world/map_compile <manifest.json> <out.map.ubd>` bakes one source; exit 0 good, 1 with a message on stderr for a bad map.
- Two working scripts of the orchestrator cover the views and the panel: `/ai/unbound/generated/sv/map-editor-views/shoot.py` (188 checks on `file://`) and `/ai/unbound/generated/sv/map-editor-protocol/check.py` (35 checks through the panel). They are uncommitted; copy from them. They passed on the branch code this plan is written against.
- `//maps/tools:editor_*_test` cover the model, geometry, frames and viewsync logic under QuickJS; the DOM is in no test.
- ISSUE 26-09-13-12 has two items. (a) is this plan. (b) "`step()` push-out overshoot relation" is not about the editor: `step()` is the physics step, whose push-out is now in `resolveBodyContacts`, and ISSUE 26-09-30-08 (a) already asks for a bound and a test of exactly that overshoot. So (b) is a duplicate and the issue closes whole.

## Design

### Files

| File | Holds |
|---|---|
| `maps/tools/editor_check/check.py` | command line, prerequisites, group runner, summary, exit code |
| `maps/tools/editor_check/session.py` | results, browser start, the editor driver, save/reopen/bake helpers |
| `maps/tools/editor_check/views_checks.py` | group `views` |
| `maps/tools/editor_check/editing_checks.py` | group `editing` |
| `maps/tools/editor_check/features_checks.py` | group `features` |
| `maps/tools/editor_check/panel_checks.py` | group `panel` |

Standard library plus `playwright` only (no Pillow). Not a Bazel package. Each file starts with the copyright line and a docstring, like `map_pack.py`.

### Command line

```
python3 maps/tools/editor_check/check.py [--only GROUP]... [--chromium PATH] [--out DIR]
```

- `--only` may repeat; without it all four groups run in the order `views`, `editing`, `features`, `panel`.
- `--chromium` defaults to `/usr/bin/chromium`; `--out` to `generated/editor_check` under the repo root (git-ignored). The repo root is found from the script's own path, so the current directory does not matter.
- One line per check: `ok   <group>: <name>` or `FAIL <group>: <name>: <detail>`. After each group `<group>: <n> checks, <m> failed, <s> s`. Last line: `editor_check: <n> checks, <m> failed`.
- Exit 0: every check passed. Exit 1: a check failed. Exit 2, with one line on stderr naming the missing thing and the command that provides it: no `playwright` module, no browser at the path, `bazel-bin/src/unbound/world/map_compile` missing (groups `editing`, `features`), `bazel-bin/src/unbound/app/main` missing (group `panel`), or an unknown group. Prerequisites are checked for the chosen groups before a browser starts.
- An exception inside a group (a Playwright timeout too) becomes the failed check `group stopped` with the exception's first line, a screenshot `<out>/<group>-stopped.png` is taken, and the next group runs. A group that ran no check fails with `group ran no check`.
- Every group also ends with the check `no page errors` (Playwright's `pageerror`).
- Playwright's default timeout is set to 10 s; a bake through the panel waits up to 400 s.

### Browser

`chromium.launch_persistent_context` with a fresh profile under a temporary directory, headless, `ignore_default_args=["--hide-scrollbars"]` (a page scrollbar must be able to appear), viewport 1280x720 unless a check sets another, `accept_downloads=True`. Screenshots go to `--out`: one per group at its end and the sizes of the `views` group. Everything else (profile, packed maps, saved bundles, bakes) lives in one `tempfile.TemporaryDirectory`.

Chromium does not start inside the agents' command sandbox (`probes/map-editor-dom-1/`, `probes/map-editor-dom-2/`, BASE 43c622676: 3 s for a run outside it), so the script has to run outside it. The coder may start it, and with it `run_map_editor`, outside the command sandbox through the normal permission check, as the exception to "do not launch the game binary": the panel opens no window. If that is refused, do not look for another way: finish the code, say in the report that it was not run, and the orchestrator runs it and sends the failures back.

### The editor driver (`session.py`)

`EditorPage` wraps a Playwright page or frame plus the page that owns mouse and keyboard. After every navigation it installs one hook that wraps `Editor.views.drawPlan` and `drawSection` and stores the last model, plan view and cut views on `window`. Its API is in the sketch below; the rules behind it:

- **Aiming.** World to page pixels: `worldToScreen` (or `sectionWorldToScreen`) with the stored view, plus the canvas's bounding box and its `clientLeft`/`clientTop`. Round to whole pixels and compare results with the world position of the rounded pixel, never with the wished one.
- **`look_at`** moves the plan with right drags and zooms it with the wheel about its centre, as a user would, until the point is centred within 1 px and the wished width fits.
- **`select`** brings the object into view with its bounding box filling a quarter to a half of the plan, then clicks a 7x7 grid of points in that box until the panel heads `<kind> <index>`. Objects drawn later win a click, so a covered object may not be reachable in the plan; then it places the observer on the object's centre, sets the heights so that the object's z range fills about half of the cut, and tries the same grid in the x cut. It raises when nothing works.
- **Fields** are found by their exact label text at the moment of use. `set_field` fills and presses Enter; for a select it selects the option; for a checkbox it clicks when the state differs; for a colour row it sets the picker, then the alpha range of the rebuilt row.
- **`save`** (from `file://`) clicks Save, catches the download, and returns the parsed manifest and the bundle path. **`reopen`** opens that bundle. **`bake`** unpacks a bundle into a fresh folder and runs `map_compile`, returning exit code and stderr.
- **Edits are judged against a baseline**: `changed_keys(a, b)` compares two manifests saved by the editor, one from before the edit, and returns the changed paths (`structures[0].half_mm`). So keys the editor leaves out because they hold the default never show up.

### Checks

Each row is at least one check. "Kept" means: save, reopen, and the record in the model equals the one before the save; the saved manifest differs from the baseline only in the named paths.

**`views`** (`ubdev_testbed`, `file://`): port `shoot.py` completely (layout at 1280x720, 1920x1080, 1280x1024, 1280x657, 700x600 and 400x600; synced views; wheel, Shift+wheel, pans, middle click, lost releases, chorded buttons, focus, wheel events without a turn, long status). Its shared helpers move to `session.py`. Add:

| Action | Expectation |
|---|---|
| open `ubdev_testbed` | status starts `ubdev_testbed: 3 layers, 41x41`; the banner is hidden; both cuts are hidden until the observer is placed, then visible |
| raise with strength 60000 at (-28 m, 28 m) of layer 0, pointer moved away | the plan's pixel there is brighter than the one at (-28 m, -28 m) by at least 100 (sum of r, g, b): north is up |

**`editing`** (`file://`):

| Map | Action | Expectation |
|---|---|---|
| testbed | B, click near (0, 0) | one more structure, selected, tool back to Select |
| | drag a corner handle, then each edge handle | `half_mm` on the dragged axes equals the pointer's distance from the centre within 1 px; other axes and the centre unchanged |
| | drag the rotate handle | `yaw_deg` changes, nothing else |
| | type 3500 in `half x`, Enter; focus `half y`, move the mouse over the plan | `half_mm[0]` is 3500; the field keeps the focus |
| | Right x3; Shift+Up x2; Ctrl+Up; Ctrl+Shift+Down; Alt+Right | centre x +3 cells; half y +1 cell in total; centre z +1 cell; half z -1/2 cell but at least 1 mm; centre x +1/10 cell; each key press is undone by one Ctrl+Z |
| | Delete, Ctrl+Z | box gone, box back |
| | select a wall region, Shift+Right | status `cannot resize this shape with keys`, model unchanged |
| | x cut, box selected by a click in the cut: drag top edge, left edge, interior | `half_mm[2]` changes only; the right edge stays within 1 px while `half_mm[0]` and the centre change; the centre follows in x and z |
| | x cut, circle spawn zone selected: drag its right edge | `radius_mm` changes, the left edge stays within 1 px |
| | click an empty spot in the cut | selection cleared (panel heads `map`) |
| testbed | R one stroke, Ctrl+Z | samples of the active layer change, then are the old ones after one undo |
| | strength 70000, R click; then S click on the same spot | status `clamped at 65535`; the centre sample drops |
| | resize 64x64 `resample`, then 96x96 `cropPad`, save | layer sizes follow; structures, regions and zones are unchanged; the PNGs in the bundle have the new size |
| testbed | 5 drag, `team` 3 | one more spawn zone, a 4-point polygon, team 3 |
| | 6, three clicks, Ctrl+Z, Enter, a click, Enter | status `polygon: 3 points -- Enter closes, Esc cancels`, then 2 points, then `polygon needs 3 points` with the draft kept, then one more spawn zone of 3 points |
| | 6, two clicks, Esc, Enter | no new zone |
| | with that polygon selected: double-click an edge, drag the new vertex, press it, Delete | 4 points, moved, 3 points |
| | 2, two clicks | one more wall region between the two points |
| | F click | one more objective |
| | O drag that leaves the anchor of spawn zone 0 out, Check; Ctrl+Z, Check | status contains `spawn_zone 0 anchor outside play_bounds`; then it does not |
| testbed | 7 drag | zone `zone 1`, kind `capture`, owner 0 |
| | `name` north, `owner` 2, `kind` course, `shape` circle, `shape` polygon | each lands in the record; the circle's radius is half the smaller extent; back to 4 points |
| | `z span` on, `min` 1000, `max` 5000 | the span is `[1000, 5000]`; kept; off again: no `z_span_mm` key |
| | spawn zone 0: `zone` select offers `0: north`, choose it | `zone` is 0 and the label reads `team (0 = zone owner)` |
| | zone `owner` 5, Check; a second zone also named north, Check | status contains `zone 0: owner must be in [0, 4]`; `zone 1: duplicate name "north"` |
| testbed | 1 click; `extent` layer_offset, `z_min_mm` 0, `z_max_mm` 3000, `sign` solid; drag its top edge in the y cut | the two z fields appear only now; `z_max_mm` changes, `z_min_mm` does not |
| | 3, four clicks, Enter, `base_layer` 1; save, bake | both regions kept; bake exit 0 |
| testbed | layer 1: `fill_color` #804020 at alpha 0.5; `bounds color`; `mirror` e, `flip_x`, `rotate_quarter_turns` 1, `skybox equirect` `skybox/x.png` | the manifest gains exactly those keys, the colour within 1/255 per channel; `map_pack.py check` accepts the bundle |
| | `active layer` 0, 1, 2 | the checkbox whose label starts with `bounded` exists on 1 only |
| | tick it, save, reopen; `add layer above` twice; untick, save | `layers[1].bounded` true and still ticked; no other layer has it; then the key is gone |
| kinds | sphere, frustum, capsule: change every number field of the panel by a valid step | each lands under the key it is named after; kept; a capsule has no `yaw_deg` key |
| | frustum `bottom_radius_mm` 0, Check | status contains `bottom_radius_mm must be > 0` |
| `ubdev_carve_slope` | box: `top inset -x` 500 | `top_inset_mm` is `[500, 0, 0, 0]`; kept |
| | box: `cuts (host-local mm)`, change one cut's height; then text without `half_mm` | kept, bake exit 0; `.field-error` reads `cut 0: needs center_mm and half_mm, 3 numbers each` and the model is unchanged |
| | frustum: `carve_inset_mm` 300; `carve_terrain` off | fields shown while on; `carve_terrain` and `carve_inset_mm` saved; then all carve keys are gone |
| `ubdev_pipe_park` | sloped arc, bowl straight, first bend | their panels show the record's `slope`, `bowl_ends` and `bend_radius_mm` / `bend_deg`; an arc has no carve field |
| | bend: `bend_deg` 80, save, bake | kept, bake exit 0 |
| | bowl straight: `sweep_deg` 200, `sweep_start_deg` -100, Check | status contains `bowl_ends needs a sweep of at most 180 degrees` |
| `ubdev_tilt_park` | ramp (structure 0) selected | `pitch_deg` field 10; the only handle is `rotate`; Shift+Right gives `cannot resize this shape with keys` |
| | `pitch_deg` 15, save, bake; `pitch_deg` 95, save, bake; `pitch_deg` 0 | kept, exit 0; exit 1 and stderr contains `structure.pitch_deg must be in [-90, 90]`; corner and edge handles back, a corner drag and Shift+Right resize it |
| `ubd_drop` | move a sphere by one cell, save, Ctrl+Z, save | only that `center_mm` changed, `play_bounds` (a circle) did not; then no change |
| `ubd_tutorial` | the first course zone with a z span that `select` reaches: panel, Right, save, bake | `kind` select offers capture and course and shows course; `min` and `max` equal the record; only its place changed; exit 0 |
| `ubd_rabbit_hole` | map panel `skybox stars` | shows 0; at 1 the saved skybox has no `stars` key; at 0 it is `false` |
| new map | New, prompts accepted as offered; save | one layer of 64x64; no `kind_mask` key |

"kinds" is `ubdev_testbed` with three structures the script adds to a copy of its manifest: a sphere, a frustum and a capsule (tilt 30), each at z 10 m, no larger than 2 m in radius, at (-30, 30), (-18, 30) and (-30, 12) m, where nothing else stands.

**`features`** (`ubdev_rock_garden`, `file://`; features by index: 0 to 3 rocks as capsules, 4 to 8 trilithons, 9 altar, 10 cliff, 11 crystal):

| Action | Expectation |
|---|---|
| click (31 m, 25 m), inside the cliff's bounding box, 9 m off its band | panel heads `map` |
| click (34 m, -15 m), on the band | `feature 10`; its `look` select is disabled |
| Right; Ctrl+Up; Ctrl+Z twice | every point +1 cell in x; both `z_mm` +1 cell; back |
| drag point 1; double-click the middle of the first segment; press the new point, Delete | only that point moved; 5 points, the new one at index 1; 4 points |
| press a point, Delete three times | 3, 2, then status `cliff needs 2 points` with 2 points left; Ctrl+Z restores 4 |
| select trilithon 4, drag it | panel says `3 blocks; edit them in the manifest`; all three blocks moved by the same amount |
| rock 2: `tilt_deg` 60 | its `featureAabb` gets wider in x and y; kept |
| `tilt_deg` 95, Check; back to 60, Check | status contains `features[2]: tilt_deg must be in [0, 90]`; then it does not |
| rock 0's `look` select | offers rock and crystal only |
| K click; Y click | a `rock` with tilt 0; a `crystal` with a tilt above 0 toward 0 degrees; both `ground_relative` |
| C, one click, Enter; second click, Enter | status `cliff needs 2 points`; one more cliff with 2 points |
| place the observer, click a rock's box in the x cut | that rock is selected |
| Ctrl+C with the Select tool active | the tool stays Select |
| save, reopen, bake | all features equal those before the save; exit 0 |

Place new pieces at (-10, -30) and (-20, 25) m and the cliff from (5, 20) to (15, 25) m, clear of everything on the map.

**`panel`** (the real panel through `./run_map_editor`): port `check.py`: the list, open, edit, save, bake, a failed bake, a gone source, a `.unbmap` opened in the panel, only `/editor/api/` asked, no zip used, and Save from disk giving the same layer files. Compare layer images through the page's `Editor.png.decodeGray` (samples and bit depth), not with Pillow. Setup and additions:

- A temporary folder first on `PATH` holds an executable `xdg-open` that exits 0. `UNBOUND_CONFIG_DIR` is a temporary folder with `active.cfg` (`player = tester`) and `tester.player.cfg` (`player_name = player`, `player_color = #FFFFFF`, `effect_color = #00FFFF`, `player_uid = 687007b3f55507ee`, `tutorial_completed = true`), so the first-start wizard stays closed. `stdbuf -oL` in front of `run_map_editor` makes the address line appear.
- The map it writes is `maps/zz_editor_check_source`, a copy of `ubdev_testbed` with the manifest and its `name` renamed. Remove a left-over one at the start and this one in a `finally`. `.gitignore` gets `/maps/zz_editor_check_source/`. No other file below `maps/` may change: a check compares `git status --porcelain maps` before the group and after the clean-up.
- `/editor/editor.js` as served equals the file in the tree; when not, that check fails with `rebuild //src/unbound/app:main`.
- The tab: `#nav-editor` is the last button in `#sections`, with title and aria-label `map editor`. At 1280x720 and at 1920x1080 the document is not wider or higher than the window, `#editor-frame` spans the window's width, starts at or below the bottom of `#sections` and ends inside the window. B pressed right after the page loads, without a click, activates the Box tool. After a click on `#nav-settings` and one on `#nav-editor` the drawn box and the plan's pan and zoom are as before.
- The bake uses `bazel` from `PATH`, so a wrapper placed there can limit it. The panel is terminated in a `finally`.

### When a check fails while you write it

The editor's own Doxygen and `maps/tools/README.md` decide. If this plan's expectation contradicts them, follow them and say so in the report. If the editor contradicts them, fix it when the fix stays inside one function, in a commit of its own; otherwise leave that single check out and report the defect with its locus, so that the orchestrator files it. Never weaken a check to make it pass.

### API sketch (`session.py`)

```python
class Results:
    """Counts and prints the checks of a run."""
    def check(self, name, ok, detail=""):
        """Prints one line for check `name` of the current group and counts it; `detail` is shown
        only when `ok` is false. Returns `ok`."""

class EditorPage:
    """Drives one loaded editor page or frame through its own controls, with mouse and keyboard."""
    def model(self):            """The live model as plain data (no heightmap samples)."""
    def status(self):           """The status line's text."""
    def heading(self):          """The property panel's heading, e.g. "map" or "structure 3"."""
    def tool(self, name):       """Clicks the palette button data-tool=`name`."""
    def px(self, x_mm, y_mm):   """The page pixel of a plan point under the current view."""
    def cut_px(self, axis, along_mm, z_mm):  """The page pixel of a point in the cut `axis`."""
    def look_at(self, x_mm, y_mm, width_mm):
        """Pans and zooms the plan until the point is centred and about `width_mm` is in sight."""
    def select(self, kind, index):
        """Selects that object by clicking it, in the plan or else in the x cut. Raises
        RuntimeError when no click reaches it. May move the view and the observer."""
    def drag(self, start_px, end_px, button="left"):  """Press, move in steps, release."""
    def field(self, label):     """The value of the panel field `label`; None when there is none."""
    def set_field(self, label, value):
        """Commits `value` in the panel field `label` as a user would. Raises when it is absent."""
    def save(self):             """Saves from disk mode. Returns (manifest dict, bundle path)."""
    def open(self, bundle):     """Opens a .unbmap and waits until it is drawn."""

def pack(source_dir, out):      """Packs a map source folder with map_pack.py."""
def bake(bundle):               """Runs map_compile on a bundle. Returns (exit code, stderr)."""
def changed_keys(before, after):
    """The sorted paths at which two manifests differ, e.g. ["structures[0].half_mm"]. An added or
    removed list entry is named by its index."""
```

### Blast radius

`maps/tools:editor_files` (`editor.js`) has 19 dependents (`bazel query 'rdeps(//..., //maps/tools:editor_files)'`); this plan only deletes one comment line there, plus defect fixes. No C++, no BUILD file, no header. About 10 files, one module, roughly 80 to 120 coder turns.

### Derived data

None: no map source, baked map, snapshot, wire format or kernel input changes.

## Acceptance criteria

1. `python3 maps/tools/editor_check/check.py`, outside the command sandbox after `bazel build //src/unbound/app:main //src/unbound/world:map_compile`, exits 0 with a last line `editor_check: <n> checks, 0 failed`; the commit message of step 6 quotes the four group lines and that last line.
2. Every row of the tables above and every case of the two source scripts is a named check, or the report names it with the reason from "When a check fails".
3. The check bites. For each of these one-line breakages, made and reverted by hand, the group named fails and passes again after the revert; the same commit message names the failing check per breakage:
   - `editor.js` `renderZSpanFields`: `span[i] = v` to `span[0] = v` (`editing`);
   - `viewsync.js` `cutAlong`: the y branch divides by `view.width` (`views`);
   - `editor.js` `deleteSelectionOrVertex`: `record.points_mm.length <= 2` to `< 2` (`features`).
4. `--only views` starts no panel and needs no `bazel-bin`; an unknown group, or a missing browser path, exits 2 without a traceback.
5. After a run, passed or interrupted by Ctrl+C, `git status --porcelain` shows nothing new, and no panel process is left.
6. `docs/issues/low-26-09-13-12-map-editor-js-unverified.md` and the `ISSUE 26-09-13-12` line in `editor.js` are gone; `scripts/check_docs_refs.py --check` passes.
7. No file of the script names a plan, a date or an agent; no BUILD file mentions it.

## Test contract

The script is the test, and it needs a browser, so it has no Bazel test and the tester writes nothing for this plan. The existing `//maps/tools:editor_*_test` stay green. The reviewer checks the tables against the code: each check asserts the model, a saved file, the status text or an exit code, never only that a click raised nothing.
Not to be checked: tuning values (brush falloff, zoom factor, sizes of a freshly placed piece), exact colours, private editor state.

## Playtest steps

None new. For the orchestrator at merge:

- Delete, covered by the script: P-MAP-06, P-MAP-07, P-MAP-08, P-MAP-09, P-MAP-11, P-MAP-14, P-MAP-16, P-MAP-19, P-MAP-41, P-MAP-42 (it describes a checkbox; the panel has a number field), P-MAP-48, P-MAP-50, P-MAP-74, P-MAP-91. P-MAP-09's look at linked spawn zones in the game is in P-MOD-03. P-WIN-04 goes too: Edge runs the same engine as Chromium, and P-MAP-142 has the editor on Windows.
- Keep: P-MAP-134 and P-MAP-140 (Firefox) and P-MAP-135 (a real mouse and touchpad).
- Held step P-CFG-90: drop "and in Chromium"; the script covers it there.
- `docs/ORCHESTRATION.md`: the script is run after a merge that touches `maps/tools/editor/`, `serve/map_editor_api` or the editor tab of the configure page, outside the command sandbox. `docs/status/maps.md`: "the editor's DOM is not in the suite" gains the script's name.
- The developer may delete `docs/backlog/FIX-verify-map-editor-js.md`: everything in it is done.

## Sequencing

1. `session.py` and `check.py` with the `views` group ported and its two added rows. Commit.
2. The driver's `select`, fields, save, reopen, bake and `changed_keys`; the `features` group. Commit.
3. The `editing` group, map by map. Commit.
4. The `panel` group and the `.gitignore` line. Commit.
5. Close the issue: delete the file and the comment line in `editor.js`; the README section (what it checks, the command, the build it needs, exit codes, "Chromium only, outside a command sandbox, not in Bazel"), and a row in the README's tool table. Commit. Rebuild `//src/unbound/app:main`, since `editor.js` is embedded.
6. The breakages of criterion 3, a full run, and the last fixes. Commit with the message criteria 1 and 3 ask for (`--allow-empty` when nothing is left to change).

Defect fixes in the editor are commits of their own wherever they turn up. While iterating, run one group with `--only`.

## Out of scope / follow-ups

- The rest of PA-5c (loadouts, host tab, arm picker, route viewer, setup wizard) on the same `session.py` start-up code.
- A Firefox run once Playwright's own Firefox build is installed.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has a docstring with its failure case where one is real.
- [x] Every number has a source: map coordinates from the source manifests, the step sizes from `nudgeStepMm` and `resizeRecordBy`, the messages from `editor.js`, `model.js` and `map_compile_lib.cpp`.
- [x] "Current state" is cited from the branch code at 4971f4d2a; Playwright's `fill` on colour and range inputs from the installed 1.66.0 driver.
- [x] Browser premises carry probes `probes/map-editor-dom-1/` and `-2/` (BASE 43c622676, sanity passed). The two source scripts are the orchestrator's runs, not rerun for this plan.
- [ ] Not established: the `editing` and `features` rows were derived from the code and never run. "When a check fails while you write it" settles a wrong expectation.
- [x] Playtest steps: none new; the superseded ones are named.
- [x] No dependency edge, no header, no BUILD change.
- [x] Fits the size limit.
- [x] Open questions empty.
