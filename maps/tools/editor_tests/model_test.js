/* Editor.model: the grid mapping, the record readers and writers, validate and fromBundle's
 * failures, from the functions' documented behaviour. The PNG decoder is replaced by an IHDR
 * reader (only the dimensions matter). */
var M = Editor.model;

Editor.png.decodeGray = async function (bytes) {
  var view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  var width = view.getUint32(16);
  var height = view.getUint32(20);
  return { width: width, height: height, bitDepth: bytes[24], samples: new Uint16Array(width * height) };
};

/** The first 33 bytes of a 16-bit gray PNG of the given size: enough for the IHDR stub. */
function pngHeader(width, height) {
  var bytes = new Uint8Array(33);
  bytes.set([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 13, 0x49, 0x48, 0x44, 0x52]);
  var view = new DataView(bytes.buffer);
  view.setUint32(16, width);
  view.setUint32(20, height);
  bytes[24] = 16;
  return bytes;
}

/** A minimal manifest with one 4 x 4 layer and one spawn zone; `extra` keys are merged in. */
function manifest(extra) {
  var m = {
    name: "t",
    cell_size_mm: 1000,
    layers: [{ heightmap: "t_layer0.png", z_zero_mm: 0, z_step_mm: 1 }],
    spawn_zones: [{ shape: "circle", center_mm: [0, 0], radius_mm: 1000, team: 1 }],
  };
  Object.keys(extra || {}).forEach(function (k) { m[k] = extra[k]; });
  return m;
}

function bundleOf(m, withPngs) {
  var entries = { "t.json": new TextEncoder().encode(JSON.stringify(m)) };
  if (withPngs !== false) {
    m.layers.forEach(function (layer) { entries[layer.heightmap] = pngHeader(4, 4); });
  }
  return entries;
}

function has(obj, key) {
  return Object.prototype.hasOwnProperty.call(obj, key);
}

function captureZone(extra) {
  var z = { shape: "circle", center_mm: [0, 0], radius_mm: 1000, kind: "capture", name: "a" };
  Object.keys(extra || {}).forEach(function (k) { z[k] = extra[k]; });
  return z;
}

async function findingsForZone(zone) {
  return M.validate(await M.fromBundle(bundleOf(manifest({ zones: [zone] }))));
}

async function rejection(promise) {
  try {
    await promise;
  } catch (e) {
    return e;
  }
  return null;
}

// Grid mapping.

test("column mapping round-trips at the edges and the middle", function () {
  var w = 9;
  var cell = 2000;
  [0, 4, w - 1].forEach(function (c) {
    assertNear(M.columnOfWorldX(M.worldXOfColumn(c, w, cell), w, cell), c, 1e-9, "column " + c);
  });
});

test("row mapping round-trips at the edges and the middle", function () {
  var h = 7;
  var cell = 1500;
  [0, 3, h - 1].forEach(function (r) {
    assertNear(M.rowOfWorldY(M.worldYOfRow(r, h, cell), h, cell), r, 1e-9, "row " + r);
  });
});

test("row 0 has the largest world y", function () {
  var h = 7;
  for (var r = 1; r < h; r += 1) {
    assert(M.worldYOfRow(0, h, 1000) > M.worldYOfRow(r, h, 1000), "row " + r);
  }
});

// (a) ground_relative.

test("ground_relative true survives a structure round trip", function () {
  var src = { kind: "box", center_mm: [0, 0, 500], half_mm: [1000, 1000, 500], ground_relative: true };
  assertEqual(M.structureRecordToManifest(M.structureRecordFromManifest(src)).ground_relative, true);
});

test("ground_relative true survives an objective round trip", function () {
  var src = { kind: "flag_stand", team: 1, position_mm: [0, 0, 100], ground_relative: true };
  assertEqual(M.objectiveRecordToManifest(M.objectiveRecordFromManifest(src)).ground_relative, true);
});

test("ground_relative true survives a capsule feature round trip", function () {
  var src = { look: "rock", center_mm: [0, 0, 100], radius_mm: 500, half_length_mm: 200, ground_relative: true };
  assertEqual(M.featureRecordToManifest(M.featureRecordFromManifest(src)).ground_relative, true);
});

test("ground_relative false or absent is held false and not written", function () {
  [false, undefined].forEach(function (flag) {
    var s = { kind: "box", center_mm: [0, 0, 500], half_mm: [1000, 1000, 500] };
    var o = { kind: "flag_stand", team: 1, position_mm: [0, 0, 100] };
    var f = { look: "rock", center_mm: [0, 0, 100], radius_mm: 500, half_length_mm: 200 };
    if (flag !== undefined) {
      s.ground_relative = flag;
      o.ground_relative = flag;
      f.ground_relative = flag;
    }
    var sr = M.structureRecordFromManifest(s);
    var or = M.objectiveRecordFromManifest(o);
    var fr = M.featureRecordFromManifest(f);
    assertEqual(sr.ground_relative, false, "structure record");
    assertEqual(or.ground_relative, false, "objective record");
    assertEqual(fr.ground_relative, false, "feature record");
    assert(!has(M.structureRecordToManifest(sr), "ground_relative"), "structure written");
    assert(!has(M.objectiveRecordToManifest(or), "ground_relative"), "objective written");
    assert(!has(M.featureRecordToManifest(fr), "ground_relative"), "feature written");
  });
});

// (b) Zones.

test("capture zone record keeps kind capture and course", function () {
  assertEqual(M.captureZoneRecordFromManifest(captureZone({ kind: "capture" })).kind, "capture");
  assertEqual(M.captureZoneRecordFromManifest(captureZone({ kind: "course" })).kind, "course");
});

test("capture zone record defaults owner to 0 and z_span_mm to null", function () {
  var r = M.captureZoneRecordFromManifest(captureZone());
  assertEqual(r.owner, 0);
  assertEqual(r.z_span_mm, null);
});

test("capture zone record copies z_span_mm", function () {
  var src = captureZone({ z_span_mm: [100, 900] });
  var r = M.captureZoneRecordFromManifest(src);
  src.z_span_mm[0] = -5;
  src.z_span_mm[1] = -1;
  assertEqual(r.z_span_mm, [100, 900]);
});

test("capture zone writer omits owner 0 and a null span", function () {
  var out = M.captureZoneRecordToManifest(M.captureZoneRecordFromManifest(captureZone({ owner: 0 })));
  assert(!has(out, "owner"), "owner written");
  assert(!has(out, "z_span_mm"), "z_span_mm written");
  assertEqual(out.kind, "capture");
});

test("capture zone writer writes a non-zero owner and a set span", function () {
  var out = M.captureZoneRecordToManifest(
    M.captureZoneRecordFromManifest(captureZone({ owner: 2, z_span_mm: [100, 900] })));
  assertEqual(out.owner, 2);
  assertEqual(out.z_span_mm, [100, 900]);
});

test("validate rejects an empty z span and accepts a 1 mm one", async function () {
  var bad = await findingsForZone(captureZone({ z_span_mm: [500, 500] }));
  var spanFindings = bad.filter(function (f) { return f.indexOf("z span min must be below max") !== -1; });
  assertEqual(spanFindings.length, 1, JSON.stringify(bad));
  var good = await findingsForZone(captureZone({ z_span_mm: [500, 501] }));
  assertEqual(good, []);
});

test("validate rejects owner 5 and accepts owner 4", async function () {
  var bad = await findingsForZone(captureZone({ owner: 5 }));
  assert(bad.length > 0, "no finding for owner 5");
  var good = await findingsForZone(captureZone({ owner: 4 }));
  assertEqual(good, []);
});

test("spawn zone writer omits a null span and writes a set one", function () {
  var plain = { shape: "circle", center_mm: [0, 0], radius_mm: 1000, team: 1 };
  assert(!has(M.zoneRecordToManifest(M.zoneRecordFromManifest(plain)), "z_span_mm"), "null span written");
  var spanned = { shape: "circle", center_mm: [0, 0], radius_mm: 1000, team: 1, z_span_mm: [10, 20] };
  assertEqual(M.zoneRecordToManifest(M.zoneRecordFromManifest(spanned)).z_span_mm, [10, 20]);
});

// Flag zones and the stands linked to them.

function stand(team, zone) {
  var o = { kind: "flag_stand", team: team, position_mm: [0, 0, 0] };
  if (zone !== undefined) o.zone = zone;
  return o;
}

/** A manifest with a capture zone (0), a flag zone (1), its linked spawn zone, and the given
 *  objectives; without them, both team stands and the flag zone's one linked stand (2). */
function flagManifest(objectives, flagZoneExtra) {
  var flag = captureZone({ kind: "flag", name: "side" });
  Object.keys(flagZoneExtra || {}).forEach(function (k) { flag[k] = flagZoneExtra[k]; });
  return manifest({
    modes: ["two_flag"],
    zones: [captureZone({ name: "centre" }), flag],
    spawn_zones: [
      { shape: "circle", center_mm: [0, 0], radius_mm: 1000, team: 1 },
      { shape: "circle", center_mm: [0, 0], radius_mm: 1000, team: 0, zone: 1 },
    ],
    objectives: objectives || [stand(1), stand(2), stand(0, 1)],
  });
}

async function flagFindings(objectives, flagZoneExtra) {
  return M.validate(await M.fromBundle(bundleOf(flagManifest(objectives, flagZoneExtra))));
}

var NEEDS_ONE_STAND = "zone 1: a flag zone needs exactly one linked flag stand";

test("a zone record keeps kind flag, and the writer writes it", function () {
  var record = M.captureZoneRecordFromManifest(captureZone({ kind: "flag" }));
  assertEqual(record.kind, "flag", "record");
  assertEqual(M.captureZoneRecordToManifest(record).kind, "flag", "written");
});

test("an objective's zone survives the record round trip, index 0 included", function () {
  [0, 1, 7].forEach(function (zone) {
    var record = M.objectiveRecordFromManifest(stand(0, zone));
    assertEqual(record.zone, zone, "record");
    assertEqual(M.objectiveRecordToManifest(record).zone, zone, "written");
  });
});

test("an objective without a zone is held null and writes no zone", function () {
  var record = M.objectiveRecordFromManifest(stand(1));
  assertEqual(record.zone, null);
  assert(!has(M.objectiveRecordToManifest(record), "zone"), "null zone written");
  record.zone = undefined;
  assert(!has(M.objectiveRecordToManifest(record), "zone"), "undefined zone written");
});

test("open and save keep a flag zone and its stand's link", async function () {
  var out = M.toManifest(await M.fromBundle(bundleOf(flagManifest())));
  assertEqual(out.zones.map(function (z) { return z.kind; }), ["capture", "flag"]);
  assertEqual(out.objectives.map(function (o) { return has(o, "zone") ? o.zone : "none"; }),
    ["none", "none", 1]);
});

test("validate accepts a flag zone with one linked stand", async function () {
  assertEqual(await flagFindings(), []);
});

test("validate finds a link outside the zones", async function () {
  for (var zone of [2, 7]) {
    assertEqual(await flagFindings([stand(1), stand(2), stand(0, 1), stand(0, zone)]),
      ["objective 3: zone " + zone + " does not exist"]);
  }
});

test("validate finds a link to a zone of another kind", async function () {
  for (var kind of ["capture", "course"]) {
    var m = flagManifest([stand(1), stand(2), stand(0, 1), stand(0, 0)]);
    m.zones[0].kind = kind;
    assertEqual(M.validate(await M.fromBundle(bundleOf(m))),
      ["objective 3: zone 0 is not of kind flag"], kind);
  }
});

test("validate finds a linked stand with a team", async function () {
  assertEqual(await flagFindings([stand(1), stand(2), stand(2, 1)]),
    ["objective 2: a stand linked to a zone needs team 0"]);
});

test("validate reports a linked stand's team beside its bad link", async function () {
  var findings = await flagFindings([stand(0, 1), stand(1, 0), stand(2, 9)]);
  assertEqual(findings.slice().sort(), [
    "objective 1: a stand linked to a zone needs team 0",
    "objective 1: zone 0 is not of kind flag",
    "objective 2: a stand linked to a zone needs team 0",
    "objective 2: zone 9 does not exist",
  ]);
});

test("validate finds an owned flag zone", async function () {
  assertEqual(await flagFindings(undefined, { owner: 1 }), ["zone 1: a flag zone needs owner 0"]);
});

test("validate finds a flag zone with no linked stand or with two", async function () {
  assertEqual(await flagFindings([stand(1), stand(2), stand(0)]), [NEEDS_ONE_STAND], "none");
  assertEqual(await flagFindings([stand(1), stand(2), stand(0, 1), stand(0, 1)]),
    [NEEDS_ONE_STAND], "two");
});

// Team outlines.

function box(extra) {
  var b = { kind: "box", center_mm: [0, 0, 500], half_mm: [1000, 1000, 500] };
  Object.keys(extra || {}).forEach(function (k) { b[k] = extra[k]; });
  return b;
}

/** The findings about team outlines for a manifest with the given structures and spawn zones. */
async function teamOutlineFindings(structures, spawnZones) {
  var m = manifest({ structures: structures, spawn_zones: spawnZones });
  return M.validate(await M.fromBundle(bundleOf(m)))
    .filter(function (f) { return f.indexOf("team outline") !== -1; });
}

test("open and save keep a team outline, a colour and no outline key", async function () {
  var m = manifest({
    structures: [box({ outline_color: M.TEAM_OUTLINE }), box({ outline_color: [1, 0, 0, 1] }), box()],
  });
  var out = M.toManifest(await M.fromBundle(bundleOf(m))).structures;
  assertEqual(out[0].outline_color, "team");
  assertEqual(out[1].outline_color, [1, 0, 0, 1]);
  assert(!has(out[2], "outline_color"), "outline_color written");
});

test("validate finds each team outline in a model without spawn zones", async function () {
  var team = box({ outline_color: "team" });
  assertEqual(await teamOutlineFindings([box(), team, box({ outline_color: [1, 0, 0, 1] }), team], []),
    ["structure 1: a team outline needs a spawn zone", "structure 3: a team outline needs a spawn zone"]);
});

test("validate accepts a team outline in a model with a spawn zone", async function () {
  assertEqual(await teamOutlineFindings([box({ outline_color: "team" })], manifest().spawn_zones), []);
});

// (c) Frustum and sphere.

test("frustum and sphere round-trip with their shape keys", function () {
  var frustum = {
    kind: "frustum", center_mm: [100, 200, 300], bottom_radius_mm: 4000, top_radius_mm: 1500,
    half_height_mm: 2500, yaw_deg: 30,
  };
  var sphere = { kind: "sphere", center_mm: [100, 200, 300], radius_mm: 2500 };
  assertEqual(M.structureRecordToManifest(M.structureRecordFromManifest(frustum)), frustum);
  assertEqual(M.structureRecordToManifest(M.structureRecordFromManifest(sphere)), sphere);
});

test("carve keys round-trip with carve_terrain", function () {
  ["frustum", "sphere"].forEach(function (kind) {
    var src = kind === "frustum" ?
      { kind: kind, center_mm: [0, 0, 0], bottom_radius_mm: 4000, top_radius_mm: 1500, half_height_mm: 2500 } :
      { kind: kind, center_mm: [0, 0, 0], radius_mm: 2500 };
    src.carve_terrain = true;
    src.carve_bottom_mm = 300;
    src.carve_inset_mm = 150;
    assertEqual(M.structureRecordToManifest(M.structureRecordFromManifest(src)), src, kind);
  });
});

test("carve depths are not written without carve_terrain", function () {
  var r = M.structureRecordFromManifest({ kind: "sphere", center_mm: [0, 0, 0], radius_mm: 2500 });
  r.carve_bottom_mm = 300;
  r.carve_inset_mm = 150;
  var out = M.structureRecordToManifest(r);
  assert(!has(out, "carve_terrain"), "carve_terrain written");
  assert(!has(out, "carve_bottom_mm"), "carve_bottom_mm written");
  assert(!has(out, "carve_inset_mm"), "carve_inset_mm written");
});

test("yaw_deg 0 is omitted", function () {
  var src = {
    kind: "frustum", center_mm: [0, 0, 0], bottom_radius_mm: 4000, top_radius_mm: 1500,
    half_height_mm: 2500, yaw_deg: 0,
  };
  assert(!has(M.structureRecordToManifest(M.structureRecordFromManifest(src)), "yaw_deg"));
});

// (d) Features.

test("capsule, cliff and blocks features round-trip", function () {
  var capsule = {
    look: "rock", seed: 7, center_mm: [1, 2, 3], radius_mm: 500, half_length_mm: 200, tilt_deg: 30,
    tilt_toward_deg: 45,
  };
  var cliff = {
    look: "cliff", seed: 3, points_mm: [[0, 0], [1000, 500], [2000, 0]], half_width_mm: 800,
    z_mm: [-100, 1200],
  };
  var blocks = {
    look: "rock", seed: 2,
    blocks: [{ kind: "box", center_mm: [0, 0, 300], half_mm: [1500, 600, 300], yaw_deg: 90 }],
  };
  [capsule, cliff, blocks].forEach(function (f) {
    assertEqual(M.featureRecordToManifest(M.featureRecordFromManifest(f)), f, f.look);
  });
});

test("feature forms are told apart", function () {
  assertEqual(M.featureRecordFromManifest(
    { look: "rock", center_mm: [0, 0, 0], radius_mm: 1, half_length_mm: 1 }).form, "capsule");
  assertEqual(M.featureRecordFromManifest(
    { look: "cliff", points_mm: [[0, 0]], half_width_mm: 1, z_mm: [0, 1] }).form, "cliff");
  assertEqual(M.featureRecordFromManifest(
    { look: "rock", blocks: [{ kind: "box", center_mm: [0, 0, 0], half_mm: [1, 1, 1] }] }).form, "blocks");
});

test("feature seed absent is null and not written", function () {
  var r = M.featureRecordFromManifest({ look: "rock", center_mm: [0, 0, 0], radius_mm: 1, half_length_mm: 1 });
  assertEqual(r.seed, null);
  assert(!has(M.featureRecordToManifest(r), "seed"));
  r.seed = 11;
  assertEqual(M.featureRecordToManifest(r).seed, 11);
});

test("feature mirror false is written and true is not", function () {
  var src = { look: "rock", center_mm: [0, 0, 0], radius_mm: 1, half_length_mm: 1 };
  var r = M.featureRecordFromManifest(src);
  assertEqual(r.mirror, true);
  assert(!has(M.featureRecordToManifest(r), "mirror"), "mirror true written");
  src.mirror = false;
  assertEqual(M.featureRecordToManifest(M.featureRecordFromManifest(src)).mirror, false);
});

// The three fixes.

test("layer z_step_mm and z_zero_mm are written unrounded", async function () {
  var m = manifest();
  m.layers[0].z_step_mm = 31.25;
  m.layers[0].z_zero_mm = -1234.5;
  var model = await M.fromBundle(bundleOf(m));
  var out = M.layerRecordToManifest(model.layers[0]);
  assertEqual(out.z_step_mm, 31.25);
  assertEqual(out.z_zero_mm, -1234.5);
  assertEqual(M.toManifest(model).layers[0].z_zero_mm, -1234.5);
});

test("layer fade pair is kept, and absent stays absent", async function () {
  var m = manifest();
  m.layers[0].fade_color = [0.2, 0.3, 0.4, 1];
  m.layers[0].fade_heights_mm = [1000, 5000];
  var out = M.layerRecordToManifest((await M.fromBundle(bundleOf(m))).layers[0]);
  assertEqual(out.fade_color, [0.2, 0.3, 0.4, 1]);
  assertEqual(out.fade_heights_mm, [1000, 5000]);
  var plain = M.layerRecordToManifest((await M.fromBundle(bundleOf(manifest()))).layers[0]);
  assert(!has(plain, "fade_color"), "fade_color written");
  assert(!has(plain, "fade_heights_mm"), "fade_heights_mm written");
});

function scaledBox() {
  return M.structureRecordFromManifest(
    { kind: "box", center_mm: [0, 0, 5000], half_mm: [10000, 8000, 5000], top_scale: 0.9 });
}

test("an unedited top_scale box writes top_scale and no insets", function () {
  var out = M.structureRecordToManifest(scaledBox());
  assertEqual(out.top_scale, 0.9);
  assert(!has(out, "top_inset_mm"), "top_inset_mm written");
});

test("a top_scale box with replaced insets writes the insets", function () {
  var r = scaledBox();
  r.top_inset_mm = [100, 200, 300, 400];
  var out = M.structureRecordToManifest(r);
  assertEqual(out.top_inset_mm, [100, 200, 300, 400]);
  assert(!has(out, "top_scale"), "top_scale written");
});

test("a top_scale box with a changed half extent writes its insets", function () {
  var r = scaledBox();
  var insets = r.top_inset_mm.slice();
  r.half_mm[0] = 12000;
  var out = M.structureRecordToManifest(r);
  assertEqual(out.top_inset_mm, insets);
  assert(!has(out, "top_scale"), "top_scale written");
});

test("a box without top_scale and zero insets writes neither", function () {
  var out = M.structureRecordToManifest(
    M.structureRecordFromManifest({ kind: "box", center_mm: [0, 0, 5000], half_mm: [10000, 8000, 5000] }));
  assert(!has(out, "top_scale"), "top_scale written");
  assert(!has(out, "top_inset_mm"), "top_inset_mm written");
});

// fromBundle failures.

test("fromBundle rejects a missing heightmap and names it", async function () {
  var m = manifest();
  m.layers[0].heightmap = "nowhere_layer0.png";
  var error = await rejection(M.fromBundle(bundleOf(m, false)));
  assert(error instanceof Error, "did not reject with an Error");
  assert(String(error).indexOf("nowhere_layer0.png") !== -1, String(error));
});

test("fromBundle rejects a layer kind_mask", async function () {
  var m = manifest();
  m.layers[0].kind_mask = "t_mask.png";
  var error = await rejection(M.fromBundle(bundleOf(m)));
  assert(error instanceof Error, "did not reject with an Error");
  assert(String(error).indexOf("kind_mask: not supported") !== -1, String(error));
});

/** toBundle of `model` with encodeGray replaced by a recorder, which is restored afterwards.
 *  Returns {out, calls}. */
async function bundleRecordingEncodes(model) {
  var real = Editor.png.encodeGray;
  var calls = [];
  Editor.png.encodeGray = async function (width, height, bitDepth, samples) {
    calls.push(samples);
    return new Uint8Array([1, 2, 3]);
  };
  try {
    return { out: await M.toBundle(model), calls: calls };
  } finally {
    Editor.png.encodeGray = real;
  }
}

test("toBundle writes an untouched layer as its source bytes without encoding", async function () {
  var entries = bundleOf(manifest());
  var result = await bundleRecordingEncodes(await M.fromBundle(entries));
  assertEqual(result.out["t_layer0.png"], entries["t_layer0.png"]);
  assertEqual(result.calls.length, 0);
});

test("toBundle encodes a layer with a new samples array", async function () {
  var model = await M.fromBundle(bundleOf(manifest()));
  var samples = new Uint16Array(model.layers[0].samples);
  model.layers[0] = Object.assign({}, model.layers[0], { samples: samples });
  var result = await bundleRecordingEncodes(model);
  assertEqual(result.out["t_layer0.png"], new Uint8Array([1, 2, 3]));
  assertEqual(result.calls.length, 1);
  assert(result.calls[0] === samples, "another array was encoded");
});

test("toBundle writes a layer's image over another file of its name", async function () {
  var entries = bundleOf(manifest());
  var model = await M.fromBundle(entries);
  model.otherFiles["t_layer0.png"] = new Uint8Array([9]);
  var result = await bundleRecordingEncodes(model);
  assertEqual(result.out["t_layer0.png"], entries["t_layer0.png"]);
});

test("toBundle keeps the skybox image and files named like Object members", async function () {
  var entries = Object.create(null);
  var source = bundleOf(manifest({ skybox: { equirect: "skybox/x.png" } }));
  Object.keys(source).forEach(function (name) { entries[name] = source[name]; });
  var names = ["skybox/x.png", "constructor", "__proto__"];
  names.forEach(function (name, i) { entries[name] = new Uint8Array([i, 7]); });
  var out = (await bundleRecordingEncodes(await M.fromBundle(entries))).out;
  names.forEach(function (name, i) {
    assert(Object.keys(out).indexOf(name) !== -1, name + " is missing");
    assertEqual(out[name], new Uint8Array([i, 7]), name);
  });
});

test("a minimal manifest opens and validates clean", async function () {
  assertEqual(M.validate(await M.fromBundle(bundleOf(manifest()))), []);
});
