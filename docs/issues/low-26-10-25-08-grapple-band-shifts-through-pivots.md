# The band length still moves with the view through pivots

Area: physics/grapple
Where: src/unbound/physics/grapple_step.hpp file comment ("Two owner ends"); `applyGrappleTethers`

The band is measured from the capsule centre through pivots that are solved from the launcher muzzle. Turning the view moves the muzzle, which moves the first pivot's contact points, so the band length changes by millimetres (distant pivot) to a few centimetres (edge pivot about 1 m away); the header says a view flick "never" changes it. Inserting or removing a pivot near the owner also jumps the band length by about h^2/2 (1/a + 1/b) (h the muzzle offset, a and b the leg lengths), a few centimetres, which at the hard stop is up to about 0.6 m/s in one tick. The view-flick test covers only a rope without pivots. Done when the header states the bound (or the band uses pivots solved for its own end) and a test with a pivot bounds the velocity change of a view flick and of a pivot insertion.

Measured: for a light suit standing on flat ground the launcher muzzle sits about 0.95 m from the capsule centre (h), not a few centimetres, so with a pole edge about 1 m away a view turn can insert or drop the pivot outright (the muzzle line wraps the pole at one yaw and clears it at another), and the band length then jumps by far more than a few centimetres. The bound in the header and the velocity bounds in the tests have to be stated from that geometry, which is why both are still open.
