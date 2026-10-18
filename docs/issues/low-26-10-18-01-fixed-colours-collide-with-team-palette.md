# Fixed presentation colours collide with the CORE/DEEP palette

Area: render-3d, hud
Where: overhead status bar (`render/hud_overlays_3d.cpp` shield overlay, `render/visuals.hpp` `k_shield_bar_color`); default structure grid colour; spawn-zone dimming on the map-select screen (`k_spawn_zone_foreign_dim`)

Colours that are not team roles now sit next to the team palette and read as team marks. Seen in scene-viewer shots at 720p. Done when each item below is fixed or decided by the developer.

- [ ] (a) The overhead health bar under the translucent blue shield overlay reads teal (#41A9A9 sampled), almost CORE's Glacial Teal effect, so DEEP agents wear a CORE-looking mark. `k_shield_bar_color` is out of the colour-role scheme on purpose; pick a bar colour that no team effect colour approaches.
- [ ] (b) The default yellow structure grid (arena and fixture maps) is close to DEEP's Molten Gold, so DEEP thrusters, shields, flags and HUD borders sit on a same-hue background. Related to team-owned buildings (issue 26-10-11-15).
- [ ] (c) On the map-select screen a foreign DEEP zone dims to mud brown (#5A471D), not a darker gold, and the unbound zone (no-team effect) reads near-black, like a hole.
