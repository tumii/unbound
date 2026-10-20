# Nameplates: dark colours illegible, drawn through bodies

Area: render-3d, hud
Where: `src/unbound/render/hud_overlays_3d.cpp` `drawNameplate3d`; the nameplate loop in `src/unbound/render/renderer3d_impl.cpp`

Seen in scene-viewer shots at 1280x720. Done when a nameplate stays legible in any player colour and does not draw over a body in front of its owner.

- [ ] (a) The name is drawn in the agent's player colour with no outline or backing, so a dark colour (e.g. `2244FF`) is barely legible on the dark grid; a player override (every enemy red, any dark colour) would lose names in competitive mode.
- [ ] (b) Nameplates are not occluded: an agent hidden behind another still draws its name and health bar over the front agent's chest and visor.
- [ ] (c) A near enemy's name and bar run through a farther enemy's knowledge corner marker (and lasers cross both), since names, bars and corners all draw unoccluded in screen space.
