# The death cam's cleared start is unmeasured on large maps

Area: presentation (death cam)
Where: `src/unbound/shell/follow_camera_pose.cpp` `deathCamClearStart`, called once per death from `stepShell`

The start is tested every 250 mm along the whole line to the top view (about 1000 samples for a 250 m line), each sample checking 15 points against every structure in the line's bounding box, on the shell thread in the death frame. On a map with many fitted interior primitives this may cost tens of milliseconds, a hitch on every death. Done when one call is timed on the map with the most structures for a death at a far corner, and either stays under 2 ms or the sampling is bounded (coarse step first, gather obstacles per span).
