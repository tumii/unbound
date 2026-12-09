# A flying grapple hook is drawn at whole-tick positions

Area: animation, render
Where: `src/unbound/animation/sub_tick.hpp` `subTickPoseState` (only a retracting grapple's timer advances by `ahead`); the hook's flight pose

Scene viewer, light, `--arm-item grapple --camera side --distance 8000 --do look:0,-15@0 --do throw@1000`, shots every 5 ms from 1490: each off-tick shot repeats the shot before it (1490 = 1495, 1500 = 1505) while the hook flies. A retracting cord moves every shot. In a slowed capture the flying hook stutters as discs did.
Done when a flying hook moves at every sub-tick shot.

Note: `buildFrameScene` (shell/frame_scene.cpp) already moves a flying hook's `anchor` by `hook_velocity * (agent_frac - 1) * k_physics_tick`, and the game passes `agent_frac == pose_frac`. Advancing the anchor by `ahead` in `subTickPoseState` as well would move the drawn hook twice per tick in the game; find first why the capture's off-tick shots do not move it (the capture feed's sub-tick fraction, or a draw path that bypasses the blended anchor).
