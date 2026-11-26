# Tubes and switching guns pass through the ridge thruster trunks

Area: animation, render-3d
Where: `src/unbound/animation/tube_switch.hpp` (`tubeCurves`), `src/unbound/render/thruster_trunk.hpp` (`restThrusterTrunks`, `trunkObstacles`), `tools/arm_layout --tubes --report`

Measured against the rest trunks (light small / medium small / medium medium / heavy small / heavy medium, mm; measured, not promised):
- Tubes, in / out / stow / rest: 55.1 / -36.7 / 55.9 / 55.4; 55.0 / -31.4 / 56.0 / 55.8; 53.2 / 54.5 / 60.1 / 60.1; 38.6 / -36.7 / 48.6 / 49.2; 48.7 / 6.1 / 124.7 / 124.1.
- The switching gun: 6.3 / 0.8 / 3.3 / -4.0 / 20.2 (heavy small: at the stow, a recorded deviation).
Rest and stow clear the trunks; the outgoing tubes of light small, medium small and heavy small cross them.
Done when the switch paths clear the trunks, or the developer accepts the crossing with its depth recorded.
