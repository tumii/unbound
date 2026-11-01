# The map-select veil stops in a hard line past the map edge

Area: render-3d, spawn funnel
Where: `src/unbound/render/renderer3d_impl.cpp`, `m_spawn_zones->render` veil on the map-select view

The grey veil quad ends about 1 km past the map edge. On `rolling_hills_1600x1600` that edge falls inside the screen: at 1280x720 stage team the page is `#3c3c42` at x=940 and `#14141e` at x=941, a vertical seam, with the stars dimmed left of it and full brightness right of it. This is the screen a fresh join lands on, where the veil is now always shown. The testbed map hides it and the 2D backend does not show it. High confidence in the viewer, medium in the game; art critic.

Done when the veil covers the whole screen on any map at any aspect ratio.
