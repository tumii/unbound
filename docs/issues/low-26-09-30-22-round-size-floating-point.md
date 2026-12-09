# modelling round_size.hpp holds floating point

Area: build/hygiene
Where: unbound/modelling/weapon/round_size.hpp (`drawnRoundRadius`)

`drawnRoundRadius` reads the common projectile radius (a `double` quantity in `unbound/common/weapon/projectiles.hpp`) and ceil-rounds it to whole mm inside modelling, against the no-floating-point rule for modelling.
Needs a developer decision:
- (A) accept the boundary conversion with a comment saying the source of truth is the common table (recommended: the double lives in common, modelling only rounds it once at compile time);
- (B) change the projectile radii in common to integer mm;
- (C) move `drawnRoundRadius` out of modelling.

Done when one option is chosen and applied.
