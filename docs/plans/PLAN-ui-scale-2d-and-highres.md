# PLAN-ui-scale-2d-and-highres: the 2D backend's broken HUD, its crosshair, and UI size at high resolutions

Status: draft (cluster from the 10-28 playtest; needs its own planning session, starts with a repro)
Pair: normal (expected)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "tutorial 2d hud broken (same on linux)", "2d: crosshair is not drawn at mouse but in screen center", "font and borders/hp bars are too large/thick on higher resolutions (we did test a lot in windowed smaller resolutions, there it was fine)"
Concept sources: guidance/unbound - hud.csv (to quote in the session); STATUS "HUD, menus, UI" UI scale bullet.
Owner of the plan: planner + developer.

## Goal (draft)

The 2D backend draws its ImGui HUD and popups correctly again, its crosshair sits on the mouse aim point, and the HUD's fonts, borders and bars keep a sensible size on 1440p and 4K displays instead of growing with the full UI scale.

## Facts found in planning

- The developer's description of the tutorial's 2D HUD: boxes drawn but empty, boxes off-centre, popups with no content that still react to Enter; he suspects the refactor to the 720p logical baseline and font scaling.
- The tutorial starts in the 2D backend (`render_mode` swap; `Phase::k_view_3d` "Press {toggle_view}: 3D view" hot-swaps to 3D, `app/main.cpp` ~1120 `pending_backend_swap`). The swap destroys and recreates the ImGui renderer backend while the ImGui context survives.
- `render/imgui_ui_scale.cpp`: `applyUiViewport` sets `io.DisplaySize` to the logical viewport and `io.DisplayFramebufferScale = (s, s)`; `installUiFont` adds the 13 px vector font. The 2D backend (`render/renderer2d_impl.cpp`) uses `ImGui_ImplSDLRenderer3` and calls `applyUiViewport` in `beginFrame`. ImGui is 1.92.8 (dynamic font atlas, `ImTextureData`). Suspects: font texture not recreated after the swap, or `FramebufferScale` handled differently by the SDL_Renderer backend.
- 2D crosshair: `renderer2d_impl.cpp` ~184 sets `crosshair_hud` but the `crosshair` element draws at its layout anchor (viewport centre, `render/hud.cpp` `drawCrosshairElement`); the 2D aim is the mouse, the hit marker already draws at `s.mouse_x / m_ui.scale`. A crosshair anchor override in `HudState` (like `crosshair_offset_y_px`) filled by the 2D backend is the likely fix.
- UI scale (`render/ui_scale.hpp`): `s = min(w/1280, h/720)` in 0.25 steps, so 1440p is 2x and 4K 3x of the 720p layout; line thicknesses and bars scale with it.
- Related open issues: 26-09-12-00 (crosshair rasterisation, placement, gate), 26-09-03-02 (HUD layout postponed work), 26-10-25-00 (config menu live tag overlaps).

## Open questions

- Repro first: screenshots of the tutorial's 2D section at 1280x720 and 1920x1080 on Linux, from a fresh start and after a 3D -> 2D swap.
- High-res sizing: what should grow sub-linearly (fonts, line thickness, bar height), and at which curve (cap at 1.5x, or sqrt of the scale above 1.5x)? Every acceptance criterion must hold at 720p and 1080p, plus 1440p and 4K for this cluster.
- Does the 3D side view (`ViewMode::k_side`) need the mouse crosshair as well, or only the 2D backend?
