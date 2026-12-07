# Decide: explosion splash reaches targets behind solid structure

Area: physics
Where: `src/unbound/physics/explosion.hpp` (`applyExplosion`: falloff measured from the blast point to the target, no structure test)

In `generated/advent/03/raindance_t1.mp4` the mortar shell bursts against the flag tower about 3 m under the stand platform and kills the light above it, 6 to 7 m away, through the platform slab. The blast's falloff depends on distance only, so cover between blast and target does not reduce it.
Decide whether splash should be blocked or reduced by structure between blast and target. Done when the decision is recorded (a deviation or guidance note if splash ignores cover by design, or a plan if it should not).
