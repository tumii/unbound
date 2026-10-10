# Weapon trajectory prediction overlay (hold a button)

Area: hud/ui
Where: spawnFiredProjectile; stepProjectile

Feature request, not to start yet: holding a button (e.g. Shift) draws a translucent predicted flight path and landing point for the current weapon. Purely client-side forward simulation, nothing sent to the server: build the would-be projectile via the `spawnFiredProjectile` math (current aim plus inherited ego velocity), forward-integrate with the pure `stepProjectile` against the map for N ticks, render the polyline like a trail. Helps players judge inherited velocity.
