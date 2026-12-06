# A capture with the HUD off still draws the spectator strip and world markers

Area: render-hud, capture
Where: `src/unbound/render/hud_common.cpp` the "Match" window's `match.spectating` branch ("spectating | up next: <name>"); `src/unbound/render/renderer3d_impl.cpp` `drawFlagMarker3d` (red "CAPTURE" tag with corner brackets on a flag carrier) and the name plates and health bars above agents

`--capture-hud no` (and the `video` set) removes the HUD elements but not the "spectating | up next: tumi" strip at top centre, which sits on every frame of a replay capture (about 254x36 px at 1080p), nor the world-space name plate and health bar of a followed or nearby agent, nor the "CAPTURE" tag and brackets on the flag carrier. `clip_edit` has no crop, so a clean "picture only" video cannot be made. Seen in the advent video 2 sections (art critic, frames of `generated/advent/02/gameplay.mp4`).
Done when a capture with HUD set `no` draws none of them (or the capture flags say which of them stay and why).
