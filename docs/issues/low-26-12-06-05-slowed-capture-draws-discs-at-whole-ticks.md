# A disc in a slowed replay capture is drawn at whole-tick positions and not at all for a stretch

Area: render-effects, capture
Where: `src/unbound/render/renderer3d_impl.cpp` the live-round drawing (heads and tracers); the capture's speed key (`camera_track` `speed`)

In a replay capture at 25 % speed (60 fps video, so 5/12 of a 10 ms tick per frame) the camera moves at sub-tick time while the disc's distance to the camera repeats a 12-frame pattern (area 0 to 95414 px, absent in 4 of 12 frames): the disc looks drawn at whole-tick positions. Captured at 30 fps and 30 % speed (one tick per frame) the disc is steady. Separately, in `replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` the disc of the 520450 ms midair is not drawn from about 520400 until shortly before it reaches the body, in any camera; it reaches the target with no blast, and the target's hit capsule lights one frame before the disc touches it, while a hit in an earlier clip of the same file shows a cyan blast.
Done when a slowed capture draws a round at its interpolated position, and a midair hit shows its blast with the disc drawn all the way.
