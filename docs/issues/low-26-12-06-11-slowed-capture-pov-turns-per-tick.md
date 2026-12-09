# A slowed capture's first-person view turns once per tick

Area: capture, ui-spectator
Where: the spectated first-person camera (`src/unbound/ui/spectator_camera.cpp`, `FollowView::k_first`), its view direction against the frame's held sub-tick

In a 25 % capture at 60 fps (`replays/20261202-203218-ubd_rabbit_hole-client-low.replay.ubd`, 520000 to 520500 ms, spectated first person) the whole scene jumps every 2 or 3 frames in a 2-2-3 rhythm: frames 3, 5, 8, 10 and so on each change about 50,000 to 90,000 px against the frame before (all grid lines rotate), the frames between change about 13,000 to 17,000 px (only translation). The view's direction looks taken at whole ticks while its position moves at sub-tick time. Same before and after rounds were drawn at the pose time.
Done when a slowed first-person capture turns by a similar small amount every frame.
