# Buckler projector bubble: large in first person, outside the dome at a steep upward look

Area: render-3d, animation
Where: `animation/buckler_pose.hpp` `bucklerProjectorShell` (placed over the left fist of `humanArmPoses`); `render/entity_effects.cpp` `addBucklerProjector`

In first person the bubble over the left fist is about 430 px across at 1280x720, a third of the screen width over the lower-left ground band (`generated/sv/buckler-old-visuals/*/first/400.png`). At view pitch +60 the left fist and its bubble sit above and outside the dome's rim, so the projector reads detached from the shield it projects (`*/look60/front/400.png`); the arm pose there points straight up. Done when the bubble stays near the fist's own size on screen (or fainter) in first person and at or inside the dome's rim at every allowed pitch, or the developer accepts the look.
