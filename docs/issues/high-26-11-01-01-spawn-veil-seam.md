# The map-select veil stops in a hard line past the map edge

Area: render-3d, spawn funnel
Where: `src/unbound/render/renderer3d_impl.cpp`, `m_spawn_zones->render` veil on the map-select view

The grey veil quad ends about 1 km past the map edge. On `rolling_hills_1600x1600` that edge falls inside the screen: at 1280x720 stage team the page is `#3c3c42` at x=940 and `#14141e` at x=941, a vertical seam, with the stars dimmed left of it and full brightness right of it. This is the screen a fresh join lands on, where the veil is now always shown. The testbed map hides it and the 2D backend does not show it. High confidence in the viewer, medium in the game; art critic.

Without the star field in map select, the seam is the most visible flaw there: at 1920x1080 on `raindance_t1` a vertical brightness step at x ≈ 1682 runs through the right-hand panel and the Settings button; `katabatic_t2` shows a 28 px strip (20,20,30) against the veil (35,35,43) on the left edge, `katabatic_ta` at 1280x720 dark bands at x 0..114 and 814..940.

Done when the veil covers the whole screen on any map at any aspect ratio.
