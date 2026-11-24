# PLAN-unstructured-editor: rocks, cliffs and crystals in the browser map editor

Status: ready
Pair: normal
Backlog source: none (the unstructured-terrain draft given in the planning session; see PLAN-unstructured-authoring)
Concept sources: none (tooling; no `guidance/` row applies)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 7 of the unstructured-terrain series. It starts after part 4 (`PLAN-unstructured-authoring`: the manifest's capsule kind and `features`, the `rock_garden` map) is on `main`. It is independent of parts 5 and 6.

## Goal

A map author sees, places, moves and edits rocks, cliffs and crystals in `./run_map_editor`, and saving keeps every feature exactly as authored. After part 4, the editor carries `features` through a save as an opaque key it neither draws nor edits.

## Scope

- In (all under `maps/tools/editor/`, plus `maps/tools/README.md`):
  - **Model** (`model.js`):
    - `features` decoded into feature records and encoded back in the form the author used (capsule, cliff or blocks), defaults omitted as the bake's `serializeManifest` would;
    - the structure kind `"capsule"` in records;
    - `validate` rules for both.
  - **Geometry** (`geometry.js`): capsule and feature AABBs, a feature plan hit test, `moveRecordBy` for features, `resizeRecordBy` refusing features and capsules.
  - **Views** (`views.js`): features and capsule structures in the plan and section views, the cliff's vertex handles, an open-polyline draft.
  - **Editor** (`editor.js`):
    - selection kind `"feature"` through every per-kind path (select, move, nudge, delete, undo);
    - the feature panel and the capsule structure fields;
    - the Rock [K], Crystal [Y] and Cliff [C] tools; cliff vertex insert and delete.
  - **`index.html`:** the three tool buttons.
- Out (the coder must not touch these):
  - Editing a blocks-form feature's individual blocks. They move with the feature, and their fields stay as authored; to edit them, edit the manifest.
  - Mirror copies, which the editor never shows.
  - The meshes (parts 5 and 6). The editor draws the collision shapes.
  - A JS test harness (ISSUE 26-09-13-12, backlog `FIX-verify-map-editor-js.md`).
  - The bake (`map_compile_lib`): every rule is part 4's, and the editor only mirrors the messages.

## Current state

- **The editor:** `maps/tools/editor/*.js` are classic scripts with no build step, outside Bazel (`maps/tools/BUILD.bazel` comment). There is no JS harness, and `node` is not installed (ISSUE 26-09-13-12: items (a)–(c) list unverified editor code).
- **`model.js`:**
  - `TOP_LEVEL_KEYS` (`:21`) lists the decoded keys. Every other key goes to `model.extra` and is written back verbatim (`:435`, `:537`), which is how `features` survives a save today.
  - `structureRecordFromManifest` / `structureRecordToManifest` (`:241`, `:301`) handle box, wedge, arc, bend, frustum and sphere; another kind is decoded with only the common fields and loses its shape on save.
  - `validate(model)` (`:592`) returns finding strings per record (`where + ": " + reason`, the bake's wording).
- **`geometry.js`:**
  - `structureAabb(s, terrainZAt)` (`:231`) per kind; `hitTest(aabbs, x, y, tol)` (`:373`) picks the smallest-area AABB under the point.
  - `moveRecordBy(record, kind, dx, dy, dz)` (`:488`) moves a structure's `center_mm`, an objective's `position_mm`, else a plan shape.
  - `resizeRecordBy` (`:440`) returns `null` for "cannot resize".
- **`views.js`:**
  - `drawStructures` (`:206`) draws per kind; frustum and sphere as a circle.
  - `selectionHandles` (`:390`): polygons get one `vertex` handle per point; frustum and sphere get none.
  - `drawPolygonDraft` (`:481`) draws a closing segment from 3 points.
  - `drawSectionObjects` (`:650`) draws each selectable's AABB section.
- **`editor.js`:**
  - Per-kind dispatch in `currentRecord` (`:98`), `arrayNameForKind` (`:109`), `selectableObjects` (`:182`), the panel dispatch (`:1508`), `onPlanPointerDown`'s tool switch (`:739`) and `KEY_TOOL` (`:11`; used keys v r l s b w a 1–7 f o x; k, y and c are free).
  - `polygonStep`/`finishPolygon` (`:634`) build region and zone polygons. `onPlanDoubleClick` (`:676`) inserts a vertex into a closed polygon. `deleteSelectionOrVertex` (`:707`) removes a polygon vertex (refused below 3).
  - Generic move, nudge, section drag and undo go through `arrayNameForKind` and `moveRecordBy`.
- **Part 4's grammar** (`src/unbound/world/map_compile_lib.hpp` `parseManifest`):
  - **Capsule structure:** `radius_mm` > 0, `half_length_mm` ≥ 0 (default 0), `tilt_deg` in [0, 90] (default 0), `tilt_toward_deg` (default 0), never `yaw_deg`.
  - **Feature:** `look` rock, cliff or crystal; `seed` (absent = index); `mirror` (default true); three colour keys.
  - **Feature forms:**
    - `blocks`, any look;
    - the capsule keys `center_mm, radius_mm, half_length_mm, tilt_deg, tilt_toward_deg, ground_relative`, rock or crystal;
    - the cliff keys `points_mm` (2–64, no consecutive duplicate), `half_width_mm` > 0, `z_mm` [bottom < top], cliff only.
  - Failures read `manifest.features[<i>]: <reason>`.
- **Capsule geometry** (part 1): axis `a = (cos t·sin p, sin t·sin p, cos p)` with p = tilt and t = tilt toward. The solid lies within `radius` of `centre ± half_length·a`.
- **Playtest IDs:** `P-MAP-86` is the last on file. Parts 4 and 6 take 87–90.

## Design

JS and README only. There are no Bazel files, so no blast radius in the build graph. All code follows the editor's style: IIFE modules, `var`, pure helpers with a Doxygen-style comment, immutable record updates through `commitChange`.

### Records (`model.js`)

**Capsule structure record:** `{kind: "capsule", center_mm, radius_mm, half_length_mm, tilt_deg, tilt_toward_deg, ground_relative, mirror, colours}`.
- `yaw_deg` is not used.
- `ToManifest` writes `radius_mm` and `half_length_mm` always, `tilt_deg` and `tilt_toward_deg` only when non-zero, never `yaw_deg`.
- No carve keys (`canCarve` stays false for capsules).

**Feature record**, built by `featureRecordFromManifest(f)` and inverted by `featureRecordToManifest(r)`:

```js
{
  look: "rock" | "cliff" | "crystal",
  seed: number | null,              // null: the manifest had none (the bake's default is the index)
  mirror: boolean,                  // default true
  fill_color, grid_color, outline_color: [r, g, b, a] | null,
  form: "capsule" | "cliff" | "blocks",
  // form "capsule":
  center_mm: [x, y, z], radius_mm, half_length_mm, tilt_deg, tilt_toward_deg, ground_relative,
  // form "cliff":
  points_mm: [[x, y], ...], half_width_mm, z_mm: [bottom, top],
  // form "blocks":
  blocks: [structure record, ...],  // structureRecordFromManifest of each
}
```

- **Form:** `"blocks"` when the manifest has `blocks`; else `"cliff"` for look cliff; else `"capsule"`.
- **`ToManifest`** writes:
  - `look`; `seed` only when not null; `mirror: false` only when false; each colour only when set;
  - then the form's keys: capsule defaults omitted as for a capsule structure, `ground_relative` only when true; cliff `points_mm`, `half_width_mm`, `z_mm` always; `blocks` through `structureRecordToManifest`.
- **Round trip:** decoding then encoding a feature written by `serializeManifest`, or by the `rock_garden` generator, gives back the same object, key order aside.
- **Wiring:** `TOP_LEVEL_KEYS` gains `"features"`, so it leaves `extra`. The model gains `features: (manifest.features || []).map(featureRecordFromManifest)`, and `toManifest` writes `features` when non-empty.
- **`validate`**, per feature i (`where` = `"features[" + i + "]"`), with the bake's reasons:
  1. `look must be rock, cliff or crystal`;
  2. `seed must be an integer in [0, 4294967295]`;
  3. by form:
     - capsule: `radius_mm must be > 0`, `half_length_mm must be >= 0`, `tilt_deg must be in [0, 90]`;
     - cliff: `cliff needs 2 to 64 points`, `half_width_mm must be > 0`, `z_mm must be [bottom, top] with bottom < top`, `cliff points <k> and <k+1> coincide`;
     - blocks: `blocks must be a non-empty array`, then each block through the structure rules with `where` = `"features[i].blocks[j]"`.

  A capsule structure gets the three capsule rules.

### Geometry (`geometry.js`)

- **`capsuleAabb(center, radius, halfLength, tiltDeg, towardDeg)`:** `center ± (h·|a.x| + r, h·|a.y| + r, h·|a.z| + r)`. The exact box of the capsule, and part 1's `structureBounds` up to its 1 mm slack.
- **`structureAabb`** gains the capsule case: centre z plus terrain when `ground_relative`, as the other kinds do.
- **`featureAabb(record, terrainZAt)`:**
  - capsule form: `capsuleAabb`, with the same `ground_relative` rule;
  - cliff: x and y from the points' least and greatest ± `half_width_mm`, z from `z_mm`;
  - blocks: the union of `structureAabb` over the blocks.
- **`featurePlanHit(record, x, y, toleranceMm)`:**
  - cliff: the distance from (x, y) to the polyline ≤ `half_width_mm + tolerance`;
  - capsule: the distance to the plan projection of the axis segment ≤ `radius + tolerance`;
  - blocks: inside some block's AABB grown by the tolerance.
- **`moveRecordBy`, kind `"feature"`:**
  - capsule: `center_mm` += (dx, dy, dz);
  - cliff: every point += (dx, dy), `z_mm` += dz;
  - blocks: every block's `center_mm` += (dx, dy, dz).
- **`resizeRecordBy`** returns `null` (the "cannot resize" path) for a feature and for a capsule structure.

### Views (`views.js`)

- **Colours:** the record's `fill_color` when set, else by look: rock (0.50, 0.48, 0.45), cliff (0.45, 0.36, 0.28), crystal (0.35, 0.85, 1.0). These are `rock_garden`'s fills, as `LOOK_COLORS` in `views.js`. Stroke and fill at the alpha the structures use.
- **Plan view, in `drawFeatures`** (called right after `drawStructures`):
  - **Capsule** (feature form, and the capsule structure in `drawStructures`): the plan outline of the axis segment's projection grown by the radius. That is two circles of the radius at the projected ends, and the two lines tangent to both, offset ±radius from the projected axis; a single circle when the projection is shorter than 1 mm.
  - **Cliff:** for each point, a circle of `half_width_mm`; for each segment, the two lines offset ±`half_width_mm` from it; and the centre polyline dashed.
  - **Blocks:** each block drawn by the per-structure drawing in `drawStructures`, factored into `drawStructureRecord(ctx, view, s, color)` so both call it.
- **Section views:** features are selectables with their `featureAabb`, drawn like structures. A selected feature or capsule structure gets no edge handles.
- **`selectionHandles`:**
  - a cliff feature: one `vertex` handle per point, as a polygon;
  - every other feature and the capsule structure: none.
- **`drawPolygonDraft`:** when `draft.kind === "cliff"`, no closing segment.

### Editor (`editor.js`, `index.html`)

**Kind `"feature"`** in:
- `currentRecord`, `arrayNameForKind` (`feature: "features"`);
- `selectableObjects`, after the structures, with `featureAabb`;
- the panel dispatch (`renderFeaturePanel`).

Every generic path (drag move, nudges, section drag, delete, undo and redo) then works through those.

**Plan selection:** `handleSelectPointerDown` drops feature selectables whose `featurePlanHit` is false at the pointer before calling `hitTest`. So a click on open ground inside a long cliff's box selects nothing, or what lies there.

**Cliff vertices:**
- The existing `vertex` handle drag edits `points_mm`.
- `onPlanDoubleClick` inserts a point on the nearest segment for a cliff too, with the open polyline's n−1 segments and no closing one.
- `deleteSelectionOrVertex` removes a cliff point while more than 2 remain.

**Tools** (`KEY_TOOL`: `k` rock, `y` crystal, `c` cliff; `index.html` buttons "Rock [K]", "Crystal [Y]", "Cliff [C]" after "Arc [A]"):
- **Rock**, a click places:

  ```js
  {look: "rock", form: "capsule", center_mm: [x, y, 2000], ground_relative: true, radius_mm: 1500,
   half_length_mm: 1000, tilt_deg: 0, tilt_toward_deg: 0, seed: null, mirror: true}
  ```

  That is `rock_garden`'s upright rock, sunk 500 mm. Colours are null.
- **Crystal**, a click places:

  ```js
  {look: "crystal", form: "capsule", center_mm: [x, y, 1500], ground_relative: true, radius_mm: 400,
   half_length_mm: 1500, tilt_deg: 30, tilt_toward_deg: 0, fill_color: [0.35, 0.85, 1.0, 1.0],
   seed: null, mirror: true}
  ```

- **Cliff:** `polygonStep("cliff", world)` clicks points. Enter with at least 2 points places:

  ```js
  {look: "cliff", form: "cliff", points_mm: <the points>, half_width_mm: 2500,
   z_mm: [lowest layer-0 height at the points - 1000, highest + 10000], seed: null, mirror: true}
  ```

  With fewer points the draft stays and the status reads "cliff needs 2 points". Esc and Ctrl+Z behave as for polygons.

**Feature panel** (`renderFeaturePanel`, the existing field helpers):
- `look`: a select. The capsule form offers rock and crystal; the cliff form shows cliff, disabled; the blocks form offers all three.
- `seed`: a number field; empty = the default, shown as placeholder "index". A non-integer shows the validate finding on Check.
- `mirror`: a checkbox.
- The three colours (`addColorField`, defaulting to the look colour for display only; null stays null until set).
- By form:
  - capsule: centre x, y, z, `radius_mm`, `half_length_mm`, `tilt_deg`, `tilt_toward_deg`, `ground_relative`;
  - cliff: `half_width_mm`, z bottom, z top, and vertex i x/y fields as polygons have;
  - blocks: a line "<n> blocks; edit them in the manifest".

**Capsule structure panel:** `renderStructurePanel` shows `radius_mm`, `half_length_mm`, `tilt_deg`, `tilt_toward_deg` instead of `yaw_deg` for a capsule. There is no tool for a structured capsule.

### README

The "Browser editor" section gains a bullet **Features**:
- the tools and keys;
- what is drawn: collision shapes, not part 6's meshes;
- the panel fields by form;
- a blocks-form feature moves as a whole and its blocks are edited in the manifest;
- cliff points work like polygon vertices (drag, double-click to insert, Delete to remove down to 2 points);
- the seed placeholder.

The list of edited things gains "features (rock, cliff, crystal)".

### Blast radius

None in Bazel: the editor is outside the build graph. Files: `model.js`, `geometry.js`, `views.js`, `editor.js`, `index.html`, `maps/tools/README.md`. That is 6 files in 1 module. Expected size: about 80 to 110 coder turns.

### Derived data

None.
- No map file changes.
- Saving `rock_garden` from the editor rewrites `rock_garden.json` in the editor's key order, and `rock_garden_gen_check_test` then fails until `gen_rock_garden.py` runs again. The playtest restores it.
- For the orchestrator: `docs/status/maps.md`'s editor line, and ISSUE 26-09-13-12 gains an item for this plan's unverified JS.

## Acceptance criteria

1. **Round trip:** opening `rock_garden` and saving with no edit gives a manifest whose `features` equal the original's as JSON values (key order aside), and the bake accepts it. Checked in P-MAP-91 with `python3 -c` comparing `json.load` of the two files' `features`.
2. **Drawing:** every feature and capsule structure draws in the plan view (shapes above) and as a box in the section views. Rocks, cliff and crystal take their look colours or fills.
3. **Selection:** a feature is selected by a click on it, not by a click on open ground inside a cliff's box.
4. **Editing:**
   - a feature moves by drag, arrows and Ctrl+arrows, and in the section views;
   - Shift+arrow reports "cannot resize this shape with keys";
   - Delete removes it, and undo restores it.
5. **Cliff points:** drag, double-click insertion on a segment (not between the last and first point), and Delete down to 2 points.
6. **Tools:** Rock, Crystal and Cliff place the records above. The cliff's Enter needs 2 points.
7. **Panel:** it edits every field listed. The look select follows the form rule.
8. **Validate:** Check reports each listed feature finding with the bake's wording.
9. **Code paths:**
   - `grep -n '"feature"' maps/tools/editor/editor.js` shows the kind in `currentRecord`, `arrayNameForKind`, `selectableObjects` and the panel dispatch;
   - `grep -n 'tilt_toward_deg' maps/tools/editor/*.js` shows hits only in `model.js` (round trip, validate), `geometry.js` (AABB, hit) and `editor.js` (panel).
10. **Docs gate:** `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

No automated test. The editor JS has no harness and `node` is not installed (ISSUE 26-09-13-12), so the tester writes none for this plan. Verification is P-MAP-91 plus the reviewer reading the code against "Design". For the reviewer, reference values computed from the formula:
- **Upright capsule** (r 1500, h 1000, tilt 0): AABB half extents (1500, 1500, 2500).
- **Lying capsule** (r 1000, h 2500, tilt 90, toward 30): half extents (3165.1, 2250, 1000), from `h·|cos 30°| + r = 3165.1`, `h·|sin 30°| + r = 2250` and `h·|cos 90°| + r = 1000`.
- **Cliff** with points (30000, −25000) and (38000, −5000), half width 2500: x [27500, 40500], y [−27500, −2500].

## Playtest steps

The orchestrator files this as P-MAP-91.
- First: `./run_map_editor`, open `rock_garden`, 1280x720 browser window.
- **Round trip:** Save with no edit. Then `python3 -c "import json,subprocess; a=json.load(open('maps/rock_garden_source/rock_garden.json')); b=json.loads(subprocess.check_output(['git','show','HEAD:maps/rock_garden_source/rock_garden.json'])); print(a['features']==b['features'])"` prints `True`. Bake succeeds.
- **Look:**
  - four capsule outlines in the west (one a big circle, the dome; one elongated about 30° off east; one leaning toward the south-west, its outline offset that way);
  - five trilithons of three rectangles and an altar;
  - the cliff as a band with round ends and corners and a dashed centre line;
  - the crystal in cyan on the cliff's west side.

  Place the observer: the section views show their boxes.
- **Select and move:**
  - Click open ground inside the cliff's bounding box: no selection.
  - Click the cliff band: it selects. Arrows move it, Ctrl+Up raises it. Undo.
  - Select a trilithon: drag moves all three blocks; the panel shows "3 blocks; edit them in the manifest".
- **Cliff points:**
  - Drag a point; double-click a segment to insert one; Delete it.
  - Delete points down to 2; the third Delete is refused.
  - Undo to the start.
- **Panel:**
  - Set the leaning rock's `tilt_deg` to 60: its outline lengthens toward the south-west.
  - Set it to 95 and press Check: "features[2]: tilt_deg must be in [0, 90]". Set it back.
  - The cliff's look select is disabled. A rock's look select offers rock and crystal only.
- **Tools:**
  - Rock [K]: click places an upright rock.
  - Crystal [Y]: click places a cyan crystal leaning east.
  - Cliff [C]: one click and Enter reads "cliff needs 2 points"; a second click and Enter places a cliff.
  - Save and bake: no error. In game (`/dev_test_map rock_garden` after `cp -f bazel-bin/maps/rock_garden.fpsmap maps/`) the new pieces stand where placed.
- **Restore:** `python3 maps/rock_garden_source/gen_rock_garden.py`; `git status maps/rock_garden_source` is clean.
- **Wrong:**
  - features missing or lost on save;
  - a click on empty ground selecting the cliff;
  - a cliff point removable below 2;
  - a capsule structure losing its radius on save.

## Sequencing

Each step leaves the editor loadable.

1. **`model.js`:** the capsule structure round trip, the feature records, `TOP_LEVEL_KEYS`, `toManifest`, `validate`. Saving now keeps features through the records, not `extra`; nothing draws them yet.
2. **`geometry.js`:** `capsuleAabb`, the capsule case in `structureAabb`, `featureAabb`, `featurePlanHit`, `moveRecordBy`, `resizeRecordBy`.
3. **`views.js`:** `drawStructureRecord` factored out, the capsule structure, `drawFeatures`, handles and the open draft.
4. **`editor.js` selection:** kind `"feature"` in the dispatch functions, the plan hit filter, cliff vertex insert and delete.
5. **`editor.js` panel and tools:** the feature panel, the capsule structure fields, the three tools and `KEY_TOOL`; `index.html` buttons.
6. **`maps/tools/README.md`.**

Disjoint from every other ready plan (no other plan touches `maps/tools/editor/`).

## Out of scope / follow-ups

- **Block editing:** editing a blocks-form feature's blocks individually: select a block within a feature, with its own structure panel.
- **Drawing the meshes:** showing part 6's meshes in the editor (it has no 3D view).
- **JS harness:** ISSUE 26-09-13-12 stays open; this plan adds to its list of unverified editor code.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
