# The first-person viewmodel pops in at the death cam's hand-off

Area: render (viewmodel), presentation (death cam)
Where: `src/unbound/shell/shell.cpp` (death-cam end, `k_death_cam_ego_ns`); the first-person viewmodel draw

When the descent reaches first person on the held body, the gun and hands appear in one frame instead of easing in (art critic on the death-cam descent, scene viewer `--death-cam` batch). Done when the viewmodel fades or slides in over the last part of the descent, or the developer accepts the pop.
