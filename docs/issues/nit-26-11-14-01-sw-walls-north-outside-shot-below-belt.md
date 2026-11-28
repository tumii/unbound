# The SW walls scene's north_outside camera sits below the belt

Area: tools/scene_viewer
Where: `tools/scene_viewer/scenes/map_f_tutorial_sw_walls.sh` (`north_outside`)

The camera at z = 16 m aims at z = 2 m near x = -98 m, but the belt there lies about 20 m high (`BELT_Z` in `maps/ubd_tutorial_source/gen_tutorial.py`), so the frame is a close-up of ground with no wall. The script's own claim for this shot (the ground runs into the north wall at its own height) cannot be checked from it. A camera above the belt works, e.g. `--camera-at -98000,-12000,24000 --look-at -98000,-18000,20000`.
Done when `north_outside` shows the outer north wall's foot on the belt in mid-frame.
