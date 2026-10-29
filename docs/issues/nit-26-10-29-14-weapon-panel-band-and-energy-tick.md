# Weapon panel empty band; Energy bar tick past its end

Area: HUD
Where: `src/unbound/render/hud.cpp` (`drawWeaponsElement`, `drawBarElement`)

- (a) The shipped `weapons` panel has an empty band about 45 logical px tall above the Melee row at every resolution: the backdrop is taller than its rows.
- (c) A long current weapon name is cut ("Disc Launcher S…") at 1280x720 and 1920x1080.
- (b) At 3840x2160 the Energy bar's dotted tick marker sticks out past the bar's right end.

Done when the backdrop hugs its rows and the tick stays inside the bar at every resolution.
