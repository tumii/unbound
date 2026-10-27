# Map-select view: frame and overhang differ by map

Area: render-3d
Where: `src/unbound/render/renderer3d_impl.cpp` (map-select pass, `map_select`)

Seen in scene viewer shots `--menu map-select` at 1280x720 and 1920x1080. Done when each item is fixed or decided.

- [ ] (a) Tutorial: a white disc behind the orange-ringed grey disc in the top-left corner sticks out past the yellow map frame onto the starfield (an off-map structure, or the overlay not clipped to the map).
- [ ] (b) Skatepark has no yellow map frame (tutorial and slice_valley do), and its purple boundary lines read broken or dashed along the edges and the centre line.
- [ ] (c) The map view sits left of the free area's centre, leaving a wide empty band before the Loadout panel (taste).
