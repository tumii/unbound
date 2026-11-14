# Decide: buckler projector and weapon outside the capsule shell

Area: render, art
Where: `src/unbound/render/entity_effects.hpp` (`addBucklerDome`), `animation/buckler_pose.hpp` (projector)

The raised buckler's outside shell is the front half of the hit capsule grown 12 %. The light's left fist, its projector half-orb and its pistol sit fully in front of that shell (about 50 px at 720p, `generated/sv/buckler-capsule-shell/light/side/400.png`, `light/front/400.png`); at +60° look pitch every suit's projector floats above the shell's cap as a second dome of the same colour (`*/look60/front/400.png`). The medium straddles the edge, the heavy mostly encloses the fist. Geometry is honest (the weapon was never in the hit capsule), but the emitter reads as detached from the shield it raises. Art critic, should-fix, medium confidence.

Related taste notes from the same review: in profile the cut through the capsule axis leaves a sharp tonal seam (front half tinted, back half not); the heavy's shell is about 1.7 times its body width (the hit capsule's size).

Decide: accept as is, make the projector read as the shell's source (attached or subordinate), or soften the cut.
