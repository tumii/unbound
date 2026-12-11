# Decide: Do Katabatic TA's centre tower B door sill and its rock piles stay as built?
Area: maps
Where: `maps/katabatic_ta_source/katabatic_ta.json` (centre towers, the heaps in front of the bases, the stones beside team 2's vehicle pad); `src/unbound/physics/step_up.hpp` `k_step_height_mm`

A player on `katabatic_ta` walks into centre tower B through a door at its foot, and passes a pile of five stones in the gully in front of each base and two stones beside team 2's vehicle pad.
Centre tower B's doors keep a 0.3 m to 0.6 m sill where the ground meets the floor; a suit steps up at most 150 mm without jumping (`k_step_height_mm`, `step_up.hpp:25`), so the sill needs a jump. Team 2's heap lines up into one column seen from down its gully. The stones are near-cubes; an irregular stone shape would need new map features. P-MAP-97 and P-MAP-98 show them.
Options: (1) keep the sill and the piles; (2) lower tower B's floor or raise the ground so the door is walkable; (3) re-arrange team 2's heap so it reads as a pile from its gully; (4) a backlog item for irregular stones (rock features, as on `rock_garden`).
