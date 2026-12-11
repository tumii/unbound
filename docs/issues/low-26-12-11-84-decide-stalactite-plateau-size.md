# Decide: Is ubd_stalactite's plateau big enough for one-flag fights?
Area: maps
Where: `maps/ubd_stalactite_source/gen_stalactite.py` (`stalactite_layout()` `plateau_scale`, `plateau_r0`; the rim outline at line 724); `src/unbound/world/stalactite_map_test.cc`

Players fighting over the centre on `ubd_stalactite` meet on a round plateau ringed by stones, reached from each base by a ramp, a chute and a spur.
The plateau rim lies at about 0.9 × 125 m from the centre (`plateau_scale = 0.9`, `plateau_r0 = 125`, the wave in the rim outline at `gen_stalactite.py:724`), level at 105 m for 30 m < r <= 109 m round a pool of 30 m radius. P-MAP-123 shows it.
Options: (1) keep the plateau size; (2) a larger `plateau_scale` (which value), with the stone ring and the ramp foot moving with it.
