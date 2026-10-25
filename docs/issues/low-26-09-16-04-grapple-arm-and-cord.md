# Grapple grip reach and retract look

Area: arms/animation
Where: grapple grip target; src/unbound/render/renderer.cpp `drawGrappleLine`, src/unbound/render/entity_effects.hpp `addGrappleLine`, grapple_pose.hpp

Grapple presentation items; done when each is fixed.
- [ ] (a) Grapple grip pull-back (500 mm) exceeds chain reach on medium/heavy at some aims: the drawn arm stops short of the launcher's rear face (reach-sphere fallback; muzzle and cord are exact).
- [ ] (b) The hook head is drawn in flight and attached but not while the rope retracts: the far end is bare from the turn-back until the rope is in (`generated/sv/grapple-rope/r3/box_world_side/s/1200-1500.png`).
- [ ] (c) The arm stows the launcher behind the shoulder while about 7 m of rope is still out; the rope then runs forward past the neck and in side view reads as going through it (`r3/box_world_side/s/1500.png`). Keep the launcher up until the rope is in, or end the retract before the stow.
