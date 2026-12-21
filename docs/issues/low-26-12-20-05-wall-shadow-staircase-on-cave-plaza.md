# Wall shadows on the cave plaza have a staircase edge with dotted streaks

Area: render (sun shadow map)
Where: `src/unbound/render/shadow_map.hpp` (sun shadow map resolution, bias and comparison sampling)

The shadow a cave wall casts on the plaza has a stepped (staircase) edge with dotted streaks inside it: shadow-map aliasing and acne. Seen in `scene_viewer --map ubd_cave --suit medium --spawn-xy 0,-120000,300 --camera free --camera-frame world --camera-at 35000,-80000,24000 --look-at 80000,-35000,10000 --size 1280x720 --at 500`, lower left. It is easier to see now that the plaza is drawn at 10 m, close to the walls.
Done when a wall's shadow edge on the plaza reads as one clean line at 1280x720, with no dotted streaks inside the shadow.
