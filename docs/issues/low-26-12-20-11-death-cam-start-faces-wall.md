# The death cam's cleared start can face a wall for its first frames

Area: presentation (death cam)
Where: `src/unbound/shell/follow_camera_pose.cpp` `deathCamClearStart`

A flag-room death on `dangerous_crossing_ta` (death point 56640,348480,116000, yaw pi/2) moves the start just outside the base's sloped side: from 0 to 40 ms of the rise the frame is one flat grey wall about 25 cm in front of the camera (`scene_viewer --death-cam 0,3000 --death-point 56640,348480,116000 --death-yaw 1.5708`). Done when a moved start shows the base, the terrain or the sky from its first frame (for example a start moved further along the line until the view ahead is clear too).
