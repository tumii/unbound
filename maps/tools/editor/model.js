// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.model: bundle <-> in-memory model, the manifest grammar
 * (map_compile_lib.cpp's parseManifest/serializeManifest), world<->grid
 * mapping and validation. Pure data/logic --
 * png.js/zip.js do the byte-level I/O this file calls into; views.js and
 * editor.js are the only DOM code. Classic script: attaches Editor.model.
 */
(function () {
  "use strict";

  var DEFAULT_FILL_COLOR = [0, 0, 0, 0];
  var DEFAULT_GRID_COLOR = [0.5, 0.5, 0.6, 0.2];
  var DEFAULT_HEIGHT_LINE_COLOR = [0.3, 0.3, 0.3, 0.3];
  var DEFAULT_BOUNDS_COLOR = [0.62, 0.2, 0.95, 1];
  var DEFAULT_BOUNDS_GRID_SPACING_MM = 1000;
  // The DEFAULT_STRUCTURE_*_COLOR values equal unbound/structure/structure_style.hpp's
  // StructureStyle{} (editor_style_defaults_test checks it).
  var DEFAULT_STRUCTURE_FILL_COLOR = [0.8, 0.8, 0.8, 1];
  var DEFAULT_STRUCTURE_GRID_COLOR = [0.744, 0.744, 0.744, 1];
  var DEFAULT_STRUCTURE_OUTLINE_COLOR = [0, 0, 0, 0];
  /** A structure's `outline_color` that takes its base's team colour instead of a colour. */
  var TEAM_OUTLINE = "team";

  /** The PNG file each decoded layer's `samples` array came from (fromBundle fills it). Every
   *  edit of a layer makes a new array, so the file holds exactly the samples of an array that
   *  has an entry. */
  var sourcePngs = new WeakMap();

  var TOP_LEVEL_KEYS = [
    "name", "cell_size_mm", "mirror", "layers", "structures", "regions", "zones",
    "spawn_zones", "objectives", "skybox", "flip_x", "rotate_quarter_turns", "play_bounds",
    "structure_fill_color", "structure_grid_color", "structure_outline_color", "features",
  ];

  /** \brief The bundle's manifest entry name, map_pack.py's manifest_entry_name rule: the one
   *   root-level '*.json' whose name is not 'editor.json'.
   *  \pre exactly one such entry; else throws Error. */
  function manifestEntryName(names) {
    var candidates = names.filter(function (n) {
      return n.indexOf("/") === -1 && n.slice(-5) === ".json" && n !== "editor.json";
    });
    if (candidates.length !== 1) {
      throw new Error(
        "bundle must contain exactly one manifest *.json at its root, found " + candidates.length);
    }
    return candidates[0];
  }

  /** \brief World mm of grid column `c` of a `width`-wide, `cellMm`-pitched layer; the fencepost
   *   extent, world x = 0 at the horizontal centre. Pure. */
  function worldXOfColumn(c, width, cellMm) {
    return -((width - 1) * cellMm) / 2 + c * cellMm;
  }

  /** \brief World mm of PNG row `r` of a `height`-tall layer; row 0 is the map's north (+y) edge.
   *   Pure. */
  function worldYOfRow(r, height, cellMm) {
    return ((height - 1) * cellMm) / 2 - r * cellMm;
  }

  /** \brief Inverse of worldXOfColumn; a fractional column (not rounded). Pure. */
  function columnOfWorldX(xMm, width, cellMm) {
    return (xMm + ((width - 1) * cellMm) / 2) / cellMm;
  }

  /** \brief Inverse of worldYOfRow; a fractional row (not rounded). Pure. */
  function rowOfWorldY(yMm, height, cellMm) {
    return (((height - 1) * cellMm) / 2 - yMm) / cellMm;
  }

  /** \brief Height (mm) of one decoded 16-bit sample value, map_compile_lib.cpp's affine rule. */
  function heightMmOfSample(layer, px) {
    return layer.zZeroMm + px * layer.zStepMm;
  }

  /** \brief Bilinear terrain height (mm) of a layer at world (x, y); clamps
   *  outside the extent. Pure. */
  function heightMmAt(layer, cellMm, xMm, yMm) {
    var fc = columnOfWorldX(xMm, layer.width, cellMm);
    var fr = rowOfWorldY(yMm, layer.height, cellMm);
    var c0 = Math.min(Math.max(Math.floor(fc), 0), layer.width - 1);
    var r0 = Math.min(Math.max(Math.floor(fr), 0), layer.height - 1);
    var c1 = Math.min(c0 + 1, layer.width - 1);
    var r1 = Math.min(r0 + 1, layer.height - 1);
    var tx = Math.min(Math.max(fc - c0, 0), 1);
    var ty = Math.min(Math.max(fr - r0, 0), 1);
    var s00 = layer.samples[r0 * layer.width + c0];
    var s10 = layer.samples[r0 * layer.width + c1];
    var s01 = layer.samples[r1 * layer.width + c0];
    var s11 = layer.samples[r1 * layer.width + c1];
    var top = s00 + (s10 - s00) * tx;
    var bottom = s01 + (s11 - s01) * tx;
    return heightMmOfSample(layer, top + (bottom - top) * ty);
  }

  /** \brief A plan shape's footprint fields alone, manifest key names, from a parsed manifest
   *   object (parsePlanShape's grammar). Pure. */
  function planShapeFromManifest(s) {
    var out = { shape: s.shape };
    if (s.shape === "circle") {
      out.center_mm = s.center_mm.slice();
      out.radius_mm = s.radius_mm;
    } else if (s.shape === "wall") {
      out.from_mm = s.from_mm.slice();
      out.to_mm = s.to_mm.slice();
      out.half_width_mm = s.half_width_mm;
    } else if (s.shape === "polygon") {
      out.points_mm = s.points_mm.map(function (p) { return p.slice(); });
    }
    return out;
  }

  function planShapeToManifest(shape) {
    return planShapeFromManifest(shape);
  }

  /** \brief A region record (manifest keys, every field present with defaults filled in) from a
   *   parsed manifest region object; `fill_color`/`grid_color`/`outline_color` are copies of the
   *   manifest's arrays, `null` when absent (any of them set = a styled region). Pure. */
  function regionRecordFromManifest(r) {
    var out = planShapeFromManifest(r);
    out.sign = r.sign;
    out.extent = r.extent;
    out.base_layer = r.base_layer;
    out.z_min_mm = r.z_min_mm || 0;
    out.z_max_mm = r.z_max_mm || 0;
    out.mirror = r.mirror === undefined ? true : !!r.mirror;
    out.fill_color = r.fill_color ? r.fill_color.slice() : null;
    out.grid_color = r.grid_color ? r.grid_color.slice() : null;
    out.outline_color = r.outline_color ? r.outline_color.slice() : null;
    return out;
  }

  /** \brief The inverse of regionRecordFromManifest: manifest keys with defaults omitted, as
   *   serializeManifest's regionToJson, except that each non-null colour key is written even
   *   where it equals the default (regionToJson omits default components); either re-parses to
   *   the same style. Pure. */
  function regionRecordToManifest(r) {
    var out = planShapeToManifest(r);
    out.sign = r.sign;
    out.extent = r.extent;
    out.base_layer = r.base_layer;
    if (r.extent !== "layer_gap") {
      out.z_min_mm = r.z_min_mm;
      out.z_max_mm = r.z_max_mm;
    }
    if (r.mirror === false) out.mirror = false;
    if (r.fill_color) out.fill_color = r.fill_color.slice();
    if (r.grid_color) out.grid_color = r.grid_color.slice();
    if (r.outline_color) out.outline_color = r.outline_color.slice();
    return out;
  }

  /** \brief A spawn-zone record (manifest keys, defaults filled in) from a parsed manifest
   *   spawn_zone object. `zone` is the linked capture zone's index into `model.zones`, or `null`
   *   when the manifest's `"zone"` key is absent (unlinked). Pure. */
  function zoneRecordFromManifest(z) {
    var out = planShapeFromManifest(z);
    out.team = z.team || 0;
    out.mirror = !!z.mirror;
    out.zone = z.zone === undefined ? null : z.zone;
    out.z_span_mm = z.z_span_mm ? z.z_span_mm.slice() : null;
    return out;
  }

  /** \brief The inverse of zoneRecordFromManifest: manifest keys with defaults omitted (mirror
   *   defaults to false, so it is emitted only when true; `zone` emitted only when not `null`).
   *   Pure. */
  function zoneRecordToManifest(z) {
    var out = planShapeToManifest(z);
    out.team = z.team || 0;
    if (z.mirror) out.mirror = true;
    if (z.zone !== null && z.zone !== undefined) out.zone = z.zone;
    if (z.z_span_mm) out.z_span_mm = z.z_span_mm.slice();
    return out;
  }

  /** \brief A zone record ({...planShape, kind, owner, name, z_span_mm}, manifest keys, defaults
   *   filled in) from a parsed manifest "zones" entry; `owner` defaults to 0, `z_span_mm` to
   *   `null` (no span). `kind` is "capture", "course" or "flag". Pure. */
  function captureZoneRecordFromManifest(z) {
    var out = planShapeFromManifest(z);
    out.kind = z.kind;
    out.owner = z.owner || 0;
    out.name = z.name;
    out.z_span_mm = z.z_span_mm ? z.z_span_mm.slice() : null;
    return out;
  }

  /** \brief The inverse of captureZoneRecordFromManifest: manifest keys with defaults omitted
   *   (`owner` emitted only when non-zero, `z_span_mm` only when set). Pure. */
  function captureZoneRecordToManifest(z) {
    var out = planShapeToManifest(z);
    out.kind = z.kind;
    if (z.owner) out.owner = z.owner;
    out.name = z.name;
    if (z.z_span_mm) out.z_span_mm = z.z_span_mm.slice();
    return out;
  }

  /** \brief An objective record (manifest keys, defaults filled in) from a parsed manifest
   *   objective object. `zone` is the linked zone's index into `model.zones`, or `null` when the
   *   manifest's "zone" key is absent (unlinked). Pure. */
  function objectiveRecordFromManifest(o) {
    return {
      kind: o.kind,
      team: o.team || 0,
      position_mm: o.position_mm.slice(),
      ground_relative: !!o.ground_relative,
      zone: o.zone === undefined ? null : o.zone,
    };
  }

  /** \brief The inverse of objectiveRecordFromManifest: manifest keys with defaults omitted
   *   (ground_relative defaults to false, so it is emitted only when true, the same convention
   *   structureRecordToManifest uses; `zone` is emitted only when it is neither `null` nor
   *   undefined). Pure. */
  function objectiveRecordToManifest(o) {
    var out = { kind: o.kind, team: o.team || 0, position_mm: o.position_mm.slice() };
    if (o.ground_relative) out.ground_relative = true;
    if (o.zone !== null && o.zone !== undefined) out.zone = o.zone;
    return out;
  }

  /** \brief A box's four top insets [neg_x, pos_x, neg_y, pos_y] (mm) from a parsed manifest
   *   structure: its "top_inset_mm" copied, else "top_scale" s converted to (1 - s) * half of each
   *   axis, else [0, 0, 0, 0]. Pure. */
  function topInsetFromManifest(s) {
    if (s.top_inset_mm) return s.top_inset_mm.slice();
    if (s.top_scale !== undefined) {
      var insetX = (1 - s.top_scale) * s.half_mm[0];
      var insetY = (1 - s.top_scale) * s.half_mm[1];
      return [insetX, insetX, insetY, insetY];
    }
    return [0, 0, 0, 0];
  }

  /** \brief True when box record `s`'s `top_inset_mm` equals, element by element, the insets
   *   topInsetFromManifest gives for its `top_scale` and current `half_mm`. Pure. */
  function topInsetMatchesScale(s) {
    if (!s.top_inset_mm) return false;
    var expected = topInsetFromManifest({ top_scale: s.top_scale, half_mm: s.half_mm });
    for (var i = 0; i < 4; i += 1) {
      if (s.top_inset_mm[i] !== expected[i]) return false;
    }
    return true;
  }

  /** \brief True for the structure kinds that may carve their site (box, wedge, frustum,
   *   sphere). Pure. */
  function canCarve(kind) {
    return kind === "box" || kind === "wedge" || kind === "frustum" || kind === "sphere";
  }

  /** \brief A structure record (manifest keys, defaults filled in) from a parsed manifest
   *   structure object. A box record always carries `top_inset_mm` (four numbers, default
   *   [0, 0, 0, 0]; a manifest "top_scale" is converted to insets; a box whose manifest has
   *   "top_scale" also keeps it as `top_scale`) and `cuts` (an array of
   *   `{center_mm, half_mm}` in host-local mm, copied; [] when the manifest has none). A box or
   *   wedge record carries `pitch_deg` and `roll_deg` (default 0). An arc
   *   record carries `slope` (default 0) and `bowl_ends` (default "none"); a bend record the
   *   arc's cross-section keys plus `bend_radius_mm` and `bend_deg`. A box, wedge, frustum or
   *   sphere record carries `carve_terrain` (default false), `carve_bottom_mm` and
   *   `carve_inset_mm` (default 0). A capsule record carries `radius_mm`, `half_length_mm`,
   *   `tilt_deg` and `tilt_toward_deg` (each default 0 but the radius) and no `yaw_deg`. Pure. */
  function structureRecordFromManifest(s) {
    var out = { kind: s.kind, center_mm: s.center_mm.slice() };
    if (s.kind !== "capsule") out.yaw_deg = s.yaw_deg || 0;
    out.ground_relative = !!s.ground_relative;
    out.mirror = s.mirror === undefined ? true : !!s.mirror;
    if (s.kind === "box" || s.kind === "wedge") {
      out.half_mm = s.half_mm.slice();
      out.pitch_deg = s.pitch_deg || 0;
      out.roll_deg = s.roll_deg || 0;
      if (s.kind === "box") {
        out.top_inset_mm = topInsetFromManifest(s);
        if (s.top_scale !== undefined) out.top_scale = s.top_scale;
        out.cuts = (s.cuts || []).map(function (c) {
          return { center_mm: c.center_mm.slice(), half_mm: c.half_mm.slice() };
        });
      }
    } else if (s.kind === "arc") {
      out.radius_mm = s.radius_mm;
      out.length_mm = s.length_mm;
      out.sweep_deg = s.sweep_deg;
      out.sweep_start_deg = s.sweep_start_deg || 0;
      out.concave = s.concave === undefined ? true : !!s.concave;
      out.thickness_mm = s.thickness_mm === undefined ? 300 : s.thickness_mm;
      out.edge = s.edge || "straight";
      out.slope = s.slope || 0;
      out.bowl_ends = s.bowl_ends || "none";
    } else if (s.kind === "bend") {
      out.radius_mm = s.radius_mm;
      out.sweep_deg = s.sweep_deg;
      out.sweep_start_deg = s.sweep_start_deg || 0;
      out.concave = s.concave === undefined ? true : !!s.concave;
      out.thickness_mm = s.thickness_mm === undefined ? 300 : s.thickness_mm;
      out.edge = s.edge || "straight";
      out.bend_radius_mm = s.bend_radius_mm;
      out.bend_deg = s.bend_deg;
    } else if (s.kind === "frustum") {
      out.bottom_radius_mm = s.bottom_radius_mm;
      out.top_radius_mm = s.top_radius_mm;
      out.half_height_mm = s.half_height_mm;
    } else if (s.kind === "sphere") {
      out.radius_mm = s.radius_mm;
    } else if (s.kind === "capsule") {
      out.radius_mm = s.radius_mm;
      out.half_length_mm = s.half_length_mm || 0;
      out.tilt_deg = s.tilt_deg || 0;
      out.tilt_toward_deg = s.tilt_toward_deg || 0;
    }
    if (canCarve(s.kind)) {
      out.carve_terrain = !!s.carve_terrain;
      out.carve_bottom_mm = s.carve_bottom_mm || 0;
      out.carve_inset_mm = s.carve_inset_mm || 0;
    }
    out.fill_color = s.fill_color ? s.fill_color.slice() : null;
    out.grid_color = s.grid_color ? s.grid_color.slice() : null;
    out.outline_color = s.outline_color ? s.outline_color.slice() : null;
    return out;
  }

  /** \brief The inverse of structureRecordFromManifest: manifest keys with defaults omitted;
   *   a box or wedge writes "pitch_deg" and "roll_deg" each only when non-zero; a box writes
   *   "top_inset_mm" only when one of its insets is non-zero and "cuts" only when it has at
   *   least one. A box with `top_scale` whose top_inset_mm still equals (1 - top_scale) *
   *   half_mm per side (topInsetFromManifest's rule, with the current half_mm) writes
   *   "top_scale" and no "top_inset_mm"; otherwise the insets rule; a record with
   *   `carve_terrain` writes "carve_terrain": true and "carve_bottom_mm" / "carve_inset_mm" when
   *   non-zero (neither without carve_terrain); a capsule writes "radius_mm" and
   *   "half_length_mm" always, "tilt_deg" and "tilt_toward_deg" only when non-zero, and never
   *   "yaw_deg". Pure. */
  function structureRecordToManifest(s) {
    var out = { kind: s.kind, center_mm: s.center_mm.slice() };
    if (s.yaw_deg && s.kind !== "capsule") out.yaw_deg = s.yaw_deg;
    if (s.kind === "box" || s.kind === "wedge") {
      out.half_mm = s.half_mm.slice();
      if (s.pitch_deg) out.pitch_deg = s.pitch_deg;
      if (s.roll_deg) out.roll_deg = s.roll_deg;
      if (s.kind === "box" && s.top_scale !== undefined && topInsetMatchesScale(s)) {
        out.top_scale = s.top_scale;
      } else if (
          s.kind === "box" && s.top_inset_mm && s.top_inset_mm.some(function (v) { return v !== 0; })) {
        out.top_inset_mm = s.top_inset_mm.slice();
      }
      if (s.kind === "box" && s.cuts && s.cuts.length > 0) {
        out.cuts = s.cuts.map(function (c) {
          return { center_mm: c.center_mm.slice(), half_mm: c.half_mm.slice() };
        });
      }
    } else if (s.kind === "arc") {
      out.radius_mm = s.radius_mm;
      out.length_mm = s.length_mm;
      out.sweep_deg = s.sweep_deg;
      if (s.sweep_start_deg) out.sweep_start_deg = s.sweep_start_deg;
      if (s.concave === false) out.concave = false;
      if (s.thickness_mm !== undefined && s.thickness_mm !== 300) out.thickness_mm = s.thickness_mm;
      if (s.edge && s.edge !== "straight") out.edge = s.edge;
      if (s.slope) out.slope = s.slope;
      if (s.bowl_ends && s.bowl_ends !== "none") out.bowl_ends = s.bowl_ends;
    } else if (s.kind === "bend") {
      out.radius_mm = s.radius_mm;
      out.sweep_deg = s.sweep_deg;
      if (s.sweep_start_deg) out.sweep_start_deg = s.sweep_start_deg;
      if (s.concave === false) out.concave = false;
      if (s.thickness_mm !== undefined && s.thickness_mm !== 300) out.thickness_mm = s.thickness_mm;
      if (s.edge && s.edge !== "straight") out.edge = s.edge;
      out.bend_radius_mm = s.bend_radius_mm;
      out.bend_deg = s.bend_deg;
    } else if (s.kind === "frustum") {
      out.bottom_radius_mm = s.bottom_radius_mm;
      out.top_radius_mm = s.top_radius_mm;
      out.half_height_mm = s.half_height_mm;
    } else if (s.kind === "sphere") {
      out.radius_mm = s.radius_mm;
    } else if (s.kind === "capsule") {
      writeCapsuleShape(out, s);
    }
    if (s.ground_relative) out.ground_relative = true;
    if (s.mirror === false) out.mirror = false;
    if (canCarve(s.kind) && s.carve_terrain) {
      out.carve_terrain = true;
      if (s.carve_bottom_mm) out.carve_bottom_mm = s.carve_bottom_mm;
      if (s.carve_inset_mm) out.carve_inset_mm = s.carve_inset_mm;
    }
    if (s.fill_color) out.fill_color = s.fill_color.slice();
    if (s.grid_color) out.grid_color = s.grid_color.slice();
    if (s.outline_color) out.outline_color = s.outline_color.slice();
    return out;
  }

  /** \brief Writes a capsule's shape keys onto `out`: "radius_mm" and "half_length_mm" always,
   *   "tilt_deg" and "tilt_toward_deg" only when non-zero, as serializeManifest's capsule. */
  function writeCapsuleShape(out, s) {
    out.radius_mm = s.radius_mm;
    out.half_length_mm = s.half_length_mm || 0;
    if (s.tilt_deg) out.tilt_deg = s.tilt_deg;
    if (s.tilt_toward_deg) out.tilt_toward_deg = s.tilt_toward_deg;
  }

  /** \brief A feature record from a parsed manifest "features" entry. `form` is "blocks" when the
   *   entry has "blocks", else "cliff" for look cliff, else "capsule". Common fields: `look`,
   *   `seed` (null when absent; the bake's default is the entry's index), `mirror` (default
   *   true), the three colours (null when absent). The capsule form adds `center_mm`,
   *   `radius_mm`, `half_length_mm`, `tilt_deg`, `tilt_toward_deg` (defaults 0) and
   *   `ground_relative` (default false); the cliff form `points_mm`, `half_width_mm`, `z_mm`;
   *   the blocks form `blocks`, each through structureRecordFromManifest. Pure. */
  function featureRecordFromManifest(f) {
    var out = {
      look: f.look,
      seed: f.seed === undefined ? null : f.seed,
      mirror: f.mirror === undefined ? true : !!f.mirror,
      fill_color: f.fill_color ? f.fill_color.slice() : null,
      grid_color: f.grid_color ? f.grid_color.slice() : null,
      outline_color: f.outline_color ? f.outline_color.slice() : null,
    };
    if (f.blocks) {
      out.form = "blocks";
      out.blocks = f.blocks.map(structureRecordFromManifest);
    } else if (f.look === "cliff") {
      out.form = "cliff";
      out.points_mm = (f.points_mm || []).map(function (p) { return p.slice(); });
      out.half_width_mm = f.half_width_mm;
      out.z_mm = f.z_mm ? f.z_mm.slice() : [0, 0];
    } else {
      out.form = "capsule";
      out.center_mm = f.center_mm ? f.center_mm.slice() : [0, 0, 0];
      out.radius_mm = f.radius_mm;
      out.half_length_mm = f.half_length_mm || 0;
      out.tilt_deg = f.tilt_deg || 0;
      out.tilt_toward_deg = f.tilt_toward_deg || 0;
      out.ground_relative = !!f.ground_relative;
    }
    return out;
  }

  /** \brief The inverse of featureRecordFromManifest: "look"; "seed" only when not null;
   *   "mirror": false only when false; each colour only when set; then the form's keys (capsule:
   *   writeCapsuleShape's keys after "center_mm", "ground_relative" only when true; cliff:
   *   "points_mm", "half_width_mm", "z_mm" always; blocks: each through
   *   structureRecordToManifest). Pure. */
  function featureRecordToManifest(r) {
    var out = { look: r.look };
    if (r.seed !== null && r.seed !== undefined) out.seed = r.seed;
    if (r.mirror === false) out.mirror = false;
    if (r.fill_color) out.fill_color = r.fill_color.slice();
    if (r.grid_color) out.grid_color = r.grid_color.slice();
    if (r.outline_color) out.outline_color = r.outline_color.slice();
    if (r.form === "blocks") {
      out.blocks = r.blocks.map(structureRecordToManifest);
    } else if (r.form === "cliff") {
      out.points_mm = r.points_mm.map(function (p) { return p.slice(); });
      out.half_width_mm = r.half_width_mm;
      out.z_mm = r.z_mm.slice();
    } else {
      out.center_mm = r.center_mm.slice();
      writeCapsuleShape(out, r);
      if (r.ground_relative) out.ground_relative = true;
    }
    return out;
  }

  function colorEquals(a, b) {
    if (!a || !b) return a === b;
    for (var i = 0; i < 4; i += 1) {
      if (a[i] !== b[i]) return false;
    }
    return true;
  }

  function addColorIfSet(out, key, color, def) {
    if (color && !colorEquals(color, def)) out[key] = color.slice();
  }

  /** \brief A layer's manifest entry: "heightmap", "z_zero_mm" and "z_step_mm" as held (not
   *   rounded), "bounded" only when true, each colour only when set and not its default,
   *   "fade_color" and "fade_heights_mm" each only when set (copied). Pure. */
  function layerRecordToManifest(layer) {
    var out = { heightmap: layer.heightmapName };
    out.z_zero_mm = layer.zZeroMm;
    out.z_step_mm = layer.zStepMm;
    if (layer.bounded) out.bounded = true;
    addColorIfSet(out, "fill_color", layer.fillColor, DEFAULT_FILL_COLOR);
    addColorIfSet(out, "grid_color", layer.gridColor, DEFAULT_GRID_COLOR);
    addColorIfSet(out, "height_line_color", layer.heightLineColor, DEFAULT_HEIGHT_LINE_COLOR);
    if (layer.fadeColor) out.fade_color = layer.fadeColor.slice();
    if (layer.fadeHeightsMm) out.fade_heights_mm = layer.fadeHeightsMm.slice();
    return out;
  }

  function playBoundsToManifestJson(model) {
    var hasBounds = !!model.playBounds;
    var colorSet = !!model.boundsColor && !colorEquals(model.boundsColor, DEFAULT_BOUNDS_COLOR);
    var spacingSet = model.boundsGridSpacingMm !== null && model.boundsGridSpacingMm !== undefined &&
      model.boundsGridSpacingMm !== DEFAULT_BOUNDS_GRID_SPACING_MM;
    if (!hasBounds && !colorSet && !spacingSet) return null;
    var out = {};
    if (hasBounds && model.playBounds.shape === "circle") {
      out.shape = "circle";
      out.center_mm = model.playBounds.centerMm.slice();
      out.radius_mm = model.playBounds.radiusMm;
    } else if (hasBounds) {
      out.x_mm = model.playBounds.xMm.slice();
      out.y_mm = model.playBounds.yMm.slice();
    }
    if (colorSet) out.color = model.boundsColor.slice();
    if (spacingSet) out.grid_spacing_mm = model.boundsGridSpacingMm;
    return out;
  }

  /** \brief Build the model from bundle entries: finds the manifest
   *  (map_pack.py's manifest_entry_name rule), decodes every referenced PNG,
   *  keeps unknown top-level keys in `extra`, every non-decoded entry in
   *  `otherFiles` (an object without a prototype, so every file name, "constructor" and
   *  "__proto__" too, is a plain key), and `editor.json` when present (defaults otherwise).
   *  Remembers each layer PNG's bytes for toBundle.
   *  \pre one manifest; every referenced PNG present with matching dimensions;
   *  else rejects Error with the same wording as check_bundle's findings. */
  async function fromBundle(entries) {
    var names = Object.keys(entries);
    var manifestName = manifestEntryName(names);
    var manifest = JSON.parse(new TextDecoder("utf-8").decode(entries[manifestName]));

    var model = {
      name: manifest.name || "",
      manifestFileName: manifestName,
      cellSizeMm: manifest.cell_size_mm,
      mirror: manifest.mirror || "none",
      flipX: !!manifest.flip_x,
      rotateQuarterTurns: manifest.rotate_quarter_turns || 0,
      layers: [],
      structures: (manifest.structures || []).map(structureRecordFromManifest),
      features: (manifest.features || []).map(featureRecordFromManifest),
      regions: (manifest.regions || []).map(regionRecordFromManifest),
      zones: (manifest.zones || []).map(captureZoneRecordFromManifest),
      spawnZones: (manifest.spawn_zones || []).map(zoneRecordFromManifest),
      objectives: (manifest.objectives || []).map(objectiveRecordFromManifest),
      skybox: manifest.skybox || null,
      playBounds: null,
      boundsColor: null,
      boundsGridSpacingMm: null,
      structureFillColor: manifest.structure_fill_color ? manifest.structure_fill_color.slice() : null,
      structureGridColor: manifest.structure_grid_color ? manifest.structure_grid_color.slice() : null,
      structureOutlineColor:
        manifest.structure_outline_color ? manifest.structure_outline_color.slice() : null,
      extra: {},
      otherFiles: Object.create(null),
      editor: { observerMm: null, activeLayer: 0, planZoom: 1 },
    };

    Object.keys(manifest).forEach(function (key) {
      if (TOP_LEVEL_KEYS.indexOf(key) === -1) model.extra[key] = manifest[key];
    });

    if (manifest.play_bounds) {
      var pb = manifest.play_bounds;
      if (pb.shape === "circle" && pb.center_mm && pb.radius_mm !== undefined) {
        model.playBounds = { shape: "circle", centerMm: pb.center_mm.slice(), radiusMm: pb.radius_mm };
      } else if (pb.x_mm && pb.y_mm) {
        model.playBounds = { xMm: pb.x_mm.slice(), yMm: pb.y_mm.slice() };
      }
      if (pb.color) model.boundsColor = pb.color.slice();
      if (pb.grid_spacing_mm !== undefined) model.boundsGridSpacingMm = pb.grid_spacing_mm;
    }

    var decoded = Object.create(null);
    decoded[manifestName] = true;

    var layer0Dims = null;
    var layersJson = manifest.layers || [];
    for (var i = 0; i < layersJson.length; i += 1) {
      var lj = layersJson[i];
      if (Object.prototype.hasOwnProperty.call(lj, "kind_mask")) {
        throw new Error("layer " + i + " kind_mask: not supported");
      }
      var heightmapBytes = entries[lj.heightmap];
      if (!heightmapBytes) {
        throw new Error("layer " + i + " heightmap '" + lj.heightmap + "': missing from bundle");
      }
      var decodedHeightmap = await Editor.png.decodeGray(heightmapBytes);
      if (decodedHeightmap.bitDepth !== 16) {
        throw new Error(
          "layer " + i + " heightmap '" + lj.heightmap + "': bit depth " +
          decodedHeightmap.bitDepth + ", expected 16");
      }
      if (layer0Dims === null) {
        layer0Dims = [decodedHeightmap.width, decodedHeightmap.height];
      } else if (decodedHeightmap.width !== layer0Dims[0] || decodedHeightmap.height !== layer0Dims[1]) {
        throw new Error(
          "layer " + i + " heightmap '" + lj.heightmap + "': dimensions " +
          decodedHeightmap.width + "x" + decodedHeightmap.height + " differ from layer 0's " +
          layer0Dims[0] + "x" + layer0Dims[1]);
      }
      decoded[lj.heightmap] = true;
      sourcePngs.set(decodedHeightmap.samples, heightmapBytes);

      model.layers.push({
        heightmapName: lj.heightmap,
        width: decodedHeightmap.width,
        height: decodedHeightmap.height,
        samples: decodedHeightmap.samples,
        zZeroMm: lj.z_zero_mm,
        zStepMm: lj.z_step_mm,
        bounded: lj.bounded === true,
        fillColor: lj.fill_color ? lj.fill_color.slice() : null,
        gridColor: lj.grid_color ? lj.grid_color.slice() : null,
        heightLineColor: lj.height_line_color ? lj.height_line_color.slice() : null,
        fadeColor: lj.fade_color ? lj.fade_color.slice() : null,
        fadeHeightsMm: lj.fade_heights_mm ? lj.fade_heights_mm.slice() : null,
      });
    }

    decoded["editor.json"] = true;

    names.forEach(function (name) {
      if (!decoded[name]) model.otherFiles[name] = entries[name];
    });

    if (entries["editor.json"]) {
      try {
        var editorJson = JSON.parse(new TextDecoder("utf-8").decode(entries["editor.json"]));
        model.editor.observerMm = editorJson.observer_mm || null;
        model.editor.activeLayer = editorJson.active_layer || 0;
        model.editor.planZoom = editorJson.plan_zoom || 1;
      } catch (parseError) {
        model.editor = { observerMm: null, activeLayer: 0, planZoom: 1 };
      }
    }

    return model;
  }

  /** \brief The manifest JSON object for the model. Each record writes its keys and omits
   *   those equal to the grammar's default (parseManifest's defaults); numbers are written as the
   *   model holds them. Opening a manifest with fromBundle and writing it with toManifest gives
   *   back every key and value of the source except keys whose source value is the default
   *   (e.g. "mirror": "none", "yaw_deg": 0, "ground_relative": false, an empty "objectives").
   *   Pure. */
  function toManifest(model) {
    var out = {};
    if (model.name) out.name = model.name;
    out.cell_size_mm = Math.round(model.cellSizeMm);
    if (model.mirror && model.mirror !== "none") out.mirror = model.mirror;
    out.layers = model.layers.map(layerRecordToManifest);
    if (model.structures.length) out.structures = model.structures.map(structureRecordToManifest);
    if (model.features && model.features.length) {
      out.features = model.features.map(featureRecordToManifest);
    }
    if (model.regions.length) out.regions = model.regions.map(regionRecordToManifest);
    if (model.zones.length) out.zones = model.zones.map(captureZoneRecordToManifest);
    if (model.spawnZones.length) out.spawn_zones = model.spawnZones.map(zoneRecordToManifest);
    if (model.objectives.length) out.objectives = model.objectives.map(objectiveRecordToManifest);
    if (model.skybox) out.skybox = model.skybox;
    if (model.flipX) out.flip_x = true;
    if (model.rotateQuarterTurns) out.rotate_quarter_turns = model.rotateQuarterTurns;
    var playBounds = playBoundsToManifestJson(model);
    if (playBounds) out.play_bounds = playBounds;
    addColorIfSet(out, "structure_fill_color", model.structureFillColor, DEFAULT_STRUCTURE_FILL_COLOR);
    addColorIfSet(out, "structure_grid_color", model.structureGridColor, DEFAULT_STRUCTURE_GRID_COLOR);
    addColorIfSet(
      out, "structure_outline_color", model.structureOutlineColor, DEFAULT_STRUCTURE_OUTLINE_COLOR);
    Object.keys(model.extra || {}).forEach(function (key) { out[key] = model.extra[key]; });
    return out;
  }

  /** \brief Encode the model back to bundle entries: every layer PNG, the manifest (toManifest,
   *   2-space indent, trailing newline), editor.json, and otherFiles verbatim; a layer's image, the
   *   manifest and editor.json each win over an entry of otherFiles with their name. A layer PNG
   *   is the bytes fromBundle read when the layer's samples are still that file's array, else a new
   *   encoding (16-bit gray). The result has no prototype, so every name is a plain key. */
  async function toBundle(model) {
    var manifest = toManifest(model);
    var manifestName = model.manifestFileName || (model.name ? model.name + ".json" : "map.json");
    var out = Object.create(null);
    Object.keys(model.otherFiles).forEach(function (name) { out[name] = model.otherFiles[name]; });

    for (var i = 0; i < model.layers.length; i += 1) {
      var layer = model.layers[i];
      out[layer.heightmapName] = sourcePngs.get(layer.samples) ||
        await Editor.png.encodeGray(layer.width, layer.height, 16, layer.samples);
    }

    out[manifestName] = new TextEncoder().encode(JSON.stringify(manifest, null, 2) + "\n");
    out["editor.json"] = new TextEncoder().encode(JSON.stringify({
      observer_mm: model.editor.observerMm,
      active_layer: model.editor.activeLayer,
      plan_zoom: model.editor.planZoom,
    }, null, 2) + "\n");

    return out;
  }

  function planShapeAnchor(shape) {
    if (shape.shape === "circle") return [shape.center_mm[0], shape.center_mm[1]];
    if (shape.shape === "wall") {
      return [(shape.from_mm[0] + shape.to_mm[0]) / 2, (shape.from_mm[1] + shape.to_mm[1]) / 2];
    }
    var sumX = 0;
    var sumY = 0;
    shape.points_mm.forEach(function (p) { sumX += p[0]; sumY += p[1]; });
    var n = shape.points_mm.length || 1;
    return [sumX / n, sumY / n];
  }

  /** \brief The team a spawn zone appears as in the editor: unlinked -> its own team; linked ->
   *   the zone's authored owner when its own team is 0, else its own team. The editor has no live
   *   ownership, so this is world/spawn_zone.hpp's effectiveSpawnZoneTeam with an empty
   *   `zone_owners`, except that an unowned flag zone gives 0 (drawn in team 0's colour) and not
   *   k_zone_neutral. Pure. */
  function effectiveSpawnZoneTeam(model, spawnZoneRecord) {
    if (spawnZoneRecord.zone === null || spawnZoneRecord.zone === undefined) {
      return spawnZoneRecord.team || 0;
    }
    var zone = model.zones[spawnZoneRecord.zone];
    if (!zone) return spawnZoneRecord.team || 0;
    return spawnZoneRecord.team || zone.owner || 0;
  }

  /** \brief Findings (strings, empty = ok) per the Validation list in Design. Pure.
   *  \detail Flag zones and objective links (an objective whose `zone` is `null` or undefined is
   *   unlinked and gives none of the link findings):
   *   - "objective <i>: zone <z> does not exist": a link outside `model.zones`;
   *   - "objective <i>: zone <z> is not of kind flag": a link to a zone of another kind;
   *   - "objective <i>: a stand linked to a zone needs team 0": any linked objective with a team,
   *     in addition to one of the two above;
   *   - "zone <i>: a flag zone needs owner 0";
   *   - "zone <i>: a flag zone needs exactly one linked flag stand": none, or more than one.
   *   Structures: "structure <i>: a team outline needs a spawn zone" for an `outline_color` of
   *   TEAM_OUTLINE in a model without spawn zones. */
  function validate(model) {
    var findings = [];

    if (!Number.isInteger(model.cellSizeMm) || model.cellSizeMm <= 0) {
      findings.push("cell_size_mm must be a positive integer");
    }
    var refine = model.extra ? model.extra.refine : undefined;
    if (Number.isInteger(refine) && refine > 1 && Number.isInteger(model.cellSizeMm) &&
        model.cellSizeMm % refine !== 0) {
      findings.push("cell_size_mm must be a multiple of refine");
    }

    var width = model.layers.length ? model.layers[0].width : 0;
    var height = model.layers.length ? model.layers[0].height : 0;
    model.layers.forEach(function (layer, i) {
      if (layer.width !== width || layer.height !== height) {
        findings.push(
          "layer " + i + " dimensions " + layer.width + "x" + layer.height +
          " differ from layer 0's " + width + "x" + height);
      }
    });

    for (var li = 1; li < model.layers.length; li += 1) {
      var below = model.layers[li - 1];
      var above = model.layers[li];
      if (below.width !== above.width || below.height !== above.height) continue;
      for (var cell = 0; cell < above.samples.length; cell += 1) {
        var belowMm = below.zZeroMm + below.samples[cell] * below.zStepMm;
        var aboveMm = above.zZeroMm + above.samples[cell] * above.zStepMm;
        if (aboveMm < belowMm) {
          var x = cell % above.width;
          var y = Math.floor(cell / above.width);
          findings.push(
            "layer " + li + " dips below layer " + (li - 1) + " at cell (" + x + ", " + y + ")");
          break;
        }
      }
    }

    function checkShape(shape, where) {
      if (shape.shape === "polygon" && (!shape.points_mm || shape.points_mm.length < 3)) {
        findings.push(where + ": polygon must have at least 3 points");
      }
      if (shape.shape === "circle" && !(shape.radius_mm > 0)) {
        findings.push(where + ": radius_mm must be > 0");
      }
      if (shape.shape === "wall" && !(shape.half_width_mm > 0)) {
        findings.push(where + ": half_width_mm must be > 0");
      }
    }

    model.regions.forEach(function (r, i) {
      checkShape(r, "region " + i);
      if (r.extent !== "layer_gap" && !(r.z_min_mm < r.z_max_mm)) {
        findings.push("region " + i + ": z_min_mm must be < z_max_mm");
      }
    });

    model.zones.forEach(function (z, i) {
      checkShape(z, "zone " + i);
      if (z.owner < 0 || z.owner > 4) findings.push("zone " + i + ": owner must be in [0, 4]");
      if (!z.name) findings.push("zone " + i + ": name must not be empty");
      for (var j = 0; j < i; j += 1) {
        if (model.zones[j].name === z.name) findings.push("zone " + i + ": duplicate name \"" + z.name + "\"");
      }
      if (z.z_span_mm && !(z.z_span_mm[0] < z.z_span_mm[1])) {
        findings.push("zone " + i + ": z span min must be below max");
      }
      if (z.kind === "flag") {
        if (z.owner) findings.push("zone " + i + ": a flag zone needs owner 0");
        var stands = model.objectives.filter(function (o) { return o.zone === i; });
        if (stands.length !== 1) {
          findings.push("zone " + i + ": a flag zone needs exactly one linked flag stand");
        }
      }
    });

    model.spawnZones.forEach(function (z, i) {
      checkShape(z, "spawn_zone " + i);
      if (z.team < 0 || z.team > 4) findings.push("spawn_zone " + i + ": team must be in [0, 4]");
      if (z.zone !== null && z.zone !== undefined && (z.zone < 0 || z.zone >= model.zones.length)) {
        findings.push("spawn_zone " + i + ": zone " + z.zone + " does not exist");
      }
      if (z.z_span_mm && !(z.z_span_mm[0] < z.z_span_mm[1])) {
        findings.push("spawn zone " + i + ": z span min must be below max");
      }
    });

    model.objectives.forEach(function (o, i) {
      if (o.team < 0 || o.team > 4) findings.push("objective " + i + ": team must be in [0, 4]");
      if (o.zone === null || o.zone === undefined) return;
      var zone = model.zones[o.zone];
      if (!zone) {
        findings.push("objective " + i + ": zone " + o.zone + " does not exist");
      } else if (zone.kind !== "flag") {
        findings.push("objective " + i + ": zone " + o.zone + " is not of kind flag");
      }
      if (o.team) findings.push("objective " + i + ": a stand linked to a zone needs team 0");
    });

    function checkCapsule(r, where) {
      if (!(r.radius_mm > 0)) findings.push(where + ": radius_mm must be > 0");
      if (!(r.half_length_mm >= 0)) findings.push(where + ": half_length_mm must be >= 0");
      if (!(r.tilt_deg >= 0 && r.tilt_deg <= 90)) findings.push(where + ": tilt_deg must be in [0, 90]");
    }

    function checkStructure(s, where) {
      if (s.kind === "box" || s.kind === "wedge") {
        s.half_mm.forEach(function (h) {
          if (!(h > 0)) findings.push(where + ": half_mm must be > 0");
        });
        var inset = s.top_inset_mm || [0, 0, 0, 0];
        if (s.kind === "box" &&
            (!(2 * s.half_mm[0] - inset[0] - inset[1] > 0) || !(2 * s.half_mm[1] - inset[2] - inset[3] > 0))) {
          findings.push(where + ": top face has no area");
        }
      } else if (s.kind === "arc") {
        if (!(s.radius_mm > 0)) findings.push(where + ": radius_mm must be > 0");
        if (!(s.length_mm > 0)) findings.push(where + ": length_mm must be > 0");
        if (!(s.thickness_mm > 0)) findings.push(where + ": thickness_mm must be > 0");
        if (s.bowl_ends && s.bowl_ends !== "none") {
          if (s.slope) findings.push(where + ": bowl_ends needs a level pipe");
          if (Math.abs(s.sweep_start_deg + s.sweep_deg / 2) > 1e-6) {
            findings.push(where + ": bowl_ends needs a sweep centred below the axis");
          }
          if (s.sweep_deg > 180) findings.push(where + ": bowl_ends needs a sweep of at most 180 degrees");
        }
      } else if (s.kind === "bend") {
        if (!(s.radius_mm > 0)) findings.push(where + ": radius_mm must be > 0");
        if (!(s.thickness_mm >= 0)) findings.push(where + ": thickness_mm must be >= 0 on a bend");
        if (!(s.sweep_deg > 0)) findings.push(where + ": sweep_deg must be > 0 on a bend");
        if (!(s.bend_deg > 0 && s.bend_deg <= 360)) findings.push(where + ": bend_deg must be in (0, 360]");
        if (!(s.bend_radius_mm >= 0)) findings.push(where + ": bend_radius_mm must be >= 0");
        if (s.bend_radius_mm > 0 && s.bend_radius_mm < s.radius_mm + (s.concave ? s.thickness_mm : 0)) {
          findings.push(where + ": bend_radius_mm must be >= radius_mm (+ thickness_mm when concave)");
        }
        var sweepEnd = s.sweep_start_deg + s.sweep_deg;
        if (s.bend_radius_mm === 0 && !((s.sweep_start_deg >= 0 && sweepEnd <= 180) ||
                                        (s.sweep_start_deg >= -180 && sweepEnd <= 0))) {
          findings.push(where + ": a bowl needs its cross-section within [0, 180] or [-180, 0] degrees");
        }
      } else if (s.kind === "frustum") {
        if (!(s.bottom_radius_mm > 0)) findings.push(where + ": bottom_radius_mm must be > 0");
        if (!(s.top_radius_mm >= 0)) findings.push(where + ": top_radius_mm must be >= 0");
        if (!(s.half_height_mm > 0)) findings.push(where + ": half_height_mm must be > 0");
      } else if (s.kind === "sphere") {
        if (!(s.radius_mm > 0)) findings.push(where + ": radius_mm must be > 0");
      } else if (s.kind === "capsule") {
        checkCapsule(s, where);
      }
    }

    model.structures.forEach(function (s, i) {
      checkStructure(s, "structure " + i);
      if (s.outline_color === TEAM_OUTLINE && model.spawnZones.length === 0) {
        findings.push("structure " + i + ": a team outline needs a spawn zone");
      }
    });

    (model.features || []).forEach(function (f, i) {
      var where = "features[" + i + "]";
      if (f.look !== "rock" && f.look !== "cliff" && f.look !== "crystal") {
        findings.push(where + ": look must be rock, cliff or crystal");
      }
      if (f.seed !== null && f.seed !== undefined &&
          !(Number.isInteger(f.seed) && f.seed >= 0 && f.seed <= 4294967295)) {
        findings.push(where + ": seed must be an integer in [0, 4294967295]");
      }
      if (f.form === "capsule") {
        checkCapsule(f, where);
      } else if (f.form === "cliff") {
        var pts = f.points_mm || [];
        if (pts.length < 2 || pts.length > 64) findings.push(where + ": cliff needs 2 to 64 points");
        if (!(f.half_width_mm > 0)) findings.push(where + ": half_width_mm must be > 0");
        if (!(f.z_mm && f.z_mm[0] < f.z_mm[1])) {
          findings.push(where + ": z_mm must be [bottom, top] with bottom < top");
        }
        for (var k = 0; k + 1 < pts.length; k += 1) {
          if (pts[k][0] === pts[k + 1][0] && pts[k][1] === pts[k + 1][1]) {
            findings.push(where + ": cliff points " + k + " and " + (k + 1) + " coincide");
          }
        }
      } else if (f.form === "blocks") {
        if (!Array.isArray(f.blocks) || f.blocks.length === 0) {
          findings.push(where + ": blocks must be a non-empty array");
        } else {
          f.blocks.forEach(function (b, j) { checkStructure(b, where + ".blocks[" + j + "]"); });
        }
      }
    });

    if (model.playBounds) {
      var b = model.playBounds;
      var isCircle = b.shape === "circle";
      if (isCircle && !(b.radiusMm > 0)) {
        findings.push("play_bounds.radius_mm must be > 0");
      } else if (!isCircle && (!(b.xMm[0] < b.xMm[1]) || !(b.yMm[0] < b.yMm[1]))) {
        findings.push("play_bounds: min must be < max on both axes");
      }
      var boxX = isCircle ? [b.centerMm[0] - b.radiusMm, b.centerMm[0] + b.radiusMm] : b.xMm;
      var boxY = isCircle ? [b.centerMm[1] - b.radiusMm, b.centerMm[1] + b.radiusMm] : b.yMm;
      var boundsContain = function (x, y) {
        if (isCircle) {
          var dx = x - b.centerMm[0];
          var dy = y - b.centerMm[1];
          return dx * dx + dy * dy <= b.radiusMm * b.radiusMm;
        }
        return x >= b.xMm[0] && x <= b.xMm[1] && y >= b.yMm[0] && y <= b.yMm[1];
      };
      var halfWidthMm = ((width - 1) * model.cellSizeMm) / 2;
      var halfHeightMm = ((height - 1) * model.cellSizeMm) / 2;
      if (boxX[0] < -halfWidthMm || boxX[1] > halfWidthMm ||
          boxY[0] < -halfHeightMm || boxY[1] > halfHeightMm) {
        findings.push("play_bounds lies outside the map extent");
      }
      model.spawnZones.forEach(function (z, i) {
        var anchor = planShapeAnchor(z);
        if (!boundsContain(anchor[0], anchor[1])) {
          findings.push("spawn_zone " + i + " anchor outside play_bounds");
        }
      });
      model.zones.forEach(function (z, i) {
        var anchor = planShapeAnchor(z);
        if (!boundsContain(anchor[0], anchor[1])) {
          findings.push("zone " + i + " anchor outside play_bounds");
        }
      });
      model.objectives.forEach(function (o, i) {
        if (!boundsContain(o.position_mm[0], o.position_mm[1])) {
          findings.push("objective " + i + " outside play_bounds");
        }
      });
    }

    if (model.skybox && model.skybox.face_size !== undefined) {
      var faceSize = model.skybox.face_size;
      var isPowerOfTwo = faceSize >= 64 && faceSize <= 2048 && (faceSize & (faceSize - 1)) === 0;
      if (!isPowerOfTwo) findings.push("skybox.face_size must be a power of two in [64, 2048]");
    }

    return findings;
  }

  window.Editor = window.Editor || {};
  window.Editor.model = {
    fromBundle: fromBundle,
    toManifest: toManifest,
    toBundle: toBundle,
    validate: validate,
    worldXOfColumn: worldXOfColumn,
    worldYOfRow: worldYOfRow,
    columnOfWorldX: columnOfWorldX,
    rowOfWorldY: rowOfWorldY,
    heightMmAt: heightMmAt,
    heightMmOfSample: heightMmOfSample,
    planShapeFromManifest: planShapeFromManifest,
    planShapeAnchor: planShapeAnchor,
    effectiveSpawnZoneTeam: effectiveSpawnZoneTeam,
    structureRecordFromManifest: structureRecordFromManifest,
    featureRecordFromManifest: featureRecordFromManifest,
    featureRecordToManifest: featureRecordToManifest,
    structureRecordToManifest: structureRecordToManifest,
    regionRecordToManifest: regionRecordToManifest,
    zoneRecordToManifest: zoneRecordToManifest,
    captureZoneRecordToManifest: captureZoneRecordToManifest,
    objectiveRecordToManifest: objectiveRecordToManifest,
    layerRecordToManifest: layerRecordToManifest,
    regionRecordFromManifest: regionRecordFromManifest,
    zoneRecordFromManifest: zoneRecordFromManifest,
    captureZoneRecordFromManifest: captureZoneRecordFromManifest,
    objectiveRecordFromManifest: objectiveRecordFromManifest,
    DEFAULT_FILL_COLOR: DEFAULT_FILL_COLOR,
    DEFAULT_GRID_COLOR: DEFAULT_GRID_COLOR,
    DEFAULT_HEIGHT_LINE_COLOR: DEFAULT_HEIGHT_LINE_COLOR,
    DEFAULT_BOUNDS_COLOR: DEFAULT_BOUNDS_COLOR,
    DEFAULT_BOUNDS_GRID_SPACING_MM: DEFAULT_BOUNDS_GRID_SPACING_MM,
    DEFAULT_STRUCTURE_FILL_COLOR: DEFAULT_STRUCTURE_FILL_COLOR,
    DEFAULT_STRUCTURE_GRID_COLOR: DEFAULT_STRUCTURE_GRID_COLOR,
    DEFAULT_STRUCTURE_OUTLINE_COLOR: DEFAULT_STRUCTURE_OUTLINE_COLOR,
    TEAM_OUTLINE: TEAM_OUTLINE,
  };
})();
