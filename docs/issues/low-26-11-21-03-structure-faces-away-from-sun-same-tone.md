# Structure faces turned away from the sun render one flat tone

Area: render
Where: `src/unbound/render/shaders/structure.frag` (ambient + clamped diffuse), weights in `src/unbound/render/scene_light.hpp` (`k_world_ambient_weight`)

Every structure face whose normal points away from the light gets only the ambient term, so adjacent shaded faces have the same value (pixel 131 on `tilt_park`'s leaning pyramid, tumbler and the overhang's underside at the default sun) and their shared edge reads only from the grid pattern. Untilted maps rarely put two shaded sides next to each other; tilted and floating shapes do it all the time, and it costs shape reading. The renderer also has no shadow or contact cue under floating structures, so from a distance the overhang and the tumblers look grounded. Done when adjacent shaded faces of a tilted box differ visibly at the default sun (e.g. a hemispheric or normal-dependent ambient term, or edge lines), judged from a scene-viewer shot of `tilt_park`.
