# Boom blaster leftovers

Area: physics/weapons
Where: `tools/scene_viewer/scenes/boom_blaster_a_fire.sh`, `src/unbound/physics/world_step.cpp` (shot recoils), `BoomJumpSmokeTest`

- [ ] (c) Scene script: its header still says the 760 ms frame shows the cluster at 11 m (the light is now 3 m ahead); the target-eye run's last frame follows the killer after the light dies at the arena wall (end it at 700 or give it more room).
- [ ] (e) The boom-jump smoke (`BoomJumpSmokeTest`) checks client/server agreement only through settled no-op reconciles about 120 ticks after the shot, not within the jump. `stepWorld` records a zero-delta `ShotRecoil` for every non-shockwave shot (harmless noise): skip zero deltas, or keep them and say so in `ShotRecoil`'s doc.

Done when each is fixed.
