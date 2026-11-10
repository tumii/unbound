# A flat floor beside a span cut is shaded as if it sloped

Area: render
Where: `src/unbound/render/terrain_mesh.cpp` (lattice vertices take the map's per-sample `normals_xyz_m`), `src/unbound/world/map_data.hpp` (`MapLayer::normals_xyz_m`, derived from neighbouring heights)

A terrain sample's normal comes from its neighbours' heights, including samples whose surface a void z-span region removes. In the tutorial's SW hall the flat floor one cell inside the north and east walls sits next to line samples up to 1.84 m (east) and 0.63 m (north) higher, which the roof's carve cuts down to the floor; the flat cell is lit as if it rose toward the wall: a band about 9 % darker (RGB 75 against 82), 1 to 2 m wide, with a hard edge 1 m from the wall where the carve floor cap begins, patchy along the wall wherever the line rose (`generated/sv/tutorial-sw-carve/hall_east_foot_1080`, `hall_east_band_top`, `hall_east_inside`). Any carve on a slope shows the same. Done when a vertex beside a span cut is lit from the surface actually drawn (e.g. its normal recomputed from the column surface, or the cut's floor height) and the hall floor reads in one tone up to the wall.
