/* Editor.viewsync: the stretch of map and the height window the three views share, as relations
 * from the functions' documented rules. Sizes are non-square and pans non-zero, so a swapped
 * width/height or x/y shows. */
var V = Editor.viewsync;

var REL = 1e-9;

/** `actual` equals `expected` within REL of the larger of `expected` and `scale`. */
function assertClose(actual, expected, scale, message) {
  assertNear(actual, expected, REL * Math.max(Math.abs(expected), scale || 0), message);
}

function planView(extra) {
  var view = { width: 840, height: 560, panXMm: 12000, panYMm: -3000, zoom: 8, cellMm: 2000 };
  Object.keys(extra || {}).forEach(function (k) { view[k] = extra[k]; });
  return view;
}

function planViews() {
  return [
    planView(),
    planView({ width: 1000, height: 300, panXMm: -70000, panYMm: 4500, zoom: 0.75, cellMm: 1000 }),
    planView({ zoom: V.PLAN_ZOOM_MIN }),
    planView({ zoom: V.PLAN_ZOOM_MAX }),
  ];
}

/** `view` with the pan (and zoom) a viewsync function returned. */
function applied(view, change) {
  return Object.assign({}, view, change);
}

/** Where `anchorMm` sits in the plan view, in px from the visible range's minimum corner. */
function planPixel(view, anchorMm) {
  var r = V.visibleRange(view);
  return [
    ((anchorMm[0] - r.minX) / (r.maxX - r.minX)) * view.width,
    ((anchorMm[1] - r.minY) / (r.maxY - r.minY)) * view.height,
  ];
}

function assertAnchorFixed(before, after, anchorMm, message) {
  var p = planPixel(before, anchorMm);
  var q = planPixel(after, anchorMm);
  assertClose(q[0], p[0], before.width, message + " x");
  assertClose(q[1], p[1], before.height, message + " y");
}

/** The horizontal mapping of Editor.views.sectionWorldToScreen. */
function cutPixelX(cut, cellMm, widthPx, alongMm) {
  return widthPx / 2 + ((alongMm - cut.panAlongMm) * cut.zoom) / cellMm;
}

/** The vertical mapping of Editor.views.sectionWorldToScreen for height window `zw`. */
function cutPixelY(zw, heightPx, zMm) {
  var cut = V.cutHeight(zw, heightPx);
  return heightPx / 2 - (zMm - cut.zPanMm) * cut.zZoom;
}

function assertCutShowsRange(view, axis, widthPx, message) {
  var r = V.visibleRange(view);
  var cut = V.cutAlong(view, axis, widthPx);
  var min = axis === "x" ? r.minX : r.minY;
  var max = axis === "x" ? r.maxX : r.maxY;
  assertClose(cutPixelX(cut, view.cellMm, widthPx, min), 0, widthPx, message + " min");
  assertClose(cutPixelX(cut, view.cellMm, widthPx, max), widthPx, widthPx, message + " max");
}

function heightWindow() {
  return { manual: false, centerMm: -4000, spanMm: 30000 };
}

// visibleRange.

test("visibleRange spans the canvas in cells and is centred on the pan", function () {
  planViews().forEach(function (view, i) {
    var r = V.visibleRange(view);
    var spanX = (view.width * view.cellMm) / view.zoom;
    var spanY = (view.height * view.cellMm) / view.zoom;
    assertClose(r.maxX - r.minX, spanX, 0, "span x of view " + i);
    assertClose(r.maxY - r.minY, spanY, 0, "span y of view " + i);
    assertClose((r.minX + r.maxX) / 2, view.panXMm, spanX, "centre x of view " + i);
    assertClose((r.minY + r.maxY) / 2, view.panYMm, spanY, "centre y of view " + i);
  });
});

// cutAlong.

test("a cut of any width shows exactly the visible range on its axis", function () {
  planViews().forEach(function (view, i) {
    [["x", view.width], ["y", view.height]].forEach(function (side) {
      [side[1] / 2, side[1], side[1] * 1.5].forEach(function (widthPx) {
        assertCutShowsRange(view, side[0], widthPx, "view " + i + " axis " + side[0] + " " + widthPx + " px");
      });
    });
  });
});

test("a cut is centred on the plan's pan on its axis", function () {
  var view = planView();
  assertEqual(V.cutAlong(view, "x", 420).panAlongMm, view.panXMm);
  assertEqual(V.cutAlong(view, "y", 420).panAlongMm, view.panYMm);
});

// zoomPlanAbout.

test("zooming the plan scales the zoom and keeps the anchor's pixel", function () {
  planViews().slice(0, 2).forEach(function (view, i) {
    var r = V.visibleRange(view);
    var anchor = [r.minX + 0.2 * (r.maxX - r.minX), r.minY + 0.9 * (r.maxY - r.minY)];
    [V.WHEEL_FACTOR, 1 / V.WHEEL_FACTOR].forEach(function (factor) {
      var after = applied(view, V.zoomPlanAbout(view, anchor, factor));
      assertClose(after.zoom, view.zoom * factor, 0, "zoom of view " + i);
      assertAnchorFixed(view, after, anchor, "view " + i + " factor " + factor);
    });
  });
});

test("an anchor coordinate equal to the pan keeps that pan coordinate", function () {
  var view = planView();
  [1.7, 0.6].forEach(function (factor) {
    var alongX = V.zoomPlanAbout(view, [view.panXMm + 9000, view.panYMm], factor);
    assertEqual(alongX.panYMm, view.panYMm);
    assert(alongX.panXMm !== view.panXMm, "pan x did not follow the anchor");
    var alongY = V.zoomPlanAbout(view, [view.panXMm, view.panYMm + 9000], factor);
    assertEqual(alongY.panXMm, view.panXMm);
    assert(alongY.panYMm !== view.panYMm, "pan y did not follow the anchor");
  });
});

test("zooming past a bound already reached changes nothing", function () {
  [[V.PLAN_ZOOM_MAX, 1.5], [V.PLAN_ZOOM_MIN, 1 / 1.5]].forEach(function (c) {
    var view = planView({ zoom: c[0] });
    var after = V.zoomPlanAbout(view, [view.panXMm + 777, view.panYMm - 333], c[1]);
    assertEqual(after.zoom, c[0]);
    assertEqual(after.panXMm, view.panXMm);
    assertEqual(after.panYMm, view.panYMm);
  });
});

test("a zoom that would cross a bound lands on it with the anchor fixed", function () {
  [[V.PLAN_ZOOM_MAX, 1 / 1.2, 3], [V.PLAN_ZOOM_MIN, 1.2, 1 / 3]].forEach(function (c) {
    var view = planView({ zoom: c[0] * c[1] });
    var r = V.visibleRange(view);
    var anchor = [r.minX, r.minY + 0.25 * (r.maxY - r.minY)];
    var after = applied(view, V.zoomPlanAbout(view, anchor, c[2]));
    assertEqual(after.zoom, c[0]);
    assertAnchorFixed(view, after, anchor, "bound " + c[0]);
  });
});

// panPlanFromCut.

test("a cut drag of zero returns the start pan", function () {
  var view = planView();
  ["x", "y"].forEach(function (axis) {
    var pan = V.panPlanFromCut(view, axis, 420, 0);
    assertEqual(pan.panXMm, view.panXMm);
    assertEqual(pan.panYMm, view.panYMm);
  });
});

test("dragging right across the whole cut lowers the pan by the visible span on its axis", function () {
  var view = planView();
  var r = V.visibleRange(view);
  var alongX = V.panPlanFromCut(view, "x", 420, 420);
  assertClose(view.panXMm - alongX.panXMm, r.maxX - r.minX, 0, "axis x");
  assertEqual(alongX.panYMm, view.panYMm);
  var alongY = V.panPlanFromCut(view, "y", 700, 700);
  assertClose(view.panYMm - alongY.panYMm, r.maxY - r.minY, 0, "axis y");
  assertEqual(alongY.panXMm, view.panXMm);
});

test("the dragged map point stays under the pointer in the cut", function () {
  var view = planView();
  [["x", view.panXMm + 5000], ["y", view.panYMm + 5000]].forEach(function (c) {
    var before = cutPixelX(V.cutAlong(view, c[0], 420), view.cellMm, 420, c[1]);
    var after = applied(view, V.panPlanFromCut(view, c[0], 420, -65));
    assertClose(cutPixelX(V.cutAlong(after, c[0], 420), view.cellMm, 420, c[1]), before - 65, 420, "axis " + c[0]);
  });
});

// Height window.

test("the automatic height window is centred on the terrain with a margin", function () {
  var zw = V.autoZWindow(-2000, 8000);
  assertEqual(zw.manual, false);
  assertClose(zw.centerMm, 3000, 0, "centre");
  assertClose(zw.spanMm, 10000 * 1.2, 0, "span");
});

test("a flat map still gets a height window", function () {
  var zw = V.autoZWindow(-500, -500);
  assertEqual(zw.manual, false);
  assertClose(zw.centerMm, -500, 0, "centre");
  assertClose(zw.spanMm, 1.2, 0, "span");
});

test("a cut's height mapping fits the window's span to its height", function () {
  var zw = heightWindow();
  [150, 560].forEach(function (heightPx) {
    var cut = V.cutHeight(zw, heightPx);
    assertEqual(cut.zPanMm, zw.centerMm);
    assertClose(cut.zZoom * zw.spanMm, heightPx, 0, heightPx + " px");
  });
});

test("dragging the height window down raises its centre, up lowers it", function () {
  var zw = heightWindow();
  var down = V.panZWindow(zw, 300, 300);
  assertClose(down.centerMm - zw.centerMm, zw.spanMm, 0, "a full height is one span");
  var up = V.panZWindow(zw, 300, -40);
  assert(up.centerMm < zw.centerMm, "drag up lowers the centre");
  [down, up].forEach(function (after) {
    assertEqual(after.manual, true);
    assertEqual(after.spanMm, zw.spanMm);
  });
});

test("zooming the height window divides its span and keeps the anchor's pixel", function () {
  var zw = heightWindow();
  var anchor = zw.centerMm + 0.3 * zw.spanMm;
  [V.WHEEL_FACTOR, 1 / V.WHEEL_FACTOR].forEach(function (factor) {
    var after = V.zoomZWindowAbout(zw, anchor, factor);
    assertEqual(after.manual, true);
    assertClose(after.spanMm, zw.spanMm / factor, 0, "span");
    assertClose(cutPixelY(after, 300, anchor), cutPixelY(zw, 300, anchor), 300, "factor " + factor);
  });
});

test("the height window's span stops at its bounds with the anchor fixed", function () {
  [[V.Z_SPAN_MIN_MM, 1.2, 3], [V.Z_SPAN_MAX_MM, 1 / 1.2, 1 / 3]].forEach(function (c) {
    var zw = { manual: false, centerMm: 2500, spanMm: c[0] * c[1] };
    var anchor = zw.centerMm - 0.4 * zw.spanMm;
    var after = V.zoomZWindowAbout(zw, anchor, c[2]);
    assertEqual(after.manual, true);
    assertEqual(after.spanMm, c[0]);
    assertClose(cutPixelY(after, 300, anchor), cutPixelY(zw, 300, anchor), 300, "bound " + c[0]);
  });
});

// The whole module.

test("no function changes its arguments", function () {
  var view = planView();
  var anchor = [20000, 1000];
  var zw = heightWindow();
  var before = JSON.stringify([view, anchor, zw]);
  V.visibleRange(view);
  V.cutAlong(view, "x", 420);
  V.zoomPlanAbout(view, anchor, 1.5);
  V.panPlanFromCut(view, "y", 420, 33);
  V.cutHeight(zw, 300);
  V.panZWindow(zw, 300, 20);
  V.zoomZWindowAbout(zw, 1000, 1.5);
  assertEqual(JSON.stringify([view, anchor, zw]), before);
});

test("smoke: zooming in the x-cut moves the plan and leaves the y-cut's centre", function () {
  var view = planView();
  var xWidth = 420;
  var yWidth = 840;
  var xCut = V.cutAlong(view, "x", xWidth);
  var yCut = V.cutAlong(view, "y", yWidth);
  var along = view.panXMm + 0.3 * (V.visibleRange(view).maxX - view.panXMm);
  var after = applied(view, V.zoomPlanAbout(view, [along, view.panYMm], V.WHEEL_FACTOR));
  assert(after.zoom > view.zoom, "zoomed in");
  assertClose(cutPixelX(V.cutAlong(after, "x", xWidth), view.cellMm, xWidth, along),
    cutPixelX(xCut, view.cellMm, xWidth, along), xWidth, "anchor in the x-cut");
  assertEqual(V.cutAlong(after, "y", yWidth).panAlongMm, yCut.panAlongMm);
  assertCutShowsRange(after, "x", xWidth, "x-cut");
  assertCutShowsRange(after, "y", yWidth, "y-cut");
});
