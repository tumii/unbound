# Resolve first-person viewmodel overlaps with HUD widgets

Area: hud/ui
Where: render first-person weapon model; keymap widget; render/hud.cpp; first-person viewmodels

One unit of work: resolve first-person viewmodel overlaps with HUD widgets. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **First-person weapon model runs under keymap widget**: In first person the weapon model runs under the keymap widget (seen with the chaingun). Re-layout one of them.
- [ ] (b) **HUD panels do not scale; first-person models cover HUD**: HUD panels keep one pixel size from 720p to 1080p; the heavy's first-person mortar model covers the top-left under the minimap; the disc launcher viewmodel sits behind the key hints; the world-space CAPTURE label draws over the kill feed.
