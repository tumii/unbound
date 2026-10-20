# Shield overlay in the effect colour blends with the health fill

Area: render-3d, render-2d, hud
Where: `src/unbound/render/hud_overlays_3d.cpp` `drawNameplate3d`; `src/unbound/render/renderer.cpp` `drawCapsuleStatusBars`, `drawHealthShieldBar`; `render/visuals.hpp` `k_shield_bar_overlay_alpha`

The translucent shield overlay over an agent's health bar takes the owner's effect colour at alpha 130. Over the green health fill a full shield reads as one blended colour (DEEP gold over green reads lime, CORE teal over green reads teal-green), so shield and health are not told apart at a glance. A team or override with a green effect colour (team 4, 89,217,115) makes the overlay vanish into the health fill. Seen in scene-viewer shots at 1280x720 and 1920x1080; no shot yet shows a partial shield.
Done when shield and health read as two quantities on every team colour and under any player colour override (e.g. a separate shield strip, an outline, or a fixed shield hue), confirmed with partial-shield shots.
