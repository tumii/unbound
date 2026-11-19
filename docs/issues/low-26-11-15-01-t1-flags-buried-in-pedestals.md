# Decide: T1 flag stands are buried in their pedestals

Area: maps
Where: `maps/t1_raindance_source/t1_raindance.json`, `maps/t1_dangerous_crossing_source/t1_dangerous_crossing.json` (the flag objectives)

The T1 maps take the T2 port's absolute flag heights over different T1 terrain, while their pedestals stand `ground_relative`. Stand z minus pedestal top on the baked maps: raindance_t1 team 1 -9.4 m, team 2 -25.3 m; dangerous_crossing_t1 team 1 -25.4 m (team 2 +0.3 m). The T2 maps' flags were made `ground_relative` (1000 mm above the ground plus their offset on the old grid), which would seat these too but moves them against the shipped maps.

Done when the developer decides whether the T1 flags stand on their pedestals (`ground_relative`, 1000 mm) and that is applied.
