/* The test library of the js_test macro, run under QuickJS's qjs with --std.
 *
 * Runner contract: this file queues one job when it loads. After the main file has been
 * evaluated, that job runs every registered test, one at a time in registration order, each
 * awaited. Per test it prints `ok <name>`, or `FAIL <name>: <String(error)>` followed by the
 * error's stack. The last line is `js_test: <n> tests, <f> failed`. The exit code is 0 when
 * n > 0 and f is 0, else 1 (std.exit). So zero registered tests fail, and so does a main file
 * that throws while it is evaluated (qjs exits 1 before the runner). */
var jsTestRegistry = [];

/** \brief Registers test `name`. `fn` takes no argument and may return a promise. Tests run
 *   one at a time in registration order, each awaited, after the main file has been evaluated.
 *   A test fails when `fn` throws or its promise rejects. */
function test(name, fn) {
  jsTestRegistry.push({ name: name, fn: fn });
}

/** \brief Throws Error(message, or "assertion failed") when `condition` is falsy. */
function assert(condition, message) {
  if (!condition) throw new Error(message || "assertion failed");
}

function jsTestIsObject(v) {
  return v !== null && typeof v === "object";
}

function jsTestSame(a, b) {
  if (jsTestIsObject(a) !== jsTestIsObject(b)) return false;
  if (!jsTestIsObject(a)) return a === b || (a !== a && b !== b);
  var aList = Array.isArray(a) || ArrayBuffer.isView(a);
  var bList = Array.isArray(b) || ArrayBuffer.isView(b);
  if (aList !== bList) return false;
  if (aList) {
    if (a.length !== b.length) return false;
    for (var i = 0; i < a.length; i += 1) {
      if (!jsTestSame(a[i], b[i])) return false;
    }
    return true;
  }
  var aKeys = Object.keys(a).sort();
  var bKeys = Object.keys(b).sort();
  if (aKeys.length !== bKeys.length) return false;
  for (var k = 0; k < aKeys.length; k += 1) {
    if (aKeys[k] !== bKeys[k]) return false;
    if (!jsTestSame(a[aKeys[k]], b[bKeys[k]])) return false;
  }
  return true;
}

function jsTestJson(v) {
  try {
    var text = JSON.stringify(ArrayBuffer.isView(v) ? Array.from(v) : v);
    return text === undefined ? String(v) : text;
  } catch (e) {
    return String(v);
  }
}

/** \brief Throws unless `actual` and `expected` are structurally equal: primitives by ===
 *   (NaN equals NaN), arrays and typed arrays by length and element, plain objects by the same
 *   own enumerable key set (order ignored) and equal values. The error names `message`, the
 *   first differing path (jsonDiff's format) and both values as JSON. */
function assertEqual(actual, expected, message) {
  if (jsTestSame(actual, expected)) return;
  var diff = jsonDiff(
    ArrayBuffer.isView(actual) ? Array.from(actual) : actual,
    ArrayBuffer.isView(expected) ? Array.from(expected) : expected);
  var path = diff.length ? diff[0].path : "";
  throw new Error(
    (message ? message + ": " : "") + "not equal at '" + path + "': " + jsTestJson(actual) +
    " vs " + jsTestJson(expected));
}

/** \brief Throws unless |actual - expected| <= tolerance (numbers). */
function assertNear(actual, expected, tolerance, message) {
  if (!(Math.abs(actual - expected) <= tolerance)) {
    throw new Error(
      (message ? message + ": " : "") + actual + " is not within " + tolerance + " of " +
      expected);
  }
}

/** \brief Throws unless `fn()` throws; when `pattern` (a RegExp) is given, String(error) must
 *   match it too. Returns the caught error. */
function assertThrows(fn, pattern) {
  var caught;
  var threw = false;
  try {
    fn();
  } catch (e) {
    threw = true;
    caught = e;
  }
  if (!threw) throw new Error("expected a throw");
  if (pattern && !pattern.test(String(caught))) {
    throw new Error("error '" + String(caught) + "' does not match " + pattern);
  }
  return caught;
}

function jsTestDiffInto(out, path, a, b) {
  var aObj = jsTestIsObject(a);
  var bObj = jsTestIsObject(b);
  if (!aObj || !bObj || Array.isArray(a) !== Array.isArray(b)) {
    if (a !== b) out.push({ path: path, kind: "changed", a: a, b: b });
    return;
  }
  if (Array.isArray(a)) {
    if (a.length !== b.length) {
      out.push({ path: path, kind: "changed", a: a, b: b });
      return;
    }
    for (var i = 0; i < a.length; i += 1) jsTestDiffInto(out, path + "." + i, a[i], b[i]);
    return;
  }
  var keys = Object.keys(a).concat(Object.keys(b).filter(function (k) {
    return !Object.prototype.hasOwnProperty.call(a, k);
  })).sort();
  keys.forEach(function (key) {
    var inA = Object.prototype.hasOwnProperty.call(a, key);
    var inB = Object.prototype.hasOwnProperty.call(b, key);
    if (inA && !inB) out.push({ path: path + "." + key, kind: "dropped", a: a[key], b: undefined });
    else if (!inA && inB) out.push({ path: path + "." + key, kind: "added", a: undefined, b: b[key] });
    else jsTestDiffInto(out, path + "." + key, a[key], b[key]);
  });
}

/** \brief The differences between two JSON-like values, in key order (sorted):
 *   {path, kind, a, b}. `path` is "" for the root, then ".key" per object key and ".N" per
 *   array index (e.g. ".structures.3.yaw_deg"). `kind` is "dropped" (key in `a` only),
 *   "added" (key in `b` only) or "changed" (types differ, array lengths differ, or primitives
 *   are !==). Arrays of different lengths give one "changed" at the array's path; equal
 *   lengths recurse per index. Empty when equal. */
function jsonDiff(a, b) {
  var out = [];
  jsTestDiffInto(out, "", a, b);
  return out;
}

/** \brief The text of file `path` (std.loadFile); throws Error naming `path` when it cannot be read. */
function readText(path) {
  var text = std.loadFile(path);
  if (text === null) throw new Error("cannot read file '" + path + "'");
  return text;
}

/** \brief The bytes of file `path` as a Uint8Array; throws Error naming `path` when it cannot be read. */
function readBytes(path) {
  var bytes = std.loadFile(path, { binary: true });
  if (bytes === null) throw new Error("cannot read file '" + path + "'");
  return bytes;
}

async function jsTestRun() {
  var failed = 0;
  for (var i = 0; i < jsTestRegistry.length; i += 1) {
    var entry = jsTestRegistry[i];
    try {
      await entry.fn();
      console.log("ok " + entry.name);
    } catch (e) {
      failed += 1;
      console.log("FAIL " + entry.name + ": " + String(e));
      if (e && e.stack) console.log(e.stack);
    }
  }
  console.log("js_test: " + jsTestRegistry.length + " tests, " + failed + " failed");
  std.exit(jsTestRegistry.length > 0 && failed === 0 ? 0 : 1);
}

Promise.resolve().then(jsTestRun);
