# The death cam's back-off shows a flat grey frame while it passes through a wall

Area: presentation (death cam)
Where: `src/unbound/shell/follow_camera_pose.cpp` `deathCamRise` (structures never shape the rise)

A death inside a base on `dangerous_crossing_ta` (`--death-point 56640,348480,116000 --death-yaw 1.5708`) backs the camera out through the base's wall: around 300 ms after the death the frame is a flat grey plane with one hard line, fine moire striping at the top and two lighter quads with sawtooth edges (back faces or depth fighting seen from inside the wall), for a sizeable part of the first 600 ms. Passing through buildings is accepted; the frame inside the wall is not readable. Done when no frame of the back-off is taken from inside a structure's wall (for example near-plane culling of the wall, or a fade while inside), shown by scene viewer shots at 100 ms steps from 0 to 600 ms at that point.
