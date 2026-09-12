/* Editor.geometry: bounding boxes, section profiles, hit tests and clipping
 * judgement for the browser map editor (PLAN-map-editor-web.md). Pure --
 * every terrain height comes in through a caller-supplied function, so this
 * file never touches Editor.model's decoded layers directly. Classic
 * script: attaches Editor.geometry.
 */
(function () {
  "use strict";

  function rotateLocal(x, y, yawDeg) {
    var yawRad = (yawDeg * Math.PI) / 180;
    var cos = Math.cos(yawRad);
    var sin = Math.sin(yawRad);
    return [x * cos - y * sin, x * sin + y * cos];
  }

  function footprintAabbOfHalfExtents(centerX, centerY, halfX, halfY, yawDeg) {
    var corners = [
      rotateLocal(-halfX, -halfY, yawDeg),
      rotateLocal(halfX, -halfY, yawDeg),
      rotateLocal(halfX, halfY, yawDeg),
      rotateLocal(-halfX, halfY, yawDeg),
    ];
    var minX = Infinity;
    var maxX = -Infinity;
    var minY = Infinity;
    var maxY = -Infinity;
    corners.forEach(function (c) {
      minX = Math.min(minX, centerX + c[0]);
      maxX = Math.max(maxX, centerX + c[0]);
      minY = Math.min(minY, centerY + c[1]);
      maxY = Math.max(maxY, centerY + c[1]);
    });
    return { minX: minX, maxX: maxX, minY: minY, maxY: maxY };
  }

  /** \brief The plan-view AABB of a region/zone footprint (circle: +-radius; wall: segment +-
   *   half_width; polygon: point extremes). Pure. */
  function planShapeAabb(shape) {
    if (shape.shape === "circle") {
      return {
        minX: shape.center_mm[0] - shape.radius_mm,
        maxX: shape.center_mm[0] + shape.radius_mm,
        minY: shape.center_mm[1] - shape.radius_mm,
        maxY: shape.center_mm[1] + shape.radius_mm,
      };
    }
    if (shape.shape === "wall") {
      return {
        minX: Math.min(shape.from_mm[0], shape.to_mm[0]) - shape.half_width_mm,
        maxX: Math.max(shape.from_mm[0], shape.to_mm[0]) + shape.half_width_mm,
        minY: Math.min(shape.from_mm[1], shape.to_mm[1]) - shape.half_width_mm,
        maxY: Math.max(shape.from_mm[1], shape.to_mm[1]) + shape.half_width_mm,
      };
    }
    var xs = shape.points_mm.map(function (p) { return p[0]; });
    var ys = shape.points_mm.map(function (p) { return p[1]; });
    return {
      minX: Math.min.apply(null, xs), maxX: Math.max.apply(null, xs),
      minY: Math.min.apply(null, ys), maxY: Math.max.apply(null, ys),
    };
  }

  /** \brief The representative point of a footprint (planShapeAnchorMm's rule): a circle's
   *   centre, a wall's midpoint, a polygon's vertex average. Delegates to Editor.model so the two
   *   never drift. Pure. */
  function planShapeAnchor(shape) {
    return Editor.model.planShapeAnchor(shape);
  }

  /** \brief True when `pointsMm` (4 points) trace an axis-aligned rectangle: exactly two distinct
   *   x values, two distinct y values, and all four corner combinations present. Pure. */
  function isAxisAlignedRectangle(pointsMm) {
    if (!pointsMm || pointsMm.length !== 4) return false;
    var xs = pointsMm.map(function (p) { return p[0]; });
    var ys = pointsMm.map(function (p) { return p[1]; });
    var uniqueX = xs.filter(function (x, i) { return xs.indexOf(x) === i; });
    var uniqueY = ys.filter(function (y, i) { return ys.indexOf(y) === i; });
    if (uniqueX.length !== 2 || uniqueY.length !== 2) return false;
    var seen = {};
    pointsMm.forEach(function (p) { seen[p[0] + "," + p[1]] = true; });
    var found = 0;
    uniqueX.forEach(function (x) {
      uniqueY.forEach(function (y) {
        if (seen[x + "," + y]) found += 1;
      });
    });
    return found === 4;
  }

  /** \brief The yawed-footprint + z-span AABB of a structure record. Box/wedge: the 4 rotated
   *   footprint corners of half_mm[0..1]; z = center_z +- half_mm[2]. Arc: footprint is the outer
   *   shell's axis-aligned box (local x in [-R, R], local y in [-length/2, length/2], R =
   *   radius_mm + (concave ? thickness_mm : 0)) then yawed; z = center_z +- R.
   *  \detail `terrainZAt(x, y)` supplies layer-0 terrain height; added to center_z when
   *   `ground_relative`. Pure. */
  function structureAabb(s, terrainZAt) {
    var cx = s.center_mm[0];
    var cy = s.center_mm[1];
    var cz = s.center_mm[2] + (s.ground_relative ? terrainZAt(cx, cy) : 0);
    var yawDeg = s.yaw_deg || 0;

    if (s.kind === "box" || s.kind === "wedge") {
      var footprint = footprintAabbOfHalfExtents(cx, cy, s.half_mm[0], s.half_mm[1], yawDeg);
      return {
        minX: footprint.minX, maxX: footprint.maxX, minY: footprint.minY, maxY: footprint.maxY,
        minZ: cz - s.half_mm[2], maxZ: cz + s.half_mm[2],
      };
    }

    var thickness = s.concave === false ? 0 : s.thickness_mm;
    var radiusOuter = s.radius_mm + thickness;
    var arcFootprint = footprintAabbOfHalfExtents(cx, cy, radiusOuter, s.length_mm / 2, yawDeg);
    return {
      minX: arcFootprint.minX, maxX: arcFootprint.maxX,
      minY: arcFootprint.minY, maxY: arcFootprint.maxY,
      minZ: cz - radiusOuter, maxZ: cz + radiusOuter,
    };
  }

  /** \brief The footprint + z-span AABB of a region record. `terrainZAtLayer(layerIndex, x, y)`
   *   supplies a layer's terrain height at a plan point.
   *  \detail z: layer_gap -> [terrain(base_layer), terrain(base_layer+1)] at the footprint
   *   centre; layer_offset -> terrain(base_layer) + [z_min_mm, z_max_mm]; z_span ->
   *   [z_min_mm, z_max_mm]. Pure. */
  function regionAabb(r, terrainZAtLayer) {
    var footprint = planShapeAabb(r);
    var cx = (footprint.minX + footprint.maxX) / 2;
    var cy = (footprint.minY + footprint.maxY) / 2;
    var minZ;
    var maxZ;
    if (r.extent === "layer_gap") {
      minZ = terrainZAtLayer(r.base_layer, cx, cy);
      maxZ = terrainZAtLayer(r.base_layer + 1, cx, cy);
    } else if (r.extent === "layer_offset") {
      var base = terrainZAtLayer(r.base_layer, cx, cy);
      minZ = base + r.z_min_mm;
      maxZ = base + r.z_max_mm;
    } else {
      minZ = r.z_min_mm;
      maxZ = r.z_max_mm;
    }
    return {
      minX: footprint.minX, maxX: footprint.maxX, minY: footprint.minY, maxY: footprint.maxY,
      minZ: minZ, maxZ: maxZ,
    };
  }

  /** \brief A spawn zone's drawing-only AABB: its footprint, z = [terrain, terrain + 2000] (a 2 m
   *   band). `terrainZAt(x, y)` supplies layer-0 terrain height. Pure. */
  function zoneAabb(z, terrainZAt) {
    var footprint = planShapeAabb(z);
    var cx = (footprint.minX + footprint.maxX) / 2;
    var cy = (footprint.minY + footprint.maxY) / 2;
    var terrain = terrainZAt(cx, cy);
    return {
      minX: footprint.minX, maxX: footprint.maxX, minY: footprint.minY, maxY: footprint.maxY,
      minZ: terrain, maxZ: terrain + 2000,
    };
  }

  /** \brief An objective's drawing-only AABB: a 1 m cube centred on position_mm. Pure. */
  function objectiveAabb(o) {
    var half = 500;
    return {
      minX: o.position_mm[0] - half, maxX: o.position_mm[0] + half,
      minY: o.position_mm[1] - half, maxY: o.position_mm[1] + half,
      minZ: o.position_mm[2] - half, maxZ: o.position_mm[2] + half,
    };
  }

  /** \brief `samplesN` z (mm) values of every layer's terrain along a section line: axis "x" holds
   *   y = atMm fixed and sweeps x across the whole extent; axis "y" holds x = atMm fixed and
   *   sweeps y. Pure (bilinear via Editor.model.heightMmAt). */
  function profile(layer, cellMm, axis, atMm, samplesN) {
    var out = new Float64Array(samplesN);
    var halfWidthMm = ((layer.width - 1) * cellMm) / 2;
    var halfHeightMm = ((layer.height - 1) * cellMm) / 2;
    for (var i = 0; i < samplesN; i += 1) {
      var t = samplesN > 1 ? i / (samplesN - 1) : 0;
      if (axis === "x") {
        var x = -halfWidthMm + t * (2 * halfWidthMm);
        out[i] = Editor.model.heightMmAt(layer, cellMm, x, atMm);
      } else {
        var y = -halfHeightMm + t * (2 * halfHeightMm);
        out[i] = Editor.model.heightMmAt(layer, cellMm, atMm, y);
      }
    }
    return out;
  }

  /** \brief Where an AABB sits against terrain sampled over its own footprint:
   *   "buried" when aabb.maxZ is below every sampled terrain height, "touching" when aabb.minZ is
   *   below terrain at any sampled point, "above" otherwise.
   *  \pre `footprintSamplerFn()` returns a non-empty array of terrain z (mm) samples covering the
   *   AABB's footprint. Pure given a pure sampler. */
  function clipState(aabb, footprintSamplerFn) {
    var terrainSamples = footprintSamplerFn();
    var allBuried = terrainSamples.every(function (z) { return aabb.maxZ < z; });
    if (allBuried) return "buried";
    var anyTouching = terrainSamples.some(function (z) { return aabb.minZ < z; });
    if (anyTouching) return "touching";
    return "above";
  }

  /** \brief The index of the last (topmost-drawn) entry of `objects` (each an
   *   {minX,maxX,minY,maxY}-like box) whose box, expanded by `toleranceMm`, contains (xMm, yMm);
   *   null when none does. Pure. */
  function hitTest(objects, xMm, yMm, toleranceMm) {
    for (var i = objects.length - 1; i >= 0; i -= 1) {
      var box = objects[i];
      if (xMm >= box.minX - toleranceMm && xMm <= box.maxX + toleranceMm &&
          yMm >= box.minY - toleranceMm && yMm <= box.maxY + toleranceMm) {
        return i;
      }
    }
    return null;
  }

  window.Editor = window.Editor || {};
  window.Editor.geometry = {
    structureAabb: structureAabb,
    regionAabb: regionAabb,
    zoneAabb: zoneAabb,
    objectiveAabb: objectiveAabb,
    planShapeAabb: planShapeAabb,
    planShapeAnchor: planShapeAnchor,
    isAxisAlignedRectangle: isAxisAlignedRectangle,
    profile: profile,
    clipState: clipState,
    hitTest: hitTest,
  };
})();
