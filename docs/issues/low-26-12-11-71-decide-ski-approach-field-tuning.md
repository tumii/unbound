# Decide: Are the ski approach field's 400°/s turn and 2 m reach right?
Area: movement
Where: `src/unbound/physics/constants.hpp` `k_ski_approach_turn_rate`, `k_ski_field_depth`; `physics/ski_approach.hpp`

A player skiing off a ramp with ski held lands at speed: inside the last 2 m above the ground the body is turned toward the surface, so a shallow landing keeps its speed and costs no armor, while a steep or very fast one still pays.
The field acts between `k_ski_field_depth` (2000 mm) and `k_ski_range` (500 mm) and turns the approach at up to `k_ski_approach_turn_rate` (400°/s, 30° for a 20 m/s closing across the 1.5 m band); both are marked "to be tuned by playtest".
Options: (1) keep 400°/s and 2 m; (2) a lower turn rate (for example 300°/s), so landings demand a better angle; (3) a higher rate or a deeper field, so more landings are forgiven. Judged at P-MOV-26.
