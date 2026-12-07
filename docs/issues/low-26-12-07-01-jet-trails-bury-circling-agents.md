# Jet trails pile up and hide agents who circle in place

Area: render-effects, capture
Where: `src/unbound/render/jet_trail.hpp` (`JetTrailField`, the 10 s pale trail tubes)

When agents circle in a small area, their 10 s jet-trail tubes stack into a large translucent spiral that is bigger than the agents and covers them. Worst in the advent shenanigans clips: `generated/advent/05/shenanigans.mp4` from frame ~100 (at frame 298 the tubes outweigh the three agents), also 02 and 03. No setting turns them off or shortens them for a capture, and in play the same pile is noise.
Done when trails of agents circling in place stay thinner than the agents in frame (shorter life, fading, or a capture/competitive setting), and the 05 clip shows the trio clearly at frame 298.
