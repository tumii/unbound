# PLAN-png-screenshots: every screenshot the project writes is a PNG

Status: in-progress (coder live since 2026-09-05 from main `a470115`, alongside a small HUD/minimap/audio fix batch)
Backlog source: docs/backlog/add-png-screenshots.md
Concept sources: none (developer tooling; the design CSVs do not cover screenshots). Developer decision 2026-09-05, quoted from the draft: "Every screenshot the project writes becomes a PNG: the in-game PrintScreen path and the scene viewer's per-`--at` shots."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Agents (the art critic, the orchestrator) cannot look at BMP files, so today every scene_viewer batch is converted by hand with `magick`, and each file is 4 to 8 MB. After this plan `app/screenshot_writer` encodes PNG through a vendored `stb_image_write.h`, the game's PrintScreen writes `screenshots/screenshot_<ts>.png`, and the viewer writes `<out>/<ms>.png`. The viewer's "two runs of one script are byte-identical" property is kept.

## Scope

- In:
  - Vendor `stb_image_write.h` (same upstream commit as the existing `stb_image.h`, `f056911`) as `//third_party/stb:stb_image_write`, one implementation TU, visibility restricted to `//src/unbound/app`.
  - `app/screenshot_writer.{hpp,cpp}`: both functions write PNG; the SDL dependency of that target goes away (it becomes SDL-free like `render/screenshot.hpp`).
  - `saveScreenshot`'s fixed 80-byte path buffer (silently truncates a long `dir`) is replaced by a `std::string`; a truncated path was a latent bug, not a feature.
  - `tools/scene_viewer/scene_viewer.cpp` names its files `<ms>.png`; its smoke test and the writer's unit test follow.
  - Doc strings in code that say `.bmp` (`scene_viewer.cpp` window comment, `screenshot_writer.hpp`, `scene_viewer_smoke_test.cc` header) are updated in the same diff.
- Out (non-goals and follow-ups):
  - No JPEG, no compression flag, no `--format` switch. PNG only, stb's defaults.
  - No change to what is captured (`render/screenshot.hpp`, the backends' `takeScreenshot`).
  - `docs/STATUS.md` "Scene viewer", `docs/PLAYTEST.md` §X line 130 (`0.bmp`), `docs/ORCHESTRATION.md`'s `magick` interim note and `docs/ISSUES.md` "scene_viewer follow-ups (a)": the orchestrator updates them on landing (the draft says so); the coder does not touch docs outside the plan.
  - Removing `stb_image.h`'s "TOOL-SCOPED" note is not wanted: it still holds for the decoder. The new library gets its own note.

## Current state

- `src/unbound/app/screenshot_writer.hpp`: `std::string saveScreenshot(ScreenshotPixels const&, std::string const& dir)` (timestamped `screenshot_YYYYMMDD_HHMMSS.bmp`, second resolution, prints `[screenshot] <path>`) and `[[nodiscard]] bool saveScreenshotTo(ScreenshotPixels const&, std::string const& path)` (exact path, parent dirs created, false on failure, never throws). Both build an `SDL_Surface` over `pixels.data` (`SDL_PIXELFORMAT_RGBA32`, pitch `width * 4`) and call `SDL_SaveBMP`.
- `src/unbound/app/BUILD.bazel` target `screenshot_writer` deps: `//src/unbound/render:api`, `//third_party/sdl3`. Test `screenshot_writer_test` (five tests, `saveScreenshotTo` only; one of them relies on "an uncompressed BMP's size tracks its pixel count").
- `src/unbound/render/screenshot.hpp`: `ScreenshotPixels { std::vector<std::uint8_t> data; int width; int height; }`, RGBA byte order, alpha forced to 255 by the backend.
- Callers: `src/unbound/app/main.cpp:2806` `saveScreenshot(*shot, config.screenshot_dir)` (config key `screenshot_dir`, default `"screenshots"`); `tools/scene_viewer/scene_viewer.cpp` `render_tick` lambda: `script.out_dir + "/" + std::to_string(tick * k_tick_ms) + ".bmp"` then `saveScreenshotTo`.
- `tools/scene_viewer/scene_viewer_smoke_test.cc`: two tests spawn the binary, expect `<out>/0.bmp`, compare bytes of two runs; skip on exit 3 (no GPU).
- `third_party/stb/`: `BUILD.bazel` (`cc_library stb_image`, `copts = ["-Wno-unused-function"]`, `includes = ["."]`, visibility `//src/unbound/world:__pkg__`), `stb_image.h` (v2.30 from `https://raw.githubusercontent.com/nothings/stb/f056911/stb_image.h`), `stb_image_impl.cpp` (`STB_IMAGE_IMPLEMENTATION`, `STBI_ONLY_PNG`, `STBI_ONLY_JPEG`).
- Dependency check: `scripts/depgraph.py` collapses `//third_party/stb/...` to package `stb`; `scripts/dependency_rules.txt` has `app -> *`, so an `app -> stb` edge needs no rule line; the only stb-specific rule is "`world` reaches `stb`" which this plan does not create (nothing in `world` depends on `app`). `scripts/dependency-graph.sh --check` must stay green.
- ISSUES.md "scene_viewer follow-ups" (a) is exactly this item; STATUS.md "Scene viewer" and ORCHESTRATION.md carry the `magick` interim note.

## Design

- Files added: `third_party/stb/stb_image_write.h` (verbatim upstream, commit `f056911`, `https://raw.githubusercontent.com/nothings/stb/f056911/stb_image_write.h`; the URL is reachable from the sandbox, verified 2026-09-05), `third_party/stb/stb_image_write_impl.cpp`:
  ```cpp
  // Compiles the stb_image_write implementation exactly once (the single-header idiom).
  // Only the PNG writer is used (app/screenshot_writer.cpp); the header has no per-format
  // opt-out macros, so the other writers are compiled but never referenced. Consumers include
  // "stb_image_write.h" and link //third_party/stb:stb_image_write.
  #define STB_IMAGE_WRITE_IMPLEMENTATION
  #include "stb_image_write.h"
  ```
- `third_party/stb/BUILD.bazel` gains:
  ```python
  # stb_image_write (single-header, public domain), vendored from
  # https://raw.githubusercontent.com/nothings/stb/f056911/stb_image_write.h -- the same
  # upstream commit as stb_image.h above.
  #
  # Unlike :stb_image this DOES enter the game binary: app/screenshot_writer encodes the
  # PrintScreen and scene_viewer screenshots as PNG through it. The encoder is pure
  # (no clock, no RNG), which is what keeps scene_viewer's byte-identical-runs property.
  # Visibility is the app package only; nothing below app may reach it.
  cc_library(
      name = "stb_image_write",
      srcs = ["stb_image_write_impl.cpp"],
      hdrs = ["stb_image_write.h"],
      copts = ["-Wno-unused-function"],
      includes = ["."],
      visibility = ["//src/unbound/app:__pkg__"],
  )
  ```
  If clang-21 warns on the vendored header (e.g. `-Wimplicit-fallthrough`, `-Wsign-conversion`, `-Wunused-parameter`), silence the specific warning in `copts` of this target only, never by editing the header; the tidy hook (`tools/format_and_tidy.sh`) already skips `third_party/` the way it does for `stb_image.h` (confirm; if it does not, add `stb_image_write*` to the same exclusion).
- `app/screenshot_writer.cpp`: both functions call one internal helper
  `bool writePng(ScreenshotPixels const& pixels, std::string const& path)` that returns false when `pixels.width <= 0 || pixels.height <= 0` or `pixels.data.size() < width * height * 4`, else `stbi_write_png(path.c_str(), width, height, 4, data.data(), width * 4) != 0`. Stride is `width * 4` (tightly packed RGBA, matching what the backends fill). stb's global `stbi_write_png_compression_level` (default 8) and `stbi_write_force_png_filter` (default -1) are left untouched; the encoder is deterministic for a given input, so two writes of the same pixels are byte-identical.
- `saveScreenshot` builds the path with `std::string` + `std::snprintf` into a `char[32]` for the timestamp part only (`screenshot_%04d%02d%02d_%02d%02d%02d.png`), then `dir + "/" + name`. Same second-resolution overwrite semantics as today; still returns the path or empty.
- `app/BUILD.bazel` `screenshot_writer`: deps become `["//src/unbound/render:api", "//third_party/stb:stb_image_write"]` (drop `//third_party/sdl3`). Include of `<SDL3/SDL.h>` removed from the .cpp. `main` and `scene_viewer` keep their own SDL deps (unchanged).
- `tools/scene_viewer/scene_viewer.cpp`: `".bmp"` -> `".png"` in the path; the window-creation comment "(it renders to `.bmp` through ...)" -> `.png`.
- No config key, binding, wire or map format change. No thread involvement: both callers already run the writer on the render thread with an owned `ScreenshotPtr`.
- Numbers: none new. (`4` channels and `width * 4` stride follow `ScreenshotPixels`' documented RGBA layout.)

### Public API sketch

`src/unbound/app/screenshot_writer.hpp` (signatures unchanged, contracts restated):

```cpp
/// \brief Saves RGBA pixel data as a timestamped PNG inside `dir` (created if absent).
/// \detail The filename is `screenshot_<local-clock timestamp>.png`, second resolution, so two
///   calls within the same second overwrite each other. Returns the written path (`dir` + "/" +
///   name, `dir` used verbatim, any length), or empty when `pixels` is rejected (see
///   `saveScreenshotTo`'s size rules) or the encoder fails to open/write the file. Prints
///   `[screenshot] <path>` on success. Never throws.
std::string saveScreenshot(ScreenshotPixels const& pixels, std::string const& dir);

/// \brief Saves `pixels` as a PNG at the exact path `path` (its parent directory created if
///   absent), overwriting any file already there -- the caller names the file, so two calls with
///   the same pixels are byte-for-byte identical (no wall-clock name, deterministic encoder).
/// \detail Encodes through the vendored stb_image_write (`stbi_write_png`, 4 channels, stride
///   `width * 4`, stb's default compression). Returns false, writing nothing, when
///   `pixels.width <= 0 || pixels.height <= 0`, when `pixels.data.size() < width * height * 4`
///   (a short buffer is never read past its end), when the parent directory cannot be created
///   (e.g. a path component that is an existing plain file), or when the file cannot be opened
///   or written. Extra trailing bytes in `data` are ignored. Never throws. The written file
///   starts with the 8-byte PNG signature `89 50 4E 47 0D 0A 1A 0A`.
[[nodiscard]] bool saveScreenshotTo(ScreenshotPixels const& pixels, std::string const& path);
```

## Acceptance criteria

- `third_party/stb/stb_image_write.h` is byte-identical to upstream commit `f056911` (`curl -sL https://raw.githubusercontent.com/nothings/stb/f056911/stb_image_write.h | cmp - third_party/stb/stb_image_write.h` prints nothing).
- `//third_party/stb:stb_image_write` exists with visibility `//src/unbound/app:__pkg__` only; `:stb_image`'s visibility and note are unchanged.
- `bazel query 'somepath(//src/unbound/app:screenshot_writer, //third_party/sdl3)'` is empty.
- `bazel query 'somepath(//src/unbound/app:server_main, //third_party/stb:stb_image_write)'` is empty (the dedicated server does not link the encoder).
- `scripts/dependency-graph.sh --check` passes.
- `saveScreenshotTo` writes a file beginning with the PNG signature; two calls with equal pixels produce byte-identical files; the documented rejections return false and create no file.
- `saveScreenshot` returns `<dir>/screenshot_YYYYMMDD_HHMMSS.png`, for a `dir` longer than 80 characters too.
- The game's PrintScreen (`bind_screenshot`) writes a `.png` into `screenshot_dir`.
- `scene_viewer --out D --at 0` writes `D/0.png` and nothing named `*.bmp`; two runs are byte-identical (existing smoke test, renamed extension).
- No `.bmp` string remains under `src/`, `tools/` (`grep -rn '\.bmp' src tools` is empty).
- `bazel test //...` green; the pre-commit hook passes.

## Test contract

`app/screenshot_writer_test.cc` (rewrite the existing five tests; keep their `TEST_TMPDIR` helper):

`saveScreenshotTo(pixels, path)`
- Valid pixels, nested missing parent dirs: returns true, file exists, first 8 bytes are `89 50 4E 47 0D 0A 1A 0A`, size > 8.
- Same pixels to two paths: byte-identical files.
- Overwrite: write fill `0x11` then fill `0x22` to the same path; the file's bytes after the second call differ from those after the first (do not compare sizes; PNG size does not track pixel count).
- Boundaries: `1x1` succeeds; `width == 0`, `height == 0`, negative width -> false and no file at `path`.
- Short buffer: `width = 4, height = 4, data.size() = 4*4*4 - 1` -> false, no file. Buffer with 16 extra trailing bytes -> true.
- Bad path: parent component is an existing plain file -> false.
- Must not test: file size values, compression level, stb internals, the exact bytes beyond the signature.

`saveScreenshot(pixels, dir)`
- Valid pixels, fresh dir: returns a non-empty path that starts with `dir + "/screenshot_"`, ends with `.png`, has the shape `screenshot_########_######.png` (8 digits, underscore, 6 digits), and the file exists with the PNG signature.
- `dir` of 120 characters (nested under `TEST_TMPDIR`): the returned path still starts with that full `dir` (the old 80-byte truncation is gone).
- Rejected pixels (`ScreenshotPixels{}`): returns empty.
- Must not test: the timestamp's value, stdout output.

Smoke (`tools/scene_viewer/scene_viewer_smoke_test.cc`, existing two tests): expect `0.png` instead of `0.bmp`, additionally assert the PNG signature on `0.png`; keep the exit-3 skip. Header comment: drop "the coder's documented deviation from the plan's PNG".

## Playtest steps

1. `./play`, press PrintScreen once in play: the console prints `[screenshot] screenshots/screenshot_<date>_<time>.png`; the file opens in any image viewer and shows the frame. Wrong: a `.bmp` appears, or the file does not open.
2. Outside the sandbox: `bazel build //tools/scene_viewer && bazel-bin/tools/scene_viewer/scene_viewer --out /tmp/unbound_sv/png --at 0,500 --suit heavy --camera back`; `/tmp/unbound_sv/png/0.png` and `500.png` exist, each well under 1 MB at 1280x720, and open directly (no `magick` step). Run it twice into two directories; `cmp` reports no difference.

## Sequencing

1. Vendor: add `stb_image_write.h`, `stb_image_write_impl.cpp`, the `cc_library` in `third_party/stb/BUILD.bazel`. `bazel build //third_party/stb:stb_image_write` green (fix warnings via `copts` only).
2. `app/screenshot_writer.cpp` + BUILD deps swap; `screenshot_writer_test.cc` rewritten per the test contract. `bazel test //src/unbound/app:screenshot_writer_test`.
3. `scene_viewer.cpp` `.png` rename + comment; `scene_viewer_smoke_test.cc` updated. `bazel test //tools/scene_viewer/...` (skips without GPU, still must compile and pass the skip path).
4. `scripts/dependency-graph.sh --check`, `bazel test //...`, `grep -rn '\.bmp' src tools` empty.

Parallelism: disjoint from every other open plan except PLAN-scene-viewer-hud-menus, which edits `scene_viewer.cpp` and the smoke test too — that plan is sequenced after this one lands.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none real: every input class is handled and documented).
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`app -> stb` is covered by `app -> *`; `world` still does not reach `stb`).
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked by the planner: whether clang-21 emits warnings on the vendored header (step 1 says how to handle it); whether `tools/format_and_tidy.sh` already excludes `third_party/` (step 1 says what to do if not).
