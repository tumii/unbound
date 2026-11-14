# Decide: Rabbit Hole's main tunnel floor drops below the cavern floor at the join

Area: maps
Where: `maps/rabbit_hole_source/gen_rabbit_hole.py` (`main_axis_floor_m`)

`main_axis_floor_m` is -6 m at |x| = 24 m and keeps falling linearly inward, to about -6.95 m at the cavern edge (|x| = 12 m), while the cavern floor at its rim is -6 m: a step of about 0.95 m where the tunnel enters the cavern. It follows from doubling x and is walkable (every suit's tunnel walk passes it both ways), but the docstring states only the 24..100 m span.
Done when the developer or planner decides whether the floor should be clamped at -6 m inside |x| < 24 m, and the docstring states the inner span either way.
