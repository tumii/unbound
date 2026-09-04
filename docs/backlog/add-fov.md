ego view in 3d update:
- there shall be an option to set the field of view (fov); min, default and max value
- best implement as a slider with three bars (so there is always a minimal one a maximal one and the last one (all may coincide, still you could query 3 values)) -- hard limits 20-120
- we start with couple vertical and horizontal fov and default to 90 degree
- add option for increase fov and decrease fov (zoom in and out) and a time-to-reach target fov (min 0 = instant, default 100 ms)
- rebind default weapon up/down from mousewheel => this also re-enables zooming in 2d mode with mousewheel
- 3d view shall get target fov from key handler and time to get there.
- 3d view then implements the smooth fov transition
