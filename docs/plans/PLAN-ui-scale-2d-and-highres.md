# PLAN-ui-scale-2d-and-highres: the 2D backend's broken ImGui, its crosshair, and UI size at high resolutions

Status: in-progress
Pair: normal
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "tutorial 2d hud broken (same on linux)", "2d: crosshair is not drawn at mouse but in screen center", "font and borders/hp bars are too large/thick on higher resolutions (we did test a lot in windowed smaller resolutions, there it was fine)"
Concept sources: guidance/unbound - hud.csv rows "modability: almost all elements can be activated/deactivated, positioned, scaled,... from menus. there are also often alternatives ... this config is of course sharable" and "crosshair: by default this changes by weapon (all weapons' crosshairs can ofc. be modified ), ...". No guidance/deviation-*.md touches them. TARGET.md item 4 (parameterizable HUD).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Three fixes. First, the 2D backend draws every ImGui surface (HUD, menus, tutorial popups) correctly at every window size, not only at 1280x720. Second, the 2D crosshair sits on the mouse, the actual aim point, with the OS arrow hidden while it does. Third, the UI no longer grows linearly with resolution: the automatic scale follows the square root of the resolution ratio, and a `ui_scale_percent` setting lets players adjust it, because the game cannot know the monitor's physical size (HUD concept row "modability").

## Scope

- In:
  1. 2D backend: ImGui geometry scaled to the drawable (`SDL_SetRenderScale` around `ImGui_ImplSDLRenderer3_RenderDrawData`).
  2. New automatic UI scale curve in `render::uiViewport`, with a `scale_percent` argument.
  3. Config key `ui_scale_percent` (graphics domain, restart-to-apply), shown in the in-game config menu and in the browser settings (both are schema-driven), honoured everywhere the UI viewport is computed.
  4. First-start wizard display step: a "UI size" select that sends `ui_scale_percent`; `applyDisplaySetup` writes it and fits the HUD at the resulting logical viewport.
  5. 2D crosshair at the mouse: `HudState::crosshair_anchor_override`, filled by the 2D backend; the crosshair's shapes and its hurt ring centre there.
  6. 2D backend hides the OS cursor (through ImGui's cursor request) while it draws the crosshair at the mouse.
- Out (non-goals and follow-ups):
  - The 3D side view (`ViewMode::k_side` in the 3D backend) keeps its current crosshair gate (no crosshair). A mouse crosshair there is a follow-up.
  - Live apply of `ui_scale_percent` (it needs a renderer rebuild). Follow-up.
  - Separate scaling curves per thing (font vs. line thickness vs. bar height). Everything scales uniformly with the one UI scale.
  - Every item of issue 26-09-12-00 (crosshair contrast, rasterisation, third-person placement, gate as a pure function). Do not close or edit that issue.
  - Any change to `configs/default.hud.cfg` or to crosshair files.

## Current state

- `src/unbound/render/ui_scale.hpp` / `.cpp` (`:ui_scale`, no deps): `uiViewport(int pixel_width, int pixel_height)` returns `UiViewport{width, height, scale}`. `scale = k_ui_scale_step * max(1, min(w / 320, h / 180))` (integer division), so the UI is linear: 1080p 1.5x, 1440p 2x, 4K 3x. `logicalExtent` (anonymous namespace) gives the smallest float that round-trips to the pixel size. Tests in `ui_scale_test.cc` pin the linear curve.
- `src/unbound/render/imgui_ui_scale.cpp`: `applyUiViewport` sets `io.DisplaySize = {ui.width, ui.height}` and `io.DisplayFramebufferScale = {ui.scale, ui.scale}`.
- **Root cause of the broken 2D HUD (confirmed: the developer sees it working only at exactly 1280x720):** `ImGui_ImplSDLRenderer3_RenderDrawData` (ImGui 1.92.8, `backends/imgui_impl_sdlrenderer3.cpp`) multiplies only the **clip rects** by `FramebufferScale` when `SDL_GetRenderScale` is 1. It passes vertex positions to `SDL_RenderGeometryRaw` unscaled and expects the caller to have called `SDL_SetRenderScale(renderer, fb_scale)` (ImGui's own `example_sdl3_sdlrenderer3/main.cpp` does). When the render scale is set, the backend uses clip scale 1 and SDL scales vertices and clip rects alike (`SDL_render.c` multiplies `clip_rect` by `current_scale`). `Renderer2d` (`src/unbound/render/renderer2d_impl.cpp`, `drawFrame` around line 271) never sets the render scale. So at any scale other than 1, geometry lands at logical size in the top-left (off-centre boxes) while the clip rects are scaled away from it (window content clipped out: empty boxes and popups that still take Enter). The 3D backend (SDL_GPU ImGui backend) scales correctly.
- 2D crosshair: `Renderer2d::drawFrame` sets `crosshair_hud = aim_hud` but no anchor, so `drawCrosshairElement` (`src/unbound/render/hud.cpp` ~1141) draws at the element's layout anchor (viewport centre). The hit marker already draws at `s.mouse_x / m_ui.scale` (`s.mouse_x/y` are window pixels). `HudState::crosshair_offset_y_px` (`render/view_state.hpp` ~283) is the 3D backend's vertical shift; the rings stay at the anchor.
- In 2D the OS arrow is visible: `app::wantsRelativeMouse` (`src/unbound/shell/mouse_mode.hpp`) is false in `k_side`. `ImGui_ImplSDL3_NewFrame` calls `SDL_ShowCursor()` every frame unless the previous frame's `ImGui::GetMouseCursor()` is `ImGuiMouseCursor_None`, so a plain `SDL_HideCursor` from the app would be undone. ImGui's cursor request is the only working route.
- `uiViewport` call sites: `renderer2d_impl.cpp:55` and `renderer3d_impl.cpp:247` (ctors, `m_ui`), `app/frame_pump.cpp:133` (`pumpFrame`, every frame), `app/main.cpp:1350` (every frame), `tools/scene_viewer/scene_viewer.cpp:906`, `serve/first_start.cpp:144` (`applyDisplaySetup`), and tests `render/hud_layout_test.cc:2068`, `serve/first_start_test.cc:360,407`.
- Renderer factories: `create2dRenderer` / `create3dRenderer(void* window, GameMap const& map, int width, int height)` in `render/renderer_api.hpp:665-668`. Callers: `app/main.cpp:781,784` (`make_renderer`, also on every window-mode re-apply and backend swap), `app/offscreen_renderer.cpp:38`.
- Config: `GameConfig` (`config/game_config.hpp`), descriptors in `config/game_config_fields.cpp` (`mutableFieldDescriptors`, e.g. `{"glow_percent", ConfigSection::k_graphics, IntField{&GameConfig::glow_percent, 0, 200}}`). `IntField` out-of-range or non-integer keeps the default and warns. `app/config_menu.hpp` `fieldAppliesLive` returns false for every graphics key it does not list (restart-only). The browser settings page is schema-driven: no field literal in `config_page.html`.
- First start: `serve/first_start.hpp` `applyDisplaySetup(config, width, height, mode, detail)` fits `hud_element_*` at `uiViewport(width, height)`. `serve/config_server.cpp` `setupDisplay` parses the body keys `width, height, window_mode, detail` (exactly 4). The contract is the comment block in `serve/config_server.hpp` ~281. The page step `#setup-step-display` and `setupDisplayNext()` are in `serve/config_page/config_page.html`.
- STATUS.md "HUD, menus, UI", UI scale bullet: describes the linear curve (the orchestrator rewrites it on landing).
- Related issues, not closed here: 26-09-12-00, 26-09-03-02, 26-10-25-00.

## Design

Modules touched: `render` (`:ui_scale`, `:hud_layout`, `:api` view_state, `:hud`, `:backend_2d`, `:backend_3d` ctor/factory only), `config`, `serve`, `app` (main, frame_pump, offscreen_renderer, config_menu doc), `tools/scene_viewer`. No new dependency edge: `app`, `serve`, `tools/scene_viewer` already depend on `render:ui_scale`, and `serve -> config` exists. `config` does **not** gain a render dependency: the percent bounds live in `config/game_config.hpp`. No sim, wire, map-format or threading change. KEYS.md is unchanged.

### 1. 2D ImGui render scale (`render/renderer2d_impl.cpp`)

In `Renderer2d::drawFrame`, replace the single `ImGui_ImplSDLRenderer3_RenderDrawData(...)` call with:
`SDL_SetRenderScale(m_renderer, m_ui.scale, m_ui.scale);` → `ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), m_renderer);` → `SDL_SetRenderScale(m_renderer, 1.0f, 1.0f);`.
This comes before the screenshot read and `SDL_RenderPresent`. World drawing stays in window pixels at render scale 1. The other ImGui marks the 2D backend submits (`drawDebugVectors`, spawn markers, birds-eye pick arrow, hit marker) already divide by `m_ui.scale` and stay as they are.

### 2. UI scale curve (`render/ui_scale.hpp/.cpp`)

`uiViewport` gains `int scale_percent`. New constant `k_ui_scale_percent_neutral = 100`. Curve (developer decision: square root, nearest step):

- `ratio = min(w / 1280, h / 720)` (real division)
- `cap = k_ui_scale_step * max(1, min(w / 320, h / 180))` (integer division; today's scale)
- `automatic = ratio >= 1 ? sqrt(ratio) : ratio`
- `scale = clamp(step * floor(automatic * scale_percent / 100 / step + 0.5), step, cap)`

Compute in `double`. `width` and `height` stay `logicalExtent(pixels, scale)`. Because `scale <= cap`, the logical viewport stays at least 1280x720 for every drawable of at least 320x180 and every percent, and the HUD fit guarantee ("overlap-free at any logical viewport from 1280x720") still covers it. Resulting table at 100 %: 720p 1.0 (1280x720 logical), 1080p 1.25 (1536x864), 1440p 1.5 (1707x960), 4K 1.75 (2194x1234). Below the reference the scale is unchanged.

### 3. `ui_scale_percent` config key

- `config/game_config.hpp`: `inline constexpr int k_min_ui_scale_percent = 50;` and `inline constexpr int k_max_ui_scale_percent = 200;`. These are engineering choices: at 50 % a 4K screen still has a 0.75 scale; above 200 % the cap decides at every size up to 4K. Next to them goes `int ui_scale_percent = 100;` in the video block, with a plain comment: percent of the automatic UI scale; restart-to-apply; it cannot raise the scale above the one that keeps a 1280x720 logical viewport, so at 1280x720 values above 100 change nothing.
- `config/game_config_fields.cpp`: descriptor `{"ui_scale_percent", ConfigSection::k_graphics, IntField{&GameConfig::ui_scale_percent, k_min_ui_scale_percent, k_max_ui_scale_percent}}`, placed after `vsync`. It does not go in `k_advanced_keys`. `fieldAppliesLive` returns false for it (graphics default), so the code needs no change; update its `\detail` text to "(window size, render backend and UI scale need a relaunch)".
- `configs/default.graphics.cfg` and `configs/tester.graphics.cfg`: add `ui_scale_percent = 100`.
- `app/main.cpp`: right after the window-mode block (~line 750), `int const ui_scale_percent = config.ui_scale_percent;`. This is the launch value; a config-menu edit of the live `config` must not desync the renderer from the hit tests. Pass it to both factories in `make_renderer`, to `pumpFrame`, and to the `uiViewport` call at ~1350. Never read `config.ui_scale_percent` again in the loop.
- Factories `create2dRenderer` / `create3dRenderer` gain a trailing `int ui_scale_percent`, which the ctors forward to `uiViewport`. `app/offscreen_renderer.cpp` and `tools/scene_viewer/scene_viewer.cpp` pass `render::k_ui_scale_percent_neutral`; the scene viewer's own `uiViewport` call passes it too.
- `app/frame_pump.hpp/.cpp`: `pumpFrame` gains `int ui_scale_percent` (after `supports_mouselook`) and uses it in its `uiViewport` call. Doxygen: "... `ui_scale` from render::uiViewport of the window's drawable size in pixels and `ui_scale_percent`".

### 4. Wizard display step

- `serve/first_start.hpp/.cpp`: `applyDisplaySetup(GameConfig config, int width, int height, WindowMode mode, DetailLevel detail, int ui_scale_percent)`. It sets `config.ui_scale_percent = ui_scale_percent` and fits at `uiViewport(width, height, ui_scale_percent)`.
- `serve/config_server.cpp` `setupDisplay`: required body keys become `width, height, window_mode, detail, ui_scale_percent` (size check 5). Parse with `parseSetupInt`. A non-integer or a value outside `[k_min_ui_scale_percent, k_max_ui_scale_percent]` → `badSetup()` (400 "bad setup\n"). Update the `/setup/display` comment in `config_server.hpp` to list the new line and its rule, and add `setup-ui-scale` to the page element-id list there.
- `config_page.html`: in `#setup-step-display`, after the detail row, add `<div class="row"><label>UI size</label><select id="setup-ui-scale">` with options `75`, `100` (selected), `125`, `150`, shown as "75 %" etc. `setupDisplayNext()` appends `'\nui_scale_percent=' + value`. Keep the closing `'\n'`.

### 5. 2D crosshair at the mouse

- `render/hud_layout.hpp`: `struct HudPoint { float x; float y; }` next to `HudRect`, plus two pure functions (sketch below): `crosshairCentre` and `hasEnabledCrosshair`.
- `render/view_state.hpp` `HudState`: `std::optional<render::HudPoint> crosshair_anchor_override;` (doc below). `buildHudState` leaves it `std::nullopt`; the 3D backend never sets it.
- `render/hud.cpp` `drawCrosshairElement`: `HudPoint const centre = render::crosshairCentre(rect, hud_state.crosshair_anchor_override);`. The hurt ring centres on `centre`. Shapes: `shifted.offset_x += centre.x - viewport_w / 2`, `shifted.offset_y += centre.y - viewport_h / 2 + hud_state.crosshair_offset_y_px`. Update its Doxygen and the `drawHudLayout` `\detail` sentence "each element positioned as if the viewport centre were the crosshair element's own resolved anchor point": it becomes "... were `crosshairCentre(rect, hud_state.crosshair_anchor_override)`".
- `Renderer2d::drawFrame`: `hud_for_layout.crosshair_anchor_override = render::HudPoint{s.mouse_x / m_ui.scale, s.mouse_y / m_ui.scale};`, set every frame (the gate `crosshair_hud` decides whether it draws).
- Cursor: after `drawHudLayout`, in `Renderer2d::drawFrame`:
  `if (hud_for_layout.crosshair_hud && hud.crosshair != nullptr && hud.layout != nullptr && render::hasEnabledCrosshair(*hud.layout) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) ImGui::SetMouseCursor(ImGuiMouseCursor_None);`
  The SDL3 platform backend hides the OS cursor from the next frame and shows it again as soon as a frame does not request `None`. Any modal (`modal_open` clears `crosshair_hud`), death (no body), the map/spawn screen (`!playing`), and hovering any ImGui window (F3 panel, chat, popups) all show the arrow. If you extract the condition into a helper, give it a Doxygen `\brief`; no inline comments (GUIDELINES "Comments").

### Public API sketch

```cpp
// src/unbound/render/ui_scale.hpp

/// \brief The `scale_percent` that leaves the automatic UI scale as it is (GameConfig's
///   `ui_scale_percent` default).
inline constexpr int k_ui_scale_percent_neutral = 100;

/// \brief The UI viewport of a `pixel_width` x `pixel_height` drawable, at `scale_percent` of the
///   automatic UI scale.
/// \detail With `ratio = min(pixel_width / k_ui_reference_width, pixel_height /
///   k_ui_reference_height)` (real division), `cap = k_ui_scale_step * max(1, min(pixel_width /
///   320, pixel_height / 180))` (integer division: the largest multiple of the step not above
///   `ratio`, at least one step) and `automatic = ratio >= 1 ? sqrt(ratio) : ratio`, `scale` is the
///   multiple of `k_ui_scale_step` nearest to `automatic * scale_percent / 100` (a half step rounds
///   up), clamped to `[k_ui_scale_step, cap]`. At `k_ui_scale_percent_neutral`: 1280x720 -> 1,
///   1920x1080 -> 1.25, 2560x1440 -> 1.5, 3840x2160 -> 1.75; below the reference (`ratio < 1`) the
///   scale is `cap` (640x360 -> 0.5, 1152x864 -> 0.75). Since `scale <= cap`, a percent above the
///   neutral one never raises the scale past `cap` (at 1280x720 it stays 1). `width` is the
///   smallest float with `static_cast<int>(width * scale) == pixel_width` and `width >=
///   pixel_width / scale`, likewise `height`. So for every drawable of at least 320x180 and every
///   percent, `width >= k_ui_reference_width` and `height >= k_ui_reference_height`; below that the
///   scale stays one step and the logical size may be smaller. `scale` never decreases when
///   `pixel_width`, `pixel_height` or `scale_percent` grows. Pure.
/// \pre pixel_width > 0 && pixel_height > 0 && scale_percent > 0 (otherwise undefined).
[[nodiscard]] UiViewport uiViewport(int pixel_width, int pixel_height, int scale_percent);

// src/unbound/render/hud_layout.hpp

/// \brief A point of the logical UI viewport (render/ui_scale.hpp), in logical px from its
///   top-left corner.
struct HudPoint {
    float x = 0.0f;
    float y = 0.0f;
};

/// \brief The point the `crosshair` element centres its shapes and its hurt ring on:
///   `*anchor_override` when set, else the element's resolved anchor point `{rect.x, rect.y}`.
/// \detail `rect.w`/`rect.h` are ignored. Pure.
[[nodiscard]] HudPoint crosshairCentre(HudRect const& rect, std::optional<HudPoint> anchor_override);

/// \brief Whether `layout` holds at least one element with `type == HudElementType::k_crosshair`
///   and `enabled`. Pure.
[[nodiscard]] bool hasEnabledCrosshair(HudLayout const& layout);

// src/unbound/render/view_state.hpp, in struct HudState

/// \brief Where the `crosshair` element centres this frame instead of its layout anchor, in
///   logical px (render::crosshairCentre); std::nullopt = the anchor. The 2D backend sets it every
///   frame to the mouse (window px / UiViewport::scale), the aim point of the slice view; the 3D
///   backend and `buildHudState` leave it unset. `crosshair_offset_y_px` still applies on top, to
///   the shapes only.
std::optional<render::HudPoint> crosshair_anchor_override;

// src/unbound/render/renderer_api.hpp

/// \brief Creates the 2D (SDL_Renderer) backend for `map`, sized `width` x `height`, its UI laid
///   out at render::uiViewport(width, height, ui_scale_percent). `window` is the native SDL window
///   handle as an opaque pointer (kept SDL-free here).
/// \pre width > 0 && height > 0 && ui_scale_percent > 0.
std::unique_ptr<Renderer> create2dRenderer(void* window, GameMap const& map, int width, int height,
                                           int ui_scale_percent);
/// \brief Creates the 3D (SDL_GPU) backend; as create2dRenderer.
/// \pre width > 0 && height > 0 && ui_scale_percent > 0.
std::unique_ptr<Renderer> create3dRenderer(void* window, GameMap const& map, int width, int height,
                                           int ui_scale_percent);

// src/unbound/config/game_config.hpp

/// \brief The `ui_scale_percent` descriptor's range (render::uiViewport's `scale_percent`).
inline constexpr int k_min_ui_scale_percent = 50;
inline constexpr int k_max_ui_scale_percent = 200;
// GameConfig: int ui_scale_percent = 100;  graphics key "ui_scale_percent", IntField in
// [k_min_ui_scale_percent, k_max_ui_scale_percent]; out-of-range or non-integer keeps 100 and
// warns; not advanced; fieldAppliesLive false (restart-to-apply).

// src/unbound/serve/first_start.hpp

/// \brief `config` with the display step's answers applied (graphics and hud domains only).
/// \detail Sets window_width = `width`, window_height = `height`, window_mode =
///   windowModeToken(`mode`) and ui_scale_percent = `ui_scale_percent`; detail levels as before.
///   The hud_element_1..64 fields are replaced by fitHudLines(their current values,
///   uiViewport(width, height, ui_scale_percent).width, uiViewport(width, height,
///   ui_scale_percent).height).lines. Every other field (spectator_element_* included) is
///   returned unchanged. Pure.
/// \pre k_setup_min_width <= width <= k_setup_max_width && k_setup_min_height <= height <=
///   k_setup_max_height && k_min_ui_scale_percent <= ui_scale_percent <= k_max_ui_scale_percent.
[[nodiscard]] GameConfig applyDisplaySetup(GameConfig config, int width, int height,
                                           WindowMode mode, DetailLevel detail,
                                           int ui_scale_percent);

// src/unbound/serve/config_server.hpp, the /setup/display comment line becomes:
//   POST /setup/display          body lines "width=<int>", "height=<int>",
//                                 "window_mode=windowed|borderless|fullscreen",
//                                 "detail=low|medium|high", "ui_scale_percent=<int>" (same line
//                                 rules; all five required) -> applyDisplaySetup ...; 400 "bad
//                                 setup\n" on a malformed body, which includes a ui_scale_percent
//                                 that is not an integer in [k_min_ui_scale_percent,
//                                 k_max_ui_scale_percent]; (rest unchanged)
// and the GET / element list gains setup-ui-scale (a <select> in setup-step-display).

// src/unbound/app/frame_pump.hpp
[[nodiscard]] FramePump pumpFrame(std::int64_t now_ns, shell::PanelFlags const& panels,
                                  bool backend_3d, bool supports_mouselook, int ui_scale_percent,
                                  WorldPicker const& pick_world, CursorRayer const& cursor_ray,
                                  SDL_Window* window);
```

## Acceptance criteria

1. At window sizes 1280x720, 1920x1080, 2560x1440 and 3840x2160 (and the wizard's 1600x900), the 2D backend shows every HUD element filled and at its layout anchor. Tutorial popups and the config menu show their text, and the HUD looks the same as in the 3D backend at the same size.
2. The same holds after a 2D → 3D → 2D backend swap at 1920x1080.
3. `uiViewport(w, h, k_ui_scale_percent_neutral)` gives scale 1 / 1.25 / 1.5 / 1.75 at 720p / 1080p / 1440p / 4K, and the unchanged below-reference values. Every `uiViewport` call site passes a percent; the client passes the launch value of `ui_scale_percent` everywhere (both renderer ctors, `pumpFrame`, `main.cpp`'s per-frame viewport).
4. `ui_scale_percent` is a graphics key in `[50, 200]`, default 100, in both shipped graphics files. It shows as a restart-to-apply row in the in-game config menu and in the browser settings, without the advanced tick.
5. Changing `ui_scale_percent` in the menu mid-session changes nothing until restart: ImGui mouse hits and HUD drags stay aligned with what is drawn.
6. The wizard's display step offers UI size 75/100/125/150 % (100 preselected). `POST /setup/display` without `ui_scale_percent`, or with a value out of range or not an integer, answers 400 and writes nothing. A valid one saves it in the graphics domain, with the HUD fitted at the resulting logical viewport.
7. In the 2D backend while playing with a body, the crosshair (shapes and hurt ring) centres on the mouse at every window size above. The hit marker and the crosshair coincide at the mouse.
8. In the 2D backend the OS arrow is hidden exactly while the crosshair draws at the mouse and no ImGui window is hovered. It shows in menus, the map/spawn screen, while dead, while spectating, and over any ImGui window.
9. The 3D backend's crosshair placement (centre plus `crosshair_offset_y_px`) is unchanged at every view, suit and weapon.
10. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `uiViewport(w, h, p)`:
  - Classes: drawables below the reference (`ratio < 1`), at it, between steps, at 16:9 multiples (720p, 1080p, 1440p, 4K), and wider/taller than 16:9 (e.g. 2560x1080, 1280x1024, 1152x864). Percent below, at and above neutral.
  - Pin the documented table at neutral (the four 16:9 sizes and the two below-reference examples), and that scale stays 1 at 1280x720 for any percent at or above neutral.
  - Sweep over w in [320, 3840], h in [180, 2160] and p in {50, 75, 100, 125, 150, 200}: exact round trip `static_cast<int>(width * scale) == pixel`, logical size at least the reference, scale a whole multiple of the step and at least one step, `scale <= cap` (the linear bound), and scale non-decreasing in w, h and p.
  - Precondition violations (zero or negative arguments) are undefined: do not test.
  - Replace the old tests that pin the linear curve (`ExactMultiples...` n ≥ 2, `InStepMultiples...` 1080p, `TallerOrWider...` 2560x1080, the sweep's "largest step multiple" clause). Do not test exact logical extents beyond the round-trip and reference properties.
- `crosshairCentre`: unset override → `{rect.x, rect.y}` for any `w`/`h`; a set override → it, whatever `rect`.
- `hasEnabledCrosshair`: empty layout → false; only a disabled crosshair → false; one enabled crosshair among other elements → true; enabled non-crosshair elements only → false.
- Config: `GameConfig{}.ui_scale_percent == 100` (documented default). Both bounds parse. Below the min, above the max and non-integer each keep the default and warn. Round-trips through serialize/parse. The descriptor is in `k_graphics` and not advanced, and `fieldAppliesLive` is false for it. `default_config_files_test` keeps passing with the key in both shipped files.
- `applyDisplaySetup(..., p)`: the result's `ui_scale_percent == p`. Its `hud_element_*` equal `fitHudLines(input lines, uiViewport(w, h, p).width, ….height).lines` for at least two different `p` at the same size. Every non-graphics/hud field is unchanged. The existing 1080p smoke (`SmokeTenEightyHudHasNoOverlapAtTheLogicalViewport`) passes `k_ui_scale_percent_neutral` and stays overlap-free.
- `POST /setup/display`: valid body with `ui_scale_percent=125` → 200 and the active set's graphics domain reads 125. Missing line, `ui_scale_percent=abc`, `=49`, `=201` → 400 "bad setup\n" and the set unchanged. The page (GET /) carries `setup-ui-scale`.
- Smoke scenario: the shipped default player set through `applyDisplaySetup` at 3840x2160 with p = 100 and p = 50, then `parseHudLayout` of the result with no errors and no overlap at `uiViewport(3840, 2160, p)`'s logical viewport (the same check as the 1080p smoke).
- Not tested: the `SDL_SetRenderScale` fix, the 2D crosshair fill and the cursor hide (SDL/ImGui state inside `Renderer2d`; covered by the playtest steps), `k_ui_scale_step`, `k_min/k_max_ui_scale_percent` as literals, the wizard's option list.

## Playtest steps

Use your own player set. Change keys in the config menu (Escape) or in `configs/<set>.graphics.cfg`. Take shots with `bind_screenshot` (PrintScreen) for the art critic.

- P-HUD-a (2D HUD at every size): `render_mode = 2d`, `ui_scale_percent = 100`. Run `./play --tutorial` with `window_mode = windowed`, `window_width/height` 1280x720, then 1600x900, then `window_mode = borderless` at the screen's native size (1080p, and 1440p/4K where available).
  - Correct: the status bars show their numbers, the weapon rows show pips, the WELCOME and step popups show text, the keymap caps are labelled, and every element sits at its edge or corner as in 3D.
  - Wrong: empty boxes, the HUD crowded into the top-left, popups without text.
- P-HUD-b (swap): at 1920x1080 2D, press `bind_toggle_view` (C) to reach 3D. Bind `bind_toggle_slice_view` (e.g. X) in the config menu and press it twice to return to 2D (outside the tutorial: `./play`, local play).
  - Correct: the HUD is identical to before the swap.
  - Wrong: text missing or the font replaced by blocks after the swap.
- P-HUD-c (2D crosshair): 2D, playing with a body, at 1280x720 and at 1920x1080. Move the mouse to every corner, fire, take damage.
  - Correct: the crosshair stays under the mouse with no lag beyond one frame, the hit marker lands on it, the hurt ring surrounds it, and no OS arrow is visible.
  - Wrong: crosshair at screen centre, or drifting away from the mouse towards the bottom-right as the mouse moves away from the top-left (a scale error).
  - Over-corrected: arrow hidden in the Escape menu, the map screen, while dead, or over the F3 panel.
- P-HUD-d (high-res size): 3D, `ui_scale_percent = 100`, at 1280x720 windowed, then borderless native 1080p, 1440p and 4K where available.
  - Correct: 720p looks exactly as before. At 1080p the text and bars are visibly smaller than before (1.25x instead of 1.5x). 1440p and 4K no longer look oversized and leave more room around the HUD.
  - Over-corrected: text hard to read at arm's length at native resolution.
  - Then set 150 and 75 and restart: the UI grows and shrinks accordingly (at 720p, 150 changes nothing).
- P-HUD-e (wizard): `./play --configure` with a fresh config dir (`--config-dir $(mktemp -d)`). Create a player; in the display step pick UI size 125 %.
  - Correct: the set's graphics file holds `ui_scale_percent = 125`, and the next launch uses it.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. **2D render scale** (`renderer2d_impl.cpp` only): §1. No API change. Smallest step with the biggest payoff; it can merge alone.
2. **Curve and percent argument**: in `ui_scale.hpp/.cpp`, add `k_ui_scale_percent_neutral` and the new `uiViewport` signature and curve; rewrite `ui_scale_test.cc`. Update every caller to pass `render::k_ui_scale_percent_neutral` for now: both renderer ctors, `frame_pump.cpp`, `main.cpp:1350`, `scene_viewer.cpp`, `first_start.cpp`, `hud_layout_test.cc`, `first_start_test.cc`.
3. **Config key and launch plumbing**: constants and field in `game_config.hpp`, descriptor, both shipped `.graphics.cfg` files, config tests, and the `fieldAppliesLive` doc. Then the factory signatures (`renderer_api.hpp`, both `_impl.cpp`, `offscreen_renderer.cpp`), `pumpFrame`'s parameter, and `main.cpp`'s launch value passed to `make_renderer`, `pumpFrame` and the per-frame `uiViewport`.
4. **Wizard**: the `applyDisplaySetup` parameter and its tests, `setupDisplay` with its header comment and tests, and the `config_page.html` select and `setupDisplayNext`.
5. **Crosshair at the mouse**: `HudPoint`, `crosshairCentre` and `hasEnabledCrosshair` with tests (`hud_layout`), the `HudState` field, `drawCrosshairElement` and its Doxygen plus `drawHudLayout`'s, then `Renderer2d::drawFrame`'s override fill and cursor request.

Parallel work: `PLAN-default-keymap` (draft) touches `first_start.hpp` and `game_config.hpp`. Steps 1, 2 and 5 are disjoint from it. Line numbers in "Current state" predate the quit flow on `main` (`app/main.cpp`, `config_server.hpp`, `config_page.html` moved); locate by symbol.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (curve and table: developer decision; 50/200 and the wizard's 75–150: stated engineering choices; 13 px font and 1280x720 reference unchanged).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
