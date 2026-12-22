# `FrameScene::withheld_deployables` has no reader

Area: render
Where: `src/unbound/render/renderer_api.hpp` (`FrameScene::withheld_deployables`)

The list is filled in `shell/frame_assembly.cpp` and copied in `shell/frame_scene.cpp`, but only tests read it: `assembleOverlays` decides about a turret's beam by what the frame draws.
Done when the field, its filling and its tests are gone, or something reads it again.
