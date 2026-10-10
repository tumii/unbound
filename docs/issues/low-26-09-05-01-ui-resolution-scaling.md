# Scale HUD, ImGui fonts and menus with resolution

Area: hud/ui
Where: HUD elements; src/unbound/app/loadout_screen.cpp; ImGui font setup; menu UI (ImGui)

One unit of work: scale HUD, ImGui fonts and menus with resolution. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **HUD elements are absolute pixels (9 px keycap names at the legibility floor at 1080p)**: HUD elements are absolute pixels: at 1920x1080 the 9 px keycap key names sit at the legibility floor, HUD panels keep their 720p pixel size while the hurt ring scales, the HUD minimap corner is byte-identical at 1280x720 and 1920x1080 because the HUD font does not scale, and glyphs are relatively smaller. Scale HUD elements with the render height.
- [ ] (b) **Loadout window capped at 900 px with 13 px font at every resolution**: At 1080p two thirds of both columns are empty (window capped at 900 px, 13 px font at every resolution). No DPI scale exists anywhere; scale the window and font with resolution (see the absolute-pixel HUD item).
- [ ] (c) **ImGui text does not scale with resolution (13 px glyphs at 1080p)**: ImGui text does not scale with resolution: 13 px glyphs at 1080p for a 78-character sentence. Same root as the absolute-pixel HUD item; add a UI scale.
- [ ] (d) **Menu UI does not scale with resolution**: Menu UI keeps the same pixel size at 1080p as at 720p; scale fonts and widgets with the window.
