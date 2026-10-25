# The band length still moves with the view through pivots

Area: physics/grapple
Where: src/unbound/physics/grapple_step.hpp file comment ("Two owner ends"); `applyGrappleTethers`

The band is measured from the capsule centre through pivots that are solved from the launcher muzzle. Turning the view moves the muzzle, which moves the first pivot's contact points, so the band length changes by millimetres (distant pivot) to a few centimetres (edge pivot about 1 m away); the header says a view flick "never" changes it. Inserting or removing a pivot near the owner also jumps the band length by about h^2/2 (1/a + 1/b) (h the muzzle offset, a and b the leg lengths), a few centimetres, which at the hard stop is up to about 0.6 m/s in one tick. The view-flick test covers only a rope without pivots. Done when the header states the bound (or the band uses pivots solved for its own end) and a test with a pivot bounds the velocity change of a view flick and of a pivot insertion.
