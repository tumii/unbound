# Fix aim and pick raymarch (layer 0)

Area: render-3d
Where: render/heightfield_pick.cpp:intersectRayWithHeightfield

The crosshair/map-select pick over the heightfield (heightfield_pick). Done when the item below is fixed.

- [ ] (a) [render/heightfield_pick.cpp:intersectRayWithHeightfield] `intersectRayWithHeightfield` raymarches layer 0 only: a crosshair or map-select ray passes through a cave ceiling and lands on the floor below. Make the pick region-aware over the layer/region volume.
