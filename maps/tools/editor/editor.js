// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.app: the browser map editor's application shell
 * -- toolbar, tool palette, property
 * panel, undo stack, and Open/Save/New wired to Editor.model/brushes/
 * geometry/views. The only file that touches the DOM besides views.js
 * (canvas drawing only). Classic script: attaches Editor.app.
 */
(function () {
  "use strict";

  var KEY_TOOL = {
    v: "select", r: "raise", l: "lower", s: "smooth", b: "box", w: "wedge", a: "arc",
    k: "rock", y: "crystal", c: "cliff",
    1: "regionCircle", 2: "regionWall", 3: "regionPolygon",
    4: "zoneCircle", 5: "zoneRectangle", 6: "zonePolygon", 7: "captureZone",
    f: "objective", o: "bounds", x: "observer",
  };

  var HANDLE_TOLERANCE_PX = 8;
  var UNDO_LIMIT = 64;
  var BAKE_POLL_MS = 1000;
  var MAP_NAME_RE = /^[a-z0-9_]+$/;
  var OPEN_QUESTION = "The map has unsaved changes. Open another map and lose them?";
  var NEW_QUESTION = "The map has unsaved changes. Start a new map and lose them?";

  var dom = {};
  var state = {
    model: null,
    cleanModel: null,
    mapNumber: 0,
    mapOption: "",
    tool: "select",
    selection: null,
    undoStack: [],
    redoStack: [],
    view: { width: 800, height: 600, panXMm: 0, panYMm: 0, zoom: 8, cellMm: 1000 },
    sectionViews: {
      x: { width: 800, height: 200, panAlongMm: 0, zPanMm: 0, zoom: 8, zZoom: 0.05, cellMm: 1000 },
      y: { width: 800, height: 200, panAlongMm: 0, zPanMm: 0, zoom: 8, zZoom: 0.05, cellMm: 1000 },
    },
    zWindow: { manual: false, centerMm: 0, spanMm: 1 },
    pointerWorldMm: null,
    dragState: null,
    sectionDragState: null,
    panState: null,
    spaceHeld: false,
    wallDraft: null,
    polygonDraft: null,
    rectDraft: null,
    selectedVertexIndex: null,
    sectionZFitLayers: null,
    sectionZFitObserver: null,
    sectionZFitCache: null,
    brush: { radiusCells: 8, raiseLowerStrengthMm: 500, smoothStrength01: 0.5 },
    resizeMode: "resample",
    pendingResizeWidth: null,
    pendingResizeHeight: null,
    statusMessage: "",
  };

  function mkObj(key, value) {
    var out = {};
    out[key] = value;
    return out;
  }

  /** \brief Shows `message` on the toolbar's status line, which cuts a long one with an ellipsis,
   *   and as that line's tooltip in full. */
  function setStatus(message) {
    state.statusMessage = message;
    if (!dom.statusLine) return;
    dom.statusLine.textContent = message;
    dom.statusLine.title = message;
  }

  function pushUndo(beforeModel) {
    state.undoStack.push(beforeModel);
    if (state.undoStack.length > UNDO_LIMIT) state.undoStack.shift();
    state.redoStack = [];
  }

  /** \brief Applies `mutator(model) -> newModel` to the current model, pushing the pre-mutation
   *   model onto the undo stack (capped at 64) and clearing redo. The one path every editing
   *   action (field edit, placement, delete, resize) commits through. */
  function commitChange(mutator) {
    var before = state.model;
    state.model = mutator(state.model);
    pushUndo(before);
    render();
    refreshPanel();
  }

  function undo() {
    if (!state.undoStack.length) return;
    state.redoStack.push(state.model);
    state.model = state.undoStack.pop();
    state.selectedVertexIndex = null;
    render();
    refreshPanel();
  }

  function redo() {
    if (!state.redoStack.length) return;
    state.undoStack.push(state.model);
    state.model = state.redoStack.pop();
    state.selectedVertexIndex = null;
    render();
    refreshPanel();
  }

  function currentRecord() {
    if (!state.selection || !state.model) return null;
    var m = state.model;
    if (state.selection.kind === "structure") return m.structures[state.selection.index];
    if (state.selection.kind === "region") return m.regions[state.selection.index];
    if (state.selection.kind === "spawnZone") return m.spawnZones[state.selection.index];
    if (state.selection.kind === "zone") return m.zones[state.selection.index];
    if (state.selection.kind === "objective") return m.objectives[state.selection.index];
    if (state.selection.kind === "feature") return m.features[state.selection.index];
    return null;
  }

  function arrayNameForKind(kind) {
    return {
      structure: "structures", region: "regions", spawnZone: "spawnZones", zone: "zones",
      objective: "objectives", feature: "features",
    }[kind];
  }

  function updateSelectedRecord(mutator) {
    if (!state.selection) return;
    var kind = state.selection.kind;
    var index = state.selection.index;
    var arrayName = arrayNameForKind(kind);
    commitChange(function (model) {
      var array = model[arrayName].slice();
      array[index] = mutator(Object.assign({}, array[index]));
      return Object.assign({}, model, mkObj(arrayName, array));
    });
  }

  function deleteSelection() {
    if (!state.selection) return;
    var kind = state.selection.kind;
    var index = state.selection.index;
    var arrayName = arrayNameForKind(kind);
    commitChange(function (model) {
      var array = model[arrayName].slice();
      array.splice(index, 1);
      return Object.assign({}, model, mkObj(arrayName, array));
    });
    state.selection = null;
    state.selectedVertexIndex = null;
    refreshPanel();
  }

  function terrainZAt(x, y) {
    return Editor.model.heightMmAt(state.model.layers[0], state.model.cellSizeMm, x, y);
  }

  // --- pointer / canvas helpers -------------------------------------------------

  /** \brief `evt`'s position in `canvas`'s own backing-store pixel space -- the space
   *   `canvas.width`/`canvas.height` define and the space `Editor.views.worldToScreen`/
   *   `screenToWorld`/`sectionWorldToScreen` and `state.view.width`/`height` all operate in.
   *   resizeCanvases keeps the backing store equal to the canvas's client box (the box inside its
   *   borders), so the scale is 1 except between a layout change and the observer callback that
   *   follows it. Every screen-to-world call site in this file must go through this, not
   *   `getBoundingClientRect` directly, so drawing (which uses the backing-store space
   *   unconditionally) and picking never drift apart. */
  function canvasPointerPosition(canvas, evt) {
    var rect = canvas.getBoundingClientRect();
    var scaleX = canvas.width / canvas.clientWidth;
    var scaleY = canvas.height / canvas.clientHeight;
    return [
      (evt.clientX - rect.left - canvas.clientLeft) * scaleX,
      (evt.clientY - rect.top - canvas.clientTop) * scaleY,
    ];
  }

  /** \brief Sets each canvas's backing store to its client size in whole pixels (at least 1 by 1)
   *   and redraws. The plan view keeps its pan and zoom, so a bigger canvas shows more map. */
  function resizeCanvases() {
    [dom.planCanvas, dom.sectionXCanvas, dom.sectionYCanvas].forEach(function (canvas) {
      canvas.width = Math.max(1, Math.round(canvas.clientWidth));
      canvas.height = Math.max(1, Math.round(canvas.clientHeight));
    });
    render();
  }

  // --- selection / hit testing ------------------------------------------------

  /** \brief The AABB (world mm) of one record, dispatching on `kind` to the matching
   *   geometry.js function and wiring its terrain-height callback(s) against `model`'s layers. */
  function computeAabbForRecord(kind, record, model) {
    var terrainAt = function (x, y) { return Editor.model.heightMmAt(model.layers[0], model.cellSizeMm, x, y); };
    var terrainAtLayer = function (li, x, y) {
      return Editor.model.heightMmAt(model.layers[li] || model.layers[0], model.cellSizeMm, x, y);
    };
    if (kind === "structure") return Editor.geometry.structureAabb(record, terrainAt);
    if (kind === "region") return Editor.geometry.regionAabb(record, terrainAtLayer);
    if (kind === "spawnZone" || kind === "zone") return Editor.geometry.zoneAabb(record, terrainAt);
    if (kind === "objective") return Editor.geometry.objectiveAabb(record);
    if (kind === "feature") return Editor.geometry.featureAabb(record, terrainAt);
    return null;
  }

  function selectableObjects(model) {
    var out = [];
    model.regions.forEach(function (r, i) {
      out.push({ kind: "region", index: i, record: r, aabb: computeAabbForRecord("region", r, model) });
    });
    model.zones.forEach(function (z, i) {
      out.push({ kind: "zone", index: i, record: z, aabb: computeAabbForRecord("zone", z, model) });
    });
    model.spawnZones.forEach(function (z, i) {
      out.push({ kind: "spawnZone", index: i, record: z, aabb: computeAabbForRecord("spawnZone", z, model) });
    });
    model.structures.forEach(function (s, i) {
      out.push({ kind: "structure", index: i, record: s, aabb: computeAabbForRecord("structure", s, model) });
    });
    model.features.forEach(function (f, i) {
      out.push({ kind: "feature", index: i, record: f, aabb: computeAabbForRecord("feature", f, model) });
    });
    model.objectives.forEach(function (o, i) {
      out.push({ kind: "objective", index: i, record: o, aabb: computeAabbForRecord("objective", o, model) });
    });
    return out;
  }

  function millimetersPerScreenPixel() {
    return state.view.cellMm / state.view.zoom;
  }

  /** \brief The current selection's drag handles (world mm), delegating to
   *   Editor.views.selectionHandles so drawing and hit-testing never drift apart. */
  function handlesForSelection() {
    if (!state.selection || !state.model) return [];
    return Editor.views.selectionHandles(state.model, state.selection);
  }

  function hitSelectionHandle(sx, sy) {
    var handles = handlesForSelection();
    for (var i = handles.length - 1; i >= 0; i -= 1) {
      var screen = Editor.views.worldToScreen(state.view, handles[i].world[0], handles[i].world[1]);
      if (Math.hypot(screen[0] - sx, screen[1] - sy) <= HANDLE_TOLERANCE_PX) {
        return handles[i];
      }
    }
    return null;
  }

  function handleSelectPointerDown(world, sx, sy) {
    if (state.selection) {
      var handle = hitSelectionHandle(sx, sy);
      if (handle) {
        state.dragState = { mode: "handle", handle: handle, startWorld: world, beforeModel: state.model };
        state.selectedVertexIndex = handle.role === "vertex" ? handle.index : null;
        render();
        return;
      }
    }
    var toleranceMm = HANDLE_TOLERANCE_PX * millimetersPerScreenPixel();
    var objects = selectableObjects(state.model).filter(function (o) {
      return o.kind !== "feature" ||
        Editor.geometry.featurePlanHit(o.record, world[0], world[1], toleranceMm, terrainZAt);
    });
    var index = Editor.geometry.hitTest(objects.map(function (o) { return o.aabb; }), world[0], world[1], toleranceMm);
    state.selectedVertexIndex = null;
    if (index === null) {
      state.selection = null;
      render();
      refreshPanel();
      return;
    }
    var picked = objects[index];
    state.selection = { kind: picked.kind, index: picked.index };
    state.dragState = { mode: "move", startWorld: world, beforeModel: state.model };
    render();
    refreshPanel();
  }

  function applyMove(world) {
    var dx = world[0] - state.dragState.startWorld[0];
    var dy = world[1] - state.dragState.startWorld[1];
    var kind = state.selection.kind;
    var index = state.selection.index;
    var arrayName = arrayNameForKind(kind);
    var beforeArray = state.dragState.beforeModel[arrayName];
    var record = beforeArray[index];
    var moved;
    if (kind === "structure") {
      moved = Object.assign({}, record, { center_mm: [record.center_mm[0] + dx, record.center_mm[1] + dy, record.center_mm[2]] });
    } else if (kind === "objective") {
      moved = Object.assign({}, record, { position_mm: [record.position_mm[0] + dx, record.position_mm[1] + dy, record.position_mm[2]] });
    } else if (kind === "feature") {
      moved = Editor.geometry.moveRecordBy(record, "feature", dx, dy, 0);
    } else {
      moved = Editor.geometry.translatePlanShape(record, dx, dy);
    }
    var array = beforeArray.slice();
    array[index] = moved;
    state.model = Object.assign({}, state.dragState.beforeModel, mkObj(arrayName, array));
  }

  /** \brief The perpendicular distance from `worldPoint` to the infinite line through
   *   `record.from_mm`/`record.to_mm` -- the wall width handle's drag rule. */
  function wallPerpendicularDistance(record, worldPoint) {
    var dx = record.to_mm[0] - record.from_mm[0];
    var dy = record.to_mm[1] - record.from_mm[1];
    var len = Math.hypot(dx, dy) || 1;
    var nx = -dy / len;
    var ny = dx / len;
    var px = worldPoint[0] - record.from_mm[0];
    var py = worldPoint[1] - record.from_mm[1];
    return Math.abs(px * nx + py * ny);
  }

  function applyHandleDrag(world) {
    var handle = state.dragState.handle;
    var kind = state.selection.kind;
    var index = state.selection.index;
    var arrayName = arrayNameForKind(kind);
    var beforeArray = state.dragState.beforeModel[arrayName];
    var record = Object.assign({}, beforeArray[index]);

    if ((handle.role === "corner" || handle.role === "edgeRight" || handle.role === "edgeLeft" ||
         handle.role === "edgeTop" || handle.role === "edgeBottom") && kind === "structure") {
      var yawRad = ((record.yaw_deg || 0) * Math.PI) / 180;
      var dxWorld = world[0] - record.center_mm[0];
      var dyWorld = world[1] - record.center_mm[1];
      var localX = dxWorld * Math.cos(-yawRad) - dyWorld * Math.sin(-yawRad);
      var localY = dxWorld * Math.sin(-yawRad) + dyWorld * Math.cos(-yawRad);
      if (handle.role === "corner") {
        record.half_mm = [Math.max(1, Math.abs(localX)), Math.max(1, Math.abs(localY)), record.half_mm[2]];
      } else if (handle.role === "edgeRight" || handle.role === "edgeLeft") {
        record.half_mm = [Math.max(1, Math.abs(localX)), record.half_mm[1], record.half_mm[2]];
      } else {
        record.half_mm = [record.half_mm[0], Math.max(1, Math.abs(localY)), record.half_mm[2]];
      }
    } else if (handle.role === "rotate") {
      var angle = Math.atan2(record.center_mm[0] - world[0], world[1] - record.center_mm[1]);
      record.yaw_deg = (angle * 180) / Math.PI;
    } else if (handle.role === "radius") {
      record.radius_mm = Math.max(1, Math.hypot(world[0] - record.center_mm[0], world[1] - record.center_mm[1]));
    } else if (handle.role === "endpointA") {
      record.from_mm = [world[0], world[1]];
    } else if (handle.role === "endpointB") {
      record.to_mm = [world[0], world[1]];
    } else if (handle.role === "width") {
      record.half_width_mm = Math.max(1, wallPerpendicularDistance(record, world));
    } else if (handle.role === "vertex") {
      var points = record.points_mm.map(function (p) { return p.slice(); });
      points[handle.index] = [world[0], world[1]];
      record.points_mm = points;
    }

    var array = beforeArray.slice();
    array[index] = record;
    state.model = Object.assign({}, state.dragState.beforeModel, mkObj(arrayName, array));
  }

  function finishDrag() {
    if (!state.dragState) return;
    if (state.model !== state.dragState.beforeModel) pushUndo(state.dragState.beforeModel);
    state.dragState = null;
    refreshPanel();
  }

  // --- section-view z handles --------------------------------------------------

  var SECTION_EDGE_TOLERANCE_PX = 8;

  function sectionZOfPointer(axis, sy) {
    var view = state.sectionViews[axis];
    return view.zPanMm - (sy - view.height / 2) / view.zZoom;
  }

  /** \brief The world along-axis position ("x" for the x-section, "y" for the y-section) under
   *   section-canvas x pixel `sx` -- the inverse of Editor.views.sectionWorldToScreen's first
   *   coordinate. */
  function sectionAlongOfPointer(axis, sx) {
    var view = state.sectionViews[axis];
    var pxPerMm = view.zoom / view.cellMm;
    return (sx - view.width / 2) / pxPerMm + view.panAlongMm;
  }

  /** \brief The drag handle (if any) at section-canvas point (sx, sy) for the current selection.
   *   `topEdge`/`bottomEdge` (untilted box/wedge structures' half_mm[2]; layer_offset/z_span regions'
   *   z_max_mm/z_min_mm) keep today's behaviour. `leftEdge`/`rightEdge` (untilted box/wedge structures'
   *   half_mm[0] on the x-section or half_mm[1] on the y-section, keeping the opposite edge fixed
   *   and shifting the centre by half the drag; circle regions/spawn zones/capture zones' centre
   *   and radius_mm, the same opposite-edge-fixed rule with the circle's along-axis diameter
   *   standing in for the box's extent) sit at the footprint's along-axis extent, half way up the
   *   z span. Every kind's interior is `move`. Along-axis tolerance = SECTION_EDGE_TOLERANCE_PX;
   *   outside it entirely, null (no handle -- the caller falls back to selecting a different
   *   object). */
  function sectionHandleAt(axis, sx, sy) {
    if (!state.selection) return null;
    var record = currentRecord();
    if (!record) return null;
    var kind = state.selection.kind;

    var view = state.sectionViews[axis];
    var aabb = computeAabbForRecord(kind, record, state.model);
    var alongMin = axis === "x" ? aabb.minX : aabb.minY;
    var alongMax = axis === "x" ? aabb.maxX : aabb.maxY;
    var topScreen = Editor.views.sectionWorldToScreen(view, alongMin, aabb.maxZ);
    var bottomScreen = Editor.views.sectionWorldToScreen(view, alongMin, aabb.minZ);
    var leftPx = Editor.views.sectionWorldToScreen(view, alongMin, aabb.maxZ)[0];
    var rightPx = Editor.views.sectionWorldToScreen(view, alongMax, aabb.maxZ)[0];
    var minPx = Math.min(leftPx, rightPx);
    var maxPx = Math.max(leftPx, rightPx);
    if (sx < minPx - SECTION_EDGE_TOLERANCE_PX || sx > maxPx + SECTION_EDGE_TOLERANCE_PX) return null;

    var topPx = Math.min(topScreen[1], bottomScreen[1]);
    var bottomPx = Math.max(topScreen[1], bottomScreen[1]);

    var hasTopBottom = kind === "structure" ? ((record.kind === "box" || record.kind === "wedge") && !Editor.geometry.structureTilted(record)) :
      (kind === "region" && record.extent !== "layer_gap");
    if (hasTopBottom) {
      if (Math.abs(sy - topScreen[1]) <= SECTION_EDGE_TOLERANCE_PX) return { role: "topEdge" };
      if (Math.abs(sy - bottomScreen[1]) <= SECTION_EDGE_TOLERANCE_PX) return { role: "bottomEdge" };
    }

    var hasLeftRight = (kind === "structure" && (record.kind === "box" || record.kind === "wedge") && !Editor.geometry.structureTilted(record)) ||
      ((kind === "region" || kind === "spawnZone" || kind === "zone") && record.shape === "circle");
    if (hasLeftRight) {
      var midZ = (aabb.minZ + aabb.maxZ) / 2;
      var leftScreen = Editor.views.sectionWorldToScreen(view, alongMin, midZ);
      var rightScreen = Editor.views.sectionWorldToScreen(view, alongMax, midZ);
      if (Math.abs(sx - leftScreen[0]) <= SECTION_EDGE_TOLERANCE_PX && sy >= topPx && sy <= bottomPx) {
        return { role: "leftEdge" };
      }
      if (Math.abs(sx - rightScreen[0]) <= SECTION_EDGE_TOLERANCE_PX && sy >= topPx && sy <= bottomPx) {
        return { role: "rightEdge" };
      }
    }

    if (sy >= topPx && sy <= bottomPx) return { role: "move" };
    return null;
  }

  function terrainBaseForRegion(record, model) {
    if (record.extent !== "layer_offset") return 0;
    var footprint = Editor.geometry.planShapeAabb(record);
    var cx = (footprint.minX + footprint.maxX) / 2;
    var cy = (footprint.minY + footprint.maxY) / 2;
    var layer = model.layers[record.base_layer] || model.layers[0];
    return Editor.model.heightMmAt(layer, model.cellSizeMm, cx, cy);
  }

  /** \brief Whether pointer-down `evt` starts a view pan: the right button, or the left one with
   *   Space held. */
  function startsPan(evt) {
    return evt.button === 2 || (evt.button === 0 && state.spaceHeld);
  }

  /** \brief Starts a view pan at canvas pixel (sx, sy) of `source` ("plan", or the section view
   *   "x" or "y") with the button of pointer-down `evt`. It lasts until that button is released
   *   (endReleasedDrags), the pointer is cancelled or the window loses the focus. */
  function startPan(source, evt, sx, sy) {
    state.panState = { source: source, buttonsMask: evt.button === 2 ? 2 : 1, lastScreen: [sx, sy] };
  }

  /** \brief Moves the active pan's pointer to (sx, sy) and returns the pixels since its previous
   *   position. Panning in such steps, each from the view as it is, keeps a zoom during the drag.
   *  \pre A pan is active. */
  function takePanStep(sx, sy) {
    var last = state.panState.lastScreen;
    state.panState.lastScreen = [sx, sy];
    return [sx - last[0], sy - last[1]];
  }

  /** \brief Pans from section view `axis` to pointer pixel (sx, sy): horizontal motion since the
   *   last step pans the plan view along `axis`, vertical motion the height window of both section
   *   views. The automatic height window stays automatic until the pointer has moved vertically.
   *  \pre A pan that started in this section view is active. */
  function applySectionPan(axis, sx, sy) {
    var step = takePanStep(sx, sy);
    var cut = state.sectionViews[axis];
    Object.assign(state.view, Editor.viewsync.panPlanFromCut(state.view, axis, cut.width, step[0]));
    if (step[1] !== 0) state.zWindow = Editor.viewsync.panZWindow(state.zWindow, cut.height, step[1]);
  }

  /** \brief Takes the focus off the focused element, so the editor's keys work again and a property
   *   field commits its text. A middle or right press calls it before it acts: middle press cancels
   *   the browser's own focus change, and placing the observer rebuilds the property panel. */
  function releaseFocus() {
    if (document.activeElement && document.activeElement !== document.body) document.activeElement.blur();
  }

  /** \brief Pointer-down in a section view. Right button or Space+left starts a pan; the middle
   *   button moves the observer to the clicked along-axis position, keeping its other coordinate;
   *   other buttons but the left do nothing. Left: a handle under the pointer starts a drag on the
   *   current selection; otherwise a sectionHitTest against every selectable object picks a new
   *   selection (or clears it, on an empty click) and the panel refreshes.
   *  \pre A map is open and its observer is placed (the section views are hidden otherwise). */
  function onSectionPointerDown(axis, evt) {
    if (evt.button !== 0) releaseFocus();
    var canvas = axis === "x" ? dom.sectionXCanvas : dom.sectionYCanvas;
    var point = canvasPointerPosition(canvas, evt);
    var sx = point[0];
    var sy = point[1];
    if (startsPan(evt)) {
      startPan(axis, evt, sx, sy);
      return;
    }
    if (evt.button === 1) {
      var observerMm = state.model.editor.observerMm;
      var clickedMm = sectionAlongOfPointer(axis, sx);
      setObserver(axis === "x" ? [clickedMm, observerMm[1]] : [observerMm[0], clickedMm]);
      return;
    }
    if (evt.button !== 0) return;
    var handle = sectionHandleAt(axis, sx, sy);
    if (!handle) {
      var alongMm = sectionAlongOfPointer(axis, sx);
      var zMm = sectionZOfPointer(axis, sy);
      var hit = Editor.geometry.sectionHitTest(selectableObjects(state.model), axis, alongMm, zMm);
      state.selection = hit ? { kind: hit.kind, index: hit.index } : null;
      state.selectedVertexIndex = null;
      render();
      refreshPanel();
      return;
    }
    var kind = state.selection.kind;
    var record = currentRecord();
    state.sectionDragState = {
      axis: axis,
      handle: handle,
      beforeModel: state.model,
      startPointerZ: sectionZOfPointer(axis, sy),
      startPointerAlong: sectionAlongOfPointer(axis, sx),
      beforeAabb: computeAabbForRecord(kind, record, state.model),
      terrainBase: kind === "region" ? terrainBaseForRegion(record, state.model) : 0,
    };
  }

  function applySectionDrag(sx, sy) {
    var s = state.sectionDragState;
    var pointerZ = sectionZOfPointer(s.axis, sy);
    var pointerAlong = sectionAlongOfPointer(s.axis, sx);
    var kind = state.selection.kind;
    var index = state.selection.index;
    var arrayName = arrayNameForKind(kind);
    var beforeArray = s.beforeModel[arrayName];
    var beforeRecord = beforeArray[index];
    var record = Object.assign({}, beforeRecord);
    var axisIndex = s.axis === "x" ? 0 : 1;

    if (s.handle.role === "topEdge" || s.handle.role === "bottomEdge") {
      if (kind === "structure") {
        var absoluteCenterZ = (s.beforeAabb.minZ + s.beforeAabb.maxZ) / 2;
        var newHalfZ = s.handle.role === "topEdge" ? pointerZ - absoluteCenterZ : absoluteCenterZ - pointerZ;
        record.half_mm = [record.half_mm[0], record.half_mm[1], Math.max(1, Math.abs(newHalfZ))];
      } else if (kind === "region") {
        if (s.handle.role === "topEdge") record.z_max_mm = pointerZ - s.terrainBase;
        else record.z_min_mm = pointerZ - s.terrainBase;
      }
    } else if (s.handle.role === "leftEdge" || s.handle.role === "rightEdge") {
      if (kind === "structure") {
        var fixedAlong = s.handle.role === "leftEdge" ?
          (s.axis === "x" ? s.beforeAabb.maxX : s.beforeAabb.maxY) :
          (s.axis === "x" ? s.beforeAabb.minX : s.beforeAabb.minY);
        var center = beforeRecord.center_mm.slice();
        center[axisIndex] = (pointerAlong + fixedAlong) / 2;
        var half = beforeRecord.half_mm.slice();
        half[axisIndex] = Math.max(1, Math.abs(fixedAlong - pointerAlong) / 2);
        record.center_mm = center;
        record.half_mm = half;
      } else if (record.shape === "circle") {
        var fixedEdge = s.handle.role === "leftEdge" ?
          (s.axis === "x" ? s.beforeAabb.maxX : s.beforeAabb.maxY) :
          (s.axis === "x" ? s.beforeAabb.minX : s.beforeAabb.minY);
        var circleCenter = beforeRecord.center_mm.slice();
        circleCenter[axisIndex] = (pointerAlong + fixedEdge) / 2;
        record.center_mm = circleCenter;
        record.radius_mm = Math.max(1, Math.abs(pointerAlong - fixedEdge) / 2);
      }
    } else if (s.handle.role === "move") {
      var alongDelta = pointerAlong - s.startPointerAlong;
      var zDelta = pointerZ - s.startPointerZ;
      var dx = s.axis === "x" ? alongDelta : 0;
      var dy = s.axis === "x" ? 0 : alongDelta;
      if (kind === "structure") {
        var c = beforeRecord.center_mm.slice();
        c[0] += dx;
        c[1] += dy;
        c[2] += zDelta;
        record.center_mm = c;
      } else if (kind === "objective") {
        var p = beforeRecord.position_mm.slice();
        p[0] += dx;
        p[1] += dy;
        p[2] += zDelta;
        record.position_mm = p;
      } else if (kind === "feature") {
        record = Editor.geometry.moveRecordBy(beforeRecord, "feature", dx, dy, zDelta);
      } else {
        record = Editor.geometry.translatePlanShape(beforeRecord, dx, dy);
      }
    }

    var array = beforeArray.slice();
    array[index] = record;
    state.model = Object.assign({}, s.beforeModel, mkObj(arrayName, array));
  }

  /** \brief Pointer-move over the section view along `axis`: continues a pan or a handle drag that
   *   started in this view and redraws; anything else is ignored. */
  function onSectionPointerMove(axis, evt) {
    var canvas = axis === "x" ? dom.sectionXCanvas : dom.sectionYCanvas;
    var point = canvasPointerPosition(canvas, evt);
    if (state.panState && state.panState.source === axis) {
      applySectionPan(axis, point[0], point[1]);
      render();
      return;
    }
    if (!state.sectionDragState || state.sectionDragState.axis !== axis) return;
    applySectionDrag(point[0], point[1]);
    render();
  }

  /** \brief Ends the section-view handle drag, if any, as one undo step when it changed the model. */
  function finishSectionDrag() {
    if (!state.sectionDragState) return;
    if (state.model !== state.sectionDragState.beforeModel) pushUndo(state.sectionDragState.beforeModel);
    state.sectionDragState = null;
    refreshPanel();
  }

  // --- brushes -----------------------------------------------------------------

  function paintBrush(world) {
    var layerIndex = state.model.editor.activeLayer;
    var layer = state.model.layers[layerIndex];
    var col = Editor.model.columnOfWorldX(world[0], layer.width, state.model.cellSizeMm);
    var row = Editor.model.rowOfWorldY(world[1], layer.height, state.model.cellSizeMm);
    var samples;
    if (state.tool === "raise") {
      samples = Editor.brushes.raise(layer, col, row, state.brush.radiusCells, state.brush.raiseLowerStrengthMm);
    } else if (state.tool === "lower") {
      samples = Editor.brushes.lower(layer, col, row, state.brush.radiusCells, state.brush.raiseLowerStrengthMm);
    } else {
      samples = Editor.brushes.smooth(layer, col, row, state.brush.radiusCells, state.brush.smoothStrength01);
    }

    var clampedHigh = false;
    var clampedLow = false;
    for (var i = 0; i < samples.length; i += 1) {
      if (samples[i] === 65535) clampedHigh = true;
      if (samples[i] === 0) clampedLow = true;
    }
    if (clampedHigh) setStatus("clamped at 65535");
    else if (clampedLow) setStatus("clamped at 0");

    var newLayers = state.model.layers.slice();
    newLayers[layerIndex] = Object.assign({}, layer, { samples: samples });
    state.model = Object.assign({}, state.model, { layers: newLayers });
    render();
  }

  // --- placement -----------------------------------------------------------------

  function setTool(tool) {
    state.tool = tool;
    state.selectedVertexIndex = null;
    state.wallDraft = null;
    state.polygonDraft = null;
    state.rectDraft = null;
    highlightTool();
    render();
    refreshPanel();
  }

  function placeStructure(kind, world) {
    var z = terrainZAt(world[0], world[1]);
    var base = { kind: kind, center_mm: [world[0], world[1], z] };
    if (kind === "box" || kind === "wedge") base.half_mm = [2000, 2000, 1000];
    if (kind === "arc") {
      base.radius_mm = 4000;
      base.length_mm = 8000;
      base.sweep_deg = 180;
    }
    var record = Editor.model.structureRecordFromManifest(base);
    commitChange(function (model) { return Object.assign({}, model, { structures: model.structures.concat([record]) }); });
    state.selection = { kind: "structure", index: state.model.structures.length - 1 };
    setTool("select");
  }

  function placeRegion(footprint) {
    var base = Object.assign({ sign: "void", extent: "layer_gap", base_layer: 0 }, footprint);
    var record = Editor.model.regionRecordFromManifest(base);
    commitChange(function (model) { return Object.assign({}, model, { regions: model.regions.concat([record]) }); });
    state.selection = { kind: "region", index: state.model.regions.length - 1 };
    setTool("select");
  }

  function placeZone(footprint, team) {
    var base = Object.assign({ team: team || 0 }, footprint);
    var record = Editor.model.zoneRecordFromManifest(base);
    commitChange(function (model) { return Object.assign({}, model, { spawnZones: model.spawnZones.concat([record]) }); });
    state.selection = { kind: "spawnZone", index: state.model.spawnZones.length - 1 };
    setTool("select");
  }

  /** \brief Places a new capture zone (world/spawn_zone.hpp's MapZone) from a polygon footprint,
   *   named "zone N" (N = 1-based, the next free index) and owned by no one (team 0). */
  function placeCaptureZone(pointsMm) {
    var base = {
      shape: "polygon", points_mm: pointsMm, kind: "capture", owner: 0,
      name: "zone " + (state.model.zones.length + 1),
    };
    var record = Editor.model.captureZoneRecordFromManifest(base);
    commitChange(function (model) { return Object.assign({}, model, { zones: model.zones.concat([record]) }); });
    state.selection = { kind: "zone", index: state.model.zones.length - 1 };
    setTool("select");
  }

  function placeObjective(world) {
    var z = terrainZAt(world[0], world[1]);
    var record = Editor.model.objectiveRecordFromManifest({ kind: "flag_stand", team: 0, position_mm: [world[0], world[1], z] });
    commitChange(function (model) { return Object.assign({}, model, { objectives: model.objectives.concat([record]) }); });
    state.selection = { kind: "objective", index: state.model.objectives.length - 1 };
    setTool("select");
  }

  /** \brief Appends feature record `record` to the model as one undo step, selects it and returns
   *   to the select tool. */
  function placeFeature(record) {
    commitChange(function (model) { return Object.assign({}, model, { features: model.features.concat([record]) }); });
    state.selection = { kind: "feature", index: state.model.features.length - 1 };
    setTool("select");
  }

  /** \brief The Rock and Crystal tools' click: a rock is an upright capsule (radius 1500 mm, half
   *   length 1000 mm) centred 2000 mm above the ground at `world`; a crystal a capsule of radius
   *   400 mm and half length 1500 mm centred 1500 mm above the ground, tilted 30 degrees toward
   *   +x, filled (0.35, 0.85, 1.0, 1.0). Both ground_relative, seed default, mirrored. */
  function placeCapsuleFeature(look, world) {
    var base = look === "crystal"
      ? { look: "crystal", center_mm: [world[0], world[1], 1500], radius_mm: 400, half_length_mm: 1500,
          tilt_deg: 30, tilt_toward_deg: 0, fill_color: [0.35, 0.85, 1.0, 1.0] }
      : { look: "rock", center_mm: [world[0], world[1], 2000], radius_mm: 1500, half_length_mm: 1000 };
    base.ground_relative = true;
    placeFeature(Editor.model.featureRecordFromManifest(base));
  }

  /** \brief Places a cliff feature along `pointsMm` (at least 2 plan points): half width 2500 mm,
   *   z from the lowest layer-0 terrain height at the points minus 1000 mm to the highest plus
   *   10000 mm. */
  function placeCliff(pointsMm) {
    var heights = pointsMm.map(function (p) { return terrainZAt(p[0], p[1]); });
    var base = {
      look: "cliff", points_mm: pointsMm, half_width_mm: 2500,
      z_mm: [Math.min.apply(null, heights) - 1000, Math.max.apply(null, heights) + 10000],
    };
    placeFeature(Editor.model.featureRecordFromManifest(base));
  }

  /** \brief Places the observer, the point both section planes pass through, at plan point
   *   `world` ([x, y] mm) as one undo step.
   *  \pre A map is open. */
  function setObserver(world) {
    commitChange(function (model) {
      return Object.assign({}, model, { editor: Object.assign({}, model.editor, { observerMm: world }) });
    });
  }

  function polygonStep(kind, world) {
    if (!state.polygonDraft || state.polygonDraft.kind !== kind) state.polygonDraft = { kind: kind, points: [] };
    state.polygonDraft.points.push(world);
    setStatus("polygon: " + state.polygonDraft.points.length + " points -- Enter closes, Esc cancels");
    render();
  }

  /** \brief Closes the in-progress polygon draft (regionPolygon or zonePolygon tool) into a
   *   record; below 3 points, sets the status line and keeps the draft so Ctrl+Z/Esc still apply
   *   to it rather than silently discarding the player's clicks. A cliff draft (Cliff tool)
   *   places a cliff from 2 points up; below 2 the status reads "cliff needs 2 points" and the
   *   draft stays. */
  function finishPolygon() {
    if (state.polygonDraft && state.polygonDraft.kind === "cliff") {
      if (state.polygonDraft.points.length < 2) {
        setStatus("cliff needs 2 points");
        return;
      }
      var cliffPoints = state.polygonDraft.points;
      state.polygonDraft = null;
      placeCliff(cliffPoints);
      return;
    }
    if (!state.polygonDraft || state.polygonDraft.points.length < 3) {
      setStatus("polygon needs 3 points");
      return;
    }
    var footprint = { shape: "polygon", points_mm: state.polygonDraft.points };
    if (state.polygonDraft.kind === "region") placeRegion(footprint);
    else placeZone(footprint, 0);
    state.polygonDraft = null;
  }

  function cancelPolygon() {
    state.polygonDraft = null;
    setStatus("");
    render();
  }

  function pointToSegmentDistanceMm(p, a, b) {
    var dx = b[0] - a[0];
    var dy = b[1] - a[1];
    var lengthSq = dx * dx + dy * dy;
    var t = lengthSq > 0 ? ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / lengthSq : 0;
    t = Math.max(0, Math.min(1, t));
    var projX = a[0] + t * dx;
    var projY = a[1] + t * dy;
    return Math.hypot(p[0] - projX, p[1] - projY);
  }

  /** \brief Double-click on a selected polygon region/zone's edge, or on a selected cliff
   *   feature's segment, inserts a new vertex there, at the click's world position, between the
   *   two vertices bounding the nearest edge. A cliff is an open polyline: its n-1 segments are
   *   candidates, never one from the last point back to the first.
   *  \pre state.tool is "select" and the selection is a polygon region/zone or a cliff feature; a
   *   no-op otherwise or when the click is not within `10` screen px of any edge. */
  function onPlanDoubleClick(evt) {
    if (state.tool !== "select" || !state.selection) return;
    var record = currentRecord();
    if (!record) return;
    var isCliff = state.selection.kind === "feature" && record.form === "cliff";
    if (record.shape !== "polygon" && !isCliff) return;
    var point = canvasPointerPosition(dom.planCanvas, evt);
    var world = Editor.views.screenToWorld(state.view, point[0], point[1]);
    var points = record.points_mm;
    var bestIndex = -1;
    var bestDist = Infinity;
    var segmentCount = isCliff ? points.length - 1 : points.length;
    for (var i = 0; i < segmentCount; i += 1) {
      var a = points[i];
      var b = points[(i + 1) % points.length];
      var d = pointToSegmentDistanceMm(world, a, b);
      if (d < bestDist) {
        bestDist = d;
        bestIndex = i;
      }
    }
    var toleranceMm = 10 * millimetersPerScreenPixel();
    if (bestIndex === -1 || bestDist > toleranceMm) return;
    updateSelectedRecord(function (r) {
      var pts = r.points_mm.map(function (p) { return p.slice(); });
      pts.splice(bestIndex + 1, 0, [world[0], world[1]]);
      r.points_mm = pts;
      return r;
    });
  }

  /** \brief Delete: with a polygon region/zone selected and one of its vertices last grabbed
   *   (state.selectedVertexIndex), removes just that vertex (refused below 3 points); with a cliff
   *   feature selected and one of its points last grabbed, removes that point while more than 2
   *   remain (the point now at that index, or the new last one, stays grabbed, so repeated Deletes
   *   walk the cliff down to 2 points), else sets the status "cliff needs 2 points" and removes
   *   nothing; otherwise deletes
   *   the whole selected record. */
  function deleteSelectionOrVertex() {
    if (!state.selection) return;
    var record = currentRecord();
    if (state.selectedVertexIndex !== null &&
        !(record && record.points_mm && state.selectedVertexIndex < record.points_mm.length)) {
      state.selectedVertexIndex = null;
    }
    if (record && state.selection.kind === "feature" && record.form === "cliff" &&
        state.selectedVertexIndex !== null) {
      if (record.points_mm.length <= 2) {
        setStatus("cliff needs 2 points");
        return;
      }
      var pointIndex = state.selectedVertexIndex;
      updateSelectedRecord(function (r) {
        var pts = r.points_mm.slice();
        pts.splice(pointIndex, 1);
        r.points_mm = pts;
        return r;
      });
      state.selectedVertexIndex = Math.min(pointIndex, record.points_mm.length - 2);
      return;
    }
    if (record &&
        (state.selection.kind === "region" || state.selection.kind === "spawnZone" ||
         state.selection.kind === "zone") &&
        record.shape === "polygon" && state.selectedVertexIndex !== null &&
        record.points_mm.length > 3) {
      var vertexIndex = state.selectedVertexIndex;
      updateSelectedRecord(function (r) {
        var pts = r.points_mm.slice();
        pts.splice(vertexIndex, 1);
        r.points_mm = pts;
        return r;
      });
      state.selectedVertexIndex = null;
      return;
    }
    deleteSelection();
  }

  /** \brief Pointer-down in the plan view. Right button or Space+left starts a pan; the middle
   *   button places the observer at the clicked point, whatever tool is active (nothing without an
   *   open map); the left button lets the active tool act; other buttons do nothing. */
  function onPlanPointerDown(evt) {
    if (evt.button !== 0) releaseFocus();
    var point = canvasPointerPosition(dom.planCanvas, evt);
    var sx = point[0];
    var sy = point[1];
    var world = Editor.views.screenToWorld(state.view, sx, sy);

    if (startsPan(evt)) {
      startPan("plan", evt, sx, sy);
      return;
    }
    if (evt.button === 1) {
      if (state.model) setObserver(world);
      return;
    }
    if (evt.button !== 0) return;

    switch (state.tool) {
      case "select":
        handleSelectPointerDown(world, sx, sy);
        break;
      case "raise":
      case "lower":
      case "smooth":
        state.dragState = { mode: "brush", beforeModel: state.model };
        paintBrush(world);
        break;
      case "box":
      case "wedge":
      case "arc":
        placeStructure(state.tool, world);
        break;
      case "regionCircle":
        placeRegion({ shape: "circle", center_mm: world, radius_mm: 5000 });
        break;
      case "regionWall":
        if (!state.wallDraft) state.wallDraft = { from: world };
        else {
          placeRegion({ shape: "wall", from_mm: state.wallDraft.from, to_mm: world, half_width_mm: 500 });
          state.wallDraft = null;
        }
        break;
      case "regionPolygon":
        polygonStep("region", world);
        break;
      case "zoneCircle":
        placeZone({ shape: "circle", center_mm: world, radius_mm: 5000 }, 0);
        break;
      case "zoneRectangle":
        state.rectDraft = { start: world, current: world };
        break;
      case "zonePolygon":
        polygonStep("spawnZone", world);
        break;
      case "captureZone":
        state.rectDraft = { start: world, current: world, kind: "captureZone" };
        break;
      case "objective":
        placeObjective(world);
        break;
      case "rock":
      case "crystal":
        placeCapsuleFeature(state.tool, world);
        break;
      case "cliff":
        polygonStep("cliff", world);
        break;
      case "bounds":
        state.rectDraft = { start: world, current: world, kind: "bounds" };
        break;
      case "observer":
        setObserver(world);
        break;
      default:
        break;
    }
    render();
  }

  function onPlanPointerMove(evt) {
    var point = canvasPointerPosition(dom.planCanvas, evt);
    var sx = point[0];
    var sy = point[1];
    var world = Editor.views.screenToWorld(state.view, sx, sy);
    state.pointerWorldMm = world;

    if (state.panState && state.panState.source === "plan") {
      var step = takePanStep(sx, sy);
      var mmPerPx = millimetersPerScreenPixel();
      state.view.panXMm -= step[0] * mmPerPx;
      state.view.panYMm += step[1] * mmPerPx;
      render();
      return;
    }

    if (state.dragState && state.dragState.mode === "move") {
      applyMove(world);
      render();
      return;
    }
    if (state.dragState && state.dragState.mode === "handle") {
      applyHandleDrag(world);
      render();
      return;
    }
    if (state.dragState && state.dragState.mode === "brush") {
      paintBrush(world);
      return;
    }
    if (state.rectDraft) {
      state.rectDraft.current = world;
      render();
      return;
    }

    render();
  }

  function finishRectDrag() {
    var a = state.rectDraft.start;
    var b = state.rectDraft.current;
    var minX = Math.min(a[0], b[0]);
    var maxX = Math.max(a[0], b[0]);
    var minY = Math.min(a[1], b[1]);
    var maxY = Math.max(a[1], b[1]);
    if (state.rectDraft.kind === "bounds") {
      commitChange(function (model) {
        return Object.assign({}, model, { playBounds: { xMm: [minX, maxX], yMm: [minY, maxY] } });
      });
    } else if (state.rectDraft.kind === "captureZone") {
      var zonePoints = [[minX, minY], [maxX, minY], [maxX, maxY], [minX, maxY]];
      placeCaptureZone(zonePoints);
    } else {
      var points = [[minX, minY], [maxX, minY], [maxX, maxY], [minX, maxY]];
      placeZone({ shape: "polygon", points_mm: points }, 0);
    }
    state.rectDraft = null;
  }

  /** \brief Ends the view pan, if any; the views stay where it left them. */
  function endPan() {
    state.panState = null;
  }

  /** \brief Finishes every left-button drag in progress: a plan drag and a section drag as one undo
   *   step each, a rectangle draft as its record. No-op without one. */
  function finishLeftDrags() {
    finishDrag();
    finishSectionDrag();
    if (state.rectDraft) finishRectDrag();
  }

  /** \brief The last button is up, or the pointer is cancelled: ends a pan and finishes every
   *   left-button drag. */
  function onPointerEnd() {
    endPan();
    finishLeftDrags();
    render();
  }

  /** \brief The window lost the focus, so later releases may go unseen: ends a pan, finishes every
   *   left-button drag and takes Space as released. */
  function onWindowBlur() {
    state.spaceHeld = false;
    onPointerEnd();
  }

  /** \brief Pointer-move anywhere on the page, before the views see it: ends a pan and finishes
   *   left-button drags whose button is no longer held.
   *  \detail Browsers send pointerup only when the last of several held buttons goes up, and none
   *   for a release they did not see; `evt.buttons` tells in both cases. */
  function endReleasedDrags(evt) {
    if (state.panState && !(evt.buttons & state.panState.buttonsMask)) endPan();
    if (!(evt.buttons & 1) && (state.dragState || state.sectionDragState || state.rectDraft)) {
      finishLeftDrags();
      render();
    }
  }

  /** \brief The zoom factor of one wheel event: Editor.viewsync.WHEEL_FACTOR for a turn away from
   *   the user, its inverse for a turn towards them, 1 for an event without a vertical turn.
   *  \detail Browsers that turn Shift+wheel into a horizontal scroll report it in `deltaX` with
   *   `deltaY` 0, so with Shift held `deltaX` gives the direction then. */
  function wheelFactor(evt) {
    var delta = evt.deltaY === 0 && evt.shiftKey ? evt.deltaX : evt.deltaY;
    if (delta === 0) return 1;
    return delta < 0 ? Editor.viewsync.WHEEL_FACTOR : 1 / Editor.viewsync.WHEEL_FACTOR;
  }

  /** \brief Wheel in the plan view: zooms about the world point under the cursor. An event without
   *   a turn (wheelFactor 1) changes nothing. */
  function onPlanWheel(evt) {
    evt.preventDefault();
    var factor = wheelFactor(evt);
    if (factor === 1) return;
    var point = canvasPointerPosition(dom.planCanvas, evt);
    var anchorMm = Editor.views.screenToWorld(state.view, point[0], point[1]);
    Object.assign(state.view, Editor.viewsync.zoomPlanAbout(state.view, anchorMm, factor));
    render();
  }

  /** \brief Wheel in the section view along `axis`: zooms the plan view about the along position
   *   under the cursor, keeping the plan's pan on the other axis. With Shift it zooms the height
   *   window of both section views about the height under the cursor instead. An event without a
   *   turn (wheelFactor 1) changes nothing. */
  function onSectionWheel(axis, evt) {
    evt.preventDefault();
    var factor = wheelFactor(evt);
    if (factor === 1) return;
    var canvas = axis === "x" ? dom.sectionXCanvas : dom.sectionYCanvas;
    var point = canvasPointerPosition(canvas, evt);
    if (evt.shiftKey) {
      state.zWindow = Editor.viewsync.zoomZWindowAbout(
        state.zWindow, sectionZOfPointer(axis, point[1]), factor);
      render();
      return;
    }
    var alongMm = sectionAlongOfPointer(axis, point[0]);
    var anchorMm = axis === "x" ? [alongMm, state.view.panYMm] : [state.view.panXMm, alongMm];
    Object.assign(state.view, Editor.viewsync.zoomPlanAbout(state.view, anchorMm, factor));
    render();
  }

  // --- property panel ------------------------------------------------------------

  function clearPanel() {
    dom.propertyPanel.innerHTML = "";
  }

  function addHeading(text) {
    var h = document.createElement("h3");
    h.textContent = text;
    dom.propertyPanel.appendChild(h);
  }

  function addField(labelText, input) {
    var row = document.createElement("div");
    row.className = "field";
    var label = document.createElement("label");
    label.textContent = labelText;
    row.appendChild(label);
    row.appendChild(input);
    dom.propertyPanel.appendChild(row);
  }

  function addNumberField(labelText, value, onCommit) {
    var input = document.createElement("input");
    input.type = "number";
    input.step = "any";
    input.value = value;
    input.addEventListener("change", function () { onCommit(parseFloat(input.value)); });
    addField(labelText, input);
  }

  /** \brief A text field holding `value` as JSON; on change a value that parses (and that
   *   `validate` accepts, returning null) is committed, otherwise the error text is shown inline
   *   under the field and nothing is committed. */
  function addJsonField(labelText, value, validate, onCommit) {
    var input = document.createElement("textarea");
    input.rows = 3;
    input.value = JSON.stringify(value);
    var error = document.createElement("div");
    error.className = "field-error";
    error.style.color = "rgb(220,80,80)";
    input.addEventListener("change", function () {
      var parsed;
      try {
        parsed = JSON.parse(input.value);
      } catch (e) {
        error.textContent = e.message;
        return;
      }
      var problem = validate(parsed);
      if (problem) {
        error.textContent = problem;
        return;
      }
      error.textContent = "";
      onCommit(parsed);
    });
    addField(labelText, input);
    dom.propertyPanel.appendChild(error);
  }

  /** \brief Null when `cuts` is an array of {center_mm: [3 numbers], half_mm: [3 numbers > 0]},
   *   else a message naming the first bad entry. */
  function cutsProblem(cuts) {
    if (!Array.isArray(cuts)) return "cuts must be an array";
    for (var i = 0; i < cuts.length; i++) {
      var c = cuts[i];
      var isTriple = function (v) {
        return Array.isArray(v) && v.length === 3 && v.every(function (n) { return typeof n === "number"; });
      };
      if (!c || !isTriple(c.center_mm) || !isTriple(c.half_mm)) {
        return "cut " + i + ": needs center_mm and half_mm, 3 numbers each";
      }
      if (!c.half_mm.every(function (n) { return n > 0; })) return "cut " + i + ": half_mm must be > 0";
    }
    return null;
  }

  /** \brief Adds a labelled select of `options` with `value` selected; a change commits the chosen
   *   option. Returns the select element. */
  function addSelectField(labelText, options, value, onCommit) {
    var select = document.createElement("select");
    options.forEach(function (opt) {
      var optionEl = document.createElement("option");
      optionEl.value = opt;
      optionEl.textContent = opt;
      if (opt === value) optionEl.selected = true;
      select.appendChild(optionEl);
    });
    select.addEventListener("change", function () { onCommit(select.value); });
    addField(labelText, select);
    return select;
  }

  function addCheckboxField(labelText, value, onCommit) {
    var input = document.createElement("input");
    input.type = "checkbox";
    input.checked = !!value;
    input.addEventListener("change", function () { onCommit(input.checked); });
    addField(labelText, input);
  }

  function addButton(labelText, onClick) {
    var button = document.createElement("button");
    button.textContent = labelText;
    button.addEventListener("click", onClick);
    dom.propertyPanel.appendChild(button);
  }

  function rgbToHex(c) {
    function h(v) {
      return Math.round(Math.max(0, Math.min(1, v)) * 255).toString(16).padStart(2, "0");
    }
    return "#" + h(c[0]) + h(c[1]) + h(c[2]);
  }

  function hexToRgb(hex) {
    var n = parseInt(hex.slice(1), 16);
    return [((n >> 16) & 255) / 255, ((n >> 8) & 255) / 255, (n & 255) / 255];
  }

  function addColorField(labelText, colorOrNull, defaultColor, onCommit) {
    var color = colorOrNull || defaultColor;
    var picker = document.createElement("input");
    picker.type = "color";
    picker.value = rgbToHex(color);
    var alpha = document.createElement("input");
    alpha.type = "range";
    alpha.min = "0";
    alpha.max = "1";
    alpha.step = "0.01";
    alpha.value = String(color[3]);
    function commit() {
      var rgb = hexToRgb(picker.value);
      onCommit([rgb[0], rgb[1], rgb[2], parseFloat(alpha.value)]);
    }
    picker.addEventListener("change", commit);
    alpha.addEventListener("change", commit);
    var row = document.createElement("div");
    row.className = "field";
    var label = document.createElement("label");
    label.textContent = labelText;
    row.appendChild(label);
    row.appendChild(picker);
    row.appendChild(alpha);
    dom.propertyPanel.appendChild(row);
  }

  function renderShapeFields(record) {
    if (record.shape === "circle") {
      addNumberField("center x", record.center_mm[0], function (v) {
        updateSelectedRecord(function (r) { r.center_mm = [v, r.center_mm[1]]; return r; });
      });
      addNumberField("center y", record.center_mm[1], function (v) {
        updateSelectedRecord(function (r) { r.center_mm = [r.center_mm[0], v]; return r; });
      });
      addNumberField("radius_mm", record.radius_mm, function (v) {
        updateSelectedRecord(function (r) { r.radius_mm = v; return r; });
      });
    } else if (record.shape === "wall") {
      addNumberField("half_width_mm", record.half_width_mm, function (v) {
        updateSelectedRecord(function (r) { r.half_width_mm = v; return r; });
      });
    } else if (record.shape === "polygon") {
      if (Editor.geometry.isAxisAlignedRectangle(record.points_mm)) {
        var xs = record.points_mm.map(function (p) { return p[0]; });
        var ys = record.points_mm.map(function (p) { return p[1]; });
        var width = Math.max.apply(null, xs) - Math.min.apply(null, xs);
        var heightMm = Math.max.apply(null, ys) - Math.min.apply(null, ys);
        addNumberField("width_mm", width, function (v) { resizeRectangle(record, v, heightMm); });
        addNumberField("height_mm", heightMm, function (v) { resizeRectangle(record, width, v); });
      } else {
        record.points_mm.forEach(function (p, i) {
          addNumberField("vertex " + i + " x", p[0], function (v) {
            updateSelectedRecord(function (r) {
              var pts = r.points_mm.map(function (q) { return q.slice(); });
              pts[i][0] = v;
              r.points_mm = pts;
              return r;
            });
          });
          addNumberField("vertex " + i + " y", p[1], function (v) {
            updateSelectedRecord(function (r) {
              var pts = r.points_mm.map(function (q) { return q.slice(); });
              pts[i][1] = v;
              r.points_mm = pts;
              return r;
            });
          });
        });
      }
    }
  }

  function resizeRectangle(record, newWidth, newHeight) {
    var xs = record.points_mm.map(function (p) { return p[0]; });
    var ys = record.points_mm.map(function (p) { return p[1]; });
    var cx = (Math.max.apply(null, xs) + Math.min.apply(null, xs)) / 2;
    var cy = (Math.max.apply(null, ys) + Math.min.apply(null, ys)) / 2;
    var hw = newWidth / 2;
    var hh = newHeight / 2;
    var pts = [[cx - hw, cy - hh], [cx + hw, cy - hh], [cx + hw, cy + hh], [cx - hw, cy + hh]];
    updateSelectedRecord(function (r) { r.points_mm = pts; return r; });
  }

  function renderStructurePanel(record) {
    addNumberField("center x", record.center_mm[0], function (v) {
      updateSelectedRecord(function (r) { r.center_mm = [v, r.center_mm[1], r.center_mm[2]]; return r; });
    });
    addNumberField("center y", record.center_mm[1], function (v) {
      updateSelectedRecord(function (r) { r.center_mm = [r.center_mm[0], v, r.center_mm[2]]; return r; });
    });
    addNumberField("center z", record.center_mm[2], function (v) {
      updateSelectedRecord(function (r) { r.center_mm = [r.center_mm[0], r.center_mm[1], v]; return r; });
    });
    if (record.kind === "capsule") {
      renderCapsuleShapeFields(record);
    } else {
      addNumberField("yaw_deg", record.yaw_deg, function (v) { updateSelectedRecord(function (r) { r.yaw_deg = v; return r; }); });
    }
    if (record.kind === "box" || record.kind === "wedge") {
      addNumberField("pitch_deg", record.pitch_deg || 0, function (v) {
        updateSelectedRecord(function (r) { r.pitch_deg = v; return r; });
      });
      addNumberField("roll_deg", record.roll_deg || 0, function (v) {
        updateSelectedRecord(function (r) { r.roll_deg = v; return r; });
      });
    }
    addCheckboxField("ground_relative", record.ground_relative, function (v) {
      updateSelectedRecord(function (r) { r.ground_relative = v; return r; });
    });
    if (record.kind === "box" || record.kind === "wedge" || record.kind === "frustum" || record.kind === "sphere") {
      addCheckboxField("carve_terrain", !!record.carve_terrain, function (v) {
        updateSelectedRecord(function (r) { r.carve_terrain = v; return r; });
      });
      if (record.carve_terrain) {
        addNumberField("carve_bottom_mm", record.carve_bottom_mm || 0, function (v) {
          updateSelectedRecord(function (r) { r.carve_bottom_mm = v; return r; });
        });
        addNumberField("carve_inset_mm", record.carve_inset_mm || 0, function (v) {
          updateSelectedRecord(function (r) { r.carve_inset_mm = Math.max(0, v); return r; });
        });
      }
    }
    addCheckboxField("mirror", record.mirror, function (v) { updateSelectedRecord(function (r) { r.mirror = v; return r; }); });
    if (record.kind === "box" || record.kind === "wedge") {
      ["half x", "half y", "half z"].forEach(function (label, i) {
        addNumberField(label, record.half_mm[i], function (v) {
          updateSelectedRecord(function (r) {
            var h = r.half_mm.slice();
            h[i] = v;
            r.half_mm = h;
            return r;
          });
        });
      });
      if (record.kind === "box") {
        var inset = record.top_inset_mm || [0, 0, 0, 0];
        ["top inset -x", "top inset +x", "top inset -y", "top inset +y"].forEach(function (label, i) {
          addNumberField(label, inset[i], function (v) {
            updateSelectedRecord(function (r) {
              var t = (r.top_inset_mm || [0, 0, 0, 0]).slice();
              t[i] = v;
              r.top_inset_mm = t;
              return r;
            });
          });
        });
        addJsonField("cuts (host-local mm)", record.cuts || [], cutsProblem, function (v) {
          updateSelectedRecord(function (r) {
            r.cuts = v.map(function (c) { return { center_mm: c.center_mm.slice(), half_mm: c.half_mm.slice() }; });
            return r;
          });
        });
      }
    } else if (record.kind === "frustum") {
      addNumberField("bottom_radius_mm", record.bottom_radius_mm, function (v) {
        updateSelectedRecord(function (r) { r.bottom_radius_mm = v; return r; });
      });
      addNumberField("top_radius_mm", record.top_radius_mm, function (v) {
        updateSelectedRecord(function (r) { r.top_radius_mm = v; return r; });
      });
      addNumberField("half_height_mm", record.half_height_mm, function (v) {
        updateSelectedRecord(function (r) { r.half_height_mm = v; return r; });
      });
    } else if (record.kind === "sphere") {
      addNumberField("radius_mm", record.radius_mm, function (v) { updateSelectedRecord(function (r) { r.radius_mm = v; return r; }); });
    } else if (record.kind === "arc") {
      addNumberField("radius_mm", record.radius_mm, function (v) { updateSelectedRecord(function (r) { r.radius_mm = v; return r; }); });
      addNumberField("length_mm", record.length_mm, function (v) { updateSelectedRecord(function (r) { r.length_mm = v; return r; }); });
      addNumberField("sweep_deg", record.sweep_deg, function (v) { updateSelectedRecord(function (r) { r.sweep_deg = v; return r; }); });
      addNumberField("sweep_start_deg", record.sweep_start_deg, function (v) {
        updateSelectedRecord(function (r) { r.sweep_start_deg = v; return r; });
      });
      addCheckboxField("concave", record.concave, function (v) { updateSelectedRecord(function (r) { r.concave = v; return r; }); });
      addNumberField("thickness_mm", record.thickness_mm, function (v) {
        updateSelectedRecord(function (r) { r.thickness_mm = v; return r; });
      });
      addSelectField("edge", ["straight", "rounded"], record.edge, function (v) {
        updateSelectedRecord(function (r) { r.edge = v; return r; });
      });
      addNumberField("slope", record.slope || 0, function (v) { updateSelectedRecord(function (r) { r.slope = v; return r; }); });
      addSelectField("bowl_ends", ["none", "start", "end", "both"], record.bowl_ends || "none", function (v) {
        updateSelectedRecord(function (r) { r.bowl_ends = v; return r; });
      });
    } else if (record.kind === "bend") {
      addNumberField("radius_mm", record.radius_mm, function (v) { updateSelectedRecord(function (r) { r.radius_mm = v; return r; }); });
      addNumberField("sweep_deg", record.sweep_deg, function (v) { updateSelectedRecord(function (r) { r.sweep_deg = v; return r; }); });
      addNumberField("sweep_start_deg", record.sweep_start_deg, function (v) {
        updateSelectedRecord(function (r) { r.sweep_start_deg = v; return r; });
      });
      addCheckboxField("concave", record.concave, function (v) { updateSelectedRecord(function (r) { r.concave = v; return r; }); });
      addNumberField("thickness_mm", record.thickness_mm, function (v) {
        updateSelectedRecord(function (r) { r.thickness_mm = v; return r; });
      });
      addSelectField("edge", ["straight", "rounded"], record.edge, function (v) {
        updateSelectedRecord(function (r) { r.edge = v; return r; });
      });
      addNumberField("bend_radius_mm", record.bend_radius_mm, function (v) {
        updateSelectedRecord(function (r) { r.bend_radius_mm = v; return r; });
      });
      addNumberField("bend_deg", record.bend_deg, function (v) { updateSelectedRecord(function (r) { r.bend_deg = v; return r; }); });
    }
    addColorField(
      "fill_color", record.fill_color,
      state.model.structureFillColor || Editor.model.DEFAULT_STRUCTURE_FILL_COLOR, function (v) {
        updateSelectedRecord(function (r) { r.fill_color = v; return r; });
      });
    addColorField(
      "grid_color", record.grid_color,
      state.model.structureGridColor || Editor.model.DEFAULT_STRUCTURE_GRID_COLOR, function (v) {
        updateSelectedRecord(function (r) { r.grid_color = v; return r; });
      });
    var teamOutline = record.outline_color === Editor.model.TEAM_OUTLINE;
    addCheckboxField("team outline", teamOutline, function (v) {
      updateSelectedRecord(function (r) { r.outline_color = v ? Editor.model.TEAM_OUTLINE : null; return r; });
    });
    if (!teamOutline) {
      addColorField(
        "outline_color", record.outline_color,
        state.model.structureOutlineColor || Editor.model.DEFAULT_STRUCTURE_OUTLINE_COLOR, function (v) {
          updateSelectedRecord(function (r) { r.outline_color = v; return r; });
        });
    }
  }

  /** \brief The capsule shape fields of a capsule structure or capsule-form feature: radius_mm,
   *   half_length_mm, tilt_deg and tilt_toward_deg. */
  function renderCapsuleShapeFields(record) {
    ["radius_mm", "half_length_mm", "tilt_deg", "tilt_toward_deg"].forEach(function (key) {
      addNumberField(key, record[key], function (v) {
        updateSelectedRecord(function (r) { r[key] = v; return r; });
      });
    });
  }

  /** \brief The feature panel. Common rows: look (capsule form: rock or crystal; cliff form:
   *   cliff, disabled; blocks form: all three), seed (empty = the bake's default, the feature's
   *   index, shown as the placeholder "index"; any other text is stored as a number and a
   *   non-integer is reported by Check), mirror and the three colours (shown in the look colour
   *   while unset; unset stays null until a colour is picked). Then by form: capsule -- centre
   *   x, y, z, the capsule shape fields and ground_relative; cliff -- half_width_mm, z bottom,
   *   z top and an x/y pair per point; blocks -- a line "<n> blocks; edit them in the
   *   manifest". */
  function renderFeaturePanel(record) {
    var looks = record.form === "capsule" ? ["rock", "crystal"]
      : record.form === "cliff" ? ["cliff"] : ["rock", "cliff", "crystal"];
    var lookSelect = addSelectField("look", looks, record.look, function (v) {
      updateSelectedRecord(function (r) { r.look = v; return r; });
    });
    if (record.form === "cliff") lookSelect.disabled = true;

    var seedInput = document.createElement("input");
    seedInput.type = "number";
    seedInput.step = "1";
    seedInput.placeholder = "index";
    seedInput.value = record.seed === null || record.seed === undefined ? "" : String(record.seed);
    seedInput.addEventListener("change", function () {
      var text = seedInput.value.trim();
      var seed = text === "" ? null : Number(text);
      updateSelectedRecord(function (r) { r.seed = seed; return r; });
    });
    addField("seed", seedInput);

    addCheckboxField("mirror", record.mirror, function (v) { updateSelectedRecord(function (r) { r.mirror = v; return r; }); });
    var lookRgb = Editor.views.LOOK_COLORS[record.look] || Editor.views.LOOK_COLORS.rock;
    var lookColor = [lookRgb[0], lookRgb[1], lookRgb[2], 1];
    ["fill_color", "grid_color", "outline_color"].forEach(function (key) {
      addColorField(key, record[key], lookColor, function (v) {
        updateSelectedRecord(function (r) { r[key] = v; return r; });
      });
    });

    if (record.form === "capsule") {
      ["center x", "center y", "center z"].forEach(function (label, i) {
        addNumberField(label, record.center_mm[i], function (v) {
          updateSelectedRecord(function (r) {
            var c = r.center_mm.slice();
            c[i] = v;
            r.center_mm = c;
            return r;
          });
        });
      });
      renderCapsuleShapeFields(record);
      addCheckboxField("ground_relative", record.ground_relative, function (v) {
        updateSelectedRecord(function (r) { r.ground_relative = v; return r; });
      });
    } else if (record.form === "cliff") {
      addNumberField("half_width_mm", record.half_width_mm, function (v) {
        updateSelectedRecord(function (r) { r.half_width_mm = v; return r; });
      });
      ["z bottom", "z top"].forEach(function (label, i) {
        addNumberField(label, record.z_mm[i], function (v) {
          updateSelectedRecord(function (r) {
            var z = r.z_mm.slice();
            z[i] = v;
            r.z_mm = z;
            return r;
          });
        });
      });
      record.points_mm.forEach(function (p, i) {
        [0, 1].forEach(function (axis) {
          addNumberField("vertex " + i + (axis === 0 ? " x" : " y"), p[axis], function (v) {
            updateSelectedRecord(function (r) {
              var pts = r.points_mm.map(function (q) { return q.slice(); });
              pts[i][axis] = v;
              r.points_mm = pts;
              return r;
            });
          });
        });
      });
    } else {
      var note = document.createElement("div");
      note.textContent = record.blocks.length + " blocks; edit them in the manifest";
      dom.propertyPanel.appendChild(note);
    }
  }

  function renderRegionPanel(record) {
    addSelectField("sign", ["void", "solid"], record.sign, function (v) { updateSelectedRecord(function (r) { r.sign = v; return r; }); });
    addSelectField("extent", ["layer_gap", "layer_offset", "z_span"], record.extent, function (v) {
      updateSelectedRecord(function (r) { r.extent = v; return r; });
    });
    addNumberField("base_layer", record.base_layer, function (v) {
      updateSelectedRecord(function (r) { r.base_layer = Math.round(v); return r; });
    });
    if (record.extent !== "layer_gap") {
      addNumberField("z_min_mm", record.z_min_mm, function (v) { updateSelectedRecord(function (r) { r.z_min_mm = v; return r; }); });
      addNumberField("z_max_mm", record.z_max_mm, function (v) { updateSelectedRecord(function (r) { r.z_max_mm = v; return r; }); });
    }
    addCheckboxField("mirror", record.mirror, function (v) { updateSelectedRecord(function (r) { r.mirror = v; return r; }); });
    var styled = !!(record.fill_color || record.grid_color || record.outline_color);
    addCheckboxField("styled", styled, function (v) {
      updateSelectedRecord(function (r) {
        r.fill_color = v ? Editor.model.DEFAULT_STRUCTURE_FILL_COLOR.slice() : null;
        r.grid_color = null;
        r.outline_color = null;
        return r;
      });
    });
    if (styled) {
      addColorField("fill_color", record.fill_color, Editor.model.DEFAULT_STRUCTURE_FILL_COLOR, function (v) {
        updateSelectedRecord(function (r) { r.fill_color = v; return r; });
      });
      addColorField("grid_color", record.grid_color, Editor.model.DEFAULT_STRUCTURE_GRID_COLOR, function (v) {
        updateSelectedRecord(function (r) { r.grid_color = v; return r; });
      });
      addColorField("outline_color", record.outline_color, Editor.model.DEFAULT_STRUCTURE_OUTLINE_COLOR, function (v) {
        updateSelectedRecord(function (r) { r.outline_color = v; return r; });
      });
    }
    renderShapeFields(record);
  }

  /** \brief The "<i>: <name>" select label for zone `i`, or `unlinkedLabel` for unlinked. */
  function zoneLinkLabel(index, model, unlinkedLabel) {
    if (index === null || index === undefined) return unlinkedLabel;
    var zone = model.zones[index];
    return index + ": " + (zone ? zone.name : "?");
  }

  /** \brief The "zone" select of a spawn zone or an objective: `unlinkedLabel` (sets the record's
   *   `zone` to null), then every zone of the model (sets its index). */
  function renderZoneLinkField(record, unlinkedLabel) {
    var options = [unlinkedLabel].concat(state.model.zones.map(function (z, i) {
      return zoneLinkLabel(i, state.model, unlinkedLabel);
    }));
    addSelectField("zone", options, zoneLinkLabel(record.zone, state.model, unlinkedLabel), function (v) {
      updateSelectedRecord(function (r) {
        r.zone = v === unlinkedLabel ? null : parseInt(v, 10);
        return r;
      });
    });
  }

  function renderZonePanel(record) {
    renderZoneLinkField(record, "(play field)");
    var teamLabel = record.zone === null || record.zone === undefined ? "team" : "team (0 = zone owner)";
    addNumberField(teamLabel, record.team, function (v) { updateSelectedRecord(function (r) { r.team = Math.round(v); return r; }); });
    addCheckboxField("mirror", record.mirror, function (v) { updateSelectedRecord(function (r) { r.mirror = v; return r; }); });
    renderZSpanFields(record);
    renderShapeFields(record);
  }

  /** \brief The optional vertical span of a zone or spawn zone: a "z span" checkbox (checking it
   *   seeds [0, 10000] mm; unchecking clears `z_span_mm` to null) and, while set, its `min` and
   *   `max` number fields in mm. */
  function renderZSpanFields(record) {
    addCheckboxField("z span", !!record.z_span_mm, function (v) {
      updateSelectedRecord(function (r) { r.z_span_mm = v ? [0, 10000] : null; return r; });
    });
    if (!record.z_span_mm) return;
    ["min", "max"].forEach(function (label, i) {
      addNumberField(label, record.z_span_mm[i], function (v) {
        updateSelectedRecord(function (r) {
          var span = r.z_span_mm.slice();
          span[i] = v;
          r.z_span_mm = span;
          return r;
        });
      });
    });
  }

  /** \brief The property panel for a zone (world/spawn_zone.hpp's MapZone): name, kind
   *   (capture/course/flag), owner, the optional z span, a polygon<->circle shape toggle (Editor.geometry.circleFromPolygon/polygonFromCircle), then
   *   the shape's own fields. */
  function renderCaptureZonePanel(record) {
    var nameInput = document.createElement("input");
    nameInput.type = "text";
    nameInput.value = record.name;
    nameInput.addEventListener("change", function () {
      updateSelectedRecord(function (r) { r.name = nameInput.value; return r; });
    });
    addField("name", nameInput);
    addSelectField("kind", ["capture", "course", "flag"], record.kind, function (v) {
      updateSelectedRecord(function (r) { r.kind = v; return r; });
    });
    addNumberField("owner", record.owner, function (v) { updateSelectedRecord(function (r) { r.owner = Math.round(v); return r; }); });
    renderZSpanFields(record);
    addSelectField("shape", ["polygon", "circle"], record.shape === "circle" ? "circle" : "polygon", function (v) {
      updateSelectedRecord(function (r) {
        if (v === "circle" && r.shape !== "circle") return Editor.geometry.circleFromPolygon(r);
        if (v === "polygon" && r.shape !== "polygon") return Editor.geometry.polygonFromCircle(r);
        return r;
      });
    });
    renderShapeFields(record);
  }

  function renderObjectivePanel(record) {
    renderZoneLinkField(record, "(no zone)");
    addNumberField("team", record.team, function (v) { updateSelectedRecord(function (r) { r.team = Math.round(v); return r; }); });
    ["x", "y", "z"].forEach(function (axis, i) {
      addNumberField("position " + axis, record.position_mm[i], function (v) {
        updateSelectedRecord(function (r) {
          var p = r.position_mm.slice();
          p[i] = v;
          r.position_mm = p;
          return r;
        });
      });
    });
  }

  function updateLayerField(field, value) {
    var index = state.model.editor.activeLayer;
    commitChange(function (model) {
      var layers = model.layers.slice();
      layers[index] = Object.assign({}, layers[index], mkObj(field, value));
      return Object.assign({}, model, { layers: layers });
    });
  }

  /** \brief The first "layer<N>.png", N counting up from the number of layers, that neither a
   *   layer of `model` nor a file of its otherFiles has. */
  function freeLayerImageName(model) {
    var taken = function (name) {
      return Object.prototype.hasOwnProperty.call(model.otherFiles, name) ||
        model.layers.some(function (layer) { return layer.heightmapName === name; });
    };
    var n = model.layers.length;
    while (taken("layer" + n + ".png")) n += 1;
    return "layer" + n + ".png";
  }

  /** \brief Adds an unbounded copy of the top layer 5000 mm above it, without its colours, under an
   *   image name no layer and no other file of the map has. */
  function addLayerAbove() {
    commitChange(function (model) {
      var top = model.layers[model.layers.length - 1];
      var newLayer = Object.assign({}, top, {
        samples: new Uint16Array(top.samples),
        bounded: false,
        zZeroMm: top.zZeroMm + 5000,
        heightmapName: freeLayerImageName(model),
        fillColor: null,
        gridColor: null,
        heightLineColor: null,
      });
      return Object.assign({}, model, { layers: model.layers.concat([newLayer]) });
    });
  }

  function removeTopLayer() {
    commitChange(function (model) {
      if (model.layers.length <= 1) return model;
      var layers = model.layers.slice(0, -1);
      var activeLayer = Math.min(model.editor.activeLayer, layers.length - 1);
      return Object.assign({}, model, { layers: layers, editor: Object.assign({}, model.editor, { activeLayer: activeLayer }) });
    });
  }

  function applyResize() {
    var newW = state.pendingResizeWidth || state.model.layers[0].width;
    var newH = state.pendingResizeHeight || state.model.layers[0].height;
    var mode = state.resizeMode || "resample";
    commitChange(function (model) {
      var layers = model.layers.map(function (layer) {
        var result = mode === "resample" ? Editor.brushes.resample(layer, newW, newH) : Editor.brushes.cropPad(layer, newW, newH);
        return Object.assign({}, layer, { samples: result.samples, width: newW, height: newH });
      });
      return Object.assign({}, model, { layers: layers });
    });
  }

  function renderMapPanel() {
    addHeading("map");
    var nameInput = document.createElement("input");
    nameInput.type = "text";
    nameInput.value = state.model.name;
    nameInput.addEventListener("change", function () {
      commitChange(function (model) { return Object.assign({}, model, { name: nameInput.value }); });
    });
    addField("name", nameInput);

    addNumberField("cell_size_mm", state.model.cellSizeMm, function (v) {
      commitChange(function (model) { return Object.assign({}, model, { cellSizeMm: Math.round(v) }); });
    });

    addSelectField(
      "mirror", ["none", "n", "e", "s", "w", "ne", "nw", "se", "sw"], state.model.mirror,
      function (v) { commitChange(function (model) { return Object.assign({}, model, { mirror: v }); }); });
    addCheckboxField("flip_x", state.model.flipX, function (v) {
      commitChange(function (model) { return Object.assign({}, model, { flipX: v }); });
    });
    addSelectField(
      "rotate_quarter_turns", ["0", "1", "2", "3"], String(state.model.rotateQuarterTurns),
      function (v) {
        commitChange(function (model) {
          return Object.assign({}, model, { rotateQuarterTurns: parseInt(v, 10) });
        });
      });

    var equirectInput = document.createElement("input");
    equirectInput.type = "text";
    equirectInput.value = state.model.skybox ? state.model.skybox.equirect : "";
    equirectInput.addEventListener("change", function () {
      commitChange(function (model) {
        if (!equirectInput.value) return Object.assign({}, model, { skybox: null });
        var skybox = Object.assign(
          { equirect: "", face_size: 512, yaw_deg: 0 }, model.skybox, { equirect: equirectInput.value });
        return Object.assign({}, model, { skybox: skybox });
      });
    });
    addField("skybox equirect", equirectInput);
    if (state.model.skybox) {
      addNumberField("skybox face_size", state.model.skybox.face_size || 512, function (v) {
        commitChange(function (model) {
          return Object.assign({}, model, { skybox: Object.assign({}, model.skybox, { face_size: Math.round(v) }) });
        });
      });
      addNumberField("skybox yaw_deg", state.model.skybox.yaw_deg || 0, function (v) {
        commitChange(function (model) {
          return Object.assign({}, model, { skybox: Object.assign({}, model.skybox, { yaw_deg: v }) });
        });
      });
      // skybox.stars level 0..1 (world/map_compile_lib.hpp SkyboxSource): written as no key at 1,
      // false at 0 and the number otherwise; true reads as 1.
      var stars = state.model.skybox.stars;
      addNumberField("skybox stars", stars === false ? 0 : (typeof stars === "number" ? stars : 1), function (v) {
        if (!isFinite(v)) return;
        var level = Math.min(1, Math.max(0, v));
        commitChange(function (model) {
          var skybox = Object.assign({}, model.skybox);
          if (level === 1) delete skybox.stars;
          else if (level === 0) skybox.stars = false;
          else skybox.stars = level;
          return Object.assign({}, model, { skybox: skybox });
        });
      });
    }

    addColorField("bounds color", state.model.boundsColor, Editor.model.DEFAULT_BOUNDS_COLOR, function (v) {
      commitChange(function (model) { return Object.assign({}, model, { boundsColor: v }); });
    });
    addColorField(
      "structure fill", state.model.structureFillColor, Editor.model.DEFAULT_STRUCTURE_FILL_COLOR,
      function (v) {
        commitChange(function (model) { return Object.assign({}, model, { structureFillColor: v }); });
      });
    addColorField(
      "structure grid", state.model.structureGridColor, Editor.model.DEFAULT_STRUCTURE_GRID_COLOR,
      function (v) {
        commitChange(function (model) { return Object.assign({}, model, { structureGridColor: v }); });
      });
    addColorField(
      "structure outline", state.model.structureOutlineColor,
      Editor.model.DEFAULT_STRUCTURE_OUTLINE_COLOR, function (v) {
        commitChange(function (model) {
          return Object.assign({}, model, { structureOutlineColor: v });
        });
      });
    var boundsSpacing = state.model.boundsGridSpacingMm === null || state.model.boundsGridSpacingMm === undefined
      ? Editor.model.DEFAULT_BOUNDS_GRID_SPACING_MM
      : state.model.boundsGridSpacingMm;
    addNumberField("bounds grid_spacing_mm", boundsSpacing, function (v) {
      commitChange(function (model) { return Object.assign({}, model, { boundsGridSpacingMm: v }); });
    });

    var layerOptions = state.model.layers.map(function (_, i) { return String(i); });
    addSelectField("active layer", layerOptions, String(state.model.editor.activeLayer), function (v) {
      commitChange(function (model) {
        return Object.assign({}, model, { editor: Object.assign({}, model.editor, { activeLayer: parseInt(v, 10) }) });
      });
    });

    var activeLayer = state.model.layers[state.model.editor.activeLayer];
    addNumberField("layer z_zero_mm", activeLayer.zZeroMm, function (v) { updateLayerField("zZeroMm", v); });
    addNumberField("layer z_step_mm", activeLayer.zStepMm, function (v) { updateLayerField("zStepMm", v); });
    if (state.model.editor.activeLayer % 2 === 1) {
      addCheckboxField("bounded (pair exists only inside its solid layer_gap regions)", activeLayer.bounded === true, function (v) {
        updateLayerField("bounded", v);
      });
    }
    addColorField("fill_color", activeLayer.fillColor, Editor.model.DEFAULT_FILL_COLOR, function (v) { updateLayerField("fillColor", v); });
    addColorField("grid_color", activeLayer.gridColor, Editor.model.DEFAULT_GRID_COLOR, function (v) { updateLayerField("gridColor", v); });
    addColorField("height_line_color", activeLayer.heightLineColor, Editor.model.DEFAULT_HEIGHT_LINE_COLOR, function (v) {
      updateLayerField("heightLineColor", v);
    });

    addButton("add layer above", addLayerAbove);
    if (state.model.layers.length > 1) addButton("remove top layer", removeTopLayer);

    addSelectField("resize mode", ["resample", "cropPad"], state.resizeMode, function (v) { state.resizeMode = v; });
    addNumberField("new width", activeLayer.width, function (v) { state.pendingResizeWidth = Math.round(v); });
    addNumberField("new height", activeLayer.height, function (v) { state.pendingResizeHeight = Math.round(v); });
    addButton("apply resize", applyResize);

    addNumberField("brush radius (cells)", state.brush.radiusCells, function (v) { state.brush.radiusCells = v; });
    addNumberField("brush raise/lower strength (mm)", state.brush.raiseLowerStrengthMm, function (v) {
      state.brush.raiseLowerStrengthMm = v;
    });
    addNumberField("brush smooth strength (0..1)", state.brush.smoothStrength01, function (v) { state.brush.smoothStrength01 = v; });
  }

  function renderPropertyPanel() {
    clearPanel();
    if (!state.model) return;
    var record = currentRecord();
    if (!state.selection || !record) {
      renderMapPanel();
      return;
    }
    addHeading(state.selection.kind + " " + state.selection.index);
    if (state.selection.kind === "structure") renderStructurePanel(record);
    else if (state.selection.kind === "region") renderRegionPanel(record);
    else if (state.selection.kind === "spawnZone") renderZonePanel(record);
    else if (state.selection.kind === "zone") renderCaptureZonePanel(record);
    else if (state.selection.kind === "objective") renderObjectivePanel(record);
    else if (state.selection.kind === "feature") renderFeaturePanel(record);
  }

  /** \brief Rebuilds the property panel from current state. The one place that does -- render()
   *   (called from every pointer-move) never calls this, so a field being typed into keeps focus
   *   while the mouse moves over the plan; every place a mutation, selection change or tool
   *   switch happens calls this explicitly instead. */
  function refreshPanel() {
    renderPropertyPanel();
  }

  // --- toolbar / file I/O ------------------------------------------------------------

  /** \brief Returns the section views' height window to the automatic fit and redraws. */
  function fitHeight() {
    state.zWindow.manual = false;
    render();
  }

  /** \brief Points the views at the current model: its cell size, the plan view centred on the
   *   world origin (zoom kept) and the automatic height window. No-op without a layer. */
  function fitView() {
    if (!state.model || !state.model.layers.length) return;
    state.view.cellMm = state.model.cellSizeMm;
    state.sectionViews.x.cellMm = state.model.cellSizeMm;
    state.sectionViews.y.cellMm = state.model.cellSizeMm;
    state.view.panXMm = 0;
    state.view.panYMm = 0;
    state.zWindow.manual = false;
  }

  /** \brief Loads `entries` (a map's files, {name: Uint8Array}) into state.model, resetting
   *   undo/redo/selection and fitting the view, the shared tail of openFile and openFromServer.
   *   `label`, when given, is appended in parentheses to the status line (openFromServer's
   *   "maps/<name>_source"); omitted for openFile, whose map has no folder. Returns the promise so
   *   callers attach their own "open failed: ..." catch. */
  function showEntries(entries, label) {
    return Editor.model.fromBundle(entries).then(function (model) {
      state.model = model;
      state.cleanModel = model;
      state.mapNumber += 1;
      state.undoStack = [];
      state.redoStack = [];
      state.selection = null;
      state.selectedVertexIndex = null;
      fitView();
      var layer0 = model.layers[0];
      var summary = (model.name || model.manifestFileName) + ": " + model.layers.length +
        " layers, " + layer0.width + "x" + layer0.height;
      setStatus(label ? summary + " (" + label + ")" : summary);
      render();
      refreshPanel();
    });
  }

  function openFile(file) {
    file.arrayBuffer().then(function (buf) {
      return Editor.zip.read(new Uint8Array(buf));
    }).then(function (entries) {
      return showEntries(entries);
    }).catch(function (err) {
      setStatus("open failed: " + err.message);
    });
  }

  /** \brief Opens the map named `name` from the configure server: fetches its files and loads
   *   them exactly as openFile does, replacing the open map. It asks nothing: the caller has asked
   *   before (mayDiscardEdits). */
  // ISSUE 26-12-22-22 An edit made while a chosen map is still loading is lost without a question
  function openFromServer(name) {
    Editor.server.fetchFiles(name).then(function (entries) {
      return showEntries(entries, "maps/" + name + "_source");
    }).catch(function (err) {
      setStatus("open failed: " + err.message);
    });
  }

  function manifestStem(model) {
    var name = model.manifestFileName || (model.name ? model.name + ".json" : "map.json");
    return name.slice(-5) === ".json" ? name.slice(0, -5) : name;
  }

  /** \brief Repopulates #mapSelect from the server's map list, keeping the current selection when
   *   it is still listed. Must only be called when Editor.server.available(). */
  function refreshMapList() {
    return Editor.server.listMaps().then(function (names) {
      var current = dom.mapSelect.value;
      while (dom.mapSelect.options.length > 1) dom.mapSelect.remove(1);
      names.forEach(function (name) {
        var option = document.createElement("option");
        option.value = name;
        option.textContent = name;
        dom.mapSelect.appendChild(option);
      });
      if (names.indexOf(current) !== -1) dom.mapSelect.value = current;
    }).catch(function (err) {
      setStatus("map list failed: " + err.message);
    });
  }

  /** \brief Offers `entries` ({name: Uint8Array}) as the download <stem>.unbmap. Rejects when the
   *   zip cannot be written. */
  function download(stem, entries) {
    var names = Object.keys(entries).sort();
    return Editor.zip.write(names.map(function (name) {
      return { name: name, bytes: entries[name] };
    })).then(function (bytes) {
      var blob = new Blob([bytes], { type: "application/octet-stream" });
      var url = URL.createObjectURL(blob);
      var a = document.createElement("a");
      a.href = url;
      a.download = stem + ".unbmap";
      document.body.appendChild(a);
      a.click();
      document.body.removeChild(a);
      URL.revokeObjectURL(url);
      setStatus("saved " + a.download);
    });
  }

  /** \brief Whether the open map differs from the one last opened, created or saved: false without
   *   a map and after every edit since was undone. Moving the observer and choosing the active
   *   layer are edits too (editor.json holds them). */
  function hasUnsavedEdits() {
    return !!state.model && state.model !== state.cleanModel;
  }

  /** \brief Whether the caller may drop the open map: true without unsaved edits (hasUnsavedEdits),
   *   otherwise the user's answer to confirm(question). Changes nothing itself. */
  function mayDiscardEdits(question) {
    return !hasUnsavedEdits() || window.confirm(question);
  }

  /** \brief Counts the open map as saved without saving it, for a page that has already asked and
   *   is about to unload: hasUnsavedEdits() is false until the next edit. Does nothing without a
   *   map. */
  function discardEdits() {
    state.cleanModel = state.model;
  }

  /** \brief Saves the open map: with a server, into its source folder there; without one, as a
   *   .unbmap download. Reports the outcome on the status line; does nothing without a map. Once
   *   the save or download succeeded, the map as it was at the call counts as saved
   *   (hasUnsavedEdits); an edit made meanwhile stays unsaved. When another map was opened or
   *   made meanwhile, the save leaves what counts as saved alone. */
  function save() {
    if (!state.model) return;
    var stem = manifestStem(state.model);
    if (Editor.server.available() && !MAP_NAME_RE.test(stem)) {
      setStatus("save failed: map name must match [a-z0-9_]+ (set name in the map panel)");
      return;
    }
    var written = state.model;
    var mapNumber = state.mapNumber;
    var markSaved = function () {
      if (state.mapNumber === mapNumber) state.cleanModel = written;
    };
    Editor.model.toBundle(written).then(function (entries) {
      if (!Editor.server.available()) return download(stem, entries).then(markSaved);
      return Editor.server.putFiles(stem, entries).then(function (result) {
        markSaved();
        setStatus("saved " + result.dir + " (" + result.written + " files) — Bake to rebuild");
        return refreshMapList();
      });
    }).catch(function (err) {
      setStatus("save failed: " + err.message);
    });
  }

  /** \brief Polls Editor.server.bakeStatus() every BAKE_POLL_MS while the bake of `stem` is
   *   "running" (the server reports "running" before it answers the bake request); on "done"
   *   reports the outcome on the status line (the output's tail to console.error on failure), on
   *   any other state stops and reports that state; either way re-enables #bakeButton. */
  function pollBake(stem) {
    Editor.server.bakeStatus().then(function (status) {
      if (status.state === "running") {
        window.setTimeout(function () { pollBake(stem); }, BAKE_POLL_MS);
        return;
      }
      dom.bakeButton.disabled = false;
      if (status.state !== "done") {
        setStatus("bake status: unexpected state \"" + status.state + "\"");
        return;
      }
      if (status.exitCode === 0) {
        setStatus("bake ok: " + stem + " — start a new game to play it");
      } else {
        var lines = status.tail ? status.tail.split("\n") : [];
        var lastLine = lines.length ? lines[lines.length - 1] : "";
        setStatus("bake failed (exit " + status.exitCode + "): " + lastLine);
        console.error(status.tail);
      }
    }).catch(function (err) {
      dom.bakeButton.disabled = false;
      setStatus("bake status failed: " + err.message);
    });
  }

  /** \brief Has the server bake the on-disk maps/<name>_source, not the in-memory model -- Save
   *   first if the edit should be included. Disables #bakeButton until the bake (or its
   *   rejection) resolves. */
  function bake() {
    if (!state.model || !Editor.server.available()) return;
    var stem = manifestStem(state.model);
    dom.bakeButton.disabled = true;
    setStatus("baking " + stem + "…");
    Editor.server.startBake(stem).then(function () {
      pollBake(stem);
    }).catch(function (err) {
      dom.bakeButton.disabled = false;
      setStatus(err.message === "bake already running" ? "bake already running" :
        "bake failed to start: " + err.message);
    });
  }

  /** \brief Replaces the open map by an empty one-layer map of the size and cell size the user
   *   types into three prompts. With unsaved edits it first asks NEW_QUESTION; on "no" no prompt
   *   appears and the map stays. A cancelled or non-numeric or zero answer to any prompt keeps the
   *   map too (after all three prompts were shown). The new map counts as saved. */
  function createNew() {
    if (!mayDiscardEdits(NEW_QUESTION)) return;
    var width = parseInt(window.prompt("grid width (cells)", "64"), 10);
    var height = parseInt(window.prompt("grid height (cells)", "64"), 10);
    var cellSizeMm = parseInt(window.prompt("cell_size_mm", "1000"), 10);
    if (!width || !height || !cellSizeMm) return;
    var samples = new Uint16Array(width * height);
    state.model = {
      name: "", manifestFileName: "map.json", cellSizeMm: cellSizeMm, mirror: "none", flipX: false, rotateQuarterTurns: 0,
      layers: [{
        heightmapName: "layer0.png", width: width, height: height, samples: samples,
        zZeroMm: 0, zStepMm: 1, bounded: false, fillColor: null, gridColor: null, heightLineColor: null,
      }],
      structures: [], features: [], regions: [], zones: [], spawnZones: [], objectives: [],
      skybox: null, playBounds: null, boundsColor: null, boundsGridSpacingMm: null,
      structureFillColor: null, structureGridColor: null, structureOutlineColor: null,
      extra: {}, otherFiles: {},
      editor: { observerMm: null, activeLayer: 0, planZoom: 8 },
    };
    state.cleanModel = state.model;
    state.mapNumber += 1;
    state.undoStack = [];
    state.redoStack = [];
    state.selection = null;
    state.selectedVertexIndex = null;
    fitView();
    setStatus("new map: " + width + "x" + height);
    render();
    refreshPanel();
  }

  function runCheck() {
    if (!state.model) return;
    var findings = Editor.model.validate(state.model);
    setStatus(findings.length ? findings.join("; ") : "check: ok");
  }

  // --- rendering / input wiring ------------------------------------------------------

  /** Per-layer {zZeroMm, zStepMm, min, max} keyed by the layer's samples array: a brush stroke
   *   replaces only the stroked layer's samples, so the others are not rescanned. */
  var layerMinMaxCache = new WeakMap();

  function layerMinMax(layer) {
    var cached = layerMinMaxCache.get(layer.samples);
    if (cached && cached.zZeroMm === layer.zZeroMm && cached.zStepMm === layer.zStepMm) return cached;
    var min = Infinity;
    var max = -Infinity;
    for (var i = 0; i < layer.samples.length; i += 1) {
      var z = layer.zZeroMm + layer.samples[i] * layer.zStepMm;
      if (z < min) min = z;
      if (z > max) max = z;
    }
    var entry = { zZeroMm: layer.zZeroMm, zStepMm: layer.zStepMm, min: min, max: max };
    layerMinMaxCache.set(layer.samples, entry);
    return entry;
  }

  function terrainMinMax(model) {
    var min = Infinity;
    var max = -Infinity;
    model.layers.forEach(function (layer) {
      var layerRange = layerMinMax(layer);
      if (layerRange.min < min) min = layerRange.min;
      if (layerRange.max > max) max = layerRange.max;
    });
    if (!isFinite(min) || !isFinite(max)) {
      min = 0;
      max = 0;
    }
    return { min: min, max: max };
  }

  /** \brief Writes the shared height window (state.zWindow) into both section views, each over its
   *   own pixel height.
   *  \detail Unless the window is manual it is first set to the automatic fit, the terrain's
   *   min..max height plus 20%. The fit is recomputed only when the layer set (array identity) or
   *   the observer position has changed since the last call; the recompute rescans only layers
   *   whose samples changed (terrainMinMax). */
  function updateSectionZFit() {
    if (!state.model) return;
    var layersChanged = state.sectionZFitLayers !== state.model.layers;
    var observerChanged = state.sectionZFitObserver !== state.model.editor.observerMm;
    if (layersChanged || observerChanged || !state.sectionZFitCache) {
      var minMax = terrainMinMax(state.model);
      state.sectionZFitCache = Editor.viewsync.autoZWindow(minMax.min, minMax.max);
      state.sectionZFitLayers = state.model.layers;
      state.sectionZFitObserver = state.model.editor.observerMm;
    }
    if (!state.zWindow.manual) state.zWindow = Object.assign({}, state.sectionZFitCache);
    ["x", "y"].forEach(function (axis) {
      var view = state.sectionViews[axis];
      Object.assign(view, Editor.viewsync.cutHeight(state.zWindow, view.height));
    });
  }

  function highlightTool() {
    Array.prototype.forEach.call(dom.toolButtons, function (button) {
      button.classList.toggle("active", button.getAttribute("data-tool") === state.tool);
    });
  }

  function render() {
    if (!dom.planCanvas) return;
    state.view.width = dom.planCanvas.width;
    state.view.height = dom.planCanvas.height;
    if (state.model) {
      Editor.views.drawPlan(dom.planCanvas.getContext("2d"), state.view, state.model, {
        selection: state.selection,
        selectedVertexIndex: state.selectedVertexIndex,
        pointerWorldMm: state.pointerWorldMm,
        brushRadiusCells: state.brush.radiusCells,
        brushActive: state.tool === "raise" || state.tool === "lower" || state.tool === "smooth",
        polygonDraft: state.polygonDraft,
        rectDraft: state.rectDraft,
        wallDraft: state.wallDraft,
      });
      state.sectionViews.x.width = dom.sectionXCanvas.width;
      state.sectionViews.x.height = dom.sectionXCanvas.height;
      state.sectionViews.y.width = dom.sectionYCanvas.width;
      state.sectionViews.y.height = dom.sectionYCanvas.height;
      Object.assign(
        state.sectionViews.x, Editor.viewsync.cutAlong(state.view, "x", dom.sectionXCanvas.width));
      Object.assign(
        state.sectionViews.y, Editor.viewsync.cutAlong(state.view, "y", dom.sectionYCanvas.width));
      updateSectionZFit();
      var sectionsVisible = state.model.editor.observerMm ? "visible" : "hidden";
      dom.sectionXCanvas.style.visibility = sectionsVisible;
      dom.sectionYCanvas.style.visibility = sectionsVisible;
      if (state.model.editor.observerMm) {
        Editor.views.drawSection(
          dom.sectionXCanvas.getContext("2d"), state.sectionViews.x, state.model, "x", state.selection);
        Editor.views.drawSection(
          dom.sectionYCanvas.getContext("2d"), state.sectionViews.y, state.model, "y", state.selection);
      }
    }
  }

  /** \brief The keyboard-nudge step: one grid cell, or a tenth of one while Alt is held. */
  function nudgeStepMm(altHeld) {
    return altHeld ? state.model.cellSizeMm / 10 : state.model.cellSizeMm;
  }

  /** \brief Moves the current selection by (dx, dy, dz) mm (Editor.geometry.moveRecordBy) as one
   *   undo step, then refreshes the panel. No-op without a selection. */
  function nudgeMove(dx, dy, dz) {
    if (!state.selection) return;
    var kind = state.selection.kind;
    var arrayName = arrayNameForKind(kind);
    commitChange(function (model) {
      var array = model[arrayName].slice();
      array[state.selection.index] = Editor.geometry.moveRecordBy(array[state.selection.index], kind, dx, dy, dz);
      return Object.assign({}, model, mkObj(arrayName, array));
    });
  }

  /** \brief Resizes the current selection along `axis` by `deltaMm` (Editor.geometry.resizeRecordBy)
   *   as one undo step; a shape with no size on that axis sets the status line instead of
   *   committing. No-op without a selection. */
  function nudgeResize(axis, deltaMm) {
    if (!state.selection) return;
    var kind = state.selection.kind;
    var arrayName = arrayNameForKind(kind);
    var record = state.model[arrayName][state.selection.index];
    var resized = Editor.geometry.resizeRecordBy(record, axis, deltaMm);
    if (resized === null) {
      setStatus("cannot resize this shape with keys");
      return;
    }
    commitChange(function (model) {
      var array = model[arrayName].slice();
      array[state.selection.index] = resized;
      return Object.assign({}, model, mkObj(arrayName, array));
    });
  }

  /** \brief Arrow-key nudges (Design B5) on the current selection: plain arrows move one cell in
   *   x/y (north-up: Up = +y); Shift+arrow grows/shrinks the size in that dimension; Ctrl+Up/Down
   *   move in z; Ctrl+Shift+Up/Down grow/shrink the z size; Alt makes the step a tenth of a cell.
   *   Each key press is one undo step. Returns false when the key was not an arrow (the caller
   *   falls back to tool shortcuts). */
  function handleNudgeKey(evt) {
    if (evt.key !== "ArrowUp" && evt.key !== "ArrowDown" && evt.key !== "ArrowLeft" &&
        evt.key !== "ArrowRight") {
      return false;
    }
    if (!state.selection) return false;
    evt.preventDefault();
    var stepMm = nudgeStepMm(evt.altKey);

    if (evt.ctrlKey && evt.shiftKey) {
      if (evt.key === "ArrowUp") nudgeResize("z", stepMm);
      else if (evt.key === "ArrowDown") nudgeResize("z", -stepMm);
      return true;
    }
    if (evt.ctrlKey) {
      if (evt.key === "ArrowUp") nudgeMove(0, 0, stepMm);
      else if (evt.key === "ArrowDown") nudgeMove(0, 0, -stepMm);
      return true;
    }
    if (evt.shiftKey) {
      if (evt.key === "ArrowRight") nudgeResize("x", stepMm);
      else if (evt.key === "ArrowLeft") nudgeResize("x", -stepMm);
      else if (evt.key === "ArrowUp") nudgeResize("y", stepMm);
      else if (evt.key === "ArrowDown") nudgeResize("y", -stepMm);
      return true;
    }
    if (evt.key === "ArrowLeft") nudgeMove(-stepMm, 0, 0);
    else if (evt.key === "ArrowRight") nudgeMove(stepMm, 0, 0);
    else if (evt.key === "ArrowUp") nudgeMove(0, stepMm, 0);
    else if (evt.key === "ArrowDown") nudgeMove(0, -stepMm, 0);
    return true;
  }

  function onKeyDown(evt) {
    if (evt.target && ["INPUT", "SELECT", "TEXTAREA"].indexOf(evt.target.tagName) !== -1) return;
    if (evt.code === "Space") {
      evt.preventDefault();
      state.spaceHeld = true;
      return;
    }
    if (evt.ctrlKey && evt.key.toLowerCase() === "z") {
      evt.preventDefault();
      if (state.polygonDraft) {
        state.polygonDraft.points.pop();
        if (!state.polygonDraft.points.length) {
          state.polygonDraft = null;
          setStatus("");
        } else {
          setStatus("polygon: " + state.polygonDraft.points.length + " points -- Enter closes, Esc cancels");
        }
        render();
        return;
      }
      undo();
      return;
    }
    if (evt.ctrlKey && evt.key.toLowerCase() === "y") {
      evt.preventDefault();
      redo();
      return;
    }
    if (evt.key === "Delete" || evt.key === "Backspace") {
      deleteSelectionOrVertex();
      return;
    }
    if (evt.key === "Enter" && state.polygonDraft) {
      finishPolygon();
      return;
    }
    if (evt.key === "Escape" && state.polygonDraft) {
      cancelPolygon();
      return;
    }
    if (handleNudgeKey(evt)) return;
    if (evt.ctrlKey || evt.metaKey || evt.altKey) return;
    if (evt.key.toLowerCase() === "h") {
      fitHeight();
      return;
    }
    var tool = KEY_TOOL[evt.key.toLowerCase()];
    if (tool) setTool(tool);
  }

  function onKeyUp(evt) {
    if (evt.code === "Space") state.spaceHeld = false;
  }

  /** \brief The window's beforeunload handler: with unsaved edits (hasUnsavedEdits) it asks the
   *   browser to question the user before the page is left (preventDefault and an empty
   *   returnValue; the browser words the question); without them it does nothing. */
  function onBeforeUnload(evt) {
    if (!hasUnsavedEdits()) return;
    evt.preventDefault();
    evt.returnValue = "";
  }

  /** \brief The #openInput change handler: takes the chosen file, empties the input so the same
   *   file can be chosen again, and opens the file. With unsaved edits it first asks OPEN_QUESTION;
   *   on "no" the file is not read. Does nothing when no file was chosen. */
  function onOpenInputChange() {
    var file = dom.openInput.files[0];
    dom.openInput.value = "";
    if (file && mayDiscardEdits(OPEN_QUESTION)) openFile(file);
  }

  /** \brief The #mapSelect change handler: opens the chosen server map. With unsaved edits it first
   *   asks OPEN_QUESTION; on "no" the dropdown shows again the value last accepted here
   *   (state.mapOption), so choosing the same map again asks again. The empty option opens nothing
   *   and asks nothing, and is accepted as it is. */
  function onMapSelectChange() {
    var name = dom.mapSelect.value;
    if (name && !mayDiscardEdits(OPEN_QUESTION)) {
      dom.mapSelect.value = state.mapOption;
      return;
    }
    state.mapOption = name;
    if (name) openFromServer(name);
  }

  /** \brief Finds the page's elements, wires their events and the window's (keys, pointer and
   *   beforeunload), lists the server's maps when there is a server, and watches the canvases'
   *   sizes. Call once, after the page's elements exist. */
  function init() {
    dom.planCanvas = document.getElementById("planCanvas");
    dom.sectionXCanvas = document.getElementById("sectionXCanvas");
    dom.sectionYCanvas = document.getElementById("sectionYCanvas");
    dom.propertyPanel = document.getElementById("propertyPanel");
    dom.statusLine = document.getElementById("statusLine");
    dom.toolButtons = document.querySelectorAll("[data-tool]");
    dom.openInput = document.getElementById("openInput");
    dom.mapSelect = document.getElementById("mapSelect");
    dom.bakeButton = document.getElementById("bakeButton");

    dom.planCanvas.addEventListener("pointerdown", onPlanPointerDown);
    dom.planCanvas.addEventListener("pointermove", onPlanPointerMove);
    dom.planCanvas.addEventListener("dblclick", onPlanDoubleClick);
    window.addEventListener("pointermove", endReleasedDrags, true);
    window.addEventListener("pointerup", onPointerEnd);
    window.addEventListener("pointercancel", onPointerEnd);
    window.addEventListener("blur", onWindowBlur);
    dom.planCanvas.addEventListener("wheel", onPlanWheel, { passive: false });
    [dom.planCanvas, dom.sectionXCanvas, dom.sectionYCanvas].forEach(function (canvas) {
      canvas.addEventListener("contextmenu", function (evt) { evt.preventDefault(); });
      canvas.addEventListener("mousedown", function (evt) {
        if (evt.button === 1) evt.preventDefault();
      });
    });

    dom.sectionXCanvas.addEventListener("pointerdown", function (evt) { onSectionPointerDown("x", evt); });
    dom.sectionXCanvas.addEventListener("pointermove", function (evt) { onSectionPointerMove("x", evt); });
    dom.sectionYCanvas.addEventListener("pointerdown", function (evt) { onSectionPointerDown("y", evt); });
    dom.sectionYCanvas.addEventListener("pointermove", function (evt) { onSectionPointerMove("y", evt); });
    dom.sectionXCanvas.addEventListener("wheel", function (evt) { onSectionWheel("x", evt); }, { passive: false });
    dom.sectionYCanvas.addEventListener("wheel", function (evt) { onSectionWheel("y", evt); }, { passive: false });

    Array.prototype.forEach.call(dom.toolButtons, function (button) {
      button.addEventListener("click", function () { setTool(button.getAttribute("data-tool")); });
    });

    document.getElementById("openButton").addEventListener("click", function () { dom.openInput.click(); });
    dom.openInput.addEventListener("change", onOpenInputChange);
    document.getElementById("saveButton").addEventListener("click", save);
    document.getElementById("newButton").addEventListener("click", createNew);
    document.getElementById("undoButton").addEventListener("click", undo);
    document.getElementById("redoButton").addEventListener("click", redo);
    document.getElementById("checkButton").addEventListener("click", runCheck);
    document.getElementById("fitHeightButton").addEventListener("click", fitHeight);
    dom.mapSelect.addEventListener("change", onMapSelectChange);
    dom.bakeButton.addEventListener("click", bake);

    window.addEventListener("keydown", onKeyDown);
    window.addEventListener("keyup", onKeyUp);
    window.addEventListener("beforeunload", onBeforeUnload);

    if (Editor.server.available()) refreshMapList();

    highlightTool();
    var canvasSizeObserver = new ResizeObserver(resizeCanvases);
    canvasSizeObserver.observe(dom.planCanvas);
    canvasSizeObserver.observe(dom.sectionXCanvas);
    canvasSizeObserver.observe(dom.sectionYCanvas);
  }

  window.Editor = window.Editor || {};
  window.Editor.app = {
    init: init,
    hasUnsavedEdits: hasUnsavedEdits,
    discardEdits: discardEdits,
  };
})();
