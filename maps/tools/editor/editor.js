/* Editor.app: the browser map editor's application shell
 * (PLAN-map-editor-web.md's "The app") -- toolbar, tool palette, property
 * panel, undo stack, and Open/Save/New wired to Editor.model/brushes/
 * geometry/views. The only file that touches the DOM besides views.js
 * (canvas drawing only). Classic script: attaches Editor.app.
 */
(function () {
  "use strict";

  var KEY_TOOL = {
    v: "select", r: "raise", l: "lower", s: "smooth", b: "box", w: "wedge", a: "arc",
    1: "regionCircle", 2: "regionWall", 3: "regionPolygon",
    4: "zoneCircle", 5: "zoneRectangle", 6: "zonePolygon",
    f: "objective", o: "bounds", x: "observer",
  };

  var HANDLE_TOLERANCE_PX = 8;
  var UNDO_LIMIT = 64;

  var dom = {};
  var state = {
    model: null,
    tool: "select",
    selection: null,
    undoStack: [],
    redoStack: [],
    view: { width: 800, height: 600, panXMm: 0, panYMm: 0, zoom: 8, cellMm: 1000 },
    sectionViews: {
      x: { width: 800, height: 200, panAlongMm: 0, zPanMm: 0, zoom: 8, zZoom: 0.05, cellMm: 1000 },
      y: { width: 800, height: 200, panAlongMm: 0, zPanMm: 0, zoom: 8, zZoom: 0.05, cellMm: 1000 },
    },
    pointerWorldMm: null,
    dragState: null,
    panState: null,
    wallDraft: null,
    polygonDraft: null,
    rectDraft: null,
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

  function setStatus(message) {
    state.statusMessage = message;
    if (dom.statusLine) dom.statusLine.textContent = message;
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
  }

  function undo() {
    if (!state.undoStack.length) return;
    state.redoStack.push(state.model);
    state.model = state.undoStack.pop();
    render();
  }

  function redo() {
    if (!state.redoStack.length) return;
    state.undoStack.push(state.model);
    state.model = state.redoStack.pop();
    render();
  }

  function currentRecord() {
    if (!state.selection || !state.model) return null;
    var m = state.model;
    if (state.selection.kind === "structure") return m.structures[state.selection.index];
    if (state.selection.kind === "region") return m.regions[state.selection.index];
    if (state.selection.kind === "spawnZone") return m.spawnZones[state.selection.index];
    if (state.selection.kind === "objective") return m.objectives[state.selection.index];
    return null;
  }

  function arrayNameForKind(kind) {
    return { structure: "structures", region: "regions", spawnZone: "spawnZones", objective: "objectives" }[kind];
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
  }

  function terrainZAt(x, y) {
    return Editor.model.heightMmAt(state.model.layers[0], state.model.cellSizeMm, x, y);
  }

  // --- selection / hit testing ------------------------------------------------

  function selectableObjects(model) {
    var out = [];
    model.regions.forEach(function (r, i) {
      out.push({ kind: "region", index: i, record: r, aabb: Editor.geometry.regionAabb(r, function (li, x, y) {
        return Editor.model.heightMmAt(model.layers[li] || model.layers[0], model.cellSizeMm, x, y);
      }) });
    });
    model.spawnZones.forEach(function (z, i) {
      out.push({ kind: "spawnZone", index: i, record: z, aabb: Editor.geometry.zoneAabb(z, function (x, y) {
        return Editor.model.heightMmAt(model.layers[0], model.cellSizeMm, x, y);
      }) });
    });
    model.structures.forEach(function (s, i) {
      out.push({ kind: "structure", index: i, record: s, aabb: Editor.geometry.structureAabb(s, function (x, y) {
        return Editor.model.heightMmAt(model.layers[0], model.cellSizeMm, x, y);
      }) });
    });
    model.objectives.forEach(function (o, i) {
      out.push({ kind: "objective", index: i, record: o, aabb: Editor.geometry.objectiveAabb(o) });
    });
    return out;
  }

  function millimetersPerScreenPixel() {
    return state.view.cellMm / state.view.zoom;
  }

  function handlesForSelection() {
    var record = currentRecord();
    if (!record) return [];
    var kind = state.selection.kind;
    var handles = [];
    if (kind === "structure" && (record.kind === "box" || record.kind === "wedge")) {
      var hx = record.half_mm[0];
      var hy = record.half_mm[1];
      var cx = record.center_mm[0];
      var cy = record.center_mm[1];
      var yawRad = ((record.yaw_deg || 0) * Math.PI) / 180;
      var rot = function (x, y) {
        return [cx + x * Math.cos(yawRad) - y * Math.sin(yawRad), cy + x * Math.sin(yawRad) + y * Math.cos(yawRad)];
      };
      handles.push({ role: "corner", corner: 0, world: rot(hx, hy) });
      handles.push({ role: "corner", corner: 1, world: rot(-hx, hy) });
      handles.push({ role: "corner", corner: 2, world: rot(hx, -hy) });
      handles.push({ role: "corner", corner: 3, world: rot(-hx, -hy) });
      handles.push({ role: "rotate", world: rot(0, hy + 2000) });
    } else if (kind === "structure") {
      handles.push({ role: "rotate", world: [record.center_mm[0], record.center_mm[1] + (record.length_mm || 4000) / 2 + 2000] });
    } else if ((kind === "region" || kind === "spawnZone") && record.shape === "circle") {
      handles.push({ role: "radius", world: [record.center_mm[0] + record.radius_mm, record.center_mm[1]] });
    } else if ((kind === "region" || kind === "spawnZone") && record.shape === "wall") {
      handles.push({ role: "endpointA", world: record.from_mm.slice() });
      handles.push({ role: "endpointB", world: record.to_mm.slice() });
    } else if ((kind === "region" || kind === "spawnZone") && record.shape === "polygon") {
      record.points_mm.forEach(function (p, i) {
        handles.push({ role: "vertex", index: i, world: p.slice() });
      });
    }
    return handles;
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
        return;
      }
    }
    var toleranceMm = HANDLE_TOLERANCE_PX * millimetersPerScreenPixel();
    var objects = selectableObjects(state.model);
    var index = Editor.geometry.hitTest(objects.map(function (o) { return o.aabb; }), world[0], world[1], toleranceMm);
    if (index === null) {
      state.selection = null;
      render();
      return;
    }
    var picked = objects[index];
    state.selection = { kind: picked.kind, index: picked.index };
    state.dragState = { mode: "move", startWorld: world, beforeModel: state.model };
    render();
  }

  function translatePlanShape(shape, dx, dy) {
    var copy = Object.assign({}, shape);
    if (shape.shape === "circle") {
      copy.center_mm = [shape.center_mm[0] + dx, shape.center_mm[1] + dy];
    } else if (shape.shape === "wall") {
      copy.from_mm = [shape.from_mm[0] + dx, shape.from_mm[1] + dy];
      copy.to_mm = [shape.to_mm[0] + dx, shape.to_mm[1] + dy];
    } else if (shape.shape === "polygon") {
      copy.points_mm = shape.points_mm.map(function (p) { return [p[0] + dx, p[1] + dy]; });
    }
    return copy;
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
    } else {
      moved = translatePlanShape(record, dx, dy);
    }
    var array = beforeArray.slice();
    array[index] = moved;
    state.model = Object.assign({}, state.dragState.beforeModel, mkObj(arrayName, array));
  }

  function applyHandleDrag(world) {
    var handle = state.dragState.handle;
    var kind = state.selection.kind;
    var index = state.selection.index;
    var arrayName = arrayNameForKind(kind);
    var beforeArray = state.dragState.beforeModel[arrayName];
    var record = Object.assign({}, beforeArray[index]);

    if (handle.role === "corner" && kind === "structure") {
      var yawRad = ((record.yaw_deg || 0) * Math.PI) / 180;
      var dxWorld = world[0] - record.center_mm[0];
      var dyWorld = world[1] - record.center_mm[1];
      var localX = dxWorld * Math.cos(-yawRad) - dyWorld * Math.sin(-yawRad);
      var localY = dxWorld * Math.sin(-yawRad) + dyWorld * Math.cos(-yawRad);
      record.half_mm = [Math.max(1, Math.abs(localX)), Math.max(1, Math.abs(localY)), record.half_mm[2]];
    } else if (handle.role === "rotate") {
      var angle = Math.atan2(world[0] - record.center_mm[0], world[1] - record.center_mm[1]);
      record.yaw_deg = (angle * 180) / Math.PI;
    } else if (handle.role === "radius") {
      record.radius_mm = Math.max(1, Math.hypot(world[0] - record.center_mm[0], world[1] - record.center_mm[1]));
    } else if (handle.role === "endpointA") {
      record.from_mm = [world[0], world[1]];
    } else if (handle.role === "endpointB") {
      record.to_mm = [world[0], world[1]];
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
    state.wallDraft = null;
    state.polygonDraft = null;
    state.rectDraft = null;
    highlightTool();
    render();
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

  function placeObjective(world) {
    var z = terrainZAt(world[0], world[1]);
    var record = Editor.model.objectiveRecordFromManifest({ kind: "flag_stand", team: 0, position_mm: [world[0], world[1], z] });
    commitChange(function (model) { return Object.assign({}, model, { objectives: model.objectives.concat([record]) }); });
    state.selection = { kind: "objective", index: state.model.objectives.length - 1 };
    setTool("select");
  }

  function setObserver(world) {
    commitChange(function (model) {
      return Object.assign({}, model, { editor: Object.assign({}, model.editor, { observerMm: world }) });
    });
  }

  function polygonStep(kind, world) {
    if (!state.polygonDraft || state.polygonDraft.kind !== kind) state.polygonDraft = { kind: kind, points: [] };
    state.polygonDraft.points.push(world);
    render();
  }

  function finishPolygon() {
    if (!state.polygonDraft || state.polygonDraft.points.length < 3) {
      state.polygonDraft = null;
      render();
      return;
    }
    var footprint = { shape: "polygon", points_mm: state.polygonDraft.points };
    if (state.polygonDraft.kind === "region") placeRegion(footprint);
    else placeZone(footprint, 0);
    state.polygonDraft = null;
  }

  function cancelPolygon() {
    state.polygonDraft = null;
    render();
  }

  function onPlanPointerDown(evt) {
    var rect = dom.planCanvas.getBoundingClientRect();
    var sx = evt.clientX - rect.left;
    var sy = evt.clientY - rect.top;
    var world = Editor.views.screenToWorld(state.view, sx, sy);

    if (evt.button === 1) {
      state.panState = { startScreen: [sx, sy], startPan: [state.view.panXMm, state.view.panYMm] };
      return;
    }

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
      case "objective":
        placeObjective(world);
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
    var rect = dom.planCanvas.getBoundingClientRect();
    var sx = evt.clientX - rect.left;
    var sy = evt.clientY - rect.top;
    var world = Editor.views.screenToWorld(state.view, sx, sy);
    state.pointerWorldMm = world;

    if (state.panState) {
      var dx = sx - state.panState.startScreen[0];
      var dy = sy - state.panState.startScreen[1];
      var mmPerPx = millimetersPerScreenPixel();
      state.view.panXMm = state.panState.startPan[0] - dx * mmPerPx;
      state.view.panYMm = state.panState.startPan[1] + dy * mmPerPx;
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
    } else {
      var points = [[minX, minY], [maxX, minY], [maxX, maxY], [minX, maxY]];
      placeZone({ shape: "polygon", points_mm: points }, 0);
    }
    state.rectDraft = null;
  }

  function onPlanPointerUp() {
    if (state.panState) {
      state.panState = null;
      return;
    }
    if (state.dragState) {
      finishDrag();
    }
    if (state.rectDraft) {
      finishRectDrag();
    }
    render();
  }

  function onPlanWheel(evt) {
    evt.preventDefault();
    var factor = evt.deltaY < 0 ? 1.1 : 1 / 1.1;
    state.view.zoom = Math.max(0.5, Math.min(200, state.view.zoom * factor));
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
    input.value = value;
    input.addEventListener("change", function () { onCommit(parseFloat(input.value)); });
    addField(labelText, input);
  }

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
    addNumberField("yaw_deg", record.yaw_deg, function (v) { updateSelectedRecord(function (r) { r.yaw_deg = v; return r; }); });
    addCheckboxField("ground_relative", record.ground_relative, function (v) {
      updateSelectedRecord(function (r) { r.ground_relative = v; return r; });
    });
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
    } else {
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
    renderShapeFields(record);
  }

  function renderZonePanel(record) {
    addNumberField("team", record.team, function (v) { updateSelectedRecord(function (r) { r.team = Math.round(v); return r; }); });
    addCheckboxField("mirror", record.mirror, function (v) { updateSelectedRecord(function (r) { r.mirror = v; return r; }); });
    renderShapeFields(record);
  }

  function renderObjectivePanel(record) {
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

  function addLayerAbove() {
    commitChange(function (model) {
      var top = model.layers[model.layers.length - 1];
      var newLayer = Object.assign({}, top, {
        samples: new Uint16Array(top.samples),
        zZeroMm: top.zZeroMm + 5000,
        heightmapName: "layer" + model.layers.length + ".png",
        kindMaskName: null,
        kindMask: null,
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
        return Object.assign({}, layer, { samples: result.samples, kindMask: result.kindMask, width: newW, height: newH });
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

    var layerOptions = state.model.layers.map(function (_, i) { return String(i); });
    addSelectField("active layer", layerOptions, String(state.model.editor.activeLayer), function (v) {
      commitChange(function (model) {
        return Object.assign({}, model, { editor: Object.assign({}, model.editor, { activeLayer: parseInt(v, 10) }) });
      });
    });

    var activeLayer = state.model.layers[state.model.editor.activeLayer];
    addNumberField("layer z_zero_mm", activeLayer.zZeroMm, function (v) { updateLayerField("zZeroMm", v); });
    addNumberField("layer z_step_mm", activeLayer.zStepMm, function (v) { updateLayerField("zStepMm", v); });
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
    else if (state.selection.kind === "objective") renderObjectivePanel(record);
  }

  // --- toolbar / file I/O ------------------------------------------------------------

  function fitView() {
    if (!state.model || !state.model.layers.length) return;
    state.view.cellMm = state.model.cellSizeMm;
    state.sectionViews.x.cellMm = state.model.cellSizeMm;
    state.sectionViews.y.cellMm = state.model.cellSizeMm;
    state.view.panXMm = 0;
    state.view.panYMm = 0;
  }

  function openFile(file) {
    file.arrayBuffer().then(function (buf) {
      return Editor.zip.read(new Uint8Array(buf));
    }).then(function (entries) {
      return Editor.model.fromBundle(entries);
    }).then(function (model) {
      state.model = model;
      state.undoStack = [];
      state.redoStack = [];
      state.selection = null;
      fitView();
      var layer0 = model.layers[0];
      setStatus((model.name || model.manifestFileName) + ": " + model.layers.length + " layers, " +
        layer0.width + "x" + layer0.height);
      render();
    }).catch(function (err) {
      setStatus("open failed: " + err.message);
    });
  }

  function manifestStem(model) {
    var name = model.manifestFileName || (model.name ? model.name + ".json" : "map.json");
    return name.slice(-5) === ".json" ? name.slice(0, -5) : name;
  }

  function save() {
    if (!state.model) return;
    Editor.model.toBundle(state.model).then(function (entries) {
      var names = Object.keys(entries).sort();
      return Editor.zip.write(names.map(function (name) { return { name: name, bytes: entries[name] }; }));
    }).then(function (bytes) {
      var blob = new Blob([bytes], { type: "application/octet-stream" });
      var url = URL.createObjectURL(blob);
      var a = document.createElement("a");
      a.href = url;
      a.download = manifestStem(state.model) + ".unbmap";
      document.body.appendChild(a);
      a.click();
      document.body.removeChild(a);
      URL.revokeObjectURL(url);
      setStatus("saved " + a.download);
    }).catch(function (err) {
      setStatus("save failed: " + err.message);
    });
  }

  function createNew() {
    var width = parseInt(window.prompt("grid width (cells)", "64"), 10);
    var height = parseInt(window.prompt("grid height (cells)", "64"), 10);
    var cellSizeMm = parseInt(window.prompt("cell_size_mm", "1000"), 10);
    if (!width || !height || !cellSizeMm) return;
    var samples = new Uint16Array(width * height);
    state.model = {
      name: "", manifestFileName: "map.json", cellSizeMm: cellSizeMm, mirror: "none", flipX: false, rotateQuarterTurns: 0,
      layers: [{
        heightmapName: "layer0.png", kindMaskName: null, width: width, height: height, samples: samples,
        kindMask: null, zZeroMm: 0, zStepMm: 1, fillColor: null, gridColor: null, heightLineColor: null,
      }],
      structures: [], regions: [], spawnZones: [], objectives: [],
      skybox: null, playBounds: null, boundsColor: null, boundsGridSpacingMm: null,
      extra: {}, otherFiles: {},
      editor: { observerMm: null, activeLayer: 0, planZoom: 8 },
    };
    state.undoStack = [];
    state.redoStack = [];
    state.selection = null;
    fitView();
    setStatus("new map: " + width + "x" + height);
    render();
  }

  function runCheck() {
    if (!state.model) return;
    var findings = Editor.model.validate(state.model);
    setStatus(findings.length ? findings.join("; ") : "check: ok");
  }

  // --- rendering / input wiring ------------------------------------------------------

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
        pointerWorldMm: state.pointerWorldMm,
        brushRadiusCells: state.brush.radiusCells,
        brushActive: state.tool === "raise" || state.tool === "lower" || state.tool === "smooth",
      });
      state.sectionViews.x.width = dom.sectionXCanvas.width;
      state.sectionViews.x.height = dom.sectionXCanvas.height;
      state.sectionViews.y.width = dom.sectionYCanvas.width;
      state.sectionViews.y.height = dom.sectionYCanvas.height;
      state.sectionViews.x.zoom = state.view.zoom;
      state.sectionViews.y.zoom = state.view.zoom;
      dom.sections.style.display = state.model.editor.observerMm ? "block" : "none";
      if (state.model.editor.observerMm) {
        Editor.views.drawSection(dom.sectionXCanvas.getContext("2d"), state.sectionViews.x, state.model, "x");
        Editor.views.drawSection(dom.sectionYCanvas.getContext("2d"), state.sectionViews.y, state.model, "y");
      }
    }
    renderPropertyPanel();
  }

  function onKeyDown(evt) {
    if (evt.target && (evt.target.tagName === "INPUT" || evt.target.tagName === "SELECT")) return;
    if (evt.ctrlKey && evt.key.toLowerCase() === "z") {
      evt.preventDefault();
      undo();
      return;
    }
    if (evt.ctrlKey && evt.key.toLowerCase() === "y") {
      evt.preventDefault();
      redo();
      return;
    }
    if (evt.key === "Delete" || evt.key === "Backspace") {
      deleteSelection();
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
    var tool = KEY_TOOL[evt.key.toLowerCase()];
    if (tool) setTool(tool);
  }

  function init() {
    dom.planCanvas = document.getElementById("planCanvas");
    dom.sectionXCanvas = document.getElementById("sectionXCanvas");
    dom.sectionYCanvas = document.getElementById("sectionYCanvas");
    dom.sections = document.getElementById("sections");
    dom.propertyPanel = document.getElementById("propertyPanel");
    dom.statusLine = document.getElementById("statusLine");
    dom.toolButtons = document.querySelectorAll("[data-tool]");
    dom.openInput = document.getElementById("openInput");

    dom.planCanvas.addEventListener("pointerdown", onPlanPointerDown);
    dom.planCanvas.addEventListener("pointermove", onPlanPointerMove);
    window.addEventListener("pointerup", onPlanPointerUp);
    dom.planCanvas.addEventListener("wheel", onPlanWheel, { passive: false });
    dom.planCanvas.addEventListener("contextmenu", function (evt) { evt.preventDefault(); });

    Array.prototype.forEach.call(dom.toolButtons, function (button) {
      button.addEventListener("click", function () { setTool(button.getAttribute("data-tool")); });
    });

    document.getElementById("openButton").addEventListener("click", function () { dom.openInput.click(); });
    dom.openInput.addEventListener("change", function () {
      if (dom.openInput.files[0]) openFile(dom.openInput.files[0]);
    });
    document.getElementById("saveButton").addEventListener("click", save);
    document.getElementById("newButton").addEventListener("click", createNew);
    document.getElementById("undoButton").addEventListener("click", undo);
    document.getElementById("redoButton").addEventListener("click", redo);
    document.getElementById("checkButton").addEventListener("click", runCheck);

    window.addEventListener("keydown", onKeyDown);

    highlightTool();
    render();
  }

  window.Editor = window.Editor || {};
  window.Editor.app = { init: init };
})();
