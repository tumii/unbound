# PLAN-pa5b-editor-logic: the map editor's logic under QuickJS, and three save fixes

Status: ready
Pair: low
Backlog source: `docs/backlog/FIX-verify-map-editor-js.md` (absorbs ISSUE 26-09-13-12); `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-5 ("PA-5b, the editor's logic tests on the same engine").
Developer, this session:
- QuickJS stays a standalone tool that tests call (here the stock `qjs` interpreter); no C++ unit test links it.
- PA-5b fixes the three save defects the round trip found: `z_step_mm` rounding, the dropped fade pair, and `top_scale` rewritten as `top_inset_mm`.
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The browser map editor's model and geometry code has never run outside a person's browser, and saving a map with it silently changes maps:
- a classic map's terrain is rescaled by 0.8 %;
- the height fade of `rabbit_hole` and both stalactite maps is lost;
- a box's `top_scale` is rewritten.

This plan runs the editor's pure scripts under the QuickJS interpreter in the test suite. It adds a round-trip test over every shipped map source and fixes the three defects. A save that loses or changes a key then fails `tools/run_tests.sh`.

## Scope

- In:
  - `tools/js_check/`: a `js_test` Bazel macro that runs a JS file under `@quickjs-ng//:qjs`, a prelude (browser globals) and a small test library;
  - `maps/tools/editor/model.js`:
    - `layerRecordToManifest` writes `z_zero_mm`/`z_step_mm` unrounded;
    - layer records keep `fade_color`/`fade_heights_mm`;
    - box records keep `top_scale` while their insets are untouched;
    - six record writers are exported;
    - the `toManifest` comment is corrected;
  - `//maps/tools:editor_roundtrip_test`: every shipped manifest survives `fromBundle` → `toManifest`;
  - rewriting ISSUE 26-09-13-12 to what is left.
- Out:
  - DOM, canvas and `editor.js` behaviour (the inspector, kind select, span fields, handles): that is PA-5c, the headless browser;
  - PNG and zip coding: QuickJS has no Compression Streams, so the PNG decoder is stubbed in the round-trip test;
  - `brushes.js` tests;
  - the C++ `step()` push-out test (it stays in the issue);
  - normalising the shipped sources (they keep their explicit default values);
  - Windows: every new target is linux-only.

## Current state

- **QuickJS:**
  - `MODULE.bazel:48-50` has `bazel_dep(name = "quickjs-ng", version = "0.15.1.bcr.1")`.
  - `//tools/js_check` (PA-5a) compiles scripts without running them: `js_check.cpp`, `js_check_test.bzl`, and the generic runner `run_js_check.sh` (`exec "$@"`, exported public).
  - `//maps/tools:editor_scripts_test` checks the editor's syntax (`maps/tools/BUILD.bazel:324`).
  - `docs/status/maps.md:19`: "No script is run; DOM and editor-logic tests are not in the suite."
- **The `qjs` interpreter** (BCR overlay target `@quickjs-ng//:qjs`; quickjs-ng v0.15.1 `qjs.c`, `quickjs-libc.c`, read for this plan):
  - `qjs [options] file [args]`. `-I file` evaluates an include as a classic global script (`eval_file(ctx, f, 0)`, at most 32 includes). `-C` loads the main file as a classic script. `--std` makes `std`, `os` and `bjson` global. The args after the main file are `scriptArgs[1..]`.
  - `std.loadFile(path)` returns the text, and `std.loadFile(path, {binary: true})` a `Uint8Array`; both return null on failure.
  - After the main file, `js_std_loop` runs pending jobs. An unhandled promise rejection prints `Possibly unhandled promise rejection: ...` and calls `exit(1)`.
  - No `TextDecoder`, `TextEncoder`, `CompressionStream` or `DecompressionStream`.
- **Editor scripts** (`maps/tools/editor/`):
  - They are classic scripts in IIFEs that attach `window.Editor.<module>`, in `index.html` order: png, zip, server, model, brushes, geometry, views, editor.
  - `model.js` is pure apart from `fromBundle`/`toBundle`, which call `Editor.png.decodeGray`/`encodeGray` (Compression Streams) and `TextDecoder`/`TextEncoder`.
  - `geometry.js` and `brushes.js` are pure.
- **Save defects in `model.js`:**
  - `layerRecordToManifest` (line 447) writes `Math.round(layer.zZeroMm)` and `Math.round(layer.zStepMm)`. The C++ reads both as doubles (`map_compile_lib.cpp:3092-3093`) and writes them unrounded (`millimetresJson`, line 4072).
  - `fromBundle` (line 484) builds layer records without `fade_color`/`fade_heights_mm`. The C++ takes the pair together (`map_compile_lib.cpp:171-179`), and `docs/status/maps.md:16` notes "the map editor drops both keys on save".
  - `topInsetFromManifest` (line 218) converts `top_scale` s to insets (1 − s) · half. `structureRecordToManifest` then writes `top_inset_mm`, never `top_scale`.
  - `toManifest`'s comment claims "keys and default-omission exactly as serializeManifest". Probe pa5b-js-2 shows that claim is false.
- **Not exported:** `structureRecordToManifest`, `regionRecordToManifest`, `zoneRecordToManifest`, `captureZoneRecordToManifest`, `objectiveRecordToManifest` and `layerRecordToManifest`. `Editor.model` exports their `FromManifest` inverses and `featureRecordToManifest` (`model.js:899-930`).
- **Layer records are copied by `Object.assign`** in `editor.js` (`updateLayerField`, line 1530), so new fields on a layer record survive edits. New layers (`editor.js:1546`, `1896`) carry no fade.
- **Map data:** `//maps:map_source_files` is `glob(["*_source/**"])`, visible to `//maps/tools:__pkg__` (`maps/BUILD.bazel:295`).
- **ISSUE 26-09-13-12** (`docs/issues/low-26-09-13-12-map-editor-js-unverified.md`): items (a) `ground_relative` round trip, (b) zone kind and span fields, (c) frustum/sphere inspector and the `step()` push-out relation, (d) feature and capsule editing. The code link is at `editor.js:9`.

## Design

### Probes

**`probes/pa5b-js-1/`, BASE bb3d15a.** `qjs` runs the editor:
- `bazel build @quickjs-ng//:qjs` built with no source fix (11 s with QuickJS already fetched). `qjs --version` prints `0.15.1`.
- Sanity lines passed:
  - the 8 editor files load as `-I` includes behind a prelude (`window = globalThis`, a UTF-8 `TextDecoder`/`TextEncoder`), and `Object.keys(Editor)` is `app,brushes,geometry,model,png,server,views,zip`;
  - `Editor.png.crc32("123456789")` is `cbf43926`;
  - `DEFAULT_STRUCTURE_FILL_COLOR` is `[0.8,0.8,0.8,1]`.
- Exit codes under `qjs --std -I prelude -C file`:

  | Case | Exit | stderr |
  |---|---|---|
  | top-level throw | 1 | the error with `(file:line:col)` |
  | unhandled rejection, including a throw in an async function | 1 | the rejection reason |
  | async success | 0 | none |
  | syntax error in an `-I` include | 1 | `SyntaxError: ...` with `at <file>:2:1` |

- `fromBundle` → `toManifest` over all shipped manifests, PNG decode stubbed from the IHDR: 4.6 s for 40 maps.

**`probes/pa5b-js-2/`, BASE 5fd2580.** The oracle:
- The C++ canonical form `serializeManifest(parseManifest(m))` is no usable reference. On 43 manifests it rewrites the sources itself:
  - float32-rounded colours (`0.07999999821186066`);
  - degree noise (`-29.999999999999996`);
  - features in another shape.
- Sanity: the per-map src-vs-editor diff counts reproduced round 1 (e.g. `arx_novena_ta` 1529, `ubd_rabbit_hole` 83, `ubd_cave` 0).
- The complete src-vs-editor histogram has 30 signatures. Every one is either a key dropped while equal to its grammar default (table below; each default checked against `map_compile_lib.cpp`'s `optBool`/`optNumber`/`optString` calls: lines 202, 535, 863-874, 932-936, 987, 3078; `concave` true and `thickness_mm` 300 at 933-934), or one of three defects:
  - `layers[].z_step_mm` 31.25 → 31 (24 maps: every classic port);
  - `layers[].fade_color` and `fade_heights_mm` dropped (`ubd_rabbit_hole`, `ubd_stalactite`, `ubd_stalactite_s`);
  - `structures[].top_scale` dropped and `top_inset_mm` added (`ubd_skatepark`, 2 boxes, value `999.9999999999998`; `ubdev_tilt_park`, 1 box).

So the round-trip relation is "source = editor output, except keys dropped at their default". With the three fixes it holds on every shipped map. That follows from the complete histogram; it was not run against the fixed code.

### Files

1. `tools/js_check/js_test_prelude.js` (new): the browser globals, per the API sketch.
2. `tools/js_check/js_test_lib.js` (new): `test`, the asserts, `jsonDiff`, `readText`, `readBytes` and the runner, per the API sketch.
3. `tools/js_check/js_test.bzl` (new): the `js_test` macro below.
4. `tools/js_check/BUILD.bazel`: extend `exports_files` with `js_test_prelude.js` and `js_test_lib.js` (public).
5. `maps/tools/editor/model.js`:
   - **z values.** `layerRecordToManifest` writes `out.z_zero_mm = layer.zZeroMm` and `out.z_step_mm = layer.zStepMm`, with no rounding. `cell_size_mm` stays rounded, as in the C++.
   - **Fade pair.** `fromBundle`'s layer record gains `fadeColor` (`lj.fade_color ? lj.fade_color.slice() : null`) and `fadeHeightsMm` (the same for `fade_heights_mm`). `layerRecordToManifest` writes `fade_color` when `fadeColor` is non-null and `fade_heights_mm` when `fadeHeightsMm` is non-null, each copied.
   - **`top_scale`.** `structureRecordFromManifest`: a box whose manifest has `top_scale` also gets `record.top_scale = s.top_scale`. `top_inset_mm` is still converted as today.

     `structureRecordToManifest`: for a box with `top_scale` defined, let c = `[(1 − s)·half_mm[0], (1 − s)·half_mm[0], (1 − s)·half_mm[1], (1 − s)·half_mm[1]]` from its current `half_mm`, computed by the same expression as `topInsetFromManifest`. When `top_inset_mm` equals c element by element (`===`), write `"top_scale": s` and no `top_inset_mm`. Otherwise follow today's rule. So an inset edit or a `half_mm` resize writes the absolute insets.
   - **Exports.** Add `structureRecordToManifest`, `regionRecordToManifest`, `zoneRecordToManifest`, `captureZoneRecordToManifest`, `objectiveRecordToManifest` and `layerRecordToManifest` to `window.Editor.model`.
   - **Comments.** Update the comments of `structureRecordFromManifest`, `structureRecordToManifest`, `layerRecordToManifest` and `toManifest` to the API sketch below.
6. `maps/tools/editor_tests/roundtrip_test.js` (new, the coder's smoke): the round trip below.
7. `maps/tools/BUILD.bazel`:
   - load `js_test`;
   - define `EDITOR_LOGIC = ["editor/png.js", "editor/zip.js", "editor/model.js", "editor/brushes.js", "editor/geometry.js"]`;
   - add
     ```python
     # Every shipped map source survives the editor's open and save, apart from keys left at their default.
     js_test(
         name = "editor_roundtrip_test",
         main = "editor_tests/roundtrip_test.js",
         includes = EDITOR_LOGIC,
         data = ["//maps:map_source_files"],
         args = ["$(rootpaths //maps:map_source_files)"],
     )
     ```
8. `docs/issues/low-26-09-13-12-map-editor-js-unverified.md`: rewrite it to what is left (see "Issue").

`run_js_check.sh` serves as the runner script unchanged (it is `exec "$@"`).

### Public API sketch

**`js_test` macro:**

```python
# tools/js_check/js_test.bzl
def js_test(name, main, includes = [], data = [], args = [], **kwargs):
    """A test that runs `main` under QuickJS's qjs interpreter and passes when it exits 0.

    qjs gets `--std` (globals `std`, `os`), then as classic scripts in this order:
    //tools/js_check:js_test_prelude.js, each of `includes`, //tools/js_check:js_test_lib.js,
    then `main` (`-C`). `args` follow `main` and reach the script as `scriptArgs[1..]` (after
    Bourne tokenization, so `$(rootpaths ...)` gives one argument per file). The working
    directory is the runfiles root, so `$(rootpath)` paths open as they are.

    Args:
      name: the test target's name.
      main: the test file (label or package-relative path).
      includes: scripts evaluated before the test library, in order; at most 30 (qjs takes 32
        includes); more fails the build.
      data: extra runfiles (files the test reads).
      args: extra arguments after `main`.
      **kwargs: passed on to sh_test (size defaults to "small").
    """
```

It expands to an `sh_test` with:
- `srcs = ["//tools/js_check:run_js_check.sh"]`;
- `data = [main, prelude, lib, "@quickjs-ng//:qjs"] + includes + data`;
- `args = ["$(rootpath @quickjs-ng//:qjs)", "--std", "-I", <prelude>] + ["-I", <each include>] + ["-I", <lib>, "-C", <main>] + args`;
- `target_compatible_with = ["@platforms//os:linux"]`.

**Prelude** (`tools/js_check/js_test_prelude.js`), documented in its file comment:

```js
/* The browser globals the editor's classic scripts expect, for QuickJS:
 *  - `window` is `globalThis`;
 *  - `TextEncoder().encode(string)` gives the UTF-8 bytes as a Uint8Array;
 *  - `TextDecoder().decode(bytes)` decodes UTF-8 from a Uint8Array or ArrayBuffer (an empty or
 *    missing argument gives "").
 * Defines each only where the engine lacks it. No `document`, `location`, `fetch` or
 * Compression Streams: code that needs them is not testable here. */
```

**Test library** (`tools/js_check/js_test_lib.js`). Each function carries this Doxygen in the file:

```js
/** \brief Registers test `name`. `fn` takes no argument and may return a promise. Tests run
 *   one at a time in registration order, each awaited, after the main file has been evaluated.
 *   A test fails when `fn` throws or its promise rejects. */
function test(name, fn) {}

/** \brief Throws Error(message, or "assertion failed") when `condition` is falsy. */
function assert(condition, message) {}

/** \brief Throws unless `actual` and `expected` are structurally equal: primitives by ===
 *   (NaN equals NaN), arrays and typed arrays by length and element, plain objects by the same
 *   own enumerable key set (order ignored) and equal values. The error names `message`, the
 *   first differing path (jsonDiff's format) and both values as JSON. */
function assertEqual(actual, expected, message) {}

/** \brief Throws unless |actual - expected| <= tolerance (numbers). */
function assertNear(actual, expected, tolerance, message) {}

/** \brief Throws unless `fn()` throws; when `pattern` (a RegExp) is given, String(error) must
 *   match it too. Returns the caught error. */
function assertThrows(fn, pattern) {}

/** \brief The differences between two JSON-like values, in key order (sorted):
 *   {path, kind, a, b}. `path` is "" for the root, then ".key" per object key and ".N" per
 *   array index (e.g. ".structures.3.yaw_deg"). `kind` is "dropped" (key in `a` only),
 *   "added" (key in `b` only) or "changed" (types differ, array lengths differ, or primitives
 *   are !==). Arrays of different lengths give one "changed" at the array's path; equal
 *   lengths recurse per index. Empty when equal. */
function jsonDiff(a, b) {}

/** \brief The text of file `path` (std.loadFile); throws Error naming `path` when it cannot be read. */
function readText(path) {}

/** \brief The bytes of file `path` as a Uint8Array; throws Error naming `path` when it cannot be read. */
function readBytes(path) {}
```

**Runner contract** (the lib's file comment states it):
- The lib queues one job when it loads. After the main file, that job runs every registered test.
- **Per test:** prints `ok <name>`, or `FAIL <name>: <String(error)>` followed by the error's stack.
- **Last line:** `js_test: <n> tests, <f> failed`.
- **Exit:** 0 when n > 0 and f is 0, else `std.exit(1)`. So zero registered tests fail, and so does a main file that throws while it is evaluated (qjs exit 1, before the runner).

**`model.js` contract changes** (the comments the coder writes):

```js
/** \brief The manifest JSON object for the model. Each record writes its keys and omits
 *   those equal to the grammar's default (parseManifest's defaults); numbers are written as the
 *   model holds them. Opening a manifest with fromBundle and writing it with toManifest gives
 *   back every key and value of the source except keys whose source value is the default
 *   (e.g. "mirror": "none", "yaw_deg": 0, "ground_relative": false, an empty "objectives").
 *   Pure. */
function toManifest(model) {}

/** \brief A layer's manifest entry: "heightmap", "z_zero_mm" and "z_step_mm" as held (not
 *   rounded), "bounded" only when true, each colour only when set and not its default,
 *   "fade_color" and "fade_heights_mm" each only when set (copied). Pure. */
function layerRecordToManifest(layer) {}

// structureRecordFromManifest, added to its \brief: "A box whose manifest has "top_scale"
//   also keeps it as `top_scale`."
// structureRecordToManifest, added to its \brief: "A box with `top_scale` whose top_inset_mm
//   still equals (1 - top_scale) * half_mm per side (topInsetFromManifest's rule, with the
//   current half_mm) writes "top_scale" and no "top_inset_mm"; otherwise the insets rule."
```

Layer records gain `fadeColor` and `fadeHeightsMm` (`[r, g, b, a]` and `[start, full]`, or null).

**`Editor.model` exports added:** `structureRecordToManifest`, `regionRecordToManifest`, `zoneRecordToManifest`, `captureZoneRecordToManifest`, `objectiveRecordToManifest` and `layerRecordToManifest`. Each is the documented inverse of its `FromManifest`.

### Round-trip smoke (`maps/tools/editor_tests/roundtrip_test.js`)

**Inputs:**
- Its args are every file of `//maps:map_source_files`.
- A manifest is an arg matching `/(^|\/)[^/]+_source\/[^/]+\.json$/` whose base name is not `editor.json`.
- At the top of the file, `Editor.png.decodeGray` is replaced by an IHDR reader: `{width: u32 at byte 16, height: u32 at 20, bitDepth: byte 24, samples: new Uint16Array(width * height)}`, async.

**Per manifest:**
- `entries` = the manifest's own bytes under its base name, plus each `layers[].heightmap` read from the manifest's directory.
- `out = Editor.model.toManifest(await Editor.model.fromBundle(entries))`.
- Every entry of `jsonDiff(source, out)` must be an allowed drop. Anything else fails the test with the map's path and the diff.

**Allowed drops:** `kind` "dropped", with the path (indices written `[]`) and source value in this table.

| Path | Source value |
|---|---|
| `.mirror` | `"none"` |
| `.rotate_quarter_turns` | `0` |
| any top-level key | `[]` (an empty array) |
| `.play_bounds.shape` | `"rectangle"` |
| `.play_bounds.color` | `Editor.model.DEFAULT_BOUNDS_COLOR` |
| `.structures[].X` and `.features[].blocks[].X` | X = `ground_relative` false; `yaw_deg` 0; `concave` true; `slope` 0; `thickness_mm` 300; `carve_bottom_mm` 0; `sweep_start_deg` 0; `tilt_toward_deg` 0 |
| `.objectives[].ground_relative` | `false` |
| `.zones[].owner` | `0` |

**One test case** per manifest, named by its path, plus one case asserting that at least one manifest was found.

### Issue

Rewrite `docs/issues/low-26-09-13-12-map-editor-js-unverified.md`. Keep the title, `Area` and `Where`.
- Items:
  - "(a) The editor's DOM is unchecked: the zone kind select and z-span fields, the frustum/sphere inspector, and feature and capsule editing (P-MAP-91) have only been run by hand. Needs the headless-browser half of PA-5."
  - "(b) No pure test of the `step()` push-out overshoot relation."
- Decided line: "Decided (plan-sized): the editor's pure scripts (model, geometry) run under QuickJS in the suite (`//maps/tools:editor_roundtrip_test` and the editor logic tests); DOM checks wait for the headless browser."
- The `editor.js:9` link stays.

### Blast radius

- No C++ and no header changes.
- `maps/tools/editor/model.js` is data of 3 targets (`bazel query 'rdeps(//..., //maps/tools:editor/model.js)'`): itself, `map_editor_server_test` and `editor_scripts_test`.
- `//maps:map_source_files` has 2 rdeps today; the new test adds one.
- New targets:
  - the coder's `//maps/tools:editor_roundtrip_test`;
  - the tester's `//maps/tools:editor_model_test`, `//maps/tools:editor_geometry_test` and `//tools/js_check:js_test_lib_test`.
- Size: 8 coder files (4 new, 4 edited) in two packages (`tools/js_check`, `maps/tools`), plus the issue file. About 50 coder turns.

### Derived data

- No baked map, kernel hash, snapshot or game version changes. The shipped sources are untouched.
- A map saved by the editor after this plan keeps `z_step_mm`, the fade pair and `top_scale`. It still drops explicit default values, as today.
- `docs/status/maps.md` lines 16 and 19 change at merge. The orchestrator owns them: the fade note goes, and the suite runs editor logic.

## Acceptance criteria

- `tools/js_check/js_test.bzl`, `js_test_prelude.js` and `js_test_lib.js` exist with the documented contracts. `tools/js_check/BUILD.bazel` exports the two JS files.
- `model.js`:
  - `layerRecordToManifest` contains no `Math.round` on z values;
  - layer records carry `fadeColor`/`fadeHeightsMm`;
  - box records keep `top_scale` by the stated rule;
  - `Editor.model` exports the six writers;
  - the four comments match the API sketch.
- `bazel test //maps/tools:editor_roundtrip_test //maps/tools:editor_scripts_test //maps/tools:map_editor_server_test` passes.
- **The smoke catches each defect.** On a scratch copy, the reviewer restores `Math.round(layer.zStepMm)` in `layerRecordToManifest`. `editor_roundtrip_test` must fail, and its log must hold a `FAIL` line naming a classic map (e.g. `maps/t2_katabatic_source/t2_katabatic.json`) and `.layers.0.z_step_mm`. Reverting makes it pass.
- ISSUE 26-09-13-12 carries exactly the two items and the Decided line above.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

The tester writes JS test files under `maps/tools/editor_tests/` and fixtures under `tools/js_check/testdata/js_test/`, with `js_test` targets beside the coder's. Editor targets take `includes = EDITOR_LOGIC`.

### `js_test` and the library (`//tools/js_check:js_test_lib_test`, sh_test, linux-only)

An sh_test that runs qjs the way the macro does (`--std -I prelude -I lib -C <fixture>`) and checks exit code and stdout. It takes qjs, the prelude, the lib and the fixtures as data.

**Fixtures and expected results:**

| Fixture | Exit | Output |
|---|---|---|
| two passing tests, one of them async | 0 | `ok` lines for both, last line `js_test: 2 tests, 0 failed` |
| one failing `assertEqual` among three tests | 1 | its `FAIL <name>:` line; `js_test: 3 tests, 1 failed`; the other two still print `ok` |
| a test whose async promise rejects | 1 | `FAIL` |
| no `test()` call | 1 | last line `js_test: 0 tests, 0 failed` |
| a top-level throw in the main file | 1 | none required |

**Library functions,** asserted from inside a passing fixture:
- `assertEqual`:
  - equal objects with different key order pass;
  - `[1,2]` vs `[1,2,3]` throws;
  - `NaN` vs `NaN` passes;
  - `Uint16Array([1,2])` vs `Uint16Array([1,3])` throws.
- `assertNear`: passes at exactly the tolerance and throws just beyond it.
- `assertThrows`:
  - returns the error;
  - throws when `fn` does not throw;
  - throws when the pattern does not match.
- `jsonDiff`:
  - equal values give `[]`;
  - a dropped key, an added key and a changed nested value give one entry each, with paths like `.a.0.b` and the documented kinds;
  - arrays of different lengths give one "changed" at the array path.
- Prelude:
  - `window === globalThis`;
  - `TextDecoder().decode(TextEncoder().encode(s))` equals `s` for an ASCII string and for one with a 2-, 3- and 4-byte code point;
  - `TextDecoder().decode()` gives `""`.
- `readText` and `readBytes` of a missing path throw.

### `Editor.model` (`//maps/tools:editor_model_test`)

**Grid mapping:**
- `columnOfWorldX(worldXOfColumn(c, w, cell), w, cell) === c` for c = 0, w − 1 and a middle column; the same for rows.
- Row 0 has the largest world y (north).

**(a) `ground_relative`:**
- A structure, an objective and a capsule-form feature with `ground_relative: true` keep it through their FromManifest → ToManifest pair.
- With `false` or absent, the record holds `false` and the written object has no `ground_relative` key.

**(b) Zones:**
- `captureZoneRecordFromManifest` keeps `kind` ("capture", "course"). `owner` defaults to 0 and `z_span_mm` to null.
- A given `z_span_mm` is copied: mutating the source array afterwards does not change the record.
- `captureZoneRecordToManifest` omits `owner` 0 and a null span, and writes a set span.
- `validate` gives one finding containing "z span min must be below max" for a zone with span [a, a], and none for [a, a + 1].
- `validate` gives a finding for owner 5 and none for owner 4.
- The same omission rules hold for `zoneRecordToManifest` on spawn zones (`z_span_mm`).

**(c) Frustum and sphere records:**
- Records round-trip with their shape keys.
- Carve keys round-trip: `carve_terrain` true with non-zero `carve_bottom_mm`/`carve_inset_mm` kept; neither written without `carve_terrain`.
- `yaw_deg` 0 is omitted.

**(d) Features:**
- Capsule, cliff and blocks forms round-trip through `featureRecordFromManifest`/`featureRecordToManifest`.
- `seed` absent gives null and is not written; a set seed is written.
- `mirror` false is written and true is not.

**The three fixes:**
- `layerRecordToManifest` of a record from a manifest layer with `z_step_mm` 31.25 and `z_zero_mm` −1234.5 writes both unchanged.
- A layer with `fade_color` and `fade_heights_mm` keeps both (equal values). A layer without them writes neither.
- A box from `{top_scale: 0.9, half_mm: [10000, 8000, 5000]}`:
  - `structureRecordToManifest` of the unedited record gives `top_scale` 0.9 and no `top_inset_mm`;
  - after replacing `top_inset_mm` by a different array, it gives that `top_inset_mm` and no `top_scale`;
  - after changing `half_mm[0]` with the insets left, it gives `top_inset_mm` equal to the record's insets and no `top_scale`.
- A box without `top_scale` and zero insets writes neither key.

**`fromBundle` failures:**
- With the IHDR stub (as in the smoke), a bundle whose layer's heightmap is missing rejects with an Error naming that heightmap.
- A manifest layer with `kind_mask` rejects with "kind_mask: not supported".

### `Editor.geometry` (`//maps/tools:editor_geometry_test`)

Relations from the functions' comments:
- `structureAabb`:
  - frustum: x and y extent ± max(bottom, top radius) around the centre; z ± `half_height_mm`. The same for yaw 0 and yaw 37.
  - sphere: ± `radius_mm` on all axes.
  - box at yaw 0: ± `half_mm`. At yaw 90 the x and y extents swap.
  - `ground_relative` adds `terrainZAt(cx, cy)` to the z bounds; a sampler returning 5000 shifts minZ and maxZ by exactly 5000. Without the flag the sampler is not used.
- `capsuleAabb`:
  - tilt 0: z extent ± (halfLength + radius), x and y ± radius;
  - tilt 90 toward 0: x ± (halfLength + radius), z ± radius;
  - tilt 90 toward 90: the same on y. Float axes are compared with `assertNear` at 1e-6 mm.
- `capsulePlanEnds`:
  - tilt 0: both ends at the centre;
  - tilt 90 toward 0: ends at centre ∓ halfLength on x.
- `featureAabb`:
  - cliff: point extremes ± `half_width_mm`, z = `z_mm`;
  - blocks: the union of the blocks' `structureAabb`;
  - capsule with `ground_relative`: z shifted by the sampler.
- `featurePlanHit`:
  - cliff: a point at distance `half_width_mm + tolerance` from the polyline hits, and one 1 mm farther does not;
  - capsule: the same with `radius_mm`.
- `distanceToSegment`: perpendicular foot inside the segment; beyond an end (distance to that end); a degenerate segment (distance to `a`).

### Do not test

- QuickJS's message wording;
- the exact text of `FAIL` lines beyond the `FAIL <name>:` prefix;
- timing;
- default colour values;
- DOM or canvas code;
- anything in `editor.js`, `views.js` or `server.js`.

### Smoke

`//maps/tools:editor_roundtrip_test`, the coder's, on every shipped source.

## Playtest steps

None new. Superseded clauses (the orchestrator rewrites or deletes them at merge):
- **P-MAP-91 "Round trip" bullet:** features equal after a save without edit. Covered by the round trip on `ubdev_rock_garden`.
- **P-MAP-48 first bullet** (open `tutorial`, `rabbit_hole`, `skatepark`, save without edit, no git change).
  - Replaced by the smoke.
  - As written it cannot pass: a save drops explicit default values (`thickness_mm: 300`, `mirror: "none"`, ...) that those sources carry.
  - Delete the bullet.
- **P-MAP-50 first sentence** ("toggle nothing, Save; `git diff` shows no change"): the same; `ubdev_carve_slope` drops `"objectives": []`. The rest of P-MAP-50 (the carve checkbox and fields) stays.
- **P-MAP-74 "every other structure keeps its pitch and roll":** covered by the round trip on `ubdev_tilt_park`.

## Sequencing

1. `tools/js_check/js_test_prelude.js`, `js_test_lib.js`, `js_test.bzl` and the `exports_files` extension. Check: `bazel build //tools/js_check/...`.
2. The `model.js` changes (z values, fade pair, `top_scale`, exports, comments). Check: `bazel test //maps/tools:editor_scripts_test //maps/tools:map_editor_server_test`.
3. `maps/tools/editor_tests/roundtrip_test.js`, then the `EDITOR_LOGIC` list and the `editor_roundtrip_test` target in `maps/tools/BUILD.bazel`.
   - Check: `bazel test //maps/tools:editor_roundtrip_test --test_output=errors`; expected run time is under 10 s.
   - This first use of the macro also shows that `$(rootpath @quickjs-ng//:qjs)` resolves in the runfiles; that part was not probed.
4. The ISSUE 26-09-13-12 rewrite.

This plan edits `maps/tools/BUILD.bazel` and `tools/js_check/BUILD.bazel`. It may run beside any plan that touches neither, nor `maps/tools/editor/`.

## Out of scope / follow-ups

- **PA-5c:** the headless browser (Playwright) for the editor DOM, the configure page and the info page. It needs a browser download, so it runs in the developer's session. That closes the issue's item (a).
- **Brushes and PNG/zip:** tests for `brushes.js` (raise, smooth, resample, cropPad), and PNG/zip round trips once a Compression Streams stand-in exists. Not asked for here.
- **Explicit defaults:** the shipped sources keep explicit default values (the classic converters write them), so a save without edit still shows a git diff on most maps. Teaching the converters to omit defaults would make "save without edit = no diff" true. That is a backlog idea for the developer.
- **The C++ canonical form** writes float32 colours and degree noise (`-29.999999999999996`) and reshapes features (probe pa5b-js-2). It is not a clean canonical form; a follow-up for the world module if one is ever wanted.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`. Preconditions: none real; failure outcomes are documented (exit codes, throws).
- [x] Every number has a source: probes pa5b-js-1 and -2, `qjs.c`/`quickjs-libc.c` v0.15.1, and `model.js`/`map_compile_lib.cpp` lines read for this plan.
- [x] Current-state claims are cited from code read for this plan.
- [x] Probes with passed sanity lines: `probes/pa5b-js-1/` (BASE bb3d15a) and `probes/pa5b-js-2/` (BASE 5fd2580). Not probed: the fixed `model.js` (the relation follows from the complete 30-signature histogram) and `$(rootpath)` of the external `qjs` in an sh_test (standard Bazel; sequencing step 3 shows it).
- [x] Playtest: none new; the superseded clauses are named.
- [x] No new first-party C++ edge; no include cycle.
- [x] Blast radius filled in; fits the size limit.
- [x] No sim change.
- [x] Open questions empty.
