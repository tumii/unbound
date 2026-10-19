# Launcher shell and weapon model leftovers

Area: weapons/render
Where: `src/unbound/render/bolt_pose.hpp`/`.cpp`; `unbound/common/weapon/projectiles.hpp`; `WeaponPartShape::k_frustum`; `src/unbound/physics/projectile_test.cc`; `launcher_shell_smoke_test.cc`

Small leftovers. Done when each item is fixed or dropped.

- [ ] (a) `isBoltProjectile` compares `kind == k_bolt || kind == k_bolt`; its doc names "the ex-tip impaler's bolt", which has no kind of its own. Make it one comparison and fix the doc (and the duplicated case in `bolt_pose_test`).
- [ ] (b) `launcherGrenadePose` takes its radius from a hard-coded `drawnRoundRadius(k_grenade_launcher_m)` instead of `referenceWeapon(k_launcher_grenade)`, and crosses units with `.numerical_value_in(mm)` rather than the `units.hpp` helpers (the file's older code does the same).
- [ ] (c) `k_grenade_mass`, `k_grenade_restitution` and `k_grenade_air_drag` share one `\brief`; the second and third have no Doxygen of their own.
- [ ] (d) `WeaponPartShape::k_frustum` is no longer used by any weapon.
- [ ] (e) `projectile_test.cc` (thumper payload case) cites `spawnFiredProjectile`'s doc for "the thumper spawns k_impact/k_impulse"; that doc says nothing of it.
- [ ] (f) The protector's targeting of the launcher shell is pinned only through `isSmall(k_launcher_grenade) == isSmall(k_grenade)`; no header states the protector's per-kind target rule.
