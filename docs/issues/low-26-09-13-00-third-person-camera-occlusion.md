# Fix chase camera upslope collapse and weapon occlusion

Area: render-3d
Where: chase camera; third-person camera

Third-person chase camera behaviour. Done when each item below is fixed.

- [ ] (a) [chase camera] The third-person chase camera collapses to ~1 m against an upslope behind the agent (`slice_wars2/hill_nw/14200.png`); pre-existing. Smooth/clamp the collision pull-in.
- [ ] (b) [third-person camera] The default third-person camera (directly behind) hides the held weapon and its muzzle flash behind the head and back stack. Offset the camera or fade the occluders.
- [ ] (c) [third-person camera] Pulled-in framing: backed against a wall in port 1 the boom stops at the pivot above the head and the level view loses the whole suit, leaving only a flat weapon block in the lower frame (`generated/sv/camera-boom/testbed_y90_p1`, `cave_border_y0_p1`); with the camera inside the suit the hidden body leaves the arm and weapon filling half the screen (`tutorial_y315_p3_hd`). Frame head and shoulders when pulled in, or hide attached parts near the camera.
