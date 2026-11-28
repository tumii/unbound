# Skatepark under the moon: pipe walls and upper-floor grid barely read

Area: render scene light, skatepark map
Where: `maps/ubd_skatepark_source/gen_skatepark.py` (moon levels, pipe and grid colours), `render/scene_light.hpp`

Done when, under the skatepark moon, the moonlit pipe wall is visibly lighter than the opposite one and the upper-floor grid cells stay visible.

- [ ] Opposite pipe walls measure about 30 vs 24 of 255 (east vs west wall in a north-running pipe); the ratio is as designed but the dark pipe material makes it invisible by eye.
- [ ] Upper-floor grid against floor dropped from about +7 to about +1 levels; the floor reads as flat grey from above.
- [ ] (taste) The smoky grey sky (about 95/255) is brighter than everything it lights, so the night reads as an overcast dusk.
