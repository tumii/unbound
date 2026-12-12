/* Editor.geometry: AABBs, capsule ends, plan hits and segment distance, as relations from the
 * functions' documented rules. */
var G = Editor.geometry;

function near(box, expected, message) {
  ["minX", "maxX", "minY", "maxY", "minZ", "maxZ"].forEach(function (k) {
    if (k in expected) assertNear(box[k], expected[k], 1e-6, (message || "") + " " + k);
  });
}

function frustum(yaw) {
  return {
    kind: "frustum", center_mm: [1000, -2000, 3000], bottom_radius_mm: 4000, top_radius_mm: 1500,
    half_height_mm: 2500, yaw_deg: yaw,
  };
}

test("frustum AABB spans the larger radius and the half height, whatever the yaw", function () {
  [0, 37].forEach(function (yaw) {
    near(G.structureAabb(frustum(yaw), function () { return 0; }),
      { minX: -3000, maxX: 5000, minY: -6000, maxY: 2000, minZ: 500, maxZ: 5500 }, "yaw " + yaw);
  });
  var wide = frustum(0);
  wide.top_radius_mm = 6000;
  near(G.structureAabb(wide), { minX: -5000, maxX: 7000 }, "top wider");
});

test("sphere AABB spans the radius on every axis", function () {
  near(G.structureAabb({ kind: "sphere", center_mm: [10, 20, 30], radius_mm: 500 }),
    { minX: -490, maxX: 510, minY: -480, maxY: 520, minZ: -470, maxZ: 530 });
});

test("box AABB spans half_mm at yaw 0 and swaps x and y at yaw 90", function () {
  var box = { kind: "box", center_mm: [0, 0, 1000], half_mm: [3000, 1000, 500], yaw_deg: 0 };
  near(G.structureAabb(box), { minX: -3000, maxX: 3000, minY: -1000, maxY: 1000, minZ: 500, maxZ: 1500 });
  box.yaw_deg = 90;
  near(G.structureAabb(box), { minX: -1000, maxX: 1000, minY: -3000, maxY: 3000, minZ: 500, maxZ: 1500 });
});

test("ground_relative shifts the z bounds by the sampled terrain only", function () {
  var calls = 0;
  var sampler = function () { calls += 1; return 5000; };
  var sphere = { kind: "sphere", center_mm: [0, 0, 100], radius_mm: 500 };
  var flat = G.structureAabb(sphere, sampler);
  assertEqual(calls, 0, "sampler used without ground_relative");
  sphere.ground_relative = true;
  var raised = G.structureAabb(sphere, sampler);
  assertEqual(raised.minZ, flat.minZ + 5000);
  assertEqual(raised.maxZ, flat.maxZ + 5000);
  assertEqual(raised.minX, flat.minX);
  assertEqual(raised.maxY, flat.maxY);
});

test("capsule AABB upright: z spans half length plus radius", function () {
  near(G.capsuleAabb([0, 0, 0], 100, 400, 0, 0),
    { minX: -100, maxX: 100, minY: -100, maxY: 100, minZ: -500, maxZ: 500 });
});

test("capsule AABB lying toward 0 spans x, toward 90 spans y", function () {
  near(G.capsuleAabb([0, 0, 0], 100, 400, 90, 0),
    { minX: -500, maxX: 500, minY: -100, maxY: 100, minZ: -100, maxZ: 100 });
  near(G.capsuleAabb([0, 0, 0], 100, 400, 90, 90),
    { minX: -100, maxX: 100, minY: -500, maxY: 500, minZ: -100, maxZ: 100 });
});

test("capsule plan ends: upright at the centre, lying toward 0 along x", function () {
  var ends = G.capsulePlanEnds({ center_mm: [10, 20, 30], radius_mm: 100, half_length_mm: 400 });
  ends.forEach(function (p) {
    assertNear(p[0], 10, 1e-6);
    assertNear(p[1], 20, 1e-6);
  });
  ends = G.capsulePlanEnds(
    { center_mm: [10, 20, 30], radius_mm: 100, half_length_mm: 400, tilt_deg: 90, tilt_toward_deg: 0 });
  var xs = [ends[0][0], ends[1][0]].sort(function (a, b) { return a - b; });
  assertNear(xs[0], -390, 1e-6);
  assertNear(xs[1], 410, 1e-6);
  assertNear(ends[0][1], 20, 1e-6);
  assertNear(ends[1][1], 20, 1e-6);
});

function cliff() {
  return {
    form: "cliff", look: "cliff", points_mm: [[0, 0], [4000, 2000], [1000, 6000]], half_width_mm: 500,
    z_mm: [-100, 1200],
  };
}

test("cliff AABB spans the points plus half width and its z", function () {
  near(G.featureAabb(cliff()), { minX: -500, maxX: 4500, minY: -500, maxY: 6500, minZ: -100, maxZ: 1200 });
});

test("blocks AABB is the union of the blocks' AABBs", function () {
  var a = { kind: "box", center_mm: [0, 0, 300], half_mm: [1000, 500, 300] };
  var b = { kind: "sphere", center_mm: [5000, -3000, 2000], radius_mm: 800 };
  var ua = G.structureAabb(a);
  var ub = G.structureAabb(b);
  near(G.featureAabb({ form: "blocks", look: "rock", blocks: [a, b] }), {
    minX: Math.min(ua.minX, ub.minX), maxX: Math.max(ua.maxX, ub.maxX),
    minY: Math.min(ua.minY, ub.minY), maxY: Math.max(ua.maxY, ub.maxY),
    minZ: Math.min(ua.minZ, ub.minZ), maxZ: Math.max(ua.maxZ, ub.maxZ),
  });
});

test("ground_relative capsule feature shifts z by the sampler", function () {
  var f = {
    form: "capsule", look: "rock", center_mm: [0, 0, 100], radius_mm: 100, half_length_mm: 400,
    tilt_deg: 0, tilt_toward_deg: 0, ground_relative: false,
  };
  var sampler = function () { return 5000; };
  var flat = G.featureAabb(f, sampler);
  f.ground_relative = true;
  var raised = G.featureAabb(f, sampler);
  assertNear(raised.minZ, flat.minZ + 5000, 1e-6);
  assertNear(raised.maxZ, flat.maxZ + 5000, 1e-6);
  assertNear(raised.minX, flat.minX, 1e-6);
});

test("cliff plan hit reaches half width plus tolerance and not 1 mm farther", function () {
  // The first segment runs (0,0)-(4000,2000); its unit normal (-1, 2) / sqrt(5) points toward
  // the third point, so step the other way, where no other segment is nearer.
  var tol = 50;
  var mid = [2000, 1000];
  var nx = -1 / Math.sqrt(5);
  var ny = 2 / Math.sqrt(5);
  var inside = 500 + tol - 1e-6;
  var outside = 500 + tol + 1;
  assert(G.featurePlanHit(cliff(), mid[0] - nx * inside, mid[1] - ny * inside, tol), "edge missed");
  assert(!G.featurePlanHit(cliff(), mid[0] - nx * outside, mid[1] - ny * outside, tol), "1 mm beyond hit");
});

test("capsule plan hit reaches radius plus tolerance and not 1 mm farther", function () {
  var f = {
    form: "capsule", look: "rock", center_mm: [0, 0, 0], radius_mm: 300, half_length_mm: 1000,
    tilt_deg: 90, tilt_toward_deg: 0, ground_relative: false,
  };
  var tol = 20;
  assert(G.featurePlanHit(f, 0, 320, tol), "edge missed");
  assert(!G.featurePlanHit(f, 0, 321, tol), "1 mm beyond hit");
  assert(G.featurePlanHit(f, 1320, 0, tol), "end cap missed");
  assert(!G.featurePlanHit(f, 1321, 0, tol), "1 mm beyond the end cap hit");
});

test("distanceToSegment: foot inside, beyond an end, degenerate", function () {
  assertNear(G.distanceToSegment(5, 3, [0, 0], [10, 0]), 3, 1e-9);
  assertNear(G.distanceToSegment(13, 4, [0, 0], [10, 0]), 5, 1e-9);
  assertNear(G.distanceToSegment(-3, -4, [0, 0], [10, 0]), 5, 1e-9);
  assertNear(G.distanceToSegment(3, 4, [0, 0], [0, 0]), 5, 1e-9);
});
