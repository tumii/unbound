# Decide: Are hover endurance and the nearly free climb decay too generous?
Area: physics, movement
Where: `unbound/kinematics/suit.hpp` (jet energy per suit); the hover brake in the jet step (`src/unbound/physics/`)

A player holding jet alone hangs still in the air for about 2 s (light), 2.6 s (medium) and 4.5 s (heavy) before falling, and after a fast climb releasing up while keeping jet lets the climb run out almost without energy cost.
Jet alone brakes the suit to a hover and drains energy at the hover rate; the climb's decay after releasing up costs nearly nothing. P-MOV-33 shows both.
Options: (1) keep both; (2) shorten hover endurance (a higher drain while hovering); (3) charge the climb decay at the normal jet rate.
