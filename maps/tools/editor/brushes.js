/* Editor.brushes: heightmap raise/lower/smooth brushes plus resample/cropPad
 * (PLAN-map-editor-web.md's "Brushes"). Pure over Uint16Array -- callers
 * (editor.js) own the undo stack and swap the returned array in. Classic
 * script: attaches Editor.brushes.
 */
(function () {
  "use strict";

  /** \brief The brushes' falloff at distance `d` cells from the brush centre, over a `radius`-cell
   *   brush: a smooth cosine bell, 1 at the centre, 0 at and beyond `radius`. Pure. */
  function falloff(d, radius) {
    if (d >= radius) return 0;
    return 0.5 * (1 + Math.cos((Math.PI * d) / radius));
  }

  /** \brief Calls `visit(col, row, d)` for every cell of `layer` within `radiusCells` of
   *   (centerCol, centerRow), `d` the cell-distance to the centre; clips to the layer's bounds. */
  function forEachInRadius(layer, centerCol, centerRow, radiusCells, visit) {
    var minCol = Math.max(0, Math.floor(centerCol - radiusCells));
    var maxCol = Math.min(layer.width - 1, Math.ceil(centerCol + radiusCells));
    var minRow = Math.max(0, Math.floor(centerRow - radiusCells));
    var maxRow = Math.min(layer.height - 1, Math.ceil(centerRow + radiusCells));
    for (var row = minRow; row <= maxRow; row += 1) {
      for (var col = minCol; col <= maxCol; col += 1) {
        var d = Math.hypot(col - centerCol, row - centerRow);
        if (d >= radiusCells) continue;
        visit(col, row, d);
      }
    }
  }

  /** \brief Raises the heights under a cosine-bell brush: `px' = clamp(px + strengthMm /
   *   layer.zStepMm * falloff(d), 0, 65535)`. Returns a new Uint16Array; `layer.samples` is
   *   untouched. */
  function raise(layer, centerCol, centerRow, radiusCells, strengthMm) {
    var out = new Uint16Array(layer.samples);
    var strengthPx = strengthMm / layer.zStepMm;
    forEachInRadius(layer, centerCol, centerRow, radiusCells, function (col, row, d) {
      var index = row * layer.width + col;
      var delta = strengthPx * falloff(d, radiusCells);
      out[index] = Math.min(65535, Math.max(0, Math.round(out[index] + delta)));
    });
    return out;
  }

  /** \brief Lowers the heights under a cosine-bell brush, the mirror of raise. Returns a new
   *   Uint16Array; `layer.samples` is untouched. */
  function lower(layer, centerCol, centerRow, radiusCells, strengthMm) {
    return raise(layer, centerCol, centerRow, radiusCells, -strengthMm);
  }

  /** \brief Blends each sample toward its 3x3 box mean: `px' = px + strength01 * falloff(d) *
   *   (boxMean3x3(px) - px)`. Returns a new Uint16Array; `layer.samples` is untouched. */
  function smooth(layer, centerCol, centerRow, radiusCells, strength01) {
    var out = new Uint16Array(layer.samples);
    forEachInRadius(layer, centerCol, centerRow, radiusCells, function (col, row, d) {
      var sum = 0;
      var count = 0;
      for (var dy = -1; dy <= 1; dy += 1) {
        for (var dx = -1; dx <= 1; dx += 1) {
          var nc = col + dx;
          var nr = row + dy;
          if (nc < 0 || nc >= layer.width || nr < 0 || nr >= layer.height) continue;
          sum += layer.samples[nr * layer.width + nc];
          count += 1;
        }
      }
      var mean = sum / count;
      var index = row * layer.width + col;
      var blended = out[index] + strength01 * falloff(d, radiusCells) * (mean - out[index]);
      out[index] = Math.min(65535, Math.max(0, Math.round(blended)));
    });
    return out;
  }

  /** \brief Bilinear-resamples `layer.samples` to `newW`x`newH` (nearest on the kind mask). Pure;
   *   returns {samples, kindMask} rather than mutating `layer`. */
  function resample(layer, newW, newH) {
    var samples = new Uint16Array(newW * newH);
    var kindMask = layer.kindMask ? new Uint8Array(newW * newH) : null;
    for (var row = 0; row < newH; row += 1) {
      var fr = newH > 1 ? (row * (layer.height - 1)) / (newH - 1) : 0;
      var r0 = Math.min(layer.height - 1, Math.floor(fr));
      var r1 = Math.min(layer.height - 1, r0 + 1);
      var ty = fr - r0;
      for (var col = 0; col < newW; col += 1) {
        var fc = newW > 1 ? (col * (layer.width - 1)) / (newW - 1) : 0;
        var c0 = Math.min(layer.width - 1, Math.floor(fc));
        var c1 = Math.min(layer.width - 1, c0 + 1);
        var tx = fc - c0;
        var s00 = layer.samples[r0 * layer.width + c0];
        var s10 = layer.samples[r0 * layer.width + c1];
        var s01 = layer.samples[r1 * layer.width + c0];
        var s11 = layer.samples[r1 * layer.width + c1];
        var top = s00 + (s10 - s00) * tx;
        var bottom = s01 + (s11 - s01) * tx;
        samples[row * newW + col] = Math.round(top + (bottom - top) * ty);
        if (kindMask) {
          var nc = Math.round(fc);
          var nr = Math.round(fr);
          kindMask[row * newW + col] = layer.kindMask[nr * layer.width + nc];
        }
      }
    }
    return { samples: samples, kindMask: kindMask };
  }

  /** \brief Crops or pads `layer.samples` to `newW`x`newH`, keeping the centre
   *   (`offset = floor((new - old) / 2)`), padding with `fillPx` (the layer's own minimum sample
   *   when the caller omits it). Pure; returns {samples, kindMask}. */
  function cropPad(layer, newW, newH, fillPx) {
    var fill = fillPx;
    if (fill === undefined || fill === null) {
      fill = layer.samples.length ? layer.samples[0] : 0;
      for (var i = 1; i < layer.samples.length; i += 1) fill = Math.min(fill, layer.samples[i]);
    }
    var offsetCol = Math.floor((newW - layer.width) / 2);
    var offsetRow = Math.floor((newH - layer.height) / 2);
    var samples = new Uint16Array(newW * newH).fill(fill);
    var kindMask = layer.kindMask ? new Uint8Array(newW * newH) : null;
    for (var row = 0; row < layer.height; row += 1) {
      var destRow = row + offsetRow;
      if (destRow < 0 || destRow >= newH) continue;
      for (var col = 0; col < layer.width; col += 1) {
        var destCol = col + offsetCol;
        if (destCol < 0 || destCol >= newW) continue;
        samples[destRow * newW + destCol] = layer.samples[row * layer.width + col];
        if (kindMask) kindMask[destRow * newW + destCol] = layer.kindMask[row * layer.width + col];
      }
    }
    return { samples: samples, kindMask: kindMask };
  }

  window.Editor = window.Editor || {};
  window.Editor.brushes = {
    raise: raise,
    lower: lower,
    smooth: smooth,
    resample: resample,
    cropPad: cropPad,
  };
})();
