add minimap functionality to the game.
- for this, add a 2d drawer for the map (if not available already).
- add support to draw simple round, easily distinguishable symbols for players (different for light/medium/heavy, symbol surrounded by team color)
- simplified/stylized drawer for shots and trails and explosions are nice to have
- this view could also serve as spawn minimap (with added spawn zones and spawn markers)
- it shall also be made available for the server browser, to get an overview with low tick rate.
=> the data must be creatable from gamestate (for browser from low-frequent snapshots)
= minimap should be drawable as hud element (scalable) -> low performance impact is important
