# PLAN-hud-scale-and-overlaps: one UI scale, no HUD overlaps at any window size

Status: ready
Pair: normal
Backlog source: docs/backlog/FIX1-fix-hud-scaling-and-overlaps.md
Concept sources: `guidance/unbound - hud.csv` row `modability,"almost all elements can be activated/deactivated, positioned, scaled,... from menus. there are also often alternatives (like a horizontal/vertical/curved bar. this config is of course sharable"` (the HUD stays player-authored data; this plan makes one authored layout hold at every window size). `guidance/unbound - menus.csv` row `options,"set your graphic config ... same applies for hud (position everything where you want it ...)"`. No `guidance/deviation-*.md` touches HUD or menus.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, quoted in full:

> ## Goal
> One HUD/ImGui/menu scale, no overlaps at every resolution the setup accepts.
>
> ## Decide first
> The scale model (everything scales with render height from one reference size?) and the smallest accepted window (setup accepts 640 wide; the no-overlap promise starts at 1280x720).

The draft absorbs issues 26-09-05-01, 26-09-05-03, 26-09-20-05, 26-10-17-17, 26-10-12-05, 26-09-26-00, 26-09-12-01, 26-09-15-11, 26-09-15-01, 26-09-13-03 and playtest steps P-CFG-10, P-CFG-11, P-HUD-05, P-HUD-08, P-REP-06, P-REP-08.

Developer decisions taken while planning:
- Scale model: the UI is laid out in a logical viewport that is never smaller than 1280x720. `s = min(w/1280, h/720)`, rounded down to a multiple of 0.25 (minimum 0.25). 720p is unchanged; 1080p is 720p at 1.5x.
- Smallest window: the setup wizard accepts 1280x720 and up. The graphics config keeps accepting 320x240 (dev windows), where the UI shrinks and stays overlap-free, with no promise of legibility.
- Scope: scale, overlap and layering items, plus the chat/event-log constant dedupe (26-09-15-11, 26-09-15-01 (c)). Contrast, wording, effects, rigging and the map-select step bug stay open (see "Out").
- Font: ImGui's scalable default font (`AddFontDefaultVector`) replaces the pixel font.

## Goal

Today every HUD element, ImGui window and menu is in absolute pixels. At 1080p the HUD is two thirds the size it is at 720p, the loadout window leaves two thirds of its columns empty, and fitted layouts only promise no overlap on 16:9 from 1280x720. This plan makes the whole UI one picture, scaled. HUD config numbers, menu sizes and fonts are logical pixels of a viewport at least 1280x720, so the layout judged at 720p is the layout at every size and aspect. It also fixes the overlaps and layering faults found on that layout, and it makes TARGET item 4 ("parameterizable HUD") hold for the player's own layout at any resolution.

## Scope

- In:
  1. One UI scale (`render:ui_scale`) applied to every ImGui frame of both backends and the scene viewer: logical `io.DisplaySize`, `io.DisplayFramebufferScale = s`, crisp fonts at `s`, and mouse positions rescaled into logical coordinates.
  2. Every ImGui placement in logical px. This covers HUD layout drawing, world-anchored marks (projected pixels divided by `s`), main.cpp and scene-viewer panels, the spectator HUD hit test, and the map-select dialog column reserve.
  3. The scalable default font at 13 px in the client and the offscreen renderer.
  4. Layering: world-anchored marks, then the HUD layout, go into ImGui's background draw list (under every ImGui window, world marks under the HUD). The ego's own nameplate is no longer drawn.
  5. `fitHudLines`: the weapons backdrop counts at its six-row height. Chat and event log stay outside the `score` column. The promise covers every logical viewport of at least 1280x720, any aspect.
  6. The shipped player layout is pre-fitted at 1280x720 (`defaultHudLines`, `configs/default.hud.cfg`, the `GameConfig` chat/event-log seed lines). The spectator health/shield/energy bars move under the score bar.
  7. Drawing rules: a horizontal bar drops its name when name and value do not fit; the event-log plate is sized to its lines and padded; announcement lines are clipped to the `score` column.
  8. Join prompts always in the right-hand dialog column (no centred placement).
  9. Setup: minimum 1280x720 with a reply that names the range; the display step fits at the logical viewport. The browser HUD preview's reference viewport is 1280x720.
  10. One home for the chat/event-log line timing (`ui:feed_timing`); the dead `render/view_tuning.hpp` copies and the wrong `scoreClockText` `\detail` are removed.
  11. The issue bookkeeping in "Current state".
- Out (non-goals and follow-ups; a coder must not add them):
  - A player UI-scale multiplier (`ui_scale_percent`) or per-element scale. Re-running the fit automatically on a window size or aspect change (the fit stays a setup-time step).
  - HiDPI windows (window points != pixels). The game creates no `SDL_WINDOW_HIGH_PIXEL_DENSITY` window, so both are equal on Linux X11 and Windows; nothing here handles a difference.
  - Contrast over bright ground: 26-09-20-05 (b), the white digits on the shield bar in (d); 26-09-15-01 (d); 26-10-17-17 (b).
  - Effects: shock teal wash and the protector note in 26-09-20-05 (d), blast wedge (e), impaler burst (a).
  - The 1 px pip gap on the six-row heavy panel (26-09-20-05 (a)).
  - The map-select team step shown twice (26-10-17-17 (d)) and the pink rods / tick ladder (e).
  - Event-log fade tail, order, wording, hierarchy and scoreboard colours (26-09-15-01 (b) after its first sentence), plate height steps (d).
  - Audit items 7, 8, 9, 11, 12, 14, 15, 16, 18, 20, 21 of `docs/audits/2026-09-05-ui-art.md`.
  - The tutorial checklist panel (a window at x = w - 424, y = 212, 360 wide) covering the event log's right column during the tutorial. Windows cover the HUD by design after this plan; the panel wins.
  - The rest of the `GameConfig` schema's own player seed (one `speed` bar, keys bottom-right), which stays outside the fit guarantee.

## Current state

- ImGui 1.92.8 (`MODULE.bazel`). `ImGui_ImplSDL3_NewFrame` sets `io.DisplaySize` (window size) and `io.DisplayFramebufferScale` (pixels / window size) every frame. `ImGui::NewFrame` sets the font rasterizer density from the framebuffer scale (`imgui.cpp`: `g.FontRasterizerDensity = viewport->FramebufferScale.x`), so text drawn at logical size `f` is baked at `f * s`, crisp. `ImGui_ImplSDLGPU3_RenderDrawData` and `ImGui_ImplSDLRenderer3_RenderDrawData` both scale geometry and clip rects by `FramebufferScale` (SDLRenderer3 only while `SDL_GetRenderScale` is 1; nothing in `src/` sets a render scale). Mouse positions reach ImGui only through `ImGui_ImplSDL3_ProcessEvent` (motion `x/y`), called in `src/unbound/app/main.cpp` step 3 (`if (route.forward_to_imgui) ImGui_ImplSDL3_ProcessEvent(&raw_event);`). The backend's `SDL_GetGlobalMouseState` fallback runs only while the cursor is outside the window, where an unscaled position is still outside.
- Contexts: `main.cpp` (`ImGui::CreateContext(); ImGui::StyleColorsDark();`) and `app/offscreen_renderer.cpp` (scene viewer, model shot). No font is loaded, so ImGui picks the 13 px bitmap ProggyClean (`AddFontDefault` with size < 15). HUD text is drawn at `font_px` 16/20/28 and constants 10..13 px.
- Frames: `render/renderer3d_impl.cpp` `beginFrame` = `m_gpu->newFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame();`. `render/renderer2d_impl.cpp` = `ImGui_ImplSDLRenderer3_NewFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame();`. Both pass `m_width, m_height` (drawable pixels) to `drawHudLayout`, `drawProfilePanel`, `drawScoreboard`, `drawMatchHud`, `drawNameplate3d`, `drawKnowledgeMarker3d`, `drawFlagMarker3d`, `drawAttachIndicator3d`, `drawDebugVectors3d`, `drawSpawnMarker3d` and `crosshairOffsetYPx`.
- Draw order in the 3D `drawFrame`: `drawHudLayout`, attach indicator, hit marker, scoreboard, `drawMatchHud`, debug vectors, the nameplate and knowledge-marker loop (ego nameplate when `view_mode != k_first`), CAPTURE/RETURN flag markers, map-select overlays. All use `ImGui::GetForegroundDrawList()` (22 calls in `render/hud.cpp`, 6 in `hud_overlays_3d.cpp`, 3 in `renderer3d_impl.cpp`, 1 each in `renderer.cpp` (`drawDebugVectors`) and `renderer2d_impl.cpp` (`drawSpawnMarkers`), 4 in `hud_common.cpp`, 5 in `main.cpp`), so they paint over every ImGui window. `HudState::modal_open` hides most gated HUD under modals, but `fps`/`ping` always draw, so they overprint the map-select Loadout panel (26-10-17-17 (a)).
- HUD grammar and fit: `render/hud_layout.hpp`. `resolveHudRect`, `fitHudLines` (compass, `speed_l`/`speed_r`, chat right of `speed_l`, event log left of `speed_r`, g = 16, promise only for 16:9 from 1280x720), `defaultHudLines()` (pinned line for line to `configs/default.hud.cfg`), `followAnnouncementCentreY`. `render/hud_row_geometry.hpp`: `k_hud_row_pitch_px` 32, `k_hud_row_backdrop_margin_px` 8, caption 13 px, value 10 px. `render/hud.cpp` `growWeaponsBackdropRect` grows a weapons backdrop to `weaponsRowCount * 32 + 16` (heavy: melee + 4 + arm = 6 rows = 208 px against the authored 176). The fit ignores that, so at 720p the fitted `speed_r` (y 212..508) runs into the heavy's grown `weapons_box` (top 496).
- Shipped player layout at 1280x720 after today's fit: chat x 60..580, y 212..452; event log x 700..1220, y 88..448; score x 420..860; announcements centred at x 640 from y 200 (x about 503..777). Chat and event log both cross the announcement column (26-10-12-05 (b), 26-09-15-01 (a)). `drawEventLogElement` plates the full rect width (26-09-20-05 (a) "backdrop offset").
- Spectator layout: health/shield/energy bars at `anchor=bottom offset=-160|0|160,-110`, across a followed suit's back (26-10-17-17 (c)). Copies live in `configs/default.hud.cfg` and `config/game_config.hpp` (`spectator_element_7..9`).
- Setup: `serve/first_start.hpp` `k_setup_min_width` 640, `k_setup_min_height` 480. `applyDisplaySetup` fits `hud_element_*` at the pixel size. `serve/config_server.cpp` `setupDisplay` answers `badSetup()` ("bad setup") outside the range. The browser HUD preview's reference viewport is `k_hud_ref_w = 1920, k_hud_ref_h = 1080`.
- Join prompt: `ui/join_prompt.hpp` `joinPromptPlacement` puts steps 1 and 2 at the window centre (`k_join_prompt_centre_gap_px`, `render/view_tuning.hpp`) over the map, which is framed left of the dialog column (`view_cameras.hpp` `makeMapSelectCamera`, `renderer.hpp` `makeBirdsEyeCamera`; reserve `k_funnel_dialog_reserved_width_px` = 352 px) (26-09-13-03).
- Spectator HUD hit test: `shell/frame_assembly.cpp` `updateHudPointer` hit-tests window-pixel presses at `FrameInputs::display_width/height`, which `app/frame_pump.cpp` copies from `io.DisplaySize`.
- Duplicated constants: `render/view_tuning.hpp` `k_chat_line_hold_s`, `k_chat_line_fade_s`, `k_chat_panel_width_px` (no reader); `ui/session_derivations.hpp` `k_chat_line_hold_s/fade_s` 12/3; `ui/event_log.hpp` `k_event_log_hold_s/fade_s` 12/3. `render/score_clock.hpp` `scoreClockText` `\detail` claims a `hud_common.cpp` `clockText` that does not exist.
- STATUS "HUD, menus, UI" and "Config, front end" (first start "no-overlap only for the configs/default.hud.cfg layout") describe the current behaviour; the orchestrator rewrites them after merge.
- Issues (the coder edits them in its branch; `grep -rn 'ISSUE <id>'` for the links):
  - Closed, so the coder deletes the file and every link: 26-09-05-01 (link `app/loadout_screen.cpp:688`), 26-10-12-05 (`render/hud_layout.cpp:857`), 26-09-26-00 (`render/hud.cpp:618`), 26-09-12-01 (`render/hud.cpp:1171`; decided below: the HUD draws over first-person models, and `self_view` is the player's escape), 26-09-15-11 (`render/score_clock.hpp:13`), 26-09-13-03 (`app/main.cpp:1675`).
  - Partial, so the coder deletes the fixed items from the file and keeps the rest and their links:
    - 26-09-20-05: delete (c) and (f). From (a) delete "the HUD does not scale with resolution" and "the kill-feed backdrop is offset from its text". From (d) delete "the centre announce stack draws through the nameplate and its bar".
    - 26-10-17-17: delete (a) and (c).
    - 26-09-15-01: delete (a), (c) and the first sentence of (b) ("The plate is the full 240 px box ..."). Its link moves from the deleted `k_event_log_hold_s` block in `ui/event_log.hpp` to `drawEventLogElement`'s Doxygen in `render/hud.cpp`.
    - 26-09-05-03: rewrite the one line to "Items 7, 8, 9, 11, 12, 14, 15, 16, 18, 20 and 21 of `docs/audits/2026-09-05-ui-art.md` remain open" (6, 10, 13 and 17 are already met by the backdrops, the score/event-log layer, the CORE/DEEP palette and `drawModalDim`; this plan meets 19).

## Design

### Modules, files, edges

- New `src/unbound/render/ui_scale.hpp` + `.cpp`, target `render:ui_scale`, no deps (pure, SDL- and ImGui-free).
- New `src/unbound/render/imgui_ui_scale.hpp` + `.cpp`, target `render:imgui_ui_scale`, deps `:ui_scale`, `//third_party/imgui`.
- New `src/unbound/ui/feed_timing.hpp`, target `ui:feed_timing`, header-only, no deps. `ui:event_log` and `ui:session_derivations` depend on it.
- New rule lines in `scripts/dependency_rules.txt` (each with a comment, same branch):
  - `render:imgui_ui_scale -> render:ui_scale`.
  - `render:backend_2d -> render:ui_scale`, `render:backend_2d -> render:imgui_ui_scale`, `render:backend_3d -> render:ui_scale`, `render:backend_3d -> render:imgui_ui_scale` (each frame's logical viewport).
  - `serve -> render:ui_scale` (the display step fits at the logical viewport).
  - `tools/scene_viewer -> render:ui_scale` (panel sizes for `--menu` shots).
  - `app` is `-> *`. No other new edge. `shell` reads only a float from `FrameInputs`.
- No sim, wire, snapshot, replay or map-format change. No config key added or removed; `KEYS.md` is untouched.

### The scale (`render:ui_scale`)

- `s = 0.25 * max(1, min(w / 320, h / 180))` in integer division of the drawable pixel size (`4w/1280 = w/320`, `4h/720 = h/180`). That is exact, so 1920x1080 is 1.5, never 1.25 from float error. The logical viewport is `w / s` x `h / s`, nudged up by ulps so `static_cast<int>(width * s) == w` (the ImGui backends truncate `DisplaySize * FramebufferScale` to the framebuffer size).
- Numbers: 1280x720 is the reference (developer decision; the size P-CFG-10 judged the shipped layout at). The 0.25 step is a developer decision (1600x900 is 1.25, 1080p 1.5, 1440p 2, 4K 3). Neither is user-tunable.

### Applying it (one switch per frame)

- `render::applyUiViewport(ui)` runs in both backends' `beginFrame`, after `ImGui_ImplSDL3_NewFrame()` and before `ImGui::NewFrame()`, with `ui = uiViewport(m_width, m_height)` held as a member `m_ui` for the frame. It sets `io.DisplaySize = {ui.width, ui.height}` and `io.DisplayFramebufferScale = {ui.scale, ui.scale}`. No `ScaleAllSizes`: style metrics, window sizes and `GetFontSize()` (13) are logical and scaled by the framebuffer.
- `render::installUiFont()` runs right after `ImGui::CreateContext()` in `main.cpp` and `offscreen_renderer.cpp`. It does `io.Fonts->AddFontDefaultVector(&cfg)` with `cfg.SizePixels = 13`, and sets `ImGui::GetStyle().FontSizeBase = 13`, so `ImGui::GetFontSize()` stays 13 at s = 1.
- Mouse into ImGui: main.cpp forwards `app::uiScaledMouseEvent(raw_event, ui.scale)` to `ImGui_ImplSDL3_ProcessEvent` instead of `raw_event`, where `ui = render::uiViewport(window_width, window_height)` is computed once per frame in main.cpp. The shell and every non-ImGui consumer keep window pixels (spawn pick, `aimWorldPosition`, `pickMapWorld`, cursor rays).
- `FrameInputs` gains `float ui_scale = 1.0F`. `pumpFrame` sets `display_width/height` and `ui_scale` from `render::uiViewport` of `SDL_GetWindowSizeInPixels(window)`, no longer from `io.DisplaySize`. `updateHudPointer` divides the press and `mouse_x` by `in.ui_scale` before `spectatorHudHit`, `timelineLayout` and `speedDialLayout`. Drawing and hit test then share one size (this also settles the first sentence of 26-09-30-06 (d); the orchestrator updates that issue).
- Logical sizes everywhere ImGui is placed:
  - Both backends pass `m_ui.width/height` to `drawHudLayout` (now `float`), `drawProfilePanel`, `drawScoreboard`, `drawMatchHud` (`static_cast<int>` truncation for the `int` ones) and `crosshairOffsetYPx` (its result is in logical px).
  - Every overlay that projects world points and draws with ImGui gets the logical viewport as its `viewport_w/h`; `worldToScreen` is linear in the viewport, so the result is logical. In 3D: `drawNameplate3d`, `drawKnowledgeMarker3d`, `drawFlagMarker3d`, `drawAttachIndicator3d`, `drawDebugVectors3d`, `drawSpawnMarker3d`, `drawOverviewSymbols3d`, `drawSpawnMarkerRings`, `drawMapSelectPreviewOverlay`.
  - Pixel inputs drawn by ImGui are divided by `m_ui.scale`: the side-view hit marker at `s.mouse_x/y`, the 2D `drawSpawnMarkers`, `drawDebugVectors` and spawn drag arrow.
  - main.cpp passes `static_cast<int>(ui.width)`, `static_cast<int>(ui.height)` instead of `window_width, window_height` to `drawConnectingBox`, `drawFunnelPanel`, `drawJoinPrompt`, `drawTutorialPanel`, `drawKeyPickerPanel`, `drawTutorialNameDialog`, `drawTutorialPopup` and the spawn-button position (line 1753). The scene viewer does the same with `script.width/height`.
  - The coder greps `render/` and `app/` for every `ImDrawList`/`SetNextWindowPos` use whose coordinates come from a projection, `m_width/m_height`, `window_width/height` or SDL mouse state, and converts it. Each changed function's Doxygen says its size arguments are the logical viewport (`render/ui_scale.hpp`).
- Map-select framing: `makeMapSelectCamera` and `makeBirdsEyeCamera` gain `float ui_scale` and reserve `k_funnel_dialog_reserved_width_px * ui_scale` drawable pixels for the dialog column (the column is logical, the camera is in pixels). Every caller passes `uiViewport(w, h).scale`.

### Layering

Bottom to top: world image; the ImGui background draw list (world-anchored marks, then the HUD layout); ImGui windows; the foreground draw list.
- Background, world marks first: nameplates, knowledge markers, CAPTURE/RETURN markers, debug vectors (3D and 2D), map-select overview symbols, spawn rings, preview and drag arrow (`hud_common.cpp` `drawSpawnMarkerScreen`, `drawSpawnDragArrow`; `renderer2d_impl.cpp` `drawSpawnMarkers`). The 3D `drawFrame` moves the debug-vector, nameplate/knowledge and flag-marker blocks above `drawHudLayout`.
- Background after them: everything `drawHudLayout` draws (all 22 `hud.cpp` calls become `GetBackgroundDrawList()`), then the attach indicator.
- Foreground (unchanged, over windows): `drawHitMarker`, `drawScoreboard`, `drawMatchHud`, and main.cpp's time-scale, replay, loadout-notice and kill-cam labels and spawn button.
- The ego's own nameplate is never drawn: delete the `if (s.view_mode != ViewMode::k_first && s.ego_has_body) drawNameplate3d(... s.ego_name ...)` block. The status box shows the same vitals (26-09-20-05 (f)).
- Decided, not changed: HUD elements draw over first-person models (26-09-12-01; `self_view` is the player's lever). A world label under a HUD element is covered by it (26-09-20-05 (c), (d) nameplate parts; 26-09-12-01 (b) CAPTURE over the kill feed).

### Fit and shipped layouts

- `fitHudLines`, three additions to the existing rules:
  1. In the `T`/`B` and `L`/`R` edge computations, an enabled `panel` that shares a non-empty `group` with an enabled `weapons` element counts with height `max(h, k_hud_weapons_max_rows * k_hud_row_pitch_px + 2 * k_hud_row_backdrop_margin_px)`, bottom edge fixed. That is the height `growWeaponsBackdropRect` reaches for the heavy.
  2. Centre column: when an enabled element named `score` exists, after chat's move its width shrinks (never grows) so its right edge is at most `score.x - g`. After the event log's move its width shrinks so its left edge is at least `score.x + score.w + g`, keeping its right edge. A resulting width below 32 leaves that element's width as moved (offset still applied) and appends "<name>: no room at <w>x<h>".
  3. The guarantee: for the shipped layout fitted at any viewport of at least 1280x720 (any aspect), and for the shipped layout unfitted at any such viewport, no two enabled sized elements sharing no group intersect. The weapons backdrop counts at its six-row height.
- `k_hud_weapons_max_rows = 6` in `hud_row_geometry.hpp`. Source: `k_inventory_slot_count` (melee, 4 weapon positions, arm = the heavy's full panel). `render/hud.cpp` `static_assert`s equality, the `k_hud_max_team` precedent (the leaf may not depend on `game`).
- `defaultHudLines()` and `configs/default.hud.cfg` carry the 1280x720-fitted lines. Only these five lines change:
  - `hud_element_7 = type=bar name=speed_l anchor=left offset=16,0 size=28,240 orientation=v stat=speed`
  - `hud_element_8 = type=bar name=speed_r anchor=right offset=-16,0 size=28,240 orientation=v stat=speed`
  - `hud_element_11 = type=chat name=chat anchor=top-left offset=60,212 size=344,240`
  - `hud_element_17 = type=compass name=compass anchor=bottom offset=0,-16 size=784,36 bg=#00000070 border=1 team_border=1 team_bg=1`
  - `hud_element_19 = type=eventlog name=eventlog anchor=top-right offset=-60,88 size=344,360`

  Derivation at 1280x720: T = minimap bottom 196, B = six-row weapons backdrop top 496, cy 360, so the bars are `2*min(164,136) - 32 = 240`. L = 202, R = 1048, so the compass is `2*min(438,408) - 32 = 784`. Chat runs from 44+16 = 60 to 420-16 = 404, width 344. The event log runs from 1236-16 = 1220 left to 860+16 = 876, width 344. The coder confirms by running `fitHudLines` on the old lines at 1280x720 with the new rules; if a number differs, the function is wrong, not the plan.
- `config/game_config.hpp` schema seed: `hud_element_10` (chat) and `hud_element_18` (event log) take the two lines above verbatim (the "one number in three places" of 26-09-15-01 (a)). The rest of that seed is unchanged.
- Spectator bars, in both `configs/default.hud.cfg` and `game_config.hpp`:
  - `spectator_element_7 = type=bar name=health anchor=top offset=-140,76 size=100,10 stat=health`
  - `spectator_element_8 = type=bar name=shield anchor=top offset=0,76 size=100,10 stat=shield`
  - `spectator_element_9 = type=bar name=energy anchor=top offset=140,76 size=100,10 stat=energy`

  At 1280x720 they sit at y 76..86, x 450..830: under the score (y 12..52), left of the event log (x 848..), above the follow banner (centre y 206). Engineering choice: the top band is the part of a follow view the followed suit never occupies.
- Browser HUD preview (`serve/config_server.cpp`): `const k_hud_ref_w = 1280, k_hud_ref_h = 720;`, and the HUD tab help text gains one sentence: "Coordinates are logical pixels of a 1280x720 screen; the game scales them to the window."

### Drawing rules (in `render:hud`, documented in `drawHudLayout`'s Doxygen)

- A horizontal bar with `label=1` draws its name only when `hudBarNameFits(rect.w, name_w, value_w)` (widths measured at their caption/value fonts). The value always draws.
- The event-log plate is `eventLogPlateRect(rect, line widths, e.font_px)`. Line `i`'s text has its right edge at `plate.x + plate.w - k_event_log_plate_pad_x_px` and its top at `rect.y + i * (e.font_px + k_event_log_line_gap_px) + k_event_log_line_gap_px / 2`. The clip rect stays `rect`.
- Announcement lines are clipped (`PushClipRect`) to `[score.x, score.x + score.w]` of the first enabled `score` element of `hud_state.layout`, resolved at the same viewport, full height; no clip without one.
- Numbers (engineering choices, logical px): caption minimum gap 4; plate horizontal pad 6; line gap 6 (today's `font_px + 6` pitch, now named), split 3/3 above and below each line.

### Join prompt

`ui::JoinPromptPlacement` and `ui::joinPromptPlacement` are removed (and their tests). `render::drawJoinPrompt` always uses the top-right dialog column under the Loadout panel; the confirm button rule is unchanged. `k_join_prompt_centre_gap_px` is removed from `view_tuning.hpp`.

### Setup

`k_setup_min_width = 1280`, `k_setup_min_height = 720` (maxima unchanged). `applyDisplaySetup` fits at `uiViewport(width, height)`. `setupDisplay` answers out-of-range sizes with `400 Bad Request` and body `k_setup_display_range_text`. Malformed bodies keep "bad setup".

### Feed timing

`ui/feed_timing.hpp`: `k_feed_line_hold_s = 12.0`, `k_feed_line_fade_s = 3.0` (today's values). The chat line alpha (`session_derivations.cpp`) and `eventLogAlpha` read them. Removed: `ui::k_chat_line_hold_s/fade_s`, `ui::k_event_log_hold_s/fade_s`, and `render/view_tuning.hpp`'s `k_chat_line_hold_s`, `k_chat_line_fade_s`, `k_chat_panel_width_px` (no reader). `scoreClockText`'s `\detail` line about a copy is deleted.

### Public API sketch

```cpp
// src/unbound/render/ui_scale.hpp  (render:ui_scale, no deps)
namespace unbound::render {

/// \brief Width of the reference screen the UI is authored on: HUD config numbers, menu and panel
///   sizes and font sizes are logical pixels of a viewport at least this wide.
inline constexpr float k_ui_reference_width = 1280.0f;
/// \brief Height of the reference screen (see k_ui_reference_width).
inline constexpr float k_ui_reference_height = 720.0f;
/// \brief The UI scale moves in steps of this size.
inline constexpr float k_ui_scale_step = 0.25f;

/// \brief The logical viewport every ImGui surface is laid out in, and its scale to pixels.
struct UiViewport {
    float width = k_ui_reference_width;    ///< logical px
    float height = k_ui_reference_height;  ///< logical px
    float scale = 1.0f;                    ///< drawable pixels per logical px
};

/// \brief The UI viewport of a `pixel_width` x `pixel_height` drawable.
/// \detail `scale = k_ui_scale_step * max(1, min(pixel_width / 320, pixel_height / 180))` in
///   integer division: the largest multiple of the step not above
///   `min(pixel_width / k_ui_reference_width, pixel_height / k_ui_reference_height)`, at least one
///   step. `width` is the smallest float with `static_cast<int>(width * scale) == pixel_width`
///   and `width >= pixel_width / scale`, likewise `height`. So for every drawable of at least
///   320x180, `width >= k_ui_reference_width` and `height >= k_ui_reference_height`. Below that the
///   scale stays one step and the logical size may be smaller. `scale` never decreases when
///   either argument grows. Pure.
/// \pre pixel_width > 0 && pixel_height > 0 (otherwise undefined).
[[nodiscard]] UiViewport uiViewport(int pixel_width, int pixel_height);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/imgui_ui_scale.hpp  (render:imgui_ui_scale)
namespace unbound::render {

/// \brief Points the coming ImGui frame at `ui`: `io.DisplaySize = {ui.width, ui.height}`,
///   `io.DisplayFramebufferScale = {ui.scale, ui.scale}`. ImGui then lays out in logical px,
///   bakes fonts at `ui.scale` and the renderer backends scale geometry to the drawable.
/// \pre An ImGui context exists; called after the platform backend's NewFrame (which overwrites
///   both fields) and before ImGui::NewFrame; ui.scale > 0.
void applyUiViewport(UiViewport const& ui);

/// \brief Makes ImGui's scalable default font (AddFontDefaultVector, 13 px) the context's font
///   and sets `style.FontSizeBase` to 13, so `ImGui::GetFontSize()` is 13 logical px.
/// \pre An ImGui context exists, no font was added and no frame has started.
void installUiFont();

}  // namespace unbound::render
```

```cpp
// src/unbound/app/frame_pump.hpp  (additions)
/// \brief `event` with every mouse position it carries divided by `ui_scale`: `motion.x/y`,
///   `button.x/y`, `wheel.mouse_x/mouse_y`. Every other field and every other event type
///   (keys, text, window, ...) is unchanged; `motion.xrel/yrel` are unchanged. What main
///   forwards to ImGui_ImplSDL3_ProcessEvent, so ImGui reads logical coordinates. Pure.
/// \pre ui_scale > 0.
[[nodiscard]] SDL_Event uiScaledMouseEvent(SDL_Event const& event, float ui_scale);

// pumpFrame's \brief: "the ImGui display size ..." becomes "display_width/display_height and
// ui_scale from render::uiViewport of the window's drawable size in pixels
// (SDL_GetWindowSizeInPixels)".
```

```cpp
// src/unbound/shell/frame_inputs.hpp  (FrameInputs)
float display_width = 0.0F;   ///< render::uiViewport(drawable size).width: the logical UI width
float display_height = 0.0F;  ///< render::uiViewport(drawable size).height: the logical UI height
float ui_scale = 1.0F;        ///< render::uiViewport(drawable size).scale: window px per logical px
```

```cpp
// src/unbound/shell/frame_assembly.hpp  (updateHudPointer \detail, replaced sentence)
///   A press is hit-tested (render::spectatorHudHit) against the active layout at
///   `in.display_width` x `in.display_height` (each side at least 1 px) at the press position
///   divided by `in.ui_scale` (presses and `mouse_x` are window pixels, the layout is logical);
///   a scrub or speed-bar drag reads `mouse_x / in.ui_scale` the same way.
```

```cpp
// src/unbound/render/hud_row_geometry.hpp  (additions)
/// \brief Rows a full weapons panel shows: melee, the four weapon positions and the arm row
///   (the heavy's loadout); equal to game/loadout.hpp's k_inventory_slot_count (render/hud.cpp
///   static_asserts it; this leaf may not depend on `game`).
inline constexpr std::size_t k_hud_weapons_max_rows = 6;
/// \brief The least horizontal gap, in logical px, between a bar's name and its value on the
///   caption row.
inline constexpr float k_hud_row_caption_min_gap_px = 4.0f;

/// \brief Whether a horizontal bar `bar_w` wide shows its name: true when
///   `name_w + k_hud_row_caption_min_gap_px + value_w <= bar_w`, or, with `value_w == 0` (no
///   value text), when `name_w <= bar_w`. Pure.
/// \pre bar_w >= 0 && name_w >= 0 && value_w >= 0.
[[nodiscard]] constexpr bool hudBarNameFits(float bar_w, float name_w, float value_w);
```

```cpp
// src/unbound/render/hud_layout.hpp  (additions and changed contracts)

/// \brief Horizontal padding, logical px, between the event log's plate edge and its widest line.
inline constexpr float k_event_log_plate_pad_x_px = 6.0f;
/// \brief Vertical gap, logical px, added to `font_px` per event-log line (half above, half below
///   the text).
inline constexpr float k_event_log_line_gap_px = 6.0f;

/// \brief The event log's backing plate inside its element rect `rect` for lines of the given
///   rendered widths at `font_px`.
/// \detail No lines: `{rect.x + rect.w, rect.y, 0, 0}`. Otherwise, with n lines and widest line
///   W: `w = min(rect.w, W + 2 * k_event_log_plate_pad_x_px)`, `h = min(rect.h, n * (font_px +
///   k_event_log_line_gap_px))`, `x = rect.x + rect.w - w` (right edges flush), `y = rect.y`.
///   The plate never leaves `rect`. Pure.
/// \pre font_px > 0; every width >= 0.
[[nodiscard]] HudRect eventLogPlateRect(HudRect const& rect, std::span<float const> line_widths,
                                        float font_px);

/// fitHudLines: `viewport_w`/`viewport_h` are the LOGICAL viewport (render/ui_scale.hpp's
///   uiViewport of the screen); the existing rules stay, with these changes:
///   - In every edge computation (L, R, T, B), an enabled `panel` that shares a non-empty
///     `group` with an enabled `weapons` element counts with height `max(h,
///     k_hud_weapons_max_rows * k_hud_row_pitch_px + 2 * k_hud_row_backdrop_margin_px)`, its
///     bottom edge fixed.
///   - Centre column: with an enabled element named `score` (rect S), after chat's move its
///     width becomes `min(w, S.x - g - chat.x)`, and after the event log's move its width
///     becomes `min(w, eventlog.x + eventlog.w - (S.x + S.w + g))`, keeping its right edge (its
///     offset_x unchanged by this step). A width this step would make below 32 leaves that
///     width unchanged and appends "<name>: no room at <w>x<h>". Without `score` neither width
///     changes.
///   - Guarantee: for the layout of the shipped configs/default.hud.cfg, fitted at any viewport
///     of at least 1280x720 (any aspect), and also unfitted at any such viewport, no two enabled
///     sized elements that share no group intersect, with every weapons backdrop panel taken at
///     the height of the first rule.

/// defaultHudLines: the 64 lines of configs/default.hud.cfg (pinned line for line): the same 19
///   named elements as now, already fitted at 1280x720, so
///   `fitHudLines(defaultHudLines(), 1280, 720).lines == defaultHudLines()` with no warnings.
///   The \detail's 1920x1080/1280x720 eventlog paragraph is replaced by this sentence.
```

```cpp
// src/unbound/render/hud.hpp  (drawHudLayout)
/// Signature: void drawHudLayout(HudState const& hud_state, ColorPalette const& palette,
///                               float viewport_w, float viewport_h);
/// \detail additions:
///   - `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp); every rect,
///     offset and font size is in its logical px.
///   - Everything draws into ImGui's BACKGROUND draw list, so every ImGui window (menus, panels,
///     chat, prompts) covers the HUD; the backend draws its world-anchored marks into the same
///     list first, so the HUD covers them.
///   - A horizontal `bar` with `label` draws its name only when render::hudBarNameFits(rect.w,
///     name width at k_hud_row_caption_font_px, value width at k_hud_row_value_font_px, 0 when
///     the value text is empty); the value always draws.
///   - `eventlog` plates render::eventLogPlateRect(rect, the shown lines' widths, font_px);
///     line i is right-aligned k_event_log_plate_pad_x_px inside the plate, its top at
///     rect.y + i * (font_px + k_event_log_line_gap_px) + k_event_log_line_gap_px / 2.
///   - `announce` lines are clipped horizontally to the x-extent of the first enabled `score`
///     element of the layout (resolveHudRect at the same viewport), not clipped without one.
/// \pre viewport_w > 0 && viewport_h > 0.
```

```cpp
// src/unbound/render/view_cameras.hpp and render/renderer.hpp
/// makeMapSelectCamera(GameMap const& map, int window_height, float ui_scale,
///                     std::optional<int> window_width = std::nullopt);
/// makeBirdsEyeCamera(GameMap const& map, int window_width, int window_height, float ui_scale);
/// \detail (both): the reserved dialog column is `k_funnel_dialog_reserved_width_px * ui_scale`
///   drawable pixels (the column is laid out in logical px); with ui_scale 1 the result equals
///   today's.
/// \pre ui_scale > 0.
```

```cpp
// src/unbound/serve/first_start.hpp
inline constexpr int k_setup_min_width = 1280;   ///< = k_ui_reference_width
inline constexpr int k_setup_min_height = 720;   ///< = k_ui_reference_height
/// \brief The body of POST /setup/display's 400 reply for a size outside the accepted range.
inline constexpr char const* k_setup_display_range_text =
    "the display must be between 1280x720 and 7680x4320\n";
/// applyDisplaySetup \detail: "The hud_element_1..64 fields are replaced by fitHudLines(their
///   current values, uiViewport(width, height).width, uiViewport(width, height).height).lines."
```

```cpp
// src/unbound/ui/feed_timing.hpp  (ui:feed_timing)
/// \brief How long a chat or event-log line stays fully opaque after it arrives, in seconds.
inline constexpr double k_feed_line_hold_s = 12.0;
/// \brief How long a chat or event-log line then takes to fade to nothing, in seconds.
inline constexpr double k_feed_line_fade_s = 3.0;
// eventLogAlpha's and the chat line alpha's \detail name these two instead of their own copies.
```

```cpp
// src/unbound/render/hud_common.hpp  (drawJoinPrompt \brief, replaced)
/// \brief Draws the join prompt in the top-right dialog column: right edge `window_width -
///   k_loadout_panel_margin_px`, top `column_anchor_top_y`, width k_funnel_dialog_width_px, and,
///   when `confirm.show`, a full-width button labelled `confirm.label` under the text, disabled
///   unless `confirm.enabled`, calling `confirm.on_click`. `window_width`/`window_height` are the
///   logical UI viewport.
```

## Acceptance criteria

1. `uiViewport` meets its contract. For every 16:9 drawable from 1280x720 to 3840x2160 the logical viewport is exactly 1280x720 at scales 1, 1.25, 1.5, 2 and 3.
2. At 1280x720 the client and every scene-viewer shot look as they do on `main`, except the deliberate changes: vector font, fitted default lines, spectator bars, plates, layering, own nameplate, prompt column.
3. At 1920x1080 a scene-viewer shot (`--hud default`, any `--menu`) is the 1280x720 shot of the same scene scaled 1.5x: same proportions, crisp text, the loadout window and config menu the same fraction of the screen.
4. Clicks land where they are drawn at scales 1, 1.25 and 1.5: menu buttons and combos, loadout screen, chat input, Loadout panel, spawn button, spectator list rows, timeline and speed dial.
5. With the shipped layout at every logical viewport of at least 1280x720 (720p, 900p, 1080p, 1440p, 1280x1024, 2560x1080, 1152x864 in a config edit), for each suit including the heavy's six-row panel, no two enabled sized player-HUD elements outside a shared group intersect. The announcement lines stay inside the score column. This holds fitted and unfitted.
6. With the shipped spectator layout at 1280x720 and 1920x1080, no two enabled sized elements intersect, and the three bars lie under the score element and above `viewport_h / 4`.
7. The map-select Loadout panel, config menu, loadout screen and tutorial popups cover every HUD element; `ms`/`fps` never print over a window.
8. World-anchored marks never draw over a HUD element or window. The ego's own nameplate never draws, in any view.
9. A user-authored horizontal bar too narrow for its name and value shows the value only.
10. The event-log plate hugs its lines (right-aligned, padded, as wide as the widest line) and never exceeds its element rect.
11. Every join prompt (team, loadout, spawn, refusals, spectating) draws in the right-hand column; none at the window centre.
12. The setup wizard refuses a display smaller than 1280x720 with `k_setup_display_range_text`. A 1920x1080 setup writes the same `hud_element_*` lines as a 1280x720 setup.
13. The browser HUD preview draws the default layout's boxes in a 1280x720 reference frame.
14. Exactly one definition of the feed hold and fade times exists (`ui/feed_timing.hpp`); `render/view_tuning.hpp` holds no chat constants; `scoreClockText`'s Doxygen names no copy.
15. The issue files and links are changed as listed in "Current state". `python3 scripts/check_docs_refs.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `tools/run_tests.sh` pass.

## Test contract

The tester works from the headers. What must not be tested: the exact pixel output of ImGui drawers; draw-list choice and order (no seam; screenshots and the art critic judge them); `GetFontSize`; the literal positions of individual default lines beyond the properties below; the values 12/3 of the feed constants (test relations through them); `k_hud_row_caption_min_gap_px`, `k_event_log_plate_pad_x_px` and `k_event_log_line_gap_px` beyond their use in the stated formulas.

- `uiViewport`:
  - Classes:
    - Exact multiples of the reference: `(k_ui_reference_width * n, k_ui_reference_height * n)` for n = 1, 2, 3 gives scale n and the reference size.
    - In-step multiples: 1600x900 is 1.25 and 1920x1080 is 1.5, both logical 1280x720.
    - Between steps: 1366x768 gives scale 1, logical 1366x768.
    - Taller or wider than 16:9: 1280x1024 gives 1, logical 1280x1024; 2560x1080 gives 1.5, logical width >= 1706.66.
    - Narrower: 1152x864 gives 0.75, logical 1536x1152.
    - Below reference: 640x360 gives 0.5; 320x180 gives 0.25, logical 1280x720.
    - Below the clamp: 100x100 gives scale `k_ui_scale_step`.
  - Properties over a sweep (every w in 320..3840 step 7, h in 180..2160 step 11):
    - `static_cast<int>(width * scale) == w` and the same for h.
    - `width >= k_ui_reference_width`, `height >= k_ui_reference_height`.
    - `scale` is a multiple of `k_ui_scale_step`, at most `min(w / k_ui_reference_width, h / k_ui_reference_height)` whenever that min is at least one step.
    - Monotonic in w and in h.
  - Precondition violations (0, negative): undefined, not tested.
- `uiScaledMouseEvent`:
  - Motion, button down/up and wheel events have their position fields divided by the scale. `xrel/yrel`, `which`, `button`, `clicks` and the wheel amounts are unchanged.
  - Key, text and window events come back byte-identical.
  - Scale 1 is the identity for every type.
  - Scale <= 0: undefined.
- `updateHudPointer`: with `FrameInputs` `display` 1280x720 and `ui_scale` 1.5, a press at 1.5 times a point inside a `player_list` row's logical rect follows that row's agent; the same press with `ui_scale` 1 does not when the unscaled point is outside every element. A scrub started that way issues `k_jump_to` at the fraction of `mouse_x / ui_scale`.
- `hudBarNameFits`:
  - The boundary `name_w + gap + value_w == bar_w` is true; one ulp wider is false.
  - `value_w == 0` ignores the gap.
  - Zero-width bar with a non-empty name: false.
- `eventLogPlateRect`:
  - No lines gives zero size at the top-right corner.
  - One short line gives width = line + 2 pad and height = font + gap.
  - Lines wider than the rect clamp to `rect.w`.
  - More lines than fit clamp to `rect.h`.
  - The right edge always equals `rect.x + rect.w`; the plate is always inside `rect`.
- `fitHudLines` (logical viewports):
  - Weapons-backdrop rule: a layout whose weapons panel is shorter than six rows fits the speed bars against the six-row top. That equals fitting the same layout with the panel authored at six rows.
  - Centre column: chat and event log end at least g outside `score`'s rect; never wider than their input width; without `score` the widths are unchanged; a column that leaves less than 32 keeps the width and warns once per element.
  - Idempotence at the same viewport; byte-identity of untouched and unparsable lines (existing classes stay).
  - Shipped-layout guarantee: for `defaultHudLines()` fitted and unfitted at 1280x720, 1366x768, 1280x1024, `uiViewport(2560,1080)` and `uiViewport(1152,864)`, no two enabled sized elements sharing no group intersect. The weapons panel is taken at the six-row height (computed from the documented constants), crosshair and content-sized elements are excluded.
- `defaultHudLines`: parses with no errors; `fitHudLines(defaultHudLines(), 1280, 720)` returns it unchanged with no warnings; `configs/default.hud.cfg` equality stays pinned.
- Spectator defaults (`configs/default.hud.cfg` spectator lines through `parseHudLayout`): at 1280x720, no two enabled sized elements intersect; the bars' rects lie below the `score` rect and above `viewport_h / 4`.
- `applyDisplaySetup`:
  - At 1920x1080 and 2560x1440 the `hud_element_*` fields equal those at 1280x720.
  - At 1280x1024 they equal `fitHudLines(lines, 1280, 1024)`.
  - Sizes below `k_setup_min_*` violate the precondition (not tested). `k_setup_min_width == k_ui_reference_width` and the same for the height.
- `POST /setup/display` (through the config server test seam the existing setup tests use): 1279x720 and 1280x719 get 400 with body `k_setup_display_range_text`; a malformed body gets "bad setup".
- `makeMapSelectCamera` / `makeBirdsEyeCamera`: the existing "whole map inside the usable width" property holds with usable width `window_w - k_funnel_dialog_reserved_width_px * ui_scale` for ui_scale 1, 1.5, 2; ui_scale 1 equals the old result.
- Feed timing: `eventLogAlpha(k_feed_line_hold_s) == 1`, half the fade gives 0.5, the end gives 0 (rewrite the existing test onto the new names); the chat line alpha follows the same schedule (one relation test through `session_derivations`).
- Join prompt: the removed `joinPromptPlacement` tests go; `joinPromptFor`/`spawnPickPromptFor` tests stay.
- Smoke scenario (entry points the app uses): `applyDisplaySetup(GameConfig{}, 1920, 1080, k_borderless, k_high)`, then `shell::buildHudState`'s parse of its hud lines (or `parseHudLayout` of them), then `resolveHudRect` of every enabled sized element at `uiViewport(1920, 1080)`. Assert no two rects sharing no group intersect for a heavy loadout (weapons panel at the six-row height), and that `spectatorHudHit` on the spectator layout at that viewport maps a press at `1.5 * (row centre)` to the row.

## Playtest steps

Start every step from a player set whose hud domain is `default`, or re-run the display step: a personal hud file fitted at 1080p before this change holds 1080p pixel numbers and now overflows. Take PrintScreen shots at each size.

- P-CFG-10 (rewritten) 720p: setup windowed 1280x720, low, simplified, skip; play local.
  - Correct: the compass sits between the status and weapons boxes; both speed bars run from below the minimap to above the boxes; chat (left), announcements (centre, under the score) and event log (right) stay in their own columns; with a heavy loadout the grown weapons panel clears the right speed bar.
  - Wrong: any overlap.
  - Over-corrected: chat or event log so narrow that a 30-character kill line wraps.
- P-CFG-11 (rewritten) 1080p: nameplate, "New player…", borderless 1920x1080, high.
  - Correct: the screen is the 720p screen scaled 1.5x, text crisp, not blurred.
  - Wrong: anything at a different relative place than at 720p, or 1 px lines that shimmer.
  - Judge: 1.5x looks too big for a competitive HUD, or right?
- P-HUD-11 (new) Odd sizes via `configs/<set>.graphics.cfg` (`window_mode = windowed`): 1600x900, 1366x768, 1280x1024, and 2560x1080 if the desktop allows.
  - Correct: no overlap; on 1280x1024 the bars keep their 720p length (no re-fit) and nothing touches.
  - Wrong: an element off screen or overlapping.
- P-HUD-12 (new) Clicks at scale: 1920x1080 and 1600x900.
  - Steps: open Escape, change a value with a drag and by click-to-type; open N, pick from a combo at the bottom of the left column; type in chat; on the map screen click a team, a loadout and Spawn Here.
  - Correct: every click hits the widget under the cursor.
  - Wrong: an offset that grows toward the bottom-right (the scale was applied twice or not at all).
- P-HUD-05 (rewritten) Event log: kill, flag grab, join, team pick, disconnect lines as before.
  - Correct: the plate hugs the lines, right-aligned, with equal padding above the first and below the last line; it never reaches the score column or the right speed bar at 1280 wide.
  - Wrong: plate wider than its longest line, text touching the plate edge.
- P-HUD-08 (unchanged wording, now one check): Keypad 2 notice centred, clear of score box, time-scale label and REC label; check at 720p only (1080p is the same picture).
- P-REP-06 (rewritten) Spectator HUD, 4v4 bots, F8: lists as before; click a row.
  - Correct: the followed player's health/shield/energy bars sit in a row just under the score bar, clear of the event log and the name banner, at 720p and 1080p.
  - Wrong: bars over the suit or touching the score or event log.
  - Judge: is the top too far from the eye in a fight?
- P-REP-08 (unchanged wording): name banner between crosshair and score bar; shots at 720p and 1080p must now be the same picture scaled.
- P-HUD-13 (new) Layering: on the map screen the Loadout panel hides `ms`/`fps`; with Escape open no HUD shows through; in third person (Z) no nameplate on your own suit, and the crosshair and laser are clear.
  - Correct: a remote nameplate near the top passes under the event log, not over it; a CAPTURE marker passes under the kill feed.
  - Wrong: any world label over a HUD element or window.
- P-HUD-14 (new) Join prompts: fresh join on `rolling_hills` CTF.
  - Correct: "CHOOSE YOUR TEAM", "CHOOSE YOUR LOADOUT" and "CHOOSE YOUR SPAWN POINT" all appear in the right column under the Loadout panel, never over the map or its spawn zones; at 1280x768 the east spawn circle of `slice_valley` is uncovered.
- P-HUD-15 (new) Narrow bar: add `type=bar name=tiny anchor=center offset=0,120 size=60,12 stat=health` to the hud file.
  - Correct: only the value shows on the caption row, never name over number.
- P-CFG-18 (new) Setup on a small display: windowed 1024x768 is not offered; with the browser at a 1024x768 screen, borderless answers "the display must be between 1280x720 and 7680x4320".

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `render:ui_scale` (`ui_scale.hpp/.cpp`, BUILD target, test target). No users yet.
2. `render:imgui_ui_scale` (`applyUiViewport`, `installUiFont`), its rule line, and `app::uiScaledMouseEvent` in `app:frame_pump` with its test. No users yet.
3. Switch the scale on, in one commit (half-applied, clicks and draws disagree):
   - backend rule lines, `beginFrame` calls, `installUiFont` in main and offscreen;
   - main forwards `uiScaledMouseEvent`;
   - `FrameInputs::ui_scale` with pump and `updateHudPointer`;
   - `drawHudLayout(float, float)`, logical sizes in both backends, main.cpp panels and the scene viewer (+ its rule line);
   - `ui_scale` on both map-select camera makers;
   - delete the 26-09-05-01 link.
4. Layering: background draw list for `hud.cpp`, `hud_overlays_3d.cpp`, the 3D/2D world marks and `hud_common`'s spawn marks; reorder the 3D `drawFrame`; remove the ego nameplate.
5. Fit and layouts:
   - `k_hud_weapons_max_rows` + `static_assert`; the `fitHudLines` rules;
   - `defaultHudLines` + `configs/default.hud.cfg` + `game_config.hpp` seed lines + spectator bars;
   - browser preview reference;
   - delete the 26-10-12-05 link; update `hud_layout_test`/`first_start_test` expectations that pin the old lines.
6. Setup: minima, logical fit in `applyDisplaySetup`, range reply, `serve -> render:ui_scale` rule line.
7. Drawing rules: `hudBarNameFits`, `eventLogPlateRect`, announce clip (delete the 26-09-26-00 link).
8. Join prompt column (delete the 26-09-13-03 link). Independent of 4-7.
9. `ui:feed_timing` dedupe and the `scoreClockText` Doxygen (delete the 26-09-15-11 link, move the 26-09-15-01 link). Independent of 1-8.
10. Issue files as listed in "Current state"; delete the 26-09-12-01 link last.

Parallel work: not with `PLAN-self-view-fidelity` on `render/renderer3d_impl.cpp` and the 26-09-12-01 link. If self-view lands first, step 10 also removes any 26-09-12-01 link it added; if this plan lands first, self-view's coder must not re-add one. Steps 8 and 9 touch files no other ready plan touches.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer decisions: 1280x720 reference, 0.25 step, setup minimum; `k_inventory_slot_count` for six rows; existing g = 16, 32 px floor, 12/3 s; engineering choices named in Design).
- [x] No new dependency edge violates MAP.md; no include cycle (new edges listed with their rule lines).
- [x] Simulation invariants in GUIDELINES.md hold (no sim, state, wire or time change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
