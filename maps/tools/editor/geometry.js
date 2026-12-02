// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.geometry: bounding boxes, section profiles, hit tests and clipping
 * judgement for the browser map editor. Pure --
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
    return footprintAabbOfLocalExtent(centerX, centerY, { minX: -halfX, maxX: halfX, minY: -halfY, maxY: halfY }, yawDeg);
  }

  function footprintAabbOfLocalExtent(centerX, centerY, local, yawDeg) {
    var corners = [
      rotateLocal(local.minX, local.minY, yawDeg),
      rotateLocal(local.maxX, local.minY, yawDeg),
      rotateLocal(local.maxX, local.maxY, yawDeg),
      rotateLocal(local.minX, local.maxY, yawDeg),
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

  /** \brief The local plan extent {minX, maxX, minY, maxY} (mm, yaw-local) of a box record: the
   *   per-side max of its bottom (+-half_mm) and top (inset by top_inset_mm [neg_x, pos_x, neg_y,
   *   pos_y]) rectangles. A missing top_inset_mm counts as all zero. Pure. */
  function boxLocalExtent(s) {
    var inset = s.top_inset_mm || [0, 0, 0, 0];
    return {
      minX: -s.half_mm[0] + Math.min(0, inset[0]),
      maxX: s.half_mm[0] - Math.min(0, inset[1]),
      minY: -s.half_mm[1] + Math.min(0, inset[2]),
      maxY: s.half_mm[1] - Math.min(0, inset[3]),
    };
  }

  /** \brief The local plan extent {minX, maxX, minY, maxY} (mm, yaw-local) of a bend record: the
   *   bounding box of the annular sector its tube covers, radii [bend_radius_mm - R,
   *   bend_radius_mm + R] (a bowl, bend_radius_mm 0: [0, R]) with R = radius_mm + (concave ?
   *   thickness_mm : 0), over the revolution angles [0, bend_deg] counter-clockwise from local +x
   *   ([180, 180 + bend_deg] for a bowl whose cross-section lies on the -u side, sin(sweep_start +
   *   sweep / 2) < 0) -- the bake's structureFootprint rule. Pure. */
  function bendLocalExtent(s) {
    var tubeR = s.radius_mm + (s.concave === false ? 0 : s.thickness_mm);
    var bendR = s.bend_radius_mm;
    var midDeg = (s.sweep_start_deg || 0) + s.sweep_deg / 2;
    var minusSide = bendR === 0 && Math.sin(midDeg * Math.PI / 180) < 0;
    var a0 = minusSide ? Math.PI : 0;
    var a1 = a0 + s.bend_deg * Math.PI / 180;
    var rIn = bendR > 0 ? Math.max(0, bendR - tubeR) : 0;
    var rOut = bendR + tubeR;
    var ext = { minX: Infinity, maxX: -Infinity, minY: Infinity, maxY: -Infinity };
    function include(r, a) {
      var x = r * Math.cos(a);
      var y = r * Math.sin(a);
      ext.minX = Math.min(ext.minX, x);
      ext.maxX = Math.max(ext.maxX, x);
      ext.minY = Math.min(ext.minY, y);
      ext.maxY = Math.max(ext.maxY, y);
    }
    [a0, a1].forEach(function (a) {
      include(rIn, a);
      include(rOut, a);
    });
    var quarter = Math.PI / 2;
    for (var k = Math.ceil(a0 / quarter); k * quarter <= a1; k += 1) include(rOut, k * quarter);
    return ext;
  }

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

  /** \brief The yawed-footprint + z-span AABB of a structure record. Box/wedge: the 4 rotated
   *   footprint corners of half_mm[0..1] (a box: of boxLocalExtent, so an overhanging top widens
   *   it); z = center_z +- half_mm[2]. A tilted box or wedge (structureTilted): the bounds of
   *   tiltedFootprint's corners, z from its minZ to maxZ. Arc: footprint is the outer
   *   shell's axis-aligned box (local x in [-R, R], local y in [-length/2, length/2], R =
   *   radius_mm + (concave ? thickness_mm : 0)) then yawed; z = center_z +- (R + |slope| *
   *   length_mm / 2) (a sloped arc's ends rise and fall). Bend: bendLocalExtent yawed; z =
   *   center_z +- R. Frustum: the
   *   square of half extent max(bottom_radius_mm, top_radius_mm), z = center_z +- half_height_mm.
   *   Sphere: the square of half extent radius_mm, z = center_z +- radius_mm. Both ignore yaw.
   *   Capsule: capsuleAabb of its radius, half length and tilt.
   *  \detail `terrainZAt(x, y)` supplies layer-0 terrain height; added to center_z when
   *   `ground_relative`. Pure. */
  function structureAabb(s, terrainZAt) {
    var cx = s.center_mm[0];
    var cy = s.center_mm[1];
    var cz = s.center_mm[2] + (s.ground_relative ? terrainZAt(cx, cy) : 0);
    var yawDeg = s.yaw_deg || 0;

    if (s.kind === "box" || s.kind === "wedge") {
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
      var footprint = s.kind === "box"
        ? footprintAabbOfLocalExtent(cx, cy, boxLocalExtent(s), yawDeg)
        : footprintAabbOfHalfExtents(cx, cy, s.half_mm[0], s.half_mm[1], yawDeg);
      return {
        minX: footprint.minX, maxX: footprint.maxX, minY: footprint.minY, maxY: footprint.maxY,
        minZ: cz - s.half_mm[2], maxZ: cz + s.half_mm[2],
      };
    }

    if (s.kind === "capsule") {
      return capsuleAabb([cx, cy, cz], s.radius_mm, s.half_length_mm || 0, s.tilt_deg || 0,
                         s.tilt_toward_deg || 0);
    }

    if (s.kind === "frustum" || s.kind === "sphere") {
      var reach = s.kind === "frustum" ? Math.max(s.bottom_radius_mm, s.top_radius_mm) : s.radius_mm;
      var halfHeight = s.kind === "frustum" ? s.half_height_mm : s.radius_mm;
      return {
        minX: cx - reach, maxX: cx + reach, minY: cy - reach, maxY: cy + reach,
        minZ: cz - halfHeight, maxZ: cz + halfHeight,
      };
    }

    var thickness = s.concave === false ? 0 : s.thickness_mm;
    var radiusOuter = s.radius_mm + thickness;
    if (s.kind === "bend") {
      var bendFootprint = footprintAabbOfLocalExtent(cx, cy, bendLocalExtent(s), yawDeg);
      return {
        minX: bendFootprint.minX, maxX: bendFootprint.maxX,
        minY: bendFootprint.minY, maxY: bendFootprint.maxY,
        minZ: cz - radiusOuter, maxZ: cz + radiusOuter,
      };
    }
    var rise = Math.abs(s.slope || 0) * s.length_mm / 2;
    var arcFootprint = footprintAabbOfHalfExtents(cx, cy, radiusOuter, s.length_mm / 2, yawDeg);
    return {
      minX: arcFootprint.minX, maxX: arcFootprint.maxX,
      minY: arcFootprint.minY, maxY: arcFootprint.maxY,
      minZ: cz - radiusOuter - rise, maxZ: cz + radiusOuter + rise,
    };
  }

  /** \brief The unit axis of a capsule tilted `tiltDeg` from vertical toward the plan heading
   *   `towardDeg` (degrees from +x toward +y): (cos t sin p, sin t sin p, cos p). Pure. */
  function capsuleAxis(tiltDeg, towardDeg) {
    var p = tiltDeg * Math.PI / 180;
    var t = towardDeg * Math.PI / 180;
    return [Math.cos(t) * Math.sin(p), Math.sin(t) * Math.sin(p), Math.cos(p)];
  }

  /** \brief The exact AABB of a capsule: every point within `radius` of the segment
   *   `center` +- `halfLength` * capsuleAxis(tiltDeg, towardDeg), so `center` +-
   *   (halfLength * |a| + radius) per axis. `center` is world [x, y, z] mm. Pure. */
  function capsuleAabb(center, radius, halfLength, tiltDeg, towardDeg) {
    var a = capsuleAxis(tiltDeg, towardDeg);
    var hx = halfLength * Math.abs(a[0]) + radius;
    var hy = halfLength * Math.abs(a[1]) + radius;
    var hz = halfLength * Math.abs(a[2]) + radius;
    return {
      minX: center[0] - hx, maxX: center[0] + hx,
      minY: center[1] - hy, maxY: center[1] + hy,
      minZ: center[2] - hz, maxZ: center[2] + hz,
    };
  }

  /** \brief The two plan ends [[x, y], [x, y]] of the axis segment of `record` (a capsule
   *   structure or a capsule-form feature) projected onto the plan: center_mm -+ half_length_mm *
   *   (a.x, a.y) with a = capsuleAxis(tilt_deg, tilt_toward_deg); absent fields count as 0. Pure. */
  function capsulePlanEnds(record) {
    var a = capsuleAxis(record.tilt_deg || 0, record.tilt_toward_deg || 0);
    var halfLength = record.half_length_mm || 0;
    var ex = halfLength * a[0];
    var ey = halfLength * a[1];
    var c = record.center_mm;
    return [[c[0] - ex, c[1] - ey], [c[0] + ex, c[1] + ey]];
  }

  /** \brief The plan distance from (x, y) to the segment from `a` to `b` ([x, y] each); the
   *   distance to `a` when the two coincide. Pure. */
  function distanceToSegment(x, y, a, b) {
    var dx = b[0] - a[0];
    var dy = b[1] - a[1];
    var lenSq = dx * dx + dy * dy;
    var u = lenSq > 0 ? ((x - a[0]) * dx + (y - a[1]) * dy) / lenSq : 0;
    u = Math.max(0, Math.min(1, u));
    return Math.hypot(x - (a[0] + u * dx), y - (a[1] + u * dy));
  }

  /** \brief The AABB of a feature record. Capsule form: capsuleAabb, with terrainZAt(x, y) at the
   *   centre added to its z when `ground_relative`. Cliff form: x and y from the points' least
   *   and greatest +- half_width_mm, z = z_mm. Blocks form: the union of structureAabb over the
   *   blocks.
   *  \pre a cliff has at least one point and a blocks feature at least one block. Pure given a
   *   pure sampler. */
  function featureAabb(record, terrainZAt) {
    if (record.form === "cliff") {
      var xs = record.points_mm.map(function (p) { return p[0]; });
      var ys = record.points_mm.map(function (p) { return p[1]; });
      var w = record.half_width_mm;
      return {
        minX: Math.min.apply(null, xs) - w, maxX: Math.max.apply(null, xs) + w,
        minY: Math.min.apply(null, ys) - w, maxY: Math.max.apply(null, ys) + w,
        minZ: record.z_mm[0], maxZ: record.z_mm[1],
      };
    }
    if (record.form === "blocks") {
      return record.blocks.map(function (b) { return structureAabb(b, terrainZAt); })
        .reduce(function (u, b) {
          return {
            minX: Math.min(u.minX, b.minX), maxX: Math.max(u.maxX, b.maxX),
            minY: Math.min(u.minY, b.minY), maxY: Math.max(u.maxY, b.maxY),
            minZ: Math.min(u.minZ, b.minZ), maxZ: Math.max(u.maxZ, b.maxZ),
          };
        });
    }
    var c = record.center_mm;
    var cz = c[2] + (record.ground_relative ? terrainZAt(c[0], c[1]) : 0);
    return capsuleAabb([c[0], c[1], cz], record.radius_mm, record.half_length_mm,
                       record.tilt_deg, record.tilt_toward_deg);
  }

  /** \brief Whether plan point (x, y) lies on a feature, within `toleranceMm`. Cliff: the
   *   distance to the centre polyline is at most half_width_mm + tolerance. Capsule: the distance
   *   to the plan projection of the axis segment is at most radius_mm + tolerance. Blocks: inside
   *   some block's structureAabb grown by the tolerance (`terrainZAt` only feeds that AABB). Pure
   *   given a pure sampler. */
  function featurePlanHit(record, x, y, toleranceMm, terrainZAt) {
    if (record.form === "cliff") {
      var pts = record.points_mm;
      for (var k = 0; k < pts.length; k += 1) {
        var b = pts[Math.min(k + 1, pts.length - 1)];
        if (distanceToSegment(x, y, pts[k], b) <= record.half_width_mm + toleranceMm) return true;
      }
      return false;
    }
    if (record.form === "blocks") {
      return record.blocks.some(function (blk) {
        var box = structureAabb(blk, terrainZAt);
        return x >= box.minX - toleranceMm && x <= box.maxX + toleranceMm &&
               y >= box.minY - toleranceMm && y <= box.maxY + toleranceMm;
      });
    }
    var ends = capsulePlanEnds(record);
    return distanceToSegment(x, y, ends[0], ends[1]) <= record.radius_mm + toleranceMm;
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

  /** \brief A copy of a plan-shape-footprint record (region/spawn zone/capture zone) translated by
   *   (dx, dy) mm: a circle's centre, a wall's two endpoints, or every polygon vertex. Pure. */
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

  /** \brief The section-plane rectangle of an AABB: along = x for axis "x", y for "y". Pure. */
  function sectionRectOf(aabb, axis) {
    return {
      alongMin: axis === "x" ? aabb.minX : aabb.minY,
      alongMax: axis === "x" ? aabb.maxX : aabb.maxY,
      zMin: aabb.minZ,
      zMax: aabb.maxZ,
    };
  }

  /** \brief The object under (alongMm, zMm) in a section: the smallest-area rect that contains the
   *   point, or null. `objects` are {kind, index, aabb}. Pure. */
  function sectionHitTest(objects, axis, alongMm, zMm) {
    var best = null;
    var bestArea = Infinity;
    objects.forEach(function (o) {
      var rect = sectionRectOf(o.aabb, axis);
      if (alongMm < rect.alongMin || alongMm > rect.alongMax || zMm < rect.zMin || zMm > rect.zMax) {
        return;
      }
      var area = (rect.alongMax - rect.alongMin) * (rect.zMax - rect.zMin);
      if (area < bestArea) {
        bestArea = area;
        best = { kind: o.kind, index: o.index };
      }
    });
    return best;
  }

  /** \brief A copy of `record` grown by `deltaMm` along "x" | "y" | "z" per Design B5 (negative
   *   shrinks; sizes floor at 1 mm). Returns null for a shape that has no size on that axis. Pure.
   *  \detail Dispatches on the record's own shape: `record.kind` in {"box","wedge","arc"} for a
   *   structure, `record.extent !== undefined` for a region, else a plan-shape footprint
   *   (`record.shape`). On "z": box/wedge grow half_mm[2] by deltaMm/2; a region's z_max_mm grows
   *   by deltaMm, floored to z_min_mm + 1 mm; every other kind is a no-op. On "x"/"y": box/wedge
   *   grow half_mm[axis] by deltaMm/2; an arc grows radius_mm by deltaMm/2 on "x" or length_mm by
   *   deltaMm on "y"; a circle footprint grows radius_mm by deltaMm/2 on either axis; an
   *   axis-aligned rectangle
   *   polygon grows its width ("x") or height ("y") by deltaMm about its centre; a wall or any
   *   other polygon is a no-op. A tilted box or wedge (structureTilted) returns null on every
   *   axis (it resizes through its fields only), and so does a feature record (`record.form`
   *   set) or a capsule structure. */
  function resizeRecordBy(record, axis, deltaMm) {
    function floor1(v) { return Math.max(1, v); }
    if (structureTilted(record)) return null;
    if (record.form !== undefined || record.kind === "capsule") return null;

    if (axis === "z") {
      if (record.kind === "box" || record.kind === "wedge") {
        var half = record.half_mm.slice();
        half[2] = floor1(half[2] + deltaMm / 2);
        return Object.assign({}, record, { half_mm: half });
      }
      if (record.extent !== undefined) {
        var zMax = Math.max(record.z_min_mm + 1, record.z_max_mm + deltaMm);
        return Object.assign({}, record, { z_max_mm: zMax });
      }
      return null;
    }

    if (record.kind === "box" || record.kind === "wedge") {
      var idx = axis === "x" ? 0 : 1;
      var h = record.half_mm.slice();
      h[idx] = floor1(h[idx] + deltaMm / 2);
      return Object.assign({}, record, { half_mm: h });
    }
    if (record.kind === "arc") {
      if (axis === "x") return Object.assign({}, record, { radius_mm: floor1(record.radius_mm + deltaMm / 2) });
      return Object.assign({}, record, { length_mm: floor1(record.length_mm + deltaMm) });
    }
    if (record.shape === "circle") {
      return Object.assign({}, record, { radius_mm: floor1(record.radius_mm + deltaMm / 2) });
    }
    if (record.shape === "polygon" && isAxisAlignedRectangle(record.points_mm)) {
      var xs = record.points_mm.map(function (p) { return p[0]; });
      var ys = record.points_mm.map(function (p) { return p[1]; });
      var cx = (Math.max.apply(null, xs) + Math.min.apply(null, xs)) / 2;
      var cy = (Math.max.apply(null, ys) + Math.min.apply(null, ys)) / 2;
      var width = Math.max.apply(null, xs) - Math.min.apply(null, xs);
      var heightMm = Math.max.apply(null, ys) - Math.min.apply(null, ys);
      if (axis === "x") width = floor1(width + deltaMm); else heightMm = floor1(heightMm + deltaMm);
      var hw = width / 2;
      var hh = heightMm / 2;
      var pts = [[cx - hw, cy - hh], [cx + hw, cy - hh], [cx + hw, cy + hh], [cx - hw, cy + hh]];
      return Object.assign({}, record, { points_mm: pts });
    }
    return null;
  }

  /** \brief A copy of `record` moved by (dx, dy, dz) mm; dz applies to structures and objectives'
   *   z and to regions' z_min/z_max together, and is ignored by every other plan-shape kind.
   *   Kind "feature": a capsule form moves `center_mm` by (dx, dy, dz); a cliff moves every
   *   point by (dx, dy) and both `z_mm` ends by dz; a blocks form moves every block's
   *   `center_mm` by (dx, dy, dz). Pure. */
  function moveRecordBy(record, kind, dx, dy, dz) {
    if (kind === "feature") {
      if (record.form === "cliff") {
        return Object.assign({}, record, {
          points_mm: record.points_mm.map(function (p) { return [p[0] + dx, p[1] + dy]; }),
          z_mm: [record.z_mm[0] + dz, record.z_mm[1] + dz],
        });
      }
      if (record.form === "blocks") {
        return Object.assign({}, record, {
          blocks: record.blocks.map(function (b) { return moveRecordBy(b, "structure", dx, dy, dz); }),
        });
      }
      return moveRecordBy(record, "structure", dx, dy, dz);
    }
    if (kind === "structure") {
      var center = record.center_mm.slice();
      center[0] += dx;
      center[1] += dy;
      center[2] += dz;
      return Object.assign({}, record, { center_mm: center });
    }
    if (kind === "objective") {
      var pos = record.position_mm.slice();
      pos[0] += dx;
      pos[1] += dy;
      pos[2] += dz;
      return Object.assign({}, record, { position_mm: pos });
    }
    var moved = translatePlanShape(record, dx, dy);
    if (kind === "region" && dz) {
      moved.z_min_mm = record.z_min_mm + dz;
      moved.z_max_mm = record.z_max_mm + dz;
    }
    return moved;
  }

  /** \brief Circle from a polygon's AABB (centre, radius = half the smaller extent). Pure. */
  function circleFromPolygon(record) {
    var aabb = planShapeAabb(record);
    var out = Object.assign({}, record);
    delete out.points_mm;
    out.shape = "circle";
    out.center_mm = [(aabb.minX + aabb.maxX) / 2, (aabb.minY + aabb.maxY) / 2];
    out.radius_mm = Math.min(aabb.maxX - aabb.minX, aabb.maxY - aabb.minY) / 2;
    return out;
  }

  /** \brief The circumscribed square of a circle (side = 2 * radius_mm). Pure. */
  function polygonFromCircle(record) {
    var cx = record.center_mm[0];
    var cy = record.center_mm[1];
    var r = record.radius_mm;
    var out = Object.assign({}, record);
    delete out.center_mm;
    delete out.radius_mm;
    out.shape = "polygon";
    out.points_mm = [[cx - r, cy - r], [cx + r, cy - r], [cx + r, cy + r], [cx - r, cy + r]];
    return out;
  }

  window.Editor = window.Editor || {};
  window.Editor.geometry = {
    structureAabb: structureAabb,
    capsuleAabb: capsuleAabb,
    capsulePlanEnds: capsulePlanEnds,
    distanceToSegment: distanceToSegment,
    featureAabb: featureAabb,
    featurePlanHit: featurePlanHit,
    structureTilted: structureTilted,
    structureAxes: structureAxes,
    structureLocalCorners: structureLocalCorners,
    tiltedFootprint: tiltedFootprint,
    regionAabb: regionAabb,
    zoneAabb: zoneAabb,
    objectiveAabb: objectiveAabb,
    planShapeAabb: planShapeAabb,
    planShapeAnchor: planShapeAnchor,
    isAxisAlignedRectangle: isAxisAlignedRectangle,
    profile: profile,
    clipState: clipState,
    hitTest: hitTest,
    translatePlanShape: translatePlanShape,
    sectionRectOf: sectionRectOf,
    sectionHitTest: sectionHitTest,
    resizeRecordBy: resizeRecordBy,
    moveRecordBy: moveRecordBy,
    circleFromPolygon: circleFromPolygon,
    polygonFromCircle: polygonFromCircle,
  };
})();
