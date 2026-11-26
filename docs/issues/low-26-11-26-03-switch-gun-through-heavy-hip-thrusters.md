# Switching guns pass through the heavy's hip thrusters and the right forearm

Area: animation, render-3d
Where: `src/unbound/animation/tube_switch.hpp` (`tubeIncomingPoseOn`, `tubeOutgoingPoseOn`), `src/unbound/animation/tube_layout.hpp` (`measureTubePaths`)

Seen in scene-viewer shots (art critic; side camera, 2.5 m, medium confidence):
- heavy, chaingun S stowing (switch to impaler M at 800): at 920 ms the gun sits among the hip thruster cluster on the left and appears to pass through it.
- heavy, impaler M drawn at 840 ms: the gun appears to pass through the right forearm and hip area (low-medium confidence).
`measureTubePaths` scores body, orbs, rest trunks and stowed guns, not the hip thrusters, so no figure covers this.
Done when the switch measure reports the hip thrusters and the paths clear them, or the developer accepts the crossing with its depth recorded.
