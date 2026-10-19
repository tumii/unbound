# Boom blaster leftovers

Area: physics/weapons
Where: `src/unbound/physics/projectile.cpp` (containment backstop), `tools/scene_viewer/scenes/boom_blaster_a_fire.sh`, `src/unbound/physics/authored_actions_test.cc`

- [ ] (a) The containment backstop (`insideSolid`) zeroes a bouncing round's velocity, parts included, which the `stepProjectile` doc's "speed kept exactly" does not except. Name it, or keep parts out of it.
- [ ] (c) Scene script: its header still says the 760 ms frame shows the cluster at 11 m (the light is now 3 m ahead); the target-eye run's last frame follows the killer after the light dies at the arena wall (end it at 700 or give it more room).
- [ ] (d) Tests: the straight-down basis uses a raw pitch literal (-16000) instead of an angle constant; the bounce count saturating at 255 is untested; inline comments in the new tests (also `author_peak_vz` in `authored_actions_test.cc`).
- [ ] (e) The boom-jump smoke (`BoomJumpSmokeTest`) checks client/server agreement only through settled no-op reconciles about 120 ticks after the shot, not within the jump. `stepWorld` records a zero-delta `ShotRecoil` for every non-shockwave shot (harmless noise). `ShotRecoil`'s doc could say outright that an element naming no agent is ignored.

Done when each is fixed.
