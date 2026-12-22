# A solid just under or at the foot of a hill meets rounds wrongly

Area: physics
Where: `src/unbound/physics/projectile.cpp`

The path of a round on the ground is swept to the ground's height at its end, in a straight line, while the ground between is curved or steep.
- A solid buried a few mm under a hill can be hit between start and end: 72 and 80 of 600 parts, and up to 228 of 600 grenades, changed in the measured cases (with the older sweep 0 parts, 8 to 187 grenades).
- By reading: a low solid at the foot of a steep hillside of the same layer can be passed, and one close above falsely hit, while the ground moves the round by less than its radius plus 250 mm.
No test holds that a round rolling out of a trough onto a flush solid stays smooth.
Done when the sweep follows the ground, with these cases as tests.
