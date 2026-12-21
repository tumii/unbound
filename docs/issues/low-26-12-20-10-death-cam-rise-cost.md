# The death cam's rise path takes up to 7.4 ms on ubd_skatepark

Area: presentation (death cam)
Where: `src/unbound/shell/follow_camera_pose.cpp` `deathCamRise`, called once per death from `stepShell`

The terrain-only path build's worst default-map call is 7.4 ms on `ubd_skatepark` (every worst case is a start inside terrain, which walks the line toward the top view); `ubd_rabbit_hole` 1.0 ms, every other map under 0.7 ms; over the 2 ms target for the death frame. Done when every default map stays under 2 ms (for example a coarser first pass for the buried start), or the developer accepts the hitch.