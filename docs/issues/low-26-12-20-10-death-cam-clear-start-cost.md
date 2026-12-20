# The death cam's cleared start takes up to 5.4 ms on ubd_skatepark

Area: presentation (death cam)
Where: `src/unbound/shell/follow_camera_pose.cpp` `deathCamClearStart`, called once per death from `stepShell`

The bounded search (top end down, obstacles gathered per span, the map's highest terrain precomputed) returns the line scan's start on every map; its worst default-map call is 5.4 ms on `ubd_skatepark` for a death at the centre (`ta_sun_star` 0.64 ms), over the 2 ms target for the death frame. Done when the skatepark centre death stays under 2 ms (for example a coarser first pass or a per-map obstacle index), or the developer accepts the 5.4 ms hitch.
