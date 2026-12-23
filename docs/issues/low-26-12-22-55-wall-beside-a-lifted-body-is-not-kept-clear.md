# A wall beside a body already lifted off a floor or an edge is not kept clear of

Area: physics
Where: `src/unbound/physics/touched_solids.cpp` `touchedSolids`, `src/unbound/physics/body_contacts.cpp`

Once a floor or an edge has lifted the body, only solids within 0.25 mm count as touched. A wall a little farther away is not one, so the body can meet the next block's edge.
- Corner of floor and wall with blocks that stand 0.3 to 0.7 mm proud: a kick off the wall in 0.7 and 5.5 % of the ticks, up to 5.1 m/s at 90 m/s. Maps have such offsets (`t2_riverdance` 148 joints, `t2_sanctuary` 116, `t2_reversion` 96, `arx_novena_ta` 5).
- Flush blocks of 50 mm in a row: kicks in 10 % of the ticks, up to 9 m/s and more, and some way lost; from 100 mm on no kick. Hardly any map has such rows.
The sampled sweep before was worse in each case. For the short blocks, placing the body clear of the solid a leg hit could do; the corner needs the 0.25 mm reach, which rounds share.
Drivers: `probes/agent-path-coder` (`joints.cc`).
Done when neither kicks by more than 0.2 m/s, as tests.
