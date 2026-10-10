# Rail arm: gun path, no-snap, test nits

Area: arms/animation
Where: rail arm gun path, frozen draw path; rail arm switch blend; rail_arm.hpp, carrier soft-band test

Rail arm items; done when fixed or pinned.
- [ ] (a) Gun path sweeps through the arm root; mid-draw clearance fails: Gun clearance mid-draw holds only for the heavy thumper among arm-slot guns (worst 59.5 mm light railgun, 60.6 mm medium chaingun S, grapple 38.7 mm); on the large arm the chaingun M cuts 6.7 mm. Root cause: the gun path sweeps through the arm root (in 20 of 42 cases the frozen draw path passes through the arm root). Also body clearance with the light drawn: railgun 11.3 mm into the chest, grapple 2.9 mm, impaler S 5.2 mm into the head.
- [ ] (b) No-snap fails for heavy railgun, heavy grapple, shuriken launcher L: No-snap fails for the heavy railgun (10.9 degrees), heavy grapple (13.1) and shuriken launcher L (10.6) against the 10 degrees per 1 % step limit.
- [ ] (c) Rail-arm test proxies and straight-arm rounding: The no-flip and continuity bounds (10 degrees per 1/100 step, 1 degree neighbourhood) are proxies for 'continuous'. The carrier soft-band test chooses guns from the measured block. `rail_arm.hpp` 'the arm is never quite straight' rounds to straight in doubles about 0.8 m past comfortable reach.
