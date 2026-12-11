# Decide: Does a map crystal keep its cyan fill, and do rock_garden's play bounds stay tight behind its features?
Area: maps, render (features)
Where: `maps/ubdev_rock_garden_source/gen_rock_garden.py` (`CYAN`, the map extent and spawns); the crystal draw in `src/unbound/render/feature_mesh.hpp`/`.cpp` (self-lit prism, static light in its fill's hue)

A player on a map with a crystal sees a glowing cyan shard jutting from a cliff; on `rock_garden` the edge of the field sits just behind the rocks and the cliff.
The crystal draws self-lit in its fill colour and throws a static light in that hue (`docs/status/presentation.md`, map features); `rock_garden` fills it with `CYAN = [0.35, 0.85, 1.0]` (`gen_rock_garden.py:40`), close to CORE's accent and to a likely enemy-projectile override colour (the override defaults to CORE's and DEEP's player colours, `color_own_projectile`/`color_enemy_projectile`). The map spans x in [-60, 60] m and y in [-40, 40] m, with the cliff and the trilithon ring well inside but the bounds close behind them (`gen_rock_garden.py` docstring). P-MAP-87 shows them.
Options: (1) keep the cyan fill and the bounds; (2) give crystals a hue no team or projectile colour uses (which); (3) widen `rock_garden`'s extent.
