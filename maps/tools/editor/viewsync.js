// Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/* Editor.viewsync: how the plan view and the two section views of the browser
 * map editor share one visible stretch of map and one height window. Pure --
 * plain view objects in, new objects out; no argument is mutated and nothing
 * here touches the page. A violated precondition is undefined behaviour (no
 * checks, no throw). Classic script: attaches Editor.viewsync.
 */
(function () {
  "use strict";

  /** \brief Zoom step per wheel event; `deltaY < 0` multiplies the zoom by it, else divides. */
  var WHEEL_FACTOR = 1.1;

  /** \brief Plan-view zoom clamp (screen px per cell). */
  var PLAN_ZOOM_MIN = 0.5;
  var PLAN_ZOOM_MAX = 200;

  /** \brief Height-window span clamp, mm. */
  var Z_SPAN_MIN_MM = 100;
  var Z_SPAN_MAX_MM = 1000000;

  /** \brief `value` limited to [`low`, `high`]. */
  function clamp(value, low, high) {
    return Math.max(low, Math.min(high, value));
  }

  /** \brief The world rectangle the plan view shows: `{minX, maxX, minY, maxY}` in mm.
   *  \pre view.width > 0, view.height > 0, view.zoom > 0, view.cellMm > 0.
   *  \detail Centre (panXMm, panYMm); half extents (width/2, height/2) * cellMm / zoom.
   *    maxX - minX = width * cellMm / zoom, likewise for y with height. */
  function visibleRange(view) {
    var mmPerPx = view.cellMm / view.zoom;
    var halfX = (view.width / 2) * mmPerPx;
    var halfY = (view.height / 2) * mmPerPx;
    return {
      minX: view.panXMm - halfX, maxX: view.panXMm + halfX,
      minY: view.panYMm - halfY, maxY: view.panYMm + halfY,
    };
  }

  /** \brief The horizontal part of a cut view that shows exactly the plan view's visible range
   *   along `axis`: `{panAlongMm, zoom}` for a cut `widthPx` wide.
   *  \pre `axis` is "x" or "y"; widthPx > 0; `view` as in visibleRange.
   *  \detail axis "x": panAlongMm = view.panXMm, zoom = view.zoom * widthPx / view.width.
   *    axis "y": panAlongMm = view.panYMm, zoom = view.zoom * widthPx / view.height.
   *    With the cut's cellMm equal to view.cellMm, Editor.views.sectionWorldToScreen maps the
   *    visible range's min on that axis to x = 0 and its max to x = widthPx. */
  function cutAlong(view, axis, widthPx) {
    if (axis === "x") return { panAlongMm: view.panXMm, zoom: (view.zoom * widthPx) / view.width };
    return { panAlongMm: view.panYMm, zoom: (view.zoom * widthPx) / view.height };
  }

  /** \brief The plan pan and zoom after zooming by `factor` about world point `anchorMm` ([x, y]):
   *   `{panXMm, panYMm, zoom}`.
   *  \pre factor > 0; `view` as in visibleRange.
   *  \detail zoom' = clamp(view.zoom * factor, PLAN_ZOOM_MIN, PLAN_ZOOM_MAX);
   *    pan' = anchor - (anchor - pan) * view.zoom / zoom' per axis, so the anchor keeps its screen
   *    pixel. When the clamp binds, the factor actually applied is zoom' / view.zoom (1 at a bound
   *    already reached: pan and zoom unchanged). An anchor coordinate equal to the pan leaves that
   *    pan coordinate unchanged (how a cut zooms along one axis only). */
  function zoomPlanAbout(view, anchorMm, factor) {
    var zoom = clamp(view.zoom * factor, PLAN_ZOOM_MIN, PLAN_ZOOM_MAX);
    var shift = 1 - view.zoom / zoom;
    return {
      panXMm: view.panXMm + (anchorMm[0] - view.panXMm) * shift,
      panYMm: view.panYMm + (anchorMm[1] - view.panYMm) * shift,
      zoom: zoom,
    };
  }

  /** \brief The plan pan after a horizontal drag of `dxPx` in a cut that was `widthPx` wide at the
   *   drag start: `{panXMm, panYMm}`.
   *  \pre `startView` is the plan view at the drag start; `axis` "x" or "y"; widthPx > 0.
   *  \detail The cut's mm per px is the plan's visible span on `axis` / widthPx (cutAlong); the pan
   *    on `axis` becomes start - dxPx * that; the other axis keeps its start value. dxPx > 0
   *    (drag right) lowers the pan: the map follows the pointer. */
  function panPlanFromCut(startView, axis, widthPx, dxPx) {
    var shiftMm = (dxPx * startView.cellMm) / cutAlong(startView, axis, widthPx).zoom;
    return {
      panXMm: axis === "x" ? startView.panXMm - shiftMm : startView.panXMm,
      panYMm: axis === "x" ? startView.panYMm : startView.panYMm - shiftMm,
    };
  }

  /** \brief The automatic height window over terrain heights `minMm..maxMm`:
   *   `{manual: false, centerMm, spanMm}`.
   *  \detail centerMm = (min + max) / 2; spanMm = max(1, max - min) * 1.2 (a flat map gets
   *    1.2 mm). Not clamped to Z_SPAN_MIN_MM. */
  function autoZWindow(minMm, maxMm) {
    return { manual: false, centerMm: (minMm + maxMm) / 2, spanMm: Math.max(1, maxMm - minMm) * 1.2 };
  }

  /** \brief A cut's vertical mapping for height window `zw` and a cut `heightPx` tall:
   *   `{zPanMm, zZoom}` with zPanMm = zw.centerMm, zZoom = heightPx / zw.spanMm.
   *  \pre heightPx > 0, zw.spanMm > 0. */
  function cutHeight(zw, heightPx) {
    return { zPanMm: zw.centerMm, zZoom: heightPx / zw.spanMm };
  }

  /** \brief The height window after a vertical drag of `dyPx` in a cut `heightPx` tall, from
   *   `startZw`: `{manual: true, centerMm, spanMm}`.
   *  \pre heightPx > 0.
   *  \detail centerMm = start + dyPx * spanMm / heightPx; span unchanged. dyPx > 0 (drag down)
   *    raises the centre: the profile follows the pointer down. */
  function panZWindow(startZw, heightPx, dyPx) {
    return {
      manual: true,
      centerMm: startZw.centerMm + (dyPx * startZw.spanMm) / heightPx,
      spanMm: startZw.spanMm,
    };
  }

  /** \brief The height window after zooming by `factor` about height `anchorMm`:
   *   `{manual: true, centerMm, spanMm}`.
   *  \pre factor > 0.
   *  \detail span' = clamp(span / factor, Z_SPAN_MIN_MM, Z_SPAN_MAX_MM);
   *    center' = anchor - (anchor - center) * span' / span, so the anchor keeps its pixel. */
  function zoomZWindowAbout(zw, anchorMm, factor) {
    var spanMm = clamp(zw.spanMm / factor, Z_SPAN_MIN_MM, Z_SPAN_MAX_MM);
    return {
      manual: true,
      centerMm: zw.centerMm + (anchorMm - zw.centerMm) * (1 - spanMm / zw.spanMm),
      spanMm: spanMm,
    };
  }

  window.Editor = window.Editor || {};
  window.Editor.viewsync = {
    WHEEL_FACTOR: WHEEL_FACTOR,
    PLAN_ZOOM_MIN: PLAN_ZOOM_MIN,
    PLAN_ZOOM_MAX: PLAN_ZOOM_MAX,
    Z_SPAN_MIN_MM: Z_SPAN_MIN_MM,
    Z_SPAN_MAX_MM: Z_SPAN_MAX_MM,
    visibleRange: visibleRange,
    cutAlong: cutAlong,
    zoomPlanAbout: zoomPlanAbout,
    panPlanFromCut: panPlanFromCut,
    autoZWindow: autoZWindow,
    cutHeight: cutHeight,
    panZWindow: panZWindow,
    zoomZWindowAbout: zoomZWindowAbout,
  };
})();
