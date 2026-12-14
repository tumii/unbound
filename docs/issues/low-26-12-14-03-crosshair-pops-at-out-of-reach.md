# The ballistic crosshair pops when the X appears

Area: render-3d, hud
Where: `src/unbound/render/renderer_api.hpp` (`crosshair_launch_elevation_rad`, `crosshair_out_of_reach`)

In video 08's `c3b_pov` (a light sweeping the guided grenade launcher's aim off the bridge, first person) the whole crosshair shaft jumps 25 px up (top 426 → 401 at 1536x1080) for three frames as the X replaces the centre tick at raw 5000–5033, then settles at 429, 3 px below where it was (art critic). The pop lands on the one frame the lesson needs clean.
Done when the switch from tick to X moves the crosshair by at most 1 px, judged on `c3b_pov` frames 298–304.
