# Tubes and switching guns pass through the ridge thruster trunks

Area: animation, render-3d
Where: `src/unbound/animation/tube_switch.hpp` (`tubeCurves`), `src/unbound/render/thruster_trunk.hpp` (`restThrusterTrunks`, `trunkObstacles`), `tools/arm_layout --tubes --report`

Measured against the rest trunks (light small / medium small / medium medium / heavy small / heavy medium, mm; measured, not promised):
- Tubes, in / out / stow / rest: 53.8 / -35.7 / 55.9 / 55.4; 55.1 / -30.5 / 56.0 / 55.8; 53.2 / 56.0 / 60.1 / 60.1; 37.8 / -40.1 / 48.6 / 49.2; 48.7 / -2.7 / 124.7 / 124.1.
- The switching gun: 6.3 / -11.4 / 3.3 / -52.8 / -12.8.
Rest and stow clear the trunks; the outgoing switch paths cross them.
Done when the switch paths clear the trunks, or the developer accepts the crossing with its depth recorded.
