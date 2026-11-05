# The scene viewer draws bodies at the tick's end, so it cannot show where a moving shooter's round starts

Area: tools
Where: `tools/scene_viewer/scene_viewer.cpp` (`scene_input.agent_frac = 1.0` before `buildFrameScene`); the game's own first frame after a fire draws bodies at the tick's start (`frame_assembly.cpp`)

Seen in scene-viewer shots of a medium strafing at about 24 m/s and firing the disc launcher M (high confidence, checked against the scene trace): a newborn round starts at the muzzle of the tick-start pose, but the viewer draws the body at the tick's end, so the trail's near end sits one tick of travel (about 240 mm sideways, about 150 mm up while falling) behind the drawn gun. The game draws the body at the tick's start in that frame, where the two coincide. So the viewer cannot confirm or refute moving muzzle alignment in pictures, in either direction.

Done when a scene script can render a shot at a chosen sub-tick fraction (or at the tick's start), so a moving fire's first frame shows the trail leaving the drawn barrel.
