# modelling round_size.hpp holds floating point

Area: build/hygiene
Where: unbound/modelling/weapon/round_size.hpp

`unbound/modelling/weapon/round_size.hpp` holds floating point (`k_disc_half_thickness_fraction`, a `double` in `drawnRoundRadius`) against the developer's no-floating-point rule for modelling. Convert to integer/fixed-point or move it out of modelling.
