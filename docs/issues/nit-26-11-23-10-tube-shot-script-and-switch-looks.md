# Tube switch shots: stale scene header and leftover looks

Area: tools, animation, render-3d
Where: `tools/scene_viewer/scenes/tubes_a_switch.sh` (header), `src/unbound/animation/tube_switch.hpp`

(a) The scene's "Correct" header still says stowed guns "point straight back from the pack" and the left tube holds "the barrel"; guns lie across the pack, gripped on the end faces.
(b) Taste (art critic): a released tube curls outward past the torso for 20-50 ms before straightening (`switch-r1/mesh/medium/back/310`, `810`, `820`); heavy small stubs look as if resting on the main-thruster pipes from a rear quarter.
(c) Pre-existing: the heavy's grenade launcher swing may pass through the main-thruster fringe (`heavy-gl/side/330`, low confidence); the mortar jumps from above the left shoulder at 250 ms to flat on the back at 310 ms and hides the stowed guns' left hooks; body mode draws tubes in the body colour, nearly invisible at 720p.
Shots: `generated/sv/aux-arm-roots/`.
Done when (a) is fixed and the developer has ruled on (b) and (c).
