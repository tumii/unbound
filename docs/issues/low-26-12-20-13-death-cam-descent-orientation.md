# The death cam's descent turns level too early

Area: presentation (death cam)
Where: `src/unbound/ui/death_zoom.hpp` `deathCamPose` (the descent's yaw and pitch)

With the default 3 s hold the descent arcs from the death site to the held body with yaw and pitch blended from the source pose to the own view; along the high part of the arc the camera is already near level, 60 to 70 % of the frame is sky, and neither the death site nor the held body is in view until the last 200 ms.
Developer's decision: during the descent the orientation slerps toward the target orientation (yaw and pitch together, one rotation, not two independent blends). Where that alone turns level too early, the camera looks at the held body's view target (the point the own view looks at, ahead of the held body) and turns onto the own view's orientation by the arrival. Accepted: a spawn facing away from the map centre gives an unspectacular approach; most spawns face the centre.
Done when the short-hold descent keeps the held body's view target in frame along the arc and arrives on the own view with no turn at the arrival (scene shots: `scene_viewer --death-cam {1000,1500,1800,1950},3000 --death-point <far point>`), and the top-view descent still ends on the own view without a jump.
