# Boom jump lost on late shots

Area: physics/weapons
Where: `src/unbound/physics/world_step.cpp` (`widenLatePartSweeps`, `catchUpLateRound`), `src/unbound/physics/shockwave.hpp` (`applyShockwavePushes`)

A late (lag-compensated) boom-blaster shot sweeps its catch-up path only for parts that neither bounced nor left the map. A part that bounced during the catch-up keeps the last-tick sweep, so every push before the apply tick is lost. That is exactly the boom jump: at 85 deg down from about 1.5 m muzzle height a part hits the floor within about 2 ticks and comes back through the shooter within about 2 more, so any shot applied about 3 or more ticks late gets the recoil but no lift. The client predicts the jump and reconciliation takes it back.

- [ ] (a) Sweep each part's whole catch-up path, bounces included, against the agents (deterministic, once per target per part), and test a late steep shot.

Done when a boom jump authored 3+ ticks late lifts the shooter as an in-time one does.
