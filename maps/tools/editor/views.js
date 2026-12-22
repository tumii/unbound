// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.views: plan / x-section / y-section canvas drawing for the browser
 * map editor. The only DOM/canvas code besides
 * editor.js; editor.js owns pointer-event wiring, undo and the property
 * panel, and calls into here once per frame plus for coordinate mapping.
 * Classic script: attaches Editor.views.
 */
(function () {
  "use strict";

  // world/team_palette.hpp's canonicalTeamColors, effect column: 1 CORE teal, 2 DEEP gold,
  // 3 and 4 the placeholders. Team 0 is white in the editor (not the game's neutral grey).
  var TEAM_COLORS = {
    0: "rgb(255,255,255)",
    1: "rgb(53,182,164)",
    2: "rgb(242,193,78)",
    3: "rgb(242,204,51)",
    4: "rgb(89,217,115)",
  };

  // world/overview_terrain.hpp's shade ramp: grey = floor + span * t, blue channel * 0.9, so the
  // plan view reads like the in-game minimap.
  var OVERVIEW_SHADE_FLOOR = 40;
  var OVERVIEW_SHADE_SPAN = 180;

  var terrainImageCache = new WeakMap();

  /** \brief Outline colour of a course zone: #59D9FF, the course-marker colour, as "rgb(...)" so
   *   drawZones derives its 20% fill the same way as for a team colour. */
  var COURSE_ZONE_COLOR = "rgb(89,217,255)";

  /** \brief The editor's team colour (a CSS colour string); team 0 is white, others follow
   *   world/team_palette.hpp's canonicalTeamColors effect colours. */
  function teamEffectColor(teamId) {
    return TEAM_COLORS[teamId] || TEAM_COLORS[0];
  }

  /** \brief Screen pixel of world (xMm, yMm) under `view` (pan in world mm at screen centre, zoom
   *   in screen px per grid cell). Pure given `view`'s plain-object fields. */
  function worldToScreen(view, xMm, yMm) {
    var pxPerMm = view.zoom / view.cellMm;
    return [
      view.width / 2 + (xMm - view.panXMm) * pxPerMm,
      view.height / 2 - (yMm - view.panYMm) * pxPerMm,
    ];
  }

  /** \brief The inverse of worldToScreen. Pure. */
  function screenToWorld(view, sx, sy) {
    var pxPerMm = view.zoom / view.cellMm;
    return [
      (sx - view.width / 2) / pxPerMm + view.panXMm,
      -(sy - view.height / 2) / pxPerMm + view.panYMm,
    ];
  }

  function terrainCanvas(layer) {
    var cached = terrainImageCache.get(layer.samples);
    if (cached) return cached;
    var min = layer.samples[0];
    var max = layer.samples[0];
    for (var i = 1; i < layer.samples.length; i += 1) {
      if (layer.samples[i] < min) min = layer.samples[i];
      if (layer.samples[i] > max) max = layer.samples[i];
    }
    var span = Math.max(1, max - min);
    var image = new ImageData(layer.width, layer.height);
    for (var p = 0; p < layer.samples.length; p += 1) {
      var t = (layer.samples[p] - min) / span;
      var shade = OVERVIEW_SHADE_FLOOR + OVERVIEW_SHADE_SPAN * t;
      var index = p * 4;
      image.data[index] = shade;
      image.data[index + 1] = shade;
      image.data[index + 2] = shade * 0.9;
      image.data[index + 3] = 255;
    }
    var canvas = document.createElement("canvas");
    canvas.width = layer.width;
    canvas.height = layer.height;
    canvas.getContext("2d").putImageData(image, 0, 0);
    terrainImageCache.set(layer.samples, canvas);
    return canvas;
  }

  function drawTerrain(ctx, view, model) {
    var layer = model.layers[model.editor.activeLayer];
    if (!layer) return;
    var northWestWorldX = Editor.model.worldXOfColumn(0, layer.width, model.cellSizeMm) - model.cellSizeMm / 2;
    var northWestWorldY = Editor.model.worldYOfRow(0, layer.height, model.cellSizeMm) + model.cellSizeMm / 2;
    var topLeft = worldToScreen(view, northWestWorldX, northWestWorldY);
    ctx.imageSmoothingEnabled = false;
    ctx.drawImage(terrainCanvas(layer), topLeft[0], topLeft[1], view.zoom * layer.width, view.zoom * layer.height);
  }

  function strokePolygon(ctx, view, pointsMm, close) {
    ctx.beginPath();
    pointsMm.forEach(function (p, i) {
      var s = worldToScreen(view, p[0], p[1]);
      if (i === 0) ctx.moveTo(s[0], s[1]); else ctx.lineTo(s[0], s[1]);
    });
    if (close) ctx.closePath();
  }

  function tracePlanShape(ctx, view, shape) {
    if (shape.shape === "circle") {
      var c = worldToScreen(view, shape.center_mm[0], shape.center_mm[1]);
      var r = shape.radius_mm * (view.zoom / view.cellMm);
      ctx.beginPath();
      ctx.arc(c[0], c[1], r, 0, Math.PI * 2);
    } else if (shape.shape === "wall") {
      strokePolygon(ctx, view, [shape.from_mm, shape.to_mm], false);
    } else {
      strokePolygon(ctx, view, shape.points_mm, true);
    }
  }

  function drawPlayBounds(ctx, view, model) {
    if (!model.playBounds) return;
    var color = model.boundsColor || Editor.model.DEFAULT_BOUNDS_COLOR;
    ctx.save();
    ctx.setLineDash([6, 4]);
    ctx.strokeStyle = "rgba(" + Math.round(color[0] * 255) + "," + Math.round(color[1] * 255) + "," +
      Math.round(color[2] * 255) + "," + color[3] + ")";
    ctx.lineWidth = 2;
    if (model.playBounds.shape === "circle") {
      var c = worldToScreen(view, model.playBounds.centerMm[0], model.playBounds.centerMm[1]);
      var r = model.playBounds.radiusMm * (view.zoom / view.cellMm);
      ctx.beginPath();
      ctx.arc(c[0], c[1], r, 0, Math.PI * 2);
      ctx.stroke();
    } else {
      var min = worldToScreen(view, model.playBounds.xMm[0], model.playBounds.yMm[0]);
      var max = worldToScreen(view, model.playBounds.xMm[1], model.playBounds.yMm[1]);
      ctx.strokeRect(Math.min(min[0], max[0]), Math.min(min[1], max[1]),
        Math.abs(max[0] - min[0]), Math.abs(max[1] - min[1]));
    }
    ctx.restore();
  }

  function drawRegions(ctx, view, model) {
    model.regions.forEach(function (r) {
      var outline = r.sign === "solid" ? "rgb(255,150,60)" : "rgb(70,140,255)";
      ctx.save();
      tracePlanShape(ctx, view, r);
      ctx.fillStyle = outline.replace("rgb", "rgba").replace(")", ",0.15)");
      ctx.fill();
      ctx.strokeStyle = outline;
      ctx.lineWidth = 2;
      ctx.stroke();
      ctx.restore();
    });
  }

  /** \brief The named areas (world/spawn_zone.hpp's MapZone): a dashed outline in
   *   teamEffectColor(owner) for a capture zone or COURSE_ZONE_COLOR (the game's course-marker colour)
   *   for a course zone, a 20% fill of the same colour, and the zone's name at its anchor. */
  function drawZones(ctx, view, model) {
    model.zones.forEach(function (z) {
      var color = z.kind === "course" ? COURSE_ZONE_COLOR : teamEffectColor(z.owner);
      ctx.save();
      tracePlanShape(ctx, view, z);
      ctx.setLineDash([6, 4]);
      ctx.strokeStyle = color;
      ctx.lineWidth = 2;
      ctx.stroke();
      ctx.fillStyle = color.replace("rgb", "rgba").replace(")", ",0.2)");
      ctx.fill();
      ctx.setLineDash([]);
      var anchor = worldToScreen(view, Editor.geometry.planShapeAnchor(z)[0], Editor.geometry.planShapeAnchor(z)[1]);
      ctx.fillStyle = "white";
      ctx.font = "12px sans-serif";
      ctx.fillText(z.name, anchor[0] + 4, anchor[1] - 4);
      ctx.restore();
    });
  }

  /** \brief Spawn zones: outlined in effectiveSpawnZoneTeam's colour (a linked zone's own owner
   *   when its team is 0); a linked spawn zone is additionally filled in that colour and joined to
   *   its zone's anchor by a thin dotted line. */
  function drawSpawnZones(ctx, view, model) {
    model.spawnZones.forEach(function (z) {
      var effectiveTeam = Editor.model.effectiveSpawnZoneTeam(model, z);
      var color = teamEffectColor(effectiveTeam);
      ctx.save();
      tracePlanShape(ctx, view, z);
      ctx.strokeStyle = color;
      ctx.lineWidth = 2;
      ctx.stroke();
      var linkedZone = (z.zone === null || z.zone === undefined) ? null : model.zones[z.zone];
      if (linkedZone) {
        ctx.fillStyle = color.replace("rgb", "rgba").replace(")", ",0.2)");
        ctx.fill();
        var a = worldToScreen(view, Editor.geometry.planShapeAnchor(z)[0], Editor.geometry.planShapeAnchor(z)[1]);
        var zoneAnchor = Editor.geometry.planShapeAnchor(linkedZone);
        var b = worldToScreen(view, zoneAnchor[0], zoneAnchor[1]);
        ctx.setLineDash([2, 3]);
        ctx.beginPath();
        ctx.moveTo(a[0], a[1]);
        ctx.lineTo(b[0], b[1]);
        ctx.stroke();
        ctx.setLineDash([]);
      }
      ctx.restore();
    });
  }

  var STRUCTURE_STROKE = "rgb(200,200,220)";

  /** \brief The plan colour of each feature look when the feature has no fill_color: the
   *   rock_garden map's fills, as [r, g, b] in [0, 1]. */
  var LOOK_COLORS = {
    rock: [0.50, 0.48, 0.45],
    cliff: [0.45, 0.36, 0.28],
    crystal: [0.35, 0.85, 1.0],
  };

  /** \brief The CSS colour ("rgb(...)") a feature record draws in: its fill_color's rgb when set,
   *   else LOOK_COLORS of its look (rock's for an unknown look). Pure. */
  function featureColor(record) {
    var c = record.fill_color || LOOK_COLORS[record.look] || LOOK_COLORS.rock;
    return "rgb(" + Math.round(c[0] * 255) + "," + Math.round(c[1] * 255) + "," +
      Math.round(c[2] * 255) + ")";
  }

  /** \brief Strokes the plan outline of `record`, a capsule structure or capsule-form feature:
   *   the projection of its axis segment (Editor.geometry.capsulePlanEnds) grown by radius_mm --
   *   a circle of the radius at each projected end and the two lines offset +-radius from the
   *   projected axis; a single circle at the centre when the projection is shorter than 1 mm.
   *   Uses the context's current stroke style. */
  function strokeCapsuleOutline(ctx, view, record) {
    var pxPerMm = view.zoom / view.cellMm;
    var radius = record.radius_mm;
    var center = record.center_mm;
    var ends = Editor.geometry.capsulePlanEnds(record);
    var dx = ends[1][0] - ends[0][0];
    var dy = ends[1][1] - ends[0][1];
    var len = Math.hypot(dx, dy);
    var circles = len < 1 ? [center] : ends;
    circles.forEach(function (p) {
      var q = worldToScreen(view, p[0], p[1]);
      ctx.beginPath();
      ctx.arc(q[0], q[1], radius * pxPerMm, 0, Math.PI * 2);
      ctx.stroke();
    });
    if (len >= 1) strokeOffsetLines(ctx, view, ends[0], ends[1], radius);
  }

  /** \brief Strokes the two lines offset +-`offsetMm` from the plan segment `a`-`b` (world [x, y]
   *   each). \pre a != b. */
  function strokeOffsetLines(ctx, view, a, b, offsetMm) {
    var dx = b[0] - a[0];
    var dy = b[1] - a[1];
    var len = Math.hypot(dx, dy);
    var nx = (-dy / len) * offsetMm;
    var ny = (dx / len) * offsetMm;
    [1, -1].forEach(function (sign) {
      var p = worldToScreen(view, a[0] + sign * nx, a[1] + sign * ny);
      var q = worldToScreen(view, b[0] + sign * nx, b[1] + sign * ny);
      ctx.beginPath();
      ctx.moveTo(p[0], p[1]);
      ctx.lineTo(q[0], q[1]);
      ctx.stroke();
    });
  }

  /** \brief Draws every feature in the plan view in featureColor: a capsule form as
   *   strokeCapsuleOutline; a cliff as a circle of half_width_mm at each point, the two lines
   *   offset +-half_width_mm from each segment and the centre polyline dashed; a blocks form as
   *   each block through drawStructureRecord. */
  function drawFeatures(ctx, view, model) {
    (model.features || []).forEach(function (f) {
      var color = featureColor(f);
      if (f.form === "blocks") {
        f.blocks.forEach(function (b) { drawStructureRecord(ctx, view, b, color); });
        return;
      }
      ctx.save();
      ctx.strokeStyle = color;
      ctx.lineWidth = 2;
      if (f.form === "cliff") {
        var pxPerMm = view.zoom / view.cellMm;
        f.points_mm.forEach(function (p, i) {
          var q = worldToScreen(view, p[0], p[1]);
          ctx.beginPath();
          ctx.arc(q[0], q[1], f.half_width_mm * pxPerMm, 0, Math.PI * 2);
          ctx.stroke();
          var next = f.points_mm[i + 1];
          if (next && (next[0] !== p[0] || next[1] !== p[1])) {
            strokeOffsetLines(ctx, view, p, next, f.half_width_mm);
          }
        });
        ctx.setLineDash([6, 4]);
        strokePolygon(ctx, view, f.points_mm, false);
        ctx.stroke();
      } else {
        strokeCapsuleOutline(ctx, view, f);
      }
      ctx.restore();
    });
  }

  /** \brief Draws every structure in the plan view through drawStructureRecord in the structure
   *   stroke colour. */
  function drawStructures(ctx, view, model) {
    model.structures.forEach(function (s) { drawStructureRecord(ctx, view, s, STRUCTURE_STROKE); });
  }

  /** \brief Draws one structure record's plan outline in the CSS colour `color`: a tilted box or
   *   wedge as its footprint quad; a capsule as strokeCapsuleOutline; a frustum or sphere as a
   *   circle; an arc, bend, box or wedge by its yawed footprint. */
  function drawStructureRecord(ctx, view, s, color) {
    if (s.kind === "capsule") {
      ctx.save();
      ctx.strokeStyle = color;
      ctx.lineWidth = 2;
      strokeCapsuleOutline(ctx, view, s);
      ctx.restore();
      return;
    }
    if (Editor.geometry.structureTilted(s)) {
      var quad = Editor.geometry.tiltedFootprint(s, s.center_mm[0], s.center_mm[1], 0).corners;
      ctx.save();
      ctx.strokeStyle = color;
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
    var center = worldToScreen(view, s.center_mm[0], s.center_mm[1]);
    var pxPerMm = view.zoom / view.cellMm;
    ctx.save();
    ctx.translate(center[0], center[1]);
    ctx.rotate((-(s.yaw_deg || 0) * Math.PI) / 180);
    ctx.strokeStyle = color;
    ctx.lineWidth = 2;
    if (s.kind === "frustum" || s.kind === "sphere") {
      var reachMm = s.kind === "frustum" ? Math.max(s.bottom_radius_mm, s.top_radius_mm) : s.radius_mm;
      ctx.beginPath();
      ctx.arc(0, 0, reachMm * pxPerMm, 0, Math.PI * 2);
      ctx.stroke();
    } else if (s.kind === "arc") {
      var thickness = s.concave === false ? 0 : s.thickness_mm;
      var outerR = (s.radius_mm + thickness) * pxPerMm;
      var halfLen = (s.length_mm / 2) * pxPerMm;
      ctx.strokeRect(-outerR, -halfLen, outerR * 2, halfLen * 2);
      ctx.beginPath();
      ctx.arc(0, 0, outerR, 0, Math.PI * ((s.sweep_deg || 180) / 180));
      ctx.stroke();
    } else if (s.kind === "bend") {
      var tubeR = (s.radius_mm + (s.concave === false ? 0 : s.thickness_mm)) * pxPerMm;
      var bendR = s.bend_radius_mm * pxPerMm;
      var midDeg = (s.sweep_start_deg || 0) + s.sweep_deg / 2;
      var startRad = s.bend_radius_mm === 0 && Math.sin(midDeg * Math.PI / 180) < 0 ? Math.PI : 0;
      var endRad = startRad + s.bend_deg * Math.PI / 180;
      var innerR = Math.max(0, bendR - tubeR);
      ctx.beginPath();
      ctx.arc(0, 0, bendR + tubeR, -endRad, -startRad);
      ctx.lineTo(innerR * Math.cos(startRad), -innerR * Math.sin(startRad));
      if (innerR > 0) ctx.arc(0, 0, innerR, -startRad, -endRad, true);
      ctx.closePath();
      ctx.stroke();
      if (bendR > 0) {
        ctx.save();
        ctx.setLineDash([6, 4]);
        ctx.beginPath();
        ctx.arc(0, 0, bendR, -endRad, -startRad);
        ctx.stroke();
        ctx.restore();
      }
    } else {
      var hx = s.half_mm[0] * pxPerMm;
      var hy = s.half_mm[1] * pxPerMm;
      ctx.strokeRect(-hx, -hy, hx * 2, hy * 2);
      var inset = s.kind === "box" ? s.top_inset_mm : null;
      if (inset && inset.some(function (v) { return v !== 0; })) {
        var topMinX = (-s.half_mm[0] + inset[0]) * pxPerMm;
        var topMaxX = (s.half_mm[0] - inset[1]) * pxPerMm;
        var topMinY = (-s.half_mm[1] + inset[2]) * pxPerMm;
        var topMaxY = (s.half_mm[1] - inset[3]) * pxPerMm;
        ctx.save();
        ctx.setLineDash([6, 4]);
        ctx.strokeRect(topMinX, -topMaxY, topMaxX - topMinX, topMaxY - topMinY);
        ctx.restore();
      }
      if (s.kind === "box" && s.cuts && s.cuts.length > 0) {
        ctx.save();
        ctx.strokeStyle = "rgb(240,170,90)";
        ctx.setLineDash([3, 3]);
        s.cuts.forEach(function (c) {
          var cutMinX = (c.center_mm[0] - c.half_mm[0]) * pxPerMm;
          var cutMaxY = (c.center_mm[1] + c.half_mm[1]) * pxPerMm;
          ctx.strokeRect(cutMinX, -cutMaxY, 2 * c.half_mm[0] * pxPerMm, 2 * c.half_mm[1] * pxPerMm);
        });
        ctx.restore();
      }
      if (s.kind === "wedge") {
        ctx.beginPath();
        ctx.moveTo(0, 0);
        ctx.lineTo(hx, 0);
        ctx.lineTo(hx - 6, -4);
        ctx.moveTo(hx, 0);
        ctx.lineTo(hx - 6, 4);
        ctx.stroke();
      }
    }
    ctx.restore();
  }

  function drawObjectives(ctx, view, model) {
    model.objectives.forEach(function (o) {
      var s = worldToScreen(view, o.position_mm[0], o.position_mm[1]);
      ctx.save();
      ctx.strokeStyle = teamEffectColor(o.team);
      ctx.fillStyle = teamEffectColor(o.team);
      ctx.beginPath();
      ctx.moveTo(s[0], s[1] + 10);
      ctx.lineTo(s[0], s[1] - 10);
      ctx.stroke();
      ctx.beginPath();
      ctx.moveTo(s[0], s[1] - 10);
      ctx.lineTo(s[0] + 10, s[1] - 6);
      ctx.lineTo(s[0], s[1] - 2);
      ctx.closePath();
      ctx.fill();
      ctx.restore();
    });
  }

  function drawObserver(ctx, view, model) {
    if (!model.editor.observerMm) return;
    var o = worldToScreen(view, model.editor.observerMm[0], model.editor.observerMm[1]);
    ctx.save();
    ctx.strokeStyle = "rgb(255,255,0)";
    ctx.setLineDash([4, 4]);
    ctx.beginPath();
    ctx.moveTo(0, o[1]);
    ctx.lineTo(view.width, o[1]);
    ctx.moveTo(o[0], 0);
    ctx.lineTo(o[0], view.height);
    ctx.stroke();
    ctx.setLineDash([]);
    ctx.beginPath();
    ctx.moveTo(o[0] - 8, o[1]);
    ctx.lineTo(o[0] + 8, o[1]);
    ctx.moveTo(o[0], o[1] - 8);
    ctx.lineTo(o[0], o[1] + 8);
    ctx.stroke();
    ctx.restore();
  }

  // ISSUE 26-12-22-03 The map editor draws the selection mark in the cuts away from its object
  function selectionAabb(model, selection) {
    if (!selection) return null;
    var record = selectionRecord(model, selection);
    if (!record) return null;
    if (selection.kind === "structure") {
      return Editor.geometry.structureAabb(record, function () { return 0; });
    }
    if (selection.kind === "region") return Editor.geometry.regionAabb(record, function () { return 0; });
    if (selection.kind === "spawnZone" || selection.kind === "zone") {
      return Editor.geometry.zoneAabb(record, function () { return 0; });
    }
    if (selection.kind === "objective") return Editor.geometry.objectiveAabb(record);
    if (selection.kind === "feature") {
      return Editor.geometry.featureAabb(record, function () { return 0; });
    }
    return null;
  }

  function selectionRecord(model, selection) {
    if (!selection) return null;
    if (selection.kind === "structure") return model.structures[selection.index];
    if (selection.kind === "region") return model.regions[selection.index];
    if (selection.kind === "spawnZone") return model.spawnZones[selection.index];
    if (selection.kind === "zone") return model.zones[selection.index];
    if (selection.kind === "objective") return model.objectives[selection.index];
    if (selection.kind === "feature") return (model.features || [])[selection.index];
    return null;
  }

  function wallWidthHandleWorld(record) {
    var mx = (record.from_mm[0] + record.to_mm[0]) / 2;
    var my = (record.from_mm[1] + record.to_mm[1]) / 2;
    var dx = record.to_mm[0] - record.from_mm[0];
    var dy = record.to_mm[1] - record.from_mm[1];
    var len = Math.hypot(dx, dy) || 1;
    var nx = -dy / len;
    var ny = dx / len;
    return [mx + nx * record.half_width_mm, my + ny * record.half_width_mm];
  }

  /** \brief Every drag handle of the current selection, in world mm, `{role, world, [corner |
   *   index]}`: untilted box/wedge structures get 4 corner handles (scale half_mm[0..1] together), 4 edge
   *   midpoint handles (scale one of half_mm[0]/half_mm[1] alone) and a rotate handle; other
   *   structures get only a rotate handle (a tilted box or wedge too), except frustum and sphere (rotationally symmetric),
   *   which get none (only the move drag applies); circle regions/zones get a radius handle; walls
   *   get their two endpoints plus a half_width_mm handle offset perpendicular to the segment;
   *   polygons get one vertex handle per point. A capsule structure gets none; a cliff feature
   *   gets one vertex handle per point, as a polygon; every other feature gets none. Pure. */
  function selectionHandles(model, selection) {
    if (!selection) return [];
    var record = selectionRecord(model, selection);
    if (!record) return [];
    var kind = selection.kind;
    var handles = [];
    if (kind === "structure" && (record.kind === "box" || record.kind === "wedge") && !Editor.geometry.structureTilted(record)) {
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
      handles.push({ role: "edgeRight", world: rot(hx, 0) });
      handles.push({ role: "edgeLeft", world: rot(-hx, 0) });
      handles.push({ role: "edgeTop", world: rot(0, hy) });
      handles.push({ role: "edgeBottom", world: rot(0, -hy) });
      handles.push({ role: "rotate", world: rot(0, hy + 2000) });
    } else if (kind === "structure" &&
               (record.kind === "frustum" || record.kind === "sphere" || record.kind === "capsule")) {
      return handles;
    } else if (kind === "feature") {
      if (record.form === "cliff") {
        record.points_mm.forEach(function (p, i) {
          handles.push({ role: "vertex", index: i, world: p.slice() });
        });
      }
    } else if (kind === "structure") {
      handles.push({
        role: "rotate",
        world: [record.center_mm[0], record.center_mm[1] + (record.length_mm || 4000) / 2 + 2000],
      });
    } else if ((kind === "region" || kind === "spawnZone" || kind === "zone") && record.shape === "circle") {
      handles.push({ role: "radius", world: [record.center_mm[0] + record.radius_mm, record.center_mm[1]] });
    } else if ((kind === "region" || kind === "spawnZone" || kind === "zone") && record.shape === "wall") {
      handles.push({ role: "endpointA", world: record.from_mm.slice() });
      handles.push({ role: "endpointB", world: record.to_mm.slice() });
      handles.push({ role: "width", world: wallWidthHandleWorld(record) });
    } else if ((kind === "region" || kind === "spawnZone" || kind === "zone") && record.shape === "polygon") {
      record.points_mm.forEach(function (p, i) {
        handles.push({ role: "vertex", index: i, world: p.slice() });
      });
    }
    return handles;
  }

  /** \brief The selection's AABB rect and drag handles; the vertex handle at
   *   `selectedVertexIndex` (the point Delete removes; null for none) is drawn larger and white. */
  function drawSelection(ctx, view, model, selection, selectedVertexIndex) {
    var aabb = selectionAabb(model, selection);
    if (!aabb) return;
    var min = worldToScreen(view, aabb.minX, aabb.minY);
    var max = worldToScreen(view, aabb.maxX, aabb.maxY);
    var x = Math.min(min[0], max[0]);
    var y = Math.min(min[1], max[1]);
    var w = Math.abs(max[0] - min[0]);
    var h = Math.abs(max[1] - min[1]);
    ctx.save();
    ctx.strokeStyle = "rgb(255,220,0)";
    ctx.lineWidth = 2;
    ctx.strokeRect(x, y, w, h);
    ctx.fillStyle = "rgb(255,220,0)";
    var handleSize = 6;
    selectionHandles(model, selection).forEach(function (handle) {
      var s = worldToScreen(view, handle.world[0], handle.world[1]);
      if (handle.role === "rotate") {
        ctx.beginPath();
        ctx.arc(s[0], s[1], 4, 0, Math.PI * 2);
        ctx.fill();
      } else if (handle.role === "vertex" && handle.index === selectedVertexIndex) {
        var grabbedSize = 10;
        ctx.fillStyle = "rgb(255,255,255)";
        ctx.fillRect(s[0] - grabbedSize / 2, s[1] - grabbedSize / 2, grabbedSize, grabbedSize);
        ctx.fillStyle = "rgb(255,220,0)";
      } else {
        ctx.fillRect(s[0] - handleSize / 2, s[1] - handleSize / 2, handleSize, handleSize);
      }
    });
    ctx.restore();
  }

  function drawBrushCursor(ctx, view, pointerWorldMm, radiusCells, active) {
    if (!active || !pointerWorldMm) return;
    var s = worldToScreen(view, pointerWorldMm[0], pointerWorldMm[1]);
    var r = radiusCells * view.zoom;
    ctx.save();
    ctx.strokeStyle = "rgba(255,255,255,0.6)";
    ctx.beginPath();
    ctx.arc(s[0], s[1], r, 0, Math.PI * 2);
    ctx.stroke();
    ctx.restore();
  }

  var DRAFT_STROKE = "rgba(255,220,0,0.9)";

  /** \brief The in-progress polygon draft (regionPolygon/zonePolygon/captureZone-via-rectangle
   *   tools use rectangle instead): a solid polyline through the placed points, a dashed rubber
   *   band from the last point to the pointer, a dashed closing segment from the pointer back to
   *   the first point once >= 3 points are placed (never for a cliff draft, `draft.kind` "cliff",
   *   which is an open polyline), and a small square at each vertex. */
  function drawPolygonDraft(ctx, view, draft, pointerWorldMm) {
    if (!draft || !draft.points.length) return;
    ctx.save();
    ctx.strokeStyle = DRAFT_STROKE;
    ctx.lineWidth = 2;
    ctx.beginPath();
    draft.points.forEach(function (p, i) {
      var s = worldToScreen(view, p[0], p[1]);
      if (i === 0) ctx.moveTo(s[0], s[1]); else ctx.lineTo(s[0], s[1]);
    });
    ctx.stroke();

    if (pointerWorldMm) {
      var lastPoint = draft.points[draft.points.length - 1];
      var last = worldToScreen(view, lastPoint[0], lastPoint[1]);
      var cursor = worldToScreen(view, pointerWorldMm[0], pointerWorldMm[1]);
      ctx.setLineDash([6, 4]);
      ctx.beginPath();
      ctx.moveTo(last[0], last[1]);
      ctx.lineTo(cursor[0], cursor[1]);
      ctx.stroke();
      if (draft.points.length >= 3 && draft.kind !== "cliff") {
        var first = worldToScreen(view, draft.points[0][0], draft.points[0][1]);
        ctx.beginPath();
        ctx.moveTo(cursor[0], cursor[1]);
        ctx.lineTo(first[0], first[1]);
        ctx.stroke();
      }
      ctx.setLineDash([]);
    }

    ctx.fillStyle = DRAFT_STROKE;
    draft.points.forEach(function (p) {
      var s = worldToScreen(view, p[0], p[1]);
      ctx.fillRect(s[0] - 2, s[1] - 2, 4, 4);
    });
    ctx.restore();
  }

  /** \brief The in-progress rectangle draft (zoneRectangle/bounds/captureZone tools): a dashed
   *   rectangle from `draft.start` to `draft.current`. */
  function drawRectDraft(ctx, view, draft) {
    if (!draft) return;
    var a = worldToScreen(view, draft.start[0], draft.start[1]);
    var b = worldToScreen(view, draft.current[0], draft.current[1]);
    ctx.save();
    ctx.strokeStyle = DRAFT_STROKE;
    ctx.lineWidth = 2;
    ctx.setLineDash([6, 4]);
    ctx.strokeRect(Math.min(a[0], b[0]), Math.min(a[1], b[1]), Math.abs(b[0] - a[0]), Math.abs(b[1] - a[1]));
    ctx.restore();
  }

  /** \brief The in-progress wall draft (regionWall tool, first click placed): a dashed segment
   *   from `draft.from` to the pointer. */
  function drawWallDraft(ctx, view, draft, pointerWorldMm) {
    if (!draft || !pointerWorldMm) return;
    var a = worldToScreen(view, draft.from[0], draft.from[1]);
    var b = worldToScreen(view, pointerWorldMm[0], pointerWorldMm[1]);
    ctx.save();
    ctx.strokeStyle = DRAFT_STROKE;
    ctx.lineWidth = 2;
    ctx.setLineDash([6, 4]);
    ctx.beginPath();
    ctx.moveTo(a[0], a[1]);
    ctx.lineTo(b[0], b[1]);
    ctx.stroke();
    ctx.restore();
  }

  /** \brief Renders the plan view: terrain shading of the active layer, play bounds, regions,
   *   capture zones, spawn zones, structures, features, objectives, the observer crosshair, the current
   *   selection, the in-progress draft (polygon/rectangle/wall) and the brush cursor, in that draw
   *   order. `ui` carries {selection, selectedVertexIndex, pointerWorldMm, brushRadiusCells, brushActive, polygonDraft,
   *   rectDraft, wallDraft}. */
  function drawPlan(ctx, view, model, ui) {
    ctx.clearRect(0, 0, view.width, view.height);
    ctx.fillStyle = "#181818";
    ctx.fillRect(0, 0, view.width, view.height);
    drawTerrain(ctx, view, model);
    drawPlayBounds(ctx, view, model);
    drawRegions(ctx, view, model);
    drawZones(ctx, view, model);
    drawSpawnZones(ctx, view, model);
    drawStructures(ctx, view, model);
    drawFeatures(ctx, view, model);
    drawObjectives(ctx, view, model);
    drawObserver(ctx, view, model);
    drawSelection(ctx, view, model, ui.selection, ui.selectedVertexIndex);
    drawPolygonDraft(ctx, view, ui.polygonDraft, ui.pointerWorldMm);
    drawRectDraft(ctx, view, ui.rectDraft);
    drawWallDraft(ctx, view, ui.wallDraft, ui.pointerWorldMm);
    drawBrushCursor(ctx, view, ui.pointerWorldMm, ui.brushRadiusCells, ui.brushActive);
  }

  /** \brief Screen pixel of a section-plane point: `alongMm` is the horizontal axis (x for the
   *   x-section, y for the y-section), `zMm` is height. `view` carries the same zoom/pan shape as
   *   the plan view's, plus `zZoom` (screen px per mm of height) and `zPanMm` (world z at the
   *   canvas's vertical centre). */
  function sectionWorldToScreen(view, alongMm, zMm) {
    var pxPerMm = view.zoom / view.cellMm;
    return [
      view.width / 2 + (alongMm - view.panAlongMm) * pxPerMm,
      view.height / 2 - (zMm - view.zPanMm) * view.zZoom,
    ];
  }

  function drawSectionProfiles(ctx, view, model, axis, atMm) {
    var samplesN = 0;
    model.layers.forEach(function (layer) {
      samplesN = Math.max(samplesN, Math.max(layer.width, layer.height) * 2);
    });
    model.layers.forEach(function (layer, i) {
      var values = Editor.geometry.profile(layer, model.cellSizeMm, axis, atMm, samplesN);
      var halfExtentMm = ((axis === "x" ? layer.width : layer.height) - 1) * model.cellSizeMm / 2;
      ctx.save();
      ctx.strokeStyle = i === model.editor.activeLayer ? "rgb(255,255,255)" : "rgba(200,200,200,0.6)";
      ctx.lineWidth = i === model.editor.activeLayer ? 2 : 1;
      ctx.beginPath();
      for (var s = 0; s < values.length; s += 1) {
        var t = s / (values.length - 1);
        var along = -halfExtentMm + t * (2 * halfExtentMm);
        var p = sectionWorldToScreen(view, along, values[s]);
        if (s === 0) ctx.moveTo(p[0], p[1]); else ctx.lineTo(p[0], p[1]);
      }
      ctx.stroke();
      ctx.restore();
    });
  }

  function clipTint(state) {
    if (state === "buried") return "rgba(255,80,60,0.5)";
    if (state === "touching") return "rgba(255,190,60,0.4)";
    return "rgba(200,200,220,0.3)";
  }

  /** \brief The selected object's drag handles in a section view, mirroring editor.js's
   *   sectionHandleAt: leftEdge/rightEdge squares (untilted box/wedge structures, circle
   *   regions/spawn-zones/capture-zones) at the along-axis extent, half way up the z span;
   *   topEdge/bottomEdge squares (untilted box/wedge structures, layer_offset/z_span regions) at the
   *   along-min edge's z extent. */
  function drawSectionSelectionHandles(ctx, view, axis, kind, record, aabb) {
    var alongMin = axis === "x" ? aabb.minX : aabb.minY;
    var alongMax = axis === "x" ? aabb.maxX : aabb.maxY;
    var midZ = (aabb.minZ + aabb.maxZ) / 2;
    var points = [];

    var hasTopBottom = kind === "structure" ? ((record.kind === "box" || record.kind === "wedge") && !Editor.geometry.structureTilted(record)) :
      (kind === "region" && record.extent !== "layer_gap");
    if (hasTopBottom) {
      points.push(sectionWorldToScreen(view, alongMin, aabb.maxZ));
      points.push(sectionWorldToScreen(view, alongMin, aabb.minZ));
    }

    var hasLeftRight = (kind === "structure" && (record.kind === "box" || record.kind === "wedge") && !Editor.geometry.structureTilted(record)) ||
      ((kind === "region" || kind === "spawnZone" || kind === "zone") && record.shape === "circle");
    if (hasLeftRight) {
      points.push(sectionWorldToScreen(view, alongMin, midZ));
      points.push(sectionWorldToScreen(view, alongMax, midZ));
    }

    ctx.save();
    ctx.fillStyle = "rgb(255,220,0)";
    var handleSize = 6;
    points.forEach(function (p) {
      ctx.fillRect(p[0] - handleSize / 2, p[1] - handleSize / 2, handleSize, handleSize);
    });
    ctx.restore();
  }

  // ISSUE 26-10-11-08 Tapered box: untested paths and small leftovers
  function drawSectionObjects(ctx, view, model, axis, atMm, selection) {
    var terrainAt = function (x, y) { return Editor.model.heightMmAt(model.layers[0], model.cellSizeMm, x, y); };
    var terrainAtLayer = function (layerIndex, x, y) {
      var layer = model.layers[layerIndex] || model.layers[0];
      return Editor.model.heightMmAt(layer, model.cellSizeMm, x, y);
    };

    function drawAabb(aabb, sampler) {
      var alongMin = axis === "x" ? aabb.minX : aabb.minY;
      var alongMax = axis === "x" ? aabb.maxX : aabb.maxY;
      var crossMin = axis === "x" ? aabb.minY : aabb.minX;
      var crossMax = axis === "x" ? aabb.maxY : aabb.maxX;
      var crosses = atMm >= crossMin && atMm <= crossMax;
      var state = Editor.geometry.clipState(aabb, sampler);
      var p0 = sectionWorldToScreen(view, alongMin, aabb.minZ);
      var p1 = sectionWorldToScreen(view, alongMax, aabb.maxZ);
      ctx.save();
      ctx.globalAlpha = crosses ? 1 : 0.3;
      ctx.fillStyle = clipTint(state);
      ctx.fillRect(Math.min(p0[0], p1[0]), Math.min(p0[1], p1[1]),
        Math.abs(p1[0] - p0[0]), Math.abs(p1[1] - p0[1]));
      ctx.strokeStyle = "rgba(255,255,255,0.6)";
      ctx.strokeRect(Math.min(p0[0], p1[0]), Math.min(p0[1], p1[1]),
        Math.abs(p1[0] - p0[0]), Math.abs(p1[1] - p0[1]));
      ctx.restore();
    }

    function terrainSamplerFor(aabb) {
      return function () { return [terrainAt((aabb.minX + aabb.maxX) / 2, (aabb.minY + aabb.maxY) / 2)]; };
    }

    model.structures.forEach(function (s) {
      var aabb = Editor.geometry.structureAabb(s, terrainAt);
      drawAabb(aabb, terrainSamplerFor(aabb));
    });
    (model.features || []).forEach(function (f) {
      var aabb = Editor.geometry.featureAabb(f, terrainAt);
      drawAabb(aabb, terrainSamplerFor(aabb));
    });
    model.regions.forEach(function (r) {
      var aabb = Editor.geometry.regionAabb(r, terrainAtLayer);
      drawAabb(aabb, terrainSamplerFor(aabb));
    });
    model.zones.forEach(function (z) {
      var aabb = Editor.geometry.zoneAabb(z, terrainAt);
      drawAabb(aabb, terrainSamplerFor(aabb));
    });
    model.spawnZones.forEach(function (z) {
      var aabb = Editor.geometry.zoneAabb(z, terrainAt);
      drawAabb(aabb, terrainSamplerFor(aabb));
    });
    model.objectives.forEach(function (o) {
      var aabb = Editor.geometry.objectiveAabb(o);
      drawAabb(aabb, terrainSamplerFor(aabb));
    });

    if (selection) {
      var selectedRecord = selectionRecord(model, selection);
      var selectedAabb = selectionAabb(model, selection);
      if (selectedRecord && selectedAabb) {
        var alongMin = axis === "x" ? selectedAabb.minX : selectedAabb.minY;
        var alongMax = axis === "x" ? selectedAabb.maxX : selectedAabb.maxY;
        var p0 = sectionWorldToScreen(view, alongMin, selectedAabb.minZ);
        var p1 = sectionWorldToScreen(view, alongMax, selectedAabb.maxZ);
        ctx.save();
        ctx.strokeStyle = "rgb(255,220,0)";
        ctx.lineWidth = 2;
        ctx.strokeRect(Math.min(p0[0], p1[0]), Math.min(p0[1], p1[1]),
          Math.abs(p1[0] - p0[0]), Math.abs(p1[1] - p0[1]));
        ctx.restore();
        drawSectionSelectionHandles(ctx, view, axis, selection.kind, selectedRecord, selectedAabb);
      }
    }
  }

  /** \brief Renders one section view (axis "x" or "y"): every layer's terrain profile (active
   *   layer bold), then every structure/feature/region/spawn-zone/capture-zone/objective AABB
   *   intersected
   *   with the section plane (tinted by clipState, drawn at 30% alpha when their footprint does
   *   not cross the plane), then the current selection's rect and drag handles on top. */
  function drawSection(ctx, view, model, axis, selection) {
    ctx.clearRect(0, 0, view.width, view.height);
    ctx.fillStyle = "#181818";
    ctx.fillRect(0, 0, view.width, view.height);
    if (!model.editor.observerMm) return;
    var atMm = axis === "x" ? model.editor.observerMm[1] : model.editor.observerMm[0];
    drawSectionProfiles(ctx, view, model, axis, atMm);
    drawSectionObjects(ctx, view, model, axis, atMm, selection);
  }

  window.Editor = window.Editor || {};
  window.Editor.views = {
    teamEffectColor: teamEffectColor,
    worldToScreen: worldToScreen,
    screenToWorld: screenToWorld,
    sectionWorldToScreen: sectionWorldToScreen,
    drawPlan: drawPlan,
    drawSection: drawSection,
    tracePlanShape: tracePlanShape,
    selectionHandles: selectionHandles,
    LOOK_COLORS: LOOK_COLORS,
  };
})();
