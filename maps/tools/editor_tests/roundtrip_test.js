/* Every shipped map source survives the editor's open (fromBundle) and save (toManifest), apart
 * from keys left at their grammar default. The args are the files of //maps:map_source_files.
 * The PNG decoder is replaced by an IHDR reader: only the dimensions are needed. */
Editor.png.decodeGray = async function (bytes) {
  var view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  var width = view.getUint32(16);
  var height = view.getUint32(20);
  return { width: width, height: height, bitDepth: bytes[24], samples: new Uint16Array(width * height) };
};

var DROPPED_AT_DEFAULT = {
  "mirror": "none",
  "rotate_quarter_turns": 0,
  "play_bounds.shape": "rectangle",
  "structures[].ground_relative": false,
  "structures[].yaw_deg": 0,
  "structures[].concave": true,
  "structures[].slope": 0,
  "structures[].thickness_mm": 300,
  "structures[].carve_bottom_mm": 0,
  "structures[].sweep_start_deg": 0,
  "structures[].tilt_toward_deg": 0,
  "features[].blocks[].ground_relative": false,
  "features[].blocks[].yaw_deg": 0,
  "features[].blocks[].concave": true,
  "features[].blocks[].slope": 0,
  "features[].blocks[].thickness_mm": 300,
  "features[].blocks[].carve_bottom_mm": 0,
  "features[].blocks[].sweep_start_deg": 0,
  "features[].blocks[].tilt_toward_deg": 0,
  "objectives[].ground_relative": false,
  "zones[].owner": 0,
};

function isAllowedDrop(entry, source) {
  if (entry.kind !== "dropped") return false;
  var path = entry.path.replace(/^\./, "").replace(/\.\d+/g, "[]");
  if (path.indexOf(".") === -1 && path.indexOf("[") === -1 &&
      Array.isArray(entry.a) && entry.a.length === 0) {
    return true;
  }
  if (path === "play_bounds.color") {
    return jsonDiff(entry.a, Editor.model.DEFAULT_BOUNDS_COLOR).length === 0;
  }
  return Object.prototype.hasOwnProperty.call(DROPPED_AT_DEFAULT, path) &&
    entry.a === DROPPED_AT_DEFAULT[path];
}

var manifestPaths = scriptArgs.slice(1).filter(function (arg) {
  return /(^|\/)[^/]+_source\/[^/]+\.json$/.test(arg) && arg.split("/").pop() !== "editor.json";
});

test("manifests found", function () {
  assert(manifestPaths.length > 0, "no manifest among the arguments");
});

manifestPaths.forEach(function (path) {
  test(path, async function () {
    var dir = path.slice(0, path.lastIndexOf("/") + 1);
    var source = JSON.parse(readText(path));
    var entries = {};
    entries[path.split("/").pop()] = readBytes(path);
    (source.layers || []).forEach(function (layer) {
      entries[layer.heightmap] = readBytes(dir + layer.heightmap);
    });
    var out = Editor.model.toManifest(await Editor.model.fromBundle(entries));
    var bad = jsonDiff(source, out).filter(function (entry) { return !isAllowedDrop(entry, source); });
    if (bad.length) {
      throw new Error(path + ": " + bad.length + " differences, first: " + JSON.stringify(bad.slice(0, 10)));
    }
  });
});
