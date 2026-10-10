# Fix chase camera upslope collapse and weapon occlusion

Area: render-3d
Where: chase camera; third-person camera

Third-person chase camera behaviour. Done when each item below is fixed.

- [ ] (a) [chase camera] The third-person chase camera collapses to ~1 m against an upslope behind the agent (`slice_wars2/hill_nw/14200.png`); pre-existing. Smooth/clamp the collision pull-in.
- [ ] (b) [third-person camera] The default third-person camera (directly behind) hides the held weapon and its muzzle flash behind the head and back stack. Offset the camera or fade the occluders.
