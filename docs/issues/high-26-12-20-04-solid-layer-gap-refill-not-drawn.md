# A solid layer_gap refill inside a shaft is not drawn: the cave plaza shows the deep floor

Area: render (terrain clipping), maps (ubd_cave)
Where: `src/unbound/render/layer_clip.cpp` `buildLayerClips` (only void layer_gap regions become clips); `src/unbound/render/terrain_mesh.hpp` "Region clipping"; `src/unbound/render/region_wall_mesh.hpp` (no cap on a solid layer_gap region)

In `ubd_cave` the highway trough is a void layer_gap circle (radius `outer_lip_m`) on base layer 1, followed by a solid layer_gap circle (radius `inner_lip_m`) that refills the plaza. Physics stands bodies on the plaza at 10 m. The renderer, however, clips layers 1 and 2 out across the whole void disc and never puts the refill's face back. What is drawn inside the inner lip is the deep floor at 7 m.
The walls and the highway's outer skin are visible through the plaza down to z = 7.0 m (art critic, measured in five views: `scene_viewer --map ubd_cave --camera free --camera-frame world --camera-at 70000,-12000,10600 --look-at 90000,-2000,9000`).
A suit stands correctly at 10 m but appears to float over a hidden strip. The outer floor (11.5 m) occludes correctly.
Map-data workarounds fail: an annulus is not a region shape; keyhole or split polygons leave shaft-wall fins in the highway tunnels; a layer_offset refill caps the crater bowl flat; a z_span void cuts the plaza too.
Done when a solid layer_gap region listed after a void layer_gap region on the same base gives back the drawn area of layers base and base+1 inside its polygon (drawn area = outside shafts, plus inside later solid refills), with render tests, and the plaza in `ubd_cave` is drawn at 10 m up to each wall's foot and the highway's inner lip.
