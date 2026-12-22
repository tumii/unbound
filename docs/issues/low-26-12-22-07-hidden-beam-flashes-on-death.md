# A hidden enemy's beam flashes when it dies

Area: app, spectating
Where: `src/unbound/app/world_overlays.cpp` (`assembleOverlays`), its caller in `src/unbound/app/main.cpp`

A team watcher's overlays leave out the beams of agents and turrets named in `scene.withheld_agents` and `withheld_deployables`. Those lists hold only what is still in this frame's view, but the beams come from the overlay worker, which may trail by a few ticks. When a hidden enemy dies with its laser on, or a hidden marker turret is destroyed, it leaves both the view and the list while the worker's parts still hold its beam, so the beam is drawn until newer parts arrive, an agent's from its fallback start. Found by reading, not seen.
Done when a beam whose owner or turret is in neither the drawn scene nor the view is left out for a watcher, with a test that feeds older parts.
