# Fix aim and pick raymarch (layer 0, lag, double march)

Area: render-3d
Where: render3d/heightfield_pick.cpp:intersectRayWithHeightfield; m_last_aim, drawFrame, crosshairPick; crosshairPick, sampleGround

The crosshair/map-select pick over the heightfield (heightfield_pick, crosshairPick, m_last_aim). Done when each item below is fixed.

- [ ] (a) [render3d/heightfield_pick.cpp:intersectRayWithHeightfield] `intersectRayWithHeightfield` raymarches layer 0 only: a crosshair or map-select ray passes through a cave ceiling and lands on the floor below. Make the pick region-aware over the layer/region volume.
- [ ] (b) [m_last_aim, drawFrame, crosshairPick] The 3D side view still aims the drawn gun at `m_last_aim` (the previous frame's pick), the same lag that caused the first/third person shiver; the 2D view already re-picks from `mouse_x/y`. Re-pick on this frame's camera.
- [ ] (c) [crosshairPick, sampleGround] The aiming path now marches the heightfield twice per frame (up to 6000 `sampleGround` calls on a sky miss, about 0.15-0.3 ms each). Share the first march.
