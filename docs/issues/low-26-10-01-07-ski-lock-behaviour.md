# Ski lock behaviour: heading slide, jump-off, edge cases

Area: movement
Where: ski lock heading in `skiTickStart` (src/unbound/physics/ski_step.cpp); jump boost and hover in src/unbound/physics (`k_ski_min_speed`); applySkiEdge; skiLockBoardClearance; step 11b, skiLockBoardClearance, k_void regions

Ski-lock physics items; done when each is fixed or decided, with tests.
- [ ] (b) Hover chatters near k_ski_min_speed: hover may chatter around 8 m/s when a direction is held near `k_ski_min_speed`. Done when smoothed, with a test.
- [ ] (c) Holding move:f through a ski lock glides -y while the ski axis is +y: Sim, pre-existing, unverified: with `move:f` held through a lock the suit glides -y while its ski axis is +y (`applySkiEdge` keeps the velocity sign along the line). Reproduce and fix or confirm intended.
- [ ] (d) skiLockBoardClearance probe ignores the 6 degree body lean: The probe point of `skiLockBoardClearance` ignores the shift of the sole toward the face caused by the 6 degree body lean (153-186 mm), so the drawn outer edge sits about 0.2 m nearer the wall than the probed point. It is conservative on ground falling toward the face. Fix: include the lean shift in the probe point, or document the approximation in the header and pin it with a test.
- [ ] (e) Ski lock edge cases: terrain-to-wall snap, void walls, ceilings, stored normal: Edge cases of the ski-lock board clearance: (1) a lock passing from a terrain face onto a structure wall below its lock line is snapped up by step 11b in one tick (up to a few hundred mm); (2) pit/shaft (`k_void` region) walls measure `skiLockBoardClearance` against the uncarved layer-0 rim, so a new lock below the rim never forms and a held one is raised toward it, while upper-layer walls are never constrained; (3) 11b can push a body into a ceiling or overhang (no test); (4) 11b's invariant holds against the tick-start normal while the drawn board uses the stored one (a few mm on curved faces).
- [ ] (f) A held lock does not remove inbound drift: while riding, the into-wall velocity is kept (the gap shrinks at about 2.4 m/s in the attach-flow test's approach); a jump from the lock drops it.
