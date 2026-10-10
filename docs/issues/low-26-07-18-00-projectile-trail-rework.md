# Rework projectile trails and fix trail start artifacts

Area: render-3d
Where: render/visuals.hpp "Trails"; RemoteProjectileReconstructor; app/projectile_tracer buildTracerStreak; grenade afterimage ribbon; projectile trail first segment

Projectile trail rendering is one unit: the trace builder and its first-segment/ribbon artifacts. Done when each item below is fixed (the look is a playtest).

- [ ] (a) [render/visuals.hpp "Trails"; RemoteProjectileReconstructor; app/projectile_tracer buildTracerStreak] Replace fading per-snapshot dots with real traces from the fire position along the actual trajectory. Local/host: trace from the fire event's muzzle along the actual per-tick path (tapered ribbon/line, not a dot per snapshot). Remote: from `RemoteProjectileReconstructor`'s per-tick trajectory through the same builder. Retire the dot renderer once both paths use traces. Unit-test any pure path-sampling helper (mirror `app/projectile_tracer`'s `buildTracerStreak`); the look is a playtest. Subsumes the chaingun tracer look (60 ms trail window, 0.7 head alpha, no taper, seeding back-fills history for remote projectiles; revisit if the sphere-fill density is still too sparse). Do after the reconstruction playtests confirm.
- [ ] (b) [grenade afterimage ribbon] The grenade's afterimage ribbon extends backwards past its spawn point (pre-existing effect).
- [ ] (c) [projectile trail first segment] A fresh shell's trail starts 1.5-2 m beside the shooter with empty space between (also for the chaingun tracer), so no picture shows a round leaving the muzzle; looks like one tick of path missing.
- [ ] (d) [projectile trail first segment] A flat, unlit, hard-edged rectangle in the projectile's colour hangs at shoulder height about 1.2 m beside the shooter 50 ms after a shot (green for the mortar, gold for the chaingun, absent when idle): probably the trail's first segment drawn as a screen-facing quad. Repro: `--suit heavy --weapons melee,pistol,chaingun_s,disc_launcher_m,mortar --camera side --distance 8000 --do "switch:4@0,fire@100" --at 100,110,120,140`.
