# Doors, windows and hatches in structures do not read as openings

Area: render (structure shading), maps (ubd_cave houses)
Where: `src/unbound/render/structure_renderer.hpp` (structures draw in one flat grey with almost no shading between faces)

In `ubd_cave` the houses' doors, windows and floor hatches are real cuts through the structure, but on screen they are illegible:
- Through a door you see the inner divider wall in the same grey and brightness as the front wall. From 18 m the door is a faint outline with a thin dark sill; from 6 m only its edge lines show it.
- The windows show only faint outlines.
- The upper hatch seen from above can't be found.
- The ground hatch seen from below is only lines on the ceiling.
Scenes: `scene_viewer --map ubd_cave --suit medium --spawn-xy 80000,-20000,10100 --camera free --camera-frame world --camera-at 124000,22000,16000 --look-at 124000,4000,14000` (door) and `--camera-at 121500,6500,16800 --look-at 121000,3500,14500` (upper hatch).
The same cause hides the house against the wall behind it from 30 to 40 m, and the cave's tunnel openings against their wall faces.
Done when doorways, windows and hatches read as openings, clearly darker or rimmed against the face they cut, at 1280x720, in both the cinematic and the flat competitive presentation.
