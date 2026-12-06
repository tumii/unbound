# A thrown grenade's head fills the first-person corner for one tick after release

Area: render-effects
Where: `src/unbound/render/renderer3d_impl.cpp` `drawProjectiles` head radius (`projectileTrailRadiusMm`, not capped like trail samples)

Scene viewer first person, every suit, pitch 0 and -45, `--do throw@1000`: at 1550 ms (the release tick) the grenade head is a salmon disc about 330 px across at the upper right (x 950 to 1280, y 0 to 255 at 1280x720) covering the hand; from 1560 it is a small head with a thin trail. At 25 % speed it lasts 2 to 3 video frames.
Done when the head at release is no larger on screen than it is a tick later, and the hand stays visible.
