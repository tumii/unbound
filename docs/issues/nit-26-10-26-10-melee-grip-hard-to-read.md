# Rested melee grip hard to read in body mode and end-on

Area: render-3d
Where: `src/unbound/animation/forearm_mount.hpp` (`meleeRestBox`), melee weapon colour

The rested melee grip is white. In `body` mode it sits next to the white hand sphere and reads as part of the hand; from the default front camera at 1280x720 it is end-on and a few pixels across. From the side and from above in mesh mode it reads well.

Done when the rested grip reads as a separate object in body mode and at play distance, or this is accepted.
