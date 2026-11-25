# PLAN-app-icon: Application window icon (capital U on the black shield)

Status: ready
Pair: art-ultra
Backlog source: none (developer request in the planning session: "add symbol for application (unbound U, only the capital, styled letter on the black shield as background, translucent outside the shields glow) for task bar etc.")
Concept sources: none in `guidance/` (no CSV row covers branding); the visual source of truth is the logo generator `tools/logo/make_logo.py` and its committed `docs/art/logo/unbound_mark.svg`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The client window gets the unbound icon in the taskbar, Alt+Tab and title bar on Windows and on KDE (Wayland and X11). Today these show SDL's or the desktop's generic icon. The icon is the logo's black shield with its glowing rim, carrying only the logo's spiked capital U, enlarged and drawn as a thick glowing outline. Outside the shield there is only the translucent glow halo; everything else is transparent.

## Scope

- In:
  - `tools/logo/make_logo.py` gains the icon construction (U scale, fitted placement, view box) and writes a fourth output, the generated data header `src/unbound/app/app_icon_shape.hpp` (polygons and constants). Its `--check` covers the new output.
  - New leaf library `//src/unbound/app:app_icon`: a pure rasteriser `renderAppIcon(size)`, `createAppIconSurface()` (a 64 px SDL surface with 128 and 256 px alternates) and `setAppWindowIcon(window)`.
  - `src/unbound/app/main.cpp` calls `setAppWindowIcon` right after `SDL_CreateWindow` succeeds.
  - New `cc_binary` `//src/unbound/app:app_icon_preview`, which writes preview PNGs for the art critic and the developer.
- Out (non-goals and follow-ups):
  - The Windows `.exe` icon resource (`.ico` via `llvm-rc`, so Explorer and pinned shortcuts show it). The developer decided against it for now: nobody here can build or verify the Windows toolchain step.
  - Linux `.desktop` file, the Wayland `app_id` (today SDL uses the executable name, `SDL_appid.c:33`) and `SDL_SetAppMetadata`. They belong with the Linux tarball in `docs/backlog/ship-v0-and-packaging.md`.
  - The window title (`"unbound poc"`, `main.cpp:753`) stays as it is.
  - The browser panel's favicon, which could reuse the same header later.
  - Any change to the logo, the mark, the word or the navigation icons: their three committed outputs stay byte-identical.

## Current state

- `tools/logo/make_logo.py` (stdlib-only Python) builds the logo from construction rules and writes `docs/art/logo/unbound_logo.svg`, `docs/art/logo/unbound_mark.svg` and `src/unbound/serve/logo_svg.hpp` (`outputs()`, line 733). `--check` returns 1 on a stale output.
  - `//tools/logo:make_logo_check_test` runs `--check`. `//tools/logo:make_logo_test` runs `make_logo_test.py`, which is written from the docstrings.
  - Both are `py_test`s with the generated files as `data` and `target_compatible_with = ["@platforms//os:linux"]` (`tools/logo/BUILD.bazel`).
  - `src/unbound/serve/BUILD.bazel:4-7` exports `logo_svg.hpp` to `//tools/logo:__pkg__`. The new header follows that pattern.
- Reused geometry, all in logo units with SVG y pointing down:
  - Shield: `shield_geometry()` / `shield_path()` / `shield_outline_points()`. Left 5, right 195, top_left 13.42, top_right 45.72, side_end 174, tip 290.19, cx 100 (committed mark SVG path `M 5 13.42 Q 100 56.17 195 45.72 L 195 174 C … 100 290.19 …`). The walk is tagged `"top"`, `"side"`, `"bottom"`, with samples ≤ 0.5 apart.
  - Capital U: `cap_u_outline()` is one closed outline in letter space (path `M -4 -56.18 L -4 -15 A 19 19 0 0 0 34 -15 L 34 -49.86 L 19.72 -35.55 L 26 -31.84 L 26 -15 A 11 11 0 0 1 4 -15 L 10.28 -26.09 L 4 -24.6 L 4 -54.82 Z`). Its bounding box is x −4..34, y −56.18..4. Its corner points come from `cap_u_spikes()`.
  - Glow colour `GLOW = "#8fd6a0"`; shield fill `#000000`. The logo's glow is `feGaussianBlur` merged as blur, blur, source (`glow_filter`, line 540). Its outline band lies inside the shape (`OUTLINE` = 1.7).
- Window: `src/unbound/app/main.cpp:753` creates the one client window with `SDL_CreateWindow("unbound poc", …, 0)`. No icon is set anywhere (`grep SDL_SetWindowIcon src` finds nothing). `offscreen_renderer.cpp:25` creates a hidden window for tools; it gets no icon.
- SDL 3.4.14 (`MODULE.bazel:96`), read in the fetched source:
  - `SDL_SetWindowIcon` (`src/video/SDL_video.c:2964`) converts the surface to ARGB8888 and passes it to the backend.
  - `SDL_ConvertSurface` carries alternate images over **by reference** (`src/video/SDL_surface.c:2147`), so alternates must own their pixels.
  - Windows (`SDL_windowswindow.c:842`) builds one HICON from the **base** image only and sets it as both `ICON_SMALL` and `ICON_BIG`.
  - Wayland (`SDL_waylandwindow.c:3043`) needs the `xdg_toplevel_icon_v1` protocol. Without it SDL returns false with "required xdg_toplevel_icon_v1 protocol not supported", which is the case on GNOME. With it, SDL sends every image whose size is an integer multiple of the base as buffer scale `floor(size/base)`.
  - The developer's desktop is KDE Wayland.
- Dependency rules: `scripts/dependency_rules.txt:11` `app -> *`. The app module already uses `//third_party/sdl3` and `//src/unbound/app:screenshot_writer` (`saveScreenshotTo(ScreenshotPixels const&, std::string const&)`, `ScreenshotPixels{data, width, height}` from `src/unbound/render/screenshot.hpp`, part of `//src/unbound/render:api`).
- No STATUS entry, issue or PLAYTEST step covers an app icon (`grep -i icon docs/STATUS.md docs/status docs/issues` finds only HUD and nav icons).

## Design

### Icon construction (make_logo.py, logo units)

New constants. Each is an engineering choice, sized so that at the 64 px base image (1 px = 312.77 / 64 = 4.89 units) every band is at least about 1.7 px wide:

| Constant | Value | Reason |
|---|---|---|
| `ICON_U_SCALE` | 3.3 | largest probed scale whose fitted clearances stay ≥ 2·`ICON_OUTLINE` (probe below) |
| `ICON_OUTLINE` | 9.0 | glow band width inside the shield edge and inside the U outline. 1.84 px at 64 px. The U's black core is `STROKE`·3.3 − 2·9 = 8.4 units (1.72 px) |
| `ICON_GLOW_SIGMA` | 6.0 | glow blur σ (1.23 px at 64 px) |
| `ICON_PAD` | 3·`ICON_GLOW_SIGMA` = 18 | margin around the shield in the view box |

Rules (written into the module docstring as an "Icon rule" paragraph, next to the Shield and Spike rules):

1. **U placement.** An icon point is `(cx + ICON_U_SCALE·(x − CAP_W/2), Y + ICON_U_SCALE·y)` for a letter-space point `(x, y)` of the U outline.
   - `CAP_W/2` = 15 is the centre of the outline's x extent [−STROKE/2, CAP_W + STROKE/2], so the U is centred on the shield axis.
   - `Y` is found by bisection (tolerance 0.05) so that **top_clear** equals **bottom_clear**:
     - top_clear: the minimum distance from the placed U samples to the shield outline's `"top"` samples;
     - bottom_clear: the same against the `"bottom"` samples.
   - **side_clear** = min(U min x − left, right − U max x).
2. **U outline samples.** `cap_u_outline_points()` walks the same corners as `cap_u_outline()` (it calls `cap_u_spikes()` and does not duplicate the numbers), with consecutive samples ≤ `SAMPLE_STEP` apart:
   - the outer bowl as `("arc", (CAP_W/2, −CAP_W/2), CAP_W/2 + STROKE/2, π, 0)`;
   - the inner bowl as `("arc", (CAP_W/2, −CAP_W/2), CAP_W/2 − STROKE/2, 0, π)`;
   - everything else as lines;
   - the walk closes back to its first point.
3. **View box.** A square with side `(tip − top_left) + 2·ICON_PAD` = 312.77, centred on the centre of the shield's bounding box (100, 151.805). The shield's width plus 2·`ICON_PAD` (226) fits inside it.
4. **Output.** `src/unbound/app/app_icon_shape.hpp` holds the view box, `ICON_OUTLINE`, `ICON_GLOW_SIGMA`, the glow RGB, the shield outline (from `shield_outline_points()`, tags dropped) and the placed U outline. Both polygons are closed walks in logo units, written with `f()` (two decimals). The format is in the API sketch.

Probe `app-icon-1` (`generated/probe/app-icon-1/`, BASE `5bcfd84`). The sanity lines passed: the shield numbers and the U bounding box reproduce the committed mark. With the U at 1.0-unit samples:

| k | Y | top_clear | bottom_clear | side_clear | U y range |
|---|---|---|---|---|---|
| **3.3** | 238.37 | 21.93 | 21.92 | 32.30 | 52.98..251.57 |
| 3.15 | 234.65 | 25.88 | 25.87 | 35.15 | |
| 3.0 | 230.92 | 29.84 | 29.82 | 38.00 | |

The black gap between the rim band and the U band is therefore ≈ 21.9 − 9 = 12.9 units (2.6 px at 64 px). Sampling the U at 0.5 instead of 1.0 changes the clearances by well under 0.5 units, so the margin of 3.9 units to the floor of 18 holds.

### Rasterisation (C++, `renderAppIcon`)

The algorithm is a signed-distance render with a separable Gaussian, which is cheap enough to run at startup. The exact rule is in the Doxygen below. In short:

- per pixel: shield coverage S and glow-source coverage A (rim band ∪ U band);
- B = A blurred with σ in pixels and the kernel truncated at `ceil(3σ_px)`;
- glow alpha `a_g = 1 − (1−A)(1−B)²`, which mirrors the logo's merge of blur over blur over source;
- the glow composited over the black shield, giving straight-alpha RGBA8.

Distances are computed only where they matter. The outline segments are bucketed in a uniform grid, so each pixel tests only the segments within `ICON_OUTLINE` + 2 px. Inside or outside is decided by even-odd crossings along each pixel row. The three sizes together must render in under 50 ms in an optimised build.

### SDL hand-over

- `createAppIconSurface()` builds three `SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32)` surfaces (sizes 64, 128, 256) and copies rows into `pixels` according to `pitch`. It calls `SDL_AddSurfaceAlternateImage(base, alt)` for 128 and 256, then `SDL_DestroySurface(alt)`; the base keeps a reference.
- `setAppWindowIcon` calls `SDL_SetWindowIcon` and lets the surface go.
- On Windows the 64 px base is the HICON (the OS scales it). On KDE Wayland the base is scale 1, 128 is scale 2 and 256 is scale 4.
- If SDL fails (GNOME, or the dummy video driver), the function prints one line and the game runs on.

### Modules, files, edges

- `tools/logo/make_logo.py` and `tools/logo/BUILD.bazel` (add `//src/unbound/app:app_icon_shape.hpp` to both tests' `data`).
- `src/unbound/app/`:
  - `app_icon_shape.hpp` (generated data, leaf);
  - `app_icon.hpp` / `app_icon.cpp` (algorithm);
  - `app_icon_preview.cpp`;
  - `BUILD.bazel`;
  - `main.cpp`.
- New edges, all inside `app` or to libraries `app` already uses:
  - `:app_icon` → `:app_icon_shape`, `//third_party/sdl3`;
  - `:app_icon_preview` → `:app_icon`, `:screenshot_writer`, `//src/unbound/render:api`;
  - `:main` → `:app_icon`.
  - None of these violates `scripts/dependency_rules.txt`.
- `app_icon_shape.hpp` is exported for `//tools/logo:__pkg__`: `exports_files(["app_icon_shape.hpp"], visibility = ["//tools/logo:__pkg__"])`, with the same comment as serve's.
- No threads, config keys, bindings, wire or map format. The KEYS.md impact is none.

### Public API sketch

Generated header (the exact text comes from `make_logo.py`; `<N>` and `<M>` are the sample counts):

```cpp
// Generated by tools/logo/make_logo.py -- do not edit by hand.
#pragma once

#include <array>
#include <cstdint>

namespace unbound::app {

/// \brief A point of the icon outlines, in logo units (x right, y down).
struct IconPoint {
    float x;
    float y;
};

/// \brief Left edge of the icon's square view box, in logo units.
inline constexpr float k_icon_view_x0 = ...;
/// \brief Top edge of the icon's square view box, in logo units.
inline constexpr float k_icon_view_y0 = ...;
/// \brief Side length of the icon's square view box, in logo units.
inline constexpr float k_icon_view_side = ...;
/// \brief Width of the glow band inside the shield edge and inside the U outline, in logo units.
inline constexpr float k_icon_outline = 9;
/// \brief Standard deviation of the glow blur, in logo units.
inline constexpr float k_icon_glow_sigma = 6;
/// \brief The glow colour (the logo's #8fd6a0) as R, G, B.
inline constexpr std::array<std::uint8_t, 3> k_icon_glow_rgb{0x8f, 0xd6, 0xa0};
/// \brief The shield outline as one closed walk (last point near the first), samples <= 0.5 apart.
inline constexpr std::array<IconPoint, <N>> k_icon_shield_outline{{{5, 13.42}, ...}};
/// \brief The capital U's outline, placed in the shield, as one closed walk, samples <= 0.5 apart.
inline constexpr std::array<IconPoint, <M>> k_icon_u_outline{{...}};

}  // namespace unbound::app
```

`src/unbound/app/app_icon.hpp`:

```cpp
#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace unbound::app {

/// \brief Smallest icon edge renderAppIcon accepts, in pixels.
inline constexpr int k_app_icon_min_size = 16;
/// \brief Largest icon edge renderAppIcon accepts, in pixels.
inline constexpr int k_app_icon_max_size = 1024;
/// \brief Edges of the images handed to SDL: the base first, then its alternates.
inline constexpr std::array<int, 3> k_app_icon_sizes{64, 128, 256};

/// \brief Renders the application icon: the black shield with its glowing rim and the glowing
///   outline of the capital U, on a transparent square.
/// \pre k_app_icon_min_size <= size <= k_app_icon_max_size; outside that range the result is
///   empty (no pixels), never undefined.
/// \detail Returns size * size * 4 bytes, RGBA8, rows top to bottom, straight (not
///   premultiplied) alpha. The square maps onto the view box of app_icon_shape.hpp: pixel
///   (i, j) samples the logo point (k_icon_view_x0 + (i + 0.5) p, k_icon_view_y0 + (j + 0.5) p),
///   p = k_icon_view_side / size. With sd the signed distance to an outline (negative inside,
///   even-odd) and cov(d) = clamp(0.5 - d / p, 0, 1):
///   shield coverage S = cov(sd_shield); band(sd) = cov(sd) - cov(sd + k_icon_outline);
///   glow source A = max(band(sd_shield), band(sd_u)); B = A blurred by a normalised separable
///   Gaussian of sigma k_icon_glow_sigma / p pixels, truncated at ceil(3 sigma) pixels (zero
///   outside the square); glow a_g = 1 - (1 - A)(1 - B)^2.
///   Output alpha = a_g + S (1 - a_g); output RGB = k_icon_glow_rgb * a_g / alpha, rounded
///   (0, 0, 0 where alpha is 0); alpha rounded to 0..255.
///   So every pixel's colour is the glow colour scaled by one factor in [0, 1] (black inside
///   the shield away from the glow); the four corner pixels are fully transparent; outside the
///   shield only the translucent glow halo has alpha. The result depends on `size` alone:
///   two calls with the same size return identical bytes.
[[nodiscard]] std::vector<std::uint8_t> renderAppIcon(int size);

/// \brief Destroys an SDL surface (SDL_DestroySurface); a null pointer is ignored.
struct SdlSurfaceDeleter {
    void operator()(SDL_Surface* surface) const;
};

/// \brief An owned SDL surface.
using AppIconSurface = std::unique_ptr<SDL_Surface, SdlSurfaceDeleter>;

/// \brief Builds the window icon: an SDL_PIXELFORMAT_RGBA32 surface of k_app_icon_sizes[0]
///   pixels with one alternate image for each further entry of k_app_icon_sizes, in order.
/// \detail Each image's pixels are renderAppIcon(its size), row by row (the surface pitch may
///   exceed size * 4). Every alternate owns its pixels, so the base may outlive the caller's
///   other handles. Needs no SDL_Init. Returns null only when SDL cannot allocate a surface.
[[nodiscard]] AppIconSurface createAppIconSurface();

/// \brief Sets the application icon on `window` (taskbar, Alt+Tab, title bar).
/// \detail Builds createAppIconSurface() and passes it to SDL_SetWindowIcon; the surface is
///   released before returning (SDL keeps its own copy). Returns true when SDL accepted it.
///   On failure (null window, a desktop without icon support such as Wayland without
///   xdg_toplevel_icon_v1, or a surface allocation failure) prints one line
///   `[icon] window icon not set: <SDL error>` to stdout and returns false; it never aborts.
bool setAppWindowIcon(SDL_Window* window);

}  // namespace unbound::app
```

New Python functions in `make_logo.py` (each with a `\brief` docstring; the tests are written from these docstrings):

- `cap_u_outline_points()`: the U outline's closed walk in letter space, consecutive samples ≤ `SAMPLE_STEP` apart (last to first included). Its bounding box equals that of `cap_u_outline()`'s corners and arcs: x [−STROKE/2, CAP_W + STROKE/2], y [−CAP_LEFT − SHIELD_SLOPE·STROKE/2, CAP_W/2 + STROKE/2].
- `icon_layout()`: a dict with `"scale"` (= `ICON_U_SCALE`), `"baseline_y"` (Y), `"top_clear"`, `"bottom_clear"`, `"side_clear"`. It follows Icon rule 1: `|top_clear − bottom_clear|` ≤ 0.2, and all three are ≥ 2·`ICON_OUTLINE`. It exits (`SystemExit`, like `cap_u_spikes`) when a clearance falls below 2·`ICON_OUTLINE` or when `STROKE·ICON_U_SCALE` ≤ 2·`ICON_OUTLINE`.
- `icon_u_points()`: `cap_u_outline_points()` placed by Icon rule 1.
- `icon_view_box()`: `(x0, y0, side)` by Icon rule 3.
- `icon_header()`: the text of `app_icon_shape.hpp`. `outputs()` gains `ROOT / "src/unbound/app/app_icon_shape.hpp": icon_header()`, and the module docstring's "Outputs" list gains the line.

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `src/unbound/app/main.cpp` | `//src/unbound/app:main` | 6 (`bazel query 'rdeps(//..., //src/unbound/app:main)'`) |
| `app_icon.hpp`, `app_icon_shape.hpp` | new `:app_icon` and `:app_icon_shape` | 0 today, then `:main`, the preview and the tester's test |
| `tools/logo/make_logo.py` | the two `//tools/logo` py_tests | 0 |
| `screenshot_writer` (used, not changed) | `//src/unbound/app:screenshot_writer` | 13 |

No shared header changes. The expected size is 7 changed or new source files plus 2 BUILD files, in 2 modules (tools/logo, app), and about 50–70 coder turns.

### Derived data

- `src/unbound/app/app_icon_shape.hpp` is generated: committed, and checked by `make_logo_check_test`.
- The three existing logo outputs must stay byte-identical; the coder runs `python3 tools/logo/make_logo.py` and `git diff` shows no change to them.
- No hold tables, maps, kernel hash, snapshot version or STATUS version block.
- Relation margins: top_clear and bottom_clear are 21.9 against the floor of 18; side_clear is 32.3 against 18; the U's black core is 8.4 against > 0.

## Acceptance criteria

- `bazel test //tools/logo:all` passes. `python3 tools/logo/make_logo.py --check` exits 0 with `src/unbound/app/app_icon_shape.hpp` among its outputs.
- `docs/art/logo/unbound_logo.svg`, `docs/art/logo/unbound_mark.svg` and `src/unbound/serve/logo_svg.hpp` are unchanged in the diff.
- `make_logo.py`'s module docstring has an "Icon rule" paragraph matching Icon rules 1–3, and the Outputs list names the new header.
- `icon_layout()`: top_clear and bottom_clear are each ≥ 18 and differ by ≤ 0.2; side_clear ≥ 18.
- `src/unbound/app/main.cpp` calls `unbound::app::setAppWindowIcon(window)` directly after the `window == nullptr` check, before `applyWindowMode`.
- `renderAppIcon` follows its Doxygen, for every size in [16, 1024]. The four corners are transparent at every size. At 64 and 256 there are opaque black pixels and opaque glow pixels. At 64, 128 and 256 there are translucent pure-glow pixels.
- `bazel run -c opt //src/unbound/app:app_icon_preview -- <dir>` writes these PNGs (via `saveScreenshotTo`) and prints each path:
  - `app_icon_16.png`, `app_icon_32.png`, `app_icon_64.png`, `app_icon_128.png`, `app_icon_256.png`;
  - `app_icon_32_on_dark.png` and `app_icon_256_on_dark.png`, composited over opaque #202020;
  - `app_icon_256_on_light.png`, composited over opaque #e8e8e8.
  - It exits non-zero with a usage line when no directory argument is given.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` are green.

## Test contract

**`renderAppIcon(int size)`** (C++, `app_icon_test.cc` in `src/unbound/app/`):
- Valid sizes 16, 17, 64, 255, 1024 return `size*size*4` bytes. Invalid sizes 15, 1025, 0 and −1 return an empty vector.
- Corners: pixels (0,0), (size−1,0), (0,size−1) and (size−1,size−1) have alpha 0, for each of 16, 64, 256.
- Colour relation: for every pixel with alpha > 0, at sizes 64 and 256, R ≤ G and B ≤ G, and each channel is within ±2 of `k_icon_glow_rgb[c] · G / k_icon_glow_rgb[1]`. That is, glow scaled by one factor.
- Existence, at sizes 64 and 256:
  - at least one pixel with alpha 255 and RGB (0,0,0) (shield interior);
  - at least one pixel with alpha 255 and RGB within ±1 of `k_icon_glow_rgb` (band core).
- At 64, 128 and 256: at least one pixel with 0 < alpha < 255 and RGB within ±1 of `k_icon_glow_rgb` (the halo outside the shield).
- Determinism: two calls with the same size return equal vectors.

**`createAppIconSurface()`**:
- Non-null; w = h = `k_app_icon_sizes[0]`; format `SDL_PIXELFORMAT_RGBA32`.
- `SDL_GetSurfaceImages` reports `k_app_icon_sizes.size()` images whose edges are `k_app_icon_sizes` in order.
- Each image's rows equal `renderAppIcon(edge)`, compared row by row via `pitch`.
- Works without `SDL_Init`.

**`setAppWindowIcon(SDL_Window*)`**: a null window returns false. Do not open a real window in tests.

**`make_logo.py`** (`make_logo_test.py`, from docstrings):
- `cap_u_outline_points()`: closed, step ≤ `SAMPLE_STEP` (last to first included), bounding box as documented.
- `icon_layout()`: the relations listed under "New Python functions" above.
- `icon_u_points()`: every point lies inside the shield polygon (`shield_outline_points()`), and its x extent is centred on `shield_geometry()["cx"]` within 0.01.
- `icon_view_box()`: square, contains every shield and U point with at least `ICON_PAD` − 0.01 to each edge, centred on the shield's bounding-box centre.
- `icon_header()`:
  - contains `k_icon_view_x0`, `k_icon_view_y0`, `k_icon_view_side`, `k_icon_outline`, `k_icon_glow_sigma`, `k_icon_glow_rgb`, `k_icon_shield_outline` and `k_icon_u_outline`;
  - the two array lengths it declares equal the number of points it lists.
- `outputs()` contains the new header path.

**Smoke:** a test calls `createAppIconSurface()` and checks the base image's corner pixel is transparent and some pixel is opaque black. That is the same path `main.cpp` takes, minus the window.

**Do not test:**
- the constants 3.3, 9, 6 or 18;
- the exact clearances or the exact `Y`;
- exact pixel values at a coordinate;
- sample counts;
- the 50 ms budget;
- the preview binary's PNG contents.

## Playtest steps

- **P-SHELL-08 (Linux, KDE Plasma Wayland):** `./play`, windowed and borderless. Correct:
  - The taskbar entry, Alt+Tab and the window's title bar show the black shield with a green glowing rim and a hollow glowing U (spike on the right leg's top, a smaller spike inside the left leg).
  - The area around the shield is transparent with a soft green halo.
  - At 2× display scale the icon is sharp, not blurry.
  
  Wrong:
  - a generic or Wayland icon (look for `[icon] window icon not set:` on stdout and report the message);
  - a black or white square behind the shield;
  - the U filled solid, or its outline vanished.
  
  Over-corrected: the halo so strong that the shield edge blurs into the taskbar colour.
- **P-WIN-16 (Windows 11, from the portable build):** run `main.exe`. Correct:
  - The taskbar button at 100 % and 150 % scaling and the Alt+Tab tile show the same icon.
  - At 100 % the U is still recognisable as a U.
  
  Wrong: SDL's default icon, a black box around the shield, or a smeared grey blob instead of a U. A blob means the 64 px base is downscaled too far, which makes the Windows `.ico` resource follow-up urgent.

## Sequencing

1. `make_logo.py`: the constants, `cap_u_outline_points`, `icon_layout`, `icon_u_points`, `icon_view_box`, `icon_header`, the new entry in `outputs()` and the docstring. Run `python3 tools/logo/make_logo.py` to write `src/unbound/app/app_icon_shape.hpp`. Add `exports_files` and an `app_icon_shape` `cc_library` (header-only, `hdrs = ["app_icon_shape.hpp"]`) to `src/unbound/app/BUILD.bazel`, and the header to both `//tools/logo` tests' `data`. The tree is green: nothing includes the header yet.
2. `app_icon.hpp` / `app_icon.cpp` and the `cc_library` `app_icon` (deps `:app_icon_shape`, `//third_party/sdl3`). Green on its own.
3. `app_icon_preview.cpp` and its `cc_binary` (deps `:app_icon`, `:screenshot_writer`, `//src/unbound/render:api`). Run it with `-c opt` into `screenshots/app_icon/` for the art critic. Also time the three sizes once (a temporary local timing is fine; do not commit it) to confirm the < 50 ms budget, and state the measurement in the commit message.
4. `main.cpp`: the call after window creation, and `:app_icon` in `:main`'s deps.

The plan can run alongside other plans: no other open plan touches `tools/logo` or these files. `main.cpp` is a single-line edit, so a merge conflict there is trivial.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] The geometric premise carries probe `app-icon-1` (BASE `5bcfd84`, sanity passed); derived data is listed.
- [x] Playtest IDs P-SHELL-08 and P-WIN-16 are free; no issue IDs; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants untouched (no sim code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
