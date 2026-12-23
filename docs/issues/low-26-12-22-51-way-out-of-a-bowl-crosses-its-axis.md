# Near a bowl's axis the way out leads into the wall on the other side

Area: physics
Where: `src/unbound/physics/collision.cpp`, `tryShellExits` through `capsuleBendOverlap`

The search for the shortest way out of a bend's section treats the half-plane beyond the bend axis as empty, but a bowl goes on there. Measured on a bowl of radius 3000 with a 300 mm wall, foot 60 mm off the axis and 5 mm above the underside: the first push is level, 559 mm, and does not clear the body; the second does. Only feet within about 13 mm of the underside near the axis are affected (estimate).
Done when one push clears a body near a bowl's axis, as a test.
