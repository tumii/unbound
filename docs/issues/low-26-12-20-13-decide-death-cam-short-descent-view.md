# Decide: should the short-hold descent look down at the held body?

Area: presentation (death cam)
Where: `src/unbound/ui/death_zoom.hpp` `deathCamPose` (descent from a low start)

With the default 3 s hold the descent arcs from the death site to the held body, its pitch blended from the start pose to the own view; along the high part of the arc 60 to 70 % of the frame is sky and neither the death site nor the body is in view until the last 200 ms. Alternative: pitch down toward the held body while the arc tops out, so the player sees where they will spawn. Decide which; scene shots: `scene_viewer --death-cam {1000,1500,1800},3000 --death-point <far point>`.
