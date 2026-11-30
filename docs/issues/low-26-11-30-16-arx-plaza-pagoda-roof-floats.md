# arx_novena_ta: the plaza pagoda roof floats with no visible support

Severity: low. Area: maps.

On each corner plaza of the default Arx map, the pagoda's bevelled roof hangs about 6 m over its base box with nothing between them: source structure at manifest (-311.68, 386.24), z 63.0..67.6, over the base box whose top is 57.0 m, and its team-2 twin. Seen from the aqueduct ledge looking toward the bend it reads as a floating slab (scene viewer, world frame, `--camera-at 318600,-345000,60000 --look-at 318600,-386000,55000`, and the team-2 mirror). The other Arx pagodas are "a roof over a bevelled base" by design, but here the gap is wide and the base low enough that it reads as a fault.

Fix: in `maps/arx_novena_ta_source/arx_novena_ta.json`, lower the roof onto the base or add posts or a body between them; judge by the same shot showing the roof carried.
