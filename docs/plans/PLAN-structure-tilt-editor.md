# PLAN-structure-tilt-editor: pitch and roll in the browser map editor (structure tilt, part 3c)

Status: ready
Pair: low (recommended: 5 files, JS and README only, outside the Bazel graph; every change given verbatim)
Backlog source: the structure tilt series (PLAN-structure-tilt.md, part 3c). Developer decision: a tilted box or wedge is edited through its number fields only (no resize handles or key resize); move and rotate stay.
Concept sources: none (engine capability)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Part 3b gives the manifest `pitch_deg` and `roll_deg` on box and wedge. The browser editor drops both on save and draws a tilted shape as if it were upright. This plan makes the editor:
- keep the keys through open and save;
- edit them in the structure panel;
- draw a tilted box's or wedge's plan footprint and section box the way the bake computes them;
- switch off the drag and key resizing, which would stretch a tilted shape along the wrong axes.

## Scope

- In:
  - `model.js` round-trips `pitch_deg`/`roll_deg` on box and wedge records.
  - `editor.js`: two number fields; section-view resize handles off for a tilted record.
  - `geometry.js`: `structureTilted`, `structureAxes`, `structureLocalCorners`, `tiltedFootprint`; `structureAabb` tilt-aware; `resizeRecordBy` returns null for a tilted record.
  - `views.js`: tilted plan footprint drawn; plan and section resize handles off for a tilted record.
  - `maps/tools/README.md` "Browser editor".
- Out (do not add):
  - Range checks in the editor (the bake's messages show in the editor's bake output).
  - Hiding `carve_terrain` on a tilted record (the bake rejects the combination).
  - A drawn cross-section of the tilted solid (the section views keep drawing bounding boxes, as for every kind).
  - Pitch and roll handles; a JS test harness (backlog `FIX-verify-map-editor-js.md`).

## Current state

The editor is `maps/tools/editor/*.js`, classic scripts with no build step and outside Bazel (`maps/tools/BUILD.bazel` comment). No JS harness exists, and `node` is not installed in the sandbox (ISSUE 26-09-13-12).

- **`model.js`:**
  - `structureRecordFromManifest(s)` (about line 230) copies only the keys it knows: kind, center_mm, yaw_deg, ground_relative, mirror, then per kind (box/wedge `half_mm`; box also `top_inset_mm` and `cuts`).
  - `structureRecordToManifest(s)` (about line 296) writes `yaw_deg` when non-zero and, for box/wedge, `half_mm`, then the box's insets and cuts.
  - So a `pitch_deg` is lost on open and never written.
- **`editor.js`:**
  - `renderStructurePanel(record)` (about line 1078) adds `center x/y/z`, then `addNumberField("yaw_deg", ...)`, then `ground_relative`. Fields commit through `updateSelectedRecord`, which goes through `commitChange`.
  - `sectionHandleAt` (about line 363) gives a box/wedge structure `topEdge`/`bottomEdge` (`hasTopBottom`) and `leftEdge`/`rightEdge` (`hasLeftRight`) handles from its AABB; `applySectionDrag` turns them into `half_mm` changes.
  - Plan handles go to `applyHandleDrag` (corner and edge roles scale `half_mm` in the yaw frame; `rotate` sets `yaw_deg`).
  - `nudgeResize` uses `Editor.geometry.resizeRecordBy` and shows "cannot resize this shape with keys" on null.
- **`geometry.js`:**
  - `rotateLocal(x, y, yawDeg)`.
  - `structureAabb(s, terrainZAt)`: box/wedge footprint from the yaw-rotated half extents (box: `boxLocalExtent`), z = centre ± `half_mm[2]`.
  - `resizeRecordBy(record, axis, deltaMm)`.
  - Exports go through `window.Editor.geometry = {...}` at the end.
- **`views.js`:**
  - `drawStructures` translates to the centre, rotates by `-yaw`, and draws a box/wedge as `strokeRect(-hx, -hy, ...)` plus the top-inset rectangle, the cuts and the wedge arrow.
  - `selectionHandles` gives a box/wedge 4 corner, 4 edge and 1 rotate handle. Its last structure branch gives any other structure a rotate handle at `center + (length_mm || 4000) / 2 + 2000` north.
  - `drawSectionSelectionHandles` mirrors `sectionHandleAt`'s `hasTopBottom`/`hasLeftRight`.
  - `drawSectionObjects` draws every structure's `structureAabb` in both section views.
- **Bake errors.** `./run_map_editor` bakes through `bazel build //maps:<name>_fpsmap_gen` and shows the output's tail, so the 3b bake messages reach the author.
- **Reference rules** (part 1):
  - `structureAxes` (`src/unbound/world/structure_frame.hpp`): R = Rz(yaw) Ry(pitch) Rx(roll), x = (cy cp, sy cp, -sp), y = (cy sp sr - sy cr, sy sp sr + cy cr, cp sr), z = (cy sp cr + sy sr, sy sp cr - cy sr, cp cr).
  - `structureCorners`: box bottom (-hx,-hy), (hx,-hy), (hx,hy), (-hx,hy) at -hz, top inset at +hz; wedge bottom four, then (hx,-hy,hz), (hx,hy,hz).
  - `structureFootprint`'s tilted rule (`structure_footprint.hpp`): the corners to world, their least and greatest x and y in the yaw frame, that rectangle turned by yaw, corners local (+x,+y), (-x,+y), (-x,-y), (+x,-y).
  - `structureBounds` z: the corners' least and greatest world z (plus 1 mm slack, which the editor leaves out).

## Design

All new geometry sits in `geometry.js` as pure functions; `views.js` and `editor.js` call it through `Editor.geometry`, so the plan view, the section views and the handles agree on one `structureTilted`. A record is tilted exactly when the bake would take the tilted path: a box or wedge with `pitch_deg` or `roll_deg` non-zero (`!!` makes `undefined`, 0 and -0 false).

Reference values (probe `generated/probe/tilt-park-1/`, BASE 7ec909d4, tilt_park's tumbler: box, centre (-15000, -20000, 6000), half (2500, 2000, 1500), insets [500, 1500, 0, 1000], yaw 30, pitch -25, roll 40): `structureBounds` gave x -18474.7..-10897.6, y -23447.8..-16189.8, z 2735.9..8047.6 with 1 mm slack. So the editor's `structureAabb` for that record (ground_relative false) is x -18473.7..-10898.6, y -23446.8..-16190.8, z 2736.9..8046.6 (±0.1).

### Code

**`geometry.js`**, insert after `bendLocalExtent` (before the `structureAabb` doc comment):

```js
  /** \brief Whether a structure record takes the tilted path: a box or wedge whose pitch_deg or
   *   roll_deg is non-zero (world/structure_frame.hpp's structureTilted). Pure. */
  function structureTilted(s) {
    return (s.kind === "box" || s.kind === "wedge") && (!!s.pitch_deg || !!s.roll_deg);
  }

  /** \brief A record's local x, y and z axes as world unit vectors [x, y, z]: the columns of
   *   Rz(yaw_deg) * Ry(pitch_deg) * Rx(roll_deg) (structureAxes' formula; missing angles 0).
   *   Pure. */
  function structureAxes(s) {
    var d = Math.PI / 180;
    var cy = Math.cos((s.yaw_deg || 0) * d);
    var sy = Math.sin((s.yaw_deg || 0) * d);
    var cp = Math.cos((s.pitch_deg || 0) * d);
    var sp = Math.sin((s.pitch_deg || 0) * d);
    var cr = Math.cos((s.roll_deg || 0) * d);
    var sr = Math.sin((s.roll_deg || 0) * d);
    return {
      x: [cy * cp, sy * cp, -sp],
      y: [cy * sp * sr - sy * cr, sy * sp * sr + cy * cr, cp * sr],
      z: [cy * sp * cr + sy * sr, sy * sp * cr - cy * sr, cp * cr],
    };
  }

  /** \brief A box or wedge record's corners [x, y, z] in its local frame, structureCorners'
   *   order: the bottom face at z = -hz (-hx,-hy), (hx,-hy), (hx,hy), (-hx,hy); then a box's top
   *   face at +hz inset by top_inset_mm [neg_x, pos_x, neg_y, pos_y] (missing = zeros), or a
   *   wedge's (hx,-hy,hz), (hx,hy,hz). Pure. */
  function structureLocalCorners(s) {
    var hx = s.half_mm[0];
    var hy = s.half_mm[1];
    var hz = s.half_mm[2];
    var out = [[-hx, -hy, -hz], [hx, -hy, -hz], [hx, hy, -hz], [-hx, hy, -hz]];
    if (s.kind === "wedge") {
      out.push([hx, -hy, hz], [hx, hy, hz]);
      return out;
    }
    var inset = s.top_inset_mm || [0, 0, 0, 0];
    out.push([-hx + inset[0], -hy + inset[2], hz], [hx - inset[1], -hy + inset[2], hz],
      [hx - inset[1], hy - inset[3], hz], [-hx + inset[0], hy - inset[3], hz]);
    return out;
  }

  /** \brief The plan footprint of a box or wedge record placed at world (cx, cy, cz), by
   *   structureFootprint's tilted rule: its corners (structureLocalCorners turned by
   *   structureAxes) taken to world, their least and greatest x and y in the yaw frame, that
   *   rectangle turned by yaw_deg about the centre. Returns {corners, minZ, maxZ}: corners are
   *   [x, y] world mm at local (+x,+y), (-x,+y), (-x,-y), (+x,-y); minZ and maxZ the corners'
   *   least and greatest world z. Pure. */
  function tiltedFootprint(s, cx, cy, cz) {
    var a = structureAxes(s);
    var yawRad = ((s.yaw_deg || 0) * Math.PI) / 180;
    var c = Math.cos(yawRad);
    var n = Math.sin(yawRad);
    var ext = { minX: Infinity, maxX: -Infinity, minY: Infinity, maxY: -Infinity };
    var minZ = Infinity;
    var maxZ = -Infinity;
    structureLocalCorners(s).forEach(function (l) {
      var wx = a.x[0] * l[0] + a.y[0] * l[1] + a.z[0] * l[2];
      var wy = a.x[1] * l[0] + a.y[1] * l[1] + a.z[1] * l[2];
      var wz = a.x[2] * l[0] + a.y[2] * l[1] + a.z[2] * l[2];
      var u = wx * c + wy * n;
      var v = -wx * n + wy * c;
      ext.minX = Math.min(ext.minX, u);
      ext.maxX = Math.max(ext.maxX, u);
      ext.minY = Math.min(ext.minY, v);
      ext.maxY = Math.max(ext.maxY, v);
      minZ = Math.min(minZ, cz + wz);
      maxZ = Math.max(maxZ, cz + wz);
    });
    var corners = [[ext.maxX, ext.maxY], [ext.minX, ext.maxY], [ext.minX, ext.minY], [ext.maxX, ext.minY]]
      .map(function (p) {
        var r = rotateLocal(p[0], p[1], s.yaw_deg || 0);
        return [cx + r[0], cy + r[1]];
      });
    return { corners: corners, minZ: minZ, maxZ: maxZ };
  }
```

**`geometry.js` `structureAabb`**:
- As its first statement inside `if (s.kind === "box" || s.kind === "wedge") {`:

```js
      if (structureTilted(s)) {
        var tilted = tiltedFootprint(s, cx, cy, cz);
        var xs = tilted.corners.map(function (p) { return p[0]; });
        var ys = tilted.corners.map(function (p) { return p[1]; });
        return {
          minX: Math.min.apply(null, xs), maxX: Math.max.apply(null, xs),
          minY: Math.min.apply(null, ys), maxY: Math.max.apply(null, ys),
          minZ: tilted.minZ, maxZ: tilted.maxZ,
        };
      }
```

- Its doc comment: after "z = center_z +- half_mm[2]." insert " A tilted box or wedge (structureTilted): the bounds of tiltedFootprint's corners, z from its minZ to maxZ."

**`geometry.js` `resizeRecordBy`**: first statement after `function floor1...`: `if (structureTilted(record)) return null;`. Doc comment: append " A tilted box or wedge (structureTilted) returns null on every axis (it resizes through its fields only)."

**`geometry.js` exports**: add `structureTilted: structureTilted,`, `structureAxes: structureAxes,`, `structureLocalCorners: structureLocalCorners,`, `tiltedFootprint: tiltedFootprint,` after `structureAabb: structureAabb,`.

**`model.js` `structureRecordFromManifest`**, in the `if (s.kind === "box" || s.kind === "wedge") {` branch, after `out.half_mm = s.half_mm.slice();`:

```js
      out.pitch_deg = s.pitch_deg || 0;
      out.roll_deg = s.roll_deg || 0;
```

Doc comment: after "A box record always carries ..." sentence group, insert "A box or wedge record carries `pitch_deg` and `roll_deg` (default 0)."

**`model.js` `structureRecordToManifest`**, in its box/wedge branch, after `out.half_mm = s.half_mm.slice();`:

```js
      if (s.pitch_deg) out.pitch_deg = s.pitch_deg;
      if (s.roll_deg) out.roll_deg = s.roll_deg;
```

Doc comment: add "a box or wedge writes "pitch_deg" and "roll_deg" each only when non-zero;" after "exactly as serializeManifest's structureToJson;".

**`editor.js` `renderStructurePanel`**, right after the `addNumberField("yaw_deg", ...)` line:

```js
    if (record.kind === "box" || record.kind === "wedge") {
      addNumberField("pitch_deg", record.pitch_deg || 0, function (v) {
        updateSelectedRecord(function (r) { r.pitch_deg = v; return r; });
      });
      addNumberField("roll_deg", record.roll_deg || 0, function (v) {
        updateSelectedRecord(function (r) { r.roll_deg = v; return r; });
      });
    }
```

**`editor.js` `sectionHandleAt`** and **`views.js` `drawSectionSelectionHandles`**: in both, the structure part of `hasTopBottom` becomes `(record.kind === "box" || record.kind === "wedge") && !Editor.geometry.structureTilted(record)`, and the structure clause of `hasLeftRight` becomes `(kind === "structure" && (record.kind === "box" || record.kind === "wedge") && !Editor.geometry.structureTilted(record))`. Both doc comments say "box/wedge structures" in their handle lists; make each "untilted box/wedge structures".

**`views.js` `selectionHandles`**: the first branch's condition becomes `kind === "structure" && (record.kind === "box" || record.kind === "wedge") && !Editor.geometry.structureTilted(record)`. A tilted box or wedge then falls to the last structure branch (one rotate handle). Doc comment: "box/wedge structures get 4 corner handles" becomes "untilted box/wedge structures get 4 corner handles", and after "other structures get only a rotate handle" add "(a tilted box or wedge too)".

**`views.js` `drawStructures`**, first statements of the `forEach` callback, before `var center = ...`:

```js
      if (Editor.geometry.structureTilted(s)) {
        var quad = Editor.geometry.tiltedFootprint(s, s.center_mm[0], s.center_mm[1], 0).corners;
        ctx.save();
        ctx.strokeStyle = "rgb(200,200,220)";
        ctx.lineWidth = 2;
        ctx.beginPath();
        quad.forEach(function (p, i) {
          var q = worldToScreen(view, p[0], p[1]);
          if (i === 0) ctx.moveTo(q[0], q[1]);
          else ctx.lineTo(q[0], q[1]);
        });
        ctx.closePath();
        ctx.stroke();
        ctx.restore();
        return;
      }
```

**`maps/tools/README.md` "Browser editor"**:
- In the "Section views." bullet, after "A box / wedge's along-axis edges and a circle's radius are handles that keep the opposite edge fixed." add " A tilted box or wedge has none."
- After the "Structure colours." bullet, add a bullet:
  "- **Tilted structures.** A box or wedge panel has `pitch_deg` and `roll_deg` fields. A tilted one (either non-zero) draws in the plan view as the bake's footprint (the yaw-turned rectangle around its corners) and in the section views as the box around its corners. It has no resize handles and no key resize; move and rotate stay, and its sizes are edited in the panel. Out-of-range values show as the bake's error."
- Part 3b put a caveat in the `structures` bullet ("the browser editor does not keep `pitch_deg` and `roll_deg` yet and drops them on save;"). If the coder's base holds that clause, delete it. If it doesn't (3b not merged yet), leave the bullet alone; the orchestrator deletes the clause when it merges this plan after 3b.

### Blast radius

No Bazel target: the editor and the README are outside the build graph (`maps/tools/BUILD.bazel`). 5 files, one module (map tools), about 20 to 35 coder turns.

### Derived data

None. No map, `.fpsmap`, layout or hash changes. `.unbmap` bundles carry the manifest as written, so the keys round-trip through `map_pack.py` unchanged (it does not parse structures).

## Acceptance criteria

- Each change in "Code" is present at its named place, verbatim, and the diff touches only `geometry.js`, `model.js`, `editor.js`, `views.js` and `maps/tools/README.md`.
- `structureTilted` is the only tilt test in the editor JS: `grep -n "pitch_deg\|roll_deg" maps/tools/editor/*.js` shows hits only in `geometry.js` (`structureTilted`, `structureAxes`), `model.js` (the four round-trip lines) and `editor.js` (the two fields).
- Every handle and resize path that scales `half_mm` (`selectionHandles` corner/edge, `sectionHandleAt` and `drawSectionSelectionHandles` top/bottom/left/right, `resizeRecordBy`) is gated on `!structureTilted`; move and rotate are not.
- The README bullets as given.
- `python3 scripts/check_docs_refs.py --check` passes; `tools/run_tests.sh` is unaffected (no Bazel file changes).

## Test contract

No automated test: the editor JS has no harness and `node` is not installed (ISSUE 26-09-13-12; backlog `FIX-verify-map-editor-js.md`). The tester writes none for this plan. Verification is P-MAP-74, and the reviewer reads the code against "Code". The reference AABB above lets the reviewer check `tiltedFootprint` by hand.

## Playtest steps

- **P-MAP-74 Editor tilt round trip.** Setup: part 3b on `main`, `bazel build //src/unbound/world:map_compile`, `./run_map_editor`, open `tilt_park`.
  - Select the ramp (west, north). The panel shows `pitch_deg` 10 and `roll_deg` 0. It has only the rotate handle, and Shift+arrow reports "cannot resize this shape with keys".
  - Select the tumbler (south-west, floating). Its plan outline is a rectangle turned 30°, about 5.9 m by 5.0 m (its fields say 5 m by 4 m), reaching about 0.4 m farther out on its local +x side than on its -x side. Its y-section box spans z about 2.7 to 8.0 m.
  - Set the ramp's `pitch_deg` to 15, save, bake (no error), reopen: 15 is kept, and every other structure keeps its pitch and roll. The tumbler's mirror copy is not in the editor (it is baked).
  - Set `pitch_deg` 95, save, bake: the bake output names `structure.pitch_deg must be in [-90, 90]`.
  - Set the ramp's `pitch_deg` to 0: its corner and edge handles return and resize it as before.
  - Finish with `python3 maps/tilt_park_source/gen_tilt_park.py` (restores the checked-in files).
  - Wrong: a key lost on save; the upright rectangle drawn for a tilted shape; resize handles on a tilted shape.

## Sequencing

1. `geometry.js` (new functions, `structureAabb`, `resizeRecordBy`, exports).
2. `model.js` round trip.
3. `editor.js` fields and `sectionHandleAt`; `views.js` `drawStructures`, `selectionHandles`, `drawSectionSelectionHandles`.
4. `maps/tools/README.md`.

Each step leaves the editor loadable: step 1 only adds functions and a branch no record reaches before step 2 reads the keys. File-disjoint from part 3b except `maps/tools/README.md` (different bullets; the caveat rule above). Merge after 3b, so the playtest's bake accepts the keys.

## Out of scope / follow-ups

- Pitch and roll drag handles, and resizing a tilted shape along its own axes.
- Drawing the true tilted cross-section in the section views (`structureSlicePoints`' rule) instead of the bounding box.
- A JS harness covering `tiltedFootprint` against `structureFootprint` (backlog `FIX-verify-map-editor-js.md`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the sketch has a `\brief` (JS doc comments); no preconditions beyond a box or wedge record for `structureLocalCorners`/`tiltedFootprint`, which only tilted box/wedge records reach.
- [x] Every number has a source: the axes, corner and footprint rules from part 1's headers; the reference AABB from probe tilt-park-1 minus its 1 mm slack. The tumbler's yaw-frame extent (u -2569.9..3294.7, v -2496.3..2496.3) and AABB were recomputed with `tiltedFootprint`'s algorithm in awk, and the AABB matches the probe's bounds to 0.1 mm.
- [x] Every "Current state" claim is cited from the editor code read for this plan.
- [x] No geometric premise beyond porting part 1's documented rules; the reference values come from `generated/probe/tilt-park-1/` (BASE 7ec909d4).
- [x] Playtest ID P-MAP-74 is free (3b takes 71 to 73); no new issue IDs; no "with tests" in coder steps.
- [x] No Bazel or dependency change.
- [x] Blast radius: no targets; 5 files, one module.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
